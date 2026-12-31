#include "skew_correction_panel.h"
#include "config.h"
#include "portrait_ui.h"
#include "state.h"
#include "utils.h"

#include <cmath>
#include <cstdlib>
#include <string>

namespace {

const char *PROFILE = "guppy";

json cfg(const std::string &path) {
  return State::get_instance()->get_data(json::json_pointer("/printer_state/configfile/" + path));
}

json saved_skew() { return cfg(std::string("settings/skew_correction ") + PROFILE + "/xy_skew"); }

json &on_conf() {
  Config *c = Config::get_instance();
  return c->get_json(c->df() + "skew_on");
}

bool is_on() {
  const json &j = on_conf();
  return j.is_boolean() && j.get<bool>() && saved_skew().is_number();
}

void set_on(bool on) {
  on_conf() = on;
  Config::get_instance()->save();
}

double degrees(double skew) { return std::atan(skew) * 180 / M_PI; }

/* La misma cuenta que Klipper, que con medidas imposibles da un error interno. */
double skew_of(double ac, double bd, double ad) {
  const double side = std::sqrt(2 * ac * ac + 2 * bd * bd - 4 * ad * ad) / 2;
  return std::tan(M_PI / 2 - std::acos((ac * ac - side * side - ad * ad) / (2 * side * ad)));
}

}  // namespace

bool SkewCorrectionPanel::is_enabled() {
  // seccion sin opciones: no sale en settings, solo en config
  return !cfg("config/skew_correction").is_null();
}

void SkewCorrectionPanel::restore(KWebSocketClient &ws) {
  if (is_on() && !KUtils::is_printing()) ws.gcode_script(std::string("SKEW_PROFILE LOAD=") + PROFILE);
}

SkewCorrectionPanel::SkewCorrectionPanel(KWebSocketClient &c)
  : ws(c)
  , panel_cont(lv_obj_create(lv_scr_act()))
{
  lv_obj_move_background(panel_cont);
  lv_obj_set_size(panel_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(panel_cont, 8, 0);
  lv_obj_set_style_pad_row(panel_cont, 8, 0);
  lv_obj_set_flex_flow(panel_cont, LV_FLEX_FLOW_COLUMN);
  pui_title(panel_cont, "Skew");

  list = pui_list(panel_cont);
  lv_obj_t *help = pui_label(list,
    "Turn the correction off and print a flat square, 100 mm or more. Then measure it with calipers, with its front edge towards you.",
    &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(help, LV_PCT(100));
  lv_label_set_long_mode(help, LV_LABEL_LONG_WRAP);

  lv_obj_t *card = pui_card(list);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  status = pui_label(card, "", &lv_font_montserrat_16, TC_TITLE);
  lv_obj_set_width(status, 10);
  lv_obj_set_flex_grow(status, 1);
  toggle_btn = pui_btn(card, "", TC_BTN_NEUTRAL, lv_color_hex(TC_TITLE));
  lv_obj_set_flex_grow(toggle_btn, 0);
  lv_obj_set_width(toggle_btn, 100);
  lv_obj_add_event_cb(toggle_btn, [](lv_event_t *e) {
    ((SkewCorrectionPanel *)lv_event_get_user_data(e))->toggle();
  }, LV_EVENT_CLICKED, this);

  static const char *NAMES[3] = {"Front left to\nback right", "Front right to\nback left", "Front edge"};
  for (int i = 0; i < 3; i++) {
    lv_obj_t *row = pui_row(list);
    pui_label(row, NAMES[i], &lv_font_montserrat_16, TC_TITLE);
    ta[i] = lv_textarea_create(row);
    lv_textarea_set_one_line(ta[i], true);
    lv_textarea_set_max_length(ta[i], 7);
    lv_textarea_set_accepted_chars(ta[i], "0123456789.");
    lv_textarea_set_placeholder_text(ta[i], "mm");
    lv_obj_set_width(ta[i], 110);
    lv_obj_set_style_pad_ver(ta[i], 11, 0);
    lv_obj_add_event_cb(ta[i], [](lv_event_t *e) {
      ((SkewCorrectionPanel *)lv_event_get_user_data(e))->show_kb(lv_event_get_target(e));
    }, LV_EVENT_CLICKED, this);
  }

  foot = pui_row(panel_cont);
  lv_obj_t *b = pui_btn(foot, "Save", TC_BTN_PRIMARY, lv_color_white());
  lv_obj_add_event_cb(b, [](lv_event_t *e) {
    ((SkewCorrectionPanel *)lv_event_get_user_data(e))->save();
  }, LV_EVENT_CLICKED, this);
  b = pui_btn(foot, LV_SYMBOL_LEFT "  Back", TC_BACK_BG, lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(b, [](lv_event_t *e) {
    lv_obj_move_background(((SkewCorrectionPanel *)lv_event_get_user_data(e))->panel_cont);
  }, LV_EVENT_CLICKED, this);

  // el Numpad comun es solo de enteros
  kb = lv_keyboard_create(panel_cont);
  static const char *map[] = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n",
                              LV_SYMBOL_BACKSPACE, "0", ".", LV_SYMBOL_OK, NULL};
  static const lv_btnmatrix_ctrl_t ctrl[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
  lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_USER_1, map, ctrl);
  lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_USER_1);
  lv_obj_set_size(kb, LV_PCT(100), LV_PCT(52));
  auto hide = [](lv_event_t *e) { ((SkewCorrectionPanel *)lv_event_get_user_data(e))->show_kb(NULL); };
  lv_obj_add_event_cb(kb, hide, LV_EVENT_READY, this);
  lv_obj_add_event_cb(kb, hide, LV_EVENT_CANCEL, this);
  show_kb(NULL);
}

SkewCorrectionPanel::~SkewCorrectionPanel() {
  if (panel_cont) lv_obj_del(panel_cont);
  panel_cont = NULL;
}

void SkewCorrectionPanel::show_kb(lv_obj_t *field) {
  lv_keyboard_set_textarea(kb, field);
  if (field) { lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(foot, LV_OBJ_FLAG_HIDDEN); }
  else { lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(foot, LV_OBJ_FLAG_HIDDEN); }
  lv_obj_update_layout(panel_cont);
  if (field) lv_obj_scroll_to_view(lv_obj_get_parent(field), LV_ANIM_OFF);
}

void SkewCorrectionPanel::refresh() {
  json s = saved_skew();
  const bool on = is_on();
  lv_label_set_text(status, !s.is_number() ? "Not measured yet"
    : fmt::format("{}\n{:.2f}°", on ? "Correction on" : "Correction off", degrees(s.template get<double>())).c_str());
  lv_label_set_text(lv_obj_get_child(toggle_btn, 0), on ? "Turn off" : "Turn on");
  if (s.is_number()) lv_obj_clear_flag(toggle_btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(toggle_btn, LV_OBJ_FLAG_HIDDEN);
}

void SkewCorrectionPanel::foreground() {
  for (lv_obj_t *t : ta) lv_textarea_set_text(t, "");
  show_kb(NULL);
  lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF);
  refresh();
  lv_obj_move_foreground(panel_cont);
}

void SkewCorrectionPanel::toggle() {
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  const bool on = !is_on();
  set_on(on);
  ws.gcode_script(on ? std::string("SKEW_PROFILE LOAD=") + PROFILE : "SET_SKEW CLEAR=1");
  refresh();
}

void SkewCorrectionPanel::save() {
  double v[3];
  for (int i = 0; i < 3; i++) {
    v[i] = std::atof(lv_textarea_get_text(ta[i]));
    if (v[i] <= 0) { KUtils::notify_toast("Enter the three lengths first.", 3000); return; }
  }
  const double deg = degrees(skew_of(v[0], v[1], v[2]));
  if (!(std::fabs(deg) < 3)) {   // tambien si no es un numero
    KUtils::notify_toast("Those lengths don't fit together.\nMeasure them again.", 4000);
    return;
  }
  const std::string g = fmt::format("SET_SKEW XY={:.3f},{:.3f},{:.3f}\nSKEW_PROFILE SAVE={}\nSAVE_CONFIG", v[0], v[1], v[2], PROFILE);
  KUtils::confirm(fmt::format("Skew: {:.2f}°. Save it?\n{}Klipper will restart.", deg,
      is_on() ? "Only if you printed the square with the correction off.\n" : ""), [this, g]() {
    if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
    set_on(true);
    ws.gcode_script(g);
    lv_obj_move_background(panel_cont);
  });
}
