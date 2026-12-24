#include "filament_sensors.h"
#include "state.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cctype>

namespace FilamentSensors {

static std::vector<FilamentSensor> list;
static std::function<void()> changed;

static bool is_sensor(const std::string &key) {
  return key.rfind("filament_switch_sensor ", 0) == 0 || key.rfind("filament_motion_sensor ", 0) == 0;
}

static bool read(FilamentSensor &s, const json &v) {
  const bool d = s.detected, e = s.enabled;
  if (!v.is_object()) return false;
  if (v.contains("filament_detected") && v["filament_detected"].is_boolean()) s.detected = v["filament_detected"].get<bool>();
  // Klipper manda solo lo que cambia: sin "enabled" sigue como estaba (es 0/1 o true/false)
  if (v.contains("enabled")) {
    if (v["enabled"].is_boolean()) s.enabled = v["enabled"].get<bool>();
    else if (v["enabled"].is_number()) s.enabled = v["enabled"].get<double>() != 0;
  }
  return d != s.detected || e != s.enabled;
}

const std::vector<FilamentSensor> &all() { return list; }

void load() {
  list.clear();
  auto ps = State::get_instance()->get_data("/printer_state"_json_pointer);
  if (ps.is_object()) {
    for (auto &el : ps.items()) {
      if (!is_sensor(el.key())) continue;
      FilamentSensor s;
      s.key = el.key();
      s.name = s.key.substr(s.key.find_last_of(' ') + 1);
      s.label = s.name;
      std::replace(s.label.begin(), s.label.end(), '_', ' ');
      if (!s.label.empty()) s.label[0] = std::toupper((unsigned char)s.label[0]);
      std::string low = s.name;
      std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return std::tolower(c); });
      s.cutter = low.find("cut") != std::string::npos || low.find("corte") != std::string::npos
        || low.find("cortador") != std::string::npos;
      read(s, el.value());
      list.push_back(s);
    }
  }
  if (changed) changed();
}

// configfile/settings trae tambien los valores por defecto, con las secciones en minusculas
static bool pauses_alone(const FilamentSensor &s) {
  std::string key = s.key;
  std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return std::tolower(c); });
  auto cfg = State::get_instance()->get_data("/printer_state/configfile/settings"_json_pointer);
  if (!cfg.is_object() || !cfg.contains(key) || !cfg[key].is_object()) return false;
  auto it = cfg[key].find("pause_on_runout");
  return it != cfg[key].end() && it->is_boolean() && it->get<bool>();
}

bool apply(json &status, bool &runout, bool &pauses) {
  bool any = false;
  runout = pauses = false;
  if (!status.is_object()) return false;
  for (auto &s : list) {
    auto it = status.find(s.key);
    if (it == status.end()) continue;
    const bool had = s.detected;
    if (!read(s, *it)) continue;
    any = true;
    if (had && s.missing()) {
      runout = true;
      if (pauses_alone(s)) pauses = true;
    }
  }
  if (any && changed) changed();
  return any;
}

const FilamentSensor *first_missing() {
  for (auto &s : list) if (s.missing()) return &s;
  return NULL;
}

int watched() {
  return std::count_if(list.begin(), list.end(), [](const FilamentSensor &s) { return !s.cutter; });
}

void on_change(std::function<void()> cb) { changed = cb; }

}  // namespace FilamentSensors

FilamentSensorRow::FilamentSensorRow(KWebSocketClient &websocket, std::mutex &l, lv_obj_t *parent,
  std::function<void(bool)> layout_cb)
  : ws(websocket)
  , lv_lock(l)
  , layout(std::move(layout_cb))
  , row(lv_obj_create(parent))
  , dot(lv_obj_create(row))
  , text(lv_label_create(row))
{
  lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(row, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_bg_color(row, lv_color_hex(TC_BTN_NEUTRAL), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(row, 1, 0);
  lv_obj_set_style_border_color(row, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_radius(row, 12, 0);
  lv_obj_set_style_pad_ver(row, 0, 0);
  lv_obj_set_style_pad_hor(row, 12, 0);
  lv_obj_set_style_pad_column(row, 8, 0);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_remove_style_all(dot);
  lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(dot, 10, 10);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);

  lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
  lv_obj_set_width(text, 10);
  lv_obj_set_flex_grow(text, 1);
  lv_obj_set_style_text_font(text, &lv_font_montserrat_14, 0);

  lv_obj_t *more = lv_label_create(row);
  lv_label_set_text(more, LV_SYMBOL_RIGHT);
  lv_obj_set_style_text_font(more, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(more, lv_color_hex(TC_TEXT2), 0);

  lv_obj_add_event_cb(row, [](lv_event_t *e) {
    ((FilamentSensorRow *)lv_event_get_user_data(e))->open();
  }, LV_EVENT_CLICKED, this);

  FilamentSensors::on_change([this]() { refresh(); });
}

void FilamentSensorRow::refresh() {
  const auto &list = FilamentSensors::all();
  if (shown == list.empty()) {
    shown = !list.empty();
    if (shown) lv_obj_clear_flag(row, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    layout(shown);
  }

  uint32_t color = TC_OK;
  std::string msg = "Filament detected";
  const FilamentSensor *gone = FilamentSensors::first_missing();
  const bool any_on = std::any_of(list.begin(), list.end(),
    [](const FilamentSensor &s) { return s.enabled && !s.cutter; });
  if (FilamentSensors::watched() == 0) { color = TC_DISABLED; msg = "Sensors"; }
  else if (!any_on) { color = TC_DISABLED; msg = "Filament sensor off"; }
  else if (gone != NULL) {
    color = TC_WARN;
    msg = FilamentSensors::watched() > 1 ? "No filament: " + gone->label : "No filament";
  }
  lv_label_set_text(text, msg.c_str());
  lv_obj_set_style_bg_color(dot, lv_color_hex(color), 0);

  if (overlay == NULL) return;
  bool same = lines.size() == list.size();
  for (size_t i = 0; same && i < list.size(); i++) same = lines[i].key == list[i].key;
  if (!same) { close(); return; }   // Klipper ha vuelto con otros sensores
  for (size_t i = 0; i < list.size(); i++) {
    const FilamentSensor &s = list[i];
    const char *st = s.cutter ? (s.detected ? "Pressed" : "Not pressed") : (s.detected ? "Filament detected" : "No filament");
    lv_label_set_text(lines[i].state, s.enabled ? st : fmt::format("Off - {}", st).c_str());
    lv_obj_set_style_text_color(lines[i].state,
      lv_color_hex(!s.enabled || s.cutter ? TC_TEXT2 : s.detected ? TC_OK : TC_WARN), 0);
    if (s.enabled) lv_obj_add_state(lines[i].sw, LV_STATE_CHECKED);
    else lv_obj_clear_state(lines[i].sw, LV_STATE_CHECKED);
  }
}

void FilamentSensorRow::open() {
  if (overlay != NULL) return;
  overlay = lv_obj_create(lv_layer_top());
  KUtils::style_dialog_overlay(overlay);
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_t *box = lv_obj_create(overlay);
  KUtils::style_dialog_box(box);
  lv_obj_set_size(box, std::min<lv_coord_t>(ui::landscape() ? 380 : 252, ui::width() - 16), LV_SIZE_CONTENT);
  lv_obj_set_style_max_height(box, LV_PCT(96), 0);
  lv_obj_center(box);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(box, 10, 0);

  lv_obj_t *title = lv_label_create(box);
  lv_label_set_text(title, "Filament sensors");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(TC_TITLE), 0);

  // con un MMU puede haber muchos: la lista se desplaza
  lv_obj_t *body = lv_obj_create(box);
  lv_obj_set_size(body, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_max_height(body, ui::height() - 150, 0);
  lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(body, 0, 0);
  lv_obj_set_style_pad_all(body, 0, 0);
  lv_obj_set_style_pad_row(body, 6, 0);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);

  for (const auto &s : FilamentSensors::all()) {
    lv_obj_t *r = lv_obj_create(body);
    lv_obj_set_size(r, LV_PCT(100), 50);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(r, lv_color_hex(TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_50, 0);
    lv_obj_set_style_border_width(r, 0, 0);
    lv_obj_set_style_radius(r, 10, 0);
    lv_obj_set_style_pad_all(r, 0, 0);
    lv_obj_t *n = lv_label_create(r);
    lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
    lv_obj_set_size(n, LV_PCT(68), 19);
    lv_label_set_text(n, s.label.c_str());
    lv_obj_set_style_text_font(n, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(n, lv_color_hex(TC_TITLE), 0);
    lv_obj_align(n, LV_ALIGN_TOP_LEFT, 10, 6);
    lv_obj_t *st = lv_label_create(r);
    lv_obj_set_style_text_font(st, &lv_font_montserrat_12, 0);
    lv_obj_align(st, LV_ALIGN_BOTTOM_LEFT, 10, -6);
    lv_obj_t *sw = lv_switch_create(r);
    lv_obj_set_size(sw, 44, 24);
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -10, 0);
    lv_obj_add_event_cb(sw, [](lv_event_t *e) {
      ((FilamentSensorRow *)lv_event_get_user_data(e))->toggled(lv_event_get_target(e));
    }, LV_EVENT_VALUE_CHANGED, this);
    lines.push_back({st, sw, s.key});
  }

  lv_obj_t *hint = lv_label_create(box);
  lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(hint, LV_PCT(100));
  lv_label_set_text(hint, "Off: ignored until Klipper restarts.");
  lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(hint, lv_color_hex(TC_TEXT2), 0);

  lv_obj_t *b = lv_btn_create(box);
  lv_obj_set_size(b, LV_PCT(100), 40);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(TC_BTN_NEUTRAL), 0);
  lv_obj_t *bl = lv_label_create(b);
  lv_label_set_text(bl, "Close");
  lv_obj_set_style_text_font(bl, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(bl, lv_color_hex(TC_TITLE), 0);
  lv_obj_center(bl);
  lv_obj_add_event_cb(b, [](lv_event_t *e) {
    ((FilamentSensorRow *)lv_event_get_user_data(e))->close();
  }, LV_EVENT_CLICKED, this);

  refresh();
}

void FilamentSensorRow::close() {
  if (overlay == NULL) return;
  lines.clear();
  lv_obj_del_async(overlay);   // se cierra desde un boton suyo
  overlay = NULL;
}

void FilamentSensorRow::toggled(lv_obj_t *sw) {
  const auto &list = FilamentSensors::all();
  for (size_t i = 0; i < lines.size() && i < list.size(); i++) {
    if (lines[i].sw != sw) continue;
    ws.gcode_script(fmt::format("SET_FILAMENT_SENSOR SENSOR={} ENABLE={}", list[i].name,
                                lv_obj_has_state(sw, LV_STATE_CHECKED) ? 1 : 0),
      [this](json &j) {
        if (!j.contains("error")) return;   // el estado nuevo llega solo
        std::lock_guard<std::mutex> lock(lv_lock);
        refresh();
      });
  }
}
