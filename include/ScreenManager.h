// =============================================================================
// ScreenManager.h — drives the active IScreen (§6.1).
//
// CONTRACT:
//  - Holds the registered screens; v1 registers exactly ONE (DepartureScreen)
//    but the API stays general for phase-2 navigation.
//  - On switch: calls old->onExit(), new->onEnter(), then new->render(true).
//  - Each loop: calls active->update(nowMs); if it returns dirty, calls
//    active->render(false). Pure dispatch — no TFT access of its own.
//  - Routes classified touch events to the active screen's onTouch().
// =============================================================================
#pragma once

#if !defined(KVB_NATIVE_TEST)

#include <stdint.h>
#include "IScreen.h"

class ScreenManager {
public:
  static constexpr int MAX_SCREENS = 4;  // headroom for phase-2 screens

  ScreenManager() = default;

  // Register a screen. Returns its index, or -1 if full. The first registered
  // screen becomes active (after begin()).
  int add(IScreen* screen);

  // Activate the first registered screen (onEnter + initial full render).
  void begin();

  // Switch to a registered screen by index (onExit/onEnter/full render).
  void switchTo(int index);

  // Per-loop tick: update() the active screen and render(false) if dirty.
  void update(uint32_t nowMs);

  // Forward a classified touch event to the active screen.
  void dispatchTouch(const TouchEvent& ev);

  IScreen* active() { return active_; }

private:
  IScreen* screens_[MAX_SCREENS] = {nullptr, nullptr, nullptr, nullptr};
  int      count_  = 0;
  IScreen* active_ = nullptr;
};

#endif  // !KVB_NATIVE_TEST
