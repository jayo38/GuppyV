#include <string>
#include "theme_colors.h"
#include "button_container.h"
#include "config.h"
#include "utils.h"
#include "spdlog/spdlog.h"

LV_IMG_DECLARE(arrow_left);

ButtonContainer::ButtonContainer(lv_obj_t *parent,
  const void *btn_img,
  const char *text,
  lv_event_cb_t cb,
  void *user_data,
  const std::string &prompt,
  const std::function<void()> &pcb)
  : btn_cont(lv_obj_create(parent))
  , btn(lv_imgbtn_create(btn_cont))
  , label(lv_label_create(btn_cont))
  , prompt_text(prompt)
  , prompt_callback(pcb)
{
  lv_obj_set_style_pad_all(btn_cont, 0, 0);
  lv_obj_set_style_pad_row(btn_cont, 0, 0);
  lv_obj_set_style_pad_bottom(btn_cont, 5, 0);
  auto width_scale = (double)lv_disp_get_physical_hor_res(NULL) / 800.0;
  /* Tarjeta moderna 2026: superficie charcoal con borde fino 1px */
  lv_obj_set_size(btn_cont, 78, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(btn_cont, 6, 0);
  lv_obj_set_style_pad_row(btn_cont, 6, 0);
  lv_obj_set_style_radius(btn_cont, 14, 0);
  lv_obj_set_style_border_width(btn_cont, 1, 0);
  lv_obj_set_style_border_color(btn_cont, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_bg_color(btn_cont, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_bg_opa(btn_cont, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(btn_cont, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(btn_cont, lv_color_hex(TC_DISABLED), LV_STATE_DISABLED);
  (void)width_scale;
  lv_obj_set_flex_flow(btn_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(btn_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(btn_cont, LV_OBJ_FLAG_SCROLLABLE);
  // lv_obj_add_style(btn_cont, &style, LV_PART_MAIN);
  lv_imgbtn_set_src(btn, LV_IMGBTN_STATE_RELEASED, NULL, btn_img, NULL);
  lv_obj_set_width(btn, LV_SIZE_CONTENT);
  /* Contenedor limpio del icono outline (sin globo pesado detras) */
  lv_obj_t *bubble = lv_obj_create(btn_cont);
  lv_obj_move_to_index(bubble, 0);
  lv_obj_set_size(bubble, 34, 34);
  lv_obj_set_style_radius(bubble, 10, 0);
  lv_obj_set_style_border_width(bubble, 0, 0);
  lv_obj_set_style_pad_all(bubble, 0, 0);
  lv_obj_set_style_bg_opa(bubble, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_color(bubble, lv_theme_get_color_primary(bubble), 0);
  lv_obj_set_style_bg_color(bubble, lv_color_hex(TC_DISABLED), LV_STATE_DISABLED);
  lv_obj_clear_flag(bubble, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(bubble, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(bubble, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_set_parent(btn, bubble);
  lv_obj_center(btn);
  lv_obj_set_style_img_recolor(btn, lv_color_hex(TC_ACCENT), 0);
  lv_obj_set_style_img_recolor_opa(btn, LV_OPA_COVER, 0);
  lv_obj_set_style_img_recolor(btn, lv_color_hex(TC_ACCENT), LV_STATE_PRESSED);
  lv_obj_set_style_img_recolor(btn, lv_color_hex(TC_ICON_DISABLED), LV_STATE_DISABLED);
  // lv_obj_align(btn, LV_ALIGN_CENTER, 0, 0);
  // lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 0);

  lv_obj_add_flag(btn, LV_OBJ_FLAG_EVENT_BUBBLE);
  // lv_obj_add_flag(btn_cont, LV_OBJ_FLAG_EVENT_BUBBLE);

  Config *conf = Config::get_instance();
  auto estop = conf->get_json("/prompt_emergency_stop");
  auto prompt_estop = estop.is_null() ? false : estop.template get<bool>();

  if (cb != NULL && !pcb) {
    lv_obj_add_event_cb(btn_cont, &ButtonContainer::_handle_callback, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(btn_cont, &ButtonContainer::_handle_callback, LV_EVENT_RELEASED, this);

    lv_obj_add_event_cb(btn_cont, cb, LV_EVENT_CLICKED, user_data);
  } else if (cb != NULL && pcb) {
    if (prompt_text == "Do you want to emergency stop?" && !prompt_estop) {
      lv_obj_add_event_cb(btn_cont, &ButtonContainer::_handle_callback, LV_EVENT_PRESSED, this);
      lv_obj_add_event_cb(btn_cont, &ButtonContainer::_handle_callback, LV_EVENT_RELEASED, this);

      lv_obj_add_event_cb(btn_cont, cb, LV_EVENT_CLICKED, user_data);
    } else {
      lv_obj_add_event_cb(btn_cont, [](lv_event_t *e) {
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_CLICKED) {
          ((ButtonContainer *)e->user_data)->handle_prompt();
        }
        }, LV_EVENT_CLICKED, this);
    }
  }

  lv_label_set_text(label, text);
  lv_obj_set_size(label, LV_PCT(100), LV_SIZE_CONTENT);
  {
    std::string t = text ? text : "";
    uint32_t col = TC_ACCENT;
    if (t == "Stop") col = TC_DANGER;
    else if (t == "Motor Off") col = TC_WARN;
    else if (t == "Back") { col = TC_TEXT2; set_image(&arrow_left); }
    else if (t == "E-Stop" || t == "Emergency Stop" || t == "Cancel" || t == "Clear") col = TC_DANGER;
    else if (t.find("Restart") != std::string::npos || t.find("Reset") != std::string::npos) col = TC_WARN;
    set_accent(lv_color_hex(col));
  }
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(TC_ICON_DISABLED), LV_STATE_DISABLED);
  lv_obj_set_style_text_color(label, lv_color_hex(TC_TITLE), 0);

  /* On small screens (e.g. 480x272 KE) the theme's default m12 truncates 7-8 char
   * button labels like "Spoolman"/"Cooldown"/"Reload"/"Modified". Use m10 globally
   * so all panels get readable, non-wrapping labels without each having to override. */
  if (ui::modern()) {
    /* GuppyV: letra mas grande en vertical (pantalla de inicio, Tune, etc.).
     * Al conocer el ancho real del boton se elige 16, 14 o 12 para que el texto
     * quepa siempre en una sola linea (nada de "Hom e All"). */
    lv_obj_set_style_text_font(label, &lv_font_montserrat_16, 0);
    lv_obj_add_event_cb(btn_cont, [](lv_event_t *e) {
      lv_obj_t *c = lv_event_get_target(e);
      if (lv_obj_has_flag(c, LV_OBJ_FLAG_USER_1)) return;  // letra fijada por el panel
      lv_obj_t *l = (lv_obj_t *)lv_event_get_user_data(e);
      // horizontal bajo (480x272): el icono y el texto no caben en 50 px; se juntan
      lv_obj_t *ic = lv_obj_get_child(c, 0);
      if (ui::landscape() && ic != NULL && !lv_obj_has_flag(ic, LV_OBJ_FLAG_HIDDEN)
          && lv_obj_get_style_flex_flow(c, 0) == LV_FLEX_FLOW_COLUMN) {
        // al montar la pantalla el boton pasa por tamanos pequenos: si luego crece, se deshace
        const bool low = (lv_obj_get_height)(c) < ui::px(66);
        if (low && !lv_obj_has_flag(ic, LV_OBJ_FLAG_USER_2)) {
          lv_obj_add_flag(ic, LV_OBJ_FLAG_USER_2);
          lv_obj_set_user_data(ic, (void *)(intptr_t)lv_obj_get_style_height(ic, 0));
          lv_obj_set_style_pad_ver(c, 2, 0);
          lv_obj_set_style_pad_row(c, 0, 0);
        }
        if (low) lv_obj_set_height(ic, (lv_obj_get_height)(c) >= ui::px(53) ? 32 : 26);
        else if (lv_obj_has_flag(ic, LV_OBJ_FLAG_USER_2)) {
          lv_obj_clear_flag(ic, LV_OBJ_FLAG_USER_2);
          lv_obj_set_style_pad_ver(c, 6, 0);
          lv_obj_set_style_pad_row(c, 6, 0);
          (lv_obj_set_height)(ic, (lv_coord_t)(intptr_t)lv_obj_get_user_data(ic));
        }
      }
      lv_coord_t avail = lv_obj_get_content_width(c) - ui::px(4);
      bool wide_icon = (lv_obj_get_style_flex_flow(c, 0) == LV_FLEX_FLOW_ROW)
        && lv_obj_get_child_cnt(c) > 0
        && !lv_obj_has_flag(lv_obj_get_child(c, 0), LV_OBJ_FLAG_HIDDEN);
      if (wide_icon) {
        avail -= lv_obj_get_width(lv_obj_get_child(c, 0)) + lv_obj_get_style_pad_column(c, 0);
      }
      if (avail <= 0) return;
      const char *txt = lv_label_get_text(l);
      static const lv_font_t *fonts_col[] = {&lv_font_montserrat_16, &lv_font_montserrat_14, &lv_font_montserrat_12};
      static const lv_font_t *fonts_row[] = {&lv_font_montserrat_14, &lv_font_montserrat_12, &lv_font_montserrat_10};
      const lv_font_t **fonts = wide_icon ? fonts_row : fonts_col;
      const lv_font_t *pick = fonts[2];
      for (int i = 0; i < 3; i++) {
        lv_point_t sz;
        lv_txt_get_size(&sz, txt, fonts[i], 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (sz.x <= avail) { pick = fonts[i]; break; }
      }
      if (lv_obj_get_style_text_font(l, 0) != ui::font(pick))
        lv_obj_set_style_text_font(l, pick, 0);
    }, LV_EVENT_SIZE_CHANGED, label);
  } else if (lv_disp_get_physical_hor_res(NULL) <= 480) {
    lv_obj_set_style_text_font(label, &lv_font_montserrat_12, 0);
  }

  // lv_obj_align_to(label, btn, LV_ALIGN_OUT_BOTTOM_MID, 0, 0);
  // lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, 5);
  // lv_obj_set_style_border_width(btn_cont, 2, 0);
}

ButtonContainer::~ButtonContainer() {
}

lv_obj_t *ButtonContainer::get_container() {
  return btn_cont;
}

lv_obj_t *ButtonContainer::get_button() {
  return btn;
}

lv_obj_t *ButtonContainer::get_label() {
  return label;
}

void ButtonContainer::set_text(const char *text) {
  lv_label_set_text(label, text);
}

void ButtonContainer::disable() {
  lv_obj_add_state(btn, LV_STATE_DISABLED);
  lv_obj_add_state(lv_obj_get_parent(btn), LV_STATE_DISABLED);
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(lv_obj_get_parent(btn)); i++)
    lv_obj_add_state(lv_obj_get_child(lv_obj_get_parent(btn), i), LV_STATE_DISABLED);
  lv_obj_add_state(btn_cont, LV_STATE_DISABLED);
  lv_obj_add_state(label, LV_STATE_DISABLED);

}

void ButtonContainer::enable() {
  lv_obj_clear_state(btn, LV_STATE_DISABLED);
  lv_obj_clear_state(lv_obj_get_parent(btn), LV_STATE_DISABLED);
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(lv_obj_get_parent(btn)); i++)
    lv_obj_clear_state(lv_obj_get_child(lv_obj_get_parent(btn), i), LV_STATE_DISABLED);
  lv_obj_clear_state(btn_cont, LV_STATE_DISABLED);
  lv_obj_clear_state(label, LV_STATE_DISABLED);
}

void ButtonContainer::hide() {
  lv_obj_add_flag(btn_cont, LV_OBJ_FLAG_HIDDEN);
}

void ButtonContainer::set_image(const void *img) {
  lv_imgbtn_set_src(btn, LV_IMGBTN_STATE_RELEASED, NULL, img, NULL);
  lv_obj_t *bub = lv_obj_get_parent(btn);
  for (uint32_t i = 0; bub && i < lv_obj_get_child_cnt(bub); i++) {
    lv_obj_t *c = lv_obj_get_child(bub, i);
    if (c != btn && lv_obj_check_type(c, &lv_img_class)) lv_img_set_src(c, img);
  }
}

void ButtonContainer::handle_callback(lv_event_t *e) {
  const lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    lv_imgbtn_set_state(btn, LV_IMGBTN_STATE_PRESSED);
  } else if (code == LV_EVENT_RELEASED) {
    lv_imgbtn_set_state(btn, LV_IMGBTN_STATE_RELEASED);
  }
}

void ButtonContainer::handle_prompt() {
  // Safe action on the left, destructive on the right (red).
  static const char *btns[] = {"Cancel", "Confirm", ""};

  lv_obj_t *mbox1 = lv_msgbox_create(NULL, NULL, prompt_text.c_str(), btns, false);
  KUtils::style_lock_mbox(mbox1);
  lv_obj_t *btnm = lv_msgbox_get_btns(mbox1);

  // Draw the right (Confirm) button in red.
  lv_obj_add_event_cb(btnm, [](lv_event_t *e) {
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
    if (dsc->part == LV_PART_ITEMS && dsc->id == 1) {
      dsc->rect_dsc->bg_color = lv_color_hex(TC_DANGER_DARK);
      dsc->rect_dsc->bg_opa   = LV_OPA_COVER;
      dsc->label_dsc->color   = lv_color_white();
    }
  }, LV_EVENT_DRAW_PART_BEGIN, NULL);

  lv_obj_add_event_cb(mbox1, [](lv_event_t *e) {
    lv_obj_t *obj = lv_obj_get_parent(lv_event_get_target(e));
    uint32_t clicked_btn = lv_msgbox_get_active_btn(obj);
    if (clicked_btn == 1) {
      ((ButtonContainer *)e->user_data)->run_callback();
    }
    lv_msgbox_close(obj);
  }, LV_EVENT_VALUE_CHANGED, this);

  lv_obj_center(mbox1);
}

void ButtonContainer::run_callback() {
  prompt_callback();
}

/* Tarjeta 2026 de alto contraste: icono outline limpio directo sobre tarjeta oscura */
void ButtonContainer::set_accent(lv_color_t c) {
  lv_color_t base = lv_color_hex(TC_CARD);
  lv_obj_t *bub = lv_obj_get_parent(btn);
  lv_obj_set_style_bg_color(btn_cont, base, 0);
  lv_obj_set_style_bg_color(btn_cont, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(btn_cont, 1, 0);
  lv_obj_set_style_border_color(btn_cont, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_bg_opa(bub, LV_OPA_TRANSP, 0);
  lv_obj_set_style_img_recolor(btn, c, 0);
  lv_obj_set_style_img_recolor(btn, c, LV_STATE_PRESSED);
  /* Si es un boton wide sin icono (bubble oculto), darle estilo de accion claro */
  if (lv_obj_has_flag(bub, LV_OBJ_FLAG_HIDDEN)) {
    uint32_t c32 = lv_color_to32(c) & 0xFFFFFF;
    if (c32 == (TC_TEXT2 & 0xFFFFFF)) {
      lv_obj_set_style_bg_color(btn_cont, lv_color_hex(TC_BACK_BG), 0);
      lv_obj_set_style_border_color(btn_cont, lv_color_hex(TC_BORDER), 0);
      lv_obj_set_style_text_color(label, lv_color_hex(TC_TITLE), 0);
    } else if (c32 == (TC_ACCENT & 0xFFFFFF)) {
      lv_obj_set_style_bg_color(btn_cont, lv_color_hex(TC_ACCENT_BG2), 0);
      lv_obj_set_style_border_color(btn_cont, c, 0);
      lv_obj_set_style_text_color(label, lv_color_hex(TC_ACCENT_LIGHT), 0);
    } else {
      lv_obj_set_style_bg_color(btn_cont, lv_color_mix(c, base, 36), 0);
      lv_obj_set_style_border_color(btn_cont, lv_color_mix(c, lv_color_hex(TC_BORDER), 110), 0);
      lv_obj_set_style_text_color(label, c, 0);
    }
  }
  /* make_compact: el icono visible es un lv_img hermano dentro de la burbuja */
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(bub); i++) {
    lv_obj_t *ch = lv_obj_get_child(bub, i);
    if (ch != btn && lv_obj_check_type(ch, &lv_img_class))
      lv_obj_set_style_img_recolor(ch, c, 0);
  }
}

/* Boton horizontal: icono a la izquierda, titulo y descripcion a la derecha.
 * bubble_size <= 0 -> sin icono (boton compacto solo texto). */
void ButtonContainer::make_wide(const char *desc, int bubble_size) {
  lv_obj_t *bub = lv_obj_get_child(btn_cont, 0);
  lv_obj_set_flex_flow(btn_cont, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_all(btn_cont, 8, 0);
  lv_obj_set_style_pad_column(btn_cont, 8, 0);
  lv_color_t c = lv_obj_get_style_img_recolor(btn, 0);
  const bool has_desc = (desc != NULL);
  if (bubble_size > 0) {
    lv_obj_set_flex_align(btn_cont,
      has_desc ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,
      LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(bub, bubble_size, bubble_size);
    lv_obj_set_style_radius(bub, 10, 0);
  } else {
    lv_obj_set_flex_align(btn_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(bub, LV_OBJ_FLAG_HIDDEN);
    if (std::string(lv_label_get_text(label)) == "Back") lv_label_set_text(label, LV_SYMBOL_LEFT "  Back");
    set_accent(c);
  }
  lv_obj_t *col = lv_obj_create(btn_cont);
  lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  if (bubble_size > 0 && has_desc) lv_obj_set_flex_grow(col, 1);
  lv_obj_set_style_pad_all(col, 0, 0);
  lv_obj_set_style_pad_row(col, 2, 0);
  lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(col, 0, 0);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_parent(label, col);
  lv_obj_set_width(label, (bubble_size > 0 && has_desc) ? LV_PCT(100) : LV_SIZE_CONTENT);
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_set_style_text_align(label, (bubble_size > 0 && has_desc) ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
  if (desc) {
    lv_obj_t *d = lv_label_create(col);
    lv_label_set_text(d, desc);
    lv_obj_set_style_text_font(d, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(d, lv_color_hex(TC_TEXT2), 0);
  }
}

/* Icono compacto (nuestros iconos outline ya son 30px nitidos: evitar escalado borroso). */
void ButtonContainer::make_compact(int bubble, uint16_t zoom) {
  lv_obj_t *b = lv_obj_get_child(btn_cont, 0);
  lv_obj_set_size(b, bubble, bubble);
  lv_obj_set_style_radius(b, 8, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
  uint16_t z = (zoom < 180) ? 205 : 256;
  lv_obj_t *img = lv_img_create(b);
  lv_img_set_src(img, lv_imgbtn_get_src_middle(btn, LV_IMGBTN_STATE_RELEASED));
  if (z != 256) {
    lv_img_set_zoom(img, z);
    lv_img_set_antialias(img, true);
  }
  lv_obj_set_style_img_recolor(img, lv_obj_get_style_img_recolor(btn, 0), 0);
  lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
  lv_obj_set_style_img_recolor(img, lv_color_hex(TC_ICON_DISABLED), LV_STATE_DISABLED);
  lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(img, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_center(img);
  lv_obj_add_flag(btn, LV_OBJ_FLAG_HIDDEN);
}

void ButtonContainer::make_flat(int bubble) {
  lv_obj_set_style_bg_opa(btn_cont, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(btn_cont, 0, 0);
  lv_obj_set_style_bg_opa(btn_cont, LV_OPA_50, LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(btn_cont, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
  if (bubble > 0) {
    lv_obj_t *b = lv_obj_get_child(btn_cont, 0);
    lv_obj_set_size(b, bubble, bubble);
    lv_obj_set_style_radius(b, bubble / 4, 0);
  }
}
