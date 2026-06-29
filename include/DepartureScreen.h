// =============================================================================
// DepartureScreen.h — the one v1 screen: line 9 @ Weyertal (§4).
//
// CONTRACT:
//  - Implements IScreen. Reads the departure snapshot via IDepartureProvider and
//    the time via Clock; renders through Display. NON-BLOCKING: update() only
//    recomputes from snapshots and flags dirty.
//  - Renders header (stop + clock) + ROW_COUNT rows, and ALL §4.2 states
//    (Boot/Connecting/No WiFi/No data/Empty/Stale/NTP-unsynced).
//  - Destination label is the deterministic terminus mapping (§4.1), minutes
//    are countdown-only with "sofort" for <=0; scheduled-only rows use the
//    secondary color; ellipsization measures against the loaded font.
//  - Dirty model (§6.1): update() diffs the view state, header clock, stale
//    flag and the rendered rows against a small cache; render(false) repaints
//    only when something changed. Rows compose into Display's shared Sprite.
// =============================================================================
#pragma once

#if !defined(KVB_NATIVE_TEST)

#include "IScreen.h"
#include "Display.h"
#include "IDepartureProvider.h"
#include "Clock.h"
#include "Types.h"
#include "config.h"   // ROW_COUNT (sizes the row cache)
#include <stdint.h>
#include <stddef.h>

class DepartureScreen : public IScreen {
public:
  DepartureScreen(Display& display, IDepartureProvider& provider, Clock& clock)
    : display_(display), provider_(provider), clock_(clock) {}

  void        onEnter() override;
  void        onExit() override;
  bool        update(uint32_t nowMs) override;
  void        render(bool full) override;
  void        onTouch(const TouchEvent& ev) override;
  const char* name() const override { return "departures"; }

private:
  // The §4.2 view states. Normal = the departure rows; the others are the
  // centered single-line messages / splash.
  enum class ViewState : uint8_t {
    Boot,          // startup splash (KVB / Weyertal)
    Connecting,    // WiFi not up yet -> "Verbinde..."
    NoWifi,        // WiFi hard-down  -> "Kein WLAN"
    NoConnection,  // WiFi up, no successful fetch -> "Keine Verbindung"
    Empty,         // fetch OK, 0 line-9 departures -> "Keine Abfahrten"
    Normal         // departure rows (also the stale-but-valid case)
  };

  // ---- state computation / diffing --------------------------------------
  ViewState computeState();
  bool rowChanged(const Departure& a, const Departure& b) const;

  // ---- render helpers (UI/loop thread only) -----------------------------
  void renderHeader();
  void renderBody();
  void renderBoot();
  void renderRows();
  void renderRow(int idx, int16_t y);
  void renderEmpty();
  void renderConnecting();
  void renderNoWifi();
  void renderNoConnection();
  void renderCenteredMessage(const char* msgUtf8, uint16_t color);
  void ellipsize(TFT_eSprite& sp, char* buf, size_t cap, int16_t maxW);

  Display&            display_;
  IDepartureProvider& provider_;
  Clock&              clock_;

  // ---- cached visible state (for the dirty model, §6.1) -----------------
  ViewState state_ = ViewState::Boot;
  Departure shown_[ROW_COUNT];      // last-rendered rows
  int       shownCount_ = -1;       // count cached (-1 = nothing rendered yet)
  char      clockText_[6] = {0};    // "HH:MM" or "" when NTP-unsynced
  bool      staleShown_ = false;    // last-rendered stale-dot state
  bool      bodyDirty_ = false;     // set by update() when the body (not just the
                                    // header clock/dot) must repaint; read by
                                    // render(false). Both run on the UI thread.
};

#endif  // !KVB_NATIVE_TEST
