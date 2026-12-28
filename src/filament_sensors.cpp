#include "filament_sensors.h"
#include "config.h"
#include "state.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cctype>

namespace FilamentSensors {

static std::vector<FilamentSensor> list;
static std::vector<std::function<void()>> listeners;
static void changed() { for (auto &cb : listeners) cb(); }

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
      s.mmu = low.rfind("mmu", 0) == 0;
      read(s, el.value());
      list.push_back(s);
    }
  }
  changed();
}

// configfile/settings trae tambien los valores por defecto, con las secciones en minusculas
static bool pauses_alone(const FilamentSensor &s) {
  std::string key = s.key;
  std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return std::tolower(c); });
  auto cfg = State::get_instance()->get_data("/printer_state/configfile/settings"_json_pointer);
  if (!cfg.is_object() || !cfg.contains(key) || !cfg[key].is_object()) return false;
  const json &c = cfg[key];
  if (c.contains("pause_on_runout") && c["pause_on_runout"].is_boolean() && c["pause_on_runout"].get<bool>()) return true;
  if (!c.contains("runout_gcode") || !c["runout_gcode"].is_string()) return false;
  std::string g = c["runout_gcode"].get<std::string>();
  std::transform(g.begin(), g.end(), g.begin(), [](unsigned char ch) { return std::toupper(ch); });
  return g.find("PAUSE") != std::string::npos || g.find("M600") != std::string::npos;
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
  if (any) changed();
  return any;
}

const FilamentSensor *first_missing() {
  for (auto &s : list) if (s.missing()) return &s;
  return NULL;
}

int watched() {
  return std::count_if(list.begin(), list.end(), [](const FilamentSensor &s) { return !s.cutter; });
}

void on_change(std::function<void()> cb) { listeners.push_back(std::move(cb)); }

static bool counts(const FilamentSensor &s) { return !s.cutter && !s.mmu; }

bool can_pause() {
  auto mmu = State::get_instance()->get_data("/printer_state/mmu/enabled"_json_pointer);
  if (mmu.is_boolean() && mmu.get<bool>()) return false;
  return std::any_of(list.begin(), list.end(), counts);
}

static json &wanted() {
  Config *conf = Config::get_instance();
  return conf->get_json(conf->df() + "pause_on_runout");
}

bool pause_wanted() {
  const json &w = wanted();
  return w.is_boolean() && w.get<bool>();
}

bool pause_on() {
  return std::any_of(list.begin(), list.end(), [](const FilamentSensor &s) {
    return counts(s) && s.enabled && (pause_wanted() || pauses_alone(s));
  });
}

bool filament_ok() {
  return std::all_of(list.begin(), list.end(), [](const FilamentSensor &s) { return !counts(s) || s.detected; });
}

static void apply_pause(KWebSocketClient &ws, bool on) {
  wanted() = on;
  Config::get_instance()->save();
  const bool none = std::none_of(list.begin(), list.end(), [](const FilamentSensor &s) { return counts(s) && s.enabled; });
  for (const auto &s : list) {
    if (!counts(s) || s.enabled == on) continue;
    if (!pauses_alone(s) && !(on && none)) continue;
    ws.gcode_script(fmt::format("SET_FILAMENT_SENSOR SENSOR={} ENABLE={}", s.name, on ? 1 : 0));   // el estado llega solo
  }
  changed();
}

void set_pause(KWebSocketClient &ws, bool on, std::function<void()> undo) {
  if (!on || filament_ok()) { apply_pause(ws, on); return; }
  // Kalico, al encender un sensor sin filamento, pausa en el acto
  const bool now = KUtils::is_printing() && std::any_of(list.begin(), list.end(), [](const FilamentSensor &s) {
    return counts(s) && !s.enabled && !s.detected && pauses_alone(s);
  });
  if (now) {
    undo();   // hasta que diga que si
    KUtils::confirm("The sensor sees no filament.\nThe print may pause right now.", [&ws]() { apply_pause(ws, true); });
    return;
  }
  apply_pause(ws, on);
  KUtils::notify_toast("The sensor sees no filament now.\nIt can only pause after it detects some.");
}

}  // namespace FilamentSensors

static const lv_coord_t CHIP_GAP = 8, CHIP_PEEK = 26;

FilamentSensorRow::FilamentSensorRow(KWebSocketClient &websocket, std::mutex &l, lv_obj_t *parent,
  std::function<void(bool)> layout_cb)
  : ws(websocket)
  , lv_lock(l)
  , layout(std::move(layout_cb))
  , row(lv_obj_create(parent))
{
  lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(row, 0, 0);
  lv_obj_set_style_radius(row, 0, 0);
  lv_obj_set_style_pad_all(row, 0, 0);
  lv_obj_set_style_pad_column(row, CHIP_GAP, 0);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_scroll_dir(row, LV_DIR_HOR);
  lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);   // ya lo dice la tarjeta que asoma

  FilamentSensors::on_change([this]() { refresh(); });
}

static json &eyes() {
  Config *conf = Config::get_instance();
  return conf->get_json(conf->df() + "sensor_shown");
}

bool FilamentSensorRow::chosen(const FilamentSensor &s) {
  const json &e = eyes();
  if (e.is_object() && e.contains(s.name) && e[s.name].is_boolean()) return e[s.name].get<bool>();
  return !s.mmu;
}

/* n tarjetas; n = 0: ninguna elegida, pero hay que poder abrir la lista */
void FilamentSensorRow::build_chips(size_t n) {
  lv_obj_clean(row);
  chips.clear();
  lv_obj_update_layout(row);
  // dos enteras y un trozo de la tercera
  const lv_coord_t w = (lv_obj_get_content_width(row) - ui::px(2 * CHIP_GAP + CHIP_PEEK)) / 2;   // ya es real
  for (size_t i = 0; i < std::max<size_t>(n, 1); i++) {
    Chip c;
    c.card = lv_obj_create(row);
    lv_obj_clear_flag(c.card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(c.card, 10, LV_PCT(100));
    if (n > 2) (lv_obj_set_width)(c.card, w);
    else lv_obj_set_flex_grow(c.card, 1);
    lv_obj_set_style_bg_color(c.card, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_bg_color(c.card, lv_color_hex(TC_BTN_NEUTRAL), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(c.card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(c.card, 1, 0);
    lv_obj_set_style_radius(c.card, 12, 0);
    lv_obj_set_style_pad_ver(c.card, 0, 0);
    lv_obj_set_style_pad_hor(c.card, 10, 0);
    lv_obj_set_style_pad_column(c.card, 7, 0);
    lv_obj_set_flex_flow(c.card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c.card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    c.dot = lv_obj_create(c.card);
    lv_obj_remove_style_all(c.dot);
    lv_obj_clear_flag(c.dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(c.dot, 10, 10);
    lv_obj_set_style_radius(c.dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(c.dot, LV_OPA_COVER, 0);
    c.text = lv_label_create(c.card);
    lv_label_set_long_mode(c.text, LV_LABEL_LONG_DOT);
    lv_obj_set_size(c.text, 10, 18);
    lv_obj_set_flex_grow(c.text, 1);
    lv_obj_set_style_text_font(c.text, &lv_font_montserrat_14, 0);
    // deslizar no cuenta como toque: LVGL no manda CLICKED
    lv_obj_add_event_cb(c.card, [](lv_event_t *e) {
      ((FilamentSensorRow *)lv_event_get_user_data(e))->open();
    }, LV_EVENT_CLICKED, this);
    chips.push_back(c);
  }
  lv_obj_scroll_to_x(row, 0, LV_ANIM_OFF);
}

void FilamentSensorRow::refresh() {
  const auto &list = FilamentSensors::all();
  if (shown == list.empty()) {
    shown = !list.empty();
    if (shown) lv_obj_clear_flag(row, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    layout(shown);
  }

  if (shown) {
    // primero los que no tienen filamento (aunque esten escondidos) y al final el cortador
    std::vector<const FilamentSensor *> v;
    for (int pass = 0; pass < 3; pass++) {
      for (const auto &s : list) {
        const bool gone = s.missing() && (!s.mmu || chosen(s));
        if (pass == 0 ? gone : !gone && chosen(s) && s.cutter == (pass == 2)) v.push_back(&s);
      }
    }
    std::string keys;
    for (auto *s : v) keys += s->key + "\n";
    if (chips.empty() || keys != chip_keys) build_chips(v.size());
    chip_keys = keys;
    if (v.empty()) {
      lv_label_set_text(chips[0].text, "Sensors");
      lv_obj_set_style_bg_color(chips[0].dot, lv_color_hex(TC_TEXT2), 0);
      lv_obj_set_style_border_color(chips[0].card, lv_color_hex(TC_BORDER), 0);
      lv_obj_set_style_text_color(chips[0].text, lv_color_hex(TC_TEXT2), 0);
    }
    for (size_t i = 0; i < v.size(); i++) {
      const FilamentSensor &s = *v[i];
      const bool gone = s.missing();
      std::string t = s.label;
      if (v.size() == 1 && !s.cutter) t = !s.enabled ? "Filament sensor off" : gone ? "No filament" : "Filament detected";
      if (t != lv_label_get_text(chips[i].text)) lv_label_set_text(chips[i].text, t.c_str());
      lv_obj_set_style_bg_color(chips[i].dot,
        lv_color_hex(!s.enabled ? TC_MUTED : gone ? TC_WARN : s.detected ? TC_OK : TC_TEXT2), 0);
      lv_obj_set_style_border_color(chips[i].card, lv_color_hex(gone ? TC_WARN : TC_BORDER), 0);
      lv_obj_set_style_text_color(chips[i].text, lv_color_hex(gone ? TC_WARN : s.enabled ? TC_TITLE : TC_TEXT2), 0);
    }
  }

  if (overlay == NULL) return;
  if (pause_sw != NULL) {
    if (FilamentSensors::pause_on()) lv_obj_add_state(pause_sw, LV_STATE_CHECKED);
    else lv_obj_clear_state(pause_sw, LV_STATE_CHECKED);
  }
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
    const bool eye = chosen(s);
    lv_label_set_text(lines[i].eye, eye ? LV_SYMBOL_EYE_OPEN : LV_SYMBOL_EYE_CLOSE);
    lv_obj_set_style_text_color(lines[i].eye, lv_color_hex(eye ? TC_ACCENT : TC_TEXT2), 0);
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

  if (FilamentSensors::can_pause()) {
    lv_obj_t *r = lv_obj_create(body);
    lv_obj_set_size(r, LV_PCT(100), 50);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r, 1, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(TC_ACCENT), 0);
    lv_obj_set_style_radius(r, 10, 0);
    lv_obj_set_style_pad_all(r, 0, 0);
    lv_obj_t *n = lv_label_create(r);
    lv_label_set_text(n, "Pause on runout");
    lv_obj_set_style_text_font(n, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(n, lv_color_hex(TC_TITLE), 0);
    lv_obj_align(n, LV_ALIGN_TOP_LEFT, 10, 6);
    lv_obj_t *st = lv_label_create(r);
    lv_label_set_text(st, "If filament runs out");
    lv_obj_set_style_text_font(st, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(st, lv_color_hex(TC_TEXT2), 0);
    lv_obj_align(st, LV_ALIGN_BOTTOM_LEFT, 10, -6);
    pause_sw = lv_switch_create(r);
    lv_obj_set_size(pause_sw, 44, 24);
    lv_obj_align(pause_sw, LV_ALIGN_RIGHT_MID, -10, 0);
    lv_obj_add_event_cb(pause_sw, [](lv_event_t *e) {
      auto *self = (FilamentSensorRow *)lv_event_get_user_data(e);
      FilamentSensors::set_pause(self->ws, lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED),
                                 [self]() { self->refresh(); });
    }, LV_EVENT_VALUE_CHANGED, this);
  }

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
    lv_obj_set_size(n, LV_PCT(52), 19);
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
    lv_obj_t *eye = lv_btn_create(r);
    lv_obj_set_size(eye, 40, 40);
    lv_obj_align(eye, LV_ALIGN_RIGHT_MID, -62, 0);
    lv_obj_set_style_bg_opa(eye, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(eye, 0, 0);
    lv_obj_set_style_pad_all(eye, 0, 0);
    lv_obj_t *el = lv_label_create(eye);
    lv_obj_set_style_text_font(el, &lv_font_montserrat_18, 0);
    lv_obj_center(el);
    lv_obj_add_event_cb(eye, [](lv_event_t *e) {
      ((FilamentSensorRow *)lv_event_get_user_data(e))->eye_toggled(lv_obj_get_child(lv_event_get_current_target(e), 0));
    }, LV_EVENT_CLICKED, this);
    lines.push_back({st, sw, el, s.key});
  }

  lv_obj_t *hint = lv_label_create(box);
  lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(hint, LV_PCT(100));
  lv_label_set_text(hint, "Eye: show it in Extrude or not.\nSwitch off: ignored until Klipper restarts.");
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
  pause_sw = NULL;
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

void FilamentSensorRow::eye_toggled(lv_obj_t *eye) {
  const auto &list = FilamentSensors::all();
  for (size_t i = 0; i < lines.size() && i < list.size(); i++) {
    if (lines[i].eye != eye) continue;
    const bool on = !chosen(list[i]);
    json &e = eyes();
    if (!e.is_object()) e = json::object();
    e[list[i].name] = on;
    Config::get_instance()->save();
    refresh();
    return;
  }
}
