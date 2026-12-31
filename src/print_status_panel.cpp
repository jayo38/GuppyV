#include "print_status_panel.h"
#include "mesh_pick.h"
#include "quick_adjust.h"
#include "theme_colors.h"
#include "filament_sensors.h"
#include "filament_runout_panel.h"
#include "finetune_panel.h"
#include "z_save.h"
#include "z_test.h"
#include "portrait_ui.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"


LV_IMG_DECLARE(extruder);
LV_IMG_DECLARE(speed_up_img);
LV_IMG_DECLARE(extrude);
LV_IMG_DECLARE(clock_img);
LV_IMG_DECLARE(hourglass);
LV_IMG_DECLARE(bed);
LV_IMG_DECLARE(home_z);
LV_IMG_DECLARE(fan);
LV_IMG_DECLARE(heater);
LV_IMG_DECLARE(layers_img);
LV_IMG_DECLARE(bedmesh_img);

LV_IMG_DECLARE(fine_tune_img);
LV_IMG_DECLARE(delete_img);
LV_IMG_DECLARE(pause_img);
LV_IMG_DECLARE(resume);
LV_IMG_DECLARE(cancel);
LV_IMG_DECLARE(emergency);
LV_IMG_DECLARE(back);
LV_IMG_DECLARE(spoolman_img);

double pi() { return std::atan(1)*4; }

PrintStatusPanel::PrintStatusPanel(KWebSocketClient &websocket_client,
				   std::mutex &lock,
				   lv_obj_t *mini_parent)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , finetune_panel(websocket_client, lock)
  , zoffset_panel(websocket_client, lock)
  , exclude_object_panel(websocket_client, lock)
  , mini_print_status(mini_parent, &PrintStatusPanel::_handle_callback, this)
  , status_cont(lv_obj_create(lv_scr_act()))
  , buttons_cont(lv_obj_create(status_cont))
  , finetune_btn(buttons_cont, &fine_tune_img, "Fine Tune", &PrintStatusPanel::_handle_callback, this)
  , objects_btn(buttons_cont, &delete_img, "Objects", &PrintStatusPanel::_handle_callback, this)
  , pause_btn(buttons_cont, &pause_img, "Pause", &PrintStatusPanel::_handle_callback, this)
  , resume_btn(buttons_cont, &resume, "Resume", &PrintStatusPanel::_handle_callback, this)
  , cancel_btn(buttons_cont, &cancel, "Cancel", &PrintStatusPanel::_handle_callback, this)
  , emergency_btn(buttons_cont, &emergency, "Stop", &PrintStatusPanel::_handle_callback, this,
		  "Do you want to emergency stop?",
		  [&websocket_client]() {
		    spdlog::debug("emergency stop pressed");
		    websocket_client.send_jsonrpc("printer.emergency_stop");
		  })
  , back_btn(buttons_cont, &back, "Back", &PrintStatusPanel::_handle_callback, this)
  , thumbnail_cont(lv_obj_create(status_cont))
  , filename_label(lv_label_create(thumbnail_cont))
  , thumbnail(lv_img_create(thumbnail_cont))
  , pbar_cont(lv_obj_create(thumbnail_cont))
  , progress_bar(lv_bar_create(pbar_cont))
  , progress_label(lv_label_create(pbar_cont))
  , detail_cont(lv_obj_create(status_cont))
  , extruder_temp(detail_cont, &extruder, 100, "20")
  , bed_temp(detail_cont, &bed, 100, "21")
  , chamber_temp(detail_cont, &heater, 100, "22")
  , print_speed(detail_cont, &speed_up_img, 100, "0 mm/s")
  , z_offset(detail_cont, &home_z, 100, "0.0 mm")
  , flow_rate(detail_cont, &extrude, 100, "0.0 mm3/s")
  , layers(detail_cont, &layers_img, 100, "...")
  , mesh(detail_cont, &bedmesh_img, 100, "")
  , fan0(detail_cont, &fan, 100, "0%")
  , elapsed(detail_cont, &clock_img, 100, "0s")
  , time_left(detail_cont, &hourglass, 100, "...")
  , estimated_time_s(0)
  , filament_diameter(1.75) // XXX: check config
  , extruder_target(-1)
  , heater_bed_target(-1)
  , chamber_target(-1)
{
  lv_obj_move_background(status_cont);
  lv_obj_clear_flag(status_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(status_cont, LV_PCT(100), LV_PCT(100));

  static lv_coord_t grid_main_row_dsc_detail[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t grid_main_col_dsc_detail[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(detail_cont, grid_main_col_dsc_detail, grid_main_row_dsc_detail);

  lv_obj_clear_flag(detail_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(detail_cont, 0, 0);

  //detail containter row 1
  lv_obj_set_grid_cell(extruder_temp.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(bed_temp.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

  //detail containter row 2
  lv_obj_set_grid_cell(chamber_temp.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(print_speed.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);

  //detail containter row 3
  lv_obj_set_grid_cell(z_offset.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  lv_obj_set_grid_cell(flow_rate.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 2, 1);

  //detail containter row 4
  lv_obj_set_grid_cell(layers.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 3, 1);
  lv_obj_set_grid_cell(elapsed.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 3, 1);

  //detail containter row 5
  lv_obj_set_grid_cell(fan0.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 4, 1);
  lv_obj_set_grid_cell(time_left.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 4, 1);
  // lv_obj_set_grid_cell(fan2.get_container(), LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_START, 4, 1);

  static lv_coord_t grid_main_row_dsc[] = {LV_GRID_FR(1), LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
  static lv_coord_t grid_main_col_dsc[] = {LV_GRID_FR(4), LV_GRID_FR(5), LV_GRID_TEMPLATE_LAST};

  lv_obj_set_grid_dsc_array(status_cont, grid_main_col_dsc, grid_main_row_dsc);

  lv_obj_set_size(buttons_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_clear_flag(buttons_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(buttons_cont, 0, 0);
  lv_obj_set_flex_flow(buttons_cont, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(buttons_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_set_flex_grow(finetune_btn.get_container(), 1);
  lv_obj_set_flex_grow(objects_btn.get_container(), 1);
  lv_obj_set_flex_grow(pause_btn.get_container(), 1);
  lv_obj_set_flex_grow(resume_btn.get_container(), 1);
  lv_obj_set_flex_grow(cancel_btn.get_container(), 1);
  lv_obj_set_flex_grow(emergency_btn.get_container(), 1);
  lv_obj_set_flex_grow(back_btn.get_container(), 1);

  // Hidden until a print with labelled objects is active (see consume()).
  lv_obj_add_flag(objects_btn.get_container(), LV_OBJ_FLAG_HIDDEN);

  lv_obj_set_style_pad_all(pbar_cont, 0, 0);
  lv_obj_set_size(pbar_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_clear_flag(pbar_cont, LV_OBJ_FLAG_SCROLLABLE);

  auto hscale = (double)lv_disp_get_physical_ver_res(NULL) / 480.0;

  lv_obj_set_size(progress_bar, LV_PCT(100), 20 * hscale);
  lv_bar_set_value(progress_bar, 0, LV_ANIM_OFF);

  lv_label_set_text(progress_label, "0%");
  lv_obj_center(progress_label);

  lv_obj_set_flex_flow(thumbnail_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(thumbnail_cont, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_size(thumbnail_cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(thumbnail_cont, 0, 0);
  lv_obj_clear_flag(thumbnail_cont, LV_OBJ_FLAG_SCROLLABLE);

  // Filename label: between thumbnail and progress bar. lv_label_create defaults
  // to no width, so set a percent width + DOT long-mode so a 60-char gcode name
  // truncates instead of overflowing the column. Move to index 1 (after
  // thumbnail, before pbar_cont) so the column reads top-to-bottom:
  // thumbnail / filename / progress bar.
  lv_obj_set_width(filename_label, LV_PCT(100));
  lv_label_set_long_mode(filename_label, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(filename_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(filename_label, "");
  lv_obj_move_to_index(filename_label, 1);

  // row 1
  lv_obj_set_grid_cell(thumbnail_cont, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(detail_cont, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

  //row 2
  lv_obj_set_grid_cell(buttons_cont, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 1, 1);


  if (ui::modern()) {
    /* Vertical: tarjeta con anillo de progreso, tarjeta de datos y botones anchos. */
    const lv_color_t card_bg = lv_color_hex(TC_CARD), card_bd = lv_color_hex(TC_BORDER);
    auto style_card = [&](lv_obj_t *o) {
      lv_obj_set_style_bg_color(o, card_bg, 0);
      lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
      lv_obj_set_style_radius(o, 16, 0);
      lv_obj_set_style_border_width(o, 1, 0);
      lv_obj_set_style_border_color(o, card_bd, 0);
    };
    lv_obj_set_style_pad_all(status_cont, 6, 0);
    lv_obj_set_style_pad_row(status_cont, 6, 0);
    lv_obj_set_flex_flow(status_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(status_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_move_to_index(thumbnail_cont, 0);
    lv_obj_move_to_index(detail_cont, 1);
    lv_obj_move_to_index(buttons_cont, 2);

    // --- tarjeta superior: "Printing" + nombre + anillo ---
    lv_obj_set_width(thumbnail_cont, LV_PCT(100));
    style_card(thumbnail_cont);
    lv_obj_set_style_pad_all(thumbnail_cont, 8, 0);
    lv_obj_set_style_pad_row(thumbnail_cont, 4, 0);
    lv_obj_set_flex_align(thumbnail_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(thumbnail, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(pbar_cont, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *head = lv_obj_create(thumbnail_cont);
    lv_obj_remove_style_all(head);
    lv_obj_clear_flag(head, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    runout_chip = lv_obj_create(head);
    lv_obj_remove_style_all(runout_chip);
    lv_obj_clear_flag(runout_chip, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(runout_chip, LV_SIZE_CONTENT, 26);
    lv_obj_set_ext_click_area(runout_chip, 8);   // se puede tocar entero, no solo el interruptor
    lv_obj_set_style_pad_column(runout_chip, 6, 0);
    lv_obj_set_flex_flow(runout_chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(runout_chip, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    runout_icon = lv_img_create(runout_chip);
    lv_img_set_src(runout_icon, &spoolman_img);
    lv_img_set_size_mode(runout_icon, LV_IMG_SIZE_MODE_REAL);
    lv_img_set_zoom(runout_icon, (uint16_t)(ui::px(18) * 256 / spoolman_img.header.w));
    lv_obj_set_style_img_recolor_opa(runout_icon, LV_OPA_COVER, 0);
    pui_label(runout_chip, "Pause on runout", &lv_font_montserrat_12, TC_TITLE);
    runout_sw = lv_switch_create(runout_chip);
    lv_obj_set_size(runout_sw, 34, 18);
    lv_obj_clear_flag(runout_sw, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(runout_chip, [](lv_event_t *e) {
      auto *self = (PrintStatusPanel *)lv_event_get_user_data(e);
      FilamentSensors::set_pause(self->ws, !FilamentSensors::pause_on(), []() {});
    }, LV_EVENT_CLICKED, this);
    FilamentSensors::on_change([this]() { refresh_runout(); });

    printing_lbl = lv_label_create(head);
    lv_obj_set_flex_grow(printing_lbl, 1);
    lv_label_set_long_mode(printing_lbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(printing_lbl, "Printing:");
    lv_obj_set_style_text_font(printing_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(printing_lbl, lv_color_hex(TC_MUTED), 0);
    lv_obj_move_to_index(head, 0);
    lv_obj_set_style_text_font(filename_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(filename_label, lv_color_hex(TC_WHITE), 0);

    progress_arc = lv_arc_create(thumbnail_cont);
    lv_obj_set_size(progress_arc, 124, 124);
    lv_arc_set_rotation(progress_arc, 270);
    lv_arc_set_bg_angles(progress_arc, 0, 360);
    lv_arc_set_range(progress_arc, 0, 100);
    lv_arc_set_value(progress_arc, 0);
    lv_obj_remove_style(progress_arc, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(progress_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(progress_arc, 11, LV_PART_MAIN);
    lv_obj_set_style_arc_width(progress_arc, 11, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(progress_arc, lv_color_hex(TC_BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_color(progress_arc, lv_color_hex(TC_ACCENT), LV_PART_INDICATOR);
    lv_obj_move_to_index(filename_label, 1);
    lv_obj_move_to_index(progress_arc, 2);
    lv_obj_set_parent(progress_label, progress_arc);
    lv_obj_set_style_text_font(progress_label, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(progress_label, lv_color_hex(TC_WHITE), 0);
    lv_obj_center(progress_label);

    // --- tarjeta de datos: 2 columnas x 5 filas, sin bordes ---
    lv_obj_set_width(detail_cont, LV_PCT(100));
    lv_obj_set_height(detail_cont, 174);
    // lo que se puede cambiar va en las tres primeras filas, mas altas y con color
    static lv_coord_t m_row[] = {LV_GRID_FR(3), LV_GRID_FR(3), LV_GRID_FR(3), LV_GRID_FR(2), LV_GRID_FR(2), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t m_col[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(detail_cont, m_col, m_row);
    lv_obj_set_style_pad_row(detail_cont, 4, 0);
    style_card(detail_cont);
    lv_obj_set_style_pad_all(detail_cont, 6, 0);
    lv_obj_set_style_pad_column(detail_cont, 8, 0);
    ImageLabel *metrics[] = {&extruder_temp, &bed_temp, &chamber_temp, &print_speed, &z_offset,
                             &flow_rate, &layers, &mesh, &elapsed, &fan0, &time_left};
    for (ImageLabel *m : metrics) {
      lv_obj_t *c = m->get_container();
      lv_obj_set_style_border_width(c, 0, 0);
      lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
      lv_obj_set_style_pad_ver(c, 0, 0);
      lv_obj_set_style_text_font(c, &lv_font_montserrat_14, 0);
      lv_obj_t *im = lv_obj_get_child(c, 0);
      const lv_img_dsc_t *dsc = (const lv_img_dsc_t *)lv_img_get_src(im);
      uint16_t z = (dsc && dsc->header.w > 0) ? (uint16_t)(ui::px(16) * 256 / dsc->header.w) : 136;
      lv_img_set_size_mode(im, LV_IMG_SIZE_MODE_REAL);
      lv_img_set_zoom(im, z);
      lv_obj_align(im, LV_ALIGN_LEFT_MID, 0, 0);
      lv_obj_set_style_img_recolor(im, lv_color_hex(TC_TEXT2), 0);
      lv_obj_set_style_img_recolor_opa(im, LV_OPA_COVER, 0);
    }

    struct Tap { ImageLabel *m; uint32_t color; int col, row; };
    const Tap taps[] = {{&extruder_temp, TC_ORANGE, 0, 0}, {&bed_temp, TC_PURPLE, 1, 0},
                        {&print_speed, TC_ACCENT, 0, 1}, {&flow_rate, TC_WARN, 1, 1},
                        {&fan0, TC_TEAL, 0, 2}, {&z_offset, TC_CYAN, 1, 2},
                        {&mesh, TC_ACCENT, 1, 3}};
    for (const Tap &t : taps) {
      lv_obj_t *c = t.m->get_container();
      lv_obj_set_grid_cell(c, LV_GRID_ALIGN_STRETCH, t.col, 1, LV_GRID_ALIGN_STRETCH, t.row, 1);
      lv_obj_set_style_radius(c, 10, 0);
      lv_obj_set_style_pad_hor(c, 8, 0);
      lv_obj_set_style_bg_color(c, lv_color_hex(TC_BTN_NEUTRAL), 0);
      lv_obj_set_style_bg_opa(c, LV_OPA_70, 0);
      lv_obj_set_style_bg_opa(c, LV_OPA_COVER, LV_STATE_PRESSED);
      lv_obj_set_style_img_recolor(lv_obj_get_child(c, 0), lv_color_hex(t.color), 0);
      if (t.m == &z_offset) {   // la Z solo se ve; se cambia desde Tune
        lv_obj_clear_flag(c, LV_OBJ_FLAG_CLICKABLE);
        continue;
      }
      lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_add_event_cb(c, &PrintStatusPanel::_handle_callback, LV_EVENT_CLICKED, this);
    }
    lv_obj_t *ml = lv_obj_get_child(mesh.get_container(), 1);   // un nombre largo no pisa el icono
    lv_obj_set_width(ml, LV_PCT(78));
    lv_label_set_long_mode(ml, LV_LABEL_LONG_DOT);
    (lv_obj_set_height)(ml, ui::font(&lv_font_montserrat_14)->line_height);
    lv_obj_set_style_text_align(ml, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_grid_cell(chamber_temp.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 3, 1);
    lv_obj_set_grid_cell(layers.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 3, 1);
    lv_obj_set_grid_cell(elapsed.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 4, 1);

    // bobina puesta: aro de su color, en la esquina de la tarjeta del anillo
    spool_btn = lv_btn_create(thumbnail_cont);
    lv_obj_add_flag(spool_btn, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(spool_btn, 50, 50);
    lv_obj_align(spool_btn, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_set_style_radius(spool_btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(spool_btn, 0, 0);
    lv_obj_set_style_pad_all(spool_btn, 0, 0);
    lv_obj_set_style_bg_color(spool_btn, lv_color_hex(TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_border_width(spool_btn, 4, 0);
    lv_obj_set_style_border_color(spool_btn, lv_color_hex(TC_BORDER), 0);
    lv_obj_t *sic = lv_img_create(spool_btn);
    lv_img_set_src(sic, &spoolman_img);
    lv_img_set_size_mode(sic, LV_IMG_SIZE_MODE_REAL);
    lv_img_set_zoom(sic, (uint16_t)(24 * 256 / spoolman_img.header.w));
    lv_obj_set_style_img_recolor(sic, lv_color_hex(TC_TITLE), 0);
    lv_obj_set_style_img_recolor_opa(sic, LV_OPA_COVER, 0);
    lv_obj_center(sic);
    lv_obj_add_event_cb(spool_btn, &PrintStatusPanel::_handle_callback, LV_EVENT_CLICKED, this);

    // --- botones: fila 1 Pause/Resume + Cancel, fila 2 resto ---
    lv_obj_set_size(buttons_cont, LV_PCT(100), 2 * 44 + 6);
    lv_obj_set_flex_flow(buttons_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(buttons_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(buttons_cont, 6, 0);
    auto make_row = [&]() {
      lv_obj_t *r = lv_obj_create(buttons_cont);
      lv_obj_remove_style_all(r);
      lv_obj_set_size(r, LV_PCT(100), 44);
      lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
      lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(r, 6, 0);
      lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
      return r;
    };
    lv_obj_t *row1 = make_row();
    lv_obj_t *row2 = make_row();

    pause_btn.set_text(LV_SYMBOL_PAUSE "  Pause");
    resume_btn.set_text(LV_SYMBOL_PLAY "  Resume");
    cancel_btn.set_text(LV_SYMBOL_STOP "  Cancel");
    emergency_btn.set_text("STOP");
    finetune_btn.set_text("Tune");
    pause_btn.set_accent(lv_color_hex(TC_TEXT2));
    resume_btn.set_accent(lv_color_hex(TC_OK));
    cancel_btn.set_accent(lv_color_hex(TC_ORANGE));   // el rojo, solo para la parada de emergencia
    ButtonContainer *top[] = {&pause_btn, &resume_btn, &cancel_btn};
    for (ButtonContainer *b : top) {
      b->make_wide(NULL, 0);
      lv_obj_set_parent(b->get_container(), row1);
      lv_obj_set_size(b->get_container(), LV_PCT(48), 44);
      lv_obj_set_flex_grow(b->get_container(), 0);
    }
    ButtonContainer *rest[] = {&finetune_btn, &objects_btn, &emergency_btn, &back_btn};
    for (ButtonContainer *b : rest) {
      b->make_wide(NULL, b == &emergency_btn ? 22 : 0);
      lv_obj_set_parent(b->get_container(), row2);
      lv_obj_set_style_pad_hor(b->get_container(), 2, 0);
      lv_obj_set_size(b->get_container(), 10, 44);
      lv_obj_set_flex_grow(b->get_container(), b == &emergency_btn ? 4 : 3);   // STOP lleva icono
    }
    {   // Objects se usa poco: amarillo apagado sobre gris
      const lv_color_t y = lv_color_hex(TC_WARN), g = lv_color_hex(TC_TEXT2);
      lv_obj_set_style_bg_color(objects_btn.get_container(), lv_color_hex(TC_CARD), 0);
      lv_obj_set_style_border_color(objects_btn.get_container(), lv_color_mix(y, lv_color_hex(TC_BORDER), 50), 0);
      lv_obj_set_style_text_color(objects_btn.get_label(), lv_color_mix(y, g, 120), 0);
    }
    lv_obj_set_style_pad_column(emergency_btn.get_container(), 4, 0);
    lv_obj_set_style_bg_color(emergency_btn.get_container(), lv_color_hex(TC_DANGER_DARK), 0);   // como el STOP de la barra
    lv_obj_set_style_border_color(emergency_btn.get_container(), lv_color_hex(TC_DANGER), 0);
    lv_obj_set_style_img_recolor(emergency_btn.get_button(), lv_color_white(), 0);
    lv_obj_set_style_text_color(emergency_btn.get_label(), lv_color_white(), 0);
    emergency_btn.make_compact(24, 100);   // icono entero, sin recortar
    fit_btn_font();
  }

  if (ui::landscape()) {
    /* Horizontal: progreso y datos lado a lado; todos los botones en una fila abajo */
    static lv_coord_t l_col[] = {LV_GRID_FR(4), LV_GRID_FR(5), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t l_row[] = {LV_GRID_FR(1), 54, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(status_cont, l_col, l_row);
    lv_obj_set_style_pad_all(status_cont, 8, 0);
    lv_obj_set_style_pad_gap(status_cont, 8, 0);
    lv_obj_set_grid_cell(thumbnail_cont, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(detail_cont, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(buttons_cont, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_flex_flow(buttons_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(buttons_cont, 6, 0);
    lv_obj_t *r1 = lv_obj_get_parent(pause_btn.get_container()), *r2 = lv_obj_get_parent(back_btn.get_container());
    lv_obj_set_size(r1, LV_PCT(38), 54);
    lv_obj_set_size(r2, 10, 54);
    lv_obj_set_flex_grow(r2, 1);
    for (ButtonContainer *b : {&pause_btn, &resume_btn, &cancel_btn, &finetune_btn, &objects_btn, &emergency_btn, &back_btn})
      lv_obj_set_height(b->get_container(), 54);
    lv_obj_set_flex_align(thumbnail_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(thumbnail_cont, 12, 0);
    lv_obj_set_size(progress_arc, std::min(170, ui::height() - 160), std::min(170, ui::height() - 160));
    lv_obj_set_style_arc_width(progress_arc, 14, LV_PART_MAIN);
    lv_obj_set_style_arc_width(progress_arc, 14, LV_PART_INDICATOR);
    lv_obj_set_style_text_font(progress_label, &lv_font_montserrat_32, 0);
  }
  refresh_runout();

  // ---- completion overlay (own full-screen layer, shown by show_completion) ----
  complete_cont = lv_obj_create(lv_scr_act());
  lv_obj_move_background(complete_cont);
  lv_obj_set_size(complete_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(complete_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(complete_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(complete_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(complete_cont, 12, 0);

  complete_title = lv_label_create(complete_cont);
  lv_obj_set_style_text_font(complete_title, &lv_font_montserrat_22, 0);
  lv_obj_set_style_text_align(complete_title, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(complete_title, "");

  complete_file = lv_label_create(complete_cont);
  lv_obj_set_width(complete_file, LV_PCT(80));
  lv_label_set_long_mode(complete_file, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(complete_file, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(complete_file, &lv_font_montserrat_18, 0);
  lv_label_set_text(complete_file, "");

  complete_stats = lv_label_create(complete_cont);
  lv_obj_set_style_text_align(complete_stats, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(complete_stats, lv_color_hex(TC_TEXT2), 0);
  lv_label_set_text(complete_stats, "");

  complete_z = pui_label(complete_cont, "", &lv_font_montserrat_14, TC_WARN);
  lv_obj_set_width(complete_z, LV_PCT(90));
  lv_label_set_long_mode(complete_z, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(complete_z, LV_TEXT_ALIGN_CENTER, 0);

  // Print again | Save Z (solo si se ha cambiado) | Home
  lv_obj_t *row = lv_obj_create(complete_cont);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_PCT(94), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_top(row, 8, 0);
  lv_obj_set_style_pad_gap(row, 10, 0);
  lv_obj_set_flex_flow(row, ui::landscape() ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
  auto add = [this, row](const char *txt, uint32_t bg, uint32_t fg) {
    lv_obj_t *b = lv_btn_create(row);
    lv_obj_set_height(b, 50);
    if (ui::landscape()) lv_obj_set_flex_grow(b, 1);
    else lv_obj_set_width(b, LV_PCT(100));
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_hor(b, 4, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
    lv_obj_center(pui_label(b, txt, &lv_font_montserrat_16, fg));
    lv_obj_add_event_cb(b, &PrintStatusPanel::_handle_callback, LV_EVENT_CLICKED, this);
    return b;
  };
  complete_again_btn = add(LV_SYMBOL_REFRESH "  Print again", TC_BTN_NEUTRAL, TC_TITLE);
  complete_z_btn = add(LV_SYMBOL_SAVE "  Save Z offset", TC_WARN, 0x101010);
  complete_done_btn = add(LV_SYMBOL_HOME "  Home", TC_BTN_PRIMARY, TC_WHITE);
  z_refresh();

  ws.register_notify_update(this);
  FilamentRunoutPanel::on_resume_reply = [this]() {
    std::lock_guard<std::mutex> lock(lv_lock);
    refresh_resume();
  };

  // Klipper se para o se reinicia: el ajuste se ha perdido, no hay nada que guardar
  for (const char *m : {"notify_klippy_shutdown", "notify_klippy_disconnected"})
    ws.register_method_callback(m, "PrintStatusPanel", [this](json &) {
      std::lock_guard<std::mutex> lock(lv_lock);
      z_track = false;
      z_resumed = false;
      z_forget();
      end_resuming(false);
    });

  ws.register_method_callback("notify_gcode_response", "PrintStatusPanel", [this](json &j) {
    auto &l = j["/params/0"_json_pointer];
    if (l.is_string()) on_plr(l.template get<std::string>());
  });
}

void PrintStatusPanel::refresh_runout() {
  if (runout_chip == NULL) return;
  const bool on = FilamentSensors::can_pause() && !resuming;   // reanudando, el texto necesita el sitio
  if (on) lv_obj_clear_flag(runout_chip, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(runout_chip, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_text_align(printing_lbl, on ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_CENTER, 0);
  // el anillo cede lo que ocupa la fila, y si no cabe todo, "Printing:" sobra
  const lv_coord_t arc = ui::landscape() ? std::min(170, ui::height() - (on ? 184 : 160)) : on ? 112 : 124;
  lv_obj_set_size(progress_arc, arc, arc);
  // en horizontal, la fila arriba y separada del nombre
  lv_obj_set_style_pad_bottom(lv_obj_get_parent(runout_chip), !on || !ui::landscape() ? 0 : ui::height() >= 400 ? 36 : 10, 0);
  if (on && ui::landscape() && ui::width() < 560) lv_obj_add_flag(printing_lbl, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(printing_lbl, LV_OBJ_FLAG_HIDDEN);
  if (!on) return;
  lv_obj_set_style_img_recolor(runout_icon, lv_color_hex(FilamentSensors::filament_ok() ? TC_OK : TC_DANGER), 0);
  if (FilamentSensors::pause_on()) lv_obj_add_state(runout_sw, LV_STATE_CHECKED);
  else lv_obj_clear_state(runout_sw, LV_STATE_CHECKED);
}

/* Los mensajes de PLR_REANUDAR (recuperacion.cfg) dicen por donde va, se lance
 * desde aqui, desde el aviso o desde Mainsail. */
void PrintStatusPanel::on_plr(const std::string &line) {
  const bool start = line.find("PLR: calentando") != std::string::npos;
  std::lock_guard<std::mutex> lock(lv_lock);
  if (!start && !resuming) return;
  auto phase = [this](const char *t) { if (printing_lbl) lv_label_set_text(printing_lbl, t); };

  if (start) {
    resuming = true;
    refresh_runout();
    lv_obj_move_background(complete_cont);
    reset();
    pause_btn.disable();   // aun no hay nada que pausar
    phase("Resuming, heating:");
    mini_print_status.show();
    foreground();
    json q = {{"objects", {{"gcode_macro _PLR_DATOS", json::array({"archivo"})}}}};
    ws.send_jsonrpc("printer.objects.query", q, [this](json &d) {
      auto &f = d["/result/status/gcode_macro _PLR_DATOS/archivo"_json_pointer];
      if (!f.is_string()) return;
      const std::string name = f.template get<std::string>();
      std::lock_guard<std::mutex> lock(lv_lock);
      if (!resuming) return;
      lv_label_set_text(filename_label, name.c_str());
      json p = {{"filename", name}};
      ws.send_jsonrpc("server.files.metadata", p, [name, this](json &m) { handle_metadata(name, m); });
    });
  } else if (line.find("PLR: esperando") != std::string::npos) {
    phase("Resuming, softening nozzle:");
  } else if (line.find("PLR: Z real") != std::string::npos) {
    phase("Resuming, homing X/Y:");
  } else if (line.find("PLR: sigo") != std::string::npos) {
    z_resumed = true;
    end_resuming(true);
  } else if (line.rfind("!!", 0) == 0) {
    end_resuming(false);
  }
}

/* Capas a la izquierda y malla a la derecha; sin mallas guardadas, las capas ocupan la fila.
 * shortcut: con sensor de camara no queda sitio y la malla no sale; si hace falta, otra fila. */
void PrintStatusPanel::refresh_mesh() {
  const bool on = !has_chamber && MeshPick::any();
  lv_obj_t *c = mesh.get_container();
  if (on) lv_obj_clear_flag(c, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(c, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_grid_cell(layers.get_container(), LV_GRID_ALIGN_STRETCH, has_chamber ? 1 : 0, has_chamber || on ? 1 : 2, LV_GRID_ALIGN_STRETCH, 3, 1);
  if (!on) return;
  const std::string next = MeshPick::next(), now = MeshPick::active();
  // en ambar: la elegida para la siguiente, no la de esta impresion
  lv_obj_set_style_text_color(lv_obj_get_child(mesh.get_container(), 1), lv_color_hex(next.empty() ? TC_TITLE : TC_WARN), 0);
  mesh.update_label(!next.empty() ? next.c_str() : now.empty() ? "No mesh" : now.c_str());
}

void PrintStatusPanel::refresh_resume() {
  if (!KUtils::is_paused()) return;
  const bool busy = FilamentRunoutPanel::resuming();
  if (busy == (lv_obj_has_state(resume_btn.get_container(), LV_STATE_DISABLED))) return;
  resume_btn.set_text(busy ? "Heating..." : LV_SYMBOL_PLAY "  Resume");
  if (busy) resume_btn.disable();
  else resume_btn.enable();
  if (printing_lbl) lv_label_set_text(printing_lbl, busy ? "Resuming, heating:" : "Paused:");
}

void PrintStatusPanel::end_resuming(bool ok) {
  if (!resuming) return;
  resuming = false;
  refresh_runout();
  pause_btn.enable();
  if (printing_lbl) lv_label_set_text(printing_lbl, "Printing:");
  if (ok) return;
  mini_print_status.hide();
  background();
}

PrintStatusPanel::~PrintStatusPanel() {
  if (status_cont != NULL) {
    lv_obj_del(status_cont);
    status_cont = NULL;
  }

  ws.unregister_notify_update(this);
}

void PrintStatusPanel::foreground() {
  // populate();
  refresh_runout();
  lv_obj_move_foreground(status_cont);
}

void PrintStatusPanel::background() {
  lv_obj_move_background(status_cont);
}

void PrintStatusPanel::show_completion(const std::string &state) {
  State *s = State::get_instance();
  bool ok = (state == "complete");
  spdlog::info("print ended: {} ({})", state, last_file);

  const ZTest::Kind test = ZTest::kind(last_file);
  if (ZTest::save_accepted()) {   // "Looks good": la ha parado para guardar
    lv_obj_move_background(status_cont);
    zoffset_panel.background();
    z_forget();
    return;
  }
  if (ok && test != ZTest::NONE) {   // la prueba de Z pregunta ella, y guarda ella
    lv_obj_move_background(status_cont);
    z_forget();
    ZTest::finished(test);
    return;
  }

  lv_label_set_text(complete_title, ok ? LV_SYMBOL_OK "  Print complete"
                                       : state == "error" ? LV_SYMBOL_WARNING "  Print failed"
                                       : LV_SYMBOL_CLOSE "  Print cancelled");
  lv_obj_set_style_text_color(complete_title,
    ok ? lv_palette_main(LV_PALETTE_GREEN) : lv_palette_main(LV_PALETTE_RED), 0);

  lv_label_set_text(complete_file, test != ZTest::NONE ? "Z test print" : last_file.c_str());
  // el cuadro repetido cuenta con lo que ya habia hecho la prueba: no vale suelto
  if (last_file.empty() || test == ZTest::SQUARE) lv_obj_add_flag(complete_again_btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(complete_again_btn, LV_OBJ_FLAG_HIDDEN);

  std::string stats;
  auto dur = s->get_data("/printer_state/print_stats/print_duration"_json_pointer);
  if (dur.is_number() && dur.template get<double>() >= 1) {
    int t = (int)dur.template get<double>();
    int h = t / 3600, m = (t % 3600) / 60, sec = t % 60;
    stats = h > 0 ? fmt::format("Time  {}h {:02d}m", h, m)
                  : fmt::format("Time  {}m {:02d}s", m, sec);
  }
  auto fil = s->get_data("/printer_state/print_stats/filament_used"_json_pointer);
  if (fil.is_number() && fil.template get<double>() >= 1) {
    stats += fmt::format("     Filament  {:.2f} m", fil.template get<double>() / 1000.0);
  }
  lv_label_set_text(complete_stats, stats.c_str());

  lv_obj_move_background(status_cont);
  lv_obj_clear_flag(complete_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(complete_cont);
}

/* Con lv_lock. Mira si la Z se cambia durante la impresion. */
void PrintStatusPanel::track_z(json &j) {
  auto &st = j["/params/0/print_stats/state"_json_pointer];
  const std::string s = st.is_string() ? st.template get<std::string>() : "";
  const bool active = s == "printing" || s == "paused";

  if (active && !z_track) {
    z_track = true;
    z_file_pos = -1.0;
    // Tras un corte, PLR_REANUDAR repone el ajuste que habia: sigue sin guardar
    z_fixed = z_resumed;
    if (z_resumed) z_start = 0.0;
    z_resumed = false;
    z_forget();
  }

  if (z_track && !z_fixed) {
    // Hasta que acaba la macro de inicio, lo que cambie la Z no es del usuario,
    // salvo lo que se toque en la pantalla.
    z_start = ZSave::current() - (ZSave::by_screen() - z_screen0);
    // lo que quedo sin guardar de la anterior tambien cuenta como cambio
    if (ZSave::is_zero(z_start - z_left)) z_start = z_left0;
    State *d = State::get_instance();
    auto dur = d->get_data("/printer_state/print_stats/print_duration"_json_pointer);
    auto pos = d->get_data("/printer_state/virtual_sdcard/file_position"_json_pointer);
    if (dur.is_number() && dur.template get<double>() > 0) {   // ya ha salido filamento
      // puede ser la purga de la propia macro: el archivo no avanza hasta que termina
      const double p = pos.is_number() ? pos.template get<double>() : 0.0;
      if (z_file_pos < 0) z_file_pos = p;
      else if (p != z_file_pos) z_fixed = true;
    }
  }

  if (!s.empty() && !active && z_track) {
    z_track = false;
    z_left = ZSave::current();
    z_left0 = z_start;
    z_screen0 = ZSave::by_screen();
    ask_save_z();
  } else if (z_unsaved && !j["/params/0/gcode_move/homing_origin"_json_pointer].is_null()) {
    if (ZSave::is_zero(ZSave::current())) z_forget();
    else z_refresh();
  }
}

/* El aviso y el boton de guardar la Z, en la pantalla de fin de impresion */
void PrintStatusPanel::z_refresh() {
  for (lv_obj_t *o : {complete_z, complete_z_btn}) {
    if (z_unsaved) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
  if (z_unsaved)
    lv_label_set_text(complete_z, fmt::format("Z offset changed: before {:.3f}, now {:.3f} mm.\nNot saved yet. Saving restarts Klipper.",
      ZSave::is_zero(z_start) ? 0.0 : z_start, ZSave::current()).c_str());
}

void PrintStatusPanel::z_forget() {
  z_unsaved = false;
  z_refresh();
}

void PrintStatusPanel::ask_save_z() {
  const double z = ZSave::current();
  spdlog::info("print ended, z offset {:.3f} -> {:.3f}", z_start, z);
  if (ZSave::is_zero(z - z_start) || ZSave::is_zero(z)) return;   // a 0 ya es lo guardado
  if (ZSave::auto_saved() || ZSave::script().empty() || KUtils::is_printer_stopped()) return;
  z_unsaved = true;
  z_refresh();
}

void PrintStatusPanel::reset() {
  lv_bar_set_value(progress_bar, 0, LV_ANIM_OFF);
  if (progress_arc) lv_arc_set_value(progress_arc, 0);
  lv_label_set_text(progress_label, "0%");
  print_speed.update_label("0 mm/s");
  flow_rate.update_label("0.0 mm3/s");
  elapsed.update_label("0s");
  time_left.update_label("...");
  estimated_time_s = 0;
  current_progress = 0.0;
  current_filament_used = 0.0;
  lv_label_set_text(filename_label, "");

  auto v = State::get_instance()
    ->get_data("/printer_state/configfile/config/extruder/filament_diameter"_json_pointer);
  filament_diameter = v.is_null() ? 1.750 : std::stod(v.template get<std::string>());
  extruder_target = -1;
  heater_bed_target = -1;

  // free src
  lv_img_set_src(thumbnail, NULL);
  // hack to color in empty space.
  ((lv_img_t*)thumbnail)->src_type = LV_IMG_SRC_SYMBOL;

  mini_print_status.reset();
}

void PrintStatusPanel::init(json &fans) {
  // sin camara no hay temperatura que ensenar: Layers comparte la fila con la malla
  if (ui::modern()) {
    State *st = State::get_instance();
    bool chamber = !st->get_data("/printer_state/temperature_sensor chamber_temp"_json_pointer).is_null();
    json sensors = st->get_display_sensors();
    for (auto &i : sensors.items())
      if (i.value().contains("display_name") && i.value()["display_name"] == "Chamber") chamber = true;
    has_chamber = chamber;
    if (chamber) lv_obj_clear_flag(chamber_temp.get_container(), LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(chamber_temp.get_container(), LV_OBJ_FLAG_HIDDEN);
    refresh_mesh();
  }

  fan_speeds.clear();
  std::vector<std::string> values;
  for (auto &f : fans.items()) {
    std::string fan_name = f.key();

    auto fan_value = State::get_instance()
      ->get_data(json::json_pointer(fmt::format("/printer_state/{}/value", fan_name)));
    if (!fan_value.is_null()) {
      int v = static_cast<int>(fan_value.template get<double>() * 100);
      fan_speeds.insert({fan_name, v});
      values.push_back(fmt::format("{}%", v));
    }

    fan_value = State::get_instance()
      ->get_data(json::json_pointer(fmt::format("/printer_state/{}/speed", fan_name)));
    if (!fan_value.is_null()) {
      int v = static_cast<int>(fan_value.template get<double>() * 100);
      fan_speeds.insert({fan_name, v});
      values.push_back(fmt::format("{}%", v));
    }
  }

  fan0.update_label(fmt::format("{}", fmt::join(values, ", ")).c_str());

  reset();
  populate();
  json pstat_state = State::get_instance()
    ->get_data("/printer_state/print_stats/state"_json_pointer);
  if (!pstat_state.is_null()) {
    auto pstatus = pstat_state.template get<std::string>();
    // Overlay rides over Homing/Extrude, so show it only while actively
    // printing; when paused swap it for the small chip; when idle hide both.
    if (pstatus == "paused") {
      mini_print_status.hide();
      mini_print_status.show_chip();
    } else if (pstatus != "printing") {
      mini_print_status.hide();
      mini_print_status.hide_chip();
    } else {
      mini_print_status.hide_chip();
    }
    mini_print_status.update_status(pstatus);
    last_print_state = pstatus;
    z_track = pstatus == "printing" || pstatus == "paused";
  } else {
    mini_print_status.show();
    z_track = false;
  }
  z_forget();   // tras un reinicio de Klipper el ajuste vuelve a 0
  // GuppyV se acaba de abrir: lo que haya puesto esta sin guardar
  z_fixed = z_track;
  z_start = 0.0;
  z_left = ZSave::current();
  z_left0 = 0.0;
  z_screen0 = ZSave::by_screen();
  zoffset_panel.refresh();
  finetune_panel.refresh();
  MeshPick::apply_next();

}

void PrintStatusPanel::populate() {
  State* s = State::get_instance();
  json printfile = s->get_data("/printer_state/print_stats/filename"_json_pointer);
  if (!printfile.is_null()) {
    const std::string fname = printfile.template get<std::string>();
    if (fname.length() > 0) {
      last_file = fname;
      lv_label_set_text(filename_label, fname.c_str());
      json fname_input = {{"filename", fname }};
      ws.send_jsonrpc("server.files.metadata", fname_input,
		      [fname, this](json &d) { this->handle_metadata(fname, d); });

      mini_print_status.show();
    }
  }

  auto pstate = s->get_data("/printer_state/print_stats/state"_json_pointer);
  const bool paused_now = !pstate.is_null() && pstate.template get<std::string>() == "paused";
  if (printing_lbl) lv_label_set_text(printing_lbl, paused_now ? "Paused:" : "Printing:");
  if (paused_now) {
    lv_obj_clear_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  }

  // progress percentage
  auto v = s->get_data("/printer_state/virtual_sdcard/progress"_json_pointer);
  if (!v.is_null()) {
    current_progress = v.template get<double>();
    int new_value = static_cast<int>(current_progress * 100);
    lv_bar_set_value(progress_bar, new_value, LV_ANIM_ON);
    if (progress_arc) lv_arc_set_value(progress_arc, new_value);
    lv_label_set_text(progress_label, fmt::format("{}%", new_value).c_str());
    mini_print_status.update_progress(new_value);
  }

  v = s->get_data(
      "/printer_state/gcode_move/homing_origin/2"_json_pointer);
  if (!v.is_null()) {
    z_offset.update_label(fmt::format("{:.5} mm", v.template get<double>()).c_str());
  }

  auto v_target = s->get_data("/printer_state/extruder/target"_json_pointer);
  if (!v_target.is_null()) extruder_target = v_target.template get<int>();

  v_target = s->get_data("/printer_state/heater_bed/target"_json_pointer);
  if (!v_target.is_null()) heater_bed_target = v_target.template get<int>();

  std::string chamber_id = "temperature_sensor chamber_temp";
  json display_sensors = s->get_display_sensors();
  for (auto& item : display_sensors.items()) {
    if (item.value().contains("display_name") && item.value()["display_name"] == "Chamber") {
      chamber_id = item.key();
      break;
    }
  }
  v_target = s->get_data(json::json_pointer(fmt::format("/printer_state/{}/target", chamber_id)));
  if (!v_target.is_null()) chamber_target = v_target.template get<int>();
}

void PrintStatusPanel::handle_metadata(const std::string &gcode_file, json &j) {
  auto eta = j["/result/estimated_time"_json_pointer];
  if (!eta.is_null()) {
    estimated_time_s = static_cast<uint32_t>(eta.template get<float>());
    spdlog::trace("updated eta {}", estimated_time_s);

    json v = State::get_instance()->get_data("/printer_state/print_stats/print_duration"_json_pointer);
    if (!v.is_null()) {
      uint32_t passed = static_cast<uint32_t>(v.template get<float>());
      spdlog::trace("updated time progress in handle metadata, passed {}", passed);

      std::lock_guard<std::mutex> lock(lv_lock);
      update_time_progress(passed);
    }
  }

  current_file = j["/result"_json_pointer];

  auto thumb_detail = KUtils::get_thumbnail(gcode_file, j);
  std::string fullpath = thumb_detail.first;
  if (fullpath.length() > 0) {
    spdlog::trace("thumb path: {}", fullpath);
    std::lock_guard<std::mutex> lock(lv_lock);
    const std::string img_path = "A:" + fullpath;

    lv_img_set_src(thumbnail, img_path.c_str());
    auto thumb_w = thumb_detail.second.first;
    auto thumb_h = thumb_detail.second.second;

    auto available_w = lv_obj_get_width(thumbnail_cont);
    auto available_h = lv_obj_get_height(thumbnail_cont) - lv_obj_get_height(pbar_cont) - lv_obj_get_style_pad_row(thumbnail_cont, LV_PART_MAIN);

    double scale_x = (double)available_w / (double)thumb_w;
    double scale_y = (double)available_h / (double)thumb_h;
    double scale = std::min(scale_x, scale_y);

    uint32_t lv_zoom = static_cast<uint32_t>(scale * 256.0);
    lv_img_set_pivot(thumbnail, thumb_w / 2, thumb_h);
    lv_img_set_zoom(thumbnail, lv_zoom);
    mini_print_status.update_img(img_path, thumb_detail.second.first);
  }
}


void PrintStatusPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);

  update_spool_btn();

  // Only surface the Exclude Objects button when the active print actually has
  // labelled objects - otherwise it just crowds the button row.
  auto objs = State::get_instance()->get_data("/printer_state/exclude_object/objects"_json_pointer);
  if (objs.is_array() && !objs.empty()) {
    lv_obj_clear_flag(objects_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(objects_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  }
  fit_btn_font();

  auto printfile = j["/params/0/print_stats/filename"_json_pointer];
  const bool has_file = printfile.is_string() && !printfile.template get<std::string>().empty();
  if (has_file) {
    last_file = printfile.template get<std::string>();
    // filename change indicates a start of a print
    reset();
    populate();
    foreground(); // auto move to front when print is detected
  }

  track_z(j);

  auto& pstate = j["/params/0/print_stats/state"_json_pointer];
  if (!pstate.is_null()) {
    auto print_status = pstate.template get<std::string>();
    if (print_status != "printing" && print_status != "paused") {
      QuickAdjust::close();
      mini_print_status.hide();
      mini_print_status.hide_chip();
      // Print just ended (#94). Show a completion summary (result + stats +
      // Done) instead of dismissing - otherwise the user is left with no
      // confirmation. Other terminal states (e.g. standby) just dismiss.
      if (last_print_state == "printing" || last_print_state == "paused") {
        // standby: algo ha limpiado el archivo (SDCARD_RESET_FILE) nada mas acabar
        show_completion(print_status != "standby" ? print_status : current_progress > 0.99 ? "complete" : "cancelled");
        MeshPick::apply_next();
      }
    } else if (print_status == "paused") {
      // Swap the big overlay for a small "Paused" chip so the Homing/Extrude
      // buttons it sat over are revealed and tappable (purge/load filament,
      // jog) while a tap still returns to the full status panel. Don't dismiss
      // the full status panel - the job isn't over.
      mini_print_status.hide();
      mini_print_status.show_chip();
    } else {
      // actively printing: make sure any leftover completion summary is gone
      // (covers a new print started externally, including a same-file reprint)
      lv_obj_move_background(complete_cont);
      if (last_print_state != "printing" && last_print_state != "paused") {
        ZTest::close();
        if (!has_file && !resuming) {   // la misma pieza otra vez: el nombre no cambia
          reset();
          populate();
          foreground();
        }
        if (ZTest::kind(last_file) == ZTest::SQUARE) zoffset_panel.foreground();
      }
      mini_print_status.show();
      mini_print_status.hide_chip();
    }

    mini_print_status.update_status(print_status);
    last_print_state = print_status;
  }

  // Keep the on-screen filename label in sync with mid-print rename / new file
  // events. The state-update notify also surfaces these.
  if (has_file) {
    lv_label_set_text(filename_label, printfile.template get<std::string>().c_str());
  }

  // Track virtual_sdcard progress and filament usage so update_time_progress
  // can blend the file-, filament- and slicer-based ETAs (remaining_secs).
  auto progress = j["/params/0/virtual_sdcard/progress"_json_pointer];
  if (!progress.is_null()) {
    current_progress = progress.template get<double>();
  }

  auto fil_used = j["/params/0/print_stats/filament_used"_json_pointer];
  if (!fil_used.is_null()) {
    current_filament_used = fil_used.template get<double>();
  }

  auto v = j["/params/0/extruder/target"_json_pointer];
  if (!v.is_null()) {
    extruder_target = v.template get<int>();
  }

  v = j["/params/0/heater_bed/target"_json_pointer];
  if (!v.is_null()) {
    heater_bed_target = v.template get<int>();
  }

  v = j["/params/0/extruder/temperature"_json_pointer];
  if (!v.is_null()) {
    if (extruder_target > 0) {
      extruder_temp.update_label(fmt::format("{} / {}", v.template get<int>(), extruder_target).c_str());
    } else {
      extruder_temp.update_label(fmt::format("{}", v.template get<int>()).c_str());
    }
  }

  v = j["/params/0/heater_bed/temperature"_json_pointer];
  if (!v.is_null()) {
    if (heater_bed_target > 0) {
      bed_temp.update_label(fmt::format("{} / {}", v.template get<int>(), heater_bed_target).c_str());
    } else {
      bed_temp.update_label(fmt::format("{}", v.template get<int>()).c_str());
    }
  }

  bool chamber_temp_found = false;
  int parsed_chamber_temp = 0;

  std::string chamber_id = "temperature_sensor chamber_temp";
  json display_sensors = State::get_instance()->get_display_sensors();
  for (auto& item : display_sensors.items()) {
    if (item.value().contains("display_name") && item.value()["display_name"] == "Chamber") {
      chamber_id = item.key();
      break;
    }
  }

  // Use the exact configured chamber_id, which handles both target and temperature
  auto target_ptr = json::json_pointer(fmt::format("/params/0/{}/target", chamber_id));
  if (j.contains(target_ptr)) {
    chamber_target = j[target_ptr].template get<int>();
  }

  auto temp_ptr = json::json_pointer(fmt::format("/params/0/{}/temperature", chamber_id));
  if (j.contains(temp_ptr)) {
    parsed_chamber_temp = j[temp_ptr].template get<int>();
    chamber_temp_found = true;
  }

  if (chamber_temp_found) {
    if (chamber_target > 0) {
      chamber_temp.update_label(fmt::format("{} / {}", parsed_chamber_temp, chamber_target).c_str());
    } else {
      chamber_temp.update_label(fmt::format("{}", parsed_chamber_temp).c_str());
    }
  }
  // speed
  auto speed = j["/params/0/motion_report/live_velocity"_json_pointer];
  if (!speed.is_null()) {
    int s = static_cast<int>(speed.template get<double>());
    print_speed.update_label((std::to_string(s) + " mm/s").c_str());
  }

  // zoffset
  v = j["/params/0/gcode_move/homing_origin/2"_json_pointer];
  if (!v.is_null()) {
    z_offset.update_label(fmt::format("{:.5} mm", v.template get<double>()).c_str());
  }

  std::vector<std::string> values;
  for (auto &f : fan_speeds) {
    std::string fan_name = f.first;

    int fv = f.second;
    auto fan_value = j[json::json_pointer(fmt::format("/params/0/{}/value", fan_name))];
    if (!fan_value.is_null()) {
      fv = static_cast<int>(fan_value.template get<double>() * 100);
      f.second = fv;
    }

    fan_value = j[json::json_pointer(fmt::format("/params/0/{}/speed", fan_name))];
    if (!fan_value.is_null()) {
      fv = static_cast<int>(fan_value.template get<double>() * 100);
      f.second = fv;
    }
    values.push_back(fmt::format("{}%", fv));
  }

  fan0.update_label(fmt::format("{}", fmt::join(values, ", ")).c_str());

  // progress
  v = j["/params/0/print_stats/print_duration"_json_pointer];
  if (!v.is_null()) {
    uint32_t passed = static_cast<uint32_t>(v.template get<float>());
    update_time_progress(passed);
  }

  // progress percentage
  v = j["/params/0/virtual_sdcard/progress"_json_pointer];
  if (!v.is_null()) {
    int new_value = static_cast<int>(v.template get<double>() * 100);
    lv_bar_set_value(progress_bar, new_value, LV_ANIM_ON);
    if (progress_arc) lv_arc_set_value(progress_arc, new_value);
    lv_label_set_text(progress_label, fmt::format("{}%", new_value).c_str());
    mini_print_status.update_progress(new_value);
  }

  v = j["/params/0/motion_report/live_extruder_velocity"_json_pointer];
  if (!v.is_null()) {
    double flow = pi() / 4 * std::pow(filament_diameter, 2) * v.template get<double>();
    flow_rate.update_label(fmt::format("{:.1f} mm3/s", flow > 0.0 ? flow : 0.0).c_str());
  }

  v = j["/params/0/pause_resume/is_paused"_json_pointer];
  if (!v.is_null()) {
    bool is_paused = v.template get<bool>();
    if (is_paused) {
      resume_btn.enable();
      resume_btn.set_text(LV_SYMBOL_PLAY "  Resume");   // la pausa anterior lo dejo en "Heating..."
      if (printing_lbl) lv_label_set_text(printing_lbl, "Paused:");
      lv_obj_clear_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);

      pause_btn.disable();
      lv_obj_add_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);

    } else {
      pause_btn.enable();
      lv_obj_clear_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);

      resume_btn.disable();
      if (printing_lbl) lv_label_set_text(printing_lbl, "Printing:");
      lv_obj_add_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    }
  }

  refresh_resume();
  if (!j["/params/0/bed_mesh"_json_pointer].is_null()) refresh_mesh();

  // layers
  v = j["/params/0/print_stats/info"_json_pointer];
  update_layers(v);
}

void PrintStatusPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == back_btn.get_container()) {
    lv_obj_move_background(status_cont);

  } else if (btn == complete_done_btn) {
    lv_obj_move_background(complete_cont);

  } else if (btn == complete_z_btn) {
    ZSave::save(ws);
    z_forget();

  } else if (btn == complete_again_btn) {
    if (KUtils::is_printing()) return;
    KUtils::confirm("Print it again?\nRemove the part from the bed first.", [this]() {
      spdlog::info("print again: {}", last_file);
      json p = {{"filename", last_file}};
      ws.send_jsonrpc("printer.print.start", p);
    });

  } else if (spool_btn != NULL && btn == spool_btn) {
    if (spool_action) {
      spool_action();
    } else if (spoolman != NULL) {
      spoolman->request_select_for_print([]() {});   // al elegir, vuelve aqui
      spoolman->foreground();
    }

  } else if (btn == extruder_temp.get_container() || btn == bed_temp.get_container()
             || btn == print_speed.get_container() || btn == flow_rate.get_container()
             || btn == fan0.get_container()) {
    open_adjust(btn);

  } else if (btn == mesh.get_container()) {
    MeshPick::open([this]() { refresh_mesh(); });

  } else if (btn == emergency_btn.get_container()) {
    ws.send_jsonrpc("printer.emergency_stop");
  } else if (btn == pause_btn.get_container()) {
    ws.send_jsonrpc("printer.print.pause");
    pause_btn.disable();

  } else if (btn == resume_btn.get_container()) {
    FilamentRunoutPanel::resume_print(ws);
    refresh_resume();
  } else if (btn == cancel_btn.get_container()) {
    auto s = State::get_instance();
    auto etarget_j = s->get_data("/printer_state/extruder/target"_json_pointer);
    auto etemp_j   = s->get_data("/printer_state/extruder/temperature"_json_pointer);
    auto btarget_j = s->get_data("/printer_state/heater_bed/target"_json_pointer);
    auto btemp_j   = s->get_data("/printer_state/heater_bed/temperature"_json_pointer);
    auto pdur_j    = s->get_data("/printer_state/print_stats/print_duration"_json_pointer);
    double etarget = etarget_j.is_number() ? etarget_j.template get<double>() : 0.0;
    double etemp   = etemp_j.is_number()   ? etemp_j.template get<double>()   : 0.0;
    double btarget = btarget_j.is_number() ? btarget_j.template get<double>() : 0.0;
    double btemp   = btemp_j.is_number()   ? btemp_j.template get<double>()   : 0.0;
    double pdur    = pdur_j.is_number()    ? pdur_j.template get<double>()    : 1.0;
    bool e_heating  = etarget > 0 && etemp < etarget - 2.0;
    bool b_heating  = btarget > 0 && btemp < btarget - 2.0;
    bool in_startup = pdur < 0.1;

    std::string delay;
    if (e_heating && b_heating)
      delay = fmt::format("\n\nExtruder {:.0f}/{:.0f}°C + Bed {:.0f}/{:.0f}°C\n"
                          "Cancel is queued and will run when heating finishes.", etemp, etarget, btemp, btarget);
    else if (e_heating)
      delay = fmt::format("\n\nExtruder heating: {:.0f}/{:.0f}°C\n"
                          "Cancel is queued and will run when heating finishes.", etemp, etarget);
    else if (b_heating)
      delay = fmt::format("\n\nBed heating: {:.0f}/{:.0f}°C\n"
                          "Cancel is queued and will run when heating finishes.", btemp, btarget);
    else if (in_startup)
      delay = "\n\nStartup in progress: cancel is queued\n"
              "and will run when startup finishes.";

    static const char *cancel_dlg_btns[] = {"Stop", "Back", ""};
    std::string cancel_msg = fmt::format("Cancel the print?{}", delay);
    lv_obj_t *mbox = lv_msgbox_create(NULL, NULL, cancel_msg.c_str(), cancel_dlg_btns, false);
    lv_obj_add_event_cb(mbox, [](lv_event_t *ev) {
      lv_obj_t *obj = lv_obj_get_parent(lv_event_get_target(ev));
      auto *self = static_cast<PrintStatusPanel *>(lv_event_get_user_data(ev));
      if (lv_msgbox_get_active_btn(obj) == 0) {
        spdlog::debug("cancel print confirmed");
        self->ws.send_jsonrpc("printer.print.cancel");
      }
      lv_msgbox_close(obj);
    }, LV_EVENT_VALUE_CHANGED, this);
    KUtils::style_lock_mbox(mbox);
    lv_obj_align(((lv_msgbox_t *)mbox)->text, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_t *btnm = lv_msgbox_get_btns(mbox);
    lv_obj_add_event_cb(btnm, [](lv_event_t *e) {
      lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
      if (dsc->part == LV_PART_ITEMS && dsc->id == 0) {
        dsc->rect_dsc->bg_color = lv_color_hex(TC_DANGER_DARK);
        dsc->rect_dsc->bg_opa   = LV_OPA_COVER;
        dsc->label_dsc->color   = lv_color_white();
      }
    }, LV_EVENT_DRAW_PART_BEGIN, NULL);
  } else if (btn == finetune_btn.get_container()) {
    finetune_panel.foreground();
  } else if (btn == objects_btn.get_container()) {
    exclude_object_panel.foreground();
  } else if (btn == mini_print_status.get_container()
             || btn == mini_print_status.get_chip()) {
    foreground();
  }
}

void PrintStatusPanel::set_spool_action(std::function<void()> action) {
  spool_action = action;
  update_spool_btn();
}

/* La misma letra en todos los botones: la mas grande que quepa en el mas justo. */
void PrintStatusPanel::fit_btn_font() {
  const bool land = ui::landscape(), objs = !lv_obj_has_flag(objects_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  const int n = objs ? 4 : 3;
  const int row = land ? (ui::width() - 16) * 62 / 100 - 6 : ui::width() - 20;
  const int top = (land ? (ui::width() - 16) * 38 / 100 : row) * 48 / 100 - 20, unit = (row - 6 * (n - 1)) / (3 * n + 1), low = 3 * unit - 6;
  static const lv_font_t *fonts[] = {&lv_font_montserrat_16, &lv_font_montserrat_14, &lv_font_montserrat_12};
  auto fits = [](const char *t, const lv_font_t *f, int w) {
    lv_point_t sz;
    lv_txt_get_size(&sz, t, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return sz.x <= ui::px(w);
  };
  const lv_font_t *f = fonts[2];
  for (const lv_font_t *c : fonts)
    if (fits(LV_SYMBOL_PLAY "  Resume", c, top) && fits(LV_SYMBOL_LEFT "  Back", c, low)
        && (!objs || fits("Objects", c, low))) { f = c; break; }
  // el icono de STOP, solo si cabe con el texto
  lv_obj_t *ic = lv_obj_get_child(emergency_btn.get_container(), 0);
  if (fits("STOP", f, 4 * unit - 32)) lv_obj_clear_flag(ic, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(ic, LV_OBJ_FLAG_HIDDEN);
  if (f == btn_font) return;
  btn_font = f;
  for (ButtonContainer *b : {&pause_btn, &resume_btn, &cancel_btn, &finetune_btn, &objects_btn, &emergency_btn, &back_btn}) {
    lv_obj_add_flag(b->get_container(), LV_OBJ_FLAG_USER_1);   // letra fijada aqui
    lv_obj_set_style_text_font(b->get_label(), f, 0);
  }
}

void PrintStatusPanel::update_spool_btn() {
  if (spool_btn == NULL) return;
  if (!spool_action && !(spoolman != NULL && spoolman->available())) {
    lv_obj_add_flag(spool_btn, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_clear_flag(spool_btn, LV_OBJ_FLAG_HIDDEN);
  uint32_t rgb = TC_BORDER;
  if (spoolman != NULL) {
    json sp = spoolman->get_active_spool();
    if (sp.is_object()) {
      auto c = sp["/filament/color_hex"_json_pointer];
      if (c.is_string()) { try { rgb = std::stoul(c.template get<std::string>().substr(0, 6), nullptr, 16); } catch (...) {} }
    }
  }
  if (rgb != spool_rgb) {
    spool_rgb = rgb;
    lv_obj_set_style_border_color(spool_btn, lv_color_hex(rgb), 0);
  }
}

/* Cambiar un dato sin salir de la impresion */
void PrintStatusPanel::open_adjust(lv_obj_t *m) {
  State *s = State::get_instance();
  auto num = [s](const std::string &p, double def) {
    auto v = s->get_data(json::json_pointer("/printer_state/" + p));
    if (v.is_number()) return v.template get<double>();
    if (v.is_string()) { try { return std::stod(v.template get<std::string>()); } catch (...) {} }
    return def;
  };
  QuickAdjust::Spec q;
  q.unit = "%";
  q.step = 1;
  q.big_step = 10;
  if (m == extruder_temp.get_container()) {
    // por debajo de min_extrude_temp Klipper cancelaria la impresion
    q.title = "Nozzle";
    q.unit = "°C";
    q.color = TC_ORANGE;
    q.min = (int)std::ceil(num("configfile/settings/extruder/min_extrude_temp", 170));
    q.max = (int)num("configfile/settings/extruder/max_temp", 300) - 5;
    q.value = (int)num("extruder/target", 0);
    q.note = "The G-code can change it again, for example after the first layer.";
    q.apply = [this](int v) { ws.gcode_script(fmt::format("SET_HEATER_TEMPERATURE HEATER=extruder TARGET={}", v)); };
  } else if (m == bed_temp.get_container()) {
    q.title = "Bed";
    q.unit = "°C";
    q.color = TC_PURPLE;
    q.min = 0;
    q.max = (int)num("configfile/settings/heater_bed/max_temp", 120) - 5;
    q.value = (int)num("heater_bed/target", 0);
    q.note = "The G-code can change it again, for example after the first layer.";
    q.apply = [this](int v) { ws.gcode_script(fmt::format("SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET={}", v)); };
  } else if (m == print_speed.get_container()) {
    q.title = "Print speed";
    q.color = TC_ACCENT;
    q.min = 10;
    q.max = 300;
    q.value = (int)std::lround(num("gcode_move/speed_factor", 1) * 100);
    q.presets = {50, 75, 100, 125, 150};
    q.apply = [this](int v) { ws.gcode_script(fmt::format("M220 S{}", v)); };
  } else if (m == flow_rate.get_container()) {
    q.title = "Flow";
    q.color = TC_WARN;
    q.min = 50;
    q.max = 150;
    q.big_step = 5;
    q.value = (int)std::lround(num("gcode_move/extrude_factor", 1) * 100);
    q.presets = {90, 95, 100, 105, 110};
    q.apply = [this](int v) { ws.gcode_script(fmt::format("M221 S{}", v)); };
  } else {
    // solo el ventilador de capa; los demas los lleva Klipper
    if (s->get_data("/printer_state/fan"_json_pointer).is_null()) {
      KUtils::notify_toast("Change this fan in Home > Fans", 2500);
      return;
    }
    q.title = "Part fan";
    q.color = TC_TEAL;
    q.min = 0;
    q.max = 100;
    q.step = 5;
    q.big_step = 25;
    q.value = (int)std::lround(num("fan/speed", 0) * 100);
    q.presets = {0, 25, 50, 75, 100};
    q.note = "The G-code can change it again on the next layer.";
    q.apply = [this](int v) { ws.gcode_script(fmt::format("M106 S{}", (int)std::lround(v * 2.55))); };
  }
  QuickAdjust::open(q);
}

/* Segundos que quedan, o -1 si no se sabe. file y filament: fraccion hecha (0..1).
 * Antes era la media simple de los tres calculos, como Mainsail: en una primera capa
 * grande y lenta decia 13 h en una impresion de 2 h 34. Ahora manda el laminador y el
 * ritmo real pesa file^2: casi nada al principio, casi todo al final. */
static double remaining_secs(double passed, double file, double filament, double slicer) {
  double pace = 0.0;
  int n = 0;
  for (double p : {file, filament}) {
    if (p > 0.0 && p < 1.0 && passed > 0.0) { pace += passed / p - passed; ++n; }
  }
  if (n > 0) pace /= n;
  if (slicer <= 0.0) return n > 0 ? pace : -1.0;
  // reanudada tras un corte: el tiempo y el filamento cuentan desde cero, el archivo no
  if (file - filament > 0.25) return slicer * (1.0 - std::min(file, 1.0));
  double w = n > 0 ? std::min(file, 1.0) * std::min(file, 1.0) : 0.0;
  return (1.0 - w) * std::max(slicer - passed, 0.0) + w * pace;
}

void PrintStatusPanel::update_time_progress(uint32_t time_passed) {
    double filament_total = 0.0;
    if (!current_file.is_null()) {
      auto ft = current_file["/filament_total"_json_pointer];
      if (!ft.is_null()) filament_total = ft.template get<double>();
    }
    // sin total de filamento se usa solo el archivo
    double filament = filament_total > 0.0 ? current_filament_used / filament_total : current_progress;
    double left = remaining_secs(time_passed, current_progress, filament, estimated_time_s);

    if (left >= 0.0) {
      int64_t eta_secs = static_cast<int64_t>(left);
      time_left.update_label(KUtils::eta_string(eta_secs).c_str());
      mini_print_status.update_eta(eta_secs);
    } else {
      time_left.update_label("...");
    }

    elapsed.update_label(KUtils::eta_string(time_passed).c_str());
}

void PrintStatusPanel::update_layers(json &info) {
  layers.update_label(fmt::format("{} / {}", current_layer(info), max_layer(info)).c_str());
}

int PrintStatusPanel::max_layer(json &info) {
  if (!info.is_null()) {
    auto v = info["/total_layer"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    }
  }

  if (!current_file.is_null()) {
    auto v = current_file["/layer_count"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    } else {
      auto first_layer_height = current_file["/first_layer_height"_json_pointer];
      auto layer_height = current_file["/layer_height"_json_pointer];
      auto object_height = current_file["/object_height"_json_pointer];

      if (!first_layer_height.is_null() && !layer_height.is_null() && !object_height.is_null()) {
        auto layer = static_cast<int>(std::ceil((object_height.template get<double>() - first_layer_height.template get<double>()) / layer_height.template get<double>() + 1));
        return layer > 0 ? layer : 0;
      }
    }
  }
  return 0;
}

int PrintStatusPanel::current_layer(json &info) {
  if (!info.is_null()) {
    auto v = info["/current_layer"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    }
  }

  if (!current_file.is_null()) {
    State *s = State::get_instance();
    auto pd = s->get_data("/printer_state/print_stats/print_duration"_json_pointer);
    auto zpos = s->get_data("/printer_state/gcode_move/gcode_position/2"_json_pointer);

    auto first_layer_height = current_file["/first_layer_height"_json_pointer];
    auto layer_height = current_file["/layer_height"_json_pointer];

    if (!pd.is_null()
        && pd.template get<int>() > 0
        && !zpos.is_null()
        && !first_layer_height.is_null()
        && !layer_height.is_null()) {
      auto layer = static_cast<int>(std::ceil((zpos.template get<double>() - first_layer_height.template get<double>()) / layer_height.template get<double>() + 1));
      auto total = max_layer(info);
      if (layer > total) {
        return total;
      }

      if (layer > 0) {
        return layer;
      }
    }
  }

  return 0;
}

FineTunePanel &PrintStatusPanel::get_finetune_panel() {
  return finetune_panel;
}

ZOffsetPanel &PrintStatusPanel::get_zoffset_panel() {
  return zoffset_panel;
}

#ifdef SIMULATOR
void PrintStatusPanel::sim_setup_mock_data() {
  // Mid-print snapshot: 20% in, 10 minutes elapsed.
  // To preview the auto-dismiss (#94) on this build, change "printing" to
  // "complete" and rebuild - the panel should NOT foreground.
  // GUPPY_SIM_PRINT_STATUS=paused simula la pausa; otro valor, imprimiendo.
  const char *sim_env = getenv("GUPPY_SIM_PRINT_STATUS");
  const std::string sim_state = sim_env && std::string(sim_env) == "paused" ? "paused" : "printing";
  json mock = {{"params", {{
    {"print_stats", {
      {"filename", "BunnyHighResLongFilenameTest_v3.gcode"},
      {"state", sim_state},
      {"print_duration", 600.0},
      {"filament_used", 1234.5},
      {"info", {{"current_layer", 12}, {"total_layer", 60}}}
    }},
    {"virtual_sdcard", {{"progress", 0.20}}},
    {"extruder", {{"temperature", 210}, {"target", 220}}},
    {"heater_bed", {{"temperature", 62}, {"target", 65}}},
    // Labelled objects so the conditional "Objects" button shows in the sim.
    {"exclude_object", {
      {"objects", {
        {{"name", "benchy_1"}, {"center", {60, 60}},
         {"polygon", {{40, 40}, {80, 40}, {80, 80}, {40, 80}}}},
        {{"name", "benchy_2"}, {"center", {165, 85}},
         {"polygon", {{145, 60}, {185, 60}, {185, 110}, {145, 110}}}},
        {{"name", "LongBracketMountFilename_v3_id2"}, {"center", {110, 165}},
         {"polygon", {{90, 145}, {130, 145}, {130, 185}, {90, 185}}}}
      }},
      {"excluded_objects", {"benchy_2"}},
      {"current_object", "benchy_1"}
    }}
  }}}};
  State::get_instance()->consume(mock);
  // consume() will reset() + populate() + foreground() because filename is
  // present, then drive update_time_progress(600) with current_progress=0.20.
  consume(mock);

  // reset() (inside consume) cleared the slicer estimate and metadata, so only
  // the file method had data above. Inject a slicer estimate + filament total
  // the way handle_metadata would, then recompute: 20% done, so the slicer rules
  // (0.96 * 2400 + 0.04 * ~2115 = ~39m48s remaining).
  estimated_time_s = 3000;
  current_file = {{"filament_total", 5000.0}};
  {
    std::lock_guard<std::mutex> lock(lv_lock);
    update_time_progress(600);
    mini_print_status.sim_thumb();  // placeholder preview for the home overlay
  }

  // preview the completion summary (no real print finishes in the sim)
  lv_timer_t *t = lv_timer_create([](lv_timer_t *tm) {
    ((PrintStatusPanel *)tm->user_data)->show_completion("complete");
  }, 11000, this);
  lv_timer_set_repeat_count(t, 1);
}
#endif
