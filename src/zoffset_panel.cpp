#include "zoffset_panel.h"
#include "z_save.h"
#include "z_test.h"
#include "portrait_ui.h"
#include "theme_colors.h"
#include "state.h"
#include "spdlog/spdlog.h"
#include "utils.h"

ZOffsetPanel::ZOffsetPanel(KWebSocketClient &websocket_client, std::mutex &l)
  : NotifyConsumer(l)
  , ws(websocket_client)
  , panel_cont(lv_obj_create(lv_scr_act()))
  , value_label(lv_label_create(panel_cont))
  , up_btn(lv_btn_create(panel_cont))
  , down_btn(lv_btn_create(panel_cont))
  , reset_btn(lv_btn_create(panel_cont))
  , hint(lv_label_create(panel_cont))
  , back_btn(lv_btn_create(panel_cont))
  , save_btn(lv_btn_create(panel_cont))
  , step_selector(panel_cont, "Step (mm)", {"0.001", "0.005", "0.01", "0.025", "0.05", ""}, 2,
      &ZOffsetPanel::_handle_callback, this)
{
  lv_obj_move_background(panel_cont);
  lv_obj_set_size(panel_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(panel_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(panel_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_all(panel_cont, 6, 0);
  lv_obj_set_style_pad_row(panel_cont, 10, 0);

  // title row (icon + name), like every redesigned submenu
  lv_obj_t *title = lv_label_create(panel_cont);
  lv_label_set_text(title, LV_SYMBOL_UP LV_SYMBOL_DOWN "  Z-Offset");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(TC_TITLE), 0);
  lv_obj_t *head = pui_row(panel_cont);
  lv_obj_set_width(head, LV_PCT(94));
  lv_obj_set_parent(title, head);
  lv_obj_set_flex_grow(title, 1);
  test_btn = lv_btn_create(head);
  lv_obj_set_height(test_btn, 32);
  lv_obj_set_style_radius(test_btn, 10, 0);
  lv_obj_set_style_shadow_width(test_btn, 0, 0);
  lv_obj_set_style_pad_hor(test_btn, 12, 0);
  lv_obj_set_style_pad_ver(test_btn, 0, 0);
  lv_obj_set_style_bg_color(test_btn, lv_color_hex(TC_BTN_NEUTRAL), 0);
  lv_obj_set_style_border_width(test_btn, 1, 0);
  lv_obj_set_style_border_color(test_btn, lv_color_hex(TC_BORDER), 0);
  lv_obj_center(pui_label(test_btn, "Test print", &lv_font_montserrat_14, TC_TITLE));
  lv_obj_add_event_cb(test_btn, &ZOffsetPanel::_handle_callback, LV_EVENT_CLICKED, this);
  lv_obj_move_to_index(head, 0);

  lv_obj_t *what = pui_label(panel_cont, "Live adjustment", &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_move_to_index(what, 1);

  // big live readout, in a card
  lv_obj_set_width(value_label, LV_PCT(94));
  lv_obj_set_style_text_align(value_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(value_label, "0.000 mm");
  lv_obj_set_style_text_font(value_label, &lv_font_montserrat_32, 0);
  lv_obj_set_style_text_color(value_label, lv_color_hex(TC_ACCENT), 0);
  lv_obj_set_style_bg_color(value_label, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_bg_opa(value_label, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(value_label, 14, 0);
  lv_obj_set_style_border_width(value_label, 1, 0);
  lv_obj_set_style_border_color(value_label, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_pad_ver(value_label, 18, 0);

  // raise / lower buttons: full-width, clear physical direction
  auto style_dir_btn = [](lv_obj_t *b, const char *txt, uint32_t accent) {
    lv_color_t c = lv_color_hex(accent), base = lv_color_hex(TC_CARD);
    lv_obj_set_width(b, LV_PCT(94));
    lv_obj_set_height(b, 52);
    lv_obj_set_style_radius(b, 14, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_mix(c, base, 42), 0);
    lv_obj_set_style_bg_color(b, lv_color_mix(c, base, 85), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_mix(c, lv_color_hex(TC_BORDER), 120), 0);
    lv_obj_t *lbl = lv_label_create(b);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(lbl, c, 0);
    lv_obj_center(lbl);
  };
  style_dir_btn(up_btn, LV_SYMBOL_UP "  Raise (farther from bed)", TC_ACCENT);
  style_dir_btn(down_btn, LV_SYMBOL_DOWN "  Lower (closer to bed)", TC_WARN);
  lv_obj_add_event_cb(up_btn, &ZOffsetPanel::_handle_callback, LV_EVENT_CLICKED, this);
  lv_obj_add_event_cb(down_btn, &ZOffsetPanel::_handle_callback, LV_EVENT_CLICKED, this);

  lv_obj_set_width(step_selector.get_container(), LV_PCT(94));

  lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(hint, LV_PCT(94));
  lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
  lv_obj_move_to_index(hint, lv_obj_get_index(value_label) + 1);

  // bottom row: Back | Reset | Save
  lv_obj_t *bottom = lv_obj_create(panel_cont);
  lv_obj_set_width(bottom, LV_PCT(94));
  lv_obj_set_height(bottom, LV_SIZE_CONTENT);
  lv_obj_clear_flag(bottom, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(bottom, 0, 0);
  lv_obj_set_style_pad_column(bottom, 6, 0);
  lv_obj_set_style_border_width(bottom, 0, 0);
  lv_obj_set_flex_flow(bottom, LV_FLEX_FLOW_ROW);

  lv_obj_set_style_color_filter_opa(save_btn, LV_OPA_TRANSP, LV_STATE_DISABLED);   // apagado sin aclararse
  // created as children of panel_cont so the members stay simple; move them
  // into the bottom row now and size them evenly.
  for (lv_obj_t *b : {back_btn, reset_btn, save_btn}) {
    lv_obj_set_parent(b, bottom);
    lv_obj_set_style_pad_hor(b, 2, 0);
  }

  auto style_action_btn = [](lv_obj_t *b, const char *txt, lv_color_t col, lv_color_t bd, lv_color_t tx) {
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_height(b, 44);
    lv_obj_set_style_radius(b, 14, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, col, LV_PART_MAIN);
    lv_obj_set_style_border_width(b, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(b, bd, LV_PART_MAIN);
    lv_obj_t *lbl = lv_label_create(b);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_text_color(lbl, tx, 0);
    lv_obj_center(lbl);
  };
  style_action_btn(reset_btn, LV_SYMBOL_REFRESH "  Reset", lv_color_hex(TC_BTN_NEUTRAL), lv_color_hex(TC_BORDER), lv_color_hex(TC_TITLE));
  style_action_btn(back_btn, LV_SYMBOL_LEFT "  Back", lv_color_hex(TC_BTN_NEUTRAL), lv_color_hex(TC_BORDER), lv_color_hex(TC_TITLE));
  style_action_btn(save_btn, LV_SYMBOL_SAVE "  Save", lv_color_hex(TC_BTN_PRIMARY), lv_color_hex(TC_BTN_PRIMARY), lv_color_white());
  for (lv_obj_t *b : {back_btn, reset_btn, save_btn})
    lv_obj_set_style_text_font(lv_obj_get_child(b, 0), ui::landscape() ? &lv_font_montserrat_16 : &lv_font_montserrat_14, 0);

  if (ui::landscape()) {   // valor y paso a la izquierda; subir y bajar, grandes, a la derecha
    static lv_coord_t zc[] = {LV_GRID_FR(5), LV_GRID_FR(4), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t zr[] = {34, LV_GRID_FR(1), LV_GRID_CONTENT, 50, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(panel_cont, zc, zr);
    lv_obj_set_style_pad_all(panel_cont, 10, 0);
    lv_obj_set_style_pad_row(panel_cont, 8, 0);
    lv_obj_set_style_pad_column(panel_cont, 10, 0);
    lv_obj_t *card = lv_obj_create(panel_cont);
    pui_card_style(card);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (lv_obj_t *o : {what, value_label, hint}) lv_obj_set_parent(o, card);
    for (lv_obj_t *o : {value_label, hint}) lv_obj_set_width(o, LV_PCT(96));
    lv_obj_set_style_border_width(value_label, 0, 0);
    lv_obj_set_style_pad_ver(value_label, 6, 0);
    lv_obj_set_style_text_font(value_label, &lv_font_montserrat_36, 0);
    const char *names[] = {LV_SYMBOL_UP "\nRaise\nfarther from bed", LV_SYMBOL_DOWN "\nLower\ncloser to bed"};
    lv_obj_t *dirs[] = {up_btn, down_btn};
    lv_obj_t *col = lv_obj_create(panel_cont);
    lv_obj_remove_style_all(col);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(col, 8, 0);
    for (int i = 0; i < 2; i++) {
      lv_obj_set_parent(dirs[i], col);
      lv_obj_set_width(dirs[i], LV_PCT(100));
      lv_obj_set_flex_grow(dirs[i], 1);
      lv_label_set_text(lv_obj_get_child(dirs[i], 0), names[i]);
      lv_obj_set_style_text_align(lv_obj_get_child(dirs[i], 0), LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_obj_set_grid_cell(head, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(card, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_grid_cell(step_selector.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_CENTER, 2, 1);
    lv_obj_set_grid_cell(col, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 2);
    lv_obj_set_height(bottom, 50);
    lv_obj_set_style_pad_column(bottom, 10, 0);
    for (lv_obj_t *b : {back_btn, reset_btn, save_btn}) lv_obj_set_height(b, 50);
    lv_obj_set_grid_cell(bottom, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 3, 1);
  }
  lv_obj_add_event_cb(reset_btn, &ZOffsetPanel::_handle_callback, LV_EVENT_CLICKED, this);
  lv_obj_add_event_cb(back_btn, &ZOffsetPanel::_handle_callback, LV_EVENT_CLICKED, this);
  lv_obj_add_event_cb(save_btn, &ZOffsetPanel::_handle_callback, LV_EVENT_CLICKED, this);

  ws.register_notify_update(this);
}

ZOffsetPanel::~ZOffsetPanel() {
  if (panel_cont != NULL) {
    lv_obj_del(panel_cont);
    panel_cont = NULL;
  }
  ws.unregister_notify_update(this);
}

void ZOffsetPanel::refresh() {
  const double z = ZSave::current();
  const bool zero = ZSave::is_zero(z), automatic = ZSave::auto_saved(), printing = KUtils::is_printing();
  const bool test = printing && ZTest::adjusting();   // el cuadrado de la prueba de Z
  lv_label_set_text(value_label, fmt::format("{:+.3f} mm", zero ? 0.0 : z).c_str() + (zero ? 1 : 0));

  if (printing) lv_obj_add_flag(test_btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(test_btn, LV_OBJ_FLAG_HIDDEN);

  const char *txt = "Added to the Z offset saved in the printer";
  uint32_t col = TC_MUTED;
  if (test) {
    txt = "Round or separate lines: Lower.\nRough edges or dragged plastic: Raise.";
    col = TC_TITLE;
  } else if (automatic) {
    txt = LV_SYMBOL_OK "  Adjustments are saved automatically";
  } else if (!zero) {
    txt = printing ? "Not saved: you can save it when the print ends" : "Not saved: lost when Klipper restarts";
    col = TC_WARN;
  }
  lv_label_set_text(hint, txt);
  lv_obj_set_style_text_color(hint, lv_color_hex(col), 0);

  lv_label_set_text(lv_obj_get_child(save_btn, 0), test ? (ui::landscape() ? LV_SYMBOL_OK "  Looks good" : LV_SYMBOL_OK "  Good") : LV_SYMBOL_SAVE "  Save");
  if (automatic && !test) lv_obj_add_flag(save_btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(save_btn, LV_OBJ_FLAG_HIDDEN);
  const bool can = test ? !ZTest::accepting() : !zero && !printing && !ZSave::script().empty();
  if (can) lv_obj_clear_state(save_btn, LV_STATE_DISABLED);
  else lv_obj_add_state(save_btn, LV_STATE_DISABLED);
  lv_obj_set_style_bg_color(save_btn, lv_color_hex(can ? TC_BTN_PRIMARY : TC_CARD), 0);
  lv_obj_set_style_border_color(save_btn, lv_color_hex(can ? TC_BTN_PRIMARY : TC_BORDER), 0);
  lv_obj_set_style_text_color(lv_obj_get_child(save_btn, 0), can ? lv_color_white() : lv_color_hex(TC_MUTED), 0);
}

void ZOffsetPanel::apply_step(bool raise) {
  // SET_GCODE_OFFSET ... MOVE=1 needs a homed axis: unhomed, Klipper still sets
  // the offset (the readout would change) but the move fails and the Helper
  // Script's save macro aborts before SAVE_VARIABLE - so it'd be applied live,
  // not moved, and never saved. Guard before sending so the three never drift.
  if (!KUtils::is_homed()) {
    KUtils::show_homing_prompt(ws);
    return;
  }

  const char *step = lv_btnmatrix_get_btn_text(step_selector.get_selector(),
    step_selector.get_selected_idx());

  ZSave::adjust(ws, raise, step);
}

void ZOffsetPanel::foreground() {
  refresh();
  lv_obj_move_foreground(panel_cont);
}

void ZOffsetPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  // State ya esta al dia: recibe cada aviso antes que los paneles
  if (!j["/params/0/gcode_move/homing_origin"_json_pointer].is_null()
      || !j["/params/0/print_stats/state"_json_pointer].is_null()) refresh();
}

void ZOffsetPanel::handle_callback(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);

  if (code == LV_EVENT_VALUE_CHANGED) {
    lv_obj_t *sel = lv_event_get_target(e);
    if (sel == step_selector.get_selector()) {
      step_selector.set_selected_idx(lv_btnmatrix_get_selected_btn(sel));
    }
    return;
  }

  if (code != LV_EVENT_CLICKED) return;
  lv_obj_t *btn = lv_event_get_current_target(e);

  if (btn == up_btn) {
    apply_step(true);
  } else if (btn == down_btn) {
    apply_step(false);
  } else if (btn == reset_btn) {
    if (!KUtils::is_homed()) {
      KUtils::show_homing_prompt(ws);
      return;
    }
    KUtils::confirm("Reset the Z-offset to 0?", [this]() { ZSave::reset(ws); });
  } else if (btn == save_btn && ZTest::adjusting() && KUtils::is_printing()) {
    ZTest::accept();
    refresh();
  } else if (btn == save_btn) {
    KUtils::confirm("Save this Z offset?\nKlipper will restart.", [this]() { ZSave::save(ws); });
  } else if (btn == test_btn) {
    ZTest::open();
  } else if (btn == back_btn) {
    lv_obj_move_background(panel_cont);
  }
}
