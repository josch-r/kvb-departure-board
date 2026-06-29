// =============================================================================
// PowerManager.h — owns the backlight (GPIO 21) + quiet hours + wake (§5).
//
// CONTRACT (load-bearing — gotcha §11.4):
//  - PowerManager OWNS GPIO 21 via LEDC. attach() runs AFTER Display::begin()
//    (i.e. after tft.init()), using the 3-arg core-2.x API:
//      ledcSetup(ch, 5000, 8); ledcAttachPin(21, ch); ledcWrite(ch, level);
//    TFT_BL / TFT_BACKLIGHT_ON are NOT defined, so TFT_eSPI never fights the PWM.
//  - Quiet hours (Clock::isQuietHours): inside -> QUIET_MODE OFF(0)/DIM
//    (QUIET_DIM_LEVEL); outside -> BRIGHT_LEVEL. Depends on NTP; while unsynced
//    stay bright and re-evaluate on first sync.
//  - Touch-to-wake: any touch during quiet hours -> full brightness for
//    WAKE_TIMEOUT_MS, then revert. The first touch after wake is swallowed
//    upstream (Touch), not dispatched as a gesture.
//  (Ambient auto-brightness via the on-board LDR was evaluated and removed — the
//   1 MΩ divider reads below the ADC floor on this board; see config.h.)
// =============================================================================
#pragma once

#if !defined(KVB_NATIVE_TEST)

#include <stdint.h>

class Clock;  // forward decl; quiet-hours evaluation needs the Clock

class PowerManager {
public:
  PowerManager() = default;

  // Configure LEDC on GPIO 21 and set the initial brightness. MUST be called
  // AFTER Display::begin() so TFT_eSPI has already run tft.init().
  void begin(Clock* clock);

  // Per-loop tick (millis()): apply quiet-hours brightness, honor an active
  // wake hold, and revert when WAKE_TIMEOUT_MS elapses.
  void update(uint32_t nowMs);

  // Trigger touch-to-wake: full brightness held for WAKE_TIMEOUT_MS.
  void wake(uint32_t nowMs);

  // Set the backlight level directly (0..255, active HIGH). Used by bring-up.
  void setBrightness(uint8_t level);

  // Current applied backlight level (0..255).
  uint8_t brightness() const { return level_; }

private:
  // Resting backlight level for the current time-of-day (quiet-hours aware),
  // ignoring any active touch-to-wake hold. BRIGHT_LEVEL while NTP is unsynced.
  uint8_t baseLevel() const;

  Clock*   clock_   = nullptr;
  uint8_t  level_   = 0;      // last applied LEDC duty (0..255)
  uint32_t wakeAt_  = 0;      // millis() when the current wake began
  bool     waking_  = false;  // true while inside a WAKE_TIMEOUT_MS hold

  static constexpr int LEDC_CHANNEL = 0;  // LEDC channel driving GPIO 21
};

#endif  // !KVB_NATIVE_TEST
