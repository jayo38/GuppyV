#include "led_panel.h"
#include "theme_colors.h"
#include "portrait_ui.h"
#include "left_scrollbar.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"
#include <algorithm>
#include <cmath>
#include <iterator>

LV_IMG_DECLARE(cancel);
LV_IMG_DECLARE(light_img);
LV_IMG_DECLARE(back);

LedPanel::LedPanel(KWebSocketClient &websocket_client, std::mutex &lock)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , ledpanel_cont(lv_obj_create(lv_scr_act()))
  , leds_cont(lv_obj_create(ledpanel_cont))
  , back_btn(ledpanel_cont, &back, "Back", &LedPanel::_handle_callback, this)
{
    lv_obj_clear_flag(ledpanel_cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(ledpanel_cont, lv_pct(100), lv_pct(100));
    lv_obj_set_style_pad_all(ledpanel_cont, 0, 0);

    if (KUtils::is_portrait()) {
      lv_obj_set_flex_flow(ledpanel_cont, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_style_pad_all(ledpanel_cont, 8, 0);
      lv_obj_set_style_pad_row(ledpanel_cont, 8, 0);
      lv_obj_set_style_border_width(ledpanel_cont, 0, 0);
      lv_obj_set_style_bg_color(ledpanel_cont, lv_color_hex(TC_BG), 0);
      lv_obj_set_style_bg_opa(ledpanel_cont, LV_OPA_COVER, 0);
      lv_obj_t *t = pui_title(ledpanel_cont, LV_SYMBOL_CHARGE "  LEDs");
      lv_obj_move_to_index(t, 0);

      lv_obj_set_width(leds_cont, LV_PCT(100));
      lv_obj_set_height(leds_cont, LV_SIZE_CONTENT);
      lv_obj_set_flex_grow(leds_cont, 1);
      lv_obj_set_flex_flow(leds_cont, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_style_pad_all(leds_cont, 0, 0);
      lv_obj_set_style_pad_row(leds_cont, 8, 0);
      lv_obj_set_style_bg_opa(leds_cont, LV_OPA_TRANSP, 0);
      lv_obj_set_style_border_width(leds_cont, 0, 0);
      add_left_scrollbar(leds_cont);

      lv_obj_t *empty = pui_card(leds_cont);
      lv_obj_t *el = pui_label(empty, "No LEDs configured in printer.cfg", &lv_font_montserrat_14, TC_TEXT2);
      lv_label_set_long_mode(el, LV_LABEL_LONG_WRAP);
      lv_obj_set_width(el, LV_PCT(100));
      lv_obj_set_style_text_align(el, LV_TEXT_ALIGN_CENTER, 0);

      pui_back(back_btn);
    } else {
      lv_obj_center(leds_cont);
      lv_obj_set_size(leds_cont, lv_pct(80), lv_pct(100));
      lv_obj_set_flex_flow(leds_cont, LV_FLEX_FLOW_COLUMN);
#ifdef GUPPY_SMALL_SCREEN
      lv_obj_set_style_pad_bottom(leds_cont, 60, 0);
#endif
      lv_obj_align(back_btn.get_container(), LV_ALIGN_BOTTOM_RIGHT, 0, -20);
    }

    ws.register_notify_update(this);
}

LedPanel::~LedPanel() {
  if (ledpanel_cont != NULL) {
    lv_obj_del(ledpanel_cont);
    ledpanel_cont = NULL;
  }

  leds.clear();

  ws.unregister_notify_update(this);
}

namespace {
  struct Swatch { uint32_t show; float r, g, b; };
  const Swatch SWATCHES[] = {
    {0xFFFFFF, 1.0f, 1.0f, 1.0f},   {0xFFC98A, 1.0f, 0.62f, 0.28f},
    {0xFF3B30, 1.0f, 0.0f, 0.0f},   {0xFF9500, 1.0f, 0.35f, 0.0f},
    {0x34C759, 0.0f, 1.0f, 0.0f},   {0x0A84FF, 0.0f, 0.2f, 1.0f},
    {0xBF5AF2, 0.6f, 0.0f, 1.0f},
  };
}

/* value (output_pin) o color_data (tiras) -> brillo y color en pantalla */
void LedPanel::apply_state(const std::string &key, Light &l, const json &state) {
  if (!state.is_object()) return;
  auto v = state.find("value");
  if (v != state.end() && v->is_number()) {
    l.ui->update_value((int)std::lround(v->template get<double>() * 100));
  }
  auto c = state.find("color_data");
  // [[r, g, b, w], ...] : se toma el primer LED de la tira
  if (c == state.end() || !c->is_array() || c->empty() || !c->at(0).is_array()) return;
  const json &px = c->at(0);
  float got[4] = {0, 0, 0, 0}, top = 0;
  for (size_t i = 0; i < 4 && i < px.size(); i++) {
    if (!px[i].is_number()) return;
    got[i] = px[i].template get<float>();
    top = std::max(top, got[i]);
  }
  // apagada: se recuerda el ultimo color para volver a encender igual
  if (top > 0) {
    for (int i = 0; i < 4; i++) l.color[i] = got[i] / top;
    mark_swatch(l);
  }
  l.ui->update_value((int)std::lround(top * 100));
}

void LedPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  if (leds.empty()) return;
  auto p = j.find("params");
  if (p == j.end() || !p->is_array() || p->empty() || !p->at(0).is_object()) return;
  const json &st = p->at(0);
  for (auto &l : leds) {
    auto it = st.find(l.first);
    if (it != st.end()) apply_state(l.first, l.second, *it);
  }
}

void LedPanel::init(json &l) {
  std::lock_guard<std::mutex> lock(lv_lock);
  leds.clear();
  lv_obj_clean(leds_cont);
  for (auto &led : l.items()) {
    const std::string key = led.key();
    std::string display_name = led.value()["display_name"].template get<std::string>();
    std::string lower = key;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    json set = State::get_instance()->get_data(
      json::json_pointer("/printer_state/configfile/settings/" + lower));

    Light light;
    light.pin = key.rfind("output_pin ", 0) == 0;
    bool is_binary = false;
    if (light.pin) {
      is_binary = !(set.is_object() && set.contains("pwm") && set["pwm"].is_boolean()
                    && set["pwm"].template get<bool>());
    } else if (key.rfind("led ", 0) == 0) {
      const bool known = set.is_object();
      light.rgb = known && (set.contains("red_pin") || set.contains("green_pin") || set.contains("blue_pin"));
      light.white = !light.rgb || set.contains("white_pin");
    } else {
      light.rgb = true;
      light.white = set.is_object() && set.contains("color_order")
        && set["color_order"].dump().find('W') != std::string::npos;
    }
    if (light.rgb && !light.white) {
      light.color[0] = light.color[1] = light.color[2] = 1;
      light.color[3] = 0;
    }

    light.ui = std::make_shared<SliderContainer>(leds_cont, display_name.c_str(), &cancel, "Off",
      &light_img, is_binary ? "On" : "Max", &LedPanel::_handle_led_update, this);
    if (is_binary) light.ui->hide_slider();
    light.ui->update_value(0);
    if (light.rgb) add_swatches(light);
    auto it = leds.insert({key, light}).first;
    apply_state(key, it->second, State::get_instance()->get_data(json::json_pointer("/printer_state/" + key)));
  }

  if (KUtils::is_portrait()) {
    if (leds.empty()) {
      lv_obj_t *empty = pui_card(leds_cont);
      lv_obj_t *el = pui_label(empty, "No LEDs configured in printer.cfg", &lv_font_montserrat_14, TC_TEXT2);
      lv_label_set_long_mode(el, LV_LABEL_LONG_WRAP);
      lv_obj_set_width(el, LV_PCT(100));
      lv_obj_set_style_text_align(el, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_obj_set_flex_align(leds_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(leds_cont, LV_OBJ_FLAG_SCROLLABLE);
    return;
  }

#ifdef GUPPY_SMALL_SCREEN
  const size_t scroll_threshold = 2;
#else
  const size_t scroll_threshold = 3;
#endif
  if (leds.size() > scroll_threshold) {
    lv_obj_set_flex_align(leds_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(leds_cont, LV_OBJ_FLAG_SCROLLABLE);
  } else {
    lv_obj_set_flex_align(leds_cont, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(leds_cont, LV_OBJ_FLAG_SCROLLABLE);
  }

  lv_obj_move_foreground(back_btn.get_container());
}

void LedPanel::foreground() {
  for (auto &l : leds) {
    apply_state(l.first, l.second,
      State::get_instance()->get_data(json::json_pointer("/printer_state/" + l.first)));
  }
  lv_obj_move_foreground(ledpanel_cont);
}

void LedPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == back_btn.get_container()) {
    lv_obj_move_background(ledpanel_cont);
  }
  else {
    spdlog::debug("Unknown action button pressed");
  }
}

void LedPanel::add_swatches(Light &l) {
  l.swatches = pui_row(l.ui->get_container());
  lv_obj_set_style_pad_column(l.swatches, 0, 0);
  lv_obj_set_style_pad_all(l.swatches, 4, 0);   // sitio para el aro
  for (const Swatch &sw : SWATCHES) {
    lv_obj_t *o = lv_obj_create(l.swatches);
    lv_obj_set_size(o, 25, 25);
    lv_obj_set_ext_click_area(o, 4);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(sw.show), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(TC_BORDER), 0);
    lv_obj_add_event_cb(o, &LedPanel::_handle_led_update, LV_EVENT_CLICKED, this);
  }
  mark_swatch(l);
}

/* Aro en el color que esta puesto, si es uno de los de la fila */
void LedPanel::mark_swatch(Light &l) {
  if (l.swatches == NULL) return;
  for (size_t i = 0; i < std::size(SWATCHES); i++) {
    const Swatch &s = SWATCHES[i];
    bool on = std::fabs(l.color[0] - s.r) + std::fabs(l.color[1] - s.g) + std::fabs(l.color[2] - s.b) < 0.15f;
    if (i == 0 && l.white && l.color[3] > 0.9f && l.color[0] + l.color[1] + l.color[2] < 0.1f) on = true;
    lv_obj_t *o = lv_obj_get_child(l.swatches, i);
    lv_obj_set_style_outline_width(o, on ? 2 : 0, 0);
    lv_obj_set_style_outline_pad(o, 2, 0);
    lv_obj_set_style_outline_color(o, lv_color_hex(TC_TITLE), 0);
  }
}

void LedPanel::send(const std::string &key, Light &l, int pct) {
  const std::string name = KUtils::get_obj_name(key);
  const double v = pct / 100.0;
  if (l.pin) {
    ws.gcode_script(fmt::format("SET_PIN PIN={} VALUE={:.2f}", name, v));
  } else {
    std::string g = fmt::format("SET_LED LED={}", name);
    if (l.rgb) g += fmt::format(" RED={:.3f} GREEN={:.3f} BLUE={:.3f}", l.color[0] * v, l.color[1] * v, l.color[2] * v);
    if (l.white) g += fmt::format(" WHITE={:.3f}", l.color[3] * v);
    ws.gcode_script(g);
  }
  l.ui->update_value(pct);
}

void LedPanel::handle_led_update(lv_event_t *event) {
  const lv_event_code_t code = lv_event_get_code(event);
  lv_obj_t *obj = lv_event_get_current_target(event);
  for (auto &e : leds) {
    Light &l = e.second;
    if (code == LV_EVENT_RELEASED && obj == l.ui->get_slider()) {
      send(e.first, l, lv_slider_get_value(obj));
    } else if (code != LV_EVENT_CLICKED) {
      continue;
    } else if (obj == l.ui->get_off()) {
      send(e.first, l, 0);
    } else if (obj == l.ui->get_max()) {
      send(e.first, l, 100);
    } else if (l.swatches != NULL && lv_obj_get_parent(obj) == l.swatches) {
      const uint32_t i = lv_obj_get_index(obj);
      const Swatch &s = SWATCHES[i];
      const bool only_white = i == 0 && l.white;   // el blanco propio se ve mejor
      l.color[0] = only_white ? 0 : s.r;
      l.color[1] = only_white ? 0 : s.g;
      l.color[2] = only_white ? 0 : s.b;
      l.color[3] = only_white ? 1 : 0;
      mark_swatch(l);
      const int now = lv_slider_get_value(l.ui->get_slider());
      send(e.first, l, now > 0 ? now : 100);
    } else {
      continue;
    }
    return;
  }
}
