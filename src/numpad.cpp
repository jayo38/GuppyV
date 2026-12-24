#include "theme_colors.h"
#include "numpad.h"
#include "spdlog/spdlog.h"
#include "utils.h"

#include <algorithm>
#include <string>

Numpad::Numpad(lv_obj_t *parent)
  : edit_cont(lv_obj_create(parent))
  , input(lv_textarea_create(edit_cont))
  , kb(lv_keyboard_create(edit_cont))
  , ready_cb([](double v){})
{
  spdlog::trace("creating numpad on main_cont");
  lv_obj_add_flag(edit_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(edit_cont, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_CLICKABLE);

  lv_obj_clear_flag(edit_cont, LV_OBJ_FLAG_SCROLLABLE);
  
  lv_obj_move_background(edit_cont);
  lv_obj_set_size(edit_cont, LV_PCT(48), LV_PCT(100));

  lv_obj_set_flex_align(edit_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_align(edit_cont, LV_ALIGN_RIGHT_MID, 0, 0);

  if (ui::modern()) {
    lv_obj_add_flag(edit_cont, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(edit_cont, LV_PCT(100), LV_PCT(80));
    lv_obj_align(edit_cont, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(edit_cont, lv_color_hex(TC_BG), 0);
    lv_obj_set_style_bg_opa(edit_cont, LV_OPA_COVER, 0);
    if (ui::landscape() || ui::roomy()) {   // sobra ancho: tarjeta compacta que deja ver el resto
      const int w = ui::landscape() ? std::max(200, (ui::width() - ui::rail()) / 2 + 2) : 270;
      lv_obj_set_size(edit_cont, w, ui::landscape() ? ui::height() : std::min<int>(ui::height() - 16, 320));
      if (ui::landscape()) lv_obj_align(edit_cont, LV_ALIGN_RIGHT_MID, 8, 0);   // todo el lado derecho
      else lv_obj_align(edit_cont, LV_ALIGN_CENTER, 0, 0);
      lv_obj_set_style_radius(edit_cont, ui::landscape() ? 0 : 16, 0);
      if (ui::landscape()) lv_obj_set_style_border_side(edit_cont, LV_BORDER_SIDE_LEFT, 0);
    } else lv_obj_set_style_border_side(edit_cont, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(edit_cont, 1, 0);
    lv_obj_set_style_border_color(edit_cont, lv_color_hex(TC_BORDER), 0);
  }
  lv_obj_set_flex_flow(edit_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(edit_cont, ui::modern() ? 8 : 0, 0);
  lv_obj_set_style_pad_row(edit_cont, ui::modern() ? 8 : 0, 0);

  {
    // fila superior: [ valor ] [ X ]  (X = salir sin cambiar nada)
    lv_obj_t *top = lv_obj_create(edit_cont);
    lv_obj_move_to_index(top, 0);
    lv_obj_clear_flag(top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(top, 0, 0);
    lv_obj_set_style_pad_column(top, 8, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_parent(input, top);
    lv_obj_set_style_bg_color(input, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_border_width(input, 1, 0);
    lv_obj_set_style_border_color(input, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_radius(input, 10, 0);
    lv_obj_set_style_text_font(input, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(input, lv_color_hex(TC_TITLE), 0);
    lv_obj_t *x = lv_btn_create(top);
    lv_obj_set_size(x, 48, 42);
    lv_obj_set_style_bg_color(x, lv_color_hex(TC_DANGER), 0);
    lv_obj_set_style_radius(x, 10, 0);
    lv_obj_set_style_shadow_width(x, 0, 0);
    lv_obj_t *xl = lv_label_create(x);
    lv_label_set_text(xl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(xl, lv_color_white(), 0);
    lv_obj_center(xl);
    if (ui::landscape()) {
      title = lv_obj_create(edit_cont);
      lv_obj_remove_style_all(title);
      lv_obj_move_to_index(title, 0);
      lv_obj_set_size(title, LV_PCT(100), 30);
      lv_obj_t *tl = lv_label_create(title);
      lv_label_set_text(tl, "Enter temperature:");
      lv_obj_set_style_text_font(tl, &lv_font_montserrat_16, 0);
      lv_obj_set_style_text_color(tl, lv_color_hex(TC_TITLE), 0);
      lv_obj_align(tl, LV_ALIGN_LEFT_MID, 4, 0);
    }
    lv_obj_add_event_cb(x, [](lv_event_t *e) {
      Numpad *np = (Numpad*)e->user_data;
      lv_obj_add_flag(np->edit_cont, LV_OBJ_FLAG_HIDDEN);
      lv_obj_move_background(np->edit_cont);
      lv_textarea_set_text(np->input, "");
    }, LV_EVENT_CLICKED, this);
  }
  lv_obj_set_width(input, LV_SIZE_CONTENT);
  lv_obj_set_flex_grow(input, 1);
  lv_textarea_set_one_line(input, true);

  lv_obj_set_size(kb, LV_PCT(100), LV_PCT(85));
  static const char * kb_map[] = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n", LV_SYMBOL_BACKSPACE, "0", LV_SYMBOL_OK, NULL };
  static const lv_btnmatrix_ctrl_t kb_ctrl[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
  lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_USER_1, kb_map, kb_ctrl);
  
  lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_USER_1);
  lv_keyboard_set_textarea(kb, input);
  if (ui::modern()) {
    lv_obj_set_flex_grow(kb, 1);
    lv_obj_set_style_bg_opa(kb, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(kb, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(kb, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(kb, 6, LV_PART_MAIN);
    lv_obj_set_style_bg_color(kb, lv_color_hex(TC_CARD), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(TC_CARD_PRESSED), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, lv_color_hex(TC_BORDER), LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 12, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(TC_TITLE), LV_PART_ITEMS);
    lv_obj_set_style_text_font(kb, &lv_font_montserrat_18, LV_PART_ITEMS);
  }

  // lv_textarea_del_char() returns immediately (no VALUE_CHANGED) when cur_pos==0.
  // So if the keyboard fires VALUE_CHANGED for backspace but the textarea did NOT
  // fire its own VALUE_CHANGED, del_char was a no-op → field was already empty → dismiss.
  lv_obj_add_event_cb(kb, [](lv_event_t *e) {
    Numpad *np = (Numpad*)e->user_data;
    bool changed = np->field_changed_this_press;
    np->field_changed_this_press = false;
    if (lv_btnmatrix_get_selected_btn(lv_event_get_target(e)) == 9
        && !changed
        && lv_textarea_get_text(np->input)[0] == '\0') {
      lv_obj_add_flag(np->edit_cont, LV_OBJ_FLAG_HIDDEN);
      lv_obj_move_background(np->edit_cont);
      lv_textarea_set_text(np->input, "");
    }
  }, LV_EVENT_VALUE_CHANGED, this);

  lv_obj_add_event_cb(input, &Numpad::_handle_input, LV_EVENT_ALL, this);
  // lv_obj_add_event_cb(edit_cont, &Numpad::_handle_defocused, LV_EVENT_DEFOCUSED, this);
}

Numpad::~Numpad() {
  if (edit_cont != NULL) {
    lv_obj_del(edit_cont);
    edit_cont = NULL;
  }
}

void Numpad::set_callback(std::function<void(double)> cb) {
  ready_cb = cb;
}

void Numpad::handle_input(lv_event_t *e) {
  const lv_event_code_t code = lv_event_get_code(e);

  // if(code == LV_EVENT_FOCUSED) {
  //   spdlog::debug("input focused");
  //   lv_keyboard_set_textarea(kb, input);
  //   // lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
  // }
  

  // if(code == LV_EVENT_DEFOCUSED) {
  //   // lv_keyboard_set_textarea(kb, NULL);
  //   // lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  //   spdlog::debug("input defocused");
  //   lv_obj_add_flag(edit_cont, LV_OBJ_FLAG_HIDDEN);
  //   lv_obj_move_background(edit_cont);
  //   lv_textarea_set_text(input, "");
  //   lv_keyboard_set_textarea(kb, NULL);
  // }

  if (code == LV_EVENT_VALUE_CHANGED) {
    field_changed_this_press = true;
  }

  if (code == LV_EVENT_CANCEL) {
    lv_obj_add_flag(edit_cont, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_background(edit_cont);
  }
  
  if (code == LV_EVENT_READY) {
    // input validation, e.g. range
    std::string value = std::string(lv_textarea_get_text(input));
    if (value.length() > 0) {
      ready_cb(std::stod(value));
    }

    lv_obj_add_flag(edit_cont, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_background(edit_cont);
    lv_textarea_set_text(input, "");
  }
}

// void Numpad::handle_defocused(lv_event_t *e) {
//   const lv_event_code_t code = lv_event_get_code(e);

//   if (code == LV_EVENT_DEFOCUSED) {
//     spdlog::debug("numpad group defocused");
//     lv_obj_add_flag(edit_cont, LV_OBJ_FLAG_HIDDEN);
//     lv_obj_move_background(edit_cont);
//     lv_textarea_set_text(input, "");
//   }
// }

void Numpad::hide() {
  lv_obj_add_flag(edit_cont, LV_OBJ_FLAG_HIDDEN);
  lv_textarea_set_text(input, "");
}

void Numpad::foreground_reset(int initial, lv_obj_t *anchor) {
  spdlog::trace("resetting foreground with initial {}", initial);
  if (initial > 0) {
    // Kobra: campo vacío al abrir; el valor actual se ve en gris de fondo
    lv_textarea_set_text(input, "");
    lv_textarea_set_placeholder_text(input, fmt::format("{}", initial).c_str());
  } else if (false) {
    /* Place the cursor at the end so the next digit appends; selecting all
     * would let a fresh number replace the value but feels surprising. */
    lv_textarea_set_cursor_pos(input, LV_TEXTAREA_CURSOR_LAST);
  } else {
    lv_textarea_set_text(input, "");
  }
  field_changed_this_press = false;  // lv_textarea_set_text fires VALUE_CHANGED; clear it so it doesn't bleed into the first key press
  lv_obj_clear_flag(edit_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(edit_cont);
  if (title != NULL && anchor != NULL) {   // el campo, centrado con la tarjeta de temperatura
    lv_obj_update_layout(edit_cont);
    lv_area_t a, e;
    lv_obj_get_coords(anchor, &a);
    lv_obj_get_coords(edit_cont, &e);
    const int h = (a.y1 + a.y2) / 2 - e.y1 - ui::px(21 + 8 + 8);
    (lv_obj_set_height)(title, std::max<int>(h, ui::px(18)));
  }
}
