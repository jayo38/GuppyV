#include <algorithm>
#include "utils.h"
#include "theme_colors.h"
#include "homing_panel.h"
#include "state.h"
#include "spdlog/spdlog.h"
#include "config.h"

static const float distances[] = {0.1, 0.5, 1, 5, 10, 25, 50};

LV_IMG_DECLARE(arrow_left);
LV_IMG_DECLARE(arrow_up);
LV_IMG_DECLARE(arrow_right);
LV_IMG_DECLARE(arrow_down);
LV_IMG_DECLARE(home);
LV_IMG_DECLARE(back);
LV_IMG_DECLARE(z_closer);
LV_IMG_DECLARE(z_farther);
LV_IMG_DECLARE(emergency);
LV_IMG_DECLARE(motor_off_img);

HomingPanel::HomingPanel(KWebSocketClient &websocket_client, std::mutex &lock)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , homing_cont(lv_obj_create(lv_scr_act()))
  , home_all_btn(homing_cont, &home, "Home All", &HomingPanel::_handle_callback, this)
  , home_xy_btn(homing_cont, &home, "Home XY", &HomingPanel::_handle_callback, this)
  , y_up_btn(homing_cont, &arrow_up, "Y+", &HomingPanel::_handle_callback, this)
  , y_down_btn(homing_cont, &arrow_down, "Y-", &HomingPanel::_handle_callback, this)
  , x_up_btn(homing_cont, &arrow_right, "X+", &HomingPanel::_handle_callback, this)
  , x_down_btn(homing_cont, &arrow_left, "X-", &HomingPanel::_handle_callback, this)
  , z_up_btn(homing_cont, &z_closer, "Z+", &HomingPanel::_handle_callback, this)
  , z_down_btn(homing_cont, &z_farther, "Z-", &HomingPanel::_handle_callback, this)
  , emergency_btn(homing_cont, &emergency, "Stop", &HomingPanel::_handle_callback, this,
    "Do you want to emergency stop?",
    [&websocket_client]() {
      spdlog::debug("emergency stop pressed");
      websocket_client.send_jsonrpc("printer.emergency_stop");
    })
  , motoroff_btn(homing_cont, &motor_off_img, "Motor Off", &HomingPanel::_handle_callback, this)
  , back_btn(homing_cont, &back, "Back", &HomingPanel::_handle_callback, this)
  , home_z_btn(homing_cont, &home, "Home Z", &HomingPanel::_handle_callback, this)
  , speed_selector(homing_cont, "Move Speed (mm/s)",
    {"10", "50", "100", "200", "400", "600", ""}, 2, 50, 10, &HomingPanel::_handle_speed_selector_cb, this)
  , distance_selector(homing_cont, "Move Distance (mm)",
    {"0.1", "1", "5", "10", "50", "100", ""}, 3, 50, 10, &HomingPanel::_handle_selector_cb, this)
{
  lv_obj_clear_flag(homing_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_height(homing_cont, lv_pct(100));
  lv_obj_set_width(homing_cont, lv_pct(100));

  /* Tuned for 480x272: buttons get 30% each, selectors 20% each so the
   * "Move Speed"/"Move Distance" titles fit above their button matrices. */
  static lv_coord_t grid_main_row_dsc[] = {LV_GRID_FR(3), LV_GRID_FR(3), LV_GRID_FR(2), LV_GRID_FR(2), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t grid_main_col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};

  lv_obj_set_grid_dsc_array(homing_cont, grid_main_col_dsc, grid_main_row_dsc);

  // row 1
  lv_obj_set_grid_cell(home_all_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(y_up_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(home_xy_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(z_down_btn.get_container(), LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_grid_cell(emergency_btn.get_container(), LV_GRID_ALIGN_STRETCH, 4, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

  // row 2
  lv_obj_set_grid_cell(x_down_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(y_down_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(x_up_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(z_up_btn.get_container(), LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(motoroff_btn.get_container(), LV_GRID_ALIGN_STRETCH, 4, 1, LV_GRID_ALIGN_STRETCH, 1, 1);

  lv_obj_set_grid_cell(speed_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, 4, LV_GRID_ALIGN_STRETCH, 2, 1);
  lv_obj_set_grid_cell(distance_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, 4, LV_GRID_ALIGN_STRETCH, 3, 1);

  if (ui::modern()) {
    /* 02 MOVEMENT 2026: titulo, 2 pildoras, cruceta XY + capsula Z, rejilla 2x2 tintada abajo */
    static lv_coord_t p_row[] = {24, 52, 52, LV_GRID_FR(1), 42, 42, LV_GRID_TEMPLATE_LAST};
    static lv_coord_t p_col[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    /* Horizontal: mandos a la izquierda, pasos a la derecha y los 4 botones en fila abajo */
    const bool land = ui::landscape();
    const lv_coord_t area = ui::height() - 20 - 54 - 6;   // horizontal: alto libre sobre los botones
    const lv_coord_t joy_d = !land ? (ui::roomy() ? 176 : 168)
      : std::max(156, std::min({area - 24, ui::width() - 312, 240}));
    // hueco sobre los mandos: el titulo y el nombre del eje, y el resto repartido
    const lv_coord_t joy_top = std::min(area - joy_d, 22 + std::max(0, (area - 22 - joy_d) / 2));
    /* izquierda: los mandos, que mandan; derecha: velocidad y distancia, mas discretas */
    static lv_coord_t l_row[] = {LV_GRID_FR(1), LV_GRID_FR(1), 54, LV_GRID_TEMPLATE_LAST};
    static lv_coord_t l_col[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), 64, 0, LV_GRID_TEMPLATE_LAST};
    l_col[4] = Selector::tiles_width() + 10;
    lv_obj_set_grid_dsc_array(homing_cont, land ? l_col : p_col, land ? l_row : p_row);
    lv_obj_set_style_pad_all(homing_cont, 10, 0);
    lv_obj_set_style_pad_row(homing_cont, 6, 0);
    lv_obj_set_style_pad_column(homing_cont, 8, 0);

    lv_obj_t *mtitle = lv_label_create(homing_cont);
    lv_label_set_text(mtitle, "Move");
    lv_obj_set_style_text_font(mtitle, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(mtitle, lv_color_hex(TC_WHITE), 0);
    if (land) lv_obj_add_flag(mtitle, LV_OBJ_FLAG_HIDDEN);   // el sitio es para los botones
    lv_obj_set_grid_cell(mtitle, LV_GRID_ALIGN_START, 0, 4, land ? LV_GRID_ALIGN_START : LV_GRID_ALIGN_CENTER, 0, 1);

    lv_obj_set_grid_cell(speed_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, land ? 1 : 4, LV_GRID_ALIGN_STRETCH, land ? 0 : 1, 1);
    lv_obj_set_grid_cell(distance_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, land ? 1 : 4, LV_GRID_ALIGN_STRETCH, land ? 1 : 2, 1);
    if (land) {   // a la altura de los mandos
      lv_obj_t *side = lv_obj_create(homing_cont);
      lv_obj_remove_style_all(side);
      lv_obj_clear_flag(side, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_set_grid_cell(side, LV_GRID_ALIGN_STRETCH, 4, 1, LV_GRID_ALIGN_START, 0, 2);
      const lv_coord_t side_h = std::min<lv_coord_t>(area, 248);
      lv_obj_set_height(side, side_h);
      lv_obj_set_style_translate_y(side, ui::px(LV_CLAMP(0, joy_top - 11 + (joy_d - side_h) / 2, area - side_h)), 0);
      lv_obj_set_style_pad_left(side, 10, 0);
      lv_obj_set_style_pad_row(side, 12, 0);
      lv_obj_set_flex_flow(side, LV_FLEX_FLOW_COLUMN);
      lv_label_set_text(speed_selector.get_label(), "Speed (mm/s)");
      lv_label_set_text(distance_selector.get_label(), "Distance (mm)");
      for (Selector *s : {&speed_selector, &distance_selector}) {
        s->make_tiles(3, &lv_font_montserrat_14);
        lv_obj_set_parent(s->get_container(), side);
        lv_obj_set_width(s->get_container(), LV_PCT(100));
        lv_obj_set_flex_grow(s->get_container(), 1);
      }
    }

    /* Joystick circular XY */
    lv_obj_t *joy = lv_obj_create(homing_cont);
    lv_obj_set_size(joy, joy_d, joy_d);
    lv_obj_set_grid_cell(joy, LV_GRID_ALIGN_CENTER, 0, 3, land ? LV_GRID_ALIGN_START : LV_GRID_ALIGN_CENTER, land ? 0 : 3, land ? 2 : 1);
    if (land) lv_obj_set_style_translate_y(joy, ui::px(joy_top), 0);
    lv_obj_clear_flag(joy, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(joy, 0, 0);
    lv_obj_set_style_radius(joy, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(joy, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_bg_opa(joy, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(joy, 1, 0);
    lv_obj_set_style_border_color(joy, lv_color_hex(TC_BORDER), 0);

    /* Capsula Z */
    lv_obj_t *zcap = lv_obj_create(homing_cont);
    lv_obj_set_size(zcap, 56, joy_d);
    lv_obj_set_grid_cell(zcap, LV_GRID_ALIGN_CENTER, 3, 1, land ? LV_GRID_ALIGN_START : LV_GRID_ALIGN_CENTER, land ? 0 : 3, land ? 2 : 1);
    if (land) lv_obj_set_style_translate_y(zcap, ui::px(joy_top), 0);
    lv_obj_clear_flag(zcap, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(zcap, 0, 0);
    lv_obj_set_style_radius(zcap, 28, 0);
    lv_obj_set_style_bg_color(zcap, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_bg_opa(zcap, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(zcap, 1, 0);
    lv_obj_set_style_border_color(zcap, lv_color_hex(TC_BORDER), 0);

    /* Etiquetas de eje encima de cada control */
    // justo encima de cada mando
    auto axis_label = [this, land, joy_top](const char *txt, int col, int span) {
      lv_obj_t *l = lv_label_create(homing_cont);
      lv_label_set_text(l, txt);
      lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
      lv_obj_set_style_text_color(l, lv_color_hex(TC_TEXT2), 0);
      lv_obj_set_grid_cell(l, LV_GRID_ALIGN_CENTER, col, span, LV_GRID_ALIGN_START, land ? 0 : 3, 1);
      if (land) lv_obj_set_style_translate_y(l, ui::px(joy_top - 22), 0);
    };
    axis_label("XY", 0, 3);
    axis_label("Z", 3, 1);

    auto flat = [](ButtonContainer &b, lv_obj_t *parent, lv_align_t al, int dx, int dy, lv_color_t ic_col) {
      lv_obj_t *c = b.get_container();
      lv_obj_set_parent(c, parent);
      lv_obj_set_size(c, 48, 48);
      lv_obj_set_style_pad_all(c, 0, 0);
      lv_obj_set_size(lv_obj_get_child(c, 0), 32, 32);
      lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
      lv_obj_set_style_bg_opa(c, LV_OPA_50, LV_STATE_PRESSED);
      lv_obj_set_style_border_width(c, 0, 0);
      lv_obj_set_style_img_recolor(b.get_button(), ic_col, 0);
      lv_obj_add_flag(b.get_label(), LV_OBJ_FLAG_HIDDEN);
      lv_obj_align(c, al, dx, dy);
    };
    flat(y_up_btn, joy, LV_ALIGN_TOP_MID, 0, 6, lv_color_hex(TC_TITLE));
    flat(y_down_btn, joy, LV_ALIGN_BOTTOM_MID, 0, -6, lv_color_hex(TC_TITLE));
    flat(x_down_btn, joy, LV_ALIGN_LEFT_MID, 6, 0, lv_color_hex(TC_TITLE));
    flat(x_up_btn, joy, LV_ALIGN_RIGHT_MID, -6, 0, lv_color_hex(TC_TITLE));
    flat(home_xy_btn, joy, LV_ALIGN_CENTER, 0, 0, lv_color_white());
    lv_obj_set_size(home_xy_btn.get_container(), 56, 56);
    lv_obj_set_style_radius(home_xy_btn.get_container(), LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(home_xy_btn.get_container(), lv_color_hex(TC_BTN_PRIMARY), 0);
    lv_obj_set_style_bg_opa(home_xy_btn.get_container(), LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(home_xy_btn.get_container(), 0, 0);

    if (land) {   // zonas de toque a la medida del mando
      const lv_coord_t t = joy_d * 3 / 10;
      for (ButtonContainer *b : {&y_up_btn, &y_down_btn, &x_down_btn, &x_up_btn}) lv_obj_set_size(b->get_container(), t, t);
      lv_obj_set_size(home_xy_btn.get_container(), joy_d * 3 / 10, joy_d * 3 / 10);
    }

    flat(z_down_btn, zcap, LV_ALIGN_TOP_MID, 0, 4, lv_color_hex(TC_TITLE));
    flat(z_up_btn, zcap, LV_ALIGN_BOTTOM_MID, 0, -4, lv_color_hex(TC_TITLE));
    flat(home_z_btn, zcap, LV_ALIGN_CENTER, 0, 0, lv_color_white());
    lv_obj_set_size(home_z_btn.get_container(), 44, 44);
    lv_obj_set_style_radius(home_z_btn.get_container(), LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(home_z_btn.get_container(), lv_color_hex(TC_TEAL), 0);
    lv_obj_set_style_bg_opa(home_z_btn.get_container(), LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(home_z_btn.get_container(), 0, 0);

    /* 2x2 botones inferiores tintados estilo referencia_ui_2026 */
    auto style_act = [](ButtonContainer &b, uint32_t col, bool tinted) {
      b.make_wide(NULL, 22);
      lv_obj_set_style_pad_hor(b.get_container(), 4, 0);
      lv_obj_set_style_pad_column(b.get_container(), 5, 0);
      lv_obj_set_flex_align(b.get_container(), LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      if (tinted) {
        lv_color_t c = lv_color_hex(col), bg = lv_color_hex(TC_CARD);
        lv_obj_set_style_bg_color(b.get_container(), lv_color_mix(c, bg, 46), 0);
        lv_obj_set_style_border_color(b.get_container(), lv_color_mix(c, lv_color_hex(TC_BORDER), 135), 0);
        lv_obj_set_style_img_recolor(b.get_button(), c, 0);
        lv_obj_set_style_text_color(b.get_label(), c, 0);
      } else {
        lv_obj_set_style_bg_color(b.get_container(), lv_color_hex(TC_BACK_BG), 0);
        lv_obj_set_style_border_color(b.get_container(), lv_color_hex(TC_BORDER), 0);
        lv_obj_set_style_img_recolor(b.get_button(), lv_color_hex(TC_TITLE), 0);
        lv_obj_set_style_text_color(b.get_label(), lv_color_hex(TC_TITLE), 0);
      }
    };
    emergency_btn.set_text("STOP");
    style_act(home_all_btn, TC_ACCENT, true);
    style_act(motoroff_btn, TC_WARN, true);
    style_act(emergency_btn, TC_DANGER, true);
    lv_obj_set_style_bg_color(emergency_btn.get_container(), lv_color_hex(TC_DANGER_DARK), 0);   // como el STOP de la barra
    lv_obj_set_style_border_color(emergency_btn.get_container(), lv_color_hex(TC_DANGER), 0);
    lv_obj_set_style_img_recolor(emergency_btn.get_button(), lv_color_white(), 0);
    lv_obj_set_style_text_color(emergency_btn.get_label(), lv_color_white(), 0);
    style_act(back_btn, TC_TEXT2, false);
    for (ButtonContainer *b : {&home_all_btn, &motoroff_btn, &emergency_btn, &back_btn}) b->make_compact(24, 100);   // icono entero
    const int c0 = land ? 0 : 0, c1 = land ? 1 : 2, cs = land ? 1 : 2, r0 = land ? 1 : 4;
    lv_obj_set_grid_cell(home_all_btn.get_container(),  LV_GRID_ALIGN_STRETCH, c0, cs, LV_GRID_ALIGN_STRETCH, r0, 1);
    lv_obj_set_grid_cell(motoroff_btn.get_container(),  LV_GRID_ALIGN_STRETCH, c1, cs, LV_GRID_ALIGN_STRETCH, r0, 1);
    lv_obj_set_grid_cell(emergency_btn.get_container(), LV_GRID_ALIGN_STRETCH, c0, cs, LV_GRID_ALIGN_STRETCH, r0 + 1, 1);
    lv_obj_set_grid_cell(back_btn.get_container(),      LV_GRID_ALIGN_STRETCH, c1, cs, LV_GRID_ALIGN_STRETCH, r0 + 1, 1);
    lv_obj_set_style_border_width(home_z_btn.get_container(), 0, 0);
    if (land) {   // los cuatro en una fila propia, a todo el ancho
      lv_obj_t *bar = lv_obj_create(homing_cont);
      lv_obj_remove_style_all(bar);
      lv_obj_set_grid_cell(bar, LV_GRID_ALIGN_STRETCH, 0, 5, LV_GRID_ALIGN_STRETCH, 2, 1);
      lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
      lv_obj_set_style_pad_column(bar, 8, 0);
      for (ButtonContainer *b : {&home_all_btn, &motoroff_btn, &emergency_btn, &back_btn}) {
        lv_obj_set_parent(b->get_container(), bar);
        lv_obj_set_size(b->get_container(), 10, LV_PCT(100));
        lv_obj_set_flex_grow(b->get_container(), 1);
      }
    }
  } else {
    lv_obj_add_flag(home_z_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(back_btn.get_container(), LV_OBJ_FLAG_FLOATING);
    lv_obj_align(back_btn.get_container(), LV_ALIGN_BOTTOM_RIGHT, 10, 0);
  }

  ws.register_notify_update(this);
}

HomingPanel::~HomingPanel() { }

void HomingPanel::consume(json &j) {
  auto v = j["/params/0/toolhead/homed_axes"_json_pointer];
  if (!v.is_null()) {
    std::string homed_axes = v.template get<std::string>();
    std::lock_guard<std::mutex> lock(lv_lock);
    if (homed_axes.find("x") != std::string::npos) {
      x_up_btn.enable();
      x_down_btn.enable();
    } else {
      x_up_btn.disable();
      x_down_btn.disable();
    }

    if (homed_axes.find("y") != std::string::npos) {
      y_up_btn.enable();
      y_down_btn.enable();
    } else {
      y_up_btn.disable();
      y_down_btn.disable();
    }

    if (homed_axes.find("z") != std::string::npos) {
      z_up_btn.enable();
      z_down_btn.enable();
    } else {
      z_up_btn.disable();
      z_down_btn.disable();
    }
  }
}

lv_obj_t *HomingPanel::get_container() {
  return homing_cont;
}

void HomingPanel::foreground() {
  bool invert_z = false;
  auto invert_z_json = Config::get_instance()->get_json("/invert_z_direction");
  if (invert_z_json.is_boolean()) { invert_z = invert_z_json.get<bool>(); }

  bool invert_y = false;
  auto invert_y_json = Config::get_instance()->get_json("/invert_y_direction");
  if (invert_y_json.is_boolean()) { invert_y = invert_y_json.get<bool>(); }

  y_up_btn.set_image(invert_y ? &arrow_up : &arrow_down);
  y_down_btn.set_image(invert_y ? &arrow_down : &arrow_up);
  lv_label_set_text(y_up_btn.get_label(),   invert_y ? "Y-" : "Y+");
  lv_label_set_text(y_down_btn.get_label(), invert_y ? "Y+" : "Y-");

  z_up_btn.set_image(invert_z ? &z_closer : &z_farther);
  z_down_btn.set_image(invert_z ? &z_farther : &z_closer);
  lv_label_set_text(z_up_btn.get_label(),   invert_z ? "Z-" : "Z+");
  lv_label_set_text(z_down_btn.get_label(), invert_z ? "Z+" : "Z-");

  auto v = State::get_instance()
    ->get_data("/printer_state/toolhead/homed_axes"_json_pointer);
  if (!v.is_null()) {
    std::string homed_axes = v.template get<std::string>();
    if (homed_axes.find("x") != std::string::npos) {
      x_up_btn.enable();
      x_down_btn.enable();
    } else {
      x_up_btn.disable();
      x_down_btn.disable();
    }

    if (homed_axes.find("y") != std::string::npos) {
      y_up_btn.enable();
      y_down_btn.enable();
    } else {
      y_up_btn.disable();
      y_down_btn.disable();
    }

    if (homed_axes.find("z") != std::string::npos) {
      z_up_btn.enable();
      z_down_btn.enable();
    } else {
      z_up_btn.disable();
      z_down_btn.disable();
    }
  }

  lv_obj_move_foreground(homing_cont);
}

void HomingPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  std::string move_op;

  if (btn == home_all_btn.get_container()) {
    spdlog::debug("home all pressed");
    ws.gcode_script("G28 X Y Z");
  } else if (btn == home_xy_btn.get_container()) {
    spdlog::debug("home xy pressed");
    ws.gcode_script("G28 X Y");
  } else if (btn == emergency_btn.get_container()) {
    spdlog::debug("emergency stop pressed");
    ws.send_jsonrpc("printer.emergency_stop");
  } else if (btn == motoroff_btn.get_container()) {
    spdlog::debug("motor off pressed");
    ws.gcode_script("M84");
  } else if (btn == home_z_btn.get_container()) {
    spdlog::debug("home z pressed");
    ws.gcode_script("G28 Z");
  } else if (btn == back_btn.get_container()) {
    lv_obj_move_background(homing_cont);
  }

  // For movement commands, get current state and UI values
  auto state = State::get_instance()->get_data("/printer_state/toolhead"_json_pointer);
  if (state.is_null() || !state.contains("position") || !state.contains("axis_minimum") || !state.contains("axis_maximum")) {
    spdlog::error("Failed to get valid printer toolhead state for movement.");
    return;
  }

  try {
    const char *distance_str = lv_btnmatrix_get_btn_text(distance_selector.get_selector(),
      distance_selector.get_selected_idx());
    const char *speed_str = lv_btnmatrix_get_btn_text(speed_selector.get_selector(),
      speed_selector.get_selected_idx());

    double move_dist = std::stod(distance_str);
    int speed_mm_min = static_cast<int>(std::round(std::stod(speed_str) * 60));

    auto current_pos = state["position"].get<std::vector<double>>();
    auto min_pos = state["axis_minimum"].get<std::vector<double>>();
    auto max_pos = state["axis_maximum"].get<std::vector<double>>();

    for (auto &pos : min_pos) {
      pos = std::max(pos, 0.0);
    }
    for (auto &pos : max_pos) {
      pos = std::round(pos / 10) * 10;
    }

    double current_x = current_pos[0];
    double current_y = current_pos[1];
    double current_z = current_pos[2];

    bool invert_z = false;
    auto invert_z_json = Config::get_instance()->get_json("/invert_z_direction");
    if (invert_z_json.is_boolean()) {
      invert_z = invert_z_json.get<bool>();
    }

    bool invert_y = false;
    auto invert_y_json = Config::get_instance()->get_json("/invert_y_direction");
    if (invert_y_json.is_boolean()) {
      invert_y = invert_y_json.get<bool>();
    }

    if (btn == x_up_btn.get_container()) {
      spdlog::debug("x up pressed");
      double target_x = std::clamp(current_x + move_dist, min_pos[0], max_pos[0]);
      move_op = fmt::format("G0 X{:.4f} F{}", target_x, speed_mm_min);
    } else if (btn == x_down_btn.get_container()) {
      spdlog::debug("x down pressed");
      double target_x = std::clamp(current_x - move_dist, min_pos[0], max_pos[0]);
      move_op = fmt::format("G0 X{:.4f} F{}", target_x, speed_mm_min);
    } else if (btn == y_up_btn.get_container()) {
      spdlog::debug("y up pressed{}", invert_y ? " (inverted)" : "");
      double y_offset = invert_y ? -move_dist : +move_dist;
      double target_y = std::clamp(current_y + y_offset, min_pos[1], max_pos[1]);
      move_op = fmt::format("G0 Y{:.4f} F{}", target_y, speed_mm_min);
    } else if (btn == y_down_btn.get_container()) {
      spdlog::debug("y down pressed{}", invert_y ? " (inverted)" : "");
      double y_offset = invert_y ? +move_dist : -move_dist;
      double target_y = std::clamp(current_y + y_offset, min_pos[1], max_pos[1]);
      move_op = fmt::format("G0 Y{:.4f} F{}", target_y, speed_mm_min);
    } else if (btn == z_up_btn.get_container()) {
      spdlog::debug("z up pressed{}", invert_z ? " (inverted)" : "");
      double z_offset = invert_z ? -move_dist : +move_dist;
      double target_z = std::clamp(current_z + z_offset, min_pos[2], max_pos[2] / 10 * 10 );
      move_op = fmt::format("G0 Z{:.4f} F{}", target_z, speed_mm_min);
    } else if (btn == z_down_btn.get_container()) {
      spdlog::debug("z down pressed{}", invert_z ? " (inverted)" : "");
      double z_offset = invert_z ? +move_dist : -move_dist;
      double target_z = std::clamp(current_z + z_offset, min_pos[2], max_pos[2] / 10 * 10);
      move_op = fmt::format("G0 Z{:.4f} F{}", target_z, speed_mm_min);
    } else {
      spdlog::debug("Unknown action button pressed");
    }
  } catch (const std::exception &e) {
    spdlog::error("Error processing movement command: {}", e.what());
    return;
  }

  if (!move_op.empty()) {
    std::string gcode = fmt::format(
      "SAVE_GCODE_STATE NAME=_guppy_movement\nG90\n{}\nRESTORE_GCODE_STATE NAME=_guppy_movement",
      move_op);
    ws.gcode_script(gcode);
  }
}

void HomingPanel::handle_selector_cb(lv_event_t *event) {
  lv_obj_t *obj = lv_event_get_target(event);
  uint32_t idx = lv_btnmatrix_get_selected_btn(obj);
  distance_selector.set_selected_idx(idx);
  spdlog::debug("selector move distance index {}", idx);
}

void HomingPanel::handle_speed_selector_cb(lv_event_t *event) {
  lv_obj_t *obj = lv_event_get_target(event);
  uint32_t idx = lv_btnmatrix_get_selected_btn(obj);
  speed_selector.set_selected_idx(idx);
  spdlog::debug("selector move speed index {}", idx);
}
