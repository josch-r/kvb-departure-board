// =============================================================================
// config.h — committed build-time configuration for the KVB Departure Board.
//
// These are REAL values (BUILD_PROMPT.md §8), not examples. WiFi credentials
// live in secrets.h (git-ignored); everything tunable-without-secrets is here.
//
// Items the human confirms on-device (BUILD_PROMPT.md §13):
//   - ROTATION (1 normal / 3 upside-down)
//   - QUIET_START_H..QUIET_END_H window and QUIET_MODE (DIM vs OFF)
// =============================================================================
#pragma once

// ---- Theme identifiers --------------------------------------------------
// Used by DEFAULT_THEME and by Settings (NVS). Keep these stable: changing
// the numeric values would invalidate a persisted theme choice.
#define THEME_MODERN 0
#define THEME_AMBER  1

// ---- Quiet-hours behavior modes ----------------------------------------
#define QUIET_OFF 0  // screen fully off (backlight level 0) during quiet hours
#define QUIET_DIM 1  // screen dimmed to QUIET_DIM_LEVEL during quiet hours

// ---- Data source (KVB / EFA) -------------------------------------------
#define STOP_ID          "de:05315:13122"  // Weyertal (Köln Sülz), line 9 only
#define EFA_HOST         "efa.vrr.de"
#define USER_AGENT       "KVB-CYD/1.0 (ESP32)"
#define FETCH_LIMIT      8                  // departures requested from the API
#define ROW_COUNT        4                  // departures shown on screen

// ---- Polling / staleness (all milliseconds) ----------------------------
#define POLL_INTERVAL_MS 45000
#define JITTER_MS        5000
#define MAX_BACKOFF_MS   45000
#define STALE_AFTER_MS   (2 * POLL_INTERVAL_MS)  // ~90 s
// During quiet hours the screen is dimmed/off and few/no trams run, so poll far
// less often to save WiFi-radio energy. Recomputed after each fetch, so the
// cadence flips on the next cycle when crossing the quiet-hours boundary.
#define QUIET_POLL_INTERVAL_MS (5 * 60 * 1000)   // 5 min while in quiet hours

// ---- UI / theme ---------------------------------------------------------
#define DEFAULT_THEME    THEME_MODERN

// ---- Touch / power ------------------------------------------------------
#define LONGPRESS_MS     1500   // hold >= this anywhere to toggle theme
#define WAKE_TIMEOUT_MS  30000  // brightness hold after a touch during quiet hours

// ---- Energy: WiFi modem-sleep + CPU clock -------------------------------
// WIFI_POWER_SAVE lets the radio nap between DTIM beacons (WiFi.setSleep). The
// added latency is irrelevant for a 45 s / 5 min poller. CPU_MHZ downclocks the
// cores at boot to cut idle power; 80 MHz is the WiFi-capable minimum. Set
// CPU_MHZ to 0 to leave the default 240 MHz.
#define WIFI_POWER_SAVE  1
#define CPU_MHZ          80

// ---- Quiet hours --------------------------------------------------------
#define QUIET_START_H    23     // local hour [0..23] quiet hours begin
#define QUIET_END_H      6      // local hour [0..23] quiet hours end
#define QUIET_MODE       QUIET_DIM  // or QUIET_OFF
#define QUIET_DIM_LEVEL  20     // backlight level (of 255) when dimmed
#define BRIGHT_LEVEL     255    // backlight level (of 255) when bright

// ---- Auto-brightness (ambient LDR on GPIO 34) — TRIED & REMOVED ---------
// We evaluated driving the backlight from the on-board photoresistor (GT36516,
// front of the board, GPIO 34). It does NOT work on this CYD: the LDR sits in a
// 1 MΩ divider (R15 to 3V3, R19 ∥ LDR to GND), so in normal room light the node
// is ~0.015 V — BELOW the ESP32 ADC floor — and reads a flat 0 (no usable daytime
// range). Worse, stray noise on that high-impedance node intermittently pulsed
// the backlight. Night dimming is handled by the quiet-hours schedule above.

// ---- Display ------------------------------------------------------------
#define ROTATION         1      // landscape; 3 if mounted upside-down

// ---- Time / NTP ---------------------------------------------------------
#define TZ_STRING        "CET-1CEST,M3.5.0/2,M10.5.0/3"  // Europe/Berlin, DST-correct
