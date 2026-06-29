// =============================================================================
// DepartureParser.h — the PURE, host-testable JSON parser (§3, §6.1).
//
// CONTRACT (the one runtime behavior provable offline):
//   int parseDepartures(const char* json, Departure* out, int maxOut);
//
//  - NO Arduino / network dependencies (uses only ArduinoJson + Util.h), so the
//    native (host) test links it directly.
//  - Returns: -1 on JSON deserialization error (caller: soft failure);
//             0 if "departureList" is null/absent (valid "no departures");
//             else the count written to out[0..n) (n <= maxOut), sorted by
//             countdownMin ascending.
//  - Filtering rules (§3): keep only servingLine.number=="9"; FLAG cancelled
//    trips (realtimeTripStatus TRIP_CANCELLED/STOP_CANCELLED OR delay=="-9999")
//    via Departure::cancelled — they are KEPT, not dropped; skip rows with
//    absent/empty countdown; realtime = (delay present && !=-9999 && !cancelled).
//  - Copies `direction` into Departure::dest with utf8BoundedCopy().
//
// NOTE: the full unit test feeds the §3 sample JSON plus cancelled-trip fixtures
// that must be KEPT and flagged (Departure::cancelled), and asserts sort order
// (BUILD_PROMPT.md §10 Group 1).
// =============================================================================
#pragma once

#include "Types.h"

int parseDepartures(const char* json, Departure* out, int maxOut);
