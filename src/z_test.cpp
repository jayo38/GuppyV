#include "z_test.h"
#include "z_save.h"
#include "config.h"
#include "hotends.h"
#include "mesh_pick.h"
#include "portrait_ui.h"
#include "state.h"
#include "utils.h"
#include "hv/requests.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <regex>
#include <set>
#include <thread>
#include <vector>

namespace {

const char *FILES[] = {"", "guppyv_z_test.gcode", "guppyv_z_square.gcode"};
const char *NOZZLES[] = {"0.2", "0.4", "0.6", "0.8"};
// 1 atras izquierda, 2 atras derecha, 3 centro, 4 delante izquierda, 5 delante derecha
const int POS[5][2] = {{-1, 1}, {1, 1}, {0, 0}, {-1, -1}, {1, -1}};

KWebSocketClient *ws = NULL;
std::mutex *lv_lock = NULL;

struct Material { std::string name; int hot, bed; };
std::vector<Material> mats;
int mat = 0, noz = 1;       // elegidos
int slot = 0;               // sitio libre para el cuadro repetido; -1: el grande, en el centro
bool accepted = false;      // "Looks good" pulsado, esperando a que pare
double accepted_z = 0;
bool sending = false;

lv_obj_t *page = NULL, *info = NULL;
lv_obj_t *mat_btns[4], *noz_btns[4], *sq_btns[5], *again_btn = NULL, *save_btn = NULL;
int chosen = -1;

json state(const std::string &path) {
  return State::get_instance()->get_data(json::json_pointer("/printer_state/" + path));
}

double num(const json &j, double def) { return j.is_number() ? j.get<double>() : def; }

json &conf() {
  Config *c = Config::get_instance();
  return c->get_json(c->df() + "z_test");
}

void load_choice() {
  mats.clear();
  json &p = Config::get_instance()->get_json(Config::get_instance()->df() + "preheat");
  if (p.is_array())
    for (auto &m : p)
      if (mats.size() < 4 && m.is_object() && m.value("name", json()).is_string()
          && m.value("nozzle", json()).is_number() && m.value("bed", json()).is_number())
        mats.push_back({m["name"].get<std::string>(), m["nozzle"].get<int>(), m["bed"].get<int>()});
  if (mats.empty()) mats = {{"PLA", 210, 60}, {"PETG", 240, 75}, {"ABS / ASA", 250, 100}, {"TPU", 225, 45}};
  mat = 0;
  noz = 1;
  json &c = conf();
  if (!c.is_object()) return;
  const std::string m = c.value("material", json()).is_string() ? c["material"].get<std::string>() : "";
  for (size_t i = 0; i < mats.size(); i++) if (mats[i].name == m) mat = i;
  if (c.value("nozzle", json()).is_number()) noz = std::max(0, std::min(3, c["nozzle"].get<int>()));
}

/* La boquilla puesta: la del nombre del hotend elegido ("Grande 0.6") o la de la configuracion */
void guess_nozzle() {
  double d = num(state("configfile/settings/extruder/nozzle_diameter"), 0.0);
  if (Hotends::supported()) {
    const std::string l = Hotends::label(Hotends::current());
    for (const char *n : NOZZLES)
      if (l.size() > 3 && l.compare(l.size() - 3, 3, n) == 0) d = std::atof(n);
  }
  for (int i = 0; i < 4; i++) if (std::fabs(std::atof(NOZZLES[i]) - d) < 0.05) noz = i;
}

double nozzle_mm() { return std::atof(NOZZLES[noz]); }
double layer_h() { return nozzle_mm() * 0.5; }
double z_step() { return std::min(0.04, layer_h() * 0.2); }   // entre un cuadro y el siguiente

int limit(const char *heater, int t) {
  return (int)std::min((double)t, num(state(std::string("configfile/settings/") + heater + "/max_temp"), t + 10.0) - 10.0);
}
int hot() { return limit("extruder", mats[mat].hot); }
int bed() { return limit("heater_bed", mats[mat].bed); }

/* ---- zona de la cama ---- */
struct Area { double x = 0, y = 0, half = 0; };

bool find_area(Area &a) {
  json s = state("configfile/settings");
  if (!s.is_object()) return false;
  // Lo que cubre la malla es cama seguro; los ejes pueden salirse de ella
  json m = s.value("bed_mesh", json::object());
  auto pair = [](const json &v, double &x, double &y) {
    if (!v.is_array() || v.size() < 2 || !v[0].is_number() || !v[1].is_number()) return false;
    x = v[0].get<double>(); y = v[1].get<double>();
    return true;
  };
  double x0, y0, x1, y1;
  if (m.is_object() && pair(m.value("mesh_min", json()), x0, y0) && pair(m.value("mesh_max", json()), x1, y1)) {
    a = {(x0 + x1) / 2, (y0 + y1) / 2, std::min(x1 - x0, y1 - y0) / 2};
  } else if (m.is_object() && m.value("mesh_radius", json()).is_number()) {
    a = {0, 0, m["mesh_radius"].get<double>() * 0.7};
  } else if (s.contains("stepper_x") && s.contains("stepper_y")) {
    x0 = std::max(0.0, num(s["stepper_x"].value("position_min", json()), 0));
    y0 = std::max(0.0, num(s["stepper_y"].value("position_min", json()), 0));
    x1 = num(s["stepper_x"].value("position_max", json()), 0);
    y1 = num(s["stepper_y"].value("position_max", json()), 0);
    a = {(x0 + x1) / 2, (y0 + y1) / 2, std::min(x1 - x0, y1 - y0) / 2 - 15};
  } else {
    return false;
  }
  return a.half >= 45;
}

/* ---- G-code ---- */
struct Gcode {
  std::string out;
  double e_total = 0, secs = 0, x = 0, y = 0;
  double h, w, af;

  Gcode() {
    h = layer_h();
    w = nozzle_mm() * 1.125;
    const double d = num(state("configfile/settings/extruder/filament_diameter"), 1.75);
    af = M_PI * d * d / 4;
  }
  void add(const std::string &l) { out += l + "\n"; }
  void travel(double nx, double ny, double z) {
    add("G1 E-0.6 F1800");
    add(fmt::format("G1 Z{:.3f} F600", z + 1.0));
    add(fmt::format("G1 X{:.2f} Y{:.2f} F9000", nx, ny));
    add(fmt::format("G1 Z{:.3f} F600", z));
    add("G1 E0.6 F1800");
    x = nx; y = ny; secs += 1.5;
  }
  void line(double nx, double ny, double area, double speed) {
    const double len = std::hypot(nx - x, ny - y), e = len * area / af;
    add(fmt::format("G1 X{:.2f} Y{:.2f} E{:.5f} F{:.0f}", nx, ny, e, speed * 60));
    e_total += e; secs += len / speed; x = nx; y = ny;
  }
  /* Purga: gorda, sin pasar del limite de Klipper. Ese limite sale de la boquilla de la
   * configuracion, que puede no ser la que hay puesta. */
  void prime(double cx, double y0, double len) {
    travel(cx - len / 2, y0, h);
    const double cfg = num(state("configfile/settings/extruder/nozzle_diameter"), 0.4);
    const double top = num(state("configfile/settings/extruder/max_extrude_cross_section"), 4 * cfg * cfg);
    line(cx + len / 2, y0, std::min(2.5 * nozzle_mm() * nozzle_mm(), 0.9 * top), 12);
  }
  /* Un cuadro macizo de una capa: contorno y vaiven de delante a atras */
  void square(double cx, double cy, double size, double z, double speed) {
    const double sp = w - h * (1 - M_PI / 4), r = size / 2 - w / 2;
    travel(cx - r, cy - r, z);
    for (auto &p : {std::pair<double, double>{1, -1}, {1, 1}, {-1, 1}, {-1, -1}})
      line(cx + p.first * r, cy + p.second * r, sp * h, speed);
    const double q = r - sp;
    const int n = std::max(1, (int)std::lround(2 * q / sp));
    const double dy = 2 * q / n;
    travel(cx - q, cy - q, z);
    for (int i = 0; i <= n; i++) {
      const double side = i % 2 ? -1 : 1;
      line(cx + side * q, cy - q + i * dy, dy * h, speed);
      if (i < n) line(cx + side * q, cy - q + (i + 1) * dy, dy * h, speed);
    }
  }
};

/* START_PRINT de la impresora, si se le pueden dar las dos temperaturas; si no, lo basico */
std::string start_gcode() {
  for (const char *name : {"start_print", "print_start"}) {
    json g = state(std::string("configfile/settings/gcode_macro ") + name + "/gcode");
    if (!g.is_string()) continue;
    const std::string s = g.get<std::string>();
    std::set<std::string> have;
    std::regex re("params\\.([A-Z_0-9]+)");
    for (std::sregex_iterator i(s.begin(), s.end(), re), e; i != e; ++i) have.insert((*i)[1]);
    std::string b, x;
    for (const char *k : {"BED_TEMP", "BED", "BEDTEMP", "BED_TEMPERATURE", "T_BED"})
      if (b.empty() && have.count(k)) b = k;
    for (const char *k : {"EXTRUDER_TEMP", "HOTEND_TEMP", "NOZZLE_TEMP", "TOOL_TEMP", "EXTRUDER", "HOTEND", "NOZZLE", "EXTRUDER_TEMPERATURE", "T_EXTRUDER"})
      if (x.empty() && have.count(k)) x = k;
    if (b.empty() || x.empty()) continue;
    std::string up = name;
    std::transform(up.begin(), up.end(), up.begin(), ::toupper);
    return fmt::format("{} {}={} {}={}", up, b, bed(), x, hot());
  }
  std::string s = fmt::format("M140 S{}\nM104 S150\nM190 S{}\nG28", bed(), bed());
  json m = state("bed_mesh/profiles");
  const std::string mesh = !MeshPick::active().empty() ? MeshPick::active() : "default";
  if (m.is_object() && m.contains(mesh)) s += "\nBED_MESH_PROFILE LOAD=\"" + mesh + "\"";
  return s;
}

struct Layout { double size, off, reach, big; };

Layout layout(const Area &a) {
  Layout l;
  const double f = std::min(1.0, (a.half - 28) / 42.5);   // deja sitio para repetir uno al lado
  l.size = 25 * f;
  l.off = 30 * f;
  l.reach = l.off + l.size / 2;
  l.big = std::min(40.0, a.half - l.reach - 10);
  return l;
}

Gcode build(ZTest::Kind k, const Area &a) {
  Gcode g;
  const Layout l = layout(a);
  const bool big = k == ZTest::SQUARE && slot < 0;
  const bool ready = k == ZTest::SQUARE && !big && KUtils::is_homed();   // mismo cero de Z que los cinco
  g.add("; GuppyV: Z test");
  if (ready) g.add(fmt::format("M140 S{}", bed()));
  else g.add(start_gcode());
  g.add(fmt::format("M104 S{}", hot()));
  g.add(fmt::format("TEMPERATURE_WAIT SENSOR=heater_bed MINIMUM={}", bed() - 3));
  g.add(fmt::format("TEMPERATURE_WAIT SENSOR=extruder MINIMUM={}", hot() - 3));
  g.add("G90\nM83\nG92 E0\nM106 S0");
  if (k == ZTest::FIVE) {
    g.prime(a.x, a.y - l.reach - 6, 2 * l.reach);
    for (int i = 0; i < 5; i++)
      g.square(a.x + POS[i][0] * l.off, a.y + POS[i][1] * l.off, l.size, g.h + (i - 2) * z_step(), 40);
  } else if (big) {
    const double size = std::min(70.0, 2 * (a.half - 10));
    g.prime(a.x, a.y - size / 2 - 5, size);
    g.square(a.x, a.y, size, g.h, 45);
  } else {
    const double d = l.reach + 10 + l.big / 2;
    const double x = a.x + (slot == 0 ? d : slot == 1 ? -d : 0), y = a.y + (slot == 2 ? d : 0);
    g.prime(x, y - l.big / 2 - 5, l.big);
    g.square(x, y, l.big, g.h, 30);     // mas despacio: da tiempo a ajustar
  }
  // Se queda templado para poder repetir; si nadie toca nada, lo apaga idle_timeout
  g.add("G1 E-2 F1800");
  g.add(fmt::format("G1 Z{:.2f} F600", g.h + 10));
  g.add(fmt::format("G1 X{:.1f} Y{:.1f} F6000", a.x + a.half * 0.55, a.y + a.half - 2));
  g.add("M104 S150\nM82\nG92 E0\nM400");
  return g;
}

void close_page() {
  if (page == NULL) return;
  lv_obj_del_async(page);   // se cierra desde un boton suyo
  page = NULL;
  info = again_btn = save_btn = NULL;
}

void send(ZTest::Kind k) {
  if (sending) return;
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  Area a;
  if (!find_area(a)) { KUtils::notify_toast("The bed size is unknown or too small", 3000); return; }
  const Gcode g = build(k, a);
  const std::string path = std::string("/tmp/") + FILES[k];
  { std::ofstream f(path, std::ios::trunc); f << g.out; if (!f.good()) { KUtils::notify_toast("Could not write the test file", 3000); return; } }
  Config *c = Config::get_instance();
  const std::string url = fmt::format("http://{}:{}/server/files/upload", c->get<std::string>(c->df() + "moonraker_host"),
                                      c->get<uint32_t>(c->df() + "moonraker_port"));
  spdlog::info("z test {}: nozzle {}, {}/{}", (int)k, NOZZLES[noz], hot(), bed());
  sending = true;
  std::thread([url, path]() {
    std::map<std::string, std::string> form = {{"root", "gcodes"}, {"print", "true"}};
    auto r = requests::uploadFormFile(url.c_str(), "file", path.c_str(), form);
    bool ok = false;
    if (r != NULL && (r->status_code == 200 || r->status_code == 201)) {
      json j = json::parse(r->body, NULL, false);
      if (j.is_object() && j.contains("result") && j["result"].is_object()) j = j["result"];
      ok = j.is_object() && j.value("print_started", false);
    }
    std::remove(path.c_str());
    std::lock_guard<std::mutex> lock(*lv_lock);
    sending = false;
    if (ok) { close_page(); return; }
    spdlog::error("z test: upload failed ({})", r == NULL ? 0 : (int)r->status_code);
    KUtils::notify_toast("Could not start the test print", 3000);
  }).detach();
}

/* ---- pantallas ---- */
lv_obj_t *btn(lv_obj_t *parent, const char *txt, uint32_t bg, uint32_t fg, lv_event_cb_t cb, int i = 0) {
  lv_obj_t *b = lv_btn_create(parent);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_hor(b, 2, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_set_style_color_filter_opa(b, LV_OPA_TRANSP, LV_STATE_DISABLED);
  lv_obj_set_style_opa(b, LV_OPA_50, LV_STATE_DISABLED);
  lv_obj_center(pui_label(b, txt, &lv_font_montserrat_16, fg));
  lv_obj_set_user_data(b, (void *)(intptr_t)i);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  return b;
}

int idx(lv_event_t *e) { return (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e)); }

void mark(lv_obj_t *b, bool on) {
  lv_obj_set_style_bg_color(b, lv_color_hex(on ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL), 0);
  lv_obj_set_style_text_color(lv_obj_get_child(b, 0), on ? lv_color_white() : lv_color_hex(TC_TITLE), 0);
}

lv_obj_t *text(lv_obj_t *parent, const char *t, const lv_font_t *f, uint32_t col, bool center = false) {
  lv_obj_t *l = pui_label(parent, t, f, col);
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  if (center) lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return l;
}

lv_obj_t *new_page() {
  if (page != NULL) lv_obj_del(page);
  page = lv_obj_create(lv_scr_act());
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_radius(page, 0, 0);
  lv_obj_set_style_border_width(page, 0, 0);
  lv_obj_set_style_pad_all(page, 10, 0);
  lv_obj_set_style_pad_row(page, 8, 0);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  return page;
}

void refresh_open() {
  for (size_t i = 0; i < mats.size(); i++) mark(mat_btns[i], (int)i == mat);
  for (int i = 0; i < 4; i++) mark(noz_btns[i], i == noz);
  Area a;
  if (!find_area(a)) { lv_label_set_text(info, "The bed size is unknown or too small"); return; }
  const Gcode g = build(ZTest::SQUARE, a);
  const double grams = g.e_total * g.af * 1.25 / 1000;
  lv_label_set_text(info, fmt::format(fmt::runtime(ui::landscape() ? "{}\u00b0 / {}\u00b0 bed, {:.1f} g of filament, about {} min plus heating" : "{}\u00b0 / {}\u00b0 bed\n{:.1f} g of filament, about {} min plus heating"),
    hot(), bed(), grams, (int)std::ceil(g.secs / 60 * 1.1)).c_str());
}

void remember() {
  conf() = {{"material", mats[mat].name}, {"nozzle", noz}};
  Config::get_instance()->save();
}

void close_and_cool() {
  ws->gcode_script("TURN_OFF_HEATERS");
  close_page();
}

/* La altura del cuadro elegido pasa a ser la de la impresora (aun sin guardar) */
void apply_choice() {
  const double d = chosen < 0 ? 0.0 : (chosen - 2) * z_step();
  if (!ZSave::is_zero(d)) ZSave::adjust(*ws, d > 0, fmt::format("{:.3f}", std::fabs(d)));
  if (chosen >= 0) chosen = 2;   // ya aplicada: no sumarla dos veces si algo falla
}

void again_cb(lv_event_t *) {
  if (sending) return;
  auto go = []() { apply_choice(); send(ZTest::SQUARE); };
  if (slot >= 2) {
    KUtils::confirm("No free space left.\nRemove the squares from the bed first.", [go]() { slot = 0; go(); });
  } else {
    slot++;
    go();
  }
}

void save_cb(lv_event_t *) {
  const double d = chosen < 0 ? 0.0 : (chosen - 2) * z_step();
  if (ZSave::is_zero(ZSave::current() + d)) {
    KUtils::notify_toast("Nothing to save: this is the height already saved", 3000);
    close_and_cool();
    return;
  }
  if (!ZSave::auto_saved() && ZSave::script().empty()) { KUtils::notify_toast("This printer has no way to save it", 3000); return; }
  apply_choice();
  if (ZSave::auto_saved()) close_and_cool();
  else { ZSave::save(*ws); close_page(); }
}

void show_result(bool five) {
  const bool land = ui::landscape();
  chosen = -1;
  new_page();
  lv_obj_t *left = page, *right = page;
  if (land) {
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(page, 16, 0);
    auto col = []() {
      lv_obj_t *c = lv_obj_create(page);
      lv_obj_remove_style_all(c);
      lv_obj_set_height(c, LV_PCT(100));
      lv_obj_set_flex_grow(c, 1);
      lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_row(c, 8, 0);
      return c;
    };
    if (five) left = col();
    right = col();
  }
  text(right, five ? "Which square came out best?" : "How did this one come out?", &lv_font_montserrat_18, TC_TITLE, land);
  text(right, five ? "They are placed like on the bed." : "Save it, or print another one next to it.", &lv_font_montserrat_14, TC_TEXT2, land);

  if (five) {
    lv_obj_t *bedc = lv_obj_create(left);
    pui_card_style(bedc);
    lv_obj_set_style_pad_all(bedc, 10, 0);
    if (land) { lv_obj_set_width(bedc, LV_PCT(100)); lv_obj_set_flex_grow(bedc, 1); }
    else { lv_obj_set_width(bedc, LV_PCT(100)); lv_obj_set_flex_grow(bedc, 1); }
    const lv_align_t at[] = {LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT, LV_ALIGN_CENTER, LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_RIGHT};
    for (int i = 0; i < 5; i++) {
      sq_btns[i] = btn(bedc, std::to_string(i + 1).c_str(), TC_BTN_NEUTRAL, TC_TITLE, [](lv_event_t *e) {
        chosen = idx(e);
        for (int k = 0; k < 5; k++) mark(sq_btns[k], k == chosen);
        lv_obj_clear_state(again_btn, LV_STATE_DISABLED);
        lv_obj_clear_state(save_btn, LV_STATE_DISABLED);
      }, i);
      lv_obj_set_size(sq_btns[i], LV_PCT(32), LV_PCT(31));
      lv_obj_set_style_text_font(lv_obj_get_child(sq_btns[i], 0), &lv_font_montserrat_22, 0);
      lv_obj_align(sq_btns[i], at[i], 0, 0);
    }
    text(left, "Front of the printer", &lv_font_montserrat_12, TC_MUTED, true);
  } else if (!land) {
    lv_obj_t *gap = lv_obj_create(page);
    lv_obj_remove_style_all(gap);
    lv_obj_set_flex_grow(gap, 1);
  }

  again_btn = btn(right, five ? LV_SYMBOL_REFRESH "  Print this one again" : LV_SYMBOL_REFRESH "  Print another", TC_BTN_NEUTRAL, TC_TITLE, again_cb);
  save_btn = btn(right, LV_SYMBOL_SAVE "  Save this height", TC_BTN_PRIMARY, TC_WHITE, save_cb);
  lv_obj_t *no = btn(right, "Close", TC_BACK_BG, TC_TITLE, [](lv_event_t *) { close_and_cool(); });
  for (lv_obj_t *b : {again_btn, save_btn, no}) lv_obj_set_size(b, LV_PCT(100), land ? 52 : 44);
  if (five) for (lv_obj_t *b : {again_btn, save_btn}) lv_obj_add_state(b, LV_STATE_DISABLED);
  text(right, five ? "Printing it again uses a free area, and you can adjust Z while it prints." : "Saving restarts Klipper.",
       &lv_font_montserrat_12, TC_MUTED, true);
}

}  // namespace

namespace ZTest {

void setup(KWebSocketClient &w, std::mutex &l) { ws = &w; lv_lock = &l; }

Kind kind(const std::string &file) {
  for (int k : {FIVE, SQUARE}) if (file == FILES[k]) return (Kind)k;
  return NONE;
}

void open() {
  if (ws == NULL) return;
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  load_choice();
  guess_nozzle();
  const bool land = ui::landscape();
  new_page();
  pui_title(page, "Z test print");
  text(page, land ? "One big square: adjust the height while it prints." :
       "Prints one big square. Raise or lower the nozzle while it prints and stop when it looks good.",
       &lv_font_montserrat_14, TC_TEXT2);
  text(page, "Material", &lv_font_montserrat_12, TC_MUTED);
  lv_obj_t *r = pui_row(page);
  if (!land) { lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW_WRAP); lv_obj_set_style_pad_row(r, 6, 0); }
  for (size_t i = 0; i < mats.size(); i++) {
    mat_btns[i] = btn(r, mats[i].name.c_str(), TC_BTN_NEUTRAL, TC_TITLE, [](lv_event_t *e) { mat = idx(e); refresh_open(); }, i);
    lv_obj_set_height(mat_btns[i], 42);
    if (land) lv_obj_set_flex_grow(mat_btns[i], 1);
    else lv_obj_set_width(mat_btns[i], LV_PCT(48));
  }
  text(page, "Nozzle", &lv_font_montserrat_12, TC_MUTED);
  r = pui_row(page);
  for (int i = 0; i < 4; i++) {
    noz_btns[i] = btn(r, NOZZLES[i], TC_BTN_NEUTRAL, TC_TITLE, [](lv_event_t *e) { noz = idx(e); refresh_open(); }, i);
    lv_obj_set_height(noz_btns[i], 42);
    lv_obj_set_flex_grow(noz_btns[i], 1);
  }
  slot = -1;   // el grande; y despues, los tres sitios libres
  info = text(page, "", &lv_font_montserrat_14, TC_TITLE);
  text(page, "The bed must be empty.", &lv_font_montserrat_12, TC_WARN);
  lv_obj_t *gap = lv_obj_create(page);
  lv_obj_remove_style_all(gap);
  lv_obj_set_flex_grow(gap, 1);
  lv_obj_t *five = btn(page, land ? "Compare 5" : "Compare 5 heights instead", TC_BTN_NEUTRAL, TC_TITLE, [](lv_event_t *) {
    if (sending) return;
    KUtils::confirm("Print 5 squares, each at a different height?\nThen you tap the one that came out best.", []() {
      remember();
      send(FIVE);
    });
  });
  lv_obj_set_size(five, LV_PCT(100), 38);
  r = pui_row(page);
  lv_obj_t *no = btn(r, LV_SYMBOL_LEFT "  Back", TC_BACK_BG, TC_TITLE, [](lv_event_t *) { close_page(); });
  lv_obj_t *go = btn(r, LV_SYMBOL_PLAY "  Print", TC_BTN_PRIMARY, TC_WHITE, [](lv_event_t *) {
    if (sending) return;
    remember();
    send(SQUARE);
  });
  for (lv_obj_t *b : {no, go}) { lv_obj_set_height(b, 46); lv_obj_set_flex_grow(b, 1); }
  if (land) {   // no hay alto para otra fila
    lv_obj_set_parent(five, r);
    lv_obj_move_to_index(five, 1);
    lv_obj_set_size(five, LV_PCT(32), 46);
  }
  refresh_open();
}

void close() { close_page(); accepted = false; }

bool adjusting() {
  json f = state("print_stats/filename");
  return f.is_string() && kind(f.get<std::string>()) == SQUARE;
}

bool accepting() { return accepted; }

void accept() {
  if (ws == NULL || accepted) return;
  accepted = true;
  accepted_z = ZSave::current();
  KUtils::notify_toast("Stopping the test...", 3000);
  ws->gcode_script("CANCEL_PRINT", [](json &j) {
    if (!j.contains("error")) return;
    std::lock_guard<std::mutex> lock(*lv_lock);
    accepted = false;
  });
}

bool save_accepted() {
  if (!accepted) return false;
  accepted = false;
  ws->send_jsonrpc("server.files.delete_file", json{{"path", std::string("gcodes/") + FILES[SQUARE]}});
  if (ZSave::is_zero(accepted_z) || ZSave::auto_saved()) {
    KUtils::notify_toast("Nothing to save: this is the height already saved", 3000);
    ws->gcode_script("TURN_OFF_HEATERS");
  } else if (ZSave::script().empty()) {
    KUtils::notify_toast("This printer has no way to save it", 3000);
  } else {
    // una macro de cancelar puede haber tocado el ajuste
    if (!ZSave::is_zero(ZSave::current() - accepted_z)) ws->gcode_script(fmt::format("SET_GCODE_OFFSET Z={:.3f}", accepted_z));
    ZSave::save(*ws);
  }
  return true;
}

void finished(Kind k) {
  if (ws == NULL || k == NONE) return;
  load_choice();   // GuppyV puede haberse reiniciado a media prueba
  ws->send_jsonrpc("server.files.delete_file", json{{"path", std::string("gcodes/") + FILES[k]}});
  show_result(k == FIVE);
}

}  // namespace ZTest
