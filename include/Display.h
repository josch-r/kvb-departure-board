// =============================================================================
// Display.h — owns the TFT_eSPI instance, the theme, and the shared row Sprite.
//
// CONTRACT (§6.1, §6.5):
//  - ONLY the UI/loop thread touches the TFT. Display is constructed and used
//    from that thread exclusively.
//  - tft.init() runs here; the backlight (GPIO 21) is NOT owned here — it is
//    LEDC-driven by PowerManager AFTER init (gotcha §11.4). No TFT_BL flag.
//  - Exactly ONE row-height Sprite is pre-allocated once (no PSRAM => no
//    full-screen buffer) and reused for flicker-free row repaints (§6.5).
//  - Holds the active Theme and assigns the loaded GFXFF fonts into it.
//  - Provides the color565 helpers (§4 hex -> RGB565) and the small draw
//    helpers (background fill, header bar) that DepartureScreen composes from.
// =============================================================================
#pragma once

#if !defined(KVB_NATIVE_TEST)

#include <TFT_eSPI.h>
#include <stdint.h>
#include "Theme.h"

// ---- Screen geometry (landscape 320x240, §4.1) --------------------------
// rotation 1/3 => 320 wide x 240 tall. Header is a 36 px bar; the remaining
// 204 px holds ROW_COUNT (=4) rows of 51 px each (36 + 4*51 = 240). The single
// shared Sprite is sized DISPLAY_W x DISPLAY_ROW_H and reused per row.
static constexpr int16_t DISPLAY_W     = 320;
static constexpr int16_t DISPLAY_H     = 240;
static constexpr int16_t HEADER_H      = 36;
static constexpr int16_t DISPLAY_ROW_H = 51;

class Display {
public:
  Display() = default;

  // tft.init(), setRotation(ROTATION), fill background, allocate the shared row
  // Sprite once. Call in setup() BEFORE PowerManager attaches the backlight.
  void begin();

  // Swap the active theme (Modern <-> Amber). The caller (ScreenManager) drives
  // the subsequent full repaint of the active screen.
  void setTheme(const Theme& t);
  const Theme& theme() const { return theme_; }

  // ---- Color helpers (§4.3 / gotcha §11.12) -----------------------------
  // Derive RGB565 from §4 hex. Both forms match TFT_eSPI::color565() exactly.
  static uint16_t color565(uint32_t hex);              // 0xRRGGBB
  static uint16_t color565(uint8_t r, uint8_t g, uint8_t b);

  // ---- Draw helpers screens compose from (UI thread only) ----------------
  // Clear the whole screen to the active theme background.
  void fillBackground();
  // Paint the header bar (dark-navy band on Modern; black band on Amber).
  void drawHeaderBar();

  // Raw access for screens that need the panel directly (UI thread only).
  TFT_eSPI&  tft()    { return tft_; }
  TFT_eSprite& rowSprite() { return rowSprite_; }

private:
  TFT_eSPI    tft_;
  TFT_eSprite rowSprite_{&tft_};  // single pre-allocated row Sprite
  Theme       theme_{};
};

#endif  // !KVB_NATIVE_TEST
