#include "finetune_panel.h"
#include "theme_colors.h"
#include "state.h"
#include "spdlog/spdlog.h"
#include "utils.h"

#include <algorithm>

LV_IMG_DECLARE(home_z);
LV_IMG_DECLARE(z_closer);
LV_IMG_DECLARE(z_farther);
LV_IMG_DECLARE(pa_plus_img);
LV_IMG_DECLARE(pa_minus_img);
LV_IMG_DECLARE(refresh_img);
LV_IMG_DECLARE(speed_up_img);
LV_IMG_DECLARE(speed_down_img);
LV_IMG_DECLARE(flow_up_img);
LV_IMG_DECLARE(flow_down_img);
LV_IMG_DECLARE(back);

FineTunePanel::FineTunePanel(KWebSocketClient &websocket_client, std::mutex &l)
  : NotifyConsumer(l)
  , ws(websocket_client)
  , panel_cont(lv_obj_create(lv_scr_act()))
  , values_cont(lv_obj_create(panel_cont))
  , zreset_btn(panel_cont, &refresh_img, "Reset Z", &FineTunePanel::_handle_zoffset, this)
  , zup_btn(panel_cont, &z_farther, "Z+", &FineTunePanel::_handle_zoffset, this)
  , zdown_btn(panel_cont, &z_closer, "Z-", &FineTunePanel::_handle_zoffset, this)
  , pareset_btn(panel_cont, &refresh_img, "Reset PA", &FineTunePanel::_handle_pa, this)
  , paup_btn(panel_cont, &pa_plus_img, "PA+", &FineTunePanel::_handle_pa, this)
  , padown_btn(panel_cont, &pa_minus_img, "PA-", &FineTunePanel::_handle_pa, this)
  , speed_reset_btn(panel_cont, &refresh_img, "Speed Reset", &FineTunePanel::_handle_speed, this)
  , speed_up_btn(panel_cont, &speed_up_img, "Speed+", &FineTunePanel::_handle_speed, this)
  , speed_down_btn(panel_cont, &speed_down_img, "Speed-", &FineTunePanel::_handle_speed, this)
  , flow_reset_btn(panel_cont, &refresh_img, "Flow Reset", &FineTunePanel::_handle_flow, this)
  , flow_up_btn(panel_cont, &flow_up_img, "Flow+", &FineTunePanel::_handle_flow, this)
  , flow_down_btn(panel_cont, &flow_down_img, "Flow-", &FineTunePanel::_handle_flow, this)
  , back_btn(panel_cont, &back, "Back", &FineTunePanel::_handle_callback, this)
  , zoffset_selector(panel_cont, "Z step (mm)",
    {"0.01", "0.05", "0.10", ""}, 0, 30, 15, &FineTunePanel::_handle_callback, this)
  , multipler_selector(panel_cont, "Speed / Flow step (%)",
    {"1", "5", "25", ""}, 0, 40, 15, &FineTunePanel::_handle_callback, this)
  , z_offset(values_cont, &home_z, 100, 100, 15, "0.0 mm")
  , pa(values_cont, &pa_plus_img, 100, 100, 15, "0.0 mm/s")
  , speed_factor(values_cont, &speed_up_img, 100, 100, 15, "100%")
  , flow_factor(values_cont, &flow_up_img, 100, 100, 15, "100%")
{
  lv_obj_move_background(panel_cont);

  lv_obj_set_size(panel_cont, LV_PCT(100), LV_PCT(100));
  if (ui::modern()) {
    /* Vertical: 3 bloques (Z, Speed, Flow). Arriba el valor actual, que a la vez es
     * el boton de Reset (pulsar = reset); debajo + y -. PA queda oculto: se calibra
     * una vez por filamento y no hace falta a mano. */
    lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(panel_cont, 6, 0);
    lv_obj_set_style_pad_row(panel_cont, 6, 0);
    lv_obj_set_style_pad_column(panel_cont, 6, 0);
    static lv_coord_t p_row[] = {56, LV_GRID_FR(1), LV_GRID_FR(1), 58, 58, 40, LV_GRID_TEMPLATE_LAST};
    static lv_coord_t p_col[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(panel_cont, p_col, p_row);
    ButtonContainer *hid[] = {&zreset_btn, &pareset_btn, &paup_btn, &padown_btn, &speed_reset_btn, &flow_reset_btn};
    for (auto *h : hid) lv_obj_add_flag(h->get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(pa.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(values_cont, LV_OBJ_FLAG_HIDDEN);
    ButtonContainer *plus[3] = {&zup_btn, &speed_up_btn, &flow_up_btn};
    ButtonContainer *minus[3] = {&zdown_btn, &speed_down_btn, &flow_down_btn};
    ButtonContainer *rst[3] = {&zreset_btn, &speed_reset_btn, &flow_reset_btn};
    ImageLabel *vals[3] = {&z_offset, &speed_factor, &flow_factor};
    const uint32_t accent[3] = {TC_ACCENT, TC_TEAL, TC_WARN};
    for (int c = 0; c < 3; c++) {
      lv_obj_set_grid_cell(plus[c]->get_container(), LV_GRID_ALIGN_STRETCH, c, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
      lv_obj_set_grid_cell(minus[c]->get_container(), LV_GRID_ALIGN_STRETCH, c, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
      plus[c]->set_accent(lv_color_hex(accent[c]));
      minus[c]->set_accent(lv_color_hex(accent[c]));
      /* Tarjetas 2026 coherentes con el resto de paneles */
      lv_obj_set_style_radius(plus[c]->get_container(), 14, 0);
      lv_obj_set_style_radius(minus[c]->get_container(), 14, 0);
      /* chip de valor = boton Reset */
      lv_obj_t *vc = vals[c]->get_container();
      lv_obj_set_parent(vc, panel_cont);
      lv_obj_set_grid_cell(vc, LV_GRID_ALIGN_STRETCH, c, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
      lv_obj_set_style_pad_all(vc, 0, 0);
      lv_obj_set_style_radius(vc, 14, 0);
      lv_color_t ac = lv_color_hex(accent[c]), base = lv_color_hex(TC_CARD);
      (void)base;
      /* 5b: sin tarjeta de columna; los botones van directos sobre el fondo */
      lv_obj_set_style_bg_opa(vc, LV_OPA_TRANSP, 0);
      lv_obj_set_style_bg_opa(vc, LV_OPA_30, LV_STATE_PRESSED);
      lv_obj_set_style_bg_color(vc, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
      lv_obj_set_style_border_width(vc, 0, 0);
      lv_obj_add_flag(lv_obj_get_child(vc, 0), LV_OBJ_FLAG_HIDDEN);
      lv_obj_t *lb = lv_obj_get_child(vc, 1);
      lv_obj_set_style_text_color(lb, lv_color_hex(TC_WHITE), 0);
      lv_obj_set_style_text_font(lb, &lv_font_montserrat_14, 0);
      lv_obj_set_width(vc, 80);
      lv_obj_set_style_clip_corner(vc, true, 0);
      lv_obj_align(lb, LV_ALIGN_CENTER, 0, -8);
      lv_obj_t *hint = lv_label_create(vc);
      lv_label_set_text(hint, LV_SYMBOL_REFRESH " reset");
      lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
      lv_obj_set_style_text_color(hint, lv_color_hex(TC_TEXT2), 0);
      /* sombra suave: que se note que se pulsa */
      lv_obj_set_style_bg_color(hint, lv_color_hex(TC_CARD), 0);
      lv_obj_set_style_bg_opa(hint, LV_OPA_COVER, 0);
      lv_obj_set_style_radius(hint, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_pad_hor(hint, 10, 0);
      lv_obj_set_style_pad_ver(hint, 2, 0);
      lv_obj_align(hint, LV_ALIGN_CENTER, 0, 12);
      lv_obj_add_flag(vc, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_add_event_cb(vc, [](lv_event_t *ev) {
        lv_event_send((lv_obj_t *)lv_event_get_user_data(ev), LV_EVENT_CLICKED, NULL);
      }, LV_EVENT_CLICKED, rst[c]->get_container());
    }
    lv_obj_set_grid_cell(zoffset_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, 3, LV_GRID_ALIGN_STRETCH, 3, 1);
    lv_obj_set_grid_cell(multipler_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, 3, LV_GRID_ALIGN_STRETCH, 4, 1);
    lv_obj_set_width(zoffset_selector.get_container(), LV_PCT(100));
    lv_obj_set_width(multipler_selector.get_container(), LV_PCT(100));
    for (lv_obj_t *sc : {zoffset_selector.get_container(), multipler_selector.get_container()}) {
      lv_obj_set_style_bg_opa(sc, LV_OPA_TRANSP, 0);
      lv_obj_set_style_pad_hor(sc, 0, 0);
    }
    lv_obj_set_grid_cell(back_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 3, LV_GRID_ALIGN_STRETCH, 5, 1);
    back_btn.make_wide(NULL, 0);
    if (ui::landscape()) {
      /* Horizontal: los pasos arriba (3 + 3), una columna por ajuste [+ valor -] y Back abajo */
      const bool low = ui::height() < 320;
      static lv_coord_t l_row[] = {66, LV_GRID_FR(1), 48, LV_GRID_FR(1), 8, 42, LV_GRID_TEMPLATE_LAST};
      static lv_coord_t s_row[] = {53, LV_GRID_FR(1), 38, LV_GRID_FR(1), 2, 32, LV_GRID_TEMPLATE_LAST};
      static lv_coord_t l_col[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
      lv_obj_set_grid_dsc_array(panel_cont, l_col, low ? s_row : l_row);
      lv_obj_set_style_pad_all(panel_cont, low ? 8 : 10, 0);
      lv_obj_set_style_pad_row(panel_cont, low ? 4 : 8, 0);
      lv_obj_set_style_pad_column(panel_cont, 12, 0);
      zoffset_selector.make_tiles(3);
      multipler_selector.make_tiles(3);
      lv_obj_set_grid_cell(zoffset_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, 3, LV_GRID_ALIGN_STRETCH, 0, 1);
      lv_obj_set_grid_cell(multipler_selector.get_container(), LV_GRID_ALIGN_STRETCH, 3, 3, LV_GRID_ALIGN_STRETCH, 0, 1);
      lv_obj_set_style_pad_right(zoffset_selector.get_container(), 6, 0);
      lv_obj_set_style_pad_left(multipler_selector.get_container(), 6, 0);
      for (int c = 0; c < 3; c++) {
        lv_obj_set_grid_cell(plus[c]->get_container(), LV_GRID_ALIGN_STRETCH, c * 2, 2, LV_GRID_ALIGN_STRETCH, 1, 1);
        lv_obj_set_grid_cell(vals[c]->get_container(), LV_GRID_ALIGN_STRETCH, c * 2, 2, LV_GRID_ALIGN_STRETCH, 2, 1);
        lv_obj_set_grid_cell(minus[c]->get_container(), LV_GRID_ALIGN_STRETCH, c * 2, 2, LV_GRID_ALIGN_STRETCH, 3, 1);
        lv_obj_t *lb = lv_obj_get_child(vals[c]->get_container(), 1);
        lv_obj_set_style_text_font(lb, low ? &lv_font_montserrat_16 : &lv_font_montserrat_20, 0);
        lv_obj_align(lb, LV_ALIGN_CENTER, 0, low ? -8 : -10);
        lv_obj_align(lv_obj_get_child(vals[c]->get_container(), 2), LV_ALIGN_CENTER, 0, low ? 11 : 13);
      }
      lv_obj_set_grid_cell(back_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 6, LV_GRID_ALIGN_STRETCH, 5, 1);
    }
    ws.register_notify_update(this);
    return;
  }
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_set_size(values_cont, LV_PCT(20), LV_PCT(80));
  lv_obj_clear_flag(values_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(values_cont, 0, 0);
  lv_obj_set_flex_flow(values_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(values_cont, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  static lv_coord_t grid_main_row_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_TEMPLATE_LAST};
  static lv_coord_t grid_main_col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};

  lv_obj_set_grid_dsc_array(panel_cont, grid_main_col_dsc, grid_main_row_dsc);

  // col 1
  lv_obj_set_grid_cell(zreset_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(zup_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(zdown_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  lv_obj_set_grid_cell(zoffset_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 3, 1);

  // col 2
  lv_obj_set_grid_cell(pareset_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(paup_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(padown_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 2, 1);

  // col 3
  lv_obj_set_grid_cell(speed_reset_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(speed_up_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(speed_down_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  lv_obj_set_grid_cell(multipler_selector.get_container(), LV_GRID_ALIGN_STRETCH, 2, 2, LV_GRID_ALIGN_STRETCH, 3, 1);

  // col 4
  lv_obj_set_grid_cell(flow_reset_btn.get_container(), LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(flow_up_btn.get_container(), LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(flow_down_btn.get_container(), LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 2, 1);

  // col 5
  lv_obj_set_grid_cell(values_cont, LV_GRID_ALIGN_STRETCH, 4, 1, LV_GRID_ALIGN_STRETCH, 0, 3);
  lv_obj_set_grid_cell(back_btn.get_container(), LV_GRID_ALIGN_STRETCH, 4, 1, LV_GRID_ALIGN_STRETCH, 3, 1);

  ws.register_notify_update(this);
}

FineTunePanel::~FineTunePanel() {
  if (panel_cont != NULL) {
    lv_obj_del(panel_cont);
    panel_cont = NULL;
  }
  ws.unregister_notify_update(this);
}

void FineTunePanel::foreground() {
  auto v = State::get_instance()->get_data(
    "/printer_state/gcode_move/homing_origin/2"_json_pointer);
  if (!v.is_null()) {
    z_offset.update_label(fmt::format("{:.3f} mm", v.template get<double>()).c_str());
  }

  v = State::get_instance()->get_data(
    "/printer_state/extruder/pressure_advance"_json_pointer);
  if (!v.is_null()) {
    pa.update_label(fmt::format("{:.3f} mm/s", v.template get<double>()).c_str());
  }

  v = State::get_instance()->get_data(
    "/printer_state/gcode_move/speed_factor"_json_pointer);
  if (!v.is_null()) {
    speed_factor.update_label(fmt::format("{}%",
      static_cast<int>(v.template get<double>() * 100)).c_str());
  }

  v = State::get_instance()->get_data(
    "/printer_state/gcode_move/extrude_factor"_json_pointer);
  if (!v.is_null()) {
    flow_factor.update_label(fmt::format("{}%",
      static_cast<int>(v.template get<double>() * 100)).c_str());
  }

  lv_obj_move_foreground(panel_cont);
}

void FineTunePanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  auto v = j["/params/0/gcode_move/homing_origin/2"_json_pointer];
  if (!v.is_null()) {
    z_offset.update_label(fmt::format("{:.3f} mm", v.template get<double>()).c_str());
  }

  v = j["/params/0/extruder/pressure_advance"_json_pointer];
  if (!v.is_null()) {
    pa.update_label(fmt::format("{:.3f} mm/s", v.template get<double>()).c_str());
  }

  v = j["/params/0/gcode_move/speed_factor"_json_pointer];
  if (!v.is_null()) {
    speed_factor.update_label(fmt::format("{}%",
      static_cast<int>(v.template get<double>() * 100)).c_str());
  }

  v = j["/params/0/gcode_move/extrude_factor"_json_pointer];
  if (!v.is_null()) {
    flow_factor.update_label(fmt::format("{}%",
      static_cast<int>(v.template get<double>() * 100)).c_str());
  }
}

void FineTunePanel::handle_callback(lv_event_t *e) {
  spdlog::trace("fine tune btn callback");
  if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
    lv_obj_t *selector = lv_event_get_target(e);
    uint32_t idx = lv_btnmatrix_get_selected_btn(selector);

    if (selector == zoffset_selector.get_selector()) {
      zoffset_selector.set_selected_idx(idx);
    }

    if (selector == multipler_selector.get_selector()) {
      multipler_selector.set_selected_idx(idx);
    }
  }

  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);
    if (btn == back_btn.get_container()) {
      lv_obj_move_background(panel_cont);
    }
  }
}

void FineTunePanel::handle_zoffset(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);

    // Every Z button here sends SET_GCODE_OFFSET ... MOVE=1, which needs a homed
    // axis. Unhomed, the offset would change live but the move fails (and the
    // save macro aborts), so block and prompt to home first instead.
    if (!KUtils::is_homed()) {
      KUtils::show_homing_prompt(ws);
      return;
    }

    if (btn == zreset_btn.get_container()) {
      spdlog::trace("clicked zoffset reset");
      ws.gcode_script("SET_GCODE_OFFSET Z=0 MOVE=1");
    } else {
      try {
        const char *step = lv_btnmatrix_get_btn_text(zoffset_selector.get_selector(),
          zoffset_selector.get_selected_idx());

        // SET_GCODE_OFFSET operates in Klipper's normalized gcode frame, where
        // negative Z_ADJUST always means closer to the bed - independent of the
        // printer's physical stepper wiring. invert_z_direction only corrects
        // the on-screen jog arrows for manual G0 moves and must not be applied
        // here (see homing_panel.cpp).
        bool is_up_button = (btn == zup_btn.get_container());
        const char *sign = is_up_button ? "+" : "-";

        spdlog::trace("clicked z-offset {}{}", sign, step);
        ws.gcode_script(fmt::format("SET_GCODE_OFFSET Z_ADJUST={}{} MOVE=1", sign, step));

      } catch (const std::exception &ex) {
        spdlog::error("Error in handle_zoffset: {}", ex.what());
      }
    }
  }
}

void FineTunePanel::handle_pa(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);

    if (btn == pareset_btn.get_container()) {
      spdlog::trace("clicked pa reset");
      auto v = State::get_instance()->get_data(
        "/printer_state/configfile/settings/extruder/pressure_advance"_json_pointer);
      if (!v.is_null()) {
        ws.gcode_script(fmt::format("SET_PRESSURE_ADVANCE ADVANCE={}", v.template get<double>()));
      }
    } else {

      auto cur_pa = State::get_instance()
        ->get_data("/printer_state/extruder/pressure_advance"_json_pointer);
      if (!cur_pa.is_null()) {
        const char *step = lv_btnmatrix_get_btn_text(zoffset_selector.get_selector(),
          zoffset_selector.get_selected_idx());

        double direction = btn == paup_btn.get_container() ? std::stod(step) : -std::stod(step);
        double new_pa = cur_pa.template get<double>() + direction;
        new_pa = new_pa < 0 ? 0 : new_pa;
        ws.gcode_script(fmt::format("SET_PRESSURE_ADVANCE ADVANCE={}", new_pa));
      }
    }
  }
}

void FineTunePanel::handle_speed(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);
    if (btn == speed_reset_btn.get_container()) {
      spdlog::trace("speed reset");
      ws.gcode_script("M220 S100");
    } else {
      auto spd_factor = State::get_instance()
        ->get_data("/printer_state/gcode_move/speed_factor"_json_pointer);
      if (!spd_factor.is_null()) {
        const char *step = lv_btnmatrix_get_btn_text(multipler_selector.get_selector(),
          multipler_selector.get_selected_idx());

        int32_t direction = btn == speed_up_btn.get_container() ? std::stoi(step) : -std::stoi(step);
        int32_t new_speed = static_cast<int32_t>(spd_factor.template get<double>() * 100 + direction);
        new_speed = std::max(new_speed, 1);
        spdlog::trace("speed step {}, {}", direction, new_speed);
        ws.gcode_script(fmt::format("M220 S{}", new_speed));
      }
    }
  }
}

void FineTunePanel::handle_flow(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);
    if (btn == flow_reset_btn.get_container()) {
      spdlog::trace("flow reset");
      ws.gcode_script("M221 S100");
    } else {
      auto extrude_factor = State::get_instance()
        ->get_data("/printer_state/gcode_move/extrude_factor"_json_pointer);
      if (!extrude_factor.is_null()) {
        const char *step = lv_btnmatrix_get_btn_text(multipler_selector.get_selector(),
          multipler_selector.get_selected_idx());

        int32_t direction = btn == flow_up_btn.get_container() ? std::stoi(step) : -std::stoi(step);

        int32_t new_flow = static_cast<int32_t>(extrude_factor.template get<double>() * 100 + direction);
        new_flow = std::max(new_flow, 1);
        spdlog::trace("flow step {}, {}", direction, new_flow);
        ws.gcode_script(fmt::format("M221 S{}", new_flow));
      }
    }
  }
}
