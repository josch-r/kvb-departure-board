// =============================================================================
// IScreen.h — the screen interface for the multi-app framework (§6.1).
//
// CONTRACT (load-bearing — read before implementing a screen):
//  - update(nowMs) is NON-BLOCKING. It may read snapshots (e.g. the departure
//    provider, the clock) and recompute internal state, then return/set a
//    "dirty" flag. It must NEVER touch the network and NEVER block.
//  - ScreenManager calls render(true) ONCE right after onEnter() (full paint),
//    then each loop iteration calls update(); it calls render(false) ONLY when
//    update() reported dirty (partial / incremental paint).
//  - ONLY the UI/loop thread ever touches the TFT. The single shared row-Sprite
//    is owned by Display and pre-allocated once (no per-frame allocation).
//  - onTouch() receives a raw touch event already classified by Touch/
//    PowerManager (tap vs long-press); the first touch after a wake is swallowed
//    upstream and NOT delivered here.
//
// v1 registers exactly ONE screen (DepartureScreen), but the interface stays
// general so phase-2 screens slot in without changing ScreenManager.
// =============================================================================
#pragma once

#include <stdint.h>

// Classified touch event handed to a screen. Raw-only in v1 (no calibrated
// coordinates) — a long-press is the only gesture v1 acts on (theme toggle,
// handled by PowerManager/Touch before reaching the screen, but the hook is
// here for phase 2 tap-zone navigation).
enum class TouchKind : uint8_t {
  Tap,        // short press-and-release
  LongPress   // held >= LONGPRESS_MS
};

struct TouchEvent {
  TouchKind kind;
  int16_t   x;    // raw X (NOT pixel-mapped in v1); -1 if unknown
  int16_t   y;    // raw Y (NOT pixel-mapped in v1); -1 if unknown
};

class IScreen {
public:
  virtual ~IScreen() = default;

  // Called by ScreenManager when this screen becomes active. Set up any
  // per-activation state here. Must not block.
  virtual void onEnter() = 0;

  // Called when this screen is being deactivated. Release transient state.
  virtual void onExit() = 0;

  // Non-blocking tick. Recompute internal state from snapshots. Return true if
  // the visible content changed since the last render (i.e. needs render(false)).
  // nowMs is millis(); compare via elapsed() for rollover-safety.
  virtual bool update(uint32_t nowMs) = 0;

  // Paint the screen. full==true is the initial complete repaint after onEnter;
  // full==false is an incremental repaint requested because update() was dirty.
  // MUST run only on the UI/loop thread.
  virtual void render(bool full) = 0;

  // Handle a classified touch event. v1 DepartureScreen ignores taps.
  virtual void onTouch(const TouchEvent& ev) = 0;

  // Stable short identifier for logging / ScreenManager bookkeeping.
  virtual const char* name() const = 0;
};
