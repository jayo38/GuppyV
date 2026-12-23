#include "sysinfo_panel.h"
#include "theme_colors.h"
#include "utils.h"
#include "config.h"
#include "theme.h"
#include "touch_beep.h"
#include "display_config.h"
#include "spdlog/spdlog.h"
#include "guppyscreen.h"
#include "portrait_ui.h"
#include "left_scrollbar.h"

#include <algorithm>
#include <iterator>
#include <map>

#include <experimental/filesystem>

namespace fs = std::experimental::filesystem;

LV_IMG_DECLARE(back);
LV_IMG_DECLARE(cancel);

#ifdef GUPPYSCREEN_VERSION
#define GS_VERSION GUPPYSCREEN_VERSION
#else
#define GS_VERSION "dev-snapshot"
#endif

std::vector<std::string> SysInfoPanel::log_levels = {
  "trace",
  "debug",
  "info",
  "warn"
};

std::vector<std::string> SysInfoPanel::themes = {
  "blue",
  "red",
  "green",
  "purple",
  "pink"
};

// fondo de la interfaz: claves guardadas en /ui_theme (ver theme_colors.cpp)
std::vector<std::string> SysInfoPanel::ui_themes = {
  "oscuro",
  "medio",
  "claro"
};

struct SleepOption {
  const char *label;
  int32_t seconds;
};

static const SleepOption sleep_options[] = {
  {"Never", -1},
  {"30 Seconds", 30},
  {"1 Minute", 60},
  {"5 Minutes", 300},
  {"10 Minutes", 600},
  {"30 Minutes", 1800},
  {"1 Hour", 3600}
};

// Brightness presets as percentages of the device's max_brightness. 10% is
// the floor (chosen to keep the screen readable enough to navigate back to
// this menu and recover from a too-dark setting).
struct BrightnessOption {
  const char *label;
  int percent;
};

static const BrightnessOption brightness_options[] = {
  {"Low (10%)",    10},
  {"Dim (25%)",    25},
  {"Medium (50%)", 50},
  {"Bright (75%)", 75},
  {"Max (100%)",  100},
};

SysInfoPanel::SysInfoPanel()
  : cont(lv_obj_create(lv_scr_act()))
  , left_cont(lv_obj_create(cont))
  , right_cont(lv_obj_create(cont))
  , network_label(lv_label_create(right_cont))

  // display sleep
  , disp_sleep_cont(lv_obj_create(left_cont))
  , display_sleep_dd(lv_dropdown_create(disp_sleep_cont))

  // display brightness
  , brightness_cont(lv_obj_create(left_cont))
  , brightness_dd(lv_dropdown_create(brightness_cont))

  // log level
  , ll_cont(lv_obj_create(left_cont))
  , loglevel_dd(lv_dropdown_create(ll_cont))
  , loglevel(1)

  // estop prompt
  , estop_toggle_cont(lv_obj_create(left_cont))
  , prompt_estop_toggle(lv_switch_create(estop_toggle_cont))

  // Z axis icons
  , z_icon_toggle_cont(lv_obj_create(left_cont))
  , z_icon_toggle(lv_switch_create(z_icon_toggle_cont))

  , y_icon_toggle_cont(lv_obj_create(left_cont))
  , y_icon_toggle(lv_switch_create(y_icon_toggle_cont))

  // theme + default temp live in the right column to balance the panel
  , ui_theme_cont(lv_obj_create(right_cont))
  , ui_theme_dd(lv_dropdown_create(ui_theme_cont))
  , ui_theme(0)
  , theme_cont(lv_obj_create(right_cont))
  , theme_dd(lv_dropdown_create(theme_cont))
  , theme(0)

  , def_temp_cont(lv_obj_create(right_cont))
  , def_temp_dd(lv_dropdown_create(def_temp_cont))

  , touch_beep_cont(lv_obj_create(right_cont))
  , touch_beep_toggle(lv_switch_create(touch_beep_cont))

  , res_cont(lv_obj_create(left_cont))
  , res_dd(lv_dropdown_create(res_cont))
  , rot_cont(lv_obj_create(left_cont))
  , rot_dd(lv_dropdown_create(rot_cont))

  , reset_options_btn(cont, &cancel, "Reset\nOptions", &SysInfoPanel::_handle_callback, this)
  , back_btn(cont, &back, "Back", &SysInfoPanel::_handle_callback, this)
{
  lv_obj_move_background(cont);
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_ROW);

  lv_obj_clear_flag(left_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(left_cont, LV_PCT(50), LV_PCT(100));
  lv_obj_set_flex_flow(left_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(left_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  lv_obj_clear_flag(right_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(right_cont, LV_PCT(50), LV_PCT(100));
  lv_obj_set_flex_flow(right_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(right_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  Config *conf = Config::get_instance();
  lv_obj_t *l = lv_label_create(disp_sleep_cont);
  lv_obj_set_size(disp_sleep_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(disp_sleep_cont, 0, 0);
  lv_label_set_text(l, "Display Sleep");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(display_sleep_dd, LV_ALIGN_RIGHT_MID, 0, 0);

  std::string dd_options;
  for (const auto &opt : sleep_options) {
    dd_options += opt.label;
    dd_options += '\n';
  }
  dd_options.pop_back();

  lv_dropdown_set_options(display_sleep_dd, dd_options.c_str());

  auto v = conf->get_json("/display_sleep_sec");
  if (!v.is_null()) {
    auto sleep_sec = v.template get<int32_t>();
    for (size_t i = 0; i < std::size(sleep_options); ++i) {
      if (sleep_options[i].seconds == sleep_sec) {
        lv_dropdown_set_selected(display_sleep_dd, i);
        break;
      }
    }
  }

  lv_obj_add_event_cb(display_sleep_dd, &SysInfoPanel::_handle_callback,
    LV_EVENT_VALUE_CHANGED, this);

  // Brightness preset dropdown - same row layout as Display Sleep above.
  // Hidden if the device has no controllable backlight.
  lv_obj_set_size(brightness_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(brightness_cont, 0, 0);
  int b_max = KUtils::backlight_max();
  if (b_max > 0) {
    lv_obj_t *bl_label = lv_label_create(brightness_cont);
    lv_label_set_text(bl_label, "Brightness");
    lv_obj_align(bl_label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(brightness_dd, LV_ALIGN_RIGHT_MID, 0, 0);

    std::string b_dd_options;
    for (const auto &opt : brightness_options) {
      b_dd_options += opt.label;
      b_dd_options += '\n';
    }
    b_dd_options.pop_back();
    lv_dropdown_set_options(brightness_dd, b_dd_options.c_str());

    // Pick the saved value's closest preset (or Max if nothing saved).
    int saved_pct = 100;
    auto v_b = conf->get_json("/display_brightness");
    if (!v_b.is_null()) {
      saved_pct = (v_b.template get<int>() * 100) / b_max;
    }
    size_t best_idx = std::size(brightness_options) - 1;
    int best_diff = std::abs(saved_pct - brightness_options[best_idx].percent);
    for (size_t i = 0; i < std::size(brightness_options); ++i) {
      int d = std::abs(saved_pct - brightness_options[i].percent);
      if (d < best_diff) {
        best_diff = d;
        best_idx = i;
      }
    }
    lv_dropdown_set_selected(brightness_dd, best_idx);

    lv_obj_add_event_cb(brightness_dd, &SysInfoPanel::_handle_callback,
      LV_EVENT_VALUE_CHANGED, this);
  } else {
    lv_obj_add_flag(brightness_cont, LV_OBJ_FLAG_HIDDEN);
  }

  lv_obj_set_size(ll_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(ll_cont, 0, 0);
  l = lv_label_create(ll_cont);
  lv_label_set_text(l, "Log Level");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(loglevel_dd, LV_ALIGN_RIGHT_MID, 0, 0);

  lv_dropdown_set_options(loglevel_dd, fmt::format("{}", fmt::join(log_levels, "\n")).c_str());

  auto df = conf->get_json("/default_printer");
  json j_null;
  v = !df.empty() ? conf->get_json(conf->df() + "log_level") : j_null;
  if (!v.is_null()) {
    auto it = std::find(log_levels.begin(), log_levels.end(), v.template get<std::string>());
    if (it != std::end(log_levels)) {
      loglevel = std::distance(log_levels.begin(), it);
      lv_dropdown_set_selected(loglevel_dd, loglevel);
    }
  } else {
    lv_dropdown_set_selected(loglevel_dd, loglevel);
  }

  lv_obj_add_event_cb(loglevel_dd, &SysInfoPanel::_handle_callback,
    LV_EVENT_VALUE_CHANGED, this);

  lv_obj_set_size(estop_toggle_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(estop_toggle_cont, 0, 0);

  l = lv_label_create(estop_toggle_cont);
  lv_label_set_text(l, "Prompt Emergency Stop");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(prompt_estop_toggle, LV_ALIGN_RIGHT_MID, 0, 0);

  v = conf->get_json("/prompt_emergency_stop");
  if (!v.is_null()) {
    if (v.template get<bool>()) {
      lv_obj_add_state(prompt_estop_toggle, LV_STATE_CHECKED);
    } else {
      lv_obj_clear_state(prompt_estop_toggle, LV_STATE_CHECKED);
    }
  } else {
    lv_obj_add_state(prompt_estop_toggle, LV_STATE_CHECKED);
  }

  lv_obj_add_event_cb(prompt_estop_toggle, &SysInfoPanel::_handle_callback,
    LV_EVENT_VALUE_CHANGED, this);

  /* Z icon selection */
  lv_obj_set_size(z_icon_toggle_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(z_icon_toggle_cont, 0, 0);

  l = lv_label_create(z_icon_toggle_cont);
  lv_label_set_text(l, "Invert Z Direction");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(z_icon_toggle, LV_ALIGN_RIGHT_MID, 0, 0);

  v = conf->get_json("/invert_z_direction");
  if (!v.is_null()) {
    if (v.template get<bool>()) {
      lv_obj_add_state(z_icon_toggle, LV_STATE_CHECKED);
    } else {
      lv_obj_clear_state(z_icon_toggle, LV_STATE_CHECKED);
    }
  } else {
    // Default is cleared
    lv_obj_clear_state(z_icon_toggle, LV_STATE_CHECKED);
  }

  lv_obj_add_event_cb(z_icon_toggle, &SysInfoPanel::_handle_callback,
    LV_EVENT_VALUE_CHANGED, this);

  /* Y direction (bed-slinger): the up-arrow/Y+ jog moves the bed, which on a
   * bed-slinger travels opposite to the toolhead frame, so the arrows can feel
   * reversed. This flips the homing-panel Y jog like Invert Z does for Z. */
  lv_obj_set_size(y_icon_toggle_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(y_icon_toggle_cont, 0, 0);

  l = lv_label_create(y_icon_toggle_cont);
  lv_label_set_text(l, "Invert Y Direction");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(y_icon_toggle, LV_ALIGN_RIGHT_MID, 0, 0);

  v = conf->get_json("/invert_y_direction");
  if (!v.is_null()) {
    if (v.template get<bool>()) {
      lv_obj_add_state(y_icon_toggle, LV_STATE_CHECKED);
    } else {
      lv_obj_clear_state(y_icon_toggle, LV_STATE_CHECKED);
    }
  } else {
    // Default is cleared
    lv_obj_clear_state(y_icon_toggle, LV_STATE_CHECKED);
  }

  lv_obj_add_event_cb(y_icon_toggle, &SysInfoPanel::_handle_callback,
    LV_EVENT_VALUE_CHANGED, this);

  // ui theme (background) dropdown
  lv_obj_set_size(ui_theme_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(ui_theme_cont, 0, 0);
  l = lv_label_create(ui_theme_cont);
  lv_label_set_text(l, "Theme");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(ui_theme_dd, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_dropdown_set_options(ui_theme_dd, "Dark\nMedium\nLight");
  v = conf->get_json("/ui_theme");
  if (!v.is_null()) {
    auto it = std::find(ui_themes.begin(), ui_themes.end(), v.template get<std::string>());
    if (it != std::end(ui_themes)) {
      ui_theme = std::distance(ui_themes.begin(), it);
    }
  }
  lv_dropdown_set_selected(ui_theme_dd, ui_theme);
  lv_obj_add_event_cb(ui_theme_dd, &SysInfoPanel::_handle_callback,
    LV_EVENT_VALUE_CHANGED, this);

  // theme dropdown
  lv_obj_set_size(theme_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(theme_cont, 0, 0);
  l = lv_label_create(theme_cont);
  lv_label_set_text(l, "Accent Color");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(theme_dd, LV_ALIGN_RIGHT_MID, 0, 0);

  lv_dropdown_set_options(theme_dd, fmt::format("{}", fmt::join(themes, "\n")).c_str());

  v = conf->get_json("/theme");
  if (!v.is_null()) {
    auto it = std::find(themes.begin(), themes.end(), v.template get<std::string>());
    if (it != std::end(themes)) {
      theme = std::distance(themes.begin(), it);
      lv_dropdown_set_selected(theme_dd, theme);
    }
  } else {
    lv_dropdown_set_selected(theme_dd, theme);
  }
  lv_obj_add_event_cb(theme_dd, &SysInfoPanel::_handle_callback,
    LV_EVENT_VALUE_CHANGED, this);

  // default extruder temp
  lv_obj_set_size(def_temp_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(def_temp_cont, 0, 0);
  l = lv_label_create(def_temp_cont);
  lv_label_set_text(l, "Def. Temp");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(def_temp_dd, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_dropdown_set_options(def_temp_dd, "180\n200\n220\n240\n260\n280\n300");
  auto def_ext_temp = conf->get_json("/default_extruder_temp");
  if (!def_ext_temp.is_null()) {
    std::string val = std::to_string(def_ext_temp.template get<int>());
    int32_t idx = lv_dropdown_get_option_index(def_temp_dd, val.c_str());
    if (idx != -1) {
      lv_dropdown_set_selected(def_temp_dd, idx);
    }
  }
  lv_obj_add_event_cb(def_temp_dd, &SysInfoPanel::_handle_callback, LV_EVENT_VALUE_CHANGED, this);

  // Touch Beep: opt-in audible click feedback on the hardware buzzer. Off by
  // default; mirrors the stock Creality KE click sound.
  lv_obj_set_size(touch_beep_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(touch_beep_cont, 0, 0);
  l = lv_label_create(touch_beep_cont);
  lv_label_set_text(l, "Touch Beep");
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(touch_beep_toggle, LV_ALIGN_RIGHT_MID, 0, 0);

  v = conf->get_json("/touch_beep");
  if (!v.is_null() && v.template get<bool>()) {
    lv_obj_add_state(touch_beep_toggle, LV_STATE_CHECKED);
  } else {
    lv_obj_clear_state(touch_beep_toggle, LV_STATE_CHECKED);
  }

  lv_obj_add_event_cb(touch_beep_toggle, &SysInfoPanel::_handle_callback,
    LV_EVENT_VALUE_CHANGED, this);

  if (!TouchBeep::available()) lv_obj_add_flag(touch_beep_cont, LV_OBJ_FLAG_HIDDEN);

  // Resolution / Rotation: se aplican al elegir, con cuenta atras para volver
  for (lv_obj_t *r : {res_cont, rot_cont}) {
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(r, 0, 0);
    l = lv_label_create(r);
    lv_label_set_text(l, r == res_cont ? "Resolution" : "Rotation");
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(r == res_cont ? res_dd : rot_dd, LV_ALIGN_RIGHT_MID, 0, 0);
  }
  // El sentido de Y y Z se decide por impresora en guppyconfig.json
  // (invert_y_direction, invert_z_direction); no se ensena en Ajustes
  lv_obj_add_flag(z_icon_toggle_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(y_icon_toggle_cont, LV_OBJ_FLAG_HIDDEN);

  // Color Preset: gama completa; elegir Theme o Accent Color la quita
  {
    preset_cont = lv_obj_create(right_cont);
    lv_obj_set_size(preset_cont, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(preset_cont, 0, 0);
    l = lv_label_create(preset_cont);
    lv_label_set_text(l, "Color Preset");
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    preset_dd = lv_dropdown_create(preset_cont);
    lv_dropdown_set_options(preset_dd, fmt::format("None\n{}", fmt::join(tc_presets(), "\n")).c_str());
    v = conf->get_json("/color_preset");
    const auto &names = tc_presets();
    auto it = std::find(names.begin(), names.end(), v.is_string() ? v.template get<std::string>() : "");
    lv_dropdown_set_selected(preset_dd, it == names.end() ? 0 : it - names.begin() + 1);
    lv_obj_align(preset_dd, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(preset_dd, [](lv_event_t *e) {
      const int i = lv_dropdown_get_selected(lv_event_get_target(e));
      const std::string name = i > 0 ? tc_presets()[i - 1] : "";
      Config *c = Config::get_instance();
      auto old = c->get_json("/color_preset");
      if (name == (old.is_string() ? old.template get<std::string>() : "")) return;
      c->set<std::string>("/color_preset", name);
      c->save();
      _exit(0);   // como Theme: los colores se fijan al crear cada pantalla
    }, LV_EVENT_VALUE_CHANGED, NULL);
  }

  // Boton Print de Home: bajo las temperaturas o abajo del todo (por orientacion)
  {
    print_pos_cont = lv_obj_create(right_cont);
    lv_obj_t *r = print_pos_cont;
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(r, 0, 0);
    l = lv_label_create(r);
    lv_label_set_text(l, "Print Button");
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    print_pos_dd = lv_dropdown_create(r);
    lv_dropdown_set_options(print_pos_dd, "Top\nBottom");
    lv_dropdown_set_selected(print_pos_dd, KUtils::print_below() ? 1 : 0);
    lv_obj_align(print_pos_dd, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(print_pos_dd, [](lv_event_t *e) {
      KUtils::set_print_below(lv_dropdown_get_selected(lv_event_get_target(e)) == 1);
    }, LV_EVENT_VALUE_CHANGED, NULL);
  }

  // recommended_rotate lo pone el instalador universal al detectar la pantalla
  auto rec = Config::get_instance()->get_json("/recommended_rotate");
  std::string rots;
  for (int i = 0; i < 4; i++) {
    rots += fmt::format("{}{}°{}", i ? "\n" : "", i * 90,
      rec.is_number_integer() && rec.get<int>() == i ? " (best)" : "");
  }
  lv_dropdown_set_options(rot_dd, rots.c_str());
  lv_dropdown_set_selected(rot_dd, DisplayConfig::rotation());
  static std::string rot_text, res_text;   // cerrada, la lista ensena solo el valor
  rot_text = fmt::format("{}°", DisplayConfig::rotation() * 90);
  lv_dropdown_set_text(rot_dd, rot_text.c_str());
  std::string sizes;
  for (auto &s : DisplayConfig::sizes(DisplayConfig::rotation())) {
    sizes += fmt::format("{}{}x{}{}", sizes.empty() ? "" : "\n", s.w, s.h, s.recommended ? " (best)" : "");
  }
  if (sizes.empty()) {
    lv_obj_add_flag(res_cont, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(rot_cont, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_dropdown_set_options(res_dd, sizes.c_str());
    lv_dropdown_set_selected(res_dd, DisplayConfig::current_size());
  {
    const auto all = DisplayConfig::sizes(DisplayConfig::rotation());
    if (!all.empty()) res_text = fmt::format("{}x{}", all[DisplayConfig::current_size()].w, all[DisplayConfig::current_size()].h);
    lv_dropdown_set_text(res_dd, res_text.c_str());
  }
  }
  lv_obj_add_event_cb(res_dd, &SysInfoPanel::_handle_callback, LV_EVENT_VALUE_CHANGED, this);
  lv_obj_add_event_cb(rot_dd, &SysInfoPanel::_handle_callback, LV_EVENT_VALUE_CHANGED, this);

  if (ui::modern()) {
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(cont, 8, 0);
    lv_obj_set_style_pad_row(cont, 8, 0);
    lv_obj_set_style_border_width(cont, 0, 0);
    lv_obj_t *t = pui_title(cont, LV_SYMBOL_SETTINGS "  System Settings");
    lv_obj_move_to_index(t, 0);

    lv_obj_t *list = pui_list(cont);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_14, 0);
    lv_obj_move_to_index(list, 1);
    lv_obj_t *card = pui_card(list);
    lv_obj_set_style_pad_all(card, 4, 0);
    lv_obj_set_style_pad_row(card, 0, 0);
    if (ui::landscape()) {
      lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW_WRAP);
      lv_obj_set_style_pad_column(card, 0, 0);
    }
    lv_obj_t *rows[] = {disp_sleep_cont, brightness_cont, res_cont, rot_cont, preset_cont, ui_theme_cont, theme_cont, print_pos_cont,
                        def_temp_cont, estop_toggle_cont,
                        touch_beep_cont, ll_cont};
    for (lv_obj_t *r : rows) {
      lv_obj_set_parent(r, card);
      lv_obj_set_width(r, ui::landscape() ? LV_PCT(50) : LV_PCT(100));   // en horizontal, dos por fila
      lv_obj_set_style_pad_ver(r, 6, 0);
      lv_obj_set_style_pad_hor(r, 6, 0);
      lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
      lv_obj_set_style_border_width(r, 1, 0);
      lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
      lv_obj_set_style_border_color(r, lv_color_hex(TC_LINE), 0);
      lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
      if (ui::landscape()) lv_obj_set_height(r, 46);
      lv_obj_t *sw = lv_obj_get_child(r, -1);
      if (sw && lv_obj_check_type(sw, &lv_switch_class)) lv_obj_set_size(sw, 44, 24);
    }
    for (lv_obj_t *dd : {display_sleep_dd, brightness_dd, loglevel_dd, preset_dd, ui_theme_dd, theme_dd, print_pos_dd, def_temp_dd}) {
      lv_obj_set_width(dd, 118);
      lv_obj_set_style_text_font(dd, &lv_font_montserrat_14, 0);
    }
    for (lv_obj_t *dd : {res_dd, rot_dd}) {
      lv_obj_set_width(dd, dd == res_dd ? 142 : 118);
      lv_obj_set_style_text_font(dd, &lv_font_montserrat_14, 0);
    }
    // info de red/version en su propia tarjeta
    lv_obj_t *info = pui_card(list);
    lv_obj_set_parent(network_label, info);
    lv_obj_set_width(network_label, LV_PCT(100));
    lv_label_set_long_mode(network_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(network_label, lv_color_hex(TC_TEXT2), 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    add_left_scrollbar(list);

    lv_obj_add_flag(left_cont, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(right_cont, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(reset_options_btn.get_container(), LV_OBJ_FLAG_FLOATING);
    reset_options_btn.make_wide(NULL, 0);
    reset_options_btn.set_accent(lv_color_hex(TC_WARN));
    lv_obj_set_size(reset_options_btn.get_container(), LV_PCT(100), 40);
    lv_label_set_text(reset_options_btn.get_label(), "Reset Options");
    pui_back(back_btn);
    if (ui::landscape()) {   // los dos botones en una fila: mas sitio para la lista
      lv_obj_t *foot = pui_row(cont);
      for (ButtonContainer *b : {&reset_options_btn, &back_btn}) {
        lv_obj_set_parent(b->get_container(), foot);
        lv_obj_set_size(b->get_container(), 10, 44);
        lv_obj_set_flex_grow(b->get_container(), 1);
      }
    }
    return;
  }

  // Reset Options lives alone in the top-right corner, away from other controls.
  lv_obj_add_flag(reset_options_btn.get_container(), LV_OBJ_FLAG_FLOATING);
  lv_obj_align(reset_options_btn.get_container(), LV_ALIGN_TOP_RIGHT, 0, 0);

  lv_obj_add_flag(back_btn.get_container(), LV_OBJ_FLAG_FLOATING);
  lv_obj_align(back_btn.get_container(), LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  // The network/version text is left-aligned and the Reset Options button is
  // narrow and pinned to the right, so they don't overlap. Reserve only the
  // button's width on the right so a very long interface line can't slide under
  // it - full vertical height stays available so the version never clips.
  lv_obj_update_layout(cont);
  lv_obj_set_width(network_label,
    lv_obj_get_width(right_cont)
      - lv_obj_get_width(reset_options_btn.get_container()) - 4);
  lv_label_set_long_mode(network_label, LV_LABEL_LONG_WRAP);

  // The Theme/Def-Temp rows now share the right column with the network text.
  // A long network list (e.g. many interfaces) can push these rows down into
  // the Back button's band, so reserve clearance for the WIDER of the two
  // floating corner buttons (Reset Options top-right, Back bottom-right) plus a
  // comfortable margin, otherwise a right-aligned dropdown tucks under a button.
  lv_coord_t corner_btn_w = std::max(
      lv_obj_get_width(reset_options_btn.get_container()),
      lv_obj_get_width(back_btn.get_container()));
  lv_coord_t right_row_w = lv_obj_get_width(right_cont) - corner_btn_w - 12;
  lv_obj_set_width(ui_theme_cont, right_row_w);
  lv_obj_set_width(theme_cont, right_row_w);
  lv_obj_set_width(def_temp_cont, right_row_w);
  lv_obj_set_width(touch_beep_cont, right_row_w);
}

SysInfoPanel::~SysInfoPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

void SysInfoPanel::foreground() {
  lv_obj_move_foreground(cont);

  auto ifaces = KUtils::get_interfaces();
  std::vector<std::string> network_detail;
  network_detail.push_back("Network");
  for (auto &iface : ifaces) {
    auto ip = KUtils::interface_ip(iface);
    network_detail.push_back(fmt::format("\t{}: {}", iface, ip));
  }
  lv_label_set_text(network_label, fmt::format("{}\n\nGuppyScreen\n\tVersion: " GS_VERSION,
    fmt::join(network_detail, "\n")).c_str());
}

void SysInfoPanel::handle_callback(lv_event_t *e)
{
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);

    if (btn == back_btn.get_container()) {
      lv_obj_move_background(cont);
    } else if (btn == reset_options_btn.get_container()) {
      show_reset_options();
    }
  } else if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
    lv_obj_t *obj = lv_event_get_target(e);
    Config *conf = Config::get_instance();
    if (obj == loglevel_dd) {
      auto idx = lv_dropdown_get_selected(loglevel_dd);
      if (idx != loglevel) {
        if (loglevel < log_levels.size()) {
          loglevel = idx;
          auto ll = spdlog::level::from_str(log_levels[loglevel]);

          spdlog::set_level(ll);
          spdlog::flush_on(ll);
          spdlog::debug("setting log_level to {}", log_levels[loglevel]);
          conf->set<std::string>(conf->df() + "log_level", log_levels[loglevel]);
          conf->save();
        }
      }
    } else if (obj == prompt_estop_toggle) {
      bool should_prompt = lv_obj_has_state(prompt_estop_toggle, LV_STATE_CHECKED);
      conf->set<bool>("/prompt_emergency_stop", should_prompt);
      conf->save();
    } else if (obj == display_sleep_dd) {
      char buf[64];
      lv_dropdown_get_selected_str(display_sleep_dd, buf, sizeof(buf));
      std::string selected_label = buf;

      for (const auto &opt : sleep_options) {
        if (opt.label == selected_label) {
          conf->set<int32_t>("/display_sleep_sec", opt.seconds);
          conf->save();
          break;
        }
      }
    } else if (obj == z_icon_toggle) {
      bool inverted = lv_obj_has_state(z_icon_toggle, LV_STATE_CHECKED);
      conf->set<bool>("/invert_z_direction", inverted);
      conf->save();
    } else if (obj == y_icon_toggle) {
      bool inverted = lv_obj_has_state(y_icon_toggle, LV_STATE_CHECKED);
      conf->set<bool>("/invert_y_direction", inverted);
      conf->save();
    } else if (obj == touch_beep_toggle) {
      bool enabled = lv_obj_has_state(touch_beep_toggle, LV_STATE_CHECKED);
      conf->set<bool>("/touch_beep", enabled);
      conf->save();
      TouchBeep::set_enabled(enabled);
      if (enabled) {
        TouchBeep::beep(); // immediate confirmation that it works
      }
    } else if (obj == theme_dd) {
      auto idx = lv_dropdown_get_selected(theme_dd);
      if (idx != theme) {
        theme = idx;
        auto selected_theme = themes[theme];
        conf->set<std::string>("/theme", selected_theme);
        conf->set<std::string>("/color_preset", "");
        conf->save();
        // los colores se fijan al crear cada pantalla: reiniciar Guppy
        // (el bucle de S90guppyscreen lo vuelve a lanzar en ~3 s)
        spdlog::info("accent color -> {}, restarting", selected_theme);
        _exit(0);
      }
    } else if (obj == ui_theme_dd) {
      auto idx = lv_dropdown_get_selected(ui_theme_dd);
      if (idx != ui_theme) {
        ui_theme = idx;
        conf->set<std::string>("/ui_theme", ui_themes[ui_theme]);
        conf->set<std::string>("/color_preset", "");
        conf->save();
        spdlog::info("ui theme -> {}, restarting", ui_themes[ui_theme]);
        _exit(0);
      }
    } else if (obj == res_dd) {
      auto sizes = DisplayConfig::sizes(DisplayConfig::rotation());
      const int i = lv_dropdown_get_selected(res_dd);
      if (i != DisplayConfig::current_size() && i < (int)sizes.size()) {
        DisplayConfig::apply(sizes[i], DisplayConfig::rotation());
      }
    } else if (obj == rot_dd) {
      const int from = DisplayConfig::rotation(), to = lv_dropdown_get_selected(rot_dd);
      if (to != from) {
        // mismo tamano, tumbado si el giro cambia de vertical a horizontal
        auto cur = DisplayConfig::sizes(from)[DisplayConfig::current_size()];
        if ((to - from) % 2 != 0) std::swap(cur.w, cur.h);
        DisplayConfig::apply(cur, to);
      }
    } else if (obj == def_temp_dd) {
      char buf[64];
      lv_dropdown_get_selected_str(def_temp_dd, buf, sizeof(buf));
      conf->set<int>("/default_extruder_temp", std::stoi(buf));
      conf->save();
    } else if (obj == brightness_dd) {
      // Resolve preset → absolute brightness, apply, and persist.
      auto idx = lv_dropdown_get_selected(brightness_dd);
      if (idx < std::size(brightness_options)) {
        int b_max = KUtils::backlight_max();
        int value = (b_max * brightness_options[idx].percent) / 100;
        if (value < 1) value = 1;  // never write 0 from settings (sleep path does that)
        KUtils::backlight_set(value);
        conf->set<int>("/display_brightness", value);
        conf->save();
      }
    }
  }
}

void SysInfoPanel::show_reset_options() {
  lv_obj_t *overlay = lv_obj_create(lv_scr_act());
  lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_50, 0);
  lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_border_width(overlay, 0, 0);
  lv_obj_set_style_pad_all(overlay, 0, 0);

  lv_obj_t *box = lv_obj_create(overlay);
  KUtils::style_dialog_box(box);
  lv_obj_set_size(box, LV_PCT(92), LV_SIZE_CONTENT);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(box, 8, 0);
  lv_obj_set_style_pad_all(box, 10, 0);
  lv_obj_center(box);

  lv_obj_t *title = lv_label_create(box);
  KUtils::style_dialog_title(title);
  lv_label_set_text(title, "Reset Options");
  lv_obj_set_width(title, LV_PCT(100));

  auto make_opt_btn = [&](const char *lbl_text, const char *desc_text) -> lv_obj_t * {
    lv_obj_t *btn = lv_btn_create(box);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(btn, lv_color_hex(TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 10, 0);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(btn, 3, 0);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, lbl_text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(TC_TITLE), 0);
    lv_obj_set_width(lbl, LV_PCT(100));

    lv_obj_t *desc = lv_label_create(btn);
    lv_label_set_text(desc, desc_text);
    lv_obj_set_style_text_font(desc, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(desc, lv_color_hex(TC_TEXT2), 0);
    lv_obj_set_width(desc, LV_PCT(100));
    lv_label_set_long_mode(desc, LV_LABEL_LONG_WRAP);

    return btn;
  };

  lv_obj_t *btn1 = make_opt_btn(
    "Reset GuppyV settings",
    "Deletes display config and sensor layout.\nGuppyV restarts with defaults."
  );

  lv_obj_t *btn2 = NULL;
  if (fs::exists("/etc/init.d/S58factoryreset")) {
    btn2 = make_opt_btn(
      "Factory Reset Printer",
      "Wipes OpenKE, Klipper config, gcodes and\ncalibration. Reboots to stock firmware."
    );
  }

  lv_obj_t *btn3 = make_opt_btn(
    "Reset Touch Calibration",
    "Clears saved calibration coefficients.\nGuppyV restarts and asks you to recalibrate."
  );

  lv_obj_t *close_btn = lv_btn_create(box);
  lv_obj_set_size(close_btn, LV_PCT(55), 38);
  lv_obj_set_style_bg_color(close_btn, lv_color_hex(TC_BACK_BG), 0);
  lv_obj_set_style_border_width(close_btn, 1, 0);
  lv_obj_set_style_border_color(close_btn, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_radius(close_btn, 10, 0);
  lv_obj_set_style_shadow_width(close_btn, 0, 0);
  lv_obj_t *close_lbl = lv_label_create(close_btn);
  lv_label_set_text(close_lbl, "Close");
  lv_obj_set_style_text_color(close_lbl, lv_color_hex(TC_TITLE), 0);
  lv_obj_center(close_lbl);

  lv_obj_add_event_cb(close_btn, [](lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
      // close_btn -> box -> overlay
      lv_obj_del_async(lv_obj_get_parent(lv_obj_get_parent(lv_event_get_current_target(e))));
    }
  }, LV_EVENT_CLICKED, NULL);

  lv_obj_add_event_cb(btn1, [](lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    ((SysInfoPanel *)e->user_data)->show_reset_confirm(
      "Reset GuppyScreen settings?",
      "Deletes guppyconfig.json and restarts.\nKlipper keeps running.\n\nThis cannot be undone.",
      []() {
        Config *conf = Config::get_instance();
        fs::remove(conf->get_path());
        spdlog::warn("GuppyScreen config reset.");
        _exit(0);
      }
    );
  }, LV_EVENT_CLICKED, this);

  if (btn2) lv_obj_add_event_cb(btn2, [](lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    ((SysInfoPanel *)e->user_data)->show_reset_confirm(
      "Factory Reset Printer?",
      "Wipes OpenKE, Klipper config, gcodes\nand calibration. Reboots to stock.\n\nThis cannot be undone.",
      []() {
        spdlog::warn("Factory reset printer: executing S58factoryreset reset");
        system("/etc/init.d/S58factoryreset reset");
      }
    );
  }, LV_EVENT_CLICKED, this);

  lv_obj_add_event_cb(btn3, [](lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    ((SysInfoPanel *)e->user_data)->show_reset_confirm(
      "Reset Touch Calibration?",
      "Clears saved calibration. GuppyScreen\nwill restart and ask you to recalibrate.",
      []() {
        spdlog::warn("Touch calibration reset requested.");
        Config *conf = Config::get_instance();
        conf->set<bool>("/touch_calibrated", true);
        conf->set<json>("/touch_calibration_coeff", json());
        conf->save();
        _exit(0);
      }
    );
  }, LV_EVENT_CLICKED, this);
}

void SysInfoPanel::show_reset_confirm(const char *title, const char *detail,
                                       const std::function<void()> &cb) {
  static const char *btns[] = {"Cancel", "Confirm", ""};

  lv_obj_t *mbox = lv_msgbox_create(NULL, NULL,
    fmt::format("{}\n\n{}", title, detail).c_str(), btns, false);
  KUtils::style_lock_mbox(mbox);
  lv_obj_t *btnm = lv_msgbox_get_btns(mbox);

  lv_obj_add_event_cb(btnm, [](lv_event_t *e) {
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
    if (dsc->part == LV_PART_ITEMS && dsc->id == 1) {
      dsc->rect_dsc->bg_color = lv_color_hex(TC_DANGER_DARK);
      dsc->rect_dsc->bg_opa   = LV_OPA_COVER;
      dsc->label_dsc->color   = lv_color_white();
    }
  }, LV_EVENT_DRAW_PART_BEGIN, NULL);

  auto *pcb = new std::function<void()>(cb);
  lv_obj_add_event_cb(mbox, [](lv_event_t *e) {
    lv_obj_t *obj = lv_obj_get_parent(lv_event_get_target(e));
    auto *pcb = (std::function<void()> *)e->user_data;
    if (lv_msgbox_get_active_btn(obj) == 1) {
      (*pcb)();
    }
    delete pcb;
    lv_msgbox_close(obj);
  }, LV_EVENT_VALUE_CHANGED, pcb);

  lv_obj_center(mbox);
}
