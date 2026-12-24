#ifndef __UI_SCALE_H__
#define __UI_SCALE_H__

/* Escala de la interfaz. Todas las pantallas se dibujan con las medidas de la
 * Kobra 3 (272x480 en vertical, unos 370 de alto en horizontal) y aqui se
 * multiplican por ui::scale() para llenar pantallas mas grandes.
 * El Makefile incluye este archivo en todos los .cpp: las funciones de LVGL que
 * reciben pixeles, letras o iconos pasan por ui:: sin tocar cada pantalla.
 * Con escala 1 (Kobra) no cambia nada.
 * Si la medida ya es real (viene de lv_obj_get_width...), llamar a la funcion
 * entre parentesis para no escalarla dos veces: (lv_obj_set_width)(obj, w). */

#include "lvgl/lvgl.h"

namespace ui {
  void set_screen(int w, int h);       // antes de crear nada
  double scale();
  bool landscape();
  bool roomy();                        // vertical ancho (3:4): sobra sitio a los lados
  // Diseno 2026 tambien en horizontal. Las ramas viejas (GuppyScreen original)
  // que quedan detras de !modern() no se compilan.
  constexpr bool modern() { return true; }
  lv_coord_t width();                  // tamano en medidas de diseno
  lv_coord_t height();
  lv_coord_t rail();                   // ancho de la barra lateral (horizontal)
  lv_coord_t px(lv_coord_t v);         // deja igual LV_PCT, LV_SIZE_CONTENT, LV_GRID_FR...
  const lv_font_t *font(const lv_font_t *f);
  const void *img(const void *src);    // icono escalado (guardado en memoria)
  // Icono de la medida de diseno pedida. Ya es real: (lv_img_set_src)(obj, ...)
  const void *img_at(const void *src, int size);
  const lv_coord_t *grid(const lv_coord_t *dsc);

  inline void set_size(lv_obj_t *o, lv_coord_t w, lv_coord_t h) { lv_obj_set_size(o, px(w), px(h)); }
  inline void set_pos(lv_obj_t *o, lv_coord_t x, lv_coord_t y) { lv_obj_set_pos(o, px(x), px(y)); }
  inline void align(lv_obj_t *o, lv_align_t a, lv_coord_t x, lv_coord_t y) { lv_obj_align(o, a, px(x), px(y)); }
  inline void align_to(lv_obj_t *o, const lv_obj_t *b, lv_align_t a, lv_coord_t x, lv_coord_t y) { lv_obj_align_to(o, b, a, px(x), px(y)); }
  inline void grid_dsc(lv_obj_t *o, const lv_coord_t *c, const lv_coord_t *r) { lv_obj_set_grid_dsc_array(o, grid(c), grid(r)); }
  inline void col_width(lv_obj_t *o, uint16_t c, lv_coord_t w) { lv_table_set_col_width(o, c, px(w)); }
  inline lv_obj_t *tabview(lv_obj_t *p, lv_dir_t d, lv_coord_t s) { return lv_tabview_create(p, d, px(s)); }
  inline void img_src(lv_obj_t *o, const void *s) { lv_img_set_src(o, img(s)); }
  inline void imgbtn_src(lv_obj_t *o, lv_imgbtn_state_t st, const void *l, const void *m, const void *r) { lv_imgbtn_set_src(o, st, img(l), img(m), img(r)); }
  inline void bg_img_src(lv_obj_t *o, const void *s, lv_style_selector_t sel) { lv_obj_set_style_bg_img_src(o, img(s), sel); }
  inline void text_font(lv_obj_t *o, const lv_font_t *f, lv_style_selector_t sel) { lv_obj_set_style_text_font(o, font(f), sel); }
  inline void style_text_font(lv_style_t *s, const lv_font_t *f) { lv_style_set_text_font(s, font(f)); }
  inline void txt_size(lv_point_t *r, const char *t, const lv_font_t *f, lv_coord_t ls, lv_coord_t li, lv_coord_t max, lv_text_flag_t fl) { lv_txt_get_size(r, t, font(f), ls, li, max, fl); }
  inline void axis_tick(lv_obj_t *o, lv_chart_axis_t a, lv_coord_t ma, lv_coord_t mi, lv_coord_t mac, lv_coord_t mic, bool en, lv_coord_t sz) { lv_chart_set_axis_tick(o, a, px(ma), px(mi), mac, mic, en, px(sz)); }

#define UI_ONE(name, fn) inline void name(lv_obj_t *o, lv_coord_t v) { fn(o, px(v)); }
#define UI_SEL(name, fn) inline void name(lv_obj_t *o, lv_coord_t v, lv_style_selector_t s) { fn(o, px(v), s); }
#define UI_STY(name, fn) inline void name(lv_style_t *st, lv_coord_t v) { fn(st, px(v)); }
  UI_ONE(o_width, lv_obj_set_width)
  UI_ONE(o_height, lv_obj_set_height)
  UI_ONE(o_ext_click, lv_obj_set_ext_click_area)
  UI_SEL(s_pad_all, lv_obj_set_style_pad_all)
  UI_SEL(s_pad_hor, lv_obj_set_style_pad_hor)
  UI_SEL(s_pad_ver, lv_obj_set_style_pad_ver)
  UI_SEL(s_pad_gap, lv_obj_set_style_pad_gap)
  UI_SEL(s_pad_row, lv_obj_set_style_pad_row)
  UI_SEL(s_pad_column, lv_obj_set_style_pad_column)
  UI_SEL(s_pad_top, lv_obj_set_style_pad_top)
  UI_SEL(s_pad_bottom, lv_obj_set_style_pad_bottom)
  UI_SEL(s_pad_left, lv_obj_set_style_pad_left)
  UI_SEL(s_pad_right, lv_obj_set_style_pad_right)
  UI_SEL(s_radius, lv_obj_set_style_radius)
  UI_SEL(s_border, lv_obj_set_style_border_width)
  UI_SEL(s_outline, lv_obj_set_style_outline_width)
  UI_SEL(s_outline_pad, lv_obj_set_style_outline_pad)
  UI_SEL(s_shadow, lv_obj_set_style_shadow_width)
  UI_SEL(s_max_w, lv_obj_set_style_max_width)
  UI_SEL(s_max_h, lv_obj_set_style_max_height)
  UI_SEL(s_min_h, lv_obj_set_style_min_height)
  UI_SEL(s_size, lv_obj_set_style_size)
  UI_SEL(s_arc, lv_obj_set_style_arc_width)
  UI_STY(st_radius, lv_style_set_radius)
  UI_STY(st_pad_all, lv_style_set_pad_all)
  UI_STY(st_border, lv_style_set_border_width)
  UI_STY(st_shadow, lv_style_set_shadow_width)
#undef UI_ONE
#undef UI_SEL
#undef UI_STY
}

#ifndef UI_SCALE_IMPL
#define lv_obj_set_size(...) ui::set_size(__VA_ARGS__)
#define lv_obj_set_pos(...) ui::set_pos(__VA_ARGS__)
#define lv_obj_align(...) ui::align(__VA_ARGS__)
#define lv_obj_align_to(...) ui::align_to(__VA_ARGS__)
#define lv_obj_set_grid_dsc_array(...) ui::grid_dsc(__VA_ARGS__)
#define lv_table_set_col_width(...) ui::col_width(__VA_ARGS__)
#define lv_tabview_create(...) ui::tabview(__VA_ARGS__)
#define lv_img_set_src(...) ui::img_src(__VA_ARGS__)
#define lv_imgbtn_set_src(...) ui::imgbtn_src(__VA_ARGS__)
#define lv_obj_set_style_bg_img_src(...) ui::bg_img_src(__VA_ARGS__)
#define lv_obj_set_style_text_font(...) ui::text_font(__VA_ARGS__)
#define lv_style_set_text_font(...) ui::style_text_font(__VA_ARGS__)
#define lv_txt_get_size(...) ui::txt_size(__VA_ARGS__)
#define lv_chart_set_axis_tick(...) ui::axis_tick(__VA_ARGS__)
#define lv_obj_set_width(...) ui::o_width(__VA_ARGS__)
#define lv_obj_set_height(...) ui::o_height(__VA_ARGS__)
#define lv_obj_set_ext_click_area(...) ui::o_ext_click(__VA_ARGS__)
#define lv_obj_set_style_pad_all(...) ui::s_pad_all(__VA_ARGS__)
#define lv_obj_set_style_pad_hor(...) ui::s_pad_hor(__VA_ARGS__)
#define lv_obj_set_style_pad_ver(...) ui::s_pad_ver(__VA_ARGS__)
#define lv_obj_set_style_pad_gap(...) ui::s_pad_gap(__VA_ARGS__)
#define lv_obj_set_style_pad_row(...) ui::s_pad_row(__VA_ARGS__)
#define lv_obj_set_style_pad_column(...) ui::s_pad_column(__VA_ARGS__)
#define lv_obj_set_style_pad_top(...) ui::s_pad_top(__VA_ARGS__)
#define lv_obj_set_style_pad_bottom(...) ui::s_pad_bottom(__VA_ARGS__)
#define lv_obj_set_style_pad_left(...) ui::s_pad_left(__VA_ARGS__)
#define lv_obj_set_style_pad_right(...) ui::s_pad_right(__VA_ARGS__)
#define lv_obj_set_style_radius(...) ui::s_radius(__VA_ARGS__)
#define lv_obj_set_style_border_width(...) ui::s_border(__VA_ARGS__)
#define lv_obj_set_style_outline_width(...) ui::s_outline(__VA_ARGS__)
#define lv_obj_set_style_outline_pad(...) ui::s_outline_pad(__VA_ARGS__)
#define lv_obj_set_style_shadow_width(...) ui::s_shadow(__VA_ARGS__)
#define lv_obj_set_style_max_width(...) ui::s_max_w(__VA_ARGS__)
#define lv_obj_set_style_max_height(...) ui::s_max_h(__VA_ARGS__)
#define lv_obj_set_style_min_height(...) ui::s_min_h(__VA_ARGS__)
#define lv_obj_set_style_size(...) ui::s_size(__VA_ARGS__)
#define lv_obj_set_style_arc_width(...) ui::s_arc(__VA_ARGS__)
#define lv_style_set_radius(...) ui::st_radius(__VA_ARGS__)
#define lv_style_set_pad_all(...) ui::st_pad_all(__VA_ARGS__)
#define lv_style_set_border_width(...) ui::st_border(__VA_ARGS__)
#define lv_style_set_shadow_width(...) ui::st_shadow(__VA_ARGS__)
// las pantallas preguntan por el tamano para repartir: siempre en medidas de diseno
#define lv_disp_get_physical_hor_res(d) ui::width()
#define lv_disp_get_physical_ver_res(d) ui::height()
#endif

#endif
