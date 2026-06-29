// =============================================================================
// main.cpp — Phase A wiring (BUILD_PROMPT.md §6, §10 Phase C preview).
//
// This is the minimal-but-real composition root: it instantiates every module,
// wires the cross-module dependencies via the Phase-A contracts, and runs the
// correct boot order. The module bodies are Phase-A stubs; the WIRING is real
// so integration drift is caught now (per §0.1's "make Phase A compile" rule).
//
// Boot order is load-bearing:
//   1. Serial + drive the active-LOW RGB LED HIGH (off) on pins 4/16/17 (§11.11)
//   2. Display::begin()  -> tft.init() (BEFORE the backlight is attached, §11.4)
//   3. PowerManager::begin() -> LEDC on GPIO 21 (AFTER tft.init())
//   4. Touch / Clock / Settings / DepartureService::begin()
//   5. register the one screen, ScreenManager::begin() (initial full paint)
//
// Excluded from the native test target (device-only deps).
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include <Arduino.h>

#include "config.h"
#include "secrets.h"

#include "Display.h"
#include "ScreenManager.h"
#include "DepartureScreen.h"
#include "DepartureService.h"
#include "PowerManager.h"
#include "Touch.h"
#include "Clock.h"
#include "Settings.h"
#include "Util.h"
#include "Fonts.h"

// ---- Module instances (composition root) --------------------------------
static Display          display;
static DepartureService departures;   // implements IDepartureProvider
static Clock            clk;
static Settings         settings;
static PowerManager     power;
static Touch            touch;        // implements ITouch
static ScreenManager    screens;

// The one v1 screen, wired to its dependencies via the contracts.
static DepartureScreen  departureScreen(display, departures, clk);

// RGB LED is active-LOW; drive HIGH at boot so it is OFF (gotcha §11.11).
static void rgbLedOff() {
  const int rgbPins[] = {4 /*R*/, 16 /*G*/, 17 /*B*/};
  for (int p : rgbPins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, HIGH);  // HIGH == off for active-LOW LED
  }
}

void setup() {
#if CPU_MHZ
  // Downclock the cores before Serial so the UART divisor is computed for the
  // final clock (avoids a garbled monitor). 80 MHz is the WiFi-capable minimum
  // and cuts idle power; the TFT/LEDC/WiFi all still work (verify rendering).
  setCpuFrequencyMhz(CPU_MHZ);
#endif

  Serial.begin(115200);
  delay(50);
  Serial.println(F("[KVB] boot — Phase A foundation"));
#if CPU_MHZ
  Serial.printf("[KVB] CPU @ %u MHz\n", getCpuFrequencyMhz());
#endif

  rgbLedOff();

  // §4.4 acceptance: confirm the headlessly-generated GFXFF fonts cover umlauts.
  Serial.printf("[KVB] fonts cover umlauts (>=0xFC): %s\n",
                fontsCoverUmlauts() ? "yes" : "NO — check src/fonts/");

  settings.begin();

  // Display BEFORE backlight: tft.init() must run before LEDC owns GPIO 21.
  display.begin();
  display.setTheme(themeById(settings.getTheme(DEFAULT_THEME)));

  power.begin(&clk);   // LEDC on GPIO 21, after tft.init()

  touch.begin();
  clk.begin();
  departures.begin(&clk);  // starts the core-0 fetch task (throttles in quiet hours)

  screens.add(&departureScreen);
  screens.begin();     // onEnter + initial full render

  Serial.printf("[KVB] free heap: %u, largest block: %u\n",
                ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  const uint32_t now = millis();

  touch.update(now);

  // Touch-to-wake (any touch) and theme toggle (long-press) wiring. The first
  // touch after a wake is swallowed inside Touch, so a wake-tap won't toggle.
  if (touch.consumeWakeEvent()) {
    power.wake(now);
  }
  if (touch.consumeLongPress()) {
    uint8_t next = (display.theme().id == THEME_MODERN) ? THEME_AMBER : THEME_MODERN;
    settings.setTheme(next);
    display.setTheme(themeById(next));
    screens.dispatchTouch({TouchKind::LongPress, -1, -1});
  }

  power.update(now);
  screens.update(now);  // update()+render(false) if the active screen is dirty

  delay(5);  // keep the loopTask cooperative; fetch is off-thread (core 0)
}

#endif  // !KVB_NATIVE_TEST
