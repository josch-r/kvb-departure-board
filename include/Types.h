// =============================================================================
// Types.h — shared plain-old-data structures (BUILD_PROMPT.md §6.3, §4.3).
//
// `Departure` is the parsed, render-ready model. `Theme` bundles the colors and
// the loaded GFXFF font handle for a visual style. Both are deliberately
// dependency-light so the pure parser and the host unit test can use them.
//
// NOTE on includes:
//  - On-device (Arduino) builds pull <stdint.h> transitively; we include it
//    explicitly so the native (host) test target compiles standalone.
//  - The font handle type differs between device and host: on-device it is the
//    Adafruit/TFT_eSPI `GFXfont*`; on host (no graphics lib) we use `const void*`
//    so Theme stays a POD that the parser test can include without TFT_eSPI.
// =============================================================================
#pragma once

#include <stdint.h>

// ---- Departure ----------------------------------------------------------
// One tram departure, already delay-adjusted and ready to render.
// `dest` holds the FULL direction string (UTF-8 as received). It is converted
// to Latin-1 only at draw time (see utf8ToLatin1()). 48 bytes: the two known
// termini are ~30 bytes; the margin covers diversion / SEV variants. The copy
// into `dest` is UTF-8-safe (never cuts a multi-byte codepoint) — see Util.h.
struct Departure {
  uint8_t line;          // line number (always 9 at Weyertal)
  char    dest[48];      // full direction string (UTF-8 in, Latin-1 at draw)
  int16_t countdownMin;  // minutes until departure; <= 0 => render "sofort"
  int16_t delayMin;      // delay in minutes; meaningful only when realtime==true
  bool    realtime;      // true if `delay` was present and != -9999 (live data)
  bool    cancelled;     // trip cancelled (TRIP/STOP_CANCELLED or delay=="-9999")
};

// ---- Theme font handle type --------------------------------------------
// GFXfont is defined by TFT_eSPI's gfxfont.h as an ANONYMOUS struct typedef'd
// to `GFXfont`, which cannot be forward-declared with `struct GFXfont;`. To
// keep Types.h dependency-free (so the host test can include it) AND avoid the
// typedef clash on device, the handle is stored opaquely as `const void*`.
// Assigning a `const GFXfont*` to it is an implicit, safe up-cast; the draw
// site casts back to `const GFXfont*` (TFT_eSPI's setFreeFont takes that).
using ThemeFont = const void*;

// ---- Theme --------------------------------------------------------------
// A complete visual style. Colors are RGB565 (derive from §4.3 hex via
// TFT_eSPI::color565()). The font handles point at GFXFF fonts loaded once.
// `hasBadge` distinguishes the Modern salmon "9" badge from the Amber bold-text
// "9". See the two concrete definitions in Theme.cpp / themes_modern / _amber.
struct Theme {
  uint8_t  id;            // THEME_MODERN or THEME_AMBER (config.h)
  const char* name;       // human-readable label (debug)

  uint16_t bg;            // screen background / even (0,2,..) departure-row stripe
  uint16_t bgAlt;         // odd (1,3,..) departure-row stripe (== bg for no striping)
  uint16_t header;        // header bar fill
  uint16_t headerText;    // text drawn on the header bar
  uint16_t primary;       // primary text (destination, minutes value)
  uint16_t secondary;     // secondary text ("Min", scheduled-only, stale dot)
  uint16_t accent;        // "sofort" / imminent
  uint16_t badgeFill;     // line-9 badge fill (Modern only; ignored if !hasBadge)
  uint16_t badgeText;     // line-9 numeral color
  uint16_t staleDot;      // stale-data dot (drawn on the header bar — must read on it)
  bool     hasBadge;      // Modern: salmon rounded badge; Amber: bold text, no badge

  // Loaded GFXFF font handles (set at runtime by Display after font headers
  // are available). Sizes (halved from the original spec): header ~9, dest ~11,
  // minutes ~12, badge ~14 pt. May be nullptr until assigned.
  ThemeFont fontHeader;
  ThemeFont fontDest;
  ThemeFont fontMinutes;
  ThemeFont fontBadge;
};
