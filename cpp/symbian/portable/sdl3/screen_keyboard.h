// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#ifndef SYMBIAN_PORTABLE_SDL3_SCREEN_KEYBOARD_H_
#define SYMBIAN_PORTABLE_SDL3_SCREEN_KEYBOARD_H_

#include <vector>

#include <absl/base/nullability.h>

#include "gl_presenter.h"

namespace symbian::sdl3 {

// A touch QWERTY keyboard across the bottom of the window. Touch-only Belle
// phones have no front-end processor for a bare Window Server client.
class ScreenKeyboard final {
 public:
  enum class Action { kNone, kText, kBackspace, kReturn, kHide };

  struct Result {
    Action action = Action::kNone;
    char text[2] = {};
  };

  void Show();
  void Hide() { shown_ = false; }
  bool shown() const { return shown_; }

  // True if the keyboard owns a press at this window position.
  bool Contains(int x, int y, int window_width, int window_height) const;
  // Handles a press inside the keyboard.
  Result Press(int x, int y, int window_width, int window_height);
  // Appends the keyboard's rectangles for the current window size.
  void Draw(int window_width, int window_height,
            std::vector<OverlayRect>* absl_nonnull overlay) const;

 private:
  bool shown_ = false;
  bool shift_ = true;
};

}  // namespace symbian::sdl3

#endif  // SYMBIAN_PORTABLE_SDL3_SCREEN_KEYBOARD_H_
