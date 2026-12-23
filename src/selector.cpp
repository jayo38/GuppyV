#include "selector.h"
#include "theme_colors.h"
#include "spdlog/spdlog.h"

#include <limits>

Selector::Selector(lv_obj_t *parent,
		   const char *label_text,
		   std::vector<const char*> m,
		   uint32_t default_idx,
		   int32_t width_pct,
		   int32_t height_pct,
		   lv_event_cb_t cb,
		   void *cb_data)
  : cont(lv_obj_create(parent))
  , label(lv_label_create(cont))
  , btnm(lv_btnmatrix_create(cont))
  , map(m)
  , selector_idx(default_idx)
{
  lv_obj_set_size(cont, LV_PCT(width_pct), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(cont, 5, 0);
  lv_obj_set_style_pad_row(cont, 3, 0);
  lv_obj_set_style_radius(cont, 14, 0);
  lv_obj_set_style_bg_color(cont, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(cont, 0, 0);

  auto ver_res = lv_disp_get_physical_ver_res(NULL);
  bool small_screen = ver_res <= 320;
  auto height = (double)ver_res * (height_pct / 100.0);
  /* Lower the minimum on compact screens so the title label still fits
   * alongside the button matrix in tight grid rows (e.g. 480x272). */
  double min_height = small_screen ? 28.0 : 50.0;
  if (height < min_height) height = min_height;
  const bool portrait = ui::modern();
  if (portrait) height = 40;  // vertical: fila de numeros mas alta y facil de pulsar
  lv_obj_set_size(btnm, LV_PCT(100), height);
  lv_label_set_text(label, label_text);
  lv_obj_set_width(label, LV_PCT(100));
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_set_style_pad_left(label, 4, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(TC_TITLE), 0);

  /* Theme default is m10 on small screens now - no need to override per-widget here. */

  lv_btnmatrix_set_map(btnm, &map[0]);
  lv_obj_set_style_pad_all(btnm, small_screen ? 2 : 4, LV_PART_MAIN);

  lv_obj_set_style_outline_width(btnm, 0, LV_PART_ITEMS | LV_STATE_FOCUS_KEY);
  lv_obj_set_style_bg_color(btnm, lv_color_hex(TC_DEEP), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(btnm, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(btnm, 12, LV_PART_MAIN);
  lv_obj_set_style_border_width(btnm, 0, LV_PART_MAIN);
  lv_obj_set_style_border_color(btnm, lv_color_hex(TC_BORDER), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(btnm, LV_OPA_TRANSP, LV_PART_ITEMS);
  lv_obj_set_style_border_width(btnm, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(btnm, 10, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(btnm, 0, LV_PART_ITEMS);
  lv_obj_set_style_text_color(btnm, lv_color_hex(TC_SEL_TEXT), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(btnm, LV_OPA_COVER, LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(btnm, lv_color_hex(TC_BTN_PRIMARY), LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_text_color(btnm, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);
    
  if (portrait) {
    /* Vertical 2026: capsula limpia de pildoras (estilo iOS / Bambu Lab) */
    lv_obj_set_style_bg_opa(cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(cont, 0, 0);
    lv_obj_set_style_pad_row(cont, 4, 0);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(TC_TEXT2), 0);
    lv_obj_set_style_pad_left(label, 2, 0);

    lv_obj_set_size(btnm, LV_PCT(100), 34);
    lv_obj_set_style_bg_color(btnm, lv_color_hex(TC_CARD), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btnm, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(btnm, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btnm, lv_color_hex(TC_BORDER), LV_PART_MAIN);
    lv_obj_set_style_radius(btnm, 11, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btnm, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(btnm, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(btnm, 8, LV_PART_ITEMS);
    lv_obj_set_style_text_font(btnm, &lv_font_montserrat_12, LV_PART_ITEMS);
    lv_obj_set_style_text_color(btnm, lv_color_hex(TC_TEXT2), LV_PART_ITEMS);
    lv_obj_set_style_text_color(btnm, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);
  }

  lv_obj_add_event_cb(btnm, cb, LV_EVENT_VALUE_CHANGED, cb_data);

  // select one only
  lv_btnmatrix_set_btn_ctrl_all(btnm, LV_BTNMATRIX_CTRL_CHECKABLE);
  lv_btnmatrix_set_one_checked(btnm, true);
  if (selector_idx != std::numeric_limits<uint32_t>::max()) {
    lv_btnmatrix_set_btn_ctrl(btnm, selector_idx, LV_BTNMATRIX_CTRL_CHECKED);
  }
  sync_slider();
}

void Selector::sync_slider() {
  if (slider == NULL) return;
  bool ok = selector_idx != std::numeric_limits<uint32_t>::max() && selector_idx < map.size()
    && map[selector_idx] != NULL;
  if (ok) {
    lv_slider_set_value(slider, selector_idx, LV_ANIM_OFF);
    lv_label_set_text(val_lbl, map[selector_idx]);
  } else {
    lv_label_set_text(val_lbl, "-");
  }
}

void Selector::_slider_cb(lv_event_t *e) {
  Selector *self = (Selector *)lv_event_get_user_data(e);
  uint32_t idx = (uint32_t)lv_slider_get_value(self->slider);
  if (idx == self->selector_idx) return;
  // marca el boton en la btnmatrix oculta y avisa al panel como si se hubiese pulsado
  lv_btnmatrix_clear_btn_ctrl_all(self->btnm, LV_BTNMATRIX_CTRL_CHECKED);
  lv_btnmatrix_set_btn_ctrl(self->btnm, idx, LV_BTNMATRIX_CTRL_CHECKED);
  ((lv_btnmatrix_t *)self->btnm)->btn_id_sel = idx;
  self->selector_idx = idx;
  lv_label_set_text(self->val_lbl, self->map[idx]);
  lv_event_send(self->btnm, LV_EVENT_VALUE_CHANGED, &idx);
}

Selector::Selector(lv_obj_t *parent,
		   const char *label_text,
		   std::vector<const char*> m,
		   uint32_t default_idx,
		   lv_event_cb_t cb,
		   void *cb_data)
  : Selector(parent, label_text, m, default_idx, 62, 15, cb, cb_data)
{
}
		   
Selector::~Selector() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

lv_obj_t *Selector::get_container() {
  return cont;
}

lv_obj_t *Selector::get_selector() {
  return btnm;
}

lv_obj_t *Selector::get_label() {
  return label;
}

uint32_t Selector::get_selected_idx() {
  return selector_idx;
}

void Selector::set_selected_idx(uint32_t idx) {
  selector_idx = idx;
  if (btnm != NULL) {
    lv_btnmatrix_clear_btn_ctrl_all(btnm, LV_BTNMATRIX_CTRL_CHECKED);
    lv_btnmatrix_set_btn_ctrl(btnm, idx, LV_BTNMATRIX_CTRL_CHECKED);
  }
  sync_slider();
}

void Selector::make_tiles(int cols, const lv_font_t *font) {
  tile_map.clear();
  for (size_t i = 0; i < map.size(); i++) {
    if (i > 0 && i % cols == 0 && map[i][0] != '\0') tile_map.push_back("\n");
    tile_map.push_back(map[i]);
  }
  const int n = (int)map.size() - 1, fill = (cols - n % cols) % cols;
  for (int i = 0; i < fill; i++) tile_map.insert(tile_map.end() - 1, " ");   // hueco: iguala el ancho de la ultima fila
  lv_btnmatrix_set_map(btnm, &tile_map[0]);   // borra los marcados
  lv_btnmatrix_set_btn_ctrl_all(btnm, LV_BTNMATRIX_CTRL_CHECKABLE);
  lv_btnmatrix_set_one_checked(btnm, true);
  for (int i = 0; i < fill; i++) lv_btnmatrix_set_btn_ctrl(btnm, n + i, LV_BTNMATRIX_CTRL_HIDDEN);
  if (selector_idx < map.size()) lv_btnmatrix_set_btn_ctrl(btnm, selector_idx, LV_BTNMATRIX_CTRL_CHECKED);

  lv_obj_set_height(cont, 40);   // lo estira quien lo coloca
  lv_obj_set_height(btnm, 20);
  lv_obj_set_flex_grow(btnm, 1);
  lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
  lv_obj_set_style_bg_opa(btnm, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(btnm, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(btnm, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_gap(btnm, 6, LV_PART_MAIN);
  lv_obj_set_style_bg_color(btnm, lv_color_hex(TC_CARD), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(btnm, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_border_width(btnm, 1, LV_PART_ITEMS);
  lv_obj_set_style_border_color(btnm, lv_color_hex(TC_BORDER), LV_PART_ITEMS);
  lv_obj_set_style_radius(btnm, 12, LV_PART_ITEMS);
  lv_obj_set_style_text_font(btnm, font, LV_PART_ITEMS);
  lv_obj_set_style_text_color(btnm, lv_color_hex(TC_TITLE), LV_PART_ITEMS);
}

void Selector::set_accent(lv_color_t c) {
  /* Tarjeta neutra: el color solo marca el paso elegido. */
  lv_obj_set_style_bg_color(btnm, c, LV_PART_ITEMS | LV_STATE_CHECKED);
  if (slider != NULL) {
    lv_obj_set_style_bg_color(slider, c, LV_PART_INDICATOR);
    lv_obj_set_style_border_color(slider, c, LV_PART_KNOB);
    lv_obj_set_style_text_color(val_lbl, c, 0);
  }
}
