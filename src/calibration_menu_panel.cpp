#include "calibration_menu_panel.h"
#include "portrait_ui.h"
#include "calib_tools.h"
#include "config.h"
#include "utils.h"
#include "state.h"
#include "left_scrollbar.h"

#include <algorithm>
#include <experimental/filesystem>

namespace fs = std::experimental::filesystem;

LV_IMG_DECLARE(extrude_img);
LV_IMG_DECLARE(layers_img);
LV_IMG_DECLARE(inputshaper_img);
LV_IMG_DECLARE(skew_img);
LV_IMG_DECLARE(motor_img);
LV_IMG_DECLARE(fine_tune_img);
LV_IMG_DECLARE(heater);

// Las que casi nadie necesita empiezan ocultas y sirven de ejemplo
static json &hidden_ids() {
  Config *c = Config::get_instance();
  json &h = c->get_json(c->df() + "calibration_hidden");
  if (!h.is_array()) h = {"axis_twist", "bed_screws"};
  return h;
}

static bool is_hidden(const char *id) {
  const json &h = hidden_ids();
  return std::find(h.begin(), h.end(), json(id)) != h.end();
}

CalibrationMenuPanel::CalibrationMenuPanel(KWebSocketClient &websocket_client, std::mutex &l,
                                           InputShaperPanel &inputshaper, AxisTwistPanel &axis_twist,
                                           SkewCorrectionPanel &skew, TmcTunePanel &tmc_tune)
  : ws(websocket_client)
  , panel_cont(lv_obj_create(lv_scr_act()))
  , esteps_calibration_panel(websocket_client, l)
  , inputshaper_panel(inputshaper)
  , axis_twist_panel(axis_twist)
  , skew_correction_panel(skew)
  , tmc_tune_panel(tmc_tune)
  , tmc_tune_available(false)
{
  lv_obj_move_background(panel_cont);
  lv_obj_set_size(panel_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(panel_cont, 8, 0);
  lv_obj_set_style_pad_row(panel_cont, 8, 0);
  lv_obj_set_style_border_width(panel_cont, 0, 0);
  lv_obj_set_flex_flow(panel_cont, LV_FLEX_FLOW_COLUMN);

  pui_title(panel_cont, LV_SYMBOL_SETTINGS "  Calibration");
  pui_label(panel_cont, "Hold an option to hide or show it.", &lv_font_montserrat_12, TC_TEXT2);

  list_cont = pui_list(panel_cont);
  lv_obj_set_flex_flow(list_cont, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_column(list_cont, 8, 0);

  add_row("input_shaper", &inputshaper_img, "Input Shaper", "Less ringing on the walls");
  add_row("heater_pid", &heater, "Heater PID", "Steady temperatures");
  add_row("esteps", &extrude_img, "E-Steps", "Exact amount of filament");
  add_row("skew", &skew_img, "Skew", "Square parts, not diamonds");
  add_row("bed_screws", &fine_tune_img, "Bed Screws", "How much to turn each one");
  add_row("tmc", &motor_img, "TMC Autotune", "Quieter, cooler motors");
  add_row("axis_twist", &layers_img, "Axis Twist", "Bent X with a side probe");

  hidden_label = pui_label(list_cont, "HIDDEN", &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(hidden_label, LV_PCT(100));
  add_left_scrollbar(list_cont);

  lv_obj_t *back = lv_btn_create(panel_cont);
  lv_obj_set_size(back, LV_PCT(100), 44);
  lv_obj_set_style_bg_color(back, lv_color_hex(TC_BACK_BG), 0);
  lv_obj_set_style_radius(back, 14, 0);
  lv_obj_set_style_border_width(back, 0, 0);
  lv_obj_set_style_shadow_width(back, 0, 0);
  lv_obj_center(pui_label(back, LV_SYMBOL_LEFT "  Back", &lv_font_montserrat_16, TC_TITLE));
  lv_obj_add_event_cb(back, [](lv_event_t *e) {
    lv_obj_move_background(((CalibrationMenuPanel *)e->user_data)->panel_cont);
  }, LV_EVENT_CLICKED, this);
}

CalibrationMenuPanel::~CalibrationMenuPanel() { lv_obj_del(panel_cont); }

void CalibrationMenuPanel::add_row(const char *id, const void *icon, const char *name, const char *what) {
  lv_obj_t *r = lv_obj_create(list_cont);
  pui_card_style(r);
  lv_obj_set_size(r, ui::landscape() ? LV_PCT(48) : LV_PCT(100), 62);
  lv_obj_set_style_bg_color(r, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
  lv_obj_set_style_pad_ver(r, 4, 0);
  lv_obj_set_style_pad_hor(r, 8, 0);
  lv_obj_set_style_pad_column(r, 8, 0);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_t *box = lv_obj_create(r);   // mismo ancho para todos los iconos: textos alineados
  lv_obj_set_size(box, 48, 48);
  lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(box, 0, 0);
  lv_obj_set_style_pad_all(box, 0, 0);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *img = lv_img_create(box);
  lv_img_set_src(img, icon);
  lv_obj_center(img);
  lv_obj_set_style_img_recolor(img, lv_color_hex(TC_ACCENT), 0);
  lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);

  lv_obj_t *col = lv_obj_create(r);
  lv_obj_set_height(col, LV_SIZE_CONTENT);
  lv_obj_set_flex_grow(col, 1);
  lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(col, 0, 0);
  lv_obj_set_style_pad_all(col, 0, 0);
  lv_obj_set_style_pad_row(col, 0, 0);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  pui_label(col, name, &lv_font_montserrat_16, TC_TEXT_HI);
  lv_obj_t *sub = pui_label(col, what, &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(sub, LV_PCT(100));
  lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);

  rows.push_back({id, name, r});
  // SHORT_CLICKED: al soltar tras mantener pulsado no llega, asi no se abre
  auto cb = [](lv_event_t *e) {
    auto *self = (CalibrationMenuPanel *)e->user_data;
    for (const Row &row : self->rows) {
      if (row.obj != lv_event_get_current_target(e)) continue;
      if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED) self->ask_toggle(row);
      else self->open(row.id);
      return;
    }
  };
  lv_obj_add_event_cb(r, cb, LV_EVENT_SHORT_CLICKED, this);
  lv_obj_add_event_cb(r, cb, LV_EVENT_LONG_PRESSED, this);
}

void CalibrationMenuPanel::ask_toggle(const Row &row) {
  const std::string id = row.id;
  const bool hidden = is_hidden(row.id);
  KUtils::confirm(fmt::format(hidden ? "Show {} in the list?" : "Hide {}?\nIt moves to the end of the list.", row.name),
                  [this, id, hidden]() {
    json &h = hidden_ids();
    if (hidden) h.erase(std::remove(h.begin(), h.end(), json(id)), h.end());
    else h.push_back(id);
    Config::get_instance()->save();
    arrange();
  });
}

void CalibrationMenuPanel::arrange() {
  bool any = false;
  for (const Row &r : rows) if (!is_hidden(r.id)) lv_obj_move_foreground(r.obj);
  lv_obj_move_foreground(hidden_label);
  for (const Row &r : rows) {
    const bool h = is_hidden(r.id);
    lv_obj_set_style_opa(r.obj, h ? LV_OPA_50 : LV_OPA_COVER, 0);
    if (h) { lv_obj_move_foreground(r.obj); any = true; }
  }
  if (any) lv_obj_clear_flag(hidden_label, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(hidden_label, LV_OBJ_FLAG_HIDDEN);
}

void CalibrationMenuPanel::init(json &j) {
  auto kp = State::get_instance()->get_data("/printer_info/klipper_path"_json_pointer);
  if (!kp.is_string()) return;
  auto p = fs::path(kp.template get<std::string>()) / "klippy/extras/motor_database.cfg";
  tmc_tune_available = fs::exists(p);
  if (tmc_tune_available) tmc_tune_panel.init(j, p);
}

void CalibrationMenuPanel::foreground() {
  arrange();
  lv_obj_scroll_to_y(list_cont, 0, LV_ANIM_OFF);
  lv_obj_move_foreground(panel_cont);
}

void CalibrationMenuPanel::open(const std::string &id) {
  if (id == "bed_screws") { CalibTools::open_screws(ws); return; }
  if (id == "heater_pid") { CalibTools::open_pid(ws); return; }
  // Estos dos modulos no salen en el estado de Klipper: se miran en la configuracion
  if (id == "axis_twist" && !AxisTwistPanel::is_enabled()) {
    KUtils::notify_toast("For a bent X axis when the probe sits beside the nozzle.\n"
                         "To use it, add [axis_twist_compensation] to printer.cfg.", 5000);
    return;
  }
  if (id == "skew" && !SkewCorrectionPanel::is_enabled()) {
    KUtils::notify_toast("Corrects square parts that come out as a diamond.\n"
                         "To use it, add [skew_correction] to printer.cfg.", 5000);
    return;
  }
  if (id == "tmc" && !tmc_tune_available) {
    KUtils::notify_toast("Adjusts the motor drivers to your motors.\n"
                         "It needs the Klipper TMC Autotune add-on, which is not installed.", 5000);
    return;
  }
  if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
  if (id == "input_shaper") inputshaper_panel.foreground();
  else if (id == "esteps") esteps_calibration_panel.foreground();
  else if (id == "skew") skew_correction_panel.foreground();
  else if (id == "tmc") tmc_tune_panel.foreground();
  else if (id == "axis_twist") axis_twist_panel.foreground();
}
