// =============================================================================
// Theme.h — the two concrete Theme definitions (BUILD_PROMPT.md §4.3).
//
// Colors are the EXACT hex from §4.3, converted to RGB565 via
// TFT_eSPI::color565(). These are only meaningful on the device build (they
// pull TFT_eSPI), so the whole module is compiled out of the native test.
//
//   themeModern() — 🔵 default: navy zebra-striped bg, all-white text, plain "9".
//   themeAmber()  — 🟠 classic: black bg, amber text, bold-text "9" (no badge).
//
// Font handles are left nullptr here; Display assigns the loaded GFXFF fonts at
// runtime (see src/fonts/). hasBadge selects the Modern badge vs Amber text "9".
// =============================================================================
#pragma once

#include "Types.h"

#if !defined(KVB_NATIVE_TEST)
// Build a Theme with the Modern (default) palette. Returns by value (POD).
Theme themeModern();

// Build a Theme with the Amber (classic dot-matrix) palette.
Theme themeAmber();

// Convenience: return themeModern()/themeAmber() by THEME_* id (config.h).
Theme themeById(uint8_t id);
#endif
