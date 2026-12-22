#include "utils.h"
#include "theme_colors.h"
#include "sensor_container.h"
#include "spdlog/spdlog.h"

#include <string>

SensorContainer::SensorContainer(KWebSocketClient &c,
  lv_obj_t *parent,
  const void *img,
  const char *text,
  lv_color_t color,
  bool can_edit,
  bool show_target,
  Numpad &np,
  std::string name,
  lv_obj_t *chart_chart,
  lv_chart_series_t *chart_series,
  SensorType type)
  : ws(c)
  , sensor_cont(lv_obj_create(parent))
  , sensor_img(lv_img_create(sensor_cont))
  , sensor_label(lv_label_create(sensor_cont))
  , value_label(lv_label_create(sensor_cont))
  , value(0)
  , divider_label(lv_label_create(sensor_cont))
  , target_label(lv_label_create(sensor_cont))
  , target(-1)
  , numpad(np)
  , id(name)
  , chart(chart_chart)
  , series(chart_series)
  , target_series(NULL)
  , last_updated_ts(std::time(nullptr))
  , type(type)
{
  lv_obj_clear_flag(sensor_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_border_color(sensor_cont, color, LV_PART_MAIN);
  lv_obj_set_style_border_width(sensor_cont, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(sensor_cont, 14, LV_PART_MAIN);
  lv_obj_set_style_bg_color(sensor_cont, lv_color_hex(TC_CARD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(sensor_cont, LV_OPA_COVER, LV_PART_MAIN);
  bar_color = color;

  // auto cont_width = (double)lv_disp_get_physical_hor_res(NULL) * 0.4125;
  // cont_width = cont_width > 330 ? 330 : cont_width;
  // auto cont_height = (double)lv_disp_get_physical_ver_res(NULL) * 0.125;
  // cont_height = cont_height > 60 ? 60 : cont_height;

  auto width_scale = (double)lv_disp_get_physical_hor_res(NULL) / 800.0;
  auto height_scale = (double)lv_disp_get_physical_ver_res(NULL) / 480.0;
  /* Tighter row: 48 (was 60) so three sensors + chart fit comfortably at 480x272. */
  lv_obj_set_size(sensor_cont, 330 * width_scale, 48 * height_scale);
  lv_obj_set_style_pad_all(sensor_cont, 0, 0);

  /* Modo Bento 2026 para Home vertical (cuando chart != NULL):
   * Tarjeta cuadrada/vertical lado a lado con icono arriba, temperatura 24pt, barra y nombre. */
  const bool bento = KUtils::is_portrait() && chart_chart != NULL;
  if (bento) {
    lv_obj_set_size(sensor_cont, 10, 92);
    lv_obj_set_flex_grow(sensor_cont, 1);
    lv_obj_set_style_bg_color(sensor_cont, lv_color_hex(TC_CARD), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sensor_cont, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sensor_cont, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_radius(sensor_cont, 16, LV_PART_MAIN);
    lv_obj_set_style_border_width(sensor_cont, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(sensor_cont, lv_color_hex(TC_BORDER), LV_PART_MAIN);
    lv_obj_set_style_pad_all(sensor_cont, 10, 0);

    lv_img_set_src(sensor_img, img);
    lv_obj_set_style_img_recolor(sensor_img, color, 0);
    lv_obj_set_style_img_recolor_opa(sensor_img, LV_OPA_COVER, 0);
    lv_obj_align(sensor_img, LV_ALIGN_TOP_LEFT, -2, -3);

    lv_label_set_text(value_label, "0°");
    lv_obj_set_style_text_font(value_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(value_label, lv_color_hex(TC_WHITE), 0);
    lv_obj_align(value_label, LV_ALIGN_LEFT_MID, 0, 2);

    lv_label_set_text(divider_label, "/");
    lv_obj_set_style_text_font(divider_label, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(divider_label, lv_color_hex(TC_MUTED), 0);

    lv_label_set_text(target_label, "0°");
    lv_obj_set_style_text_font(target_label, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(target_label, lv_color_hex(TC_TEXT2), 0);
    if (show_target || can_edit) {
      lv_obj_align(target_label, LV_ALIGN_RIGHT_MID, 0, 5);
      lv_obj_align_to(divider_label, target_label, LV_ALIGN_OUT_LEFT_MID, -2, 0);
    } else {
      lv_obj_add_flag(target_label, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(divider_label, LV_OBJ_FLAG_HIDDEN);
    }

    bar = lv_bar_create(sensor_cont);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(bar, LV_PCT(100), 4);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -15);
    lv_obj_set_style_bg_color(bar, lv_color_hex(TC_DEEP), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, color, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_bar_set_range(bar, 0, id == "extruder" ? 300 : (id == "heater_bed" ? 110 : 100));

    lv_label_set_text(sensor_label, id == "extruder" ? "Nozzle" : (id == "heater_bed" ? "Bed" : text));
    lv_obj_set_style_text_font(sensor_label, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(sensor_label, lv_color_hex(TC_TEXT2), 0);
    lv_obj_align(sensor_label, LV_ALIGN_BOTTOM_LEFT, 0, 2);

    if (can_edit) {
      lv_obj_add_event_cb(sensor_cont, &SensorContainer::_handle_edit, LV_EVENT_CLICKED, this);
    }
    return;
  }

  /* Horizontal / Extruder bar */
  const lv_font_t *row_font = (width_scale < 0.8) ? &lv_font_montserrat_12 : &lv_font_montserrat_16;
  if (KUtils::is_portrait()) {
    lv_obj_set_size(sensor_cont, LV_PCT(100), 38);
    lv_obj_set_style_bg_opa(sensor_cont, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_radius(sensor_cont, 10, LV_PART_MAIN);
    row_font = &lv_font_montserrat_14;
  }

  lv_img_set_src(sensor_img, img);
  if (KUtils::is_portrait()) {
    lv_obj_set_style_img_recolor(sensor_img, color, 0);
    lv_obj_set_style_img_recolor_opa(sensor_img, LV_OPA_COVER, 0);
  }
  lv_obj_align(sensor_img, LV_ALIGN_LEFT_MID, KUtils::is_portrait() ? 2 : 6, KUtils::is_portrait() ? -2 : 0);
  bar = lv_bar_create(sensor_cont);
  lv_obj_add_flag(bar, LV_OBJ_FLAG_FLOATING);
  lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(bar, LV_PCT(96), 3);
  lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -1);
  lv_obj_set_style_bg_color(bar, lv_color_hex(TC_DEEP), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(bar, color, LV_PART_INDICATOR);
  lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_NONE, LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_bar_set_range(bar, 0, id == "extruder" ? 300 : (id == "heater_bed" ? 110 : 100));

  lv_label_set_text(sensor_label, text);
  lv_obj_align_to(sensor_label, sensor_img, LV_ALIGN_OUT_RIGHT_MID, KUtils::is_portrait() ? 6 : -7 * width_scale, 0);
  lv_obj_set_style_text_font(sensor_label, row_font, 0);
  if (KUtils::is_portrait()) lv_obj_set_style_text_color(sensor_label, lv_color_hex(TC_TEXT2), 0);
  lv_obj_set_width(sensor_label, 130 * width_scale);
  lv_label_set_long_mode(sensor_label, LV_LABEL_LONG_DOT);

  lv_label_set_text(value_label, "0°");
  lv_obj_set_width(value_label, 50 * width_scale);
  lv_obj_align(value_label, LV_ALIGN_RIGHT_MID, -90 * width_scale, 0);
  lv_label_set_long_mode(value_label, LV_LABEL_LONG_CLIP);
  lv_obj_set_style_pad_all(value_label, 2 * width_scale, 0);
  lv_obj_set_style_text_font(value_label, &lv_font_montserrat_20, 0);
  if (KUtils::is_portrait()) {
    lv_obj_set_style_text_color(value_label, lv_color_hex(TC_TITLE), 0);
    lv_obj_set_style_text_align(value_label, LV_TEXT_ALIGN_RIGHT, 0);
  }

  lv_label_set_text(divider_label, "/");
  lv_obj_set_width(divider_label, 12 * width_scale);
  lv_obj_align(divider_label, LV_ALIGN_RIGHT_MID, -72 * width_scale, 0);
  lv_obj_set_style_pad_all(divider_label, 0, 0);
  lv_obj_set_style_text_font(divider_label, row_font, 0);
  if (KUtils::is_portrait()) lv_obj_set_style_text_color(divider_label, lv_color_hex(TC_MUTED), 0);

  if (KUtils::is_portrait()) {
    lv_obj_set_width(sensor_label, 96);
    lv_obj_set_width(value_label, 52);
    lv_obj_align(value_label, LV_ALIGN_RIGHT_MID, -68, -2);
    lv_obj_align(divider_label, LV_ALIGN_RIGHT_MID, -56, -2);
  }
  if (show_target || can_edit) {
    lv_label_set_text(target_label, "0°");
    lv_obj_set_width(target_label, KUtils::is_portrait() ? 50 : 60 * width_scale);
    lv_obj_align(target_label, LV_ALIGN_RIGHT_MID, KUtils::is_portrait() ? -2 : -5 * width_scale, KUtils::is_portrait() ? -2 : 0);
    lv_obj_set_style_pad_ver(target_label, KUtils::is_portrait() ? 2 : 2 * width_scale, 0);
    lv_obj_set_style_pad_hor(target_label, KUtils::is_portrait() ? 4 : 2 * width_scale, 0);
    lv_obj_set_style_text_font(target_label, row_font, 0);
    lv_label_set_long_mode(target_label, LV_LABEL_LONG_CLIP);
    if (KUtils::is_portrait()) {
      lv_obj_set_style_text_align(target_label, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_style_text_color(target_label, lv_color_hex(TC_TEXT2), 0);
    }
  } else {
    lv_obj_add_flag(target_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(divider_label, LV_OBJ_FLAG_HIDDEN);
    if (KUtils::is_portrait()) lv_obj_align(value_label, LV_ALIGN_RIGHT_MID, -4, -2);
  }

  if (can_edit) {
    lv_obj_set_style_bg_color(target_label, lv_color_hex(TC_DEEP), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(target_label, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(target_label, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(target_label, 7, LV_PART_MAIN);
    lv_obj_set_style_border_color(target_label, lv_color_hex(TC_BORDER), LV_PART_MAIN);
    lv_obj_add_event_cb(sensor_cont, &SensorContainer::_handle_edit, LV_EVENT_CLICKED, this);
  }
}

SensorContainer::SensorContainer(KWebSocketClient &c,
  lv_obj_t *parent,
  const void *img,
  uint16_t img_scale,
  const char *text,
  lv_color_t color,
  bool can_edit,
  bool show_target,
  Numpad &np,
  std::string name,
  lv_obj_t *chart,
  lv_chart_series_t *chart_series,
  SensorType type)
  : SensorContainer(c, parent, img, text, color, can_edit, show_target, np, name, chart, chart_series, type)
{
  /* En portrait nuestros iconos outline ya son 30px nativos (escalar a 150 los deja borrosos). */
  lv_img_set_zoom(sensor_img, KUtils::is_portrait() ? 200 : img_scale);
}

SensorContainer::~SensorContainer() {
  if (sensor_cont != NULL) {
    spdlog::debug("deleting sensor {}", id);
    lv_obj_del(sensor_cont);
    sensor_cont = NULL;
  }

  if (series != NULL && chart != NULL) {
    lv_chart_remove_series(chart, series);
    series = NULL;
  }

  if (target_series != NULL && chart != NULL) {
    lv_chart_remove_series(chart, target_series);
    target_series = NULL;
  }
}

lv_obj_t *SensorContainer::get_sensor() {
  return sensor_cont;
}

void SensorContainer::update_target(int new_target) {
  if (new_target >= 0) {
    target = new_target;
    lv_label_set_text(target_label, fmt::format(KUtils::is_portrait() ? "{}°" : "{}", new_target).c_str());
    if (KUtils::is_portrait()) {
      lv_obj_set_style_text_color(target_label,
        lv_color_hex(new_target > 0 ? TC_TITLE : TC_TEXT2), 0);
      if (chart == NULL) {
        lv_obj_set_style_border_color(target_label,
          new_target > 0 ? bar_color : lv_color_hex(TC_BORDER), LV_PART_MAIN);
      } else {
        lv_obj_align(target_label, LV_ALIGN_RIGHT_MID, 0, 5);
        lv_obj_align_to(divider_label, target_label, LV_ALIGN_OUT_LEFT_MID, -2, 0);
      }
    }
    /* Paint the entire target series at the new target value - gives a flat
     * horizontal line at that temp so the user can see actual vs set at a glance. */
    if (target_series != NULL && chart != NULL) {
      lv_chart_set_all_value(chart, target_series, new_target);
    }
  }
}

void SensorContainer::set_target_series(lv_chart_series_t *ts) {
  target_series = ts;
  if (ts != NULL && chart != NULL && target >= 0) {
    lv_chart_set_all_value(chart, ts, target);
  }
}

void SensorContainer::update_value(int new_value) {
  if (value != new_value) {
    value = new_value;
    lv_label_set_text(value_label, fmt::format(KUtils::is_portrait() ? "{}°" : "{}", new_value).c_str());
    if (bar) lv_bar_set_value(bar, new_value, LV_ANIM_OFF);
  }
}

void SensorContainer::update_series(int v) {
  if (series != NULL && chart != NULL) {
#ifdef SIMULATOR
    /* No throttling in simulator mode - driven entirely by the mock timer. */
    lv_chart_set_next_value(chart, series, v);
#else
    auto delta = std::time(nullptr) - last_updated_ts;
    if (delta > 1) {
      lv_chart_set_next_value(chart, series, v);
      last_updated_ts = std::time(nullptr);
    }
#endif
  }
}

void SensorContainer::handle_edit(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    spdlog::trace("sensor callback this {}, {}, {}", id, fmt::ptr(this), fmt::ptr(&numpad));
    numpad.set_callback([this](double v) {
      std::string cmd;
      switch (type) {
      case SensorType::Heater:
        cmd = fmt::format("SET_HEATER_TEMPERATURE HEATER={} TARGET={}", id, v);
        break;
      case SensorType::TempFan:
        cmd = fmt::format("SET_TEMPERATURE_FAN_TARGET TEMPERATURE_FAN={} TARGET={}", id, v);
        break;
      default:
        return;
      }
      ws.gcode_script(cmd);
      });
    /* Pre-fill the numpad with the current target so the user can adjust
     * from the existing value instead of retyping from scratch. */
    numpad.foreground_reset(target);
  }
}
