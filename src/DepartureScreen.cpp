// =============================================================================
// DepartureScreen.cpp — the one v1 screen: line 9 @ Weyertal (§4).
//
// Renders the header (stop name left, NTP clock right; KVB-blue bar on Modern)
// plus ROW_COUNT departure rows, and ALL §4.2 states (boot splash, Verbinde…,
// Kein WLAN, Keine Verbindung, Keine Abfahrten, stale dot, NTP-unsynced). Per
// row: the line-9 marker (plain white "9" on Modern, bold-amber text "9" on
// Amber — no colored badge), the deterministic terminus label (§4.1), and the
// right-aligned countdown ("<n> Min" / "sofort").
//
// Threading: update() only reads the provider/clock snapshots and flags dirty;
// ALL drawing happens in render(), called by ScreenManager on the UI/loop
// thread. Rows are composed into Display's single shared Sprite, then pushed,
// for flicker-free per-row repaints (§6.5). Every on-screen string is German
// and passed through utf8ToLatin1() before drawString (§4.4); the destination
// is ellipsized by measuring tft.textWidth() against the loaded font (§4.1).
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "DepartureScreen.h"
#include "Fonts.h"
#include "Util.h"
#include "config.h"
#include <string.h>
#include <stdio.h>   // snprintf

// ---- Row-internal layout (§4.1, RESEARCH §4 embedded UI spec) -----------
// Line-number sizing note: the numeral font is ~14 pt (HALVED from the original
// 28 pt — the old fonts rendered too large on the 320x240 panel); the "9" is
// 19 px tall. Both themes now draw the "9" as plain white text (no colored
// badge), matching the real KVB sign. The BADGE_* constants below still define
// the left line-number column (the "9" is centered in BADGE_X..BADGE_X+BADGE_W);
// the rounded-rect box itself is only drawn by the optional, currently-unused
// hasBadge==true branch in renderRow().
namespace {
constexpr int16_t BADGE_X = 10;   // badge left
constexpr int16_t BADGE_W = 24;   // badge width  (near-square, KVB-like)
constexpr int16_t BADGE_H = 24;   // badge height (contains the 19 px "9")
constexpr int16_t BADGE_R = 5;    // badge corner radius
constexpr int16_t DEST_X  = 44;   // destination left (after the badge + ~10 px gap)
constexpr int16_t PAD_R   = 8;    // right padding (minutes right edge = W-PAD_R)
constexpr int16_t HEADER_PAD = 8; // header text inset from the screen edges

// Stale dot (§4.2): a small filled circle just left of the clock.
constexpr int16_t STALE_DOT_R   = 4;
constexpr int16_t STALE_DOT_GAP = 12;  // gap between the dot and the clock area

// Stop name shown in the header (Weyertal, §4.1). The full EFA name is
// "Köln Sülz Weyertal"; the board shows just the local stop.
constexpr const char* STOP_NAME = "Weyertal";

// GFXFF handles arrive on the Theme as opaque ThemeFont (const void*); the draw
// API wants const GFXfont*. This is the documented safe down-cast (Types.h).
inline const GFXfont* gfx(ThemeFont f) { return static_cast<const GFXfont*>(f); }
}  // namespace

// =============================================================================
// Destination terminus mapping (§4.1) — SHORT KVB-sign labels, deterministic.
// KVB's boards strip the "Köln" city prefix and show the short district/terminus
// name, so we map the raw EFA `direction` to:
//   contains "nigsforst" | "Rath"   -> "Königsforst"   (east through-terminus)
//   contains "Hermeskeiler"         -> "Sülz"          (west terminus)
//   contains "Heumarkt"             -> "Heumarkt"       (east short-turn terminus)
//   else                            -> raw, minus a leading "Köln " prefix
// ORDER MATTERS: the real east string "Köln Rath/Heumar Königsforst" contains
// BOTH "Rath"/"nigsforst" AND "Heumar", so the Königsforst test MUST run first;
// only the distinct "Köln Heumarkt" terminus (no Rath/nigsforst) maps to
// "Heumarkt". Matching is ASCII-safe (the multi-byte ö is never compared byte-
// exactly: "Königsforst" via tail "nigsforst", "Sülz" via the "Hermeskeiler"
// marker). Returned literals are UTF-8 ("ü") and pass through utf8ToLatin1() at
// draw time. The "Köln " strip = 6 bytes (K + ö[2B] + l + n + space) and matches
// KVB's city-prefix convention; unknown directions still show *something*.
// =============================================================================
static const char* terminusLabel(const char* dest) {
  if (strstr(dest, "nigsforst") || strstr(dest, "Rath")) return "K\xC3\xB6nigsforst";
  if (strstr(dest, "Hermeskeiler")) return "S\xC3\xBClz";
  if (strstr(dest, "Heumarkt")) return "Heumarkt";
  if (strncmp(dest, "K\xC3\xB6ln ", 6) == 0) return dest + 6;  // strip leading "Köln "
  return dest;
}

void DepartureScreen::onEnter() {
  // Force the next render(true) to paint everything fresh.
  state_      = ViewState::Boot;
  shownCount_ = -1;          // sentinel: no rows cached yet
  clockText_[0] = '\0';
  staleShown_ = false;
}

void DepartureScreen::onExit() {
  // No transient resources to release (the shared Sprite is owned by Display).
}

// -----------------------------------------------------------------------------
// update(): recompute the view state + visible content from the snapshots and
// report whether anything changed. NON-BLOCKING (no TFT, no network).
// -----------------------------------------------------------------------------
bool DepartureScreen::update(uint32_t nowMs) {
  (void)nowMs;
  bool dirty = false;
  bodyDirty_ = false;  // recomputed each tick; consumed by render(false)

  // ---- View state (§4.2) ------------------------------------------------
  // A state change always repaints the body (different content entirely).
  const ViewState ns = computeState();
  if (ns != state_) { state_ = ns; dirty = true; bodyDirty_ = true; }

  // ---- Header clock (NTP) ----------------------------------------------
  // "HH:MM" while synced; empty (hidden) otherwise. Repaint only on a change
  // (typically once per minute) — no client-side ticking elsewhere (§4.1).
  // This lives in the header, so it does NOT mark the body dirty.
  char clk[6] = {0};
  struct tm t;
  if (clock_.localTime(t)) {
    snprintf(clk, sizeof(clk), "%02d:%02d", t.tm_hour, t.tm_min);
  }
  if (strncmp(clk, clockText_, sizeof(clockText_)) != 0) {
    memcpy(clockText_, clk, sizeof(clockText_));
    dirty = true;
  }

  // ---- Stale marker (also header-only) ---------------------------------
  const bool stale = provider_.isStale();
  if (stale != staleShown_) { staleShown_ = stale; dirty = true; }

  // ---- Departure rows ---------------------------------------------------
  // Only meaningful in the Normal state; recompute and diff against the cache.
  // A row change repaints the body (the rows), not the header.
  if (state_ == ViewState::Normal) {
    Departure fresh[ROW_COUNT];
    const int n = provider_.getDepartures(fresh, ROW_COUNT);
    if (n != shownCount_) { dirty = true; bodyDirty_ = true; }
    for (int i = 0; i < n; ++i) {
      if (i >= shownCount_ || rowChanged(shown_[i], fresh[i])) {
        dirty = true; bodyDirty_ = true;
      }
      shown_[i] = fresh[i];
    }
    shownCount_ = n;
  }

  return dirty;
}

// -----------------------------------------------------------------------------
// render(): paint. full==true repaints everything; full==false repaints only
// the regions update() flagged. UI/loop thread only.
// -----------------------------------------------------------------------------
void DepartureScreen::render(bool full) {
  if (full) {
    display_.fillBackground();
    if (state_ == ViewState::Boot) { renderBoot(); return; }
    renderHeader();
    renderBody();
    return;
  }

  // Incremental: the header always repaints (cheap; it carries the once-a-minute
  // clock and the stale dot). The body repaints ONLY when update() flagged it
  // (state change or changed rows) — so a clock tick never re-flashes a centered
  // message or re-pushes unchanged rows.
  renderHeader();
  if (bodyDirty_) renderBody();
}

void DepartureScreen::onTouch(const TouchEvent& ev) {
  (void)ev;  // v1 ignores taps; the long-press theme toggle is handled upstream
             // (main.cpp -> Settings + Display::setTheme + a full re-render).
}

// =============================================================================
// State computation (§4.2)
// =============================================================================
DepartureScreen::ViewState DepartureScreen::computeState() {
  // No successful fetch yet: we are still establishing the link / first poll.
  // NOTE (contract gap): IDepartureProvider exposes only isOnline()/isStale()/
  // lastUpdateMs(), which cannot distinguish "WiFi connecting" from "WiFi hard-
  // down" from "WiFi up, first fetch failed". So all three §4.2 pre-data states
  // collapse to "Verbinde…" here. renderNoWifi()/renderNoConnection() exist and
  // are correct; wire them once the provider exposes the WiFi link state.
  if (provider_.lastUpdateMs() == 0) {
    return provider_.isOnline() ? ViewState::NoConnection : ViewState::Connecting;
  }
  // We have had data at least once.
  Departure tmp[ROW_COUNT];
  const int n = provider_.getDepartures(tmp, ROW_COUNT);
  if (n <= 0) return ViewState::Empty;
  return ViewState::Normal;  // stale-but-valid still renders rows (+ stale dot)
}

// True if the visible content of a row differs (badge "9" is constant, so only
// the mapped destination label, the countdown, the realtime flag, and the
// cancelled flag matter).
bool DepartureScreen::rowChanged(const Departure& a, const Departure& b) const {
  if (a.countdownMin != b.countdownMin) return true;
  if (a.realtime != b.realtime) return true;
  if (a.cancelled != b.cancelled) return true;
  return strcmp(terminusLabel(a.dest), terminusLabel(b.dest)) != 0;
}

// =============================================================================
// Header (§4.1, §4.2): dark-navy header band (Modern) with the stop name left and the
// NTP clock right. NTP-unsynced => clock hidden, stop name stays. Stale => a
// small secondary-color dot left of the clock position.
// =============================================================================
void DepartureScreen::renderHeader() {
  TFT_eSPI& tft = display_.tft();
  const Theme& th = display_.theme();

  display_.drawHeaderBar();  // clears the header strip to the bar color

  char buf[64];

  // Stop name (left, middle-left datum).
  tft.setFreeFont(gfx(th.fontHeader));
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(th.headerText, th.header);
  utf8ToLatin1(STOP_NAME, buf, sizeof(buf));
  tft.drawString(buf, HEADER_PAD, HEADER_H / 2);

  // Clock (right, middle-right datum) — only when NTP is synced (§4.2).
  const int16_t clockRight = DISPLAY_W - HEADER_PAD;
  if (clockText_[0] != '\0') {
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(th.headerText, th.header);
    utf8ToLatin1(clockText_, buf, sizeof(buf));
    tft.drawString(buf, clockRight, HEADER_H / 2);
  }

  // Stale dot (§4.2): only meaningful alongside real rows — a dot left of the
  // clock in the secondary color. (isStale() is also true before the first
  // fetch, but that is the Connecting/NoConnection state, not Normal, so the
  // dot is suppressed there.)
  if (staleShown_ && state_ == ViewState::Normal) {
    const int16_t clockW =
        (clockText_[0] != '\0') ? tft.textWidth(clockText_) : 0;
    const int16_t dotX = clockRight - clockW - STALE_DOT_GAP;
    tft.fillCircle(dotX, HEADER_H / 2, STALE_DOT_R, th.staleDot);
  }
}

// =============================================================================
// Body: dispatch to the active §4.2 state renderer.
// =============================================================================
void DepartureScreen::renderBody() {
  switch (state_) {
    case ViewState::Normal:       renderRows();          break;
    case ViewState::Empty:        renderEmpty();         break;
    case ViewState::Connecting:   renderConnecting();    break;
    case ViewState::NoWifi:       renderNoWifi();        break;
    case ViewState::NoConnection: renderNoConnection();  break;
    case ViewState::Boot:         /* handled in render(true) */ break;
  }
}

// =============================================================================
// Boot / splash (§4.2): themed background + "KVB" + "Weyertal", centered.
// =============================================================================
void DepartureScreen::renderBoot() {
  TFT_eSPI& tft = display_.tft();
  const Theme& th = display_.theme();
  char buf[64];

  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(th.primary, th.bg);

  tft.setFreeFont(gfx(th.fontBadge));
  utf8ToLatin1("KVB", buf, sizeof(buf));
  tft.drawString(buf, DISPLAY_W / 2, DISPLAY_H / 2 - 22);

  tft.setFreeFont(gfx(th.fontHeader));
  utf8ToLatin1("Weyertal", buf, sizeof(buf));
  tft.drawString(buf, DISPLAY_W / 2, DISPLAY_H / 2 + 22);
}

// =============================================================================
// Departure rows (§4.1). Each row is composed into Display's shared Sprite then
// pushed to the panel — flicker-free, no per-frame allocation (§6.5). The whole
// row block is repainted on any change; rows are cheap (<= ROW_COUNT).
// =============================================================================
void DepartureScreen::renderRows() {
  for (int i = 0; i < ROW_COUNT; ++i) {
    const int16_t y = HEADER_H + i * DISPLAY_ROW_H;
    if (i < shownCount_) {
      // The Sprite is full row width/height, so pushing it overwrites the whole
      // slot — no residue, no full-body clear, no flash (flicker-free, §6.5).
      renderRow(i, y);
    } else {
      // Unused slot (fewer than ROW_COUNT departures): clear it to the matching
      // zebra stripe so the empty rows blend into the striped body.
      const Theme& th = display_.theme();
      display_.tft().fillRect(0, y, DISPLAY_W, DISPLAY_ROW_H,
                              (i & 1) ? th.bgAlt : th.bg);
    }
  }
}

// Render one departure row into the shared Sprite at panel-y `y`.
void DepartureScreen::renderRow(int idx, int16_t y) {
  TFT_eSprite& sp = display_.rowSprite();
  const Theme& th = display_.theme();
  const Departure& d = shown_[idx];
  char buf[64];
  char ent[12];
  utf8ToLatin1("Entf\xC3\xA4llt", ent, sizeof(ent));  // Latin-1 "Entfällt" (cancelled)

  // Zebra striping (KVB DFI look): alternate the row background between the two
  // theme blues. Amber sets bgAlt == bg, so its rows stay flat black.
  const uint16_t rowBg = (idx & 1) ? th.bgAlt : th.bg;
  sp.fillSprite(rowBg);

  const int16_t midY = DISPLAY_ROW_H / 2;

  // ---- Line-9 marker (§4.3) --------------------------------------------
  if (th.hasBadge) {
    // (Currently unused — both themes draw the number as plain text, matching
    // the real KVB sign. Kept for an optional colored-badge style.)
    const int16_t by = (DISPLAY_ROW_H - BADGE_H) / 2;
    sp.fillRoundRect(BADGE_X, by, BADGE_W, BADGE_H, BADGE_R, th.badgeFill);
    sp.setFreeFont(gfx(th.fontBadge));
    sp.setTextDatum(MC_DATUM);
    sp.setTextColor(th.badgeText, th.badgeFill);
    sp.drawString("9", BADGE_X + BADGE_W / 2, by + BADGE_H / 2);
  } else {
    // Plain "9" line number as text (no badge box), in the line-number color.
    sp.setFreeFont(gfx(th.fontBadge));
    sp.setTextDatum(MC_DATUM);
    sp.setTextColor(th.badgeText, rowBg);
    sp.drawString("9", BADGE_X + BADGE_W / 2, midY);
  }

  // ---- Countdown cell (right-aligned) -----------------------------------
  // "<n> Min" with the number in primary/secondary and " Min" in secondary; or
  // "Sofort" in the accent color for <= 0 (no " Min"). Scheduled-only rows
  // (realtime==false) draw the whole cell in secondary (§4.1 "no live data").
  // Cancelled rows replace the whole cell with "Entfällt" in secondary.
  const int16_t cellRight = DISPLAY_W - PAD_R;
  sp.setTextDatum(MR_DATUM);

  if (d.cancelled) {
    sp.setFreeFont(gfx(th.fontMinutes));
    sp.setTextColor(th.secondary, rowBg);
    sp.drawString(ent, cellRight, midY);
  } else if (d.countdownMin <= 0) {
    sp.setFreeFont(gfx(th.fontMinutes));
    sp.setTextColor(th.accent, rowBg);
    utf8ToLatin1("Sofort", buf, sizeof(buf));
    sp.drawString(buf, cellRight, midY);
  } else {
    const uint16_t numColor = d.realtime ? th.primary : th.secondary;
    // Draw " Min" first (rightmost), then the number to its left.
    sp.setFreeFont(gfx(th.fontMinutes));
    sp.setTextColor(th.secondary, rowBg);
    const char* minLabel = " Min";  // leading space => gap from the number
    sp.drawString(minLabel, cellRight, midY);
    const int16_t minW = sp.textWidth(minLabel);

    char num[8];
    snprintf(num, sizeof(num), "%d", (int)d.countdownMin);
    sp.setTextColor(numColor, rowBg);
    sp.drawString(num, cellRight - minW, midY);
  }

  // ---- Destination (ellipsized to the column between badge and minutes) --
  // Recompute the minutes cell width to know where the destination must stop.
  sp.setFreeFont(gfx(th.fontMinutes));
  int16_t cellW;
  if (d.cancelled) {
    cellW = sp.textWidth(ent);
  } else if (d.countdownMin <= 0) {
    cellW = sp.textWidth("Sofort");
  } else {
    char num[8];
    snprintf(num, sizeof(num), "%d", (int)d.countdownMin);
    cellW = sp.textWidth(num) + sp.textWidth(" Min");
  }
  const int16_t destMaxW = (cellRight - cellW) - DEST_X - 8 /*gap*/;

  sp.setFreeFont(gfx(th.fontDest));
  sp.setTextDatum(ML_DATUM);
  sp.setTextColor(d.cancelled ? th.secondary : th.primary, rowBg);
  utf8ToLatin1(terminusLabel(d.dest), buf, sizeof(buf));
  ellipsize(sp, buf, sizeof(buf), destMaxW);
  sp.drawString(buf, DEST_X, midY);
  if (d.cancelled) {
    // Strike through the destination (2px) — a shape cue independent of color so
    // the cancellation reads on both themes. ML_DATUM => midY is within the text
    // body, so the lines fall through the glyphs.
    const int16_t w = sp.textWidth(buf);
    sp.drawFastHLine(DEST_X, midY,     w, th.secondary);
    sp.drawFastHLine(DEST_X, midY + 1, w, th.secondary);
  }

  sp.pushSprite(0, y);
}

// =============================================================================
// Centered single-line message states (§4.2). Drawn directly to the panel
// below the header. Each clears the body area first so a state transition never
// leaves stale pixels.
// =============================================================================
void DepartureScreen::renderCenteredMessage(const char* msgUtf8, uint16_t color) {
  TFT_eSPI& tft = display_.tft();
  const Theme& th = display_.theme();
  char buf[64];

  tft.fillRect(0, HEADER_H, DISPLAY_W, DISPLAY_H - HEADER_H, th.bg);
  tft.setFreeFont(gfx(th.fontDest));
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color, th.bg);
  utf8ToLatin1(msgUtf8, buf, sizeof(buf));
  tft.drawString(buf, DISPLAY_W / 2, HEADER_H + (DISPLAY_H - HEADER_H) / 2);
}

void DepartureScreen::renderEmpty() {
  renderCenteredMessage("Keine Abfahrten", display_.theme().secondary);
}

void DepartureScreen::renderConnecting() {
  // ASCII "..." not the Unicode '…' (U+2026): the GFXFF font spans only
  // 0x20-0xFF, so utf8ToLatin1() would turn '…' into '?'. "..." renders cleanly.
  renderCenteredMessage("Verbinde...", display_.theme().secondary);
}

void DepartureScreen::renderNoWifi() {
  renderCenteredMessage("Kein WLAN", display_.theme().secondary);
}

void DepartureScreen::renderNoConnection() {
  renderCenteredMessage("Keine Verbindung", display_.theme().secondary);
}

// =============================================================================
// Ellipsize `buf` (Latin-1, in place) until it fits `maxW` px in the Sprite's
// current font (§4.1: measure against the loaded font, never a hard pixel cap).
// The ellipsis is ".." (two ASCII dots), NOT the Unicode '…' (U+2026): the GFXFF
// font only spans 0x20-0xFF, so '…' is not a glyph — utf8ToLatin1() would have
// reduced it to '?'. ".." is always present and keeps the result width-bounded.
// =============================================================================
void DepartureScreen::ellipsize(TFT_eSprite& sp, char* buf, size_t /*cap*/,
                                int16_t maxW) {
  if (maxW <= 0) { buf[0] = '\0'; return; }
  if (sp.textWidth(buf) <= maxW) return;  // already fits

  const char* ell = "..";                 // GFXFF-safe ellipsis (always present)
  const int16_t ellW = sp.textWidth(ell);
  int len = (int)strlen(buf);
  while (len > 0) {
    buf[len] = '\0';
    if (sp.textWidth(buf) + ellW <= maxW) break;
    --len;
  }
  // Append the ellipsis (there is always room in `buf`: we only shortened it).
  strcat(buf, ell);
}

#endif  // !KVB_NATIVE_TEST
