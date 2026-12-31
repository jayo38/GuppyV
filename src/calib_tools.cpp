#include "calib_tools.h"
#include "config.h"
#include "hotends.h"
#include "portrait_ui.h"
#include "quick_adjust.h"
#include "state.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

KWebSocketClient *ws = NULL;
lv_obj_t *page = NULL;
lv_timer_t *timer = NULL;

json state(const std::string &path) {
  return State::get_instance()->get_data(json::json_pointer("/printer_state/" + path));
}

void close_page() {
  if (timer) lv_timer_del(timer);
  timer = NULL;
  if (page) lv_obj_del_async(page);
  page = NULL;
}

/* Titulo, explicacion, zona central y botones abajo. */
lv_obj_t *make_page(const char *title, const char *help) {
  close_page();
  page = lv_obj_create(lv_scr_act());
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_radius(page, 0, 0);
  lv_obj_set_style_border_width(page, 0, 0);
  lv_obj_set_style_pad_all(page, 8, 0);
  lv_obj_set_style_pad_row(page, 8, 0);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  pui_title(page, title);
  lv_obj_t *h = pui_label(page, help, &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(h, LV_PCT(100));
  lv_label_set_long_mode(h, LV_LABEL_LONG_WRAP);
  return pui_list(page);
}

lv_obj_t *add_back(lv_obj_t *foot) {
  lv_obj_t *b = pui_btn(foot, LV_SYMBOL_LEFT "  Back", TC_BACK_BG, lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(b, [](lv_event_t *) { close_page(); }, LV_EVENT_CLICKED, NULL);
  return b;
}

// ---------------------------------------------------------------- tornillos

struct Screw { std::string key; double x, y; int col, row; };
std::vector<Screw> screws;
std::vector<std::pair<lv_obj_t *, lv_obj_t *>> cells;   // texto grande y altura
std::vector<lv_coord_t> gcol, grow;
lv_obj_t *summary;
std::string shown;

json screws_config() {
#ifdef SIMULATOR
  if (!getenv("GUPPY_SIM_WS")) return R"({"screw1":[30,30],"screw2":[220,30],"screw3":[220,220],"screw4":[30,220]})"_json;
#endif
  return state("configfile/settings/screws_tilt_adjust");
}

json screws_results() {
#ifdef SIMULATOR
  if (!getenv("GUPPY_SIM_WS")) return R"({"screw1":{"z":1.02,"sign":"CW","adjust":"00:00","is_base":true},
             "screw2":{"z":0.96,"sign":"CW","adjust":"00:07","is_base":false},
             "screw3":{"z":1.19,"sign":"CCW","adjust":"00:20","is_base":false},
             "screw4":{"z":1.03,"sign":"CCW","adjust":"00:01","is_base":false}})"_json;
#endif
  return state("screws_tilt_adjust/results");
}

bool read_xy(const json &v, double &x, double &y) {
  if (v.is_array() && v.size() >= 2 && v[0].is_number() && v[1].is_number()) {
    x = v[0].template get<double>();
    y = v[1].template get<double>();
    return true;
  }
  return v.is_string() && std::sscanf(v.template get<std::string>().c_str(), "%lf ,%lf", &x, &y) == 2;
}

/* Junta las coordenadas parecidas: devuelve la columna (o fila) de cada tornillo. */
std::vector<double> lanes(std::vector<double> v) {
  std::sort(v.begin(), v.end());
  const double tol = (v.back() - v.front()) * 0.2;
  std::vector<double> out;
  for (double d : v) if (out.empty() || d - out.back() > tol) out.push_back(d);
  return out;
}

int lane_of(const std::vector<double> &l, double v) {
  int best = 0;
  for (size_t i = 1; i < l.size(); i++) if (std::fabs(l[i] - v) < std::fabs(l[best] - v)) best = i;
  return best;
}

/* "00:20" son 20 minutos de reloj = 1/3 de vuelta. Se redondea a octavos, que es
 * lo que se puede girar a mano; menos de 1/16 ya esta bien. */
std::string turn_text(const std::string &adjust) {
  int full = 0, min = 0;
  if (std::sscanf(adjust.c_str(), "%d:%d", &full, &min) != 2) return adjust;
  const int eighths = (int)std::lround((full + min / 60.0) * 8);
  if (eighths == 0) return "";
  static const char *frac[] = {"", "1/8", "1/4", "3/8", "1/2", "5/8", "3/4", "7/8"};
  std::string s = eighths >= 8 ? std::to_string(eighths / 8) : "";
  if (eighths % 8) s += (s.empty() ? "" : " ") + std::string(frac[eighths % 8]);
  return s;
}

void refresh_screws() {
  json r = screws_results();
  const std::string now = r.dump();
  if (now == shown) return;
  shown = now;
  double base = 0, worst = 0;
  bool measured = false, all_ok = true;
  if (r.is_object()) for (auto &kv : r.items()) if (kv.value().value("is_base", false)) { base = kv.value().value("z", 0.0); measured = true; }
  for (size_t i = 0; i < screws.size(); i++) {
    std::string big = "-", small = "not measured";
    uint32_t color = TC_TEXT2;
    if (r.is_object() && r.contains(screws[i].key)) {
      const json &s = r[screws[i].key];
      const std::string turn = turn_text(s.value("adjust", ""));
      const double low = base - s.value("z", 0.0);   // > 0: ahi la cama esta mas baja que en Base
      worst = std::max(worst, std::fabs(low));
      small = fmt::format("{} {:.2f} mm", low > 0 ? "raise" : "lower", std::fabs(low));
      if (s.value("is_base", false)) { big = "Base"; color = TC_ACCENT; small = "don't turn"; }
      else if (turn.empty()) { big = LV_SYMBOL_OK " OK"; color = TC_OK; small = fmt::format("{:.2f} mm", std::fabs(low)); }
      else { all_ok = false; big = s.value("sign", "") + "  " + turn; color = TC_WARN; }
    }
    lv_label_set_text(cells[i].first, big.c_str());
    lv_obj_set_style_text_color(cells[i].first, lv_color_hex(color), 0);
    lv_label_set_text(cells[i].second, small.c_str());
  }
  lv_label_set_text(summary, !measured ? "Press Measure to start."
    : fmt::format(all_ok ? LV_SYMBOL_OK "  Done, within {:.2f} mm" : "Up to {:.2f} mm off. Turn, then measure again.", worst).c_str());
  lv_obj_set_style_text_color(summary, lv_color_hex(measured && all_ok ? TC_OK : TC_TITLE), 0);
}

// ---------------------------------------------------------------- PID / MPC

struct Heater { std::string name, label, method; int max, target; };
std::vector<Heater> heaters;
std::vector<lv_obj_t *> temps;
lv_obj_t *hotend_lbl = NULL;
enum { IDLE, RUNNING, DONE, FAILED };
std::atomic_int pid_state{IDLE};

std::string heater_label(const std::string &n) {
  if (n == "extruder") return "Nozzle";
  if (n == "heater_bed") return "Bed";
  std::string s = n.rfind("heater_generic ", 0) == 0 ? n.substr(15) : n;
  if (!s.empty()) s[0] = std::toupper((unsigned char)s[0]);
  std::replace(s.begin(), s.end(), '_', ' ');
  return s;
}

void find_heaters() {
  heaters.clear();
  json cfg = state("configfile/settings");
#ifdef SIMULATOR
  cfg = R"({"extruder":{"max_temp":300,"control":"pid"},"heater_bed":{"max_temp":110,"control":"pid"}})"_json;
#endif
  if (!cfg.is_object()) return;
  for (auto &kv : cfg.items()) {
    const std::string &n = kv.key();
    const bool ext = n.rfind("extruder", 0) == 0 && n.rfind("extruder_stepper", 0) != 0;
    if (!ext && n != "heater_bed" && n.rfind("heater_generic ", 0) != 0) continue;
    if (!kv.value().is_object() || !kv.value().contains("max_temp") || !kv.value()["max_temp"].is_number()) continue;
    const json &c = kv.value();
    const std::string control = c.contains("control") && c["control"].is_string() ? c["control"].template get<std::string>() : "";
    // al calibrar se pasa un poco del objetivo: se deja margen hasta max_temp
    const int max = (int)c["max_temp"].template get<double>() - 15;
    if (max < 40) continue;
    heaters.push_back({n, heater_label(n), control == "mpc" ? "MPC" : "PID", max, std::min(max, ext ? 220 : 60)});
  }
  // boquilla, cama y luego el resto
  std::stable_sort(heaters.begin(), heaters.end(), [](const Heater &a, const Heater &b) {
    auto k = [](const Heater &h) { return h.name.rfind("extruder", 0) == 0 ? 0 : h.name == "heater_bed" ? 1 : 2; };
    return k(a) < k(b);
  });
}

void refresh_temps() {
  for (size_t i = 0; i < heaters.size() && i < temps.size(); i++) {
    // el nombre puede llevar espacio, pero no "/"
    json t = state(heaters[i].name + "/temperature");
    std::string s = t.is_number() ? fmt::format("Now {:.0f}°", t.template get<double>()) : "Now -";
    lv_label_set_text(temps[i], s.c_str());
  }
  if (hotend_lbl) lv_label_set_text(hotend_lbl, ("Hotend: " + Hotends::label(Hotends::current()) + "   " LV_SYMBOL_DOWN).c_str());
}

/* Espera el final aunque se haya salido de la pantalla y ofrece guardar. */
struct Watch { std::string label; std::function<void()> on_save; };

void watch_pid(const std::string &what, std::function<void()> on_save) {
  lv_timer_create([](lv_timer_t *t) {
    auto *w = (Watch *)t->user_data;
    if (pid_state == RUNNING && ws->is_online() && ws->is_klippy_connected()) return;
    const bool ok = pid_state == DONE;
    pid_state = IDLE;
    if (ok) KUtils::confirm(w->label + " calibrated.\nSave it? Klipper will restart.", [fn = w->on_save]() {
      if (fn) fn();
      ws->gcode_script("SAVE_CONFIG");
    });
    delete w;
    lv_timer_del(t);
  }, 300, new Watch{what, on_save});
}

void start_pid(const Heater &h, int target, std::string profile = "", const std::string &label = "",
               std::function<void()> on_save = nullptr) {
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  if (pid_state != IDLE) { KUtils::notify_toast("A calibration is already running.", 2500); return; }
  const std::string short_name = h.name.substr(h.name.rfind(' ') == std::string::npos ? 0 : h.name.rfind(' ') + 1);
  json now = state(h.name + "/temperature");
  if (h.method == "PID" && now.is_number() && now.template get<double>() > target - 5) {   // Klipper lo rechazaria
    KUtils::notify_toast(fmt::format("Too hot to start. Let it cool down below {}°C.", target - 5), 3500);
    return;
  }
  // Kalico: sin PROFILE lo guarda en "default", que puede ser el de otro hotend
  if (profile.empty()) {
    json p = state(h.name + "/pid_profile");
    if (p.is_string()) profile = p.template get<std::string>();
  }
  const std::string extra = h.method == "PID" && !profile.empty() ? " PROFILE=" + profile : "";
  pid_state = RUNNING;
  ws->gcode_script(fmt::format("{}_CALIBRATE HEATER={} TARGET={}{}", h.method, short_name, target, extra), [](json &j) {
    pid_state = j.contains("error") ? FAILED : DONE;   // el error ya sale como aviso
  });
  watch_pid(label.empty() ? h.label + " " + h.method : label, on_save);
}

void ask_temp(const Heater &h, const std::string &title, const std::string &note, std::function<void(int)> apply) {
  const bool ext = h.name.rfind("extruder", 0) == 0;
  QuickAdjust::Spec s;
  s.title = title;
  s.unit = "°C";
  s.note = note;
  s.verb = "Start at";
  s.color = ext ? TC_ORANGE : TC_ACCENT;
  s.value = h.target;
  s.min = 40;
  s.max = h.max;
  s.step = 1;
  s.big_step = 10;
  for (int p : ext ? std::vector<int>{210, 220, 240, 250} : std::vector<int>{50, 60, 80, 100})
    if (p <= h.max) s.presets.push_back(p);
  s.apply = apply;
  QuickAdjust::open(s);
}

}  // namespace

void CalibTools::open_screws(KWebSocketClient &w) {
  ws = &w;
  screws.clear();
  cells.clear();
  shown.clear();
  json cfg = screws_config();
  for (int i = 1; i < 100 && cfg.is_object(); i++) {
    const std::string key = "screw" + std::to_string(i);
    double x, y;
    if (!cfg.contains(key) || !read_xy(cfg[key], x, y)) break;
    screws.push_back({key, x, y, 0, 0});
  }
  if (screws.empty()) {
    KUtils::notify_toast("For beds with screws or wheels you can turn. If yours are fixed, the bed mesh is enough.\n"
                         "To use it, add [screws_tilt_adjust] to printer.cfg.", 6000);
    return;
  }

  std::vector<double> xs, ys;
  for (auto &s : screws) { xs.push_back(s.x); ys.push_back(s.y); }
  xs = lanes(xs);
  ys = lanes(ys);
  for (auto &s : screws) {
    s.col = lane_of(xs, s.x);
    s.row = (int)ys.size() - 1 - lane_of(ys, s.y);   // el fondo de la cama, arriba
  }

  lv_obj_t *mid = make_page(LV_SYMBOL_SETTINGS "  Bed Screws",
    "Front of the bed at the bottom. Turns as seen from ABOVE, even for wheels under the bed: CW = clockwise, CCW = the other way.");
  lv_obj_clear_flag(mid, LV_OBJ_FLAG_SCROLLABLE);
  gcol.assign(xs.size(), LV_GRID_FR(1));
  grow.assign(ys.size(), LV_GRID_FR(1));
  gcol.push_back(LV_GRID_TEMPLATE_LAST);
  grow.push_back(LV_GRID_TEMPLATE_LAST);
  lv_obj_set_layout(mid, LV_LAYOUT_GRID);
  lv_obj_set_grid_dsc_array(mid, gcol.data(), grow.data());
  lv_obj_set_style_pad_column(mid, 8, 0);
  const bool tight = xs.size() > 2 && !ui::landscape();
  for (auto &s : screws) {
    lv_obj_t *c = pui_card(mid);
    lv_obj_set_style_pad_all(c, 4, 0);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_grid_cell(c, LV_GRID_ALIGN_STRETCH, s.col, 1, LV_GRID_ALIGN_STRETCH, s.row, 1);
    lv_obj_t *big = pui_label(c, "", tight ? &lv_font_montserrat_14 : &lv_font_montserrat_20, TC_TITLE);
    lv_obj_t *small = pui_label(c, "", tight ? &lv_font_montserrat_10 : &lv_font_montserrat_12, TC_TEXT2);
    cells.push_back({big, small});
  }

  summary = pui_label(page, "", &lv_font_montserrat_14, TC_TITLE);
  lv_obj_set_width(summary, LV_PCT(100));
  lv_label_set_long_mode(summary, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(summary, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t *foot = pui_row(page);
  lv_obj_t *go = pui_btn(foot, "Measure", TC_BTN_PRIMARY, lv_color_white());
  lv_obj_add_event_cb(go, [](lv_event_t *) {
    if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
    // la galga mide tocando con la boquilla: un resto de plastico falsea la medida
    KUtils::confirm(state("configfile/settings/load_cell_probe").is_object()
      ? "Measure the bed screws?\nThe nozzle will touch the bed: clean it first."
      : "Measure the bed screws?\nThe probe will touch the bed at each one.", []() {
      ws->gcode_script(KUtils::is_homed() ? "SCREWS_TILT_CALCULATE" : "G28\nSCREWS_TILT_CALCULATE");
    });
  }, LV_EVENT_CLICKED, NULL);
  add_back(foot);

  refresh_screws();
  timer = lv_timer_create([](lv_timer_t *) { refresh_screws(); }, 400, NULL);
}

void CalibTools::open_pid(KWebSocketClient &w) {
  ws = &w;
  find_heaters();
  temps.clear();
  hotend_lbl = NULL;
  if (heaters.empty()) {
    KUtils::notify_toast("No heaters found yet.\nIs the printer connected?", 3000);
    return;
  }

  lv_obj_t *mid = make_page(LV_SYMBOL_CHARGE "  Heater Calibration",
    "Makes temperatures steadier. Start with the heater cold and use your usual printing temperature. It takes a few minutes.");
  for (size_t i = 0; i < heaters.size(); i++) {
    lv_obj_t *c = pui_card(mid);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(c, 8, 0);
    lv_obj_t *txt = lv_obj_create(c);
    lv_obj_remove_style_all(txt);
    lv_obj_set_size(txt, 10, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(txt, 1);
    lv_obj_set_flex_flow(txt, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *n = pui_label(txt, heaters[i].label.c_str(), &lv_font_montserrat_18, TC_TITLE);
    lv_obj_set_width(n, LV_PCT(100));
    lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
    lv_obj_set_height(n, 22);
    temps.push_back(pui_label(txt, "", &lv_font_montserrat_12, TC_TEXT2));
    lv_obj_t *b = pui_btn(c, "Calibrate", TC_BTN_PRIMARY, lv_color_white());
    lv_obj_set_flex_grow(b, 0);
    lv_obj_set_width(b, 108);
    lv_obj_set_user_data(b, (void *)(intptr_t)i);
    lv_obj_add_event_cb(b, [](lv_event_t *e) {
      if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
      const Heater h = heaters[(size_t)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e))];
      const bool hot = h.name == "extruder" && Hotends::supported();
      ask_temp(h, hot ? "Hotend " + Hotends::label(Hotends::current()) : h.label + " " + h.method,
        "The heater goes up and down around this temperature several times. Don't touch it.",
        [h](int v) { start_pid(h, v); });
    }, LV_EVENT_CLICKED, NULL);
    if (heaters[i].name == "extruder" && Hotends::supported()) {
      lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW_WRAP);
      lv_obj_set_style_pad_row(c, 8, 0);
      lv_obj_t *hb = pui_btn(c, "", TC_BTN_NEUTRAL, lv_color_hex(TC_TITLE));
      lv_obj_set_flex_grow(hb, 0);
      lv_obj_set_size(hb, LV_PCT(100), 42);
      hotend_lbl = lv_obj_get_child(hb, 0);
      lv_obj_add_event_cb(hb, [](lv_event_t *) { Hotends::open(); }, LV_EVENT_CLICKED, NULL);
    }
  }
  add_back(pui_row(page));
  refresh_temps();
  timer = lv_timer_create([](lv_timer_t *) { refresh_temps(); }, 1000, NULL);
}

bool CalibTools::running() { return pid_state != IDLE; }

void CalibTools::calibrate_hotend(KWebSocketClient &w, const std::string &profile, const std::string &label,
                                  std::function<void()> on_save) {
  ws = &w;
  find_heaters();
  auto it = std::find_if(heaters.begin(), heaters.end(), [](const Heater &h) { return h.name == "extruder"; });
  if (it == heaters.end() || it->method != "PID") {
    KUtils::notify_toast("This only works with a PID extruder.", 3000);
    return;
  }
  const Heater h = *it;
  ask_temp(h, label, "Fit this hotend first, with the printer off. Start cold and use your usual printing "
    "temperature. It heats up and down for a few minutes: don't touch it.",
    [h, profile, label, on_save](int v) { start_pid(h, v, profile, "Hotend " + label, on_save); });
}

// ---------------------------------------------------------------- asistentes por pasos

namespace {

// melt: ablandado del todo. pull: tirar en frio; punto de partida, se ajusta con -5/+5
struct Material { const char *name; int melt, pull; };
const Material MATERIALS[] = {{"PLA", 215, 90}, {"PETG", 240, 100}, {"ABS / ASA", 250, 120}, {"Nylon", 260, 130}};
const int MARGIN = 3;

enum Step { HEATING, PUSH, COOLING, PULL, SOFT, MARK, EXTRUDING, MEASURE, RESULT };
Step step;
Material mat;
enum Job { COLD_PULL, BLOB, ESTEPS } job;
const char *JOB_NAME[] = {"Cold pull", "Plastic stuck to the nozzle", "E-Steps"};
int target;
lv_obj_t *m_temp, *m_text, *m_foot;

void m_send(const std::string &script) { ws->gcode_script(script); }

/* E-Steps: marca a 120 mm de la entrada, extruye 100 y mide lo que queda.
 * SAVE_CONFIG no puede escribir rotation_distance: se guarda en GuppyV y se pone al
 * arrancar Klipper, solo mientras printer.cfg siga con el valor de entonces. */
const double ES_MARK_MM = 120, ES_LENGTH = 100;
std::atomic<double> rd_now{0};       // lo que dice Klipper que usa
std::atomic_int es_extrude{IDLE};
double rd_first = 0, rd_new = 0, es_gap = 0;   // rd_first: el de antes de empezar
lv_obj_t *es_pad;

json &es_saved() {
  Config *c = Config::get_instance();
  return c->get_json(c->df() + "esteps");
}

void set_rd(double v) { m_send(fmt::format("SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder DISTANCE={:.6f}", v)); }

void set_target(int t) {
  target = t;
  m_send(fmt::format("M104 S{}", t));
}

double nozzle() {
#ifdef SIMULATOR
  static double fake = 25;
  return fake += std::max(-25.0, std::min(25.0, target - fake));
#endif
  json t = state("extruder/temperature");
  return t.is_number() ? t.template get<double>() : 0;
}

void m_finish(bool cool) {
  if (job == ESTEPS && rd_new != 0) set_rd(rd_first);   // sin Keep, como estaba
  rd_new = 0;
  if (cool) m_send("M104 S0\nM107");
  close_page();
}

void m_button(const char *txt, bool main, lv_event_cb_t cb) {
  lv_obj_t *b = pui_btn(m_foot, txt, main ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL,
                         main ? lv_color_white() : lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
}

void show_step(Step s);

void es_show_gap() { lv_label_set_text(m_temp, fmt::format("{:.1f} mm", es_gap).c_str()); }

void es_steps_row() {
  es_pad = pui_row(page);
  lv_obj_move_to_index(es_pad, -2);   // encima de los botones de abajo
  static const double by[] = {-5, -0.5, 0.5, 5};
  for (const double &d : by) {
    lv_obj_t *b = pui_btn(es_pad, fmt::format("{:+g}", d).c_str(), TC_BTN_NEUTRAL, lv_color_hex(TC_TITLE));
    auto cb = [](lv_event_t *e) {
      es_gap = std::max(0.0, std::min(50.0, es_gap + *(const double *)lv_event_get_user_data(e)));
      es_show_gap();
    };
    lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, (void *)&d);
    lv_obj_add_event_cb(b, cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)&d);
  }
}

void es_apply() {
  if (rd_now == 0) { KUtils::notify_toast("Klipper did not say its rotation_distance.", 3500); return; }
  if (rd_new == 0) rd_first = rd_now;
  rd_new = rd_now * (ES_MARK_MM - es_gap) / ES_LENGTH;
  rd_new = std::round(rd_new * 10000) / 10000;
  set_rd(rd_new);
  show_step(RESULT);
}

void es_keep() {
  json base = state("configfile/settings/extruder/rotation_distance");
  if (base.is_number()) {
    es_saved() = {{"base", base}, {"value", rd_new}};
    Config::get_instance()->save();
    KUtils::notify_toast("Kept. It is set again every time Klipper starts.", 3500);
  }
  rd_new = 0;
  m_finish(true);
}

void show_step(Step s) {
  step = s;
  lv_obj_clean(m_foot);
  if (es_pad) lv_obj_del(es_pad);
  es_pad = NULL;
  std::string es_txt;
  const char *txt = "";
  switch (s) {
    case HEATING:
      txt = job == BLOB ? "Heating to soften the plastic. Don't pull on it yet."
                        : "Heating the nozzle. It needs filament loaded down to the tip and the extruder lever closed.";
      break;
    case PUSH:
      txt = "Push filament until it comes out (10 mm each time). Then let it cool.";
      m_button("Push", false, [](lv_event_t *) {
        m_send("SAVE_GCODE_STATE NAME=guppy_maint\nM83\nG1 E10 F150\nRESTORE_GCODE_STATE NAME=guppy_maint");
      });
      m_button("Cool", true, [](lv_event_t *) {
        set_target(mat.pull);
        m_send("M106 S255");
        show_step(COOLING);
      });
      break;
    case COOLING:
      txt = "Cooling down. Meanwhile, OPEN THE EXTRUDER LEVER: if it stays closed you would pull against the gears.";
      break;
    case PULL:
      txt = "PULL NOW: lever open, pull the filament up, firm and steady. If it won't move, don't force it: add 5°. "
            "If it stretches, remove 5°. Repeat until the tip comes out clean.";
      m_button("-5°", false, [](lv_event_t *) { set_target(target - 5); });
      m_button("+5°", false, [](lv_event_t *) { set_target(std::min(target + 5, mat.melt)); });
      m_button("Again", false, [](lv_event_t *) { m_send("M107"); set_target(mat.melt); show_step(HEATING); });
      break;
    case SOFT:
      txt = "HOT: use pliers, never your fingers. Pull the plastic off little by little, without touching the heater "
            "or sensor wires. If it is still hard, wait a minute.";
      break;
    case MARK:
      txt = "Take the tube off the extruder. Measure 120 mm of filament up from where it goes in and make a mark there.";
      m_button("Extrude", true, [](lv_event_t *) {
        std::string g = "SAVE_GCODE_STATE NAME=guppy_maint\nM221 S100\nM83\n";
        for (int i = 0; i < (int)ES_LENGTH / 10; i++) g += "G1 E10 F60\n";   // de 10 en 10: max_extrude_only_distance
        es_extrude = RUNNING;
        ws->gcode_script(g + "M400\nRESTORE_GCODE_STATE NAME=guppy_maint", [](json &j) {
          es_extrude = j.contains("error") ? FAILED : DONE;   // el error ya sale como aviso
        });
        show_step(EXTRUDING);
      });
      break;
    case EXTRUDING:
      txt = "Pushing 100 mm, very slowly. It takes almost 2 minutes. Don't touch the filament.";
      break;
    case MEASURE:
      set_target(0);
      es_gap = ES_MARK_MM - ES_LENGTH;
      es_show_gap();
      es_steps_row();
      txt = "Measure from where the filament goes in to your mark. 20 mm is perfect. Set what you measured.";
      m_button("Next", true, [](lv_event_t *) { es_apply(); });
      break;
    case RESULT: {
      const double fed = ES_MARK_MM - es_gap;
      lv_label_set_text(m_temp, fmt::format("{:.1f} / {:.0f} mm", fed, ES_LENGTH).c_str());
      es_txt = std::fabs(fed - ES_LENGTH) > 10
        ? "That is a big difference. Look for a clog or a slipping gear before keeping it."
        : std::fabs(fed - ES_LENGTH) <= 0.5 ? "Very good, it hardly needed a change." : "Corrected. You can check it again to be sure.";
      es_txt += fmt::format("\n\nrotation_distance\n{:.4f}  >  {:.4f}", rd_first, rd_new);
      txt = es_txt.c_str();
      m_button("Again", false, [](lv_event_t *) { set_target(mat.melt); show_step(HEATING); });
      m_button("Keep", true, [](lv_event_t *) { es_keep(); });
      break;
    }
  }
  lv_label_set_text(m_text, txt);
  if (s == EXTRUDING) {   // Klipper no puede cortar lo que ya tiene en cola
    lv_obj_t *stop = pui_btn(m_foot, "STOP", TC_DANGER_DARK, lv_color_white());
    lv_obj_add_event_cb(stop, [](lv_event_t *) { KUtils::emergency_stop(*ws); }, LV_EVENT_CLICKED, NULL);
    return;
  }
  lv_obj_t *end = pui_btn(m_foot, s == PULL || s == SOFT ? "Done" : "Cancel", TC_BACK_BG, lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(end, [](lv_event_t *) { m_finish(true); }, LV_EVENT_CLICKED, NULL);
}

void m_tick() {
  if (KUtils::is_printing()) { m_finish(false); return; }   // empezada desde Mainsail: no tocar su calor
  if (!ws->is_online() || !ws->is_klippy_connected()) { rd_new = 0; close_page(); return; }   // STOP o reinicio
  if (step == EXTRUDING && es_extrude != RUNNING) show_step(es_extrude == DONE ? MEASURE : MARK);
  if (step == MEASURE || step == RESULT) return;   // el numero grande es otro
  const double t = nozzle();
  lv_label_set_text(m_temp, fmt::format("{:.0f} / {}°", t, target).c_str());
  if (step == HEATING && t >= target - MARGIN) show_step(job == COLD_PULL ? PUSH : job == BLOB ? SOFT : MARK);
  else if (step == COOLING && t <= target + MARGIN) show_step(PULL);
}

void m_start(const Material &m) {
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  mat = m;
  es_pad = NULL;
  rd_new = 0;
  rd_now = 0;
  if (job == ESTEPS) m_send("SET_EXTRUDER_ROTATION_DISTANCE EXTRUDER=extruder");   // sin DISTANCE solo lo dice
  lv_obj_t *mid = make_page(JOB_NAME[job], mat.name);
  lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  m_temp = pui_label(mid, "", &lv_font_montserrat_32, TC_ORANGE);
  m_text = pui_label(mid, "", &lv_font_montserrat_16, TC_TITLE);
  lv_obj_set_width(m_text, LV_PCT(100));
  lv_label_set_long_mode(m_text, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(m_text, LV_TEXT_ALIGN_CENTER, 0);
  m_foot = pui_row(page);
  // Sitio para trabajar. Sin home no se mueve: buscarlo con un pegote puede chocar
  json z = state("toolhead/position/2"), top = state("toolhead/axis_maximum/2");
  if (KUtils::is_homed() && z.is_number() && top.is_number()) {
    const double to = std::min(z.template get<double>() + 50, top.template get<double>() - 5);
    if (to > z.template get<double>())
      m_send(fmt::format("SAVE_GCODE_STATE NAME=guppy_maint\nG91\nG1 Z{:.1f} F600\nRESTORE_GCODE_STATE NAME=guppy_maint",
                         to - z.template get<double>()));
  }
  set_target(mat.melt);
  show_step(HEATING);
  timer = lv_timer_create([](lv_timer_t *) { m_tick(); }, 500, NULL);
}

void m_choice(lv_obj_t *mid, const char *title, const char *sub, lv_event_cb_t cb, size_t i) {
  lv_obj_t *c = pui_card(mid);
  lv_obj_set_style_bg_color(c, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
  pui_label(c, title, &lv_font_montserrat_18, TC_TITLE);
  lv_obj_t *s = pui_label(c, sub, &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(s, LV_PCT(100));
  lv_label_set_long_mode(s, LV_LABEL_LONG_WRAP);
  lv_obj_set_user_data(c, (void *)(intptr_t)i);
  lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, NULL);
}

void m_materials(Job j) {
  job = j;
  lv_obj_t *mid = make_page(JOB_NAME[j], j == ESTEPS
    ? "Checks that 100 mm of filament are really 100. You need a ruler and a pen. Which filament is loaded?"
    : "Which filament is in the nozzle?");
  for (size_t i = 0; i < sizeof(MATERIALS) / sizeof(*MATERIALS); i++) {
    const Material &m = MATERIALS[i];
    const std::string sub = j == COLD_PULL ? fmt::format("Heats to {}°, pull at {}°", m.melt, m.pull) : fmt::format("Heats to {}°", m.melt);
    m_choice(mid, m.name, sub.c_str(), [](lv_event_t *e) {
      m_start(MATERIALS[(size_t)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e))]);
    }, i);
  }
  add_back(pui_row(page));
}

}  // namespace

void CalibTools::open_maintenance(KWebSocketClient &w) {
  ws = &w;
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  if (pid_state != IDLE) { KUtils::notify_toast("A calibration is already running.", 2500); return; }
  lv_obj_t *mid = make_page(LV_SYMBOL_SETTINGS "  Maintenance", "Step by step: the printer heats and waits, you follow the screen.");
  m_choice(mid, "Cold pull", "Partial clog or dirty nozzle: pulls the dirt out with the filament.",
           [](lv_event_t *) { m_materials(COLD_PULL); }, 0);
  m_choice(mid, "Plastic stuck to the nozzle", "Softens the blob so you can remove it.",
           [](lv_event_t *) { m_materials(BLOB); }, 0);
  add_back(pui_row(page));
}

void CalibTools::open_esteps(KWebSocketClient &w) {
  ws = &w;
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  if (pid_state != IDLE) { KUtils::notify_toast("A calibration is already running.", 2500); return; }
  m_materials(ESTEPS);
}

void CalibTools::setup(KWebSocketClient &w) {
  ws = &w;
  ws->register_method_callback("notify_gcode_response", "CalibTools", [](json &j) {
    auto &v = j["/params/0"_json_pointer];
    double d;
    if (v.is_string() && sscanf(v.template get<std::string>().c_str(), "// Extruder 'extruder' rotation distance set to %lf", &d) == 1) rd_now = d;
  });
}

void CalibTools::restore_esteps() {
  json &s = es_saved();
  json base = state("configfile/settings/extruder/rotation_distance");
  if (!s.is_object() || !base.is_number() || KUtils::is_printing()) return;
  if (!s["base"].is_number() || !s["value"].is_number()
      || std::fabs(s["base"].template get<double>() - base.template get<double>()) > 1e-6) {
    s = nullptr;   // lo han cambiado en printer.cfg: manda ese
    Config::get_instance()->save();
    return;
  }
  set_rd(s["value"].template get<double>());
}
