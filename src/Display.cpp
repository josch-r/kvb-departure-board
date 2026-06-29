// =============================================================================
// Display.cpp — owns the TFT_eSPI panel, the active Theme, and the single
// pre-allocated row Sprite (§6.1, §6.5, §10 Group 2).
//
// begin(): tft.init() + setRotation(ROTATION) + themed fill + the ONE row-height
// Sprite allocation (no PSRAM => no full-screen buffer). Runs in setup() BEFORE
// PowerManager attaches the backlight on GPIO 21 (gotcha §11.4).
//
// Also provides the color565 helpers (derive RGB565 from §4 hex, gotcha §11.12)
// and the small draw helpers DepartureScreen composes its layout from. ONLY the
// UI/loop thread constructs and uses Display.
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "Display.h"
#include "Fonts.h"
#include "config.h"

// Assign the loaded GFXFF handles into a theme (called for every theme swap so
// both Modern and Amber get the real fonts). Centralized here.
static void attachFonts(Theme& t) {
  t.fontHeader  = Fonts::header();
  t.fontDest    = Fonts::dest();
  t.fontMinutes = Fonts::minutes();
  t.fontBadge   = Fonts::badge();
}

void Display::begin() {
  theme_ = themeModern();        // default until Settings/PowerManager override
  attachFonts(theme_);
  tft_.init();
  tft_.setRotation(ROTATION);
  tft_.fillScreen(theme_.bg);
  // One pre-allocated row-height Sprite (no PSRAM => no full-screen buffer).
  // DISPLAY_W wide x DISPLAY_ROW_H tall (landscape). The screen composes rows
  // into this Sprite off-screen, then pushes it for flicker-free repaints.
  rowSprite_.setColorDepth(16);
  rowSprite_.createSprite(DISPLAY_W, DISPLAY_ROW_H);
}

void Display::setTheme(const Theme& t) {
  theme_ = t;
  attachFonts(theme_);  // keep the GFXFF handles populated across theme swaps
  // The full repaint is driven by ScreenManager (it calls render(true) on the
  // active screen after a theme swap); Display only owns the palette + fonts.
}

uint16_t Display::color565(uint32_t hex) {
  return color565((uint8_t)(hex >> 16), (uint8_t)(hex >> 8), (uint8_t)hex);
}

uint16_t Display::color565(uint8_t r, uint8_t g, uint8_t b) {
  // Identical bit-packing to TFT_eSPI::color565() (verified), so the on-screen
  // color matches exactly without needing a live TFT instance at call sites.
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void Display::fillBackground() {
  tft_.fillScreen(theme_.bg);
}

void Display::drawHeaderBar() {
  // Dark-navy header band on Modern (header != bg); on Amber the header equals the
  // black background, so this is effectively a no-op band — drawn anyway so the
  // header strip is always cleared to a known color before text lands on it.
  tft_.fillRect(0, 0, DISPLAY_W, HEADER_H, theme_.header);
}

#endif  // !KVB_NATIVE_TEST
