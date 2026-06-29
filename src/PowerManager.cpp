// =============================================================================
// PowerManager.cpp — owns the backlight (GPIO 21) + quiet hours + wake (§5).
//
// LOAD-BEARING (gotcha §11.4): GPIO 21 is driven only here, via LEDC, attached
// AFTER Display::begin()/tft.init(). TFT_BL / TFT_BACKLIGHT_ON are NOT defined,
// so TFT_eSPI never fights this PWM.
//
// Brightness policy (evaluated every update()):
//   * a touch-to-wake hold is active  -> BRIGHT_LEVEL until WAKE_TIMEOUT_MS,
//     then fall through to the base level;
//   * else the base level = quiet hours ? (QUIET_OFF ? 0 : QUIET_DIM_LEVEL)
//                                       : BRIGHT_LEVEL.
// Quiet hours depend on NTP: while unsynced Clock::isQuietHours() returns false,
// so we stay bright and flip the instant the clock syncs (§5).
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "PowerManager.h"
#include "Clock.h"
#include "config.h"
#include "Util.h"   // elapsed() — rollover-safe millis() deltas
#include <Arduino.h>

static constexpr int BL_PIN     = 21;     // backlight, active HIGH (owned here)
static constexpr int LEDC_FREQ  = 5000;   // PWM frequency (Hz)
static constexpr int LEDC_BITS  = 8;      // 8-bit duty -> level range 0..255

// Resting backlight level for the current time-of-day, ignoring any wake hold.
uint8_t PowerManager::baseLevel() const {
  // Unsynced clock -> isQuietHours() is false -> BRIGHT_LEVEL (stay bright).
  const bool quiet = clock_ && clock_->isQuietHours();
  if (!quiet) return BRIGHT_LEVEL;
  return (QUIET_MODE == QUIET_OFF) ? 0 : QUIET_DIM_LEVEL;
}

void PowerManager::begin(Clock* clock) {
  clock_ = clock;
  // 3-arg LEDC API (Arduino core 2.x). MUST run AFTER Display::begin()/tft.init()
  // so TFT_eSPI has finished poking the panel before LEDC takes GPIO 21.
  ledcSetup(LEDC_CHANNEL, LEDC_FREQ, LEDC_BITS);
  ledcAttachPin(BL_PIN, LEDC_CHANNEL);
  // Come up at the resting level for "now" (bright while the clock is unsynced).
  setBrightness(baseLevel());
}

void PowerManager::update(uint32_t nowMs) {
  // Expire an active wake hold once WAKE_TIMEOUT_MS has elapsed (rollover-safe).
  if (waking_ && elapsed(wakeAt_, nowMs) >= WAKE_TIMEOUT_MS) {
    waking_ = false;
  }

  // While a wake hold is active, force full brightness; otherwise track the
  // time-of-day base level so a quiet-hours transition (or NTP first-sync)
  // applies immediately without any extra event.
  const uint8_t target = waking_ ? BRIGHT_LEVEL : baseLevel();
  if (target != level_) setBrightness(target);
}

void PowerManager::wake(uint32_t nowMs) {
  // Touch-to-wake: full brightness, held for WAKE_TIMEOUT_MS from now. Harmless
  // (and intended) to call even when already bright — it just (re)arms the hold,
  // so any touch refreshes the window. update() reverts once it expires.
  waking_ = true;
  wakeAt_ = nowMs;
  if (level_ != BRIGHT_LEVEL) setBrightness(BRIGHT_LEVEL);
}

void PowerManager::setBrightness(uint8_t level) {
  level_ = level;
  ledcWrite(LEDC_CHANNEL, level);  // active HIGH: duty == perceived brightness
}

#endif  // !KVB_NATIVE_TEST
