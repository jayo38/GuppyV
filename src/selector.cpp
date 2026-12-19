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
  bool portrait = lv_disp_get_ver_res(NULL) > lv_disp_get_hor_res(NULL);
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
    /* Vertical: titulo a la izquierda, valor elegido en grande a la derecha y
     * una barra deslizable con las mismas posiciones fijas. La btnmatrix sigue
     * existiendo (oculta) para que los paneles lean el valor como siempre. */
    lv_obj_set_style_bg_opa(cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_hor(cont, 0, 0);
    lv_obj_set_style_pad_top(cont, 0, 0);
    lv_obj_set_style_pad_bottom(cont, 10, 0);
    lv_obj_set_style_pad_row(cont, 12, 0);
    lv_obj_add_flag(cont, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

    lv_obj_t *hdr = lv_obj_create(cont);
    lv_obj_set_size(hdr, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(hdr, 0, 0);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_parent(label, hdr);
    lv_obj_set_width(label, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(label, 1);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_pad_left(label, 2, 0);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_16, 0);

    val_lbl = lv_label_create(hdr);
    lv_obj_set_style_text_font(val_lbl, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(val_lbl, lv_color_hex(TC_BTN_PRIMARY), 0);
    lv_obj_set_style_pad_right(val_lbl, 4, 0);
    /* Alinear la linea base del valor (32) con la del titulo (16). */
    lv_obj_set_style_translate_y(val_lbl,
      lv_font_montserrat_32.base_line - lv_font_montserrat_16.base_line, 0);
    lv_label_set_text(val_lbl, "-");

    slider = lv_slider_create(cont);
    lv_obj_set_width(slider, LV_PCT(88));
    lv_obj_set_height(slider, 12);
    size_t n = 0;
    while (n < map.size() && map[n] != NULL && map[n][0] != 0) n++;
    lv_slider_set_range(slider, 0, n > 1 ? (int32_t)n - 1 : 1);
    lv_obj_set_style_bg_color(slider, lv_color_hex(TC_DEEP), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(TC_BTN_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_border_color(slider, lv_color_hex(TC_BTN_PRIMARY), LV_PART_KNOB);
    lv_obj_set_style_border_width(slider, 4, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 7, LV_PART_KNOB);
    lv_obj_set_ext_click_area(slider, 14);
    lv_obj_clear_flag(slider, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLL_CHAIN | LV_OBJ_FLAG_GESTURE_BUBBLE));
    lv_obj_add_event_cb(slider, &Selector::_slider_cb, LV_EVENT_VALUE_CHANGED, this);

    lv_obj_add_flag(btnm, LV_OBJ_FLAG_HIDDEN);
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

void Selector::set_accent(lv_color_t c) {
  /* Tarjeta neutra: el color solo marca el paso elegido. */
  lv_obj_set_style_bg_color(btnm, c, LV_PART_ITEMS | LV_STATE_CHECKED);
  if (slider != NULL) {
    lv_obj_set_style_bg_color(slider, c, LV_PART_INDICATOR);
    lv_obj_set_style_border_color(slider, c, LV_PART_KNOB);
    lv_obj_set_style_text_color(val_lbl, c, 0);
  }
}
