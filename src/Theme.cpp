// =============================================================================
// Theme.cpp — the two Theme palettes (BUILD_PROMPT.md §4.3).
//
// RGB565 is derived from the exact §4.3 hex via TFT_eSPI::color565(R,G,B), as
// the spec requires (gotcha §11.12). Device-only (TFT_eSPI dependency).
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "Theme.h"
#include "config.h"
#include <stdint.h>

// RGB888 -> RGB565. In TFT_eSPI 2.5.43 color565() is a NON-static member (it
// needs an instance), but Theme construction is instance-free. This uses the
// IDENTICAL bit-packing TFT_eSPI::color565() performs, so the on-screen color
// matches exactly while keeping Theme.cpp free of a TFT_eSPI object (§4.3:
// "derive 565 from the hex"). Verified equal to tft.color565(r,g,b).
static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// ---- 🔵 Modern (default) — authentic KVB DFI platform sign ---------------
// All-white text on a two-tone navy ZEBRA-striped background, no colored line
// badge (the line number is plain white) — matching the real KVB display.
// Stripe A (even rows) #3840A0 · Stripe B (odd rows) #20205C · Header band
// #181848 darkest navy · Text #FFFFFF · " Min"/scheduled #BCC4E8 light grey ·
// "Sofort" white (same as the rest, like the real sign) · stale dot #ED1C24 red.
// Stripe blues were sampled directly from a photo of the live KVB sign.
Theme themeModern() {
  Theme t{};
  t.id         = THEME_MODERN;
  t.name       = "Modern";
  t.bg         = rgb(0x38, 0x40, 0xA0);  // light navy stripe (even rows)
  t.bgAlt      = rgb(0x20, 0x20, 0x5C);  // dark navy stripe (odd rows)
  t.header     = rgb(0x18, 0x18, 0x48);  // darkest navy header band
  t.headerText = rgb(0xFF, 0xFF, 0xFF);  // white stop name + clock
  t.primary    = rgb(0xFF, 0xFF, 0xFF);  // white destination / line "9" / minutes
  t.secondary  = rgb(0xBC, 0xC4, 0xE8);  // light lavender-grey: " Min", scheduled, messages
  t.accent     = rgb(0xFF, 0xFF, 0xFF);  // "Sofort" — white, same as the rest (per the real sign)
  t.badgeFill  = rgb(0x38, 0x40, 0xA0);  // unused (hasBadge == false)
  t.badgeText  = rgb(0xFF, 0xFF, 0xFF);  // white "9" (plain text, no badge box)
  t.staleDot   = rgb(0xED, 0x1C, 0x24);  // red dot — visible on the navy header
  t.hasBadge   = false;                  // no colored badge — plain white line number
  t.fontHeader = t.fontDest = t.fontMinutes = t.fontBadge = nullptr;
  return t;
}

// ---- 🟠 Amber (classic dot-matrix) -------------------------------------
// Background #000000 · Header #000000 (amber text) · Primary #FF9500 ·
// Secondary #B36A00 · Accent (sofort/imminent) bright amber ·
// NO badge — "9" rendered as bold amber text.
Theme themeAmber() {
  Theme t{};
  t.id         = THEME_AMBER;
  t.name       = "Amber";
  t.bg         = rgb(0x00, 0x00, 0x00);
  t.bgAlt      = rgb(0x00, 0x00, 0x00);  // == bg: Amber has no zebra striping
  t.header     = rgb(0x00, 0x00, 0x00);
  t.headerText = rgb(0xFF, 0x95, 0x00);
  t.primary    = rgb(0xFF, 0x95, 0x00);
  t.secondary  = rgb(0xB3, 0x6A, 0x00);
  t.accent     = rgb(0xFF, 0xB0, 0x00);  // bright amber, solid (no blink)
  t.badgeFill  = rgb(0x00, 0x00, 0x00);  // unused (hasBadge == false)
  t.badgeText  = rgb(0xFF, 0x95, 0x00);  // "9" drawn in primary amber
  t.staleDot   = rgb(0xB3, 0x6A, 0x00);  // dim amber — unchanged from before (was secondary)
  t.hasBadge   = false;
  t.fontHeader = t.fontDest = t.fontMinutes = t.fontBadge = nullptr;
  return t;
}

Theme themeById(uint8_t id) {
  return (id == THEME_AMBER) ? themeAmber() : themeModern();
}

#endif  // !KVB_NATIVE_TEST
