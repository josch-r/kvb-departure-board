// =============================================================================
// Touch.h — concrete XPT2046 raw-touch driver implementing ITouch (§5).
//
// CONTRACT:
//  - Reads the XPT2046 on its OWN VSPI bus. begin order is load-bearing:
//      touchSPI.begin(25 /*SCLK*/, 39 /*MISO,in-only*/, 32 /*MOSI*/, 33 /*CS*/);
//      ts.begin(touchSPI); ts.setRotation(ROTATION);
//  - RAW touch only (no calibration). update() runs a small state machine that
//    derives: a wake edge (any fresh touch) and a long-press (>= LONGPRESS_MS).
//  - The FIRST touch after a wake is swallowed here and NOT reported as a
//    long-press gesture (so a wake-tap can't also toggle the theme).
//
// Phase A: header + stub. Real XPT2046 reads + state machine are Phase B (Grp 3).
// =============================================================================
#pragma once

#if !defined(KVB_NATIVE_TEST)

#include <stdint.h>
#include <XPT2046_Touchscreen.h>
#include <SPI.h>
#include "ITouch.h"

class Touch : public ITouch {
public:
  Touch() = default;

  void begin() override;
  void update(uint32_t nowMs) override;
  bool pressed() override;
  bool consumeLongPress() override;
  bool consumeWakeEvent() override;

  // Pin constants (CYD touch on VSPI). See RESEARCH.md §1.
  // NB: named T_* (not PIN_*) on purpose — TFT_eSPI's User_Setup_Select.h
  // #defines PIN_MISO/PIN_MOSI as macros, which would clobber PIN_* members in
  // any TU that includes both headers (e.g. main.cpp).
  static constexpr int T_CLK  = 25;
  static constexpr int T_MISO = 39;  // input-only
  static constexpr int T_MOSI = 32;
  static constexpr int T_CS   = 33;
  static constexpr int T_IRQ  = 36;  // input-only

private:
  SPIClass            touchSPI_{VSPI};
  XPT2046_Touchscreen ts_{T_CS, T_IRQ};

  bool     pressed_       = false;  // current debounced press state
  bool     longFired_     = false;  // long-press already evaluated this press
  bool     swallowNext_   = false;  // this press is a wake-tap: suppress gesture
  uint32_t pressStartMs_  = 0;      // when the current press began (hold timing)
  uint32_t lastTouchMs_   = 0;      // last tick the panel read as touched

  bool     longPressLatch_ = false; // one-shot, cleared by consumeLongPress()
  bool     wakeLatch_      = false; // one-shot, cleared by consumeWakeEvent()
};

#endif  // !KVB_NATIVE_TEST
