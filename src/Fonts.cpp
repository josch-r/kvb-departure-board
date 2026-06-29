// =============================================================================
// Fonts.cpp — the SINGLE translation unit that instantiates the generated
// GFXFF font data (BUILD_PROMPT.md §4.4). Including the headers here (and only
// here) keeps the PROGMEM arrays out of every other TU (no duplicate symbols).
//
// Generated headlessly by Adafruit `fontconvert` (built against Homebrew
// freetype) from the OFL "Public Sans" TTF, range 0x20-0xFF.
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include <TFT_eSPI.h>
#include "Fonts.h"  // MUST precede the font headers below: its `extern const
                    // GFXfont` declarations give the generated definitions
                    // EXTERNAL linkage. (A namespace-scope `const` is internal
                    // by default in C++, which is why Display.cpp couldn't see
                    // these symbols and the link failed.)

// The generated headers define: const uint8_t ...Bitmaps[] PROGMEM,
// const GFXglyph ...Glyphs[] PROGMEM, and const GFXfont ... PROGMEM.
#include "fonts/PublicSans9pt.h"
#include "fonts/PublicSansBold11pt.h"
#include "fonts/PublicSansBold12pt.h"
#include "fonts/PublicSansBold14pt.h"

// §4.4 acceptance: the generated fonts must cover the German umlauts (highest
// is ü = 0xFC). The generated `const GFXfont` PROGMEM objects are not constexpr,
// so this is checked at RUNTIME (callable from bring-up / Phase D). Inspection
// of src/fonts/*.h already shows every header ends with `0x20, 0xFF, N`.
bool fontsCoverUmlauts() {
  return PublicSans_Regular9pt8b.last >= 0xFC &&
         PublicSans_Bold11pt8b.last   >= 0xFC &&
         PublicSans_Bold12pt8b.last   >= 0xFC &&
         PublicSans_Bold14pt8b.last   >= 0xFC;
}

#endif  // !KVB_NATIVE_TEST
