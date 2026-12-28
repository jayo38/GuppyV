#include "extruder_panel.h"
#include "hotends.h"
#include "theme_colors.h"
#include "state.h"
#include "config.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

// How close (in C) the hotend must be to the target before we fire a pending
// extrude/retract. Klipper still enforces its own min_extrude_temp.
static const int HEAT_TOLERANCE = 5;
// Max time to wait for the hotend to reach the requested temperature before
// giving up and clearing the pending action.
static const uint32_t HEAT_TIMEOUT_MS = 5 * 60 * 1000;
// Safety cap on how long we keep buttons locked while waiting for a gcode
// response. Long enough for a 50mm slow load; trips only if the ws dies.
static const uint32_t ACTION_TIMEOUT_MS = 5 * 60 * 1000;

// Load y Unload van a trozos, uno por respuesta de Klipper, para poder pararlos.
// Load: acerca el filamento deprisa y purga despacio los ultimos LOAD_PURGE.
// Unload: empuja un poco para dar forma a la punta y lo saca.
static const int LOAD_DEF = 150, LOAD_MIN = 20, LOAD_MAX = 1000, LOAD_PURGE = 50;

// Por debajo de esto se pregunta antes de mover, aunque Klipper lo permita
static const int COLD_WARN = 170;
static const int COOL_DONE = 50;          // por debajo ya no se avisa de que se enfria
static const uint32_t NO_TEMP = std::numeric_limits<uint32_t>::max();

static int klipper_num(const char *path, double def) {
  auto v = State::get_instance()->get_data(json::json_pointer(std::string("/printer_state/configfile/settings/extruder/") + path));
  return (int)std::ceil(v.is_number() ? v.template get<double>() : def);
}

static int safe_temp(int t) {
  return std::max(klipper_num("min_extrude_temp", COLD_WARN), std::min(t, klipper_num("max_temp", 300) - 5));
}

static int other_temp() {
  auto v = Config::get_instance()->get_json("/default_extruder_temp");
  return safe_temp(v.is_number() ? v.template get<int>() : 240);
}

int ExtruderPanel::load_mm() {
  auto v = Config::get_instance()->get_json("/load_length");
  return v.is_number() ? std::max(LOAD_MIN, std::min(v.template get<int>(), LOAD_MAX)) : LOAD_DEF;
}

int ExtruderPanel::load_temp() {
  auto v = Config::get_instance()->get_json("/load_temp");
  const int t = v.is_number() ? v.template get<int>() : 0;
  return t > 0 ? safe_temp(t) : 0;
}

static int material_temp(std::string m) {
  std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return std::toupper(c); });
  auto has = [&m](const char *s) { return m.find(s) != std::string::npos; };
  int t = has("PLA") ? 220 : has("PET") ? 240 : has("ABS") || has("ASA") ? 250 : has("TPU") || has("TPE") ? 230
    : has("NYLON") || m.rfind("PA", 0) == 0 ? 260 : m.rfind("PC", 0) == 0 ? 270 : 0;
  return t ? safe_temp(t) : other_temp();
}

// el avance de la impresion en pausa (M82/M83, F) queda como estaba
static std::string move_gcode(const std::string &mm, int feed) {
  // en trozos: Klipper rechaza de serie mas de 50 mm seguidos (max_extrude_only_distance)
  std::string g = "SAVE_GCODE_STATE NAME=guppy_e\nM83\n";
  const int total = std::atoi(mm.c_str());
  for (int left = std::abs(total); left > 0; left -= 40)
    g += fmt::format("G1 E{}{} F{}\n", total < 0 ? "-" : "", std::min(left, 40), feed);
  return g + "RESTORE_GCODE_STATE NAME=guppy_e";
}

static void toast_error(json &j) {
  auto m = j["/error/message"_json_pointer];
  std::string s = m.is_string() ? m.template get<std::string>() : "Klipper refused the move";
  s = s.substr(0, s.find('\n')).substr(0, 110);
  KUtils::notify_toast(s, 4000);
}

LV_IMG_DECLARE(back);
LV_IMG_DECLARE(spoolman_img);
LV_IMG_DECLARE(extrude_img);
LV_IMG_DECLARE(retract_img);
LV_IMG_DECLARE(unload_filament_img);
LV_IMG_DECLARE(load_filament_img);
LV_IMG_DECLARE(extruder);
LV_IMG_DECLARE(cooldown_img);

ExtruderPanel::ExtruderPanel(KWebSocketClient &websocket_client,
  std::mutex &lock,
  Numpad &numpad,
  SpoolmanPanel &sm)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , panel_cont(lv_obj_create(lv_scr_act()))
  , spoolman_panel(sm)
  , extruder_temp(ws, panel_cont, &extruder, 150,
    "Extruder", lv_palette_main(LV_PALETTE_RED), false, true, numpad, "extruder", NULL, NULL)
  , temp_selector(panel_cont, "Hotend target (°C)",
    {"180", "200", "220", "240", "260", "280", ""}, NO_TEMP, &ExtruderPanel::_handle_callback, this)
  , length_selector(panel_cont, "Extrude / Retract length (mm)",
    {"5", "10", "20", "40", "80", "120", ""}, 1, &ExtruderPanel::_handle_callback, this)
  , speed_selector(panel_cont, "Extrude / Retract speed (mm/s)",
    {"1", "2", "5", "10", "25", "50", ""}, 2, &ExtruderPanel::_handle_callback, this)
  , rightside_btns_cont(lv_obj_create(panel_cont))
  , leftside_btns_cont(lv_obj_create(panel_cont))
  , load_btn(leftside_btns_cont, &load_filament_img, "Load", &ExtruderPanel::_handle_callback, this)
  , unload_btn(leftside_btns_cont, &unload_filament_img, "Unload", &ExtruderPanel::_handle_callback, this)
  , cooldown_btn(leftside_btns_cont, &cooldown_img, "Cooldown", &ExtruderPanel::_handle_callback, this)
  , spoolman_btn(rightside_btns_cont, &spoolman_img, "Spoolman", &ExtruderPanel::_handle_callback, this)
  , extrude_btn(rightside_btns_cont, &extrude_img, "Extrude", &ExtruderPanel::_handle_callback, this)
  , retract_btn(rightside_btns_cont, &retract_img, "Retract", &ExtruderPanel::_handle_callback, this)
  , back_btn(rightside_btns_cont, &back, "Back", &ExtruderPanel::_handle_callback, this)
  , sensor_row(ws, lock, panel_cont, [this](bool on) { layout_sensor_row(on); })
  , cooldown_macro("SET_HEATER_TEMPERATURE HEATER=extruder TARGET=0")
{
  Config *conf = Config::get_instance();
  auto df = conf->get_json("/default_printer");
  if (!df.empty()) {
    auto v = conf->get_json(conf->df() + "default_macros/cooldown");
    if (!v.is_null()) {
      cooldown_macro = v.template get<std::string>();
    }
  }

  lv_obj_move_background(panel_cont);
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(panel_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_all(panel_cont, 0, 0);

  lv_obj_set_size(rightside_btns_cont, LV_PCT(20), LV_PCT(100));
  lv_obj_set_flex_flow(rightside_btns_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(rightside_btns_cont, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(rightside_btns_cont, LV_OBJ_FLAG_SCROLLABLE);
  /* Zero padding so the inner buttons (LV_PCT(100)) actually fill the column. */
  lv_obj_set_style_pad_all(rightside_btns_cont, 0, 0);

  lv_obj_set_size(leftside_btns_cont, LV_PCT(20), LV_PCT(100));
  // lv_obj_set_style_pad_row(leftside_btns_cont, 15, 0);
  lv_obj_set_flex_flow(leftside_btns_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(leftside_btns_cont, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(leftside_btns_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(leftside_btns_cont, 0, 0);

  lv_obj_set_flex_grow(load_btn.get_container(), 1);
  lv_obj_set_flex_grow(unload_btn.get_container(), 1);
  lv_obj_set_flex_grow(cooldown_btn.get_container(), 1);
  lv_obj_set_flex_grow(spoolman_btn.get_container(), 1);
  lv_obj_set_flex_grow(extrude_btn.get_container(), 1);
  lv_obj_set_flex_grow(retract_btn.get_container(), 1);
  lv_obj_set_flex_grow(back_btn.get_container(), 1);

  /* Stretch each button to fill its flex column. ButtonContainer's default
   * 110*width_scale (~66 px on 480-wide) is too narrow for 7-8 char labels
   * like "Spoolman" / "Cooldown" / "Extrude" - they truncate or wrap. */
  lv_obj_t *btns[] = {
    load_btn.get_container(), unload_btn.get_container(), cooldown_btn.get_container(),
    spoolman_btn.get_container(), extrude_btn.get_container(),
    retract_btn.get_container(), back_btn.get_container()
  };
  for (auto *b : btns) {
    lv_obj_set_width(b, lv_pct(100));
  }
  /* Note: ButtonContainer applies the small-screen m10 font globally. */

  spoolman_btn.disable();

  static lv_coord_t grid_main_row_dsc[] = {LV_GRID_FR(3), LV_GRID_FR(6), LV_GRID_FR(6), LV_GRID_FR(6),
    LV_GRID_TEMPLATE_LAST};
  /* FR(2)/FR(8)/FR(2): side cols ~80 px (still room for 8-char labels with
   * pad_all=0 on the side containers) and middle ~320 px so each of the 7
   * selector pills gets ~45 px - a usable touch target on the KE display. */
  static lv_coord_t grid_main_col_dsc[] = {LV_GRID_FR(2), LV_GRID_FR(8), LV_GRID_FR(2), LV_GRID_TEMPLATE_LAST};

  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_set_grid_dsc_array(panel_cont, grid_main_col_dsc, grid_main_row_dsc);
  lv_obj_add_flag(extruder_temp.get_sensor(), LV_OBJ_FLAG_FLOATING);
  lv_obj_align(extruder_temp.get_sensor(), LV_ALIGN_TOP_LEFT, 20, 0);

  // lv_obj_set_size(extruder_temp.get_sensor(), 350, 60);
  // col 0
  // lv_obj_set_grid_cell(spoolman_btn.get_container(), LV_GRID_ALIGN_CENTER, 0, 1, LV_GRID_ALIGN_START, 0, 2);
  // lv_obj_set_grid_cell(load_btn.get_container(), LV_GRID_ALIGN_CENTER, 0, 1, LV_GRID_ALIGN_END, 0, 2);
  // lv_obj_set_grid_cell(unload_btn.get_container(), LV_GRID_ALIGN_CENTER, 0, 1, LV_GRID_ALIGN_START, 2, 2);
  // lv_obj_set_grid_cell(cooldown_btn.get_container(), LV_GRID_ALIGN_END, 0, 1, LV_GRID_ALIGN_END, 2, 2);

  lv_obj_set_grid_cell(leftside_btns_cont, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 3);

  // col 1
  // lv_obj_set_grid_cell(extruder_temp.get_sensor(), LV_GRID_ALIGN_CENTER, 0, 2, LV_GRID_ALIGN_CENTER, 0, 1);
  lv_obj_set_grid_cell(speed_selector.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(length_selector.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  lv_obj_set_grid_cell(temp_selector.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 3, 1);

  // col 2
  // lv_obj_set_grid_cell(spoolman_btn.get_container(), LV_GRID_ALIGN_CENTER, 2, 1, LV_GRID_ALIGN_START, 0, 2);
  // lv_obj_set_grid_cell(retract_btn.get_container(), LV_GRID_ALIGN_CENTER, 2, 1, LV_GRID_ALIGN_END, 0, 2);
  // lv_obj_set_grid_cell(extrude_btn.get_container(), LV_GRID_ALIGN_CENTER, 2, 1, LV_GRID_ALIGN_START, 2, 2);
  // lv_obj_set_grid_cell(back_btn.get_container(), LV_GRID_ALIGN_END, 2, 1, LV_GRID_ALIGN_END, 2, 2);

  lv_obj_set_grid_cell(rightside_btns_cont, LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 0, 4);
  // lv_obj_set_grid_cell(retract_btn.get_container(), LV_GRID_ALIGN_CENTER, 2, 1, LV_GRID_ALIGN_END, 0, 2);
  // lv_obj_set_grid_cell(extrude_btn.get_container(), LV_GRID_ALIGN_CENTER, 2, 1, LV_GRID_ALIGN_START, 2, 2);
  // lv_obj_set_grid_cell(back_btn.get_container(), LV_GRID_ALIGN_END, 2, 1, LV_GRID_ALIGN_END, 2, 2);


  if (ui::modern()) {
    /* Vertical: temperatura arriba, 3 selectores a lo ancho y dos filas de
     * botones abajo (Load/Unload/Cooldown y Extrude/Retract/Back). */
    lv_obj_set_style_pad_all(panel_cont, 10, 0);
    lv_obj_set_style_pad_row(panel_cont, 8, 0);
    lv_obj_clear_flag(extruder_temp.get_sensor(), LV_OBJ_FLAG_FLOATING);
    lv_obj_set_style_bg_color(extruder_temp.get_sensor(), lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_bg_opa(extruder_temp.get_sensor(), LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(extruder_temp.get_sensor(), 1, 0);
    lv_obj_set_style_border_color(extruder_temp.get_sensor(), lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_radius(extruder_temp.get_sensor(), 12, 0);
    lv_obj_set_style_pad_hor(extruder_temp.get_sensor(), 8, 0);
    lv_obj_set_grid_cell(extruder_temp.get_sensor(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    temp_selector.set_accent(lv_color_hex(TC_ORANGE));
    speed_selector.set_accent(lv_color_hex(TC_ACCENT));
    length_selector.set_accent(lv_color_hex(TC_PURPLE));
    lv_obj_set_flex_flow(leftside_btns_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_flow(rightside_btns_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(leftside_btns_cont, 8, 0);
    lv_obj_set_style_pad_column(rightside_btns_cont, 8, 0);
    lv_obj_add_flag(spoolman_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    for (auto *b : btns) {
      lv_obj_set_width(b, 10);
      lv_obj_set_height(b, lv_pct(100));
    }
    load_btn.set_accent(lv_color_hex(TC_OK));
    unload_btn.set_accent(lv_color_hex(TC_WARN));
    cooldown_btn.set_accent(lv_color_hex(TC_CYAN));
    extrude_btn.set_accent(lv_color_hex(TC_ACCENT));
    retract_btn.set_accent(lv_color_hex(TC_PURPLE));
    if (ui::landscape()) {
      /* Horizontal: los tres ajustes, grandes, a la izquierda; temperatura y botones a la derecha */
      static lv_coord_t l_row[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
      static lv_coord_t l_col[] = {0, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
      l_col[0] = (ui::width() - 34) * 43 / 100;   // algo menos que los botones de accion
      lv_obj_set_grid_dsc_array(panel_cont, l_col, l_row);
      lv_obj_set_style_pad_column(panel_cont, 14, 0);
      lv_obj_set_style_pad_row(panel_cont, 12, 0);
      Selector *sel[] = {&temp_selector, &length_selector, &speed_selector};
      for (int i = 0; i < 3; i++) {
        sel[i]->make_tiles(3, &lv_font_montserrat_14);
        lv_obj_set_grid_cell(sel[i]->get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, i, 1);
      }
      lv_label_set_text(length_selector.get_label(), "Length (mm)");   // en una linea
      lv_label_set_text(speed_selector.get_label(), "Speed (mm/s)");
      lv_obj_t *right = lv_obj_create(panel_cont);
      lv_obj_remove_style_all(right);
      lv_obj_clear_flag(right, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_set_grid_cell(right, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 3);
      right_col = right;
      lv_obj_set_parent(sensor_row.get_container(), right);
      lv_obj_set_style_pad_gap(right, 8, 0);
      lv_obj_set_parent(extruder_temp.get_sensor(), right);
      lv_obj_set_grid_cell(extruder_temp.get_sensor(), LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 0, 1);
      ButtonContainer *act[] = {&extrude_btn, &retract_btn, &load_btn, &unload_btn, &cooldown_btn, &back_btn};
      for (int i = 0; i < 6; i++) {
        lv_obj_set_parent(act[i]->get_container(), right);
        lv_obj_set_flex_grow(act[i]->get_container(), 0);
        if (i < 4) {   // las acciones mandan: tenidas de su color
          const lv_color_t c = lv_obj_get_style_img_recolor(act[i]->get_button(), 0);
          lv_obj_set_style_bg_color(act[i]->get_container(), lv_color_mix(c, lv_color_hex(TC_CARD), 46), 0);
          lv_obj_set_style_border_color(act[i]->get_container(), lv_color_mix(c, lv_color_hex(TC_BORDER), 135), 0);
        }
      }
      lv_obj_add_flag(leftside_btns_cont, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(rightside_btns_cont, LV_OBJ_FLAG_HIDDEN);
    }
    layout_sensor_row(false);
  }

  load_gear = lv_btn_create(load_btn.get_container());
  lv_obj_add_flag(load_gear, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(load_gear, 30, 30);
  lv_obj_set_ext_click_area(load_gear, 6);
  lv_obj_align(load_gear, LV_ALIGN_TOP_RIGHT, 4, -4);
  lv_obj_set_style_shadow_width(load_gear, 0, 0);
  lv_obj_set_style_radius(load_gear, 9, 0);
  lv_obj_set_style_bg_opa(load_gear, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_color(load_gear, lv_color_hex(TC_BTN_NEUTRAL), 0);
  lv_obj_set_style_bg_opa(load_gear, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_t *gear = lv_label_create(load_gear);
  lv_label_set_text(gear, LV_SYMBOL_SETTINGS);
  lv_obj_set_style_text_font(gear, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(gear, lv_color_hex(TC_TEXT2), 0);
  lv_obj_center(gear);
  lv_obj_add_event_cb(load_gear, [](lv_event_t *e) {
    auto *self = (ExtruderPanel *)lv_event_get_user_data(e);
    if (!self->load_active && !self->pending) self->show_load_settings();
  }, LV_EVENT_CLICKED, this);

  if (ui::landscape()) {
    // Horizontal: el circulo y una palabra dentro de la tarjeta de temperatura, junto al icono
    busy_card = lv_obj_create(extruder_temp.get_sensor());
    lv_obj_remove_style_all(busy_card);
    lv_obj_add_flag(busy_card, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(busy_card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(busy_card, 110, 28);
    lv_obj_align(busy_card, LV_ALIGN_LEFT_MID, 38, -2);
    busy_spinner = lv_spinner_create(busy_card, 1000, 60);
    const lv_coord_t spin = ui::width() < 600 ? 16 : 24;   // que "Retracting" quepa en 480x320
    lv_obj_set_size(busy_spinner, spin, spin);
    lv_obj_align(busy_spinner, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_arc_width(busy_spinner, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_width(busy_spinner, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(busy_spinner, lv_color_hex(TC_ORANGE), LV_PART_INDICATOR);
    busy_label = lv_label_create(busy_card);
    lv_obj_set_style_text_font(busy_label, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(busy_label, lv_color_hex(TC_TEXT2), 0);
    lv_obj_align(busy_label, LV_ALIGN_LEFT_MID, spin == 24 ? 31 : 20, 0);
  } else {
  // Vertical: una tarjeta opaca sobre los ajustes (bloqueados mientras
  // tanto), con el circulo arriba y el texto debajo. No tapa Cooldown, que cancela.
  busy_card = lv_obj_create(panel_cont);
  lv_obj_add_flag(busy_card, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
  KUtils::style_dialog_box(busy_card);
  lv_obj_clear_flag(busy_card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(busy_card, 14, 0);
  lv_obj_set_style_pad_row(busy_card, 14, 0);
  lv_obj_set_flex_flow(busy_card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(busy_card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_size(busy_card, 230, 172);
  lv_obj_align(busy_card, LV_ALIGN_TOP_MID, 0, 56);

  busy_spinner = lv_spinner_create(busy_card, 1000, 60);
  lv_obj_set_size(busy_spinner, 72, 72);
  lv_obj_set_style_arc_width(busy_spinner, 9, LV_PART_MAIN);
  lv_obj_set_style_arc_width(busy_spinner, 9, LV_PART_INDICATOR);

  busy_label = lv_label_create(busy_card);
  lv_label_set_long_mode(busy_label, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(busy_label, LV_PCT(100));
  lv_obj_set_style_text_align(busy_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(busy_label, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(busy_label, lv_color_hex(TC_WHITE), 0);
  }

  hotend_btn = lv_btn_create(extruder_temp.get_sensor());
  lv_obj_add_flag(hotend_btn, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_ext_click_area(hotend_btn, 10);
  lv_obj_set_style_shadow_width(hotend_btn, 0, 0);
  lv_obj_set_style_radius(hotend_btn, 9, 0);
  lv_obj_set_style_border_color(hotend_btn, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_bg_color(hotend_btn, lv_color_hex(TC_BTN_NEUTRAL), 0);
  lv_obj_set_style_pad_ver(hotend_btn, 0, 0);
  lv_obj_set_style_pad_column(hotend_btn, 4, 0);
  lv_obj_set_flex_flow(hotend_btn, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(hotend_btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  hotend_name = lv_label_create(hotend_btn);
  lv_label_set_long_mode(hotend_name, LV_LABEL_LONG_DOT);
  lv_obj_set_width(hotend_name, 10);
  lv_obj_set_flex_grow(hotend_name, 1);
  lv_obj_set_style_text_font(hotend_name, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(hotend_name, lv_color_hex(TC_TITLE), 0);
  lv_obj_t *arrow = lv_label_create(hotend_btn);
  lv_label_set_text(arrow, LV_SYMBOL_DOWN);
  lv_obj_set_style_text_font(arrow, &lv_font_montserrat_10, 0);
  lv_obj_set_style_text_color(arrow, lv_color_hex(TC_TEXT2), 0);
  lv_obj_add_event_cb(hotend_btn, [](lv_event_t *) { Hotends::open(); }, LV_EVENT_CLICKED, NULL);
  Hotends::setup(ws, lock, [this]() { layout_hotend(); });

  ws.register_notify_update(this);

}

ExtruderPanel::~ExtruderPanel() {
  cancel_safety_timer();
  if (panel_cont != NULL) {
    lv_obj_del(panel_cont);
    panel_cont = NULL;
  }
  close_filament_dialog();
  close_load_settings();
}

/* "Hotend" en pequeno y debajo el desplegable, lejos de la temperatura. En tarjetas
 * estrechas (Kobra, 480x320) letra algo menor para que quepa "Grande 0.6" */
void ExtruderPanel::layout_hotend() {
  const bool on = Hotends::supported();
  const bool busy = ui::landscape() && busy_card != NULL && !lv_obj_has_flag(busy_card, LV_OBJ_FLAG_HIDDEN);
  const bool land = ui::landscape();
  const bool wide = land && ui::width() >= 600;
  const lv_font_t *f = wide ? &lv_font_montserrat_16 : &lv_font_montserrat_14;
  const lv_coord_t room = ui::px(wide ? 118 : 80);
  lv_obj_t *word = extruder_temp.get_label();
  extruder_temp.show_name(!busy);   // el aviso ocupa el sitio del nombre
  if (!on || busy) lv_obj_add_flag(hotend_btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(hotend_btn, LV_OBJ_FLAG_HIDDEN);
  if (!on) return;

  lv_label_set_text(word, "Hotend");
  const std::string n = Hotends::label(Hotends::current());
  lv_point_t sz;
  lv_txt_get_size(&sz, n.c_str(), f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  if (sz.x > room) f = wide ? &lv_font_montserrat_14 : &lv_font_montserrat_12;   // nombre largo
  lv_obj_set_style_text_font(hotend_name, f, 0);
  lv_obj_set_height(hotend_name, wide ? 20 : 17);
  lv_label_set_text(hotend_name, n.c_str());
  lv_obj_set_style_text_font(word, wide ? &lv_font_montserrat_12 : &lv_font_montserrat_10, 0);
  lv_obj_align(word, LV_ALIGN_LEFT_MID, wide ? 38 : 31, land ? -18 : -15);
  lv_obj_set_size(hotend_btn, wide ? 150 : 102, land ? 27 : 22);
  lv_obj_set_style_pad_hor(hotend_btn, wide ? 8 : 5, 0);
  lv_obj_set_style_pad_column(hotend_btn, wide ? 4 : 2, 0);
  lv_obj_set_style_border_width(hotend_btn, 1, 0);
  lv_obj_align(hotend_btn, LV_ALIGN_LEFT_MID, wide ? 36 : 29, land ? 3 : 2);
  if (!wide) {   // la temperatura, algo menor y mas a la derecha
    lv_obj_set_style_text_font(extruder_temp.get_value(), &lv_font_montserrat_18, 0);
    lv_obj_align(extruder_temp.get_value(), LV_ALIGN_RIGHT_MID, -56, -2);
    lv_obj_align(extruder_temp.get_divider(), LV_ALIGN_RIGHT_MID, -49, -2);
  }
}

/* La fila de sensores va bajo la temperatura; sin sensores no ocupa nada */
void ExtruderPanel::layout_sensor_row(bool on) {
  const int o = on ? 1 : 0;
  if (right_col != NULL) {
    static lv_coord_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t rows[] = {54, LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t rows_s[] = {54, 34, LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(right_col, cols, on ? rows_s : rows);
    lv_obj_set_grid_cell(sensor_row.get_container(), LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, o, 1);
    ButtonContainer *act[] = {&extrude_btn, &retract_btn, &load_btn, &unload_btn, &cooldown_btn, &back_btn};
    for (int i = 0; i < 6; i++)
      lv_obj_set_grid_cell(act[i]->get_container(), LV_GRID_ALIGN_STRETCH, i % 2, 1, LV_GRID_ALIGN_STRETCH, 1 + o + i / 2, 1);
    return;
  }
  static lv_coord_t col[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t rows[] = {42, 54, 54, 54, LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t rows_s[] = {42, 34, 54, 54, 54, LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(panel_cont, col, on ? rows_s : rows);
  lv_obj_t *items[] = {temp_selector.get_container(), speed_selector.get_container(), length_selector.get_container(),
                       leftside_btns_cont, rightside_btns_cont};
  lv_obj_set_grid_cell(sensor_row.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, o, 1);
  for (int i = 0; i < 5; i++)
    lv_obj_set_grid_cell(items[i], LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1 + o + i, 1);
}

/* Klipper solo avisa de la meta cuando cambia: puede venir de antes de arrancar */
void ExtruderPanel::sync_temps() {
  auto t = State::get_instance()->get_data("/printer_state/extruder/temperature"_json_pointer);
  auto g = State::get_instance()->get_data("/printer_state/extruder/target"_json_pointer);
  if (t.is_number()) extruder_temp.update_value(current_temp = t.template get<int>());
  if (g.is_number()) extruder_temp.update_target(current_target = g.template get<int>());
  mark_target();
}

void ExtruderPanel::foreground() {
  sync_temps();
  lv_obj_move_foreground(panel_cont);
}

void ExtruderPanel::enable_spoolman() {
  spoolman_btn.enable();
  spoolman_enabled = true;
}

/* Que filamento se carga o descarga: de ahi sale la temperatura */
void ExtruderPanel::show_filament_dialog(bool load) {
  close_filament_dialog();
  fil_load = load;
  fil_temps.clear();
  const bool land = ui::landscape();

  fil_cont = lv_obj_create(lv_scr_act());
  KUtils::style_dialog_overlay(fil_cont);
  lv_obj_t *box = lv_obj_create(fil_cont);
  KUtils::style_dialog_box(box);
  lv_obj_set_style_radius(box, 16, 0);
  const lv_coord_t bw = std::min<lv_coord_t>(land ? 400 : 256, ui::width() - 16);
  lv_obj_set_size(box, bw, LV_SIZE_CONTENT);
  lv_obj_center(box);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_gap(box, 8, 0);

  lv_obj_t *title = lv_label_create(box);
  lv_label_set_text(title, load ? "Load filament" : "Unload filament");
  lv_obj_set_width(title, LV_PCT(100));
  lv_obj_set_height(title, 28);
  lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(TC_TITLE), 0);

  auto add = [&](lv_coord_t w, lv_coord_t h, int temp) {
    lv_obj_t *b = lv_btn_create(box);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 4, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(TC_BORDER), 0);
    lv_obj_add_event_cb(b, &ExtruderPanel::_handle_filament_btns, LV_EVENT_CLICKED, this);
    fil_temps[b] = temp;
    return b;
  };
  auto text = [](lv_obj_t *b, const std::string &s, const lv_font_t *f, uint32_t c) {
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, s.c_str());
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    return l;
  };

  json spool = spoolman_enabled ? spoolman_panel.get_active_spool() : json();
  if (!spool.is_null()) {
    auto str = [&spool](const char *k) {
      auto &v = spool[json::json_pointer(k)];
      return v.is_string() ? v.template get<std::string>() : std::string();
    };
    const std::string mat = str("/filament/material");
    auto st = spool["/filament/settings_extruder_temp"_json_pointer];
    const int temp = st.is_number() && st.template get<double>() > 0 ? safe_temp(st.template get<double>()) : material_temp(mat);
    lv_obj_t *b = add(LV_PCT(100), 50, temp);
    lv_obj_set_style_bg_color(b, lv_color_hex(TC_BTN_PRIMARY2), 0);
    lv_obj_t *dot = lv_obj_create(b);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dot, 26, 26);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dot, 1, 0);
    lv_obj_set_style_border_color(dot, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(strtoul(str("/filament/color_hex").substr(0, 6).c_str(), NULL, 16)), 0);
    lv_obj_align(dot, LV_ALIGN_LEFT_MID, 6, 0);
    const std::string vendor = str("/filament/vendor/name"), name = str("/filament/name");
    lv_obj_t *n = text(b, vendor.empty() ? name : vendor + " - " + name, &lv_font_montserrat_14, TC_WHITE);
    lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
    lv_obj_set_size(n, land ? 320 : 176, 17);
    lv_obj_align(n, LV_ALIGN_TOP_LEFT, 42, 2);
    std::string d = mat.empty() ? "" : mat + ", ";
    auto left = spool["/remaining_weight"_json_pointer];
    if (left.is_number()) d += fmt::format("{:.0f} g, ", left.template get<double>());
    lv_obj_align(text(b, d + fmt::format("{} °C", temp), &lv_font_montserrat_12, TC_WHITE), LV_ALIGN_BOTTOM_LEFT, 42, -2);
  }

  const lv_coord_t w = land ? (bw - 28 - 16) / 3 : (bw - 28 - 8) / 2;   // sin relleno, borde ni huecos
  auto material = [&](const char *name, int temp) {
    lv_obj_t *b = add(w, 46, temp);
    lv_obj_align(text(b, name, &lv_font_montserrat_14, TC_TITLE), LV_ALIGN_TOP_MID, 0, 1);
    lv_obj_align(text(b, fmt::format("{} °C", temp), &lv_font_montserrat_12, TC_TEXT2), LV_ALIGN_BOTTOM_MID, 0, -1);
  };
  for (const char *m : {"PLA", "PETG", "ABS / ASA", "TPU"}) material(m, material_temp(m));
  material("Other", other_temp());
  if (spoolman_enabled) lv_obj_center(text(add(w, 46, 0), "Spools...", &lv_font_montserrat_14, TC_ACCENT));

  lv_obj_t *x = add(36, 36, -1);
  lv_obj_add_flag(x, LV_OBJ_FLAG_FLOATING);
  lv_obj_align(x, LV_ALIGN_TOP_RIGHT, 4, -4);
  lv_obj_set_ext_click_area(x, 8);
  lv_obj_set_style_bg_opa(x, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_opa(x, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_style_border_width(x, 0, 0);
  lv_obj_center(text(x, LV_SYMBOL_CLOSE, &lv_font_montserrat_16, TC_TEXT2));
}

void ExtruderPanel::close_filament_dialog() {
  if (fil_cont == NULL) return;
  lv_obj_del_async(fil_cont);   // puede venir de uno de sus botones
  lv_obj_add_flag(fil_cont, LV_OBJ_FLAG_HIDDEN);
  fil_cont = NULL;
}

/* Engranaje de Load: cuantos mm mete y a que temperatura. Se guarda al cerrar */
void ExtruderPanel::show_load_settings() {
  if (cfg_cont != NULL) return;
  const bool land = ui::landscape();
  cfg_cont = lv_obj_create(lv_scr_act());
  KUtils::style_dialog_overlay(cfg_cont);
  lv_obj_t *box = lv_obj_create(cfg_cont);
  KUtils::style_dialog_box(box);
  lv_obj_set_style_radius(box, 16, 0);
  lv_obj_set_size(box, std::min<lv_coord_t>(land ? 420 : 256, ui::width() - 16), LV_SIZE_CONTENT);
  lv_obj_center(box);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, 8, 0);

  auto label = [](lv_obj_t *p, const char *s, const lv_font_t *f, uint32_t c) {
    lv_obj_t *l = lv_label_create(p);
    lv_label_set_text(l, s);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    return l;
  };
  auto matrix = [box](const char **map, lv_coord_t h) {
    lv_obj_t *m = lv_btnmatrix_create(box);
    lv_btnmatrix_set_map(m, map);
    lv_obj_set_size(m, LV_PCT(100), h);
    lv_obj_set_style_pad_all(m, 0, 0);
    lv_obj_set_style_pad_gap(m, 8, 0);
    lv_obj_set_style_border_width(m, 0, 0);
    lv_obj_set_style_bg_opa(m, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(m, 10, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(m, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_font(m, &lv_font_montserrat_14, LV_PART_ITEMS);
    lv_obj_set_style_text_color(m, lv_color_hex(TC_TITLE), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(m, lv_color_hex(TC_BTN_NEUTRAL), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(m, lv_color_hex(TC_ORANGE), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(m, lv_color_hex(TC_WHITE), LV_PART_ITEMS | LV_STATE_CHECKED);
    return m;
  };

  lv_obj_set_height(label(box, "Load settings", &lv_font_montserrat_18, TC_TITLE), 26);

  lv_obj_t *row = lv_obj_create(box);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_PCT(100), 24);
  lv_obj_align(label(row, "Length", &lv_font_montserrat_14, TC_TEXT2), LV_ALIGN_LEFT_MID, 0, 0);
  cfg_mm = label(row, fmt::format("{} mm", load_mm()).c_str(), &lv_font_montserrat_18, TC_WHITE);
  lv_obj_align(cfg_mm, LV_ALIGN_RIGHT_MID, 0, 0);
  static const char *steps[] = {"-50", "-10", "+10", "+50", ""};
  lv_obj_add_event_cb(matrix(steps, 44), [](lv_event_t *e) {
    lv_obj_t *m = lv_event_get_target(e);
    const char *t = lv_btnmatrix_get_btn_text(m, lv_btnmatrix_get_selected_btn(m));
    if (t == NULL) return;
    const int mm = std::max(LOAD_MIN, std::min(load_mm() + std::atoi(t), LOAD_MAX));
    Config::get_instance()->set<int>("/load_length", mm);
    lv_label_set_text(((ExtruderPanel *)lv_event_get_user_data(e))->cfg_mm, fmt::format("{} mm", mm).c_str());
  }, LV_EVENT_VALUE_CHANGED, this);

  label(box, "Temperature (°C)", &lv_font_montserrat_14, TC_TEXT2);
  static const char *t_land[] = {"Ask", "220", "240", "250", "260", "270", ""};
  static const char *t_port[] = {"Ask", "220", "240", "\n", "250", "260", "270", ""};
  static const int temps[] = {0, 220, 240, 250, 260, 270};
  lv_obj_t *tm = matrix(land ? t_land : t_port, land ? 44 : 96);
  lv_btnmatrix_set_btn_ctrl_all(tm, LV_BTNMATRIX_CTRL_CHECKABLE);
  lv_btnmatrix_set_one_checked(tm, true);
  auto saved = Config::get_instance()->get_json("/load_temp");
  const int cur = saved.is_number() ? saved.template get<int>() : 0;
  for (int i = 0; i < 6; i++) if (temps[i] == cur) lv_btnmatrix_set_btn_ctrl(tm, i, LV_BTNMATRIX_CTRL_CHECKED);
  lv_obj_add_event_cb(tm, [](lv_event_t *e) {
    const uint16_t i = lv_btnmatrix_get_selected_btn(lv_event_get_target(e));
    if (i < 6) Config::get_instance()->set<int>("/load_temp", temps[i]);
  }, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_t *hint = label(box, "Ask: choose the filament each time.", &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(hint, LV_PCT(100));
  lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);

  lv_obj_t *x = lv_btn_create(box);
  lv_obj_add_flag(x, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(x, 36, 36);
  lv_obj_align(x, LV_ALIGN_TOP_RIGHT, 4, -4);
  lv_obj_set_ext_click_area(x, 8);
  lv_obj_set_style_shadow_width(x, 0, 0);
  lv_obj_set_style_bg_color(x, lv_color_hex(TC_BTN_NEUTRAL), 0);
  lv_obj_set_style_bg_opa(x, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_opa(x, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_center(label(x, LV_SYMBOL_CLOSE, &lv_font_montserrat_16, TC_TEXT2));
  lv_obj_add_event_cb(x, [](lv_event_t *e) {
    Config::get_instance()->save();
    ((ExtruderPanel *)lv_event_get_user_data(e))->close_load_settings();
  }, LV_EVENT_CLICKED, this);
}

void ExtruderPanel::close_load_settings() {
  if (cfg_cont == NULL) return;
  lv_obj_del_async(cfg_cont);   // viene de su X
  lv_obj_add_flag(cfg_cont, LV_OBJ_FLAG_HIDDEN);
  cfg_cont = cfg_mm = NULL;
}

void ExtruderPanel::handle_filament_btns(lv_event_t *event) {
  auto it = fil_temps.find(lv_event_get_current_target(event));
  if (fil_cont == NULL || it == fil_temps.end()) return;
  const int temp = it->second;
  close_filament_dialog();
  if (temp > 0) {
    start_filament(fil_load, temp);
  } else if (temp == 0) {   // elegir bobina y volver a preguntar
    spoolman_panel.request_select_for_print([this]() { show_filament_dialog(fil_load); });
    spoolman_panel.foreground();
  }
}

void ExtruderPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  auto target_value = j["/params/0/extruder/target"_json_pointer];
  if (!target_value.is_null()) {
    current_target = target_value.template get<int>();
    extruder_temp.update_target(current_target);
    mark_target();
    if (heat_want > 0) {
      if (current_target == heat_want) {
        heat_seen = true;
      } else if (heat_seen) {   // la han cambiado desde otro sitio: manda esa
        heat_want = 0;
        if (pending) {
          clear_pending();
          KUtils::notify_toast(action_name + " cancelled: the temperature was changed.", 3000);
        }
      }
    }
  }

  auto temp_value = j["/params/0/extruder/temperature"_json_pointer];
  if (!temp_value.is_null()) {
    current_temp = temp_value.template get<int>();
    extruder_temp.update_value(current_temp);
  }

  Hotends::consume(j);

  if (moves > 0 && lv_tick_elaps(last_move) > ACTION_TIMEOUT_MS) {   // conexion perdida: no contesta nadie
    moves = 0;
    refresh_button_state();
  }

  // En vertical el aviso taparia los ajustes
  const bool cool = ui::landscape() && current_target == 0 && current_temp > COOL_DONE;
  if (cool != cooling) {
    cooling = cool;
    refresh_button_state();
  }

  if (pending && current_temp + HEAT_TOLERANCE >= heat_want) {
    pending = false;
    cancel_safety_timer();
    begin_feed();
  } else {
    // Refresh the live "Heating X->YC" readout as the hotend climbs.
    update_busy_caption();
  }
}

/* La marca es la meta real del hotend: sin calentar, ninguna */
void ExtruderPanel::mark_target() {
  static const int temps[] = {180, 200, 220, 240, 260, 280};
  uint32_t idx = NO_TEMP;
  for (int i = 0; i < 6; i++) if (temps[i] == current_target) idx = i;
  temp_selector.set_selected_idx(idx);
}

void ExtruderPanel::refresh_button_state() {
  const bool lock = action_in_flight || pending || load_active;
  const bool busy = lock || moves > 0 || cooling;

  if (action_in_flight) {
    // A gcode is executing on klipper; lock until the response. Extrude y
    // Retract no: su movimiento va detras.
    extrude_btn.enable();
    retract_btn.enable();
    load_btn.disable();
    unload_btn.disable();
    cooldown_btn.disable();
  } else if (load_active) {
    // Chunked load feeding. Cooldown stays clickable and doubles as Stop - it
    // halts the load after the in-flight chunk; the rest are blocked.
    extrude_btn.disable();
    retract_btn.disable();
    load_btn.disable();
    unload_btn.disable();
    cooldown_btn.enable();
  } else if (pending) {
    // Waiting for the hotend to heat. Cooldown stays clickable so the user
    // can cancel; the other actions are blocked until heat-up completes.
    extrude_btn.disable();
    retract_btn.disable();
    load_btn.disable();
    unload_btn.disable();
    cooldown_btn.enable();
  } else {
    extrude_btn.enable();
    retract_btn.enable();
    load_btn.enable();
    unload_btn.enable();
    cooldown_btn.enable();
  }

  if (busy_card != NULL) {
    if (busy) {
      lv_obj_clear_flag(busy_card, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(busy_card, LV_OBJ_FLAG_HIDDEN);
    }
  }

  layout_hotend();

  // el mismo boton cancela: que lo diga
  const char *cool = load_active ? "Stop" : pending ? "Cancel" : "Cooldown";
  if (strcmp(lv_label_get_text(cooldown_btn.get_label()), cool) != 0) cooldown_btn.set_text(cool);
  if (ui::landscape()) {   // los ajustes no cambian lo que ya esta en marcha
    for (Selector *s : {&temp_selector, &length_selector, &speed_selector}) {
      lv_obj_set_style_opa(s->get_container(), lock ? LV_OPA_50 : LV_OPA_COVER, 0);
      if (lock) lv_obj_add_state(s->get_selector(), LV_STATE_DISABLED);
      else lv_obj_clear_state(s->get_selector(), LV_STATE_DISABLED);
    }
  }

  update_busy_caption();
}

// Lo que se esta haciendo, para el aviso
static const char *doing(const std::string &action) {
  return action == "Cooldown" ? "Cooldown" : "Finishing";
}

void ExtruderPanel::update_busy_caption() {
  if (busy_label == NULL) {
    return;
  }

  if (ui::landscape()) {   // la temperatura y la meta ya se ven al lado
    const std::string t = load_active ? fmt::format("{}/{} mm", fed_mm, feed_total)
      : pending ? "Heating" : moves > 0 ? move_text
      : action_in_flight ? doing(action_name) : "Cooldown";
    if (t != lv_label_get_text(busy_label)) lv_label_set_text(busy_label, t.c_str());
    return;
  }

  if (load_active) {
    // Show progress + how to stop, so the slow feed never looks like a hang.
    lv_label_set_text(busy_label,
      fmt::format("{} {}/{} mm\nTap Stop to end", fil_load ? "Loading" : "Unloading",
        fed_mm, feed_total).c_str());
    lv_obj_clear_flag(busy_label, LV_OBJ_FLAG_HIDDEN);
  } else if (pending) {
    // Heating toward the action. Show live current->target so the number
    // visibly climbs and it's obvious the press registered. (ASCII arrow/dots:
    // the small montserrat font lacks the U+2192 / U+2026 glyphs.)
    lv_label_set_text(busy_label,
      fmt::format("Heating {}°C -> {}°C\n{} when ready",
        current_temp, heat_want, action_name).c_str());
    lv_obj_clear_flag(busy_label, LV_OBJ_FLAG_HIDDEN);
  } else if (moves > 0 || action_in_flight) {
    lv_label_set_text(busy_label,
      fmt::format("{}...", moves > 0 ? move_text : doing(action_name)).c_str());
    lv_obj_clear_flag(busy_label, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(busy_label, LV_OBJ_FLAG_HIDDEN);
  }
}

void ExtruderPanel::arm_safety_timer(uint32_t ms) {
  cancel_safety_timer();
  safety_timer = lv_timer_create([](lv_timer_t *t) {
    auto *self = (ExtruderPanel *)t->user_data;
    self->safety_timer = NULL;  // one-shot, LVGL deletes after this callback
    if (self->load_active) {
      // A load chunk's response never arrived - stop feeding rather than
      // leaving the load stuck mid-way with the buttons locked.
      spdlog::warn("load chunk response timeout, stopping load");
      self->finish_feed();
      KUtils::notify_toast(self->action_name + " timed out.");
    } else if (self->action_in_flight) {
      // Response never arrived - assume the ws/klipper lost it and recover.
      spdlog::warn("extruder action response timeout, unlocking buttons");
      self->action_in_flight = false;
      self->refresh_button_state();
    } else if (self->pending) {
      spdlog::warn("extruder heat-up timed out, clearing pending action");
      self->clear_pending();
      self->end_heat();
      KUtils::notify_toast("Heating timed out.");
    }
  }, ms, this);
  lv_timer_set_repeat_count(safety_timer, 1);
}

void ExtruderPanel::cancel_safety_timer() {
  if (safety_timer != NULL) {
    lv_timer_del(safety_timer);
    safety_timer = NULL;
  }
}

void ExtruderPanel::send_action(const std::string &gcode) {
  action_in_flight = true;
  refresh_button_state();
  arm_safety_timer(ACTION_TIMEOUT_MS);
  // Moonraker only sends the JSON-RPC response for printer.gcode.script once
  // the script has finished executing - that's our reliable "done" signal.
  ws.gcode_script(gcode, [this](json &j) {
    std::lock_guard<std::mutex> lock(lv_lock);
    if (j.contains("error")) toast_error(j);
    on_action_response();
  });
}

/* Klipper los pone en cola. M400: contesta al acabar, y el aviso dura lo mismo */
void ExtruderPanel::send_move(const std::string &gcode, bool cold) {
  moves++;
  last_move = lv_tick_get();
  refresh_button_state();
  ws.gcode_script(cold ? "COLD_EXTRUDE HEATER=extruder ENABLE=1\n" + gcode
      + "\nM400\nCOLD_EXTRUDE HEATER=extruder ENABLE=0" : gcode + "\nM400", [this, cold](json &j) {
    std::lock_guard<std::mutex> lock(lv_lock);
    if (j.contains("error")) {
      // se quedo a medias: volver a bloquear la extrusion en frio
      if (cold) ws.gcode_script("COLD_EXTRUDE HEATER=extruder ENABLE=0");
      toast_error(j);
    }
    if (moves > 0) moves--;
    refresh_button_state();
  });
}

void ExtruderPanel::on_action_response() {
  if (!action_in_flight) {
    return;  // safety timer already recovered us
  }
  action_in_flight = false;
  cancel_safety_timer();
  refresh_button_state();
}

void ExtruderPanel::clear_pending() {
  if (!pending) return;
  pending = false;
  cancel_safety_timer();
  refresh_button_state();
}

/* Load / Unload: a la temperatura del filamento y, al acabar, a la de antes */
void ExtruderPanel::start_filament(bool load, int temp) {
  if (action_in_flight || pending || load_active) return;
  fil_load = load;
  action_name = load ? "Load" : "Unload";
  heat_back = current_target;
  // en pausa y apagada (idle_timeout): se deja caliente, o Resume no podria seguir
  if (heat_back == 0 && KUtils::is_paused()) heat_back = temp;
  heat_want = temp;
  heat_seen = current_target == temp;
  if (!heat_seen) ws.gcode_script(fmt::format("SET_HEATER_TEMPERATURE HEATER=extruder TARGET={}", temp));
  if (current_temp + HEAT_TOLERANCE >= temp) {
    begin_feed();
    return;
  }
  pending = true;   // consume() sigue cuando llegue a la temperatura
  refresh_button_state();
  arm_safety_timer(HEAT_TIMEOUT_MS);
}

void ExtruderPanel::end_heat() {
  if (heat_want == 0) return;   // la han cambiado mientras tanto: no tocarla
  const bool same = heat_back == heat_want;
  heat_want = 0;
  if (same) return;
  action_name = "Finishing";
  // Klipper contesta al poner el movimiento en cola: M400 espera a que acabe
  send_action(fmt::format("M400\nSET_HEATER_TEMPERATURE HEATER=extruder TARGET={}", heat_back));
}

void ExtruderPanel::begin_feed() {
  load_active = true;
  load_stop = false;
  feed_step = 0;
  fed_mm = 0;
  feed_steps.clear();
  if (fil_load) {
    for (int left = load_mm(); left > 0; left -= 10)
      feed_steps.push_back({std::min(left, 10), left > LOAD_PURGE ? 600 : 180});
  } else {
    feed_steps = {{10, 300}, {10, 300}, {-20, 1500}};
    feed_steps.insert(feed_steps.end(), 8, {-10, 600});
  }
  feed_total = 0;
  for (auto &s : feed_steps) feed_total += std::abs(s.mm);
  refresh_button_state();  // spinner + caption; Cooldown stays live as Stop
  send_feed_chunk();
}

void ExtruderPanel::send_feed_chunk() {
  if (!load_active) return;
  if (load_stop || feed_step >= feed_steps.size()) {
    finish_feed();
    return;
  }
  const Feed s = feed_steps[feed_step++];
  update_busy_caption();
  fed_mm += std::abs(s.mm);
  // El siguiente trozo solo sale de esta respuesta: Stop para en uno o dos trozos
  arm_safety_timer(ACTION_TIMEOUT_MS);
  ws.gcode_script(move_gcode(std::to_string(s.mm), s.f), [this](json &j) {
    std::lock_guard<std::mutex> lock(lv_lock);
    cancel_safety_timer();
    if (j.contains("error")) {
      load_stop = true;
      toast_error(j);
    }
    send_feed_chunk();
  });
}

void ExtruderPanel::finish_feed() {
  load_active = false;
  load_stop = false;
  cancel_safety_timer();
  refresh_button_state();
  end_heat();
}

/* Extrude / Retract solo mueven el motor. En frio, preguntan antes */
void ExtruderPanel::move_extruder(bool retract) {
  const char *len = lv_btnmatrix_get_btn_text(length_selector.get_selector(), length_selector.get_selected_idx());
  const char *speed = lv_btnmatrix_get_btn_text(speed_selector.get_selector(), speed_selector.get_selected_idx());
  int feed = 300;  // 5 mm/s fallback if the speed text fails to parse
  try {
    feed = std::stoi(speed) * 60;
  } catch (const std::exception &) {}
  move_text = retract ? "Retracting" : "Extruding";
  cold_gcode = move_gcode(std::string(retract ? "-" : "") + len, feed);
  const int min = klipper_num("min_extrude_temp", COLD_WARN);
  if (current_temp >= std::max(min, COLD_WARN)) {
    send_move(cold_gcode, false);
    return;
  }
  static const char *btns[] = {"No", "Yes", ""};
  lv_obj_t *m = lv_msgbox_create(NULL, "Cold hotend",
    fmt::format("The hotend is at {} °C.\n{} anyway?", current_temp, retract ? "Retract" : "Extrude").c_str(), btns, false);
  KUtils::style_lock_mbox(m);
  lv_obj_add_event_cb(m, [](lv_event_t *e) {
    lv_obj_t *box = lv_event_get_current_target(e);
    const uint16_t id = lv_msgbox_get_active_btn(box);
    if (id == LV_BTNMATRIX_BTN_NONE) return;
    lv_msgbox_close(box);
    if (id == 1) ((ExtruderPanel *)lv_event_get_user_data(e))->cold_extrude();
  }, LV_EVENT_VALUE_CHANGED, this);
}

void ExtruderPanel::cold_extrude() {
  if (pending || load_active) return;
  // Permiso solo para este movimiento, y solo si a esta temperatura Klipper lo rechaza
  send_move(cold_gcode, current_temp <= klipper_num("min_extrude_temp", COLD_WARN));
}

void ExtruderPanel::handle_callback(lv_event_t *e) {
  spdlog::trace("handling extruder panel callback");
  if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
    lv_obj_t *selector = lv_event_get_target(e);
    uint32_t idx = lv_btnmatrix_get_selected_btn(selector);
    const char *v = lv_btnmatrix_get_btn_text(selector, idx);

    if (selector == temp_selector.get_selector()) {
      if (v == NULL) return;
      temp_selector.set_selected_idx(idx);
      ws.gcode_script(fmt::format("SET_HEATER_TEMPERATURE HEATER=extruder TARGET={}", v), [this](json &j) {
        if (!j.contains("error")) return;
        std::lock_guard<std::mutex> lock(lv_lock);
        mark_target();
        toast_error(j);
      });
      return;
    }

    if (selector == length_selector.get_selector()) {
      length_selector.set_selected_idx(idx);
    }

    if (selector == speed_selector.get_selector()) {
      speed_selector.set_selected_idx(idx);
    }

    spdlog::trace("selector {} {} {}, {} {} {}", fmt::ptr(selector), idx, v,
      fmt::ptr(temp_selector.get_selector()),
      fmt::ptr(length_selector.get_selector()),
      fmt::ptr(speed_selector.get_selector()));

  } else if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);

    if (btn == back_btn.get_container()) {
      if (pending) {     // don't auto-load after the user navigates away
        clear_pending();
        end_heat();
      }
      load_stop = true;  // and stop any in-flight chunked load
      lv_obj_move_background(panel_cont);
      return;
    }

    if (btn == spoolman_btn.get_container()) {
      spoolman_panel.foreground();
      return;
    }

    if (btn == cooldown_btn.get_container()) {
      // Cooldown doubles as the cancel for a pending heat-up and the Stop for a
      // running chunked load. Always allowed unless a one-shot gcode is already
      // in flight (in which case refresh_button_state disables the button).
      if (action_in_flight) {
        return;
      }
      if (load_active) {
        load_stop = true;   // finish_feed() sale de la respuesta del trozo en marcha
        KUtils::notify_toast("Stopping...");
        return;
      }
      if (pending) {
        clear_pending();
        end_heat();
        return;
      }
      action_name = "Cooldown";
      send_action(cooldown_macro);
      if (cooldown_guard_cb) cooldown_guard_cb();
      return;
    }

    // Solo mueven: valen aunque haya otra orden en marcha
    if (btn == extrude_btn.get_container() || btn == retract_btn.get_container()) {
      if (!pending && !load_active) move_extruder(btn == retract_btn.get_container());
      return;
    }

    // Remaining actions: blocked while another action is running OR while a
    // heat-up is pending. refresh_button_state() also disables their widgets,
    // but check the flags too in case of an event in flight before refresh.
    if (action_in_flight || pending || load_active) {
      return;
    }

    if (btn == load_btn.get_container() || btn == unload_btn.get_container()) {
      const bool load = btn == load_btn.get_container();
      if (mmu_filament_cb && mmu_filament_cb(load)) return;
      if (load && load_temp() > 0) start_filament(true, load_temp());
      else show_filament_dialog(load);
      return;
    }
  }
}

#ifdef SIMULATOR
void ExtruderPanel::sim_show_busy() {
  // Pretend Extrude was pressed cold: heating toward target, action buttons
  // disabled, spinner + caption visible. We don't send_action() (no websocket;
  // the safety timer would also fire ACTION_TIMEOUT_MS later) - just stage the
  // pending state so the heat-up caption can be visually verified.
  action_name = "Load";
  pending = true;
  heat_want = 220;
  current_temp = 25;
  refresh_button_state();
  lv_obj_move_foreground(panel_cont);
}
#endif
