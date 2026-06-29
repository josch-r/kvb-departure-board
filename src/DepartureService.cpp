// =============================================================================
// DepartureService.cpp — the non-blocking fetch service (§6.2, §3).
//
// A dedicated FreeRTOS task pinned to core 0 owns all networking: it drives a
// small WiFi connect/reconnect state machine, performs HTTPS GETs against the
// EFA endpoint with a REUSED WiFiClientSecure/HTTPClient (heap discipline),
// streams the response straight into parseDepartures(), and publishes the result
// into a mutex-guarded snapshot. The IDepartureProvider getters (called from the
// UI/loop thread) take the mutex only to copy out — they NEVER touch the network.
//
// Failure handling is "soft" throughout (§3): on any non-200, non-JSON, or parse
// error we keep the last-good snapshot, advance the stale state, and back off
// 5s -> 10s -> 20s -> 40s (capped at MAX_BACKOFF_MS), resetting to the normal
// poll interval on the next success. The service never gives up.
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "DepartureService.h"
#include "DepartureParser.h"
#include "Clock.h"
#include "config.h"
#include "secrets.h"
#include "Util.h"

#include <Arduino.h>
#include <WiFi.h>

// Device-only streaming parser entry (implemented in DepartureParser.cpp). It is
// NOT in the FROZEN DepartureParser.h (which exposes only the host-testable
// const char* contract), so we forward-declare it here. It streams the response
// straight into ArduinoJson without buffering the whole body (§3 / §6.5).
class Stream;
int parseDeparturesStream(Stream& stream, Departure* out, int maxOut);

// ---- Tunables -----------------------------------------------------------
static constexpr uint32_t kTaskStack    = 8192;  // mbedTLS is hungry (§6.2)
static constexpr UBaseType_t kTaskPrio   = 1;     // above idle, below loopTask-ish
static constexpr BaseType_t  kTaskCore    = 0;     // pin to core 0 (§6.2)
static constexpr uint32_t kBackoffStart  = 5000;  // first failure backoff (§3)
static constexpr uint32_t kWifiTimeoutMs = 15000; // give up a connect attempt
static constexpr uint32_t kWifiRetryMs   = 5000;  // wait before re-attempting

// Stringize helper so the request limit is derived from FETCH_LIMIT (config.h)
// rather than duplicated as a literal — keeps the wire request and the snapshot
// bound in lock-step.
#define KVB_STR2(x) #x
#define KVB_STR(x)  KVB_STR2(x)

// The EFA classic-JSON departure-monitor URL (BUILD_PROMPT §3). Built once from
// config.h constants. HTTPS; STOP_ID is the global DHID for Weyertal.
static const char* kPath =
    "/vrr/XML_DM_REQUEST?outputFormat=JSON&language=de&type_dm=stop"
    "&name_dm=" STOP_ID
    "&mode=direct&useRealtime=1&limit=" KVB_STR(FETCH_LIMIT);

// The in-class snapshot bound (FETCH_LIMIT_GUARD) mirrors FETCH_LIMIT; assert it.
static_assert(FETCH_LIMIT == 8, "FETCH_LIMIT_GUARD in DepartureService.h must match config FETCH_LIMIT");

// =============================================================================
// Lifecycle
// =============================================================================
void DepartureService::begin(Clock* clock) {
  clock_ = clock;
  snapMutex_ = xSemaphoreCreateMutex();

  // One TLS client, reused for the lifetime of the device (§6.5). setInsecure()
  // skips cert validation (v1 decision §3); the EFA cert rotates yearly so we do
  // not pin. HTTPClient is reused too (see fetchOnce()).
  tls_ = new WiFiClientSecure();
  tls_->setInsecure();

  // WiFi mode + first connect kick-off; the task's state machine takes over.
  WiFi.mode(WIFI_STA);
#if WIFI_POWER_SAVE
  // Modem-sleep: the radio naps between DTIM beacons. The added latency is
  // irrelevant for a 45 s / 5 min poller and cuts idle power noticeably.
  WiFi.setSleep(true);
#endif
  WiFi.setAutoReconnect(false);  // we own reconnect (explicit state machine)

  xTaskCreatePinnedToCore(&DepartureService::taskTrampoline, "kvbFetch",
                          kTaskStack, this, kTaskPrio, &task_, kTaskCore);
}

void DepartureService::taskTrampoline(void* arg) {
  static_cast<DepartureService*>(arg)->runFetchLoop();
}

// =============================================================================
// WiFi state machine (§3)
// =============================================================================
bool DepartureService::serviceWifi(uint32_t nowMs) {
  static WifiState state = WifiState::Down;
  static uint32_t  stamp = 0;  // when we entered Connecting / last Down decision

  if (WiFi.status() == WL_CONNECTED) {
    if (state != WifiState::Connected) {
      Serial.printf("[kvb] WiFi connected: %s\n", WiFi.localIP().toString().c_str());
      state = WifiState::Connected;
    }
    return true;
  }

  switch (state) {
    case WifiState::Connected:
      // Lost the link — drop to Down and let the backoff timer gate the retry.
      Serial.println("[kvb] WiFi link lost");
      state = WifiState::Down;
      stamp = nowMs;
      break;

    case WifiState::Down:
      // Wait kWifiRetryMs between attempts so we don't busy-loop connect() (§3).
      if (stamp == 0 || elapsed(stamp, nowMs) >= kWifiRetryMs) {
        Serial.printf("[kvb] WiFi connecting to \"%s\"...\n", WIFI_SSID);
        WiFi.disconnect(true);
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        state = WifiState::Connecting;
        stamp = nowMs;
      }
      break;

    case WifiState::Connecting:
      // Time-box the attempt; on timeout fall back to Down for the retry wait.
      if (elapsed(stamp, nowMs) >= kWifiTimeoutMs) {
        Serial.printf("[kvb] WiFi connect timed out (status=%d)\n", WiFi.status());
        state = WifiState::Down;
        stamp = nowMs;
      }
      break;
  }
  return false;
}

// =============================================================================
// One HTTPS GET + stream-parse (§3)
// =============================================================================
int DepartureService::fetchOnce(Departure* scratch, int maxOut) {
  // Reuse the persistent HTTPClient bound to the persistent TLS client.
  if (!http_.begin(*tls_, EFA_HOST, 443, kPath, /*https=*/true)) {
    Serial.println("[kvb] http begin() failed");
    return -1;
  }

  http_.useHTTP10(true);                  // dodge chunked encoding (§3)
  http_.setConnectTimeout(4000);          // §3
  http_.setTimeout(4000);                 // §3
  http_.setUserAgent(USER_AGENT);         // real UA (§3)
  // Treat any non-200 (incl. redirects) as a soft failure rather than chasing
  // Location headers blindly.
  http_.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

  // We inspect Content-Type after GET(); HTTPClient only retains response
  // headers we register up front.
  static const char* kWanted[] = {"Content-Type"};
  http_.collectHeaders(kWanted, 1);

  const int code = http_.GET();
  if (code != HTTP_CODE_OK) {             // non-200 (incl. 3xx/429/503) -> soft fail
    Serial.printf("[kvb] HTTP %d\n", code);
    http_.end();
    return -1;
  }

  // EFA's classic outputFormat=JSON returns VALID JSON but mislabels it as
  // Content-Type: text/html (documented quirk — see RESEARCH.md §2). So we must
  // NOT gate on Content-Type; the streaming parser's DeserializationError is the
  // real guard (it returns -1 on a genuine HTML error page). Log only.
  String ctype = http_.header("Content-Type");
  if (ctype.length() && ctype.indexOf("json") < 0) {
    Serial.printf("[kvb] Content-Type=%s (EFA classic-JSON quirk) — parsing anyway\n", ctype.c_str());
  }

  // Stream straight into the parser. parseDepartures() owns the Filter + the
  // elastic JsonDocument; it returns -1 on a DeserializationError.
  int n = parseDeparturesStream(http_.getStream(), scratch, maxOut);
  http_.end();
  return n;
}

// =============================================================================
// Publish snapshot under the mutex (§6.2)
// =============================================================================
void DepartureService::publish(const Departure* scratch, int n, uint32_t nowMs) {
  if (n > FETCH_LIMIT_GUARD) n = FETCH_LIMIT_GUARD;
  if (xSemaphoreTake(snapMutex_, portMAX_DELAY) == pdTRUE) {
    for (int i = 0; i < n; ++i) snapshot_[i] = scratch[i];
    count_        = n;
    lastUpdateMs_ = nowMs;
    gotData_      = true;
    online_       = true;
    xSemaphoreGive(snapMutex_);
  }
}

// =============================================================================
// The fetch task body — never returns (§6.2)
// =============================================================================
void DepartureService::runFetchLoop() {
  uint32_t backoff = 0;          // 0 => use the normal poll interval
  Departure scratch[FETCH_LIMIT_GUARD];

  for (;;) {
    const uint32_t now = millis();

    if (!serviceWifi(now)) {
      // Link not up: reflect offline (keep last-good rows) and idle briefly so
      // the task yields to the WDT/idle without hammering connect().
      if (xSemaphoreTake(snapMutex_, portMAX_DELAY) == pdTRUE) {
        online_ = false;
        xSemaphoreGive(snapMutex_);
      }
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }

    // Link is up — try one fetch.
    Serial.printf("[kvb] fetch... heap free=%u maxblk=%u\n",
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    const int n = fetchOnce(scratch, FETCH_LIMIT_GUARD);

    uint32_t wait;
    if (n >= 0) {
      // Success (including a valid empty list). Publish + reset backoff.
      publish(scratch, n, millis());
      backoff = 0;
      Serial.printf("[kvb] published %d departures\n", n);
    } else {
      // Soft failure: keep last-good, mark not-online so the UI can hint, and
      // grow the backoff 5 -> 10 -> 20 -> 40 capped at MAX_BACKOFF_MS (§3).
      if (xSemaphoreTake(snapMutex_, portMAX_DELAY) == pdTRUE) {
        online_ = false;
        xSemaphoreGive(snapMutex_);
      }
      backoff = (backoff == 0) ? kBackoffStart : backoff * 2;
      if (backoff > MAX_BACKOFF_MS) backoff = MAX_BACKOFF_MS;
      Serial.printf("[kvb] fetch soft-failed, backoff=%ums\n", (unsigned)backoff);
    }

    // Normal poll interval + jitter, or the backoff interval after a failure.
    // Jitter spreads load on the shared civic endpoint (§3). During quiet hours
    // the screen is dim/off and few/no trams run, so poll far less often to save
    // radio energy; the interval is re-chosen each cycle so it flips at the
    // quiet-hours boundary (only after NTP sync — else isQuietHours() is false).
    if (backoff == 0) {
      const uint32_t base = (clock_ && clock_->isQuietHours())
                                ? QUIET_POLL_INTERVAL_MS
                                : POLL_INTERVAL_MS;
      wait = base + (uint32_t)random(0, JITTER_MS + 1);
    } else {
      wait = backoff + (uint32_t)random(0, JITTER_MS + 1);
    }
    vTaskDelay(pdMS_TO_TICKS(wait));
  }
}

// =============================================================================
// IDepartureProvider — read-only snapshot, mutex-guarded (never blocks on net)
// =============================================================================
int DepartureService::getDepartures(Departure* out, int max) {
  if (!out || max <= 0) return 0;
  int n = 0;
  if (snapMutex_ && xSemaphoreTake(snapMutex_, portMAX_DELAY) == pdTRUE) {
    n = (count_ < max) ? count_ : max;
    for (int i = 0; i < n; ++i) out[i] = snapshot_[i];
    xSemaphoreGive(snapMutex_);
  }
  return n;
}

uint32_t DepartureService::lastUpdateMs() {
  uint32_t v = 0;
  if (snapMutex_ && xSemaphoreTake(snapMutex_, portMAX_DELAY) == pdTRUE) {
    v = lastUpdateMs_;
    xSemaphoreGive(snapMutex_);
  }
  return v;
}

bool DepartureService::isStale() {
  bool stale = true;  // before the first success, treat as stale
  if (snapMutex_ && xSemaphoreTake(snapMutex_, portMAX_DELAY) == pdTRUE) {
    if (gotData_) stale = elapsed(lastUpdateMs_, millis()) > STALE_AFTER_MS;
    xSemaphoreGive(snapMutex_);
  }
  return stale;
}

bool DepartureService::isOnline() {
  bool v = false;
  if (snapMutex_ && xSemaphoreTake(snapMutex_, portMAX_DELAY) == pdTRUE) {
    v = online_;
    xSemaphoreGive(snapMutex_);
  }
  return v;
}

#endif  // !KVB_NATIVE_TEST
