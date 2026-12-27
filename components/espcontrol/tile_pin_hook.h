#pragma once

#include <functional>

// The grid asks for the panel PIN through this hook; the keypad that needs the
// LVGL modal helpers registers itself from tile_pin_ui.h.
inline std::function<void(std::function<void()>)> &tile_pin_prompt() {
  static std::function<void(std::function<void()>)> prompt;
  return prompt;
}
