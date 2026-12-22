#pragma once
#include "lvgl/lvgl.h"
#include "theme_colors.h"

/* Barra de scroll propia en el lado IZQUIERDO de una lista.
 * Carril gris oscuro + pulgar azul, 10 px de ancho. Se dibuja en el padre
 * de la lista (no dentro), asi no interfiere con los elementos de la lista.
 * Uso: add_left_scrollbar(lista); */
#define LSB_W 10

struct LeftScrollbar { lv_obj_t *list, *track, *thumb; lv_coord_t pad0; };

static inline void left_scrollbar_update(LeftScrollbar *sb) {
  lv_obj_t *l = sb->list;
  lv_coord_t h = lv_obj_get_height(l);
  lv_coord_t top = lv_obj_get_scroll_top(l);
  lv_coord_t bottom = lv_obj_get_scroll_bottom(l);
  if (top < 0) top = 0;
  if (bottom < 0) bottom = 0;
  lv_coord_t total = h + top + bottom;
  bool fits = total <= h + 2;
  bool hidden = h <= 0 || lv_obj_has_flag(l, LV_OBJ_FLAG_HIDDEN);
  bool hide = hidden || fits;
  if (!hidden) {
    /* el carril solo reserva sitio cuando hay algo que desplazar */
    lv_coord_t pad = fits ? sb->pad0 : ui::px(LSB_W + 8);
    if (lv_obj_get_style_pad_left(l, 0) != pad) (lv_obj_set_style_pad_left)(l, pad, 0);
  }
  if (hide) {
    lv_obj_add_flag(sb->track, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sb->thumb, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_clear_flag(sb->track, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(sb->thumb, LV_OBJ_FLAG_HIDDEN);
  lv_coord_t x = lv_obj_get_x(l) + ui::px(2);
  lv_coord_t y0 = lv_obj_get_y(l) + ui::px(4);
  lv_coord_t th_total = h - ui::px(8);
  lv_coord_t th = (lv_coord_t)((int64_t)th_total * h / total);
  if (th < ui::px(30)) th = ui::px(30);
  lv_coord_t y = (lv_coord_t)((int64_t)(th_total - th) * top / (total - h));
  // medidas ya reales: entre parentesis para no escalarlas otra vez
  const lv_coord_t w = ui::px(LSB_W);
  (lv_obj_set_pos)(sb->track, x, y0);
  (lv_obj_set_size)(sb->track, w, th_total);
  (lv_obj_set_pos)(sb->thumb, x, y0 + y);
  (lv_obj_set_size)(sb->thumb, w, th);
}

static inline lv_obj_t *left_scrollbar_part(lv_obj_t *parent, lv_color_t c) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(o, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_bg_color(o, c, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  return o;
}

static inline void add_left_scrollbar(lv_obj_t *list) {
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_t *parent = lv_obj_get_parent(list);
  LeftScrollbar *sb = new LeftScrollbar;
  sb->pad0 = lv_obj_get_style_pad_left(list, 0);
  lv_obj_set_style_pad_left(list, LSB_W + 8, 0);
  sb->list = list;
  sb->track = left_scrollbar_part(parent, lv_color_hex(TC_SCROLL_TRACK));
  sb->thumb = left_scrollbar_part(parent, lv_theme_get_color_primary(list));
  lv_obj_add_event_cb(list, [](lv_event_t *e) {
    left_scrollbar_update((LeftScrollbar *)e->user_data);
  }, LV_EVENT_SCROLL, sb);
  /* refresco periodico: cubre cambios de contenido y de tamano */
  lv_timer_create([](lv_timer_t *t) {
    left_scrollbar_update((LeftScrollbar *)t->user_data);
  }, 150, sb);
}
