#include "quick_adjust.h"
#include "numpad.h"
#include "portrait_ui.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>

namespace {

QuickAdjust::Spec spec;
lv_obj_t *overlay = NULL;
lv_obj_t *value_lbl = NULL;
lv_obj_t *set_lbl = NULL;
Numpad *numpad = NULL;

void show_value() {
  const std::string v = fmt::format("{}{}", spec.value, spec.unit);
  lv_label_set_text(value_lbl, v.c_str());
  lv_label_set_text(set_lbl, (spec.verb + " " + v).c_str());
}

void change_to(int v) {
  spec.value = std::max(spec.min, std::min(spec.max, v));
  if (overlay) show_value();
}

lv_obj_t *make_btn(lv_obj_t *row, const char *txt, const lv_font_t *font, lv_coord_t h) {
  lv_obj_t *b = lv_btn_create(row);
  lv_obj_set_height(b, h);
  lv_obj_set_flex_grow(b, 1);
  lv_obj_set_style_pad_hor(b, 2, 0);
  lv_obj_set_style_radius(b, 12, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(TC_BTN_NEUTRAL), 0);
  lv_obj_center(pui_label(b, txt, font, TC_TITLE));
  return b;
}

// el numero va en user_data del boton
void step_cb(lv_event_t *e) {
  const lv_event_code_t c = lv_event_get_code(e);
  if (c != LV_EVENT_SHORT_CLICKED && c != LV_EVENT_LONG_PRESSED_REPEAT) return;
  change_to(spec.value + (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e)));
}

}  // namespace

void QuickAdjust::close() {
  if (numpad) numpad->hide();
  if (overlay == NULL) return;
  lv_obj_del_async(overlay);
  overlay = NULL;
}

void QuickAdjust::open(const Spec &s) {
  close();
  spec = s;
  spec.value = std::max(spec.min, std::min(spec.max, spec.value));

  overlay = lv_obj_create(lv_layer_top());
  KUtils::style_dialog_overlay(overlay);
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_add_event_cb(overlay, [](lv_event_t *e) {   // tocar fuera cierra sin cambiar nada
    if (lv_event_get_target(e) == lv_event_get_current_target(e)) QuickAdjust::close();
  }, LV_EVENT_CLICKED, NULL);

  lv_obj_t *box = lv_obj_create(overlay);
  KUtils::style_dialog_box(box);
  lv_obj_set_style_radius(box, 16, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, 10, 0);
  if (ui::landscape()) {
    lv_obj_set_size(box, 360, LV_SIZE_CONTENT);
    lv_obj_center(box);
  } else {
    lv_obj_set_size(box, LV_PCT(96), LV_SIZE_CONTENT);
    lv_obj_align(box, LV_ALIGN_BOTTOM_MID, 0, -6);
  }

  lv_obj_t *top = pui_row(box);
  pui_title(top, spec.title.c_str());
  lv_obj_t *x = make_btn(top, LV_SYMBOL_CLOSE, &lv_font_montserrat_16, 38);
  lv_obj_set_flex_grow(x, 0);
  lv_obj_set_width(x, 46);
  lv_obj_add_event_cb(x, [](lv_event_t *) { QuickAdjust::close(); }, LV_EVENT_CLICKED, NULL);

  // valor; al tocarlo sale el teclado
  lv_obj_t *mid = lv_btn_create(box);
  lv_obj_set_size(mid, LV_PCT(100), 58);
  lv_obj_set_style_radius(mid, 12, 0);
  lv_obj_set_style_shadow_width(mid, 0, 0);
  lv_obj_set_style_bg_color(mid, lv_color_hex(TC_DEEP), 0);
  value_lbl = pui_label(mid, "", &lv_font_montserrat_32, spec.color);
  lv_obj_center(value_lbl);
  lv_obj_align(pui_label(mid, LV_SYMBOL_KEYBOARD, &lv_font_montserrat_16, TC_TEXT2), LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_add_event_cb(mid, [](lv_event_t *) {
    if (numpad == NULL) numpad = new Numpad(lv_layer_top());
    numpad->set_callback([](double v) { change_to((int)v); });
    numpad->foreground_reset(spec.value);
  }, LV_EVENT_CLICKED, NULL);

  lv_obj_t *steps = pui_row(box);
  for (int d : {-spec.big_step, -spec.step, spec.step, spec.big_step}) {
    lv_obj_t *b = make_btn(steps, fmt::format("{}{}", d < 0 ? "-" : "+", std::abs(d)).c_str(), &lv_font_montserrat_18, 50);
    lv_obj_set_user_data(b, (void *)(intptr_t)d);
    lv_obj_add_event_cb(b, step_cb, LV_EVENT_ALL, NULL);
  }

  if (!spec.presets.empty()) {
    lv_obj_t *row = pui_row(box);
    for (int p : spec.presets) {
      lv_obj_t *b = make_btn(row, fmt::format("{}{}", p, spec.unit).c_str(), &lv_font_montserrat_14, 38);
      lv_obj_set_user_data(b, (void *)(intptr_t)p);
      lv_obj_add_event_cb(b, [](lv_event_t *e) {
        change_to((int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e)));
      }, LV_EVENT_CLICKED, NULL);
    }
  }

  if (!spec.note.empty()) {
    lv_obj_t *n = pui_label(box, spec.note.c_str(), &lv_font_montserrat_12, TC_TEXT2);
    lv_obj_set_width(n, LV_PCT(100));
    lv_label_set_long_mode(n, LV_LABEL_LONG_WRAP);
  }

  lv_obj_t *row = pui_row(box);
  lv_obj_t *ok = make_btn(row, "", &lv_font_montserrat_18, 52);
  lv_obj_set_style_bg_color(ok, lv_color_hex(TC_BTN_PRIMARY), 0);
  set_lbl = lv_obj_get_child(ok, 0);
  lv_obj_set_style_text_color(set_lbl, lv_color_white(), 0);
  lv_obj_add_event_cb(ok, [](lv_event_t *) {
    if (overlay == NULL) return;   // segundo toque mientras se cierra
    auto fn = spec.apply;
    const int v = spec.value;
    QuickAdjust::close();
    if (fn) fn(v);
  }, LV_EVENT_CLICKED, NULL);
  show_value();
}
