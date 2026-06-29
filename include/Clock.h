// =============================================================================
// Clock.h — NTP-backed local time + quiet-hours predicate (§6.1, §5).
//
// CONTRACT:
//  - Wraps configTzTime() / getLocalTime() for Europe/Berlin (TZ_STRING).
//  - Departures do NOT need this (the server `countdown` is authoritative); the
//    clock is only for the header time and quiet-hours scheduling.
//  - localTime() returns false until NTP has synced — callers MUST hide the
//    clock rather than show a wrong time (see the "NTP unsynced" state, §4.2).
//  - isQuietHours() depends on sync; while unsynced it returns false (stay
//    bright) and the result flips immediately on first sync.
// =============================================================================
#pragma once

#include <time.h>

class Clock {
public:
  Clock() = default;

  // Kick off NTP/SNTP with the configured timezone (TZ_STRING) and servers.
  // Non-blocking: sync completes asynchronously; poll synced()/localTime().
  void begin();

  // Fill `out` with the current LOCAL (Berlin, DST-correct) broken-down time.
  // Returns true only if the clock is synced; false otherwise (do not draw).
  bool localTime(struct tm& out);

  // true once NTP has provided a valid wall-clock time at least once.
  bool synced();

  // true if the current local hour is within [QUIET_START_H, QUIET_END_H)
  // treating the window as wrapping past midnight. Returns false when unsynced.
  bool isQuietHours();

private:
  bool synced_ = false;  // latched true after the first successful getLocalTime
};
