#include "calib_tools.h"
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

lv_obj_t *make_btn(lv_obj_t *row, const char *txt, uint32_t bg, lv_color_t fg) {
  lv_obj_t *b = lv_btn_create(row);
  lv_obj_set_size(b, 10, 46);
  lv_obj_set_flex_grow(b, 1);
  lv_obj_set_style_radius(b, 14, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_t *l = pui_label(b, txt, &lv_font_montserrat_16, TC_TITLE);
  lv_obj_set_style_text_color(l, fg, 0);
  lv_obj_center(l);
  return b;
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
  lv_obj_t *b = make_btn(foot, LV_SYMBOL_LEFT "  Back", TC_BACK_BG, lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(b, [](lv_event_t *) { close_page(); }, LV_EVENT_CLICKED, NULL);
  return b;
}

// ---------------------------------------------------------------- tornillos

struct Screw { std::string key; double x, y; int col, row; };
std::vector<Screw> screws;
std::vector<std::pair<lv_obj_t *, lv_obj_t *>> cells;   // texto grande y altura
std::vector<lv_coord_t> gcol, grow;
std::string shown;

json screws_config() {
#ifdef SIMULATOR
  return R"({"screw1":[30,30],"screw2":[220,30],"screw3":[220,220],"screw4":[30,220]})"_json;
#endif
  return state("configfile/settings/screws_tilt_adjust");
}

json screws_results() {
#ifdef SIMULATOR
  return R"({"screw1":{"z":1.02,"sign":"CW","adjust":"00:00","is_base":true},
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
  for (size_t i = 0; i < screws.size(); i++) {
    std::string big = "-", small = "not measured";
    uint32_t color = TC_TEXT2;
    if (r.is_object() && r.contains(screws[i].key)) {
      const json &s = r[screws[i].key];
      const std::string turn = turn_text(s.value("adjust", ""));
      small = fmt::format("Z {:.3f}", s.value("z", 0.0));
      if (s.value("is_base", false)) { big = "Base"; color = TC_ACCENT; small += "  don't turn"; }
      else if (turn.empty()) { big = LV_SYMBOL_OK " OK"; color = TC_OK; }
      else { big = s.value("sign", "") + "  " + turn; color = TC_WARN; }
    }
    lv_label_set_text(cells[i].first, big.c_str());
    lv_obj_set_style_text_color(cells[i].first, lv_color_hex(color), 0);
    lv_label_set_text(cells[i].second, small.c_str());
  }
}

// ---------------------------------------------------------------- PID / MPC

struct Heater { std::string name, label, method; int max, target; };
std::vector<Heater> heaters;
std::vector<lv_obj_t *> temps;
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
    if (heaters[i].name == "extruder" && Hotends::supported()) s += "   " + Hotends::label(Hotends::current());
    lv_label_set_text(temps[i], s.c_str());
  }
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
    KUtils::notify_toast("Bed screws aren't set up.\nAdd [screws_tilt_adjust] to printer.cfg.", 4000);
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
    "Seen from above, front at the bottom. CW = clockwise, CCW = counter-clockwise, in turns. Measure again until all say OK.");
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

  lv_obj_t *foot = pui_row(page);
  lv_obj_t *go = make_btn(foot, "Measure", TC_BTN_PRIMARY, lv_color_white());
  lv_obj_add_event_cb(go, [](lv_event_t *) {
    if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
    KUtils::confirm("Measure the bed screws?\nThe printer will home and probe the bed.", []() {
      ws->gcode_script("G28\nSCREWS_TILT_CALCULATE");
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
    lv_obj_t *b = make_btn(c, "Calibrate", TC_BTN_PRIMARY, lv_color_white());
    lv_obj_set_flex_grow(b, 0);
    lv_obj_set_width(b, 108);
    lv_obj_set_user_data(b, (void *)(intptr_t)i);
    lv_obj_add_event_cb(b, [](lv_event_t *e) {
      if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
      const Heater h = heaters[(size_t)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e))];
      ask_temp(h, h.label + " " + h.method,
        "The heater goes up and down around this temperature several times. Don't touch it.",
        [h](int v) { start_pid(h, v); });
    }, LV_EVENT_CLICKED, NULL);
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

// ---------------------------------------------------------------- mantenimiento

namespace {

// melt: ablandado del todo. pull: tirar en frio; punto de partida, se ajusta con -5/+5
struct Material { const char *name; int melt, pull; };
const Material MATERIALS[] = {{"PLA", 215, 90}, {"PETG", 240, 100}, {"ABS / ASA", 250, 120}, {"Nylon", 260, 130}};
const int MARGIN = 3;

enum Step { HEATING, PUSH, COOLING, PULL, BLOB };
Step step;
Material mat;
bool cold_pull;
int target;
lv_obj_t *m_temp, *m_text, *m_foot;

void m_send(const std::string &script) { ws->gcode_script(script); }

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
  if (cool) m_send("M104 S0\nM107");
  close_page();
}

void m_button(const char *txt, bool main, lv_event_cb_t cb) {
  lv_obj_t *b = make_btn(m_foot, txt, main ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL,
                         main ? lv_color_white() : lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
}

void show_step(Step s) {
  step = s;
  lv_obj_clean(m_foot);
  const char *txt = "";
  switch (s) {
    case HEATING:
      txt = cold_pull ? "Heating the nozzle. It needs filament loaded down to the tip and the extruder lever closed." : "Heating to soften the plastic. Don't pull on it yet.";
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
    case BLOB:
      txt = "HOT: use pliers, never your fingers. Pull the plastic off little by little, without touching the heater "
            "or sensor wires. If it is still hard, wait a minute.";
      break;
  }
  lv_label_set_text(m_text, txt);
  lv_obj_t *end = make_btn(m_foot, s == PULL || s == BLOB ? "Done" : "Cancel", TC_BACK_BG, lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(end, [](lv_event_t *) { m_finish(true); }, LV_EVENT_CLICKED, NULL);
}

void m_tick() {
  if (KUtils::is_printing()) { m_finish(false); return; }   // empezada desde Mainsail: no tocar su calor
  const double t = nozzle();
  lv_label_set_text(m_temp, fmt::format("{:.0f} / {}°", t, target).c_str());
  if (step == HEATING && t >= target - MARGIN) show_step(cold_pull ? PUSH : BLOB);
  else if (step == COOLING && t <= target + MARGIN) show_step(PULL);
}

void m_start(const Material &m) {
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  mat = m;
  lv_obj_t *mid = make_page(cold_pull ? "Cold pull" : "Plastic stuck to the nozzle", mat.name);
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

void m_materials(bool cold) {
  cold_pull = cold;
  lv_obj_t *mid = make_page(cold ? "Cold pull" : "Plastic stuck to the nozzle", "Which filament is in the nozzle?");
  for (size_t i = 0; i < sizeof(MATERIALS) / sizeof(*MATERIALS); i++) {
    const Material &m = MATERIALS[i];
    const std::string sub = cold ? fmt::format("Heats to {}°, pull at {}°", m.melt, m.pull) : fmt::format("Heats to {}°", m.melt);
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
           [](lv_event_t *) { m_materials(true); }, 0);
  m_choice(mid, "Plastic stuck to the nozzle", "Softens the blob so you can remove it.",
           [](lv_event_t *) { m_materials(false); }, 0);
  add_back(pui_row(page));
}
