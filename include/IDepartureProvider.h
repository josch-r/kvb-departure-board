// =============================================================================
// IDepartureProvider.h — read-only departure snapshot for the UI (§6.1, §6.2).
//
// CONTRACT:
//  - This is the UI-facing read side of DepartureService. The actual HTTPS
//    fetch + parse runs on a dedicated FreeRTOS task pinned to core 0; it
//    publishes into a mutex-guarded snapshot. Every method here reads that
//    snapshot UNDER THE MUTEX and returns quickly — the UI NEVER blocks on the
//    network.
//  - All methods are safe to call from the UI/loop thread at any time.
//  - On any fetch/parse failure the implementation keeps the last-good data and
//    advances the stale state; it does NOT blank. So getDepartures() may return
//    stale-but-valid rows while isStale() reports true.
// =============================================================================
#pragma once

#include <stdint.h>
#include "Types.h"

class IDepartureProvider {
public:
  virtual ~IDepartureProvider() = default;

  // Copy up to `max` departures (soonest first) into `out`. Returns the number
  // copied (0..max). Reads the shared snapshot under the mutex. Never blocks on
  // the network. `out` must hold at least `max` Departure entries.
  virtual int getDepartures(Departure* out, int max) = 0;

  // millis() timestamp of the last SUCCESSFUL fetch+parse (0 if none yet).
  // Compare against millis() via elapsed() for staleness/age.
  virtual uint32_t lastUpdateMs() = 0;

  // true if (now - lastUpdateMs) > STALE_AFTER_MS, i.e. data may be outdated.
  // (Also true before the first successful fetch.)
  virtual bool isStale() = 0;

  // true if the WiFi link + last fetch are healthy enough to trust live data.
  // false drives the "Kein WLAN" / "Keine Verbindung" states.
  virtual bool isOnline() = 0;
};
