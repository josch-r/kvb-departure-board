// =============================================================================
// DepartureService.h — the non-blocking fetch service (§6.2). Implements the
// UI-facing IDepartureProvider snapshot.
//
// CONTRACT:
//  - begin() starts a FreeRTOS task PINNED TO CORE 0 (8 KB stack — mbedTLS is
//    hungry). The task: wait poll interval -> HTTPS GET (stream + Filter) ->
//    parseDepartures() into scratch -> take mutex -> publish snapshot + update
//    lastUpdate/online/stale -> give mutex -> delay (backoff/jitter).
//  - Reuses ONE WiFiClientSecure/HTTPClient across polls (heap discipline §6.5).
//  - Soft-fails on every network/parse error: keeps last-good + advances stale,
//    never blanks; backoff 5s->10s->20s->40s capped at MAX_BACKOFF_MS, reset on
//    success; never gives up. WiFi has its own small state machine.
//  - The IDepartureProvider getters read the snapshot UNDER THE MUTEX so the UI
//    never blocks on the network.
//
// Phase A: header + stub. Real task/fetch logic is Phase B (§10 Group 1).
// =============================================================================
#pragma once

#if !defined(KVB_NATIVE_TEST)

#include <stdint.h>
#include "IDepartureProvider.h"
#include "Types.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

class Clock;  // forward decl; the fetch task reads isQuietHours() to throttle polling

class DepartureService : public IDepartureProvider {
public:
  DepartureService() = default;

  // Start the core-0 fetch task. Call once in setup() after WiFi has been
  // configured (the task drives connect/reconnect itself). `clock` may be null;
  // when provided, the task polls less often during quiet hours.
  void begin(Clock* clock);

  // ---- IDepartureProvider (read-only snapshot, mutex-guarded) -----------
  int      getDepartures(Departure* out, int max) override;
  uint32_t lastUpdateMs() override;
  bool     isStale() override;
  bool     isOnline() override;

private:
  // FETCH_LIMIT lives in config.h; we mirror its value here so this header
  // doesn't force every includer to pull config.h. Declared BEFORE the array
  // that uses it (in-class array bounds need the constant already visible).
  static constexpr int FETCH_LIMIT_GUARD = 8;  // must match config.h FETCH_LIMIT

  // ---- WiFi link state machine (§3) -------------------------------------
  enum class WifiState { Down, Connecting, Connected };

  // FreeRTOS entry trampoline (static -> member). `arg` is `this`.
  static void taskTrampoline(void* arg);

  // The task body: WiFi connect/reconnect + poll/backoff loop (never returns).
  void runFetchLoop();

  // Drive the WiFi state machine one step; returns true when CONNECTED.
  bool serviceWifi(uint32_t nowMs);

  // Perform one HTTPS GET + stream-parse into `scratch`. Returns the parsed
  // count (>=0) on success, or -1 on any soft failure (non-200/non-JSON/parse).
  // Writes the publishable rows into `scratch[0..return)`.
  int fetchOnce(Departure* scratch, int maxOut);

  // Publish `n` rows from `scratch` into the snapshot under the mutex and stamp
  // lastUpdateMs_. Called only on a successful fetch (soft-fail keeps last-good).
  void publish(const Departure* scratch, int n, uint32_t nowMs);

  // ---- Shared snapshot (written by the task, read by the UI) ------------
  // Guarded by snapMutex_. The getters take it briefly and copy out; they never
  // touch the network so the UI loop never blocks.
  SemaphoreHandle_t snapMutex_ = nullptr;
  Departure snapshot_[FETCH_LIMIT_GUARD];
  int       count_        = 0;
  uint32_t  lastUpdateMs_ = 0;   // millis() of last SUCCESSFUL fetch (0 = none)
  bool      gotData_      = false;  // true once a fetch has ever succeeded
  bool      online_       = false;  // WiFi up AND a recent fetch succeeded

  // ---- Reused network objects (heap discipline §6.5) --------------------
  // Allocated once in begin() and reused across every poll to avoid 24/7 heap
  // fragmentation. Only the fetch task touches these.
  WiFiClientSecure* tls_  = nullptr;
  HTTPClient        http_;

  // Time-of-day source for poll throttling (read-only, may be null). The fetch
  // task calls clock_->isQuietHours() to pick the post-fetch delay.
  Clock* clock_ = nullptr;

  TaskHandle_t task_ = nullptr;
};

#endif  // !KVB_NATIVE_TEST
