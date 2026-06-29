// =============================================================================
// Util.h — shared, dependency-light helpers (BUILD_PROMPT.md §6.4).
//
// All of these are pure C++ (no Arduino / network deps) so the native host
// test can link them directly. Implementations live in src/Util.cpp.
// =============================================================================
#pragma once

#include <stdint.h>
#include <stddef.h>

// ---- elapsed() ----------------------------------------------------------
// Rollover-safe elapsed-milliseconds. millis() wraps at ~49.7 days; on a 24/7
// device naive `now - last` comparisons break across the wrap. Unsigned
// subtraction in uint32_t is well-defined and gives the correct delta as long
// as the true interval is < 2^32 ms. USE THIS for every millis() timer.
//   elapsed(last, now) == (uint32_t)(now - last)
uint32_t elapsed(uint32_t last, uint32_t now);

// ---- utf8ToLatin1() -----------------------------------------------------
// Render path (BUILD_PROMPT.md §4.4). GFXFF fonts index glyphs by a single
// byte, but the EFA API returns UTF-8. This maps the 7 German two-byte
// sequences (Ä Ö Ü ä ö ü ß) to their single Latin-1 (ISO-8859-1) byte and
// passes ASCII through unchanged. Any other multi-byte sequence is reduced to
// '?' so we never emit a stray continuation byte.
//
//   src : NUL-terminated UTF-8 input
//   dst : output buffer (always NUL-terminated if n > 0)
//   n   : size of dst in bytes (including the NUL)
// Returns the number of bytes written to dst, excluding the NUL.
size_t utf8ToLatin1(const char* src, char* dst, size_t n);

// ---- deumlaut() ---------------------------------------------------------
// FALLBACK path (BUILD_PROMPT.md §4.4). When only a built-in ASCII font is
// available, transliterate German umlauts in UTF-8 input to ASCII digraphs:
//   ä->ae ö->oe ü->ue Ä->Ae Ö->Oe Ü->Ue ß->ss
// ASCII passes through; other multi-byte sequences are reduced to '?'.
// Output is always NUL-terminated when n > 0. Returns bytes written (excl NUL).
size_t deumlaut(const char* src, char* dst, size_t n);

// ---- utf8BoundedCopy() --------------------------------------------------
// UTF-8-SAFE bounded copy (BUILD_PROMPT.md §6.4). Copies up to n-1 bytes from
// src to dst and NUL-terminates, but NEVER truncates in the middle of a
// multi-byte UTF-8 codepoint — if the next codepoint would not fit whole, the
// copy stops before it. Use this to fill Departure::dest.
//   Returns bytes written to dst, excluding the NUL.
size_t utf8BoundedCopy(const char* src, char* dst, size_t n);
