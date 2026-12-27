#pragma once

#include "screensaver_pin_ui.h"
#include "tile_pin_hook.h"

// Keypad for a single PIN protected tile. Unlike the screen lock it can be
// cancelled, and it closes itself when left alone.
struct TilePinUi {
  lv_obj_t *overlay{nullptr};
  lv_obj_t *label{nullptr};
  lv_timer_t *timer{nullptr};
  const lv_font_t *label_font{nullptr}, *key_font{nullptr}, *icon_font{nullptr};
  std::string entry;
  std::function<void()> on_success;
  uint8_t failures{0};
  uint32_t blocked_at{0};
  bool blocked{false};
};
inline TilePinUi &tile_pin_ui() {
  static TilePinUi ui;
  return ui;
}
inline constexpr uint32_t TILE_PIN_IDLE_MS = 30000;
inline constexpr uint32_t TILE_PIN_BLOCK_MS = 30000;
inline constexpr uint8_t TILE_PIN_ATTEMPTS = 5;
inline void tile_pin_hide() {
  auto &ui = tile_pin_ui();
  if (ui.timer) lv_timer_del(ui.timer);
  if (ui.overlay) lv_obj_del(ui.overlay);
  ui.timer = nullptr;
  ui.overlay = ui.label = nullptr;
  ui.entry.clear();
  ui.on_success = nullptr;
}
inline void tile_pin_message(const char *text) {
  if (tile_pin_ui().label) lv_label_set_display_text(tile_pin_ui().label, espcontrol_i18n(text));
}
inline void tile_pin_key_cb(lv_event_t *event) {
  auto &ui = tile_pin_ui();
  const char *key = static_cast<const char *>(lv_event_get_user_data(event));
  if (!key || !ui.label) return;
  if (ui.blocked && lv_tick_elaps(ui.blocked_at) >= TILE_PIN_BLOCK_MS) {
    ui.blocked = false;
    ui.failures = 0;
  }
  const bool back = std::strcmp(key, "back") == 0;
  if (back && ui.entry.empty()) {
    // Delete only after LVGL has finished dispatching this click.
    lv_async_call([](void *) { tile_pin_hide(); }, nullptr);
    return;
  }
  if (!espcontrol::screensaver_pin().has_pin()) {
    tile_pin_message("No PIN set");
    return;
  }
  if (ui.blocked) {
    tile_pin_message("Try again later");
    return;
  }
  if (std::strcmp(key, "submit") == 0) {
    if (espcontrol::screensaver_pin().matches(ui.entry)) {
      ui.failures = 0;
      lv_async_call([](void *) {
        auto success = std::move(tile_pin_ui().on_success);
        tile_pin_hide();
        if (success) success();
      }, nullptr);
      return;
    }
    ui.entry.clear();
    if (++ui.failures >= TILE_PIN_ATTEMPTS) {
      ui.blocked = true;
      ui.blocked_at = lv_tick_get();
      tile_pin_message("Try again later");
    } else {
      tile_pin_message("Incorrect PIN");
    }
    return;
  }
  if (back) ui.entry.clear();
  else if (ui.entry.size() < 16 && key[0] >= '0' && key[0] <= '9') ui.entry += key[0];
  std::string masked;
  for (size_t i = 0; i < ui.entry.size(); ++i) masked += "\u2022";
  lv_label_set_display_text(ui.label, ui.entry.empty() ? espcontrol_i18n("Enter Pin") : masked.c_str());
}
inline void tile_pin_show(std::function<void()> on_success) {
  auto &ui = tile_pin_ui();
  if (ui.overlay || espcontrol::screensaver_pin().locked()) return;
  const auto layout = control_modal_calc_layout(100);
  ui.overlay = lv_obj_create(lv_layer_top());
  control_modal_style_overlay(ui.overlay);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(ui.overlay, true);
  auto *panel = control_modal_create_panel(ui.overlay, control_modal_card_radius(nullptr));
  if (!panel) {
    tile_pin_hide();
    return;
  }
  control_modal_apply_panel_layout(ui.overlay, panel, layout, 0);
  ui.label = pin_keypad_create(panel, layout, ui.label_font, ui.key_font, ui.icon_font, 100, tile_pin_key_cb,
                               espcontrol::screensaver_pin().randomize_keypad(), true, layout.inset);
  ui.on_success = std::move(on_success);
  tile_pin_message(espcontrol::screensaver_pin().has_pin() ? "Enter Pin" : "No PIN set");
  lv_display_trigger_activity(nullptr);
  ui.timer = lv_timer_create([](lv_timer_t *) {
    if (lv_display_get_inactive_time(nullptr) >= TILE_PIN_IDLE_MS) tile_pin_hide();
  }, 1000, nullptr);
}
// Called whenever the display mode changes: registers the keypad with the grid
// and makes sure it is never left open behind the screensaver.
inline void tile_pin_refresh(bool active, const lv_font_t *label_font, const lv_font_t *key_font,
                             const lv_font_t *icon_font) {
  auto &ui = tile_pin_ui();
  ui.label_font = label_font;
  ui.key_font = key_font;
  ui.icon_font = icon_font;
  tile_pin_prompt() = tile_pin_show;
  if (!active) tile_pin_hide();
}
