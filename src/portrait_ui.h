#ifndef __PORTRAIT_UI_H__
#define __PORTRAIT_UI_H__

/* Ayudas de estilo para las pantallas verticales (grupo 5 del rediseno). */

#include "lvgl/lvgl.h"
#include "theme_colors.h"
#include "button_container.h"

#include <cstring>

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
  return pui_label(parent, text, &lv_font_montserrat_18, TC_TITLE);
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

/* boton de texto que reparte el ancho de la fila */
static inline lv_obj_t *pui_btn(lv_obj_t *row, const char *txt, uint32_t bg, lv_color_t fg) {
  lv_obj_t *b = lv_btn_create(row);
  lv_obj_set_size(b, 10, 46);
  lv_obj_set_flex_grow(b, 1);
  lv_obj_set_style_radius(b, 14, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_t *l = pui_label(b, txt, &lv_font_montserrat_16, TC_TITLE);
  lv_obj_set_style_text_color(l, fg, 0);
  lv_obj_center(l);
  return b;
}

/* Back de una ButtonContainer: ancho, al final de la columna */
static inline void pui_back(ButtonContainer &b) {
  lv_obj_t *c = b.get_container();
  lv_obj_clear_flag(c, LV_OBJ_FLAG_FLOATING);
  b.make_wide(NULL, 0);
  lv_obj_set_size(c, LV_PCT(100), 44);
  lv_obj_move_to_index(c, -1);
}

/* La tecla que cierra el teclado (dibujo de un teclado) pasa a poner "< Back".
 * Solo cambia el dibujo: LVGL la sigue tratando igual en todos sus modos. */
static inline void pui_kb_back(lv_obj_t *kb) {
  auto cb = [](lv_event_t *e) {
    static lv_coord_t key_w = 0;   // al acabar, LVGL ya ha encogido draw_area al texto
    lv_obj_draw_part_dsc_t *d = lv_event_get_draw_part_dsc(e);
    if (d->part != LV_PART_ITEMS) return;
    const char *t = lv_btnmatrix_get_btn_text(lv_event_get_target(e), d->id);
    if (t == NULL || strcmp(t, LV_SYMBOL_KEYBOARD) != 0) return;
    if (lv_event_get_code(e) == LV_EVENT_DRAW_PART_BEGIN) {
      d->label_dsc->opa = LV_OPA_TRANSP;
      key_w = lv_area_get_width(d->draw_area);
      return;
    }
    const char *txt = LV_SYMBOL_LEFT " Back";
    const lv_font_t *f = &lv_font_montserrat_14;
    lv_point_t sz;
    lv_txt_get_size(&sz, txt, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (sz.x > key_w - 6) {
      f = &lv_font_montserrat_12;
      lv_txt_get_size(&sz, txt, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    }
    if (sz.x > key_w - 4) {
      txt = "Back";
      lv_txt_get_size(&sz, txt, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    }
    lv_draw_label_dsc_t l = *d->label_dsc;
    l.opa = LV_OPA_COVER;
    l.font = ui::font(f);
    l.align = LV_TEXT_ALIGN_CENTER;
    l.flag = LV_TEXT_FLAG_EXPAND;
    lv_area_t a = *d->draw_area;
    a.y1 += (lv_area_get_height(&a) - sz.y) / 2;
    a.y2 = a.y1 + sz.y;
    a.x1 += (lv_area_get_width(&a) - sz.x) / 2;
    a.x2 = a.x1 + sz.x;
    lv_draw_label(d->draw_ctx, &l, &a, txt, NULL);
  };
  lv_obj_add_event_cb(kb, cb, LV_EVENT_DRAW_PART_BEGIN, NULL);
  lv_obj_add_event_cb(kb, cb, LV_EVENT_DRAW_PART_END, NULL);
}

#endif // __PORTRAIT_UI_H__
