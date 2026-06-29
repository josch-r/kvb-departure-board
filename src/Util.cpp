// =============================================================================
// Util.cpp — implementations of the shared helpers declared in Util.h.
// Pure C++; compiled into BOTH device and native (host test) targets.
// =============================================================================
#include "Util.h"

// ---- elapsed() ----------------------------------------------------------
uint32_t elapsed(uint32_t last, uint32_t now) {
  return (uint32_t)(now - last);  // unsigned wrap is well-defined and correct
}

// ---- UTF-8 decoding helper (internal) -----------------------------------
// Decode the codepoint starting at src[0]. Writes the Unicode scalar to *cp.
// Returns the number of source bytes consumed (1..4), or 0 at end-of-string.
// Malformed sequences consume 1 byte and yield U+FFFD-ish 0xFFFD so callers
// can substitute a placeholder without desynchronizing.
static size_t decodeUtf8(const char* src, uint32_t* cp) {
  const unsigned char* s = (const unsigned char*)src;
  unsigned char c = s[0];
  if (c == 0) { *cp = 0; return 0; }

  if (c < 0x80) {                      // ASCII
    *cp = c;
    return 1;
  }
  if ((c & 0xE0) == 0xC0) {            // 2-byte: 110xxxxx 10xxxxxx
    if ((s[1] & 0xC0) == 0x80) {
      *cp = ((uint32_t)(c & 0x1F) << 6) | (s[1] & 0x3F);
      return 2;
    }
    *cp = 0xFFFD; return 1;
  }
  if ((c & 0xF0) == 0xE0) {            // 3-byte
    if ((s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
      *cp = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) |
            (s[2] & 0x3F);
      return 3;
    }
    *cp = 0xFFFD; return 1;
  }
  if ((c & 0xF8) == 0xF0) {            // 4-byte
    if ((s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 &&
        (s[3] & 0xC0) == 0x80) {
      *cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
            ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
      return 4;
    }
    *cp = 0xFFFD; return 1;
  }
  *cp = 0xFFFD; return 1;             // stray continuation / invalid lead byte
}

// ---- utf8ToLatin1() -----------------------------------------------------
size_t utf8ToLatin1(const char* src, char* dst, size_t n) {
  if (!dst || n == 0) return 0;
  size_t w = 0;
  uint32_t cp;
  size_t adv;
  while (src && (adv = decodeUtf8(src, &cp)) != 0) {
    src += adv;
    char out;
    if (cp <= 0xFF) {
      // ASCII and the entire Latin-1 supplement (incl. all 7 German letters:
      // Ä C4, Ö D6, Ü DC, ä E4, ö F6, ü FC, ß DF) map 1:1 to a single byte.
      out = (char)(unsigned char)cp;
    } else {
      out = '?';                       // outside Latin-1 -> placeholder
    }
    if (w + 1 >= n) break;             // leave room for NUL
    dst[w++] = out;
  }
  dst[w] = '\0';
  return w;
}

// ---- deumlaut() ---------------------------------------------------------
// Append a NUL-terminated literal to dst, respecting the n-byte cap. Returns
// true if the whole literal fit, false if it had to stop (caller breaks).
static bool appendCapped(const char* lit, char* dst, size_t n, size_t* w) {
  for (const char* p = lit; *p; ++p) {
    if (*w + 1 >= n) return false;
    dst[(*w)++] = *p;
  }
  return true;
}

size_t deumlaut(const char* src, char* dst, size_t n) {
  if (!dst || n == 0) return 0;
  size_t w = 0;
  uint32_t cp;
  size_t adv;
  while (src && (adv = decodeUtf8(src, &cp)) != 0) {
    src += adv;
    const char* digraph = nullptr;
    char single = 0;
    switch (cp) {
      case 0x00E4: digraph = "ae"; break;  // ä
      case 0x00F6: digraph = "oe"; break;  // ö
      case 0x00FC: digraph = "ue"; break;  // ü
      case 0x00C4: digraph = "Ae"; break;  // Ä
      case 0x00D6: digraph = "Oe"; break;  // Ö
      case 0x00DC: digraph = "Ue"; break;  // Ü
      case 0x00DF: digraph = "ss"; break;  // ß
      default:
        if (cp < 0x80) single = (char)cp;  // ASCII passes through
        else single = '?';                 // anything else -> placeholder
    }
    if (digraph) {
      if (!appendCapped(digraph, dst, n, &w)) break;
    } else {
      if (w + 1 >= n) break;
      dst[w++] = single;
    }
  }
  dst[w] = '\0';
  return w;
}

// ---- utf8BoundedCopy() --------------------------------------------------
size_t utf8BoundedCopy(const char* src, char* dst, size_t n) {
  if (!dst || n == 0) return 0;
  size_t w = 0;
  uint32_t cp;
  size_t adv;
  while (src && (adv = decodeUtf8(src, &cp)) != 0) {
    // Will this whole codepoint (adv source bytes) fit, leaving room for NUL?
    // We copy the ORIGINAL bytes (not the decoded scalar) to preserve UTF-8.
    if (w + adv + 1 > n) break;        // would overflow or split -> stop clean
    for (size_t i = 0; i < adv; ++i) dst[w + i] = src[i];
    w += adv;
    src += adv;
  }
  dst[w] = '\0';
  return w;
}
