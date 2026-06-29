// =============================================================================
// ScreenManager.cpp — drives the active IScreen (§6.1). Pure dispatch: it owns
// no TFT state of its own. v1 registers exactly ONE screen (DepartureScreen);
// the API stays general so phase-2 screens slot in (the switchTo() seam is kept
// but there is NO tap-zone navigation in v1).
//
// Theme toggle (§5): main.cpp handles the long-press by persisting the new theme
// (Settings) and swapping Display's palette, THEN dispatches a LongPress event
// here. A theme swap changes every color incl. the background, so the active
// screen must be FULLY repainted — render(false) would not refill the bg. So a
// LongPress triggers render(true). (DepartureScreen::onTouch itself stays a
// no-op for taps, per its contract.)
// =============================================================================
#if !defined(KVB_NATIVE_TEST)

#include "ScreenManager.h"

int ScreenManager::add(IScreen* screen) {
  if (!screen || count_ >= MAX_SCREENS) return -1;
  screens_[count_] = screen;
  return count_++;
}

void ScreenManager::begin() {
  if (count_ == 0) return;
  active_ = screens_[0];
  active_->onEnter();
  active_->render(true);  // initial full paint
}

void ScreenManager::switchTo(int index) {
  if (index < 0 || index >= count_ || screens_[index] == active_) return;
  if (active_) active_->onExit();
  active_ = screens_[index];
  active_->onEnter();
  active_->render(true);
}

void ScreenManager::update(uint32_t nowMs) {
  if (!active_) return;
  if (active_->update(nowMs)) active_->render(false);  // repaint only if dirty
}

void ScreenManager::dispatchTouch(const TouchEvent& ev) {
  if (!active_) return;
  active_->onTouch(ev);
  // A long-press is the theme-toggle gesture (§5): the palette was already
  // swapped by main.cpp before this dispatch, so force a full repaint to apply
  // the new background + colors across the whole screen.
  if (ev.kind == TouchKind::LongPress) active_->render(true);
}

#endif  // !KVB_NATIVE_TEST
