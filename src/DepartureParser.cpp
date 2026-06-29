// =============================================================================
// DepartureParser.cpp — the PURE, host-testable JSON parser (BUILD_PROMPT §3).
//
// Parses the EFA classic-JSON departureList through an ArduinoJson v7 Filter
// (only the fields we need), keeps line-9 rows, FLAGS cancelled trips (kept, not
// dropped — see Departure::cancelled), parses the precomputed `countdown`/`delay`
// minute strings, copies the direction with the UTF-8-safe bounded copy, and
// sorts ascending by countdown.
//
// Two entry points share one templated core:
//   - parseDepartures(const char* json, ...)  — the FROZEN, host-testable
//     contract (DepartureParser.h). Native unit test links this directly.
//   - parseDeparturesStream(Stream&, ...)      — device-only convenience used by
//     DepartureService so it can stream http.getStream() straight in WITHOUT
//     buffering the (large, ~10 KB) body via getString() (§3 / §6.5). Declared
//     locally by the caller; it never reaches the host target.
//
// Pure (ArduinoJson + Util.h only) for the const char* path so it compiles in
// BOTH the device and native targets.
// =============================================================================
#include "DepartureParser.h"
#include "Util.h"
#include <ArduinoJson.h>

#include <stdlib.h>  // atoi
#include <string.h>  // strcmp

// Build the §3 ArduinoJson Filter: keep only the departureList fields the parser
// reads. `realtimeTripStatus` is mandatory to detect cancellations.
static JsonDocument makeFilter() {
  JsonDocument filter;
  JsonObject d = filter["departureList"].add<JsonObject>();
  d["countdown"]              = true;
  d["realtimeTripStatus"]     = true;  // needed to detect cancellation
  d["servingLine"]["number"]    = true;
  d["servingLine"]["direction"] = true;
  d["servingLine"]["delay"]     = true;
  return filter;
}

// Insertion-sort out[0..n) ascending by countdownMin. n is tiny (<= FETCH_LIMIT,
// i.e. 8), so this is smaller and faster than qsort and is stable.
static void sortByCountdown(Departure* out, int n) {
  for (int i = 1; i < n; ++i) {
    Departure key = out[i];
    int j = i - 1;
    while (j >= 0 && out[j].countdownMin > key.countdownMin) {
      out[j + 1] = out[j];
      --j;
    }
    out[j + 1] = key;
  }
}

// Apply the §3 filtering/extraction rules to an already-deserialized document
// and fill out[0..n). Shared by both entry points. Returns the count (>= 0).
static int extractDepartures(const JsonDocument& doc, Departure* out, int maxOut) {
  JsonArrayConst list = doc["departureList"];
  if (list.isNull()) return 0;  // §3.2 — valid "no departures"

  int n = 0;
  for (JsonObjectConst dep : list) {
    if (n >= maxOut) break;

    JsonObjectConst line = dep["servingLine"];

    // §3.3 — keep only line 9 (string compare; the field is a JSON string).
    const char* number = line["number"];
    if (!number || strcmp(number, "9") != 0) continue;

    // §3.4 — detect cancelled trips (KEEP and flag them; the screen renders them
    // struck-through with "Entfällt"). Two signals: an explicit cancellation
    // status OR the sentinel delay "-9999" (cancelled on efa.vrr.de, NOT "no
    // realtime").
    const char* tripStatus = dep["realtimeTripStatus"];  // "" / null when none
    const char* delayStr = line["delay"];  // absent => scheduled-only
    const bool cancelled =
        (tripStatus && (strcmp(tripStatus, "TRIP_CANCELLED") == 0 ||
                        strcmp(tripStatus, "STOP_CANCELLED") == 0)) ||
        (delayStr && strcmp(delayStr, "-9999") == 0);

    // §3.5 — countdown is the authoritative, delay-adjusted minute value. Skip
    // the row if it is absent/empty (unknown departure time — can't place it).
    const char* countdownStr = dep["countdown"];
    if (!countdownStr || countdownStr[0] == '\0') continue;

    Departure& d = out[n];
    d.line         = 9;
    d.countdownMin = (int16_t)atoi(countdownStr);
    d.cancelled    = cancelled;

    // §3.6 — realtime iff `delay` is present AND the trip isn't cancelled, so the
    // "-9999" sentinel is never parsed as an actual delay value.
    if (!cancelled && delayStr && delayStr[0] != '\0') {
      d.realtime = true;
      d.delayMin = (int16_t)atoi(delayStr);  // may be 0 or, rarely, negative
    } else {
      d.realtime = false;
      d.delayMin = 0;
    }

    // §3.7 — copy the full direction string UTF-8-safely into dest[].
    const char* direction = line["direction"];
    utf8BoundedCopy(direction ? direction : "", d.dest, sizeof(d.dest));

    ++n;
  }

  // §3.8 — soonest first.
  sortByCountdown(out, n);
  return n;
}

// Templated deserialize-then-extract. `Src` is anything deserializeJson accepts:
// a `const char*` (host + device) or an Arduino `Stream&` (device only).
template <typename Src>
static int parseFrom(Src&& src, Departure* out, int maxOut) {
  if (!out || maxOut <= 0) return 0;

  JsonDocument filter = makeFilter();
  JsonDocument doc;
  DeserializationError err = deserializeJson(
      doc, static_cast<Src&&>(src), DeserializationOption::Filter(filter));
  if (err) return -1;  // §3.1 — caller treats as a soft failure

  return extractDepartures(doc, out, maxOut);
}

// ---- Public: FROZEN host-testable contract (DepartureParser.h) ----------
int parseDepartures(const char* json, Departure* out, int maxOut) {
  if (!json) return -1;
  return parseFrom(json, out, maxOut);
}

// ---- Public: device-only streaming entry (declared by DepartureService) -
// Guarded so it only exists on the Arduino build (the host target has no
// <Stream.h>). DepartureService forward-declares this and streams getStream().
#if !defined(KVB_NATIVE_TEST)
#include <Stream.h>
int parseDeparturesStream(Stream& stream, Departure* out, int maxOut) {
  return parseFrom(stream, out, maxOut);
}
#endif
