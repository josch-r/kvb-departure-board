// =============================================================================
// ITouch.h — raw resistive-touch interface (§6.1, §5).
//
// CONTRACT:
//  - v1 uses RAW touch only — no calibration, no pixel mapping. The single
//    gesture v1 derives is a long-press (>= LONGPRESS_MS) anywhere, which
//    toggles the theme; touch-to-wake reacts to ANY touch.
//  - The concrete Touch implementation reads the XPT2046 on its own VSPI bus
//    (T_CLK 25 / T_DO/MISO 39 in-only / T_DIN/MOSI 32 / T_CS 33; IRQ 36) and
//    feeds wake + long-press detection to PowerManager.
//  - update() must be polled every loop. The FIRST touch after a wake is
//    consumed by the wake and is NOT reported as a gesture (swallowed here).
// =============================================================================
#pragma once

#include <stdint.h>

class ITouch {
public:
  virtual ~ITouch() = default;

  // Initialize the touch SPI bus and controller. Call once in setup().
  virtual void begin() = 0;

  // Poll the controller. Call once per loop iteration with millis(). Drives the
  // internal press/long-press/edge state machine.
  virtual void update(uint32_t nowMs) = 0;

  // true while the panel is currently being pressed (raw, debounced).
  virtual bool pressed() = 0;

  // true exactly once when a press has been held >= LONGPRESS_MS and qualifies
  // as a theme-toggle gesture (i.e. not swallowed by a wake). One-shot: reading
  // it clears the latch.
  virtual bool consumeLongPress() = 0;

  // true exactly once on a fresh touch edge that should wake the display.
  // One-shot. (Used by PowerManager for touch-to-wake.)
  virtual bool consumeWakeEvent() = 0;
};
