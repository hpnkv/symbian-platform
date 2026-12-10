// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#include "screen_keyboard.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

#include <absl/base/nullability.h>

namespace symbian::sdl3 {
namespace {

// Layout units: an 800 x 202 panel scaled to the window width.
constexpr int kDesignWidth = 800;
constexpr int kDesignHeight = 202;
constexpr int kDesignTop = 398;

constexpr int kBackspace = -1;
constexpr int kShift = -2;
constexpr int kReturn = -3;
constexpr int kHide = -4;

struct Key {
  int x, y, width, height;
  const char* absl_nonnull label;
  int action;  // Positive values are characters.
};

constexpr std::array<Key, 41> kKeys = {{
    {30, 404, 68, 40, "1", '1'},   {104, 404, 68, 40, "2", '2'},
    {178, 404, 68, 40, "3", '3'},  {252, 404, 68, 40, "4", '4'},
    {326, 404, 68, 40, "5", '5'},  {400, 404, 68, 40, "6", '6'},
    {474, 404, 68, 40, "7", '7'},  {548, 404, 68, 40, "8", '8'},
    {622, 404, 68, 40, "9", '9'},  {696, 404, 74, 40, "0", '0'},
    {30, 450, 68, 40, "Q", 'q'},   {104, 450, 68, 40, "W", 'w'},
    {178, 450, 68, 40, "E", 'e'},  {252, 450, 68, 40, "R", 'r'},
    {326, 450, 68, 40, "T", 't'},  {400, 450, 68, 40, "Y", 'y'},
    {474, 450, 68, 40, "U", 'u'},  {548, 450, 68, 40, "I", 'i'},
    {622, 450, 68, 40, "O", 'o'},  {696, 450, 74, 40, "P", 'p'},
    {30, 496, 68, 40, "A", 'a'},   {104, 496, 68, 40, "S", 's'},
    {178, 496, 68, 40, "D", 'd'},  {252, 496, 68, 40, "F", 'f'},
    {326, 496, 68, 40, "G", 'g'},  {400, 496, 68, 40, "H", 'h'},
    {474, 496, 68, 40, "J", 'j'},  {548, 496, 68, 40, "K", 'k'},
    {622, 496, 68, 40, "L", 'l'},  {696, 496, 74, 40, "<DEL", kBackspace},
    {30, 542, 74, 46, "ABC", kShift}, {110, 542, 58, 46, "Z", 'z'},
    {172, 542, 58, 46, "X", 'x'},  {234, 542, 58, 46, "C", 'c'},
    {296, 542, 58, 46, "V", 'v'},  {358, 542, 58, 46, "B", 'b'},
    {420, 542, 58, 46, "N", 'n'},  {482, 542, 58, 46, "M", 'm'},
    {544, 542, 74, 46, "SPC", ' '}, {622, 542, 74, 46, "OK", kReturn},
    {700, 542, 70, 46, "HIDE", kHide},
}};

// 5 x 7 glyphs for the labels above.
const std::uint8_t* absl_nonnull Glyph(char c) {
  if (c >= 'a' && c <= 'z') {
    c = static_cast<char>(c - 'a' + 'A');
  }
  struct Entry {
    char c;
    std::uint8_t rows[7];
  };
  static constexpr std::uint8_t kBlank[7] = {};
  static constexpr Entry kTable[] = {
      {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
      {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
      {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
      {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
      {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
      {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
      {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
      {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
      {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
      {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
      {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
      {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
      {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
      {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
      {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
      {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
      {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
      {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
      {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
      {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
      {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
      {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
      {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
      {'N', {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}},
      {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
      {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
      {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
      {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
      {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
      {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
      {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
      {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
      {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}},
      {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
      {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
      {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
      {'<', {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}},
  };
  for (const Entry& entry : kTable) {
    if (entry.c == c) {
      return entry.rows;
    }
  }
  return kBlank;
}

struct Layout {
  float scale = 1;
  float top = 0;

  Layout(int window_width, int window_height) {
    scale = static_cast<float>(window_width) / kDesignWidth;
    // Leave at least half of a short window to the app.
    scale = std::min(scale, static_cast<float>(window_height) / 2.0F /
                                kDesignHeight);
    top = static_cast<float>(window_height) - kDesignHeight * scale;
  }

  float left(int window_width) const {
    return (static_cast<float>(window_width) - kDesignWidth * scale) / 2.0F;
  }
};

void AddText(float center_x, float center_y, const char* absl_nonnull text,
             float pixel, std::uint32_t rgba,
             std::vector<OverlayRect>* absl_nonnull overlay) {
  const int length = static_cast<int>(std::strlen(text));
  const float x0 = center_x - (length * 6 - 1) * pixel / 2.0F;
  const float y0 = center_y - 7 * pixel / 2.0F;
  for (int index = 0; index < length; ++index) {
    const std::uint8_t* absl_nonnull rows = Glyph(text[index]);
    for (int row = 0; row < 7; ++row) {
      for (int bit = 0; bit < 5; ++bit) {
        if ((rows[row] & (1 << (4 - bit))) != 0) {
          overlay->push_back({x0 + (index * 6 + bit) * pixel,
                              y0 + row * pixel, pixel, pixel, rgba});
        }
      }
    }
  }
}

}  // namespace

void ScreenKeyboard::Show() {
  shown_ = true;
  shift_ = true;
}

bool ScreenKeyboard::Contains(int x, int y, int window_width,
                              int window_height) const {
  return shown_ && y >= Layout(window_width, window_height).top;
}

ScreenKeyboard::Result ScreenKeyboard::Press(int x, int y, int window_width,
                                             int window_height) {
  Result result;
  const Layout layout(window_width, window_height);
  const float design_x = (x - layout.left(window_width)) / layout.scale;
  const float design_y = (y - layout.top) / layout.scale + kDesignTop;
  for (const Key& key : kKeys) {
    if (design_x < key.x || design_x >= key.x + key.width ||
        design_y < key.y || design_y >= key.y + key.height) {
      continue;
    }
    switch (key.action) {
      case kBackspace:
        result.action = Action::kBackspace;
        break;
      case kShift:
        shift_ = !shift_;
        break;
      case kReturn:
        shown_ = false;
        result.action = Action::kReturn;
        break;
      case kHide:
        shown_ = false;
        result.action = Action::kHide;
        break;
      default: {
        char c = static_cast<char>(key.action);
        if (shift_ && c >= 'a' && c <= 'z') {
          c = static_cast<char>(c - 'a' + 'A');
          shift_ = false;
        }
        result.action = Action::kText;
        result.text[0] = c;
        break;
      }
    }
    break;
  }
  return result;
}

void ScreenKeyboard::Draw(int window_width, int window_height,
                          std::vector<OverlayRect>* absl_nonnull overlay) const {
  if (!shown_) {
    return;
  }
  const Layout layout(window_width, window_height);
  const float left = layout.left(window_width);
  const float scale = layout.scale;
  overlay->push_back({0, layout.top, static_cast<float>(window_width),
                      kDesignHeight * scale, 0x141820E8});
  overlay->push_back({0, layout.top, static_cast<float>(window_width),
                      std::max(1.0F, 2 * scale), 0x82B45AFF});
  const float pixel = std::max(1.0F, static_cast<float>(
                                         static_cast<int>(2 * scale + 0.5F)));
  for (const Key& key : kKeys) {
    std::uint32_t background = 0x343C4AF5;
    if (key.action == kReturn) {
      background = 0x388238FA;
    } else if (key.action == kBackspace || key.action == kHide) {
      background = 0x783A3AFA;
    } else if (key.action == kShift && shift_) {
      background = 0x4C76A8FA;
    }
    const float x = left + key.x * scale;
    const float y = layout.top + (key.y - kDesignTop) * scale;
    const float width = key.width * scale;
    const float height = key.height * scale;
    overlay->push_back({x, y, width, height, background});
    overlay->push_back({x, y, width, std::max(1.0F, scale), 0xB4C3D28C});
    const char* absl_nonnull label = key.label;
    char letter[2] = {};
    if (key.action >= 'a' && key.action <= 'z') {
      letter[0] = static_cast<char>(shift_ ? key.action - 'a' + 'A'
                                           : key.action);
      label = letter;
    } else if (key.action == kShift) {
      label = shift_ ? "ABC" : "abc";
    }
    AddText(x + width / 2, y + height / 2, label, pixel, 0xF5F8FAFF, overlay);
  }
}

}  // namespace symbian::sdl3
