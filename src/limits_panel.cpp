#include "limits_panel.h"
#include "theme_colors.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"

LV_IMG_DECLARE(refresh_img);
LV_IMG_DECLARE(back);

LimitsPanel::LimitsPanel(KWebSocketClient &c, std::mutex &l)
  : NotifyConsumer(l)
  , ws(c)
  , cont(lv_obj_create(lv_scr_act()))
  , limit_cont(lv_obj_create(cont))
  , velocity(limit_cont, "Velocity (mm/s)", &refresh_img, "Reset", &refresh_img, NULL, &LimitsPanel::_handle_callback, this, "")
  , acceleration(limit_cont, "Acceleration (mm/s2)", &refresh_img, "Reset", &refresh_img, NULL, &LimitsPanel::_handle_callback, this, "")
  , square_corner(limit_cont, "Square Corner (mm/s)", &refresh_img, "Reset", &refresh_img, NULL, &LimitsPanel::_handle_callback, this, "")
  , accel_to_decel(limit_cont, "Cruise ratio (%)", &refresh_img, "Reset", &refresh_img, NULL, &LimitsPanel::_handle_callback, this, "")
  , back_btn(cont, &back, "Back", &LimitsPanel::_handle_callback, this)
  , reset_all_btn(cont, &refresh_img, "Reset all", &LimitsPanel::_handle_callback, this)
  , max_velocity_default(1000)
  , max_accel_default(20000)
  , max_accel_to_decel_default(50)
  , square_corner_default(5)
{
  lv_obj_move_background(cont);
  lv_obj_set_style_pad_all(cont, 0, 0);
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_center(limit_cont);
  lv_obj_set_size(limit_cont, lv_pct(100), lv_pct(100));
  lv_obj_set_flex_flow(limit_cont, LV_FLEX_FLOW_COLUMN);

  lv_obj_align(back_btn.get_container(), LV_ALIGN_BOTTOM_RIGHT, 0, -20);

  if (KUtils::is_portrait()) {
    // Vertical: flex column limpio (sin solapar Cruise ratio con Reset all).
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(cont, 8, 0);
    lv_obj_set_style_pad_row(cont, 6, 0);

    lv_obj_t *title = lv_label_create(cont);
    lv_label_set_text(title, LV_SYMBOL_SHUFFLE "  Speed Limits");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(TC_TITLE), 0);
    lv_obj_move_to_index(title, 0);

    lv_obj_set_width(limit_cont, LV_PCT(100));
    lv_obj_set_height(limit_cont, 10);
    lv_obj_set_flex_grow(limit_cont, 1);
    lv_obj_set_style_bg_opa(limit_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(limit_cont, 0, 0);
    lv_obj_set_style_pad_all(limit_cont, 0, 0);
    lv_obj_set_style_pad_row(limit_cont, 6, 0);
    lv_obj_add_flag(limit_cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(limit_cont, LV_SCROLLBAR_MODE_OFF);
    SliderContainer *ss[] = {&velocity, &acceleration, &square_corner, &accel_to_decel};
    for (auto *s : ss) {
      lv_obj_add_flag(s->get_off(), LV_OBJ_FLAG_HIDDEN);
      lv_obj_set_style_pad_ver(s->get_container(), 6, 0);
      lv_obj_set_style_pad_hor(s->get_container(), 10, 0);
      lv_obj_set_style_pad_row(s->get_container(), 4, 0);
      lv_obj_set_height(lv_obj_get_parent(s->get_slider()), 28);
      lv_obj_set_height(s->get_slider(), 10);
      lv_obj_t *hdr = lv_obj_get_child(s->get_container(), 0);
      if (hdr && lv_obj_get_child_cnt(hdr) > 1) {
        lv_obj_set_style_text_font(lv_obj_get_child(hdr, 0), &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_font(lv_obj_get_child(hdr, 1), &lv_font_montserrat_18, 0);
      }
    }

    lv_obj_clear_flag(reset_all_btn.get_container(), LV_OBJ_FLAG_FLOATING);
    reset_all_btn.make_wide(NULL, 0);
    reset_all_btn.set_accent(lv_color_hex(TC_WARN));
    lv_obj_set_size(reset_all_btn.get_container(), LV_PCT(100), 38);
    lv_obj_move_to_index(reset_all_btn.get_container(), -1);
    lv_obj_clear_flag(back_btn.get_container(), LV_OBJ_FLAG_FLOATING);
    back_btn.make_wide(NULL, 0);
    lv_obj_set_size(back_btn.get_container(), LV_PCT(100), 40);
    lv_obj_move_to_index(back_btn.get_container(), -1);
#ifdef SIMULATOR
    velocity.set_range(1, 1000);      velocity.update_value(300);
    acceleration.set_range(1, 20000); acceleration.update_value(4000);
    square_corner.set_range(0, 20);   square_corner.update_value(5);
    accel_to_decel.set_range(0, 100); accel_to_decel.update_value(50);
#endif
  } else {
    lv_obj_add_flag(reset_all_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  }

  ws.register_notify_update(this);
}

LimitsPanel::~LimitsPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

void LimitsPanel::init(json &j) {
  State *s = State::get_instance();
  auto v = s->get_data("/printer_state/configfile/settings/printer"_json_pointer);
  if (!v.is_null()) {
    if (v.contains("max_velocity")) {
      max_velocity_default = v["max_velocity"].template get<int>();      
      velocity.set_range(1, max_velocity_default);
    }

    if (v.contains("max_accel")) {
      max_accel_default = v["max_accel"].template get<int>();
      acceleration.set_range(1, max_accel_default);
    }

    // Kalico / Klipper nuevo: minimum_cruise_ratio (0-1) sustituye a max_accel_to_decel; se muestra en %.
    accel_to_decel.set_range(0, 100);
    if (v.contains("minimum_cruise_ratio")) {
      max_accel_to_decel_default = (int)(v["minimum_cruise_ratio"].template get<double>() * 100.0 + 0.5);
    } else {
      max_accel_to_decel_default = 50;
    }

    if (v.contains("square_corner_velocity")) {
      square_corner_default = v["square_corner_velocity"].template get<int>();
      square_corner.set_range(0, square_corner_default);
    }
    
  }
  
  v = j["/result/status/toolhead/max_velocity"_json_pointer];
  if (!v.is_null()) {
    velocity.update_value(v.template get<int>());
  }

  v = j["/result/status/toolhead/max_accel"_json_pointer];
  if (!v.is_null()) {
    acceleration.update_value(v.template get<int>());
  }

  v = j["/result/status/toolhead/minimum_cruise_ratio"_json_pointer];
  if (!v.is_null()) {
    accel_to_decel.update_value((int)(v.template get<double>() * 100.0 + 0.5));
  }

  v = j["/result/status/toolhead/square_corner_velocity"_json_pointer];
  if (!v.is_null()) {
    square_corner.update_value(v.template get<int>());
  }
}

void LimitsPanel::foreground() {
  lv_obj_move_foreground(cont);
}

void LimitsPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  auto v = j["/params/0/toolhead/max_velocity"_json_pointer];
  if (!v.is_null()) {
    velocity.update_value(v.template get<int>());
  }

  v = j["/params/0/toolhead/max_accel"_json_pointer];
  if (!v.is_null()) {
    acceleration.update_value(v.template get<int>());
  }

  v = j["/params/0/toolhead/minimum_cruise_ratio"_json_pointer];
  if (!v.is_null()) {
    accel_to_decel.update_value((int)(v.template get<double>() * 100.0 + 0.5));
  }

  v = j["/params/0/toolhead/square_corner_velocity"_json_pointer];
  if (!v.is_null()) {
    square_corner.update_value(v.template get<int>());
  }
  
}

void LimitsPanel::handle_callback(lv_event_t *e) {
  lv_obj_t *btn = lv_event_get_current_target(e);

  if (btn == back_btn.get_container()) {
    lv_obj_move_background(cont);
    return;
  }

  if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
    lv_obj_t *obj = lv_event_get_target(e);
    int v = lv_slider_get_value(obj);

    if (obj == velocity.get_slider()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT VELOCITY={}", v));

    } else if (obj == acceleration.get_slider()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT ACCEL={}", v));

    } else if (obj == accel_to_decel.get_slider()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT MINIMUM_CRUISE_RATIO={:.2f}", v / 100.0));
      
    } else if (obj == square_corner.get_slider()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT SQUARE_CORNER_VELOCITY={}", v));

    }
    
  } else if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    if (btn == reset_all_btn.get_container()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT VELOCITY={} ACCEL={} MINIMUM_CRUISE_RATIO={:.2f} SQUARE_CORNER_VELOCITY={}",
        max_velocity_default, max_accel_default, max_accel_to_decel_default / 100.0, square_corner_default));
    } else if (btn == velocity.get_off()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT VELOCITY={}", max_velocity_default));

    } else if (btn == acceleration.get_off()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT ACCEL={}", max_accel_default));

    } else if (btn == accel_to_decel.get_off()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT MINIMUM_CRUISE_RATIO={:.2f}", max_accel_to_decel_default / 100.0));
      
    } else if (btn == square_corner.get_off()) {
      ws.gcode_script(fmt::format("SET_VELOCITY_LIMIT SQUARE_CORNER_VELOCITY={}", square_corner_default));

    }
  }
}
