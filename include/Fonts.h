// =============================================================================
// Fonts.h — GFXFF font handles for the UI (BUILD_PROMPT.md §4.4).
//
// FONT PATH TAKEN: REAL headless generation. The four headers under src/fonts/
// were produced by the Adafruit `fontconvert` CLI (built here against Homebrew
// freetype) from the libre OFL "Public Sans" TTF, over glyph range 0x20-0xFF.
// That range includes the German umlauts at their Latin-1 codepoints
// (Ä C4, Ö D6, Ü DC, ä E4, ö F6, ü FC, ß DF), so utf8ToLatin1() output renders
// with no missing glyphs. (No de-accent fallback needed.)
//
// LINKAGE: the generated headers define non-static `const GFXfont ... PROGMEM`
// objects. They are compiled in EXACTLY ONE translation unit (src/Fonts.cpp);
// everyone else uses these extern declarations to avoid duplicate symbols.
//
// Sizes: header ~9, destination ~11, minutes ~12, badge ~14 — HALVED from the
// original §4.4 18/22/24/28, which rendered too large on the 320x240 panel.
// =============================================================================
#pragma once

#if !defined(KVB_NATIVE_TEST)

#include <TFT_eSPI.h>  // pulls gfxfont.h (defines GFXfont)

// Compile-time proof the generated fonts cover umlauts (§4.4 acceptance):
// the badge font's `last` codepoint must be >= 0xFC (ü). Checked in Fonts.cpp.

extern const GFXfont PublicSans_Regular9pt8b;   // header text
extern const GFXfont PublicSans_Bold11pt8b;     // destination
extern const GFXfont PublicSans_Bold12pt8b;     // minutes
extern const GFXfont PublicSans_Bold14pt8b;     // line-9 badge numeral

namespace Fonts {
inline const GFXfont* header()   { return &PublicSans_Regular9pt8b; }
inline const GFXfont* dest()     { return &PublicSans_Bold11pt8b; }
inline const GFXfont* minutes()  { return &PublicSans_Bold12pt8b; }
inline const GFXfont* badge()    { return &PublicSans_Bold14pt8b; }
}  // namespace Fonts

// §4.4 acceptance check (runtime): true iff all generated fonts span >= 0xFC,
// i.e. cover ü and the rest of the German umlauts. Defined in Fonts.cpp.
bool fontsCoverUmlauts();

#endif  // !KVB_NATIVE_TEST
