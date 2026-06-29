// =============================================================================
// Clock.cpp — NTP-backed local time + quiet-hours predicate (§5, §6.1).
//
// Thin wrapper over the ESP32 SNTP/time facilities: configTzTime() kicks off an
// asynchronous sync against the configured pool; getLocalTime() returns the
// DST-correct Berlin wall clock once a real time has arrived. Departures do NOT
// use this — the server `countdown` is authoritative — so the clock only feeds
// the header time and quiet-hours scheduling.
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "Clock.h"
#include "config.h"

#include <Arduino.h>

// NTP servers (BUILD_PROMPT §7). Cloudflare is a fast secondary; the pool is the
// primary. configTzTime accepts up to three; two is plenty.
static const char* kNtp1 = "pool.ntp.org";
static const char* kNtp2 = "time.cloudflare.com";

// Anything before this epoch means SNTP has not delivered a real time yet (the
// RTC powers up around 1970). ~2021-01-01 is a comfortable "is it set?" floor.
static constexpr time_t kSyncedEpochFloor = 1609459200;  // 2021-01-01T00:00:00Z

void Clock::begin() {
  // Apply TZ_STRING (Europe/Berlin, DST rules baked in) and start the async SNTP
  // client. Non-blocking: the first sync lands a few hundred ms to seconds later;
  // callers poll synced()/localTime() and hide the clock until then (§4.2).
  configTzTime(TZ_STRING, kNtp1, kNtp2);
}

bool Clock::localTime(struct tm& out) {
  // 0 ms timeout: never block the UI thread. getLocalTime() returns false while
  // the clock is still at its 1970 power-up value; once SNTP has set the system
  // time it returns the broken-down LOCAL (Berlin) time.
  if (!getLocalTime(&out, 0)) return false;

  // Defend against getLocalTime() reporting success on a not-yet-set clock on
  // some cores: require a plausible (post-2021) year before declaring synced.
  if (out.tm_year + 1900 < 2021) return false;

  synced_ = true;  // latch: once we have ever seen a real time, stay synced
  return true;
}

bool Clock::synced() {
  if (synced_) return true;
  // Lazily latch on the first real time so synced() works even if the caller
  // polls it before ever calling localTime().
  struct tm t;
  return localTime(t);
}

bool Clock::isQuietHours() {
  struct tm t;
  if (!localTime(t)) return false;  // unsynced -> stay bright (§5)

  const int h = t.tm_hour;  // 0..23 local

  // Window [QUIET_START_H, QUIET_END_H). When START > END the window wraps past
  // midnight (e.g. 23..6 => quiet if h >= 23 OR h < 6). When START < END it is a
  // normal same-day window. START == END means "never quiet".
  if (QUIET_START_H == QUIET_END_H) return false;
  if (QUIET_START_H < QUIET_END_H) {
    return h >= QUIET_START_H && h < QUIET_END_H;
  }
  return h >= QUIET_START_H || h < QUIET_END_H;
}

#endif  // !KVB_NATIVE_TEST
