#ifndef __PORTRAIT_UI_H__
#define __PORTRAIT_UI_H__

/* Ayudas de estilo para las pantallas verticales (grupo 5 del rediseno). */

#include "lvgl/lvgl.h"
#include "theme_colors.h"
#include "button_container.h"

static inline void pui_card_style(lv_obj_t *o, uint32_t border = TC_BORDER, uint32_t bg = TC_CARD) {
  lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, 14, 0);
  lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
  lv_obj_set_style_shadow_width(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
}

static inline lv_obj_t *pui_card(lv_obj_t *parent, uint32_t border = TC_BORDER, uint32_t bg = TC_CARD) {
  lv_obj_t *c = lv_obj_create(parent);
  lv_obj_set_size(c, LV_PCT(100), LV_SIZE_CONTENT);
  pui_card_style(c, border, bg);
  lv_obj_set_style_pad_all(c, 10, 0);
  lv_obj_set_style_pad_row(c, 4, 0);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  return c;
}

static inline lv_obj_t *pui_label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                                  uint32_t color) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  return l;
}

static inline lv_obj_t *pui_title(lv_obj_t *parent, const char *text) {
  return pui_label(parent, text, &lv_font_montserrat_16, TC_TITLE);
}

/* columna que se desplaza, ocupa el espacio libre */
static inline lv_obj_t *pui_list(lv_obj_t *parent) {
  lv_obj_t *l = lv_obj_create(parent);
  lv_obj_set_width(l, LV_PCT(100));
  lv_obj_set_flex_grow(l, 1);
  lv_obj_set_style_bg_opa(l, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(l, 0, 0);
  lv_obj_set_style_pad_all(l, 0, 0);
  lv_obj_set_style_pad_row(l, 8, 0);
  lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
  return l;
}

/* fila: texto a la izquierda, widget a la derecha */
static inline lv_obj_t *pui_row(lv_obj_t *parent) {
  lv_obj_t *r = lv_obj_create(parent);
  lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(r, 0, 0);
  lv_obj_set_style_pad_all(r, 0, 0);
  lv_obj_set_style_pad_column(r, 8, 0);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  return r;
}

/* Back de una ButtonContainer: ancho, al final de la columna */
static inline void pui_back(ButtonContainer &b) {
  lv_obj_t *c = b.get_container();
  lv_obj_clear_flag(c, LV_OBJ_FLAG_FLOATING);
  b.make_wide(NULL, 0);
  lv_obj_set_size(c, LV_PCT(100), 44);
  lv_obj_move_to_index(c, -1);
}

#endif // __PORTRAIT_UI_H__
