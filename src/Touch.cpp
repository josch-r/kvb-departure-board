// =============================================================================
// Touch.cpp — concrete XPT2046 raw-touch driver implementing ITouch (§5).
//
// Reads the XPT2046 on its OWN VSPI bus (begin order is load-bearing). RAW
// touch only — no pixel calibration in v1. update() runs a small edge/hold
// state machine that derives exactly two signals for the rest of the firmware:
//
//   * a WAKE edge   — emitted on every fresh press; PowerManager turns it into
//                     touch-to-wake (idempotent when the screen is already on).
//   * a LONG-PRESS  — emitted once when a press is held >= LONGPRESS_MS and that
//                     press is NOT a wake-tap; the UI maps it to a theme toggle.
//
// "First touch after a wake is swallowed" (gotcha §5): we cannot see the
// backlight state from here, but a wake only matters after the display has been
// idle long enough to have dimmed/reverted (WAKE_TIMEOUT_MS). So a fresh press
// that follows >= WAKE_TIMEOUT_MS of no-touch is treated as a wake-tap and its
// long-press is suppressed; presses made while the user is actively
// interacting (within the window) toggle directly, per §5. This keeps the swallow
// logic self-contained and consistent with the loop() wiring in main.cpp, which
// consumes the wake and long-press events independently each tick.
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "Touch.h"
#include "config.h"
#include "Util.h"   // elapsed() — rollover-safe millis() deltas

// Debounce: ignore a release blip shorter than this so a single contact does
// not flicker pressed->released->pressed and spuriously re-arm a wake-tap. The
// XPT2046 library already rate-limits and pressure-thresholds reads; this guards
// the release edge specifically. Kept well under LONGPRESS_MS.
static constexpr uint32_t RELEASE_DEBOUNCE_MS = 40;

void Touch::begin() {
  // begin order is load-bearing (RESEARCH.md §1): SCLK, MISO(in-only), MOSI, CS.
  touchSPI_.begin(T_CLK, T_MISO, T_MOSI, T_CS);
  ts_.begin(touchSPI_);
  ts_.setRotation(ROTATION);

  // Seed the activity timestamp so the very first touch after boot counts as a
  // wake-tap (the display comes up bright, and a power-on contact must not also
  // toggle the theme). lastTouchMs_ stays 0 until the first contact, which is
  // >= WAKE_TIMEOUT_MS behind any plausible nowMs.
  lastTouchMs_ = 0;
}

void Touch::update(uint32_t nowMs) {
  // ts_.touched() is the debounced, pressure-thresholded raw read; it also
  // services the T_IRQ line internally. RAW only — we never map to pixels.
  const bool rawTouch = ts_.touched();

  if (rawTouch) {
    if (!pressed_) {
      // ---- fresh press edge ------------------------------------------------
      pressed_     = true;
      longFired_   = false;
      wakeLatch_   = true;   // every fresh press asks PowerManager to wake
      // A wake-tap is the first touch after the panel has been idle long enough
      // for the display to have reverted (>= WAKE_TIMEOUT_MS since last
      // contact). Such a press is swallowed for gesture purposes so a wake can't
      // also toggle the theme; presses made while actively interacting are not.
      swallowNext_  = (elapsed(lastTouchMs_, nowMs) >= WAKE_TIMEOUT_MS);
      pressStartMs_ = nowMs;  // start hold timing for long-press detection
    } else if (!longFired_ && elapsed(pressStartMs_, nowMs) >= LONGPRESS_MS) {
      // ---- held past the long-press threshold (fires exactly once) ---------
      longFired_ = true;                  // evaluate this press only once
      if (!swallowNext_) longPressLatch_ = true;  // real gesture -> theme toggle
    }
    lastTouchMs_ = nowMs;   // most-recent contact; drives the idle/wake gap
  } else if (pressed_) {
    // Candidate release. Debounce a brief contact dropout: only treat it as a
    // real release once the panel has stayed up for RELEASE_DEBOUNCE_MS, so a
    // single hold doesn't flicker and spuriously re-arm a wake-tap.
    if (elapsed(lastTouchMs_, nowMs) >= RELEASE_DEBOUNCE_MS) {
      pressed_   = false;
      longFired_ = false;
      // lastTouchMs_ now holds the last-contact time; the released gap is
      // measured from it, so the next press knows if the display had reverted.
    }
    // else: transient dropout within the debounce window -> stay "pressed".
  }
}

bool Touch::pressed() {
  return pressed_;
}

bool Touch::consumeLongPress() {
  const bool v = longPressLatch_;
  longPressLatch_ = false;  // one-shot: reading clears the latch
  return v;
}

bool Touch::consumeWakeEvent() {
  const bool v = wakeLatch_;
  wakeLatch_ = false;       // one-shot: reading clears the latch
  return v;
}

#endif  // !KVB_NATIVE_TEST
