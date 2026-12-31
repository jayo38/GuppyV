#include "busy_panel.h"
#include "portrait_ui.h"
#include "state.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

static const uint32_t SHOW_AFTER_MS = 800;   // lo que acaba enseguida no parpadea

BusyPanel::BusyPanel(KWebSocketClient &c) : ws(c) {
  ws.on_script = [this](uint64_t id, const std::string &g) { on_script(id, g); };
  ws.on_script_done = [this](uint64_t id) { on_done(id); };
  ws.register_method_callback("notify_gcode_response", "BusyPanel",
                              [this](json &j) { on_response(j); });
#ifdef SIMULATOR
  if (getenv("GUPPY_SIM_BUSY")) {
    active = true; job = 1; title = "Calibrating bed mesh";
    line = "probe at 118.400,162.000 is z=0.012500";
    for (int i = 0; i < 12; i++) points.insert(std::to_string(i));
  }
#endif
  lv_timer_create([](lv_timer_t *t) { ((BusyPanel *)t->user_data)->tick(); }, 250, this);
}

/* "" = no es una calibracion larga. Fuera las que ya tienen su propia pantalla
 * con pasos (Axis Twist, Probe, correas). */
std::string BusyPanel::title_for(const std::string &gcode) {
  static const struct { const char *cmd, *title; } known[] = {
    {"BED_MESH_CALIBRATE", "Calibrating bed mesh"},
    {"SHAPER_CALIBRATE", "Calibrating input shaper"},
    {"PID_CALIBRATE", "Calibrating PID"},
    {"MPC_CALIBRATE", "Calibrating MPC"},
    {"Z_TILT_ADJUST", "Leveling Z"},
    {"QUAD_GANTRY_LEVEL", "Leveling gantry"},
    {"SCREWS_TILT_CALCULATE", "Measuring bed screws"},
  };
  std::istringstream lines(gcode);
  std::string l, generic;
  while (std::getline(lines, l)) {
    std::string cmd;
    std::istringstream(l) >> cmd;
    std::transform(cmd.begin(), cmd.end(), cmd.begin(), [](unsigned char c) { return std::toupper(c); });
    for (auto &k : known) if (cmd == k.cmd) return k.title;
    if (cmd.find("CALIBR") == std::string::npos) continue;
    if (cmd.rfind("AXIS_TWIST", 0) == 0 || cmd.rfind("PROBE_", 0) == 0 || cmd.rfind("GUPPY_", 0) == 0) continue;
    generic = "Running " + cmd;   // macro propia, p. ej. CALIBRAR_CAMA
  }
  return generic;
}

void BusyPanel::on_script(uint64_t id, const std::string &gcode) {
  const std::string t = title_for(gcode);
  if (t.empty()) return;
  std::lock_guard<std::mutex> g(m);
  active = true;
  hidden = false;
  job = id;
  started = lv_tick_get();
  title = t;
  heater.clear();
  if (t == "Calibrating PID" || t == "Calibrating MPC") {
    const size_t p = gcode.find("HEATER=");
    if (p != std::string::npos) heater = gcode.substr(p + 7, gcode.find_first_of(" \n", p) == std::string::npos
                                                      ? std::string::npos : gcode.find_first_of(" \n", p) - p - 7);
  }
  line.clear();
  points.clear();
}

void BusyPanel::on_done(uint64_t id) {
  std::lock_guard<std::mutex> g(m);
  if (id == job) active = false;
}

void BusyPanel::on_response(json &j) {
  if (!j.contains("params") || !j["params"].is_array() || j["params"].empty() || !j["params"][0].is_string()) return;
  std::string s = j["params"][0].template get<std::string>();
  if (s.rfind("//", 0) == 0) s = s.substr(s.find_first_not_of("/ ") == std::string::npos ? s.size() : s.find_first_not_of("/ "));
  s = s.substr(0, s.find('\n'));
  if (s.empty() || s == "ok" || s.rfind("action:", 0) == 0) return;
  std::lock_guard<std::mutex> g(m);
  if (!active) return;
  line = s;
  // "probe at 10.000,20.000 is z=0.0125": cada punto cuenta una vez aunque se mida varias
  if (s.rfind("probe at ", 0) == 0) points.insert(s.substr(9, s.find(" is ") - 9));
}

void BusyPanel::close() {
  if (overlay) lv_obj_del(overlay);
  overlay = NULL;
}

void BusyPanel::open(const std::string &t) {
  overlay = lv_obj_create(lv_scr_act());
  KUtils::style_dialog_overlay(overlay);
  lv_obj_move_foreground(overlay);

  lv_obj_t *box = pui_card(overlay);
  lv_obj_set_width(box, std::min<lv_coord_t>(ui::landscape() ? 380 : 252, ui::width() - 16));
  lv_obj_set_style_pad_all(box, 14, 0);
  lv_obj_set_style_pad_row(box, 8, 0);
  lv_obj_center(box);

  lv_obj_t *head = pui_row(box);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t *spin = lv_spinner_create(head, 1200, 70);
  lv_obj_set_size(spin, 30, 30);
  lv_obj_set_style_arc_width(spin, 4, LV_PART_MAIN);
  lv_obj_set_style_arc_width(spin, 4, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(spin, lv_color_hex(TC_LINE), LV_PART_MAIN);
  lv_obj_set_style_arc_color(spin, lv_color_hex(TC_ACCENT), LV_PART_INDICATOR);
  lv_obj_t *tl = pui_label(head, t.c_str(), &lv_font_montserrat_16, TC_TITLE);
  lv_obj_set_width(tl, 10);
  lv_obj_set_flex_grow(tl, 1);
  lv_label_set_long_mode(tl, LV_LABEL_LONG_WRAP);

  step_lbl = pui_label(box, "", &lv_font_montserrat_16, TC_ACCENT);
  bar = lv_bar_create(box);
  lv_obj_set_size(bar, LV_PCT(100), 8);
  lv_obj_set_style_bg_color(bar, lv_color_hex(TC_LINE), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(TC_ACCENT), LV_PART_INDICATOR);
  line_lbl = pui_label(box, "", &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(line_lbl, LV_PCT(100));
  lv_obj_set_height(line_lbl, 32);
  lv_label_set_long_mode(line_lbl, LV_LABEL_LONG_DOT);
  time_lbl = pui_label(box, "", &lv_font_montserrat_14, TC_TEXT2);

  lv_obj_t *foot = pui_row(box);
  const struct { const char *text; uint32_t bg, fg; lv_event_cb_t cb; } btns[] = {
    {"Hide", TC_BTN_NEUTRAL, TC_TITLE, [](lv_event_t *e) {
      auto *self = (BusyPanel *)lv_event_get_user_data(e);
      std::lock_guard<std::mutex> g(self->m);
      self->hidden = true;
    }},
    {"STOP", TC_DANGER_DARK, TC_WHITE, [](lv_event_t *e) {
      KUtils::emergency_stop(((BusyPanel *)lv_event_get_user_data(e))->ws);
    }},
  };
  for (auto &b : btns) {
    lv_obj_t *o = lv_btn_create(foot);
    lv_obj_set_size(o, 10, 48);
    lv_obj_set_flex_grow(o, 1);
    lv_obj_set_style_radius(o, 10, 0);
    lv_obj_set_style_shadow_width(o, 0, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(b.bg), 0);
    lv_obj_center(pui_label(o, b.text, &lv_font_montserrat_16, b.fg));
    lv_obj_add_event_cb(o, b.cb, LV_EVENT_CLICKED, this);
  }
}

static int mesh_total() {
  auto v = State::get_instance()->get_data("/printer_state/configfile/settings/bed_mesh/probe_count"_json_pointer);
  if (v.is_number_integer()) return v.template get<int>() * v.template get<int>();
  if (v.is_array() && !v.empty() && v[0].is_number_integer())
    return v[0].template get<int>() * (v.size() > 1 && v[1].is_number_integer() ? v[1] : v[0]).template get<int>();
#ifdef SIMULATOR
  return 25;
#endif
  return 0;
}

void BusyPanel::tick() {
  bool want;
  uint64_t id;
  uint32_t ms;
  size_t n;
  std::string t, l, h;
  {
    std::lock_guard<std::mutex> g(m);
    if (active && !(ws.is_online() && ws.is_klippy_connected())) active = false;   // STOP, reinicio o sin red
    if (!active && !overlay) return;
    want = active && !hidden && lv_tick_elaps(started) >= SHOW_AFTER_MS;
    id = job; ms = lv_tick_elaps(started); n = points.size(); t = title; l = line; h = heater;
  }
  if (!want || (overlay && id != shown_job)) close();
  if (!want || KUtils::is_printing()) { close(); return; }   // imprimiendo ya hay otra pantalla
  if (!overlay) { open(t); shown_job = id; }

  const int total = t == "Calibrating bed mesh" ? mesh_total() : 0;
  const bool known = total > 0 && n > 0 && (int)n <= total;
  if (!h.empty()) {
    auto st = State::get_instance();
    std::string key = h;
    if (!st->get_data(json::json_pointer("/printer_state/" + key)).is_object()) key = "heater_generic " + h;
    json d = st->get_data(json::json_pointer("/printer_state/" + key));
    if (d.is_object() && d.contains("temperature") && d["temperature"].is_number())
      lv_label_set_text(step_lbl, fmt::format("{:.0f}° / {:.0f}°", d["temperature"].template get<double>(),
        d.contains("target") && d["target"].is_number() ? d["target"].template get<double>() : 0.0).c_str());
    if (l.empty()) l = "Heating and cooling in cycles. It takes a few minutes.";
  }
  else if (l.rfind("Testing frequency ", 0) == 0) lv_label_set_text(step_lbl, ("Shaking at " + l.substr(18)).c_str());
  else if (n == 0) lv_label_set_text(step_lbl, "Preparing...");
  else if (known) lv_label_set_text_fmt(step_lbl, "Point %d of %d", (int)n, total);
  else lv_label_set_text_fmt(step_lbl, "%d points measured", (int)n);
  if (known) {
    lv_bar_set_range(bar, 0, total);
    lv_bar_set_value(bar, n, LV_ANIM_OFF);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_HIDDEN);
  } else lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(line_lbl, l.c_str());
  lv_label_set_text_fmt(time_lbl, "Time %d:%02d", (int)(ms / 60000), (int)(ms / 1000 % 60));
}
