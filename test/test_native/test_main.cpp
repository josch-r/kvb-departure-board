// =============================================================================
// test_main.cpp — native (host) unit tests, Unity framework.
//
// Phase A scope: a trivial passing assertion plus light coverage of the shared,
// host-portable helpers (Util.h) and a smoke call into parseDepartures(). The
// FULL parser test — feeding the §3 sample JSON with cancelled-trip fixtures and
// asserting they are KEPT and flagged (Departure::cancelled) — is below.
//
// Build/run:  pio test -e native      (or `pio run -e native` to just compile)
// =============================================================================
#include <unity.h>
#include <string.h>

#include "Util.h"
#include "Types.h"
#include "DepartureParser.h"

// ---- elapsed(): rollover-safe ------------------------------------------
static void test_elapsed_basic(void) {
  TEST_ASSERT_EQUAL_UINT32(100u, elapsed(50u, 150u));
}

static void test_elapsed_rollover(void) {
  // last near UINT32_MAX, now just past the wrap -> delta should be small.
  uint32_t last = 0xFFFFFFF0u;  // -16
  uint32_t now  = 0x0000000Au;  // +10  => delta 26
  TEST_ASSERT_EQUAL_UINT32(26u, elapsed(last, now));
}

// ---- utf8ToLatin1(): German umlauts collapse to single Latin-1 bytes ----
static void test_utf8_to_latin1_umlauts(void) {
  char buf[32];
  // "Sülz" in UTF-8 (S, ü=0xC3 0xBC, l, z) -> Latin-1 "S\xFClz" (ü == 0xFC).
  size_t w = utf8ToLatin1("S\xC3\xBClz", buf, sizeof(buf));
  TEST_ASSERT_EQUAL_UINT(4u, w);
  TEST_ASSERT_EQUAL_UINT8('S',  (unsigned char)buf[0]);
  TEST_ASSERT_EQUAL_UINT8(0xFC, (unsigned char)buf[1]);  // ü -> Latin-1 0xFC
  TEST_ASSERT_EQUAL_UINT8('l',  (unsigned char)buf[2]);
  TEST_ASSERT_EQUAL_UINT8('z',  (unsigned char)buf[3]);
  TEST_ASSERT_EQUAL_UINT8(0,    (unsigned char)buf[4]);  // NUL-terminated
}

// ---- deumlaut(): fallback transliteration ------------------------------
static void test_deumlaut_basic(void) {
  char buf[32];
  size_t w = deumlaut("S\xC3\xBClz", buf, sizeof(buf));  // "Sülz"
  TEST_ASSERT_EQUAL_STRING("Suelz", buf);
  TEST_ASSERT_EQUAL_UINT(5u, w);
}

// ---- utf8BoundedCopy(): never split a multi-byte codepoint -------------
static void test_utf8_bounded_copy_no_split(void) {
  char buf[3];  // room for 'a' + NUL only — NOT 'a' + ü(2B) + NUL (that needs 4)
  // Source "aü" = 'a' (1B) + ü (2B). In a 3-byte buffer only 'a' + NUL fits; the
  // ü plus its NUL would need 4 bytes -> it must be dropped whole, leaving "a".
  size_t w = utf8BoundedCopy("a\xC3\xBC", buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("a", buf);
  TEST_ASSERT_EQUAL_UINT(1u, w);
}

static void test_utf8_bounded_copy_fits(void) {
  char buf[8];
  size_t w = utf8BoundedCopy("a\xC3\xBC", buf, sizeof(buf));  // "aü" fits
  TEST_ASSERT_EQUAL_UINT(3u, w);  // 1 + 2 bytes
  TEST_ASSERT_EQUAL_STRING("a\xC3\xBC", buf);
}

// ---- parseDepartures(): smoke ------------------------------------------
static void test_parse_smoke(void) {
  Departure out[8];
  // An empty list is a valid "no departures" -> 0, never -1.
  int n = parseDepartures("{\"departureList\":[]}", out, 8);
  TEST_ASSERT_EQUAL_INT(0, n);
}

static void test_parse_null_list(void) {
  Departure out[8];
  // Missing departureList key is the EFA "no departures" shape -> 0 (§3.2).
  int n = parseDepartures("{\"foo\":1}", out, 8);
  TEST_ASSERT_EQUAL_INT(0, n);
}

static void test_parse_bad_json(void) {
  Departure out[8];
  // Malformed JSON -> -1 so the caller soft-fails and keeps last-good (§3.1).
  int n = parseDepartures("{not json", out, 8);
  TEST_ASSERT_EQUAL_INT(-1, n);
}

// ---- parseDepartures(): the representative §3 fixture ------------------
// A realistic departureList with line-9 entries in BOTH directions, a non-line-9
// entry (must be ignored), a scheduled-only entry (no `delay` -> realtime=false),
// a TRIP_CANCELLED entry and a delay=="-9999" entry (both KEPT and flagged
// cancelled). `direction` strings carry German umlauts (UTF-8) to exercise
// utf8BoundedCopy.
//
// After parsing we expect 6 surviving line-9 rows, sorted ascending by countdown:
// 1 (Hermeskeiler, CANCELLED), 2 (Königsforst, scheduled), 3 (Königsforst,
// CANCELLED), 4 (Hermeskeiler, rt+3), 9 (Königsforst, rt+0), 14 (Hermeskeiler,
// rt-1). Only the line-13 row is dropped.
static const char* kFixture =
  "{\"departureList\":["
  // countdown 9, east terminus, realtime delay 0
  "{\"countdown\":\"9\",\"realtimeTripStatus\":\"\","
    "\"servingLine\":{\"number\":\"9\",\"direction\":\"K\xC3\xB6ln Rath/Heumar K\xC3\xB6nigsforst\",\"delay\":\"0\"}},"
  // countdown 4, west terminus, realtime delay +3
  "{\"countdown\":\"4\",\"realtimeTripStatus\":\"\","
    "\"servingLine\":{\"number\":\"9\",\"direction\":\"K\xC3\xB6ln S\xC3\xBClz Hermeskeiler Platz\",\"delay\":\"3\"}},"
  // CANCELLED via realtimeTripStatus -> kept + flagged (sorts first, countdown 1)
  "{\"countdown\":\"1\",\"realtimeTripStatus\":\"TRIP_CANCELLED\","
    "\"servingLine\":{\"number\":\"9\",\"direction\":\"K\xC3\xB6ln S\xC3\xBClz Hermeskeiler Platz\",\"delay\":\"-9999\"}},"
  // a different line entirely -> ignored
  "{\"countdown\":\"2\",\"realtimeTripStatus\":\"\","
    "\"servingLine\":{\"number\":\"13\",\"direction\":\"Sonstwohin\",\"delay\":\"1\"}},"
  // CANCELLED via delay sentinel only (status empty) -> kept + flagged (countdown 3)
  "{\"countdown\":\"3\",\"realtimeTripStatus\":\"\","
    "\"servingLine\":{\"number\":\"9\",\"direction\":\"K\xC3\xB6ln Rath/Heumar K\xC3\xB6nigsforst\",\"delay\":\"-9999\"}},"
  // countdown 14, west terminus, realtime delay -1 (early tram) -> kept
  "{\"countdown\":\"14\",\"realtimeTripStatus\":\"\","
    "\"servingLine\":{\"number\":\"9\",\"direction\":\"K\xC3\xB6ln S\xC3\xBClz Hermeskeiler Platz\",\"delay\":\"-1\"}},"
  // countdown 2, east terminus, SCHEDULED-only (no delay field) -> realtime=false
  "{\"countdown\":\"2\","
    "\"servingLine\":{\"number\":\"9\",\"direction\":\"K\xC3\xB6ln Rath/Heumar K\xC3\xB6nigsforst\"}}"
  "]}";

static void test_parse_fixture_count_and_flags(void) {
  Departure out[8];
  int n = parseDepartures(kFixture, out, 8);
  // 7 line-9-ish rows minus only the line-13 row => 6 survivors (the two
  // cancelled rows are now KEPT and flagged, not dropped).
  TEST_ASSERT_EQUAL_INT(6, n);

  // Every survivor is line 9.
  for (int i = 0; i < n; ++i) {
    TEST_ASSERT_EQUAL_UINT8(9, out[i].line);
  }
  // The two cancelled rows survive in their sorted slots (countdown 1 and 3);
  // every other survivor is not cancelled.
  TEST_ASSERT_TRUE(out[0].cancelled);   // countdown 1, TRIP_CANCELLED
  TEST_ASSERT_TRUE(out[2].cancelled);   // countdown 3, delay -9999
  TEST_ASSERT_FALSE(out[1].cancelled);
  TEST_ASSERT_FALSE(out[3].cancelled);
  TEST_ASSERT_FALSE(out[4].cancelled);
  TEST_ASSERT_FALSE(out[5].cancelled);
}

static void test_parse_fixture_sorted_ascending(void) {
  Departure out[8];
  int n = parseDepartures(kFixture, out, 8);
  TEST_ASSERT_EQUAL_INT(6, n);
  TEST_ASSERT_EQUAL_INT16(1,  out[0].countdownMin);
  TEST_ASSERT_EQUAL_INT16(2,  out[1].countdownMin);
  TEST_ASSERT_EQUAL_INT16(3,  out[2].countdownMin);
  TEST_ASSERT_EQUAL_INT16(4,  out[3].countdownMin);
  TEST_ASSERT_EQUAL_INT16(9,  out[4].countdownMin);
  TEST_ASSERT_EQUAL_INT16(14, out[5].countdownMin);
}

static void test_parse_fixture_realtime_and_delay(void) {
  Departure out[8];
  int n = parseDepartures(kFixture, out, 8);
  TEST_ASSERT_EQUAL_INT(6, n);

  // out[0]: countdown 1, CANCELLED -> forced non-realtime, delay zeroed (the
  // "-9999" sentinel must never be parsed as an actual delay value).
  TEST_ASSERT_FALSE(out[0].realtime);
  TEST_ASSERT_EQUAL_INT16(0, out[0].delayMin);
  // out[1]: countdown 2, scheduled-only (no delay field) -> realtime false.
  TEST_ASSERT_FALSE(out[1].realtime);
  // out[2]: countdown 3, CANCELLED -> non-realtime, delay zeroed.
  TEST_ASSERT_FALSE(out[2].realtime);
  TEST_ASSERT_EQUAL_INT16(0, out[2].delayMin);
  // out[3]: countdown 4, realtime delay +3.
  TEST_ASSERT_TRUE(out[3].realtime);
  TEST_ASSERT_EQUAL_INT16(3, out[3].delayMin);
  // out[4]: countdown 9, realtime delay 0.
  TEST_ASSERT_TRUE(out[4].realtime);
  TEST_ASSERT_EQUAL_INT16(0, out[4].delayMin);
  // out[5]: countdown 14, realtime delay -1 (early tram, still realtime).
  TEST_ASSERT_TRUE(out[5].realtime);
  TEST_ASSERT_EQUAL_INT16(-1, out[5].delayMin);
}

static void test_parse_fixture_dest_mapped(void) {
  Departure out[8];
  int n = parseDepartures(kFixture, out, 8);
  TEST_ASSERT_EQUAL_INT(6, n);
  // dest holds the FULL direction string verbatim (UTF-8 preserved, not yet
  // Latin-1 / not yet collapsed to a terminus label — that happens at render).
  // East = Königsforst (Rath/Heumar), West = Hermeskeiler (Sülz).
  TEST_ASSERT_EQUAL_STRING("K\xC3\xB6ln S\xC3\xBClz Hermeskeiler Platz",  out[0].dest);  // cd 1
  TEST_ASSERT_EQUAL_STRING("K\xC3\xB6ln Rath/Heumar K\xC3\xB6nigsforst", out[1].dest);  // cd 2
  TEST_ASSERT_EQUAL_STRING("K\xC3\xB6ln Rath/Heumar K\xC3\xB6nigsforst", out[2].dest);  // cd 3
  TEST_ASSERT_EQUAL_STRING("K\xC3\xB6ln S\xC3\xBClz Hermeskeiler Platz",  out[3].dest);  // cd 4
  TEST_ASSERT_EQUAL_STRING("K\xC3\xB6ln Rath/Heumar K\xC3\xB6nigsforst", out[4].dest);  // cd 9
  TEST_ASSERT_EQUAL_STRING("K\xC3\xB6ln S\xC3\xBClz Hermeskeiler Platz",  out[5].dest);  // cd 14
}

static void test_parse_respects_maxout(void) {
  Departure out[2];
  // maxOut=2 must cap the written rows even though more line-9 rows survive.
  int n = parseDepartures(kFixture, out, 2);
  TEST_ASSERT_EQUAL_INT(2, n);
}

// ---- trivial passing assertion (Phase A gate) --------------------------
static void test_phase_a_sanity(void) {
  TEST_ASSERT_TRUE(true);
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_phase_a_sanity);
  RUN_TEST(test_elapsed_basic);
  RUN_TEST(test_elapsed_rollover);
  RUN_TEST(test_utf8_to_latin1_umlauts);
  RUN_TEST(test_deumlaut_basic);
  RUN_TEST(test_utf8_bounded_copy_no_split);
  RUN_TEST(test_utf8_bounded_copy_fits);
  RUN_TEST(test_parse_smoke);
  RUN_TEST(test_parse_null_list);
  RUN_TEST(test_parse_bad_json);
  RUN_TEST(test_parse_fixture_count_and_flags);
  RUN_TEST(test_parse_fixture_sorted_ascending);
  RUN_TEST(test_parse_fixture_realtime_and_delay);
  RUN_TEST(test_parse_fixture_dest_mapped);
  RUN_TEST(test_parse_respects_maxout);
  return UNITY_END();
}
