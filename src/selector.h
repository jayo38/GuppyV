#ifndef __K_SELECTOR_H__
#define __K_SELECTOR_H__

#include "lvgl/lvgl.h"
#include <string>
#include <vector>

class Selector {
 public:
  Selector(lv_obj_t *parent,
	   const char *label_text,
	   std::vector<const char*> map,
	   uint32_t default_idx,
	   int32_t width_pct,
	   int32_t height_pct,
	   lv_event_cb_t cb,
	   void *cb_data);

  Selector(lv_obj_t *parent,
	   const char *label_text,
	   std::vector<const char*> map,
	   uint32_t default_idx,
	   lv_event_cb_t cb,
	   void *cb_data);
  
  ~Selector();
  lv_obj_t *get_container();
  void set_accent(lv_color_t c);
  // botones grandes que llenan el hueco, repartidos en filas de `cols`
  void make_tiles(int cols, const lv_font_t *font = &lv_font_montserrat_16);
  // horizontal: ancho de la columna de numeros de Move
  static lv_coord_t tiles_width() { return LV_CLAMP(142, ui::width() * 28 / 100, 175); }
  lv_obj_t *get_selector();
  lv_obj_t *get_label();
  uint32_t get_selected_idx();
  void set_selected_idx(uint32_t idx);

 private:
  lv_obj_t *cont;
  lv_obj_t *label;
  lv_obj_t *btnm;
  lv_obj_t *slider = NULL;   // vertical: barra con posiciones fijas
  lv_obj_t *val_lbl = NULL;  // vertical: valor elegido en grande
  void sync_slider();
  static void _slider_cb(lv_event_t *e);
  std::vector<const char*> map;
  std::vector<const char*> tile_map;   // el mismo, con saltos de fila
  uint32_t selector_idx;
};

#endif //  __K_SELECTOR_H__
