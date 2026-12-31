#include "inputshaper_panel.h"
#include "portrait_ui.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

static const char *AXIS[] = {"X", "Y"};

static json klipper_config(const std::string &path) {
  return State::get_instance()->get_data(json::json_pointer("/printer_state/configfile/config/" + path));
}

/* Un acelerometro fijo en cada eje: no hay que mover nada entre X e Y */
static bool two_sensors() {
  json c = klipper_config("resonance_tester");
  if (!c.is_object()) return false;
  auto x = c.find("accel_chip_x"), y = c.find("accel_chip_y");
  return x != c.end() && y != c.end() && *x != *y;
}

static std::string upper(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::toupper(c); });
  return s;
}

/* Lo que hay en printer.cfg, "" si no hay nada */
static std::string saved_shaper(int axis) {
  json c = klipper_config("input_shaper");
  if (!c.is_object()) return "";
  const std::string a = axis == 0 ? "x" : "y", f = "shaper_freq_" + a;
  const double hz = c.contains(f) && c[f].is_string() ? std::atof(c[f].template get<std::string>().c_str()) : 0;
  if (hz <= 0) return "";
  std::string type = "mzv";   // el de serie en Klipper
  for (const std::string &k : {std::string("shaper_type"), "shaper_type_" + a})
    if (c.contains(k) && c[k].is_string()) type = c[k].template get<std::string>();
  return fmt::format("{}  {:.1f} Hz", upper(type), hz);
}

InputShaperPanel::InputShaperPanel(KWebSocketClient &c, std::mutex &l) : ws(c), lv_lock(l) {
  ws.register_method_callback("notify_gcode_response", "InputShaperPanel", [this](json &j) {
    auto &v = j["/params/0"_json_pointer];
    if (!v.is_string()) return;
    std::lock_guard<std::mutex> lock(lv_lock);
    if (running) on_response(v.template get<std::string>());
  });
  // al reiniciarse, Klipper olvida lo medido y sin guardar
  ws.register_method_callback("notify_klippy_disconnected", "InputShaperPanel", [this](json &) {
    std::lock_guard<std::mutex> lock(lv_lock);
    axes[0].unsaved = axes[1].unsaved = running = false;
    dirty = true;
  });
  lv_timer_create([](lv_timer_t *t) { ((InputShaperPanel *)t->user_data)->tick(); }, 500, this);
}

void InputShaperPanel::tick() {
  if (running && !ws.is_online()) running = false;   // la respuesta ya no va a llegar
  if (!dirty) return;
  dirty = false;
  if (page == NULL) return;
  if (shown < 0) show(); else show_axis(shown);
}

// ---------------------------------------------------------------- medir

void InputShaperPanel::on_response(const std::string &line) {
  char name[24], axis = 0, path[256];
  double hz = 0, vib = 0, smooth = 0;
  int accel = 0;
  const char *s = line.c_str();
  if (sscanf(s, "// Fitted shaper '%23[^']' frequency = %lf Hz (vibrations = %lf%%, smoothing ~= %lf", name, &hz, &vib, &smooth) >= 3) {
    reading.push_back({name, hz, vib, smooth, 0});
  } else if (sscanf(s, "// To avoid too much smoothing with '%23[^']', suggested max_accel <= %d", name, &accel) == 2) {
    for (Fit &f : reading) if (f.name == name) f.accel = accel;
  } else if (sscanf(s, "// Recommended shaper_type_%c = %23[^,], shaper_freq_%*c = %lf Hz", &axis, name, &hz) == 3) {
    Axis &a = axes[axis == 'y'];
    a = Axis();
    a.fits.swap(reading);
    a.best = name;
    a.unsaved = true;
    dirty = true;
  } else if (sscanf(s, "// Shaper calibration data written to %255s file", path) == 1 && KUtils::is_running_local()) {
    read_curve(axes[strstr(path, "calibration_data_y") != NULL], path);
    dirty = true;
  }
}

/* freq,psd_x,psd_y,psd_z,psd_xyz,...,mzv(54.0),...  Las columnas se buscan por nombre:
 * Klipper y Kalico no ponen las mismas. */
void InputShaperPanel::read_curve(Axis &a, const std::string &path) {
  std::ifstream in(path);
  std::string l, cell;
  int psd = -1, shaper = -1, n = 0;
  if (!std::getline(in, l)) { spdlog::warn("input shaper: cannot read {}", path); return; }
  for (std::istringstream h(l); std::getline(h, cell, ','); n++) {
    if (cell == "psd_xyz") psd = n;
    if (cell.rfind(a.best + "(", 0) == 0) shaper = n;
  }
  if (psd < 0 || shaper < 0) return;
  std::vector<double> hz, before, after;
  while (std::getline(in, l)) {
    std::vector<double> v;
    for (std::istringstream r(l); std::getline(r, cell, ',');) v.push_back(std::atof(cell.c_str()));
    if ((int)v.size() <= std::max(psd, shaper)) continue;
    hz.push_back(v[0]);
    before.push_back(v[psd]);
    after.push_back(v[psd] * v[shaper]);
  }
  if (before.size() < 2) return;
  const auto top = std::max_element(before.begin(), before.end());
  if (*top <= 0) return;
  a.from = hz.front();
  a.to = hz.back();
  a.peak = hz[top - before.begin()];
  for (size_t i = 0; i < before.size(); i++) {
    a.before.push_back(std::lround(before[i] / *top * 1000));
    a.after.push_back(std::lround(after[i] / *top * 1000));
  }
}

void InputShaperPanel::measure(const std::vector<int> &which) {
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  if (running) { KUtils::notify_toast("It is already measuring.", 2500); return; }
  std::string cmd = KUtils::is_homed() ? "" : "G28\n";
  for (int i : which) cmd += fmt::format("SHAPER_CALIBRATE AXIS={}\n", AXIS[i]);
  cmd.pop_back();
  reading.clear();
  running = true;
  ws.gcode_script(cmd, [this](json &j) {   // el error ya sale como aviso
    std::lock_guard<std::mutex> lock(lv_lock);
    running = false;
    if (!j.contains("error")) KUtils::notify_toast("Done. Tap Save to keep it.", 3500);
  });
}

void InputShaperPanel::ask_measure(int axis) {   // axis 2 = los dos
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  if (!klipper_config("resonance_tester").is_object()) {
    KUtils::notify_toast("No accelerometer set up.\nAdd [resonance_tester] to printer.cfg.", 4000);
    return;
  }
  std::string msg = axis == 2 ? "Measure X and Y?" : fmt::format("Measure {}?", AXIS[axis]);
  if (!two_sensors())
    msg += axis == 0 ? "\nPut the accelerometer on the toolhead." : "\nPut the accelerometer on what moves in Y: the bed, or the toolhead if the bed doesn't.";
  msg += "\nThe printer shakes for a few minutes. Keep the bed empty.";
  KUtils::confirm(msg, [this, axis]() { measure(axis == 2 ? std::vector<int>{0, 1} : std::vector<int>{axis}); });
}

void InputShaperPanel::save() {
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  if (running) { KUtils::notify_toast("Wait until it finishes measuring.", 2500); return; }
  if (!axes[0].unsaved && !axes[1].unsaved) { KUtils::notify_toast("Nothing new to save. Measure first.", 3000); return; }
  ws.gcode_script("SAVE_CONFIG");
  KUtils::notify_toast("Saving. Klipper will restart.", 4000);
}

/* SAVE_CONFIG solo guarda el recomendado: otro se puede probar hasta reiniciar */
void InputShaperPanel::try_shaper(int axis, const Fit &f) {
  if (!klipper_config("input_shaper").is_object()) {
    KUtils::notify_toast("To try it, add [input_shaper] to printer.cfg first.", 4000);
    return;
  }
  const std::string cmd = fmt::format("SET_INPUT_SHAPER SHAPER_TYPE_{0}={1} SHAPER_FREQ_{0}={2:.1f}", AXIS[axis], f.name, f.hz);
  KUtils::confirm(fmt::format("Use {} {:.1f} Hz in {} until Klipper restarts?\nSave only keeps the recommended one.",
                              upper(f.name), f.hz, AXIS[axis]), [this, cmd]() {
    if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
    ws.gcode_script(cmd, [this](json &j) {
      std::lock_guard<std::mutex> lock(lv_lock);
      if (!j.contains("error")) KUtils::notify_toast("In use until Klipper restarts.", 3000);
    });
  });
}

// ---------------------------------------------------------------- pantalla

static lv_obj_t *wrapped(lv_obj_t *parent, const std::string &txt, uint32_t color) {
  lv_obj_t *l = pui_label(parent, txt.c_str(), &lv_font_montserrat_12, color);
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  return l;
}

static int index_of(lv_event_t *e) { return (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e)); }

void InputShaperPanel::close() {
  if (page) lv_obj_del_async(page);   // se cierra desde un boton suyo
  page = NULL;
}

lv_obj_t *InputShaperPanel::new_page(const std::string &title, const char *help) {
  close();
  page = lv_obj_create(lv_scr_act());
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_radius(page, 0, 0);
  lv_obj_set_style_border_width(page, 0, 0);
  lv_obj_set_style_pad_all(page, 8, 0);
  lv_obj_set_style_pad_row(page, 8, 0);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  pui_title(page, title.c_str());
  wrapped(page, help, TC_TEXT2);
  lv_obj_t *mid = pui_list(page);
  if (ui::landscape()) {
    lv_obj_set_flex_flow(mid, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(mid, 8, 0);
  }
  return mid;
}

void InputShaperPanel::foreground() { show(); }

void InputShaperPanel::show() {
  shown = -1;
  lv_obj_t *mid = new_page(LV_SYMBOL_SETTINGS "  Input Shaper",
                           "Measures how each axis shakes, so walls come out without waves next to the corners.");
  for (int i = 0; i < 2; i++) {
    const Axis &a = axes[i];
    lv_obj_t *c = pui_card(mid, a.unsaved ? TC_ACCENT : TC_BORDER);
    lv_obj_set_flex_grow(c, 1);
    if (ui::landscape()) lv_obj_set_height(c, LV_PCT(100));
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    pui_label(c, fmt::format("{} axis", AXIS[i]).c_str(), &lv_font_montserrat_16, TC_TEXT2);

    const auto best = std::find_if(a.fits.begin(), a.fits.end(), [&](const Fit &f) { return f.name == a.best; });
    const std::string old = saved_shaper(i);
    const bool fresh = a.unsaved && best != a.fits.end();
    pui_label(c, fresh ? fmt::format("{}  {:.1f} Hz", upper(best->name), best->hz).c_str() : old.empty() ? "Not set" : old.c_str(),
              &lv_font_montserrat_18, fresh ? TC_ACCENT : TC_TITLE);
    wrapped(c, fresh ? "Not saved. Was " + (old.empty() ? "not set." : old) : old.empty() ? "Measure it to set it." : "Saved in the printer.",
            TC_TEXT2);

    lv_obj_t *row = pui_row(c);
    auto press = [&](const char *txt, bool main, lv_event_cb_t cb) {
      lv_obj_t *b = pui_btn(row, txt, main ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL, main ? lv_color_white() : lv_color_hex(TC_TITLE));
      lv_obj_set_user_data(b, (void *)(intptr_t)i);
      lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, this);
    };
    press("Measure", !a.unsaved, [](lv_event_t *e) { ((InputShaperPanel *)e->user_data)->ask_measure(index_of(e)); });
    if (!a.fits.empty())
      press("Graph", false, [](lv_event_t *e) { ((InputShaperPanel *)e->user_data)->show_axis(index_of(e)); });
  }

  lv_obj_t *foot = pui_row(page);
  lv_obj_t *b = pui_btn(foot, LV_SYMBOL_LEFT "  Back", TC_BACK_BG, lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(b, [](lv_event_t *e) { ((InputShaperPanel *)e->user_data)->close(); }, LV_EVENT_CLICKED, this);
  if (two_sensors()) {   // con uno solo hay que moverlo entre X e Y
    b = pui_btn(foot, "X and Y", TC_BTN_NEUTRAL, lv_color_hex(TC_TITLE));
    lv_obj_add_event_cb(b, [](lv_event_t *e) { ((InputShaperPanel *)e->user_data)->ask_measure(2); }, LV_EVENT_CLICKED, this);
  }
  if (axes[0].unsaved || axes[1].unsaved) {
    b = pui_btn(foot, "Save", TC_BTN_PRIMARY, lv_color_white());
    lv_obj_add_event_cb(b, [](lv_event_t *e) { ((InputShaperPanel *)e->user_data)->save(); }, LV_EVENT_CLICKED, this);
  }
}

void InputShaperPanel::show_axis(int axis) {
  shown = axis;
  const Axis &a = axes[axis];
  const bool land = ui::landscape();
  lv_obj_t *mid = new_page(fmt::format("{} axis", AXIS[axis]),
                           "Less vibration: cleaner walls. More acceleration: sharper corners and faster. Tap one to try it.");

  lv_obj_t *box = pui_card(mid);
  if (land) { lv_obj_set_height(box, LV_PCT(100)); lv_obj_set_flex_grow(box, 1); }
  if (a.before.empty()) {
    wrapped(box, "The graph only shows when GuppyV runs on the printer's own computer.", TC_TEXT2);
  } else {
    lv_obj_t *key = pui_row(box);
    pui_label(key, "Measured", &lv_font_montserrat_12, TC_ORANGE);
    pui_label(key, ("With " + upper(a.best)).c_str(), &lv_font_montserrat_12, TC_OK);
    lv_obj_t *ch = lv_chart_create(box);
    lv_obj_set_width(ch, LV_PCT(100));
    if (land) lv_obj_set_flex_grow(ch, 1); else lv_obj_set_height(ch, 110);
    lv_obj_set_style_bg_opa(ch, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ch, 0, 0);
    lv_obj_set_style_pad_all(ch, 0, 0);
    lv_obj_set_style_line_color(ch, lv_color_hex(TC_LINE), 0);
    lv_obj_set_style_size(ch, 0, LV_PART_INDICATOR);
    lv_obj_clear_flag(ch, LV_OBJ_FLAG_CLICKABLE);
    lv_chart_set_div_line_count(ch, 3, 5);
    lv_chart_set_range(ch, LV_CHART_AXIS_PRIMARY_Y, 0, 1050);
    lv_chart_set_point_count(ch, a.before.size());
    lv_chart_series_t *s1 = lv_chart_add_series(ch, lv_color_hex(TC_ORANGE), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_series_t *s2 = lv_chart_add_series(ch, lv_color_hex(TC_OK), LV_CHART_AXIS_PRIMARY_Y);
    for (size_t i = 0; i < a.before.size(); i++) {
      lv_chart_set_value_by_id(ch, s1, i, a.before[i]);
      lv_chart_set_value_by_id(ch, s2, i, a.after[i]);
    }
    lv_obj_t *hz = pui_row(box);
    pui_label(hz, fmt::format("{:.0f}", a.from).c_str(), &lv_font_montserrat_12, TC_TEXT2);
    pui_label(hz, fmt::format("Peak at {:.0f} Hz", a.peak).c_str(), &lv_font_montserrat_12, TC_TITLE);
    pui_label(hz, fmt::format("{:.0f} Hz", a.to).c_str(), &lv_font_montserrat_12, TC_TEXT2);
  }

  lv_obj_t *list = pui_list(mid);
  if (land) lv_obj_set_height(list, LV_PCT(100));
  lv_obj_set_style_pad_row(list, 6, 0);
  for (size_t i = 0; i < a.fits.size(); i++) {
    const Fit &f = a.fits[i];
    const bool best = f.name == a.best;
    lv_obj_t *c = pui_card(list, best ? TC_OK : TC_BORDER);
    lv_obj_set_style_pad_all(c, 6, 0);
    lv_obj_set_style_pad_row(c, 0, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_t *r = pui_row(c);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_CLICKABLE);
    pui_label(r, upper(f.name).c_str(), &lv_font_montserrat_14, TC_TITLE);
    pui_label(r, fmt::format("{:.1f} Hz", f.hz).c_str(), &lv_font_montserrat_14, best ? TC_OK : TC_TITLE);
    std::string sub = fmt::format("{:.1f}% vibration", f.vib);
    if (f.accel > 0) sub += fmt::format(", max accel {}", f.accel);
    pui_label(c, sub.c_str(), &lv_font_montserrat_12, TC_TEXT2);
    lv_obj_set_user_data(c, (void *)(intptr_t)i);
    lv_obj_add_event_cb(c, [](lv_event_t *e) {
      auto *self = (InputShaperPanel *)e->user_data;
      const auto &fits = self->axes[self->shown].fits;
      const size_t n = index_of(e);
      if (n < fits.size()) self->try_shaper(self->shown, fits[n]);
    }, LV_EVENT_CLICKED, this);
  }

  lv_obj_t *b = pui_btn(pui_row(page), LV_SYMBOL_LEFT "  Back", TC_BACK_BG, lv_color_hex(TC_TITLE));
  lv_obj_add_event_cb(b, [](lv_event_t *e) { ((InputShaperPanel *)e->user_data)->show(); }, LV_EVENT_CLICKED, this);
}
