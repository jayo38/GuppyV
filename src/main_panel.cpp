#include <cstring>
#include "config.h"
#include "theme_colors.h"
#include "main_panel.h"
#include "screen_trial.h"
#include "state.h"
#include "utils.h"
#include "lvgl/lvgl.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <string>

LV_IMG_DECLARE(filament_img);
LV_IMG_DECLARE(spoolman_img);
LV_IMG_DECLARE(move);
LV_IMG_DECLARE(print);
LV_IMG_DECLARE(cooldown_img);
LV_IMG_DECLARE(extruder);
LV_IMG_DECLARE(bed);
LV_IMG_DECLARE(fan);
LV_IMG_DECLARE(heater);
LV_IMG_DECLARE(emergency);
LV_IMG_DECLARE(tab_home_22);
LV_IMG_DECLARE(tab_macros_22);
LV_IMG_DECLARE(tab_console_22);
LV_IMG_DECLARE(tab_tune_22);
LV_IMG_DECLARE(tab_settings_22);

LV_FONT_DECLARE(materialdesign_font_40);
#define MACROS_SYMBOL "\xF3\xB1\xB2\x83"
#define CONSOLE_SYMBOL "\xF3\xB0\x86\x8D"
#define TUNE_SYMBOL "\xF3\xB1\x95\x82"
#define HOME_SYMBOL "\xF3\xB0\x8B\x9C"
#define SETTING_SYMBOL "\xF3\xB0\x92\x93"

MainPanel::MainPanel(KWebSocketClient &websocket,
  std::mutex &lock,
  SpoolmanPanel &sm)
  : NotifyConsumer(lock)
  , ws(websocket)
  , homing_panel(ws, lock)
  , fan_panel(ws, lock)
  , led_panel(ws, lock)
  , preheat_panel(ws)
  , tabview(lv_tabview_create(lv_scr_act(), ui::landscape() ? LV_DIR_LEFT : LV_DIR_BOTTOM, ui::landscape() ? ui::rail() : 52))
  , main_tab(lv_tabview_add_tab(tabview, ui::modern() ? " " : HOME_SYMBOL))
  , macros_tab(lv_tabview_add_tab(tabview, ui::modern() ? " " : MACROS_SYMBOL))
  , macros_panel(ws, lock, macros_tab, [this]() { show_console(); })
  , console_tab(lv_tabview_add_tab(tabview, ui::modern() ? " " : CONSOLE_SYMBOL))
  , console_panel(ws, lock, console_tab)
  , printertune_tab(lv_tabview_add_tab(tabview, ui::modern() ? " " : TUNE_SYMBOL))
  , setting_tab(lv_tabview_add_tab(tabview, ui::modern() ? " " : SETTING_SYMBOL))
  , setting_panel(websocket, lock, setting_tab, sm)
  , main_cont(lv_obj_create(main_tab))
  , print_status_panel(websocket, lock, main_cont)
  , print_panel(ws, lock, print_status_panel, sm)
  , printertune_panel(ws, lock, printertune_tab, print_status_panel.get_finetune_panel(), print_status_panel.get_zoffset_panel())
  , numpad(Numpad(main_cont))
  , extruder_panel(ws, lock, numpad, sm)
  , mmu_panel(ws, lock, extruder_panel)
  , prompt_panel(websocket, lock, main_cont)
  , spoolman_panel(sm)
  , temp_cont(lv_obj_create(main_cont))
  , temp_chart(lv_chart_create(main_cont))
  , homing_btn(main_cont, &move, "Homing", &MainPanel::_handle_homing_cb, this)
  , extrude_btn(main_cont, &filament_img, "Extrude", &MainPanel::_handle_extrude_cb, this)
  , action_btn(main_cont, &fan, "Fans", &MainPanel::_handle_fanpanel_cb, this)
  , slot_btn(main_cont, &heater, "Preheat", &MainPanel::_handle_slot_cb, this)
  , print_btn(main_cont, &print, "Print", &MainPanel::_handle_print_cb, this)
  , cooldown_btn(main_cont, &cooldown_img, "Cooldown", &MainPanel::_handle_cooldown_cb, this)
  , preheat_btn(main_cont, &heater, "Preheat", &MainPanel::_handle_preheat_cb, this)
{
  lv_style_init(&style);
  lv_style_set_img_recolor_opa(&style, LV_OPA_30);
  lv_style_set_img_recolor(&style, lv_color_black());
  lv_style_set_border_width(&style, 0);
  lv_style_set_bg_color(&style, lv_color_hex(TC_BG));

  ws.register_notify_update(this);
  printertune_panel.set_led_cb([this]() { led_panel.foreground(); });
  preheat_panel.set_cooldown_cb([this]() { cooldown(); });
  print_status_panel.set_spoolman(&sm);
  extruder_panel.set_cooldown_guard([this]() { return mmu_panel.cooldown_guard(); });
}

MainPanel::~MainPanel() {
  if (tabview != NULL) {
    lv_obj_del(tabview);
    tabview = NULL;
  }

  sensors.clear();
}

void MainPanel::subscribe() {
  spdlog::trace("main panel subscribing");
  ws.send_jsonrpc("printer.gcode.help", [this](json &d) { console_panel.handle_macros(d); });
  print_panel.subscribe();
}

PrinterTunePanel &MainPanel::get_tune_panel() {
  return printertune_panel;
}

void MainPanel::init(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  for (const auto &el : sensors) {
    auto target_value = j[json::json_pointer(fmt::format("/result/status/{}/target", el.first))];
    if (!target_value.is_null()) {
      int target = target_value.template get<int>();
      el.second->update_target(target);
    }

    auto temp_value = j[json::json_pointer(fmt::format("/result/status/{}/temperature", el.first))];
    if (!temp_value.is_null()) {
      int value = temp_value.template get<int>();
      el.second->update_series(value);
      el.second->update_value(value);
      if (mcu_temp_lbl && el.first.find("extruder") == std::string::npos && el.first.find("heater_bed") == std::string::npos) {
        mcu_seen = true;
        lv_label_set_text_fmt(mcu_temp_lbl, "MCU %d°C", value);
      }
    }
  }

  macros_panel.populate();

  auto fans = State::get_instance()->get_display_fans();
  print_status_panel.init(fans);
  printertune_panel.init(j);

  // Happy Hare: swap Extrude for the MMU panel
  auto mmu = j[json::json_pointer("/result/status/mmu")];
  if (mmu.is_object()) {
    mmu_panel.init(mmu);  // caller already holds lv_lock
    show_mmu();
  }
}

void MainPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  for (const auto &el : sensors) {
    auto target_value = j[json::json_pointer(fmt::format("/params/0/{}/target", el.first))];
    if (!target_value.is_null()) {
      int target = target_value.template get<int>();
      el.second->update_target(target);
    }

    auto temp_value = j[json::json_pointer(fmt::format("/params/0/{}/temperature", el.first))];
    if (!temp_value.is_null()) {
      int value = temp_value.template get<int>();
      el.second->update_series(value);
      el.second->update_value(value);
      if (mcu_temp_lbl && el.first.find("extruder") == std::string::npos && el.first.find("heater_bed") == std::string::npos) {
        mcu_seen = true;
        lv_label_set_text_fmt(mcu_temp_lbl, "MCU %d°C", value);
      }
    }
  }
}

static void scroll_begin_event(lv_event_t *e)
{
  /*Disable the scroll animations. Triggered when a tab button is clicked */
  if (lv_event_get_code(e) == LV_EVENT_SCROLL_BEGIN) {
    lv_anim_t *a = (lv_anim_t *)lv_event_get_param(e);
    if (a)  a->time = 0;
  }
}

/* Sustituye el gris por defecto del tema (0x282B30) por el fondo nuevo en toda la jerarquia */
static void retheme_bg(lv_obj_t *o) {
  if (lv_color_to32(lv_obj_get_style_bg_color(o, 0)) == 0xFF282B30 && lv_obj_get_style_bg_opa(o, 0) > LV_OPA_50) {
    lv_obj_set_style_bg_color(o, lv_color_hex(TC_BG), 0);
  }
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) retheme_bg(lv_obj_get_child(o, i));
}

void MainPanel::create_panel() {
  lv_obj_clear_flag(lv_tabview_get_content(tabview), LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(lv_tabview_get_content(tabview), scroll_begin_event, LV_EVENT_SCROLL_BEGIN, NULL);

  // always reset the Macros tab to its Favorites view whenever it's opened
  lv_obj_add_event_cb(tabview, &MainPanel::_handle_tab_changed, LV_EVENT_VALUE_CHANGED, this);

  lv_obj_t *tab_btns = lv_tabview_get_tab_btns(tabview);
  // catch re-taps of the already-active tab (no VALUE_CHANGED is raised then)
  lv_obj_add_event_cb(tab_btns, &MainPanel::_handle_tab_btn_clicked, LV_EVENT_CLICKED, this);
  lv_obj_set_style_bg_color(tab_btns, lv_color_hex(TC_BAR_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_grad_dir(tab_btns, LV_GRAD_DIR_NONE, LV_PART_MAIN);
  lv_obj_set_style_radius(tab_btns, 0, LV_PART_MAIN);
  for (lv_obj_t *bo : {lv_scr_act(), tabview, lv_tabview_get_content(tabview), main_tab, macros_tab, console_tab, printertune_tab, setting_tab}) { lv_obj_set_style_bg_color(bo, lv_color_hex(TC_BG), 0); lv_obj_set_style_bg_opa(bo, LV_OPA_COVER, 0); }
  lv_obj_set_style_border_width(tab_btns, ui::modern() ? 1 : 0, LV_PART_MAIN);
  lv_obj_set_style_border_side(tab_btns, ui::landscape() ? LV_BORDER_SIDE_RIGHT : LV_BORDER_SIDE_TOP, LV_PART_MAIN);
  lv_obj_set_style_border_color(tab_btns, lv_color_hex(TC_BORDER), LV_PART_MAIN);
  if (ui::modern()) {
    lv_obj_set_style_pad_all(tab_btns, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(tab_btns, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(tab_btns, LV_OPA_TRANSP, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(tab_btns, LV_OPA_TRANSP, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(tab_btns, 0, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_outline_width(tab_btns, 0, LV_PART_ITEMS | LV_STATE_FOCUS_KEY);
    const char *names[] = {"Home", "Macros", "Console", "Tune", "Settings"};
    const void *icons[] = {&tab_home_22, &tab_macros_22, &tab_console_22, &tab_tune_22, &tab_settings_22};
    const bool land = ui::landscape();
    // horizontal: barra a la izquierda con las cinco pestanas y STOP abajo.
    // vertical: cinco casillas; STOP tapa la del centro (Console), que se abre desde Settings
    const lv_coord_t tab_len = land ? ui::height() / 6 : (ui::width() - 2) / 5;
    // horizontal: icono y letra tan grandes como deje el alto de la casilla
    const int rail = ui::rail();
    const int ic_sz = !land ? 22 : tab_len >= 58 ? 30 : tab_len >= 50 ? 26 : 22;
    const lv_font_t *tab_font = ic_sz == 30 ? &lv_font_montserrat_14 : ic_sz == 26 ? &lv_font_montserrat_12 : &lv_font_montserrat_10;
    const int block = ic_sz + 4 + lv_font_get_line_height(tab_font);
    if (land) lv_obj_set_style_pad_bottom(tab_btns, ui::height() - 5 * tab_len, LV_PART_MAIN);
    else      lv_btnmatrix_set_btn_ctrl(tab_btns, 2, LV_BTNMATRIX_CTRL_DISABLED);
    for (int i = 0; i < 5; i++) {
      if (!land && i == 2) continue;
      int cx = 1 + i * tab_len;
      const int cy = i * tab_len + (tab_len - block) / 2;
      lv_obj_t *bar = lv_obj_create(tab_btns);
      lv_obj_add_flag(bar, LV_OBJ_FLAG_FLOATING);
      lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
      if (land) lv_obj_set_size(bar, 4, block - 4); else lv_obj_set_size(bar, 30, 2);
      lv_obj_set_style_radius(bar, 1, 0);
      lv_obj_set_style_border_width(bar, 0, 0);
      lv_obj_set_style_pad_all(bar, 0, 0);
      lv_obj_set_style_bg_color(bar, lv_color_hex(TC_ACCENT), 0);
      lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
      if (land) lv_obj_align(bar, LV_ALIGN_TOP_LEFT, 0, cy + 2);
      else lv_obj_align(bar, LV_ALIGN_TOP_LEFT, cx + (tab_len - 30) / 2, 0);
      tab_bars[i] = bar;

      lv_obj_t *ic = lv_img_create(tab_btns);
      lv_obj_add_flag(ic, LV_OBJ_FLAG_FLOATING);
      lv_obj_clear_flag(ic, LV_OBJ_FLAG_CLICKABLE);
      (lv_img_set_src)(ic, ui::img_at(icons[i], ic_sz));
      lv_obj_set_style_img_recolor_opa(ic, LV_OPA_COVER, 0);
      if (land) lv_obj_align(ic, LV_ALIGN_TOP_LEFT, (rail - ic_sz) / 2, cy);
      else lv_obj_align(ic, LV_ALIGN_TOP_LEFT, cx + (tab_len - 22) / 2, 9);
      tab_icons[i] = ic;

      lv_obj_t *l = lv_label_create(tab_btns);
      lv_obj_add_flag(l, LV_OBJ_FLAG_FLOATING);
      lv_obj_clear_flag(l, LV_OBJ_FLAG_CLICKABLE);
      lv_label_set_text(l, names[i]);
      lv_obj_set_width(l, land ? rail : tab_len);
      lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_style_text_font(l, tab_font, 0);
      if (land) lv_obj_align(l, LV_ALIGN_TOP_LEFT, 0, cy + ic_sz + 4);
      else lv_obj_align(l, LV_ALIGN_BOTTOM_LEFT, cx, -5);
      tab_labels[i] = l;
    }
    update_tab_labels();

    lv_obj_t *stop = lv_btn_create(tab_btns);
    stop_btn = stop;
    lv_obj_add_flag(stop, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(stop, land ? rail - 12 : tab_len - 4, land ? std::min<int>(tab_len - 8, 56) : 42);
    if (land) lv_obj_align(stop, LV_ALIGN_TOP_LEFT, 6, 5 * tab_len + (tab_len - std::min<int>(tab_len - 8, 56)) / 2);
    else      lv_obj_align(stop, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_radius(stop, 10, 0);
    lv_obj_set_style_pad_all(stop, 0, 0);
    lv_obj_set_style_shadow_width(stop, 0, 0);
    lv_obj_set_style_bg_color(stop, lv_color_hex(TC_DANGER_DARK), 0);
    lv_obj_set_style_border_width(stop, 1, 0);
    lv_obj_set_style_border_color(stop, lv_color_hex(TC_DANGER), 0);
    lv_obj_t *si = lv_img_create(stop);
    (lv_img_set_src)(si, ui::img_at(&emergency, ic_sz == 30 ? 26 : 22));
    lv_obj_set_style_img_recolor(si, lv_color_white(), 0);
    lv_obj_set_style_img_recolor_opa(si, LV_OPA_COVER, 0);
    lv_obj_align(si, LV_ALIGN_CENTER, 0, ic_sz == 30 ? -9 : -7);
    lv_obj_t *sl = lv_label_create(stop);
    lv_label_set_text(sl, "STOP");
    lv_obj_set_style_text_font(sl, ic_sz == 30 ? &lv_font_montserrat_14 : land ? &lv_font_montserrat_12 : &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(sl, lv_color_white(), 0);
    lv_obj_align(sl, LV_ALIGN_CENTER, 0, ic_sz == 30 ? 14 : 12);
    lv_obj_add_event_cb(stop, [](lv_event_t *e) {
      KUtils::emergency_stop(((MainPanel *)lv_event_get_user_data(e))->ws);
    }, LV_EVENT_CLICKED, this);
  } else {
    lv_obj_set_style_bg_opa(tab_btns, LV_OPA_TRANSP, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(tab_btns, LV_OPA_COVER, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(tab_btns, lv_color_hex(TC_ACCENT_BG), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(tab_btns, lv_color_hex(TC_MUTED), LV_PART_ITEMS);
    lv_obj_set_style_text_color(tab_btns, lv_color_hex(TC_ACCENT), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_font(tab_btns, &materialdesign_font_40, LV_STATE_DEFAULT);
  }

  lv_obj_set_style_pad_all(main_tab, 0, 0);
  lv_obj_set_style_pad_all(macros_tab, 0, 0);
  lv_obj_set_style_pad_all(console_tab, 0, 0);
  lv_obj_set_style_pad_all(printertune_tab, 0, 0);
  lv_obj_set_style_pad_all(setting_tab, 0, 0);

  setting_panel.on_console([this]() { show_console(); });
  setting_panel.on_prompt_check([this]() { return is_prompt_visible(); });

  create_main(main_tab);
  retheme_bg(tabview);
  if (!ui::modern()) {
    lv_obj_set_style_bg_color(temp_cont, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_radius(temp_cont, 14, 0);
  }
}

/* Estado real de la impresora en la cabecera de Home. */
void MainPanel::update_status_row() {
  if (status_lbl == NULL) return;
  const char *txt = "Ready";
  uint32_t col = TC_OK;
  const bool paused = KUtils::is_paused();
  if (!ws.is_online()) {
    txt = "Offline"; col = TC_DANGER;
  } else if (!ws.is_klippy_connected()) {
    txt = "Klipper offline"; col = TC_DANGER;
  } else {
    json hook = State::get_instance()->get_data("/printer_state/webhooks/state"_json_pointer);
    const std::string st = hook.is_string() ? hook.template get<std::string>() : "";
    if (st == "shutdown")      { txt = "Shutdown";   col = TC_DANGER; }
    else if (st == "error")    { txt = "Error";      col = TC_DANGER; }
    else if (st != "ready")    { txt = "Connecting"; col = TC_WARN; }
    else if (paused)           { txt = "Paused";     col = TC_WARN; }
    else if (KUtils::is_printing()) { txt = "Printing"; col = TC_ACCENT; }
  }
  // solo se toca si cambia: cada set_text redibuja la fila
  if (strcmp(lv_label_get_text(status_lbl), txt) != 0) lv_label_set_text(status_lbl, txt);
  lv_color_t c = lv_color_hex(col);
  if (lv_obj_get_style_bg_color(status_dot, 0).full != c.full)
    lv_obj_set_style_bg_color(status_dot, c, 0);
  const char *ptxt = paused || KUtils::is_printing() ? "Print status  " LV_SYMBOL_RIGHT : "Print G-code  " LV_SYMBOL_RIGHT;
  if (strcmp(lv_label_get_text(print_btn.get_label()), ptxt) != 0) print_btn.set_text(ptxt);
  // sin sensor de placa, el nombre de la impresora
  if (!mcu_seen) {
    const std::string name = KUtils::printer_name();
    if (name != lv_label_get_text(mcu_temp_lbl)) {
      lv_label_set_text(mcu_temp_lbl, name.c_str());
      lv_obj_set_width(mcu_temp_lbl, LV_SIZE_CONTENT);
    }
  }
  // en pausa, la pastilla "Paused" ocupa el sitio de la temperatura del MCU
  if (paused != lv_obj_has_flag(mcu_temp_lbl, LV_OBJ_FLAG_HIDDEN)) {
    if (paused) lv_obj_add_flag(mcu_temp_lbl, LV_OBJ_FLAG_HIDDEN);
    else        lv_obj_clear_flag(mcu_temp_lbl, LV_OBJ_FLAG_HIDDEN);
  }
}

void MainPanel::update_tab_labels() {
  uint32_t act = lv_tabview_get_tab_act(tabview);
  for (int i = 0; i < 5; i++) {
    // en vertical Console vive dentro de Settings
    bool on = ((uint32_t)i == act) || (act == 2 && i == 4 && !ui::landscape());
    if (tab_labels[i])
      lv_obj_set_style_text_color(tab_labels[i], lv_color_hex(on ? TC_ACCENT : TC_MUTED), 0);
    if (tab_icons[i])
      lv_obj_set_style_img_recolor(tab_icons[i], lv_color_hex(on ? TC_ACCENT : TC_MUTED), 0);
    if (tab_bars[i]) {
      if (on) lv_obj_clear_flag(tab_bars[i], LV_OBJ_FLAG_HIDDEN);
      else    lv_obj_add_flag(tab_bars[i], LV_OBJ_FLAG_HIDDEN);
    }
  }
}

void MainPanel::handle_homing_cb(lv_event_t *event) {
  spdlog::trace("clicked homing1");
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked homing");
    // Allowed while paused (toolhead is parked) - only block mid-print.
    if (KUtils::is_printing() && !KUtils::is_paused()) {
      KUtils::notify_locked();
      return;
    }
    homing_panel.foreground();
  }
}

void MainPanel::handle_extrude_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked extruder");
    // Allowed while paused so the user can purge/load filament (runout, manual
    // colour change) - only block mid-print.
    if (KUtils::is_printing() && !KUtils::is_paused()) {
      KUtils::notify_locked();
      return;
    }
    extruder_panel.foreground();
  }
}

void MainPanel::handle_fanpanel_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked fan panel");
    fan_panel.foreground();
  }
}

void MainPanel::handle_slot_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked led/mmu panel");
    if (mmu_panel.present()) mmu_panel.foreground();
    else preheat_panel.foreground();
  }
}

void MainPanel::handle_cooldown_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) cooldown();
}

/* Con MMU, su boton ocupa el sitio de Preheat, que pasa a la fila de Cooldown */
void MainPanel::show_mmu() {
  slot_btn.set_text("MMU");
  slot_btn.set_image(&spoolman_img);
  slot_btn.set_accent(lv_color_hex(TC_WARN));
  if (!ui::modern()) return;
  lv_obj_clear_flag(preheat_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  layout_home();
  print_status_panel.set_spool_action([this]() { mmu_panel.foreground(); });
}

/* Print es el boton principal: el mas alto, abajo del todo o bajo las
 * temperaturas. Cooldown (y Preheat, si hay MMU) va en el otro extremo. */
void MainPanel::layout_home() {
  if (ui::roomy()) {   // vertical ancho: tres por fila, para que no queden estirados
    static lv_coord_t c6[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t up[] = {76, LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t down[] = {LV_GRID_FR(1), LV_GRID_FR(1), 76, LV_GRID_TEMPLATE_LAST};
    const bool low = KUtils::print_below();
    const int r = low ? 0 : 1;
    const bool mmu = !lv_obj_has_flag(preheat_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    auto put = [](lv_obj_t *o, int c, int span, int row) {
      lv_obj_set_grid_cell(o, LV_GRID_ALIGN_STRETCH, c, span, LV_GRID_ALIGN_STRETCH, row, 1);
    };
    lv_obj_set_grid_dsc_array(lv_obj_get_parent(print_btn.get_container()), c6, low ? down : up);
    put(print_btn.get_container(), 0, 6, low ? 2 : 0);
    put(homing_btn.get_container(), 0, 2, r);
    put(extrude_btn.get_container(), 2, 2, r);
    put(action_btn.get_container(), 4, 2, r);
    put(slot_btn.get_container(), 0, mmu ? 2 : 3, r + 1);
    put(preheat_btn.get_container(), 2, 2, r + 1);
    put(cooldown_btn.get_container(), mmu ? 4 : 3, mmu ? 2 : 3, r + 1);
    put(print_status_panel.get_mini_container(), 0, 4, r);
    return;
  }
  static lv_coord_t col[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t row_up[] = {66, LV_GRID_FR(1), LV_GRID_FR(1), 34, LV_GRID_TEMPLATE_LAST};
  static lv_coord_t row_down[] = {34, LV_GRID_FR(1), LV_GRID_FR(1), 66, LV_GRID_TEMPLATE_LAST};
  const bool below = KUtils::print_below();
  const bool two = !lv_obj_has_flag(preheat_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  const int pr = below ? 3 : 0, cr = below ? 0 : 3;
  lv_obj_set_grid_dsc_array(lv_obj_get_parent(print_btn.get_container()), col, below ? row_down : row_up);
  lv_obj_set_grid_cell(print_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, pr, 1);
  lv_obj_set_grid_cell(cooldown_btn.get_container(), LV_GRID_ALIGN_STRETCH, two ? 1 : 0, two ? 1 : 2, LV_GRID_ALIGN_STRETCH, cr, 1);
  lv_obj_set_grid_cell(preheat_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, cr, 1);
}

void MainPanel::cooldown() {
  {
    std::string g = "SET_HEATER_TEMPERATURE HEATER=extruder TARGET=0\nSET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=0";
    Config *conf = Config::get_instance();
    auto v = conf->get_json(conf->df() + "default_macros/cooldown");
    if (!v.is_null()) g = v.template get<std::string>();
    ws.gcode_script(g);
    if (!mmu_panel.cooldown_guard()) KUtils::notify_toast("Cooldown", 1500);
  }
}

void MainPanel::handle_print_cb(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    spdlog::trace("clicked print");
    // con una impresion en marcha, el boton lleva de vuelta a su pantalla
    if (KUtils::is_printing() || KUtils::is_paused()) print_status_panel.foreground();
    else print_panel.foreground();
  }
}

void MainPanel::handle_tab_changed(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_VALUE_CHANGED) {
    uint32_t act = lv_tabview_get_tab_act(tabview);
    update_tab_labels();
    // macros_tab (index 1) resets to Favorites; console_tab (index 2) to Terminal
    if (act == 1) {
      macros_panel.reset_to_favorites();
    } else if (act == 2) {
      console_panel.reset_to_terminal();
    }
  }
}

void MainPanel::show_console() {
  // console tab is index 2; switch to it and show the terminal so a macro
  // launched from the Macros screen is visible executing
  lv_tabview_set_act(tabview, 2, LV_ANIM_OFF);
  update_tab_labels();
  console_panel.reset_to_terminal();
}

void MainPanel::set_emergency(bool on) {
  lv_obj_t *tabs = lv_tabview_get_tab_btns(tabview);
  // con otra pantalla encima (Wi-Fi, System...) no se le quita de delante al volver
  lv_obj_t *top = NULL;
  lv_obj_t *scr = lv_obj_get_parent(tabview);
  for (int i = (int)lv_obj_get_child_cnt(scr) - 1; i >= 0 && top == NULL; i--) {
    lv_obj_t *c = lv_obj_get_child(scr, i);
    if (!lv_obj_has_flag(c, LV_OBJ_FLAG_HIDDEN)) top = c;
  }
  if (on) lv_obj_move_foreground(tabview);
  if (on || top == tabview) {
    lv_tabview_set_act(tabview, 0, LV_ANIM_OFF);
    update_tab_labels();
  }
  for (int i : {1, 3}) {
    if (on) lv_btnmatrix_set_btn_ctrl(tabs, i, LV_BTNMATRIX_CTRL_DISABLED);
    else    lv_btnmatrix_clear_btn_ctrl(tabs, i, LV_BTNMATRIX_CTRL_DISABLED);
    if (tab_icons[i])  lv_obj_set_style_img_opa(tab_icons[i], on ? LV_OPA_50 : LV_OPA_COVER, 0);
    if (tab_labels[i]) lv_obj_set_style_text_opa(tab_labels[i], on ? LV_OPA_50 : LV_OPA_COVER, 0);
  }
  if (stop_btn == NULL) return;
  if (on) lv_obj_add_state(stop_btn, LV_STATE_DISABLED);
  else    lv_obj_clear_state(stop_btn, LV_STATE_DISABLED);
  lv_obj_set_style_opa(stop_btn, on ? LV_OPA_50 : LV_OPA_COVER, 0);
}

void MainPanel::handle_tab_btn_clicked(lv_event_t *event) {
  // Fires on every tab-button click, including re-tapping the already-active
  // tab (which does NOT raise VALUE_CHANGED). Mirror handle_tab_changed so the
  // Console tab always drops back to its terminal, and Macros back to Favorites.
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  uint32_t act = lv_tabview_get_tab_act(tabview);
  if (act == 1) {
    macros_panel.reset_to_favorites();
  } else if (act == 2) {
    console_panel.reset_to_terminal();
  }
}

void MainPanel::create_main(lv_obj_t *parent)
{
  lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW_WRAP);

  /* Row 0: sensors (CONTENT-sized). Row 1: chart fills the rest. The
   * previous buffer row left a visible whitespace gap between sensors and chart. */
  static lv_coord_t grid_main_row_dsc[] = {LV_GRID_CONTENT, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t grid_main_col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_TEMPLATE_LAST};

  lv_obj_set_style_bg_color(main_cont, lv_color_hex(TC_BG), 0); lv_obj_set_style_bg_opa(main_cont, LV_OPA_COVER, 0);
  lv_obj_clear_flag(main_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_height(main_cont, LV_PCT(100));

  lv_obj_set_flex_grow(main_cont, 1);
  lv_obj_set_grid_dsc_array(main_cont, grid_main_col_dsc, grid_main_row_dsc);
  const bool portrait = ui::modern();
  /* Home Bento 2026 en vertical: status bar + 2 tarjetas termicas + Hero Print + 2x2 + Cooldown */
  if (portrait) {
    lv_obj_set_layout(main_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(main_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(main_cont, 10, 0);
    lv_obj_set_style_pad_top(main_cont, 8, 0);
    lv_obj_set_style_pad_row(main_cont, 8, 0);
    lv_obj_set_style_pad_column(main_cont, 0, 0);

    status_row = lv_obj_create(main_cont);
    lv_obj_set_size(status_row, LV_PCT(100), 22);
    lv_obj_set_style_bg_opa(status_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(status_row, 0, 0);
    lv_obj_set_style_pad_all(status_row, 0, 0);
    lv_obj_set_style_pad_column(status_row, 6, 0);
    lv_obj_clear_flag(status_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(status_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *dot = lv_obj_create(status_row);
    lv_obj_set_size(dot, 8, 8);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(TC_OK), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
    status_dot = dot;

    lv_obj_t *st_lbl = lv_label_create(status_row);
    lv_label_set_text(st_lbl, "Connecting");
    status_lbl = st_lbl;
    lv_obj_set_style_text_font(st_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(st_lbl, lv_color_hex(TC_WHITE), 0);

    lv_obj_t *sp = lv_obj_create(status_row);
    lv_obj_set_size(sp, 1, 1);
    lv_obj_set_flex_grow(sp, 1);
    lv_obj_set_style_bg_opa(sp, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(sp, 0, 0);

    mcu_temp_lbl = lv_label_create(status_row);
    lv_label_set_text(mcu_temp_lbl, "");
    lv_obj_set_style_text_font(mcu_temp_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(mcu_temp_lbl, lv_color_hex(TC_TEXT2), 0);

    // a prueba junto a otra pantalla: el boton ocupa el sitio del nombre
    if (ScreenTrial::pending()) {
      lv_obj_add_flag(mcu_temp_lbl, LV_OBJ_FLAG_HIDDEN);
      ScreenTrial::create_chip(status_row);
    }

    // el timer corre dentro de lv_timer_handler, que ya tiene lv_lock
    lv_timer_create([](lv_timer_t *t) {
      ((MainPanel *)t->user_data)->update_status_row();
    }, 500, this);
  }

  /* Horizontal: a la izquierda temperaturas y grafica, a la derecha los botones */
  const bool land = ui::landscape();
  if (land) {
    static lv_coord_t l_col[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t l_row[] = {22, 92, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(main_cont, l_col, l_row);
    lv_obj_set_style_pad_column(main_cont, 10, 0);
    lv_obj_set_grid_cell(status_row, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 0, 1);
  }

  lv_obj_t *btn_wrapper = lv_obj_create(main_cont);
  lv_obj_clear_flag(btn_wrapper, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(btn_wrapper, 0, 0);
  lv_obj_set_style_border_width(btn_wrapper, 0, 0);
  lv_obj_set_style_bg_opa(btn_wrapper, LV_OPA_TRANSP, 0);

  if (portrait) {
    lv_obj_set_width(btn_wrapper, LV_PCT(100));
    lv_obj_set_height(btn_wrapper, 10);
    lv_obj_set_flex_grow(btn_wrapper, 1);
    if (land) lv_obj_set_grid_cell(btn_wrapper, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 2);
    lv_obj_set_style_pad_row(btn_wrapper, 8, 0);
    lv_obj_set_style_pad_column(btn_wrapper, 8, 0);

    lv_obj_set_parent(print_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(homing_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(extrude_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(action_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(slot_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(cooldown_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(preheat_btn.get_container(), btn_wrapper);

    homing_btn.set_text("Move");
    print_btn.set_text("Print G-code  " LV_SYMBOL_RIGHT);
    print_btn.make_wide(NULL, 34);
    lv_obj_add_flag(print_btn.get_container(), LV_OBJ_FLAG_USER_1);   // letra fija
    lv_obj_set_style_text_font(print_btn.get_label(), land && ui::width() < 520 ? &lv_font_montserrat_16 : &lv_font_montserrat_20, 0);
    lv_obj_set_style_bg_color(print_btn.get_container(), lv_color_hex(TC_BTN_PRIMARY), 0);
    lv_obj_set_style_border_color(print_btn.get_container(), lv_color_hex(TC_BTN_PRIMARY), 0);
    lv_obj_set_style_img_recolor(print_btn.get_button(), lv_color_white(), 0);
    lv_obj_set_style_text_color(print_btn.get_label(), lv_color_white(), 0);
    lv_obj_set_flex_align(print_btn.get_container(), LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    homing_btn.set_accent(lv_color_hex(TC_ACCENT));
    extrude_btn.set_accent(lv_color_hex(tc_second()));   // nunca de la gama de Move
    action_btn.set_accent(lv_color_hex(TC_TEAL));
    slot_btn.set_accent(lv_color_hex(TC_ORANGE));
    preheat_btn.set_accent(lv_color_hex(TC_ORANGE));
    preheat_btn.make_wide(NULL, 24);
    lv_obj_set_flex_align(preheat_btn.get_container(), LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_text_color(preheat_btn.get_label(), lv_color_hex(TC_TEXT2), 0);

    cooldown_btn.set_accent(lv_color_hex(TC_CYAN));
    cooldown_btn.make_wide(NULL, 24);
    lv_obj_set_flex_align(cooldown_btn.get_container(), LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_text_color(cooldown_btn.get_label(), lv_color_hex(TC_TEXT2), 0);

    if (ui::roomy()) {   // aqui son botones como los demas: icono arriba y texto debajo
      for (ButtonContainer *b : {&preheat_btn, &cooldown_btn}) {
        lv_obj_set_flex_flow(b->get_container(), LV_FLEX_FLOW_COLUMN);
        lv_obj_set_size(lv_obj_get_child(b->get_container(), 0), 34, 34);
        lv_obj_set_style_text_color(b->get_label(), lv_color_hex(TC_TITLE), 0);
      }
    }
    lv_obj_set_grid_cell(homing_btn.get_container(),   LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_grid_cell(extrude_btn.get_container(),  LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_grid_cell(action_btn.get_container(),   LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
    lv_obj_set_grid_cell(slot_btn.get_container(),      LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  } else {
    lv_obj_set_grid_cell(btn_wrapper, LV_GRID_ALIGN_STRETCH, 2, 2, LV_GRID_ALIGN_STRETCH, 0, 2);
    static lv_coord_t btn_col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t btn_row_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(btn_wrapper, btn_col_dsc, btn_row_dsc);
    lv_obj_set_parent(homing_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(extrude_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(action_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(slot_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(print_btn.get_container(), btn_wrapper);
    lv_obj_set_parent(cooldown_btn.get_container(), btn_wrapper);
    homing_btn.set_accent(lv_color_hex(TC_ACCENT)); extrude_btn.set_accent(lv_color_hex(TC_PURPLE)); action_btn.set_accent(lv_color_hex(TC_TEAL)); slot_btn.set_accent(lv_color_hex(TC_ORANGE)); print_btn.set_accent(lv_color_hex(TC_ACCENT)); cooldown_btn.set_accent(lv_color_hex(TC_CYAN));
    lv_obj_set_grid_cell(homing_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(extrude_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(action_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_grid_cell(slot_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_grid_cell(print_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
    lv_obj_set_grid_cell(cooldown_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  }

  lv_obj_add_flag(preheat_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
  if (portrait) {
    layout_home();
    KUtils::on_print_below_changed([this]() { layout_home(); });
  }

  // The print overlay (shown only while printing, when Homing/Extrude are
  // locked) lives in the button cluster, left-aligned with the Homing box.
  lv_obj_t *mini = print_status_panel.get_mini_container();
  lv_obj_set_parent(mini, btn_wrapper);
  if (portrait) {
    // tarjeta a todo el ancho sobre Move/Extrude (fila 1), bloqueados al imprimir
    lv_obj_clear_flag(mini, LV_OBJ_FLAG_FLOATING);
    if (ui::roomy()) layout_home();
    else lv_obj_set_grid_cell(mini, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_style_bg_color(mini, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_border_width(mini, 1, 0);
    lv_obj_set_style_border_color(mini, lv_color_hex(TC_ACCENT), 0);
    lv_obj_set_style_radius(mini, 14, 0);
    lv_obj_set_style_pad_column(mini, 12, 0);
  } else {
    lv_obj_align(mini, LV_ALIGN_TOP_LEFT, 0, 0);
  }

  // The "Paused" chip (shown only while paused, when the buttons are live)
  // parks in the top-right corner. It's small enough to leave the buttons
  // underneath it tappable while staying clearly visible.
  lv_obj_t *paused_chip = print_status_panel.get_mini_chip();
  lv_obj_set_parent(paused_chip, main_cont);
  lv_obj_align(paused_chip, LV_ALIGN_TOP_RIGHT, portrait ? 0 : -4, portrait ? -1 : 4);

  /* Disable scrolling on the sensor container - the 5px left border on each
   * sensor row was tripping the horizontal scrollbar even though everything
   * fits visually. */
  lv_obj_clear_flag(temp_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(temp_cont, LV_SCROLLBAR_MODE_OFF);
  if (portrait) {
    lv_obj_set_width(temp_cont, LV_PCT(100));
    lv_obj_set_height(temp_cont, 92);
    lv_obj_set_style_bg_opa(temp_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(temp_cont, 0, 0);
    lv_obj_set_style_pad_all(temp_cont, 0, 0);
    lv_obj_set_style_pad_column(temp_cont, 8, 0);
    lv_obj_set_flex_flow(temp_cont, LV_FLEX_FLOW_ROW);
    if (status_row) lv_obj_move_to_index(status_row, 0);
    lv_obj_move_to_index(temp_cont, 1);
    if (land) lv_obj_set_grid_cell(temp_cont, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  } else {
    lv_obj_set_style_pad_all(temp_cont, 0, 0);
    lv_obj_set_style_pad_row(temp_cont, 0, 0);
    lv_obj_set_flex_flow(temp_cont, LV_FLEX_FLOW_COLUMN);
  }
  if (!portrait) {
    /* Row 0 is CONTENT-sized - it shrinks to fit only the sensor rows. */
    lv_obj_set_grid_cell(temp_cont, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 0, 1);
  }

  lv_obj_align(temp_chart, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_width(temp_chart, LV_PCT(45));
  lv_obj_set_style_size(temp_chart, 0, LV_PART_INDICATOR);

  lv_chart_set_range(temp_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 300);
  /* Chart in row 1, stretches to fill remaining space below the sensor rows. */
  lv_obj_set_grid_cell(temp_chart, LV_GRID_ALIGN_END, 0, 2, LV_GRID_ALIGN_STRETCH, 1, 1);
  if (land) {
    lv_obj_t *card = lv_obj_create(main_cont);
    lv_obj_set_grid_cell(card, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(card, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_pad_all(card, 8, 0);
    lv_obj_set_style_pad_left(card, 30, 0);   // sitio para los grados
    lv_obj_set_parent(temp_chart, card);
    lv_obj_set_size(temp_chart, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(temp_chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(temp_chart, 0, 0);
    lv_obj_set_style_pad_all(temp_chart, 0, 0);
    lv_obj_set_style_line_color(temp_chart, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_text_color(temp_chart, lv_color_hex(TC_TEXT2), LV_PART_TICKS);
  } else if (portrait) lv_obj_add_flag(temp_chart, LV_OBJ_FLAG_HIDDEN);
  /* 7 major ticks = labels at 0,50,100,...,300 - 50° steps for easier reading. */
  lv_chart_set_axis_tick(temp_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 0, 7, 5, true, 25);
  lv_obj_set_style_text_font(temp_chart, &lv_font_montserrat_10, LV_PART_TICKS);

  /* 5 interior horizontal div lines align with the 50° tick interval (50,100,150,200,250). */
  lv_chart_set_div_line_count(temp_chart, 5, 8);
  /* point_count + zoom_x previously 5000 each, which compressed all data into
   * the rightmost slice of the chart. With zoom 256 (1x) and a smaller point
   * buffer, the pre-populated samples spread across the full chart width. */
  lv_chart_set_point_count(temp_chart, 300);
  lv_chart_set_zoom_x(temp_chart, 256);
  /* Scroll is set in create_sensors() after sensors are added and layout is stable. */
}

void MainPanel::create_sensors(json &temp_sensors) {
  std::lock_guard<std::mutex> lock(lv_lock);
  sensors.clear();
  for (auto &sensor : temp_sensors.items()) {
    std::string key = sensor.key();
    std::string sensor_name = key;
    bool controllable = sensor.value()["controllable"].template get<bool>();

    lv_color_t color_code = lv_color_hex(TC_WARN);
    if (!sensor.value()["color"].is_number()) {
      std::string color = sensor.value()["color"].template get<std::string>();
      if (color == "red") {
        color_code = lv_color_hex(TC_ORANGE);
      } else if (color == "purple") {
        color_code = lv_color_hex(TC_PURPLE);
      } else if (color == "blue") {
        color_code = lv_color_hex(TC_ACCENT);
      }
    } else {
      color_code = lv_palette_main((lv_palette_t)sensor.value()["color"].template get<int>());
    }

    std::string display_name = sensor.value()["display_name"].template get<std::string>();

    SensorType type = SensorType::Heater;
    auto space_idx = key.find(' ');
    if (space_idx != std::string::npos) {
      std::string sensor_type = key.substr(0, space_idx);
      sensor_name = key.substr(space_idx + 1);
      if (sensor_type == "temperature_fan") {
        type = SensorType::TempFan;
      } else if (sensor_type == "temperature_sensor") {
        type = SensorType::Sensor;
      }
    }

    const void *sensor_img = &heater;
    if (key == "extruder") {
      sensor_img = &extruder;
    } else if (key == "heater_bed") {
      sensor_img = &bed;
    }

    lv_chart_series_t *temp_series =
      lv_chart_add_series(temp_chart, color_code, LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_value(temp_chart, temp_series, 0);

    auto sc = std::make_shared<SensorContainer>(ws, temp_cont, sensor_img, 150,
      display_name.c_str(), color_code, controllable, false, numpad, sensor_name,
      temp_chart, temp_series, type);

    /* Controllable sensors (extruder, bed) get a second series rendered as a
     * faint horizontal line at the target temperature so the user can see
     * actual vs set at a glance. */
    if (controllable) {
      lv_color_t target_color = lv_color_mix(color_code, lv_color_white(), 128);
      lv_chart_series_t *target_series =
        lv_chart_add_series(temp_chart, target_color, LV_CHART_AXIS_PRIMARY_Y);
      lv_chart_set_all_value(temp_chart, target_series, 0);
      sc->set_target_series(target_series);
    }

    /* En Home vertical: solo las 2 tarjetas termicas controlables (Nozzle + Bed)
     * van en el bloque Bento; los sensores extra (MCU Temp) van en la barra superior. */
    if (ui::modern() && !controllable && type == SensorType::Sensor) {
      lv_obj_add_flag(sc->get_sensor(), LV_OBJ_FLAG_HIDDEN);
    }
    sensors.insert({key, sc});
  }

  if (ui::modern()) {
    lv_obj_set_height(temp_cont, 92);
    if (status_row) lv_obj_move_to_index(status_row, 0);
    lv_obj_move_to_index(temp_cont, 1);
  }
  lv_obj_update_layout(main_cont);
  lv_obj_scroll_to_x(temp_chart, LV_COORD_MAX, LV_ANIM_OFF);
}

void MainPanel::create_fans(json &fans) {
  fan_panel.create_fans(fans);
}

void MainPanel::create_leds(json &leds) {
  led_panel.init(leds);
}

void MainPanel::enable_spoolman() {
  spoolman_panel.init();
  setting_panel.enable_spoolman();
  extruder_panel.enable_spoolman();
  print_panel.enable_spoolman();
}

#ifdef SIMULATOR
#include "config.h"

void MainPanel::sim_setup_mock_data() {
  {
    json hook;
    hook["params"][0]["webhooks"]["state"] = getenv("GUPPY_SIM_KLIPPY") ? getenv("GUPPY_SIM_KLIPPY") : "ready";
    State::get_instance()->set_data("printer_state", hook, "/params/0");
  }
  Config *conf = Config::get_instance();
  json &user_sensors = conf->get_json(conf->df() + "monitored_sensors");
  if (user_sensors.is_null()) {
    spdlog::warn("sim_setup_mock_data: no monitored_sensors in config");
    return;
  }

  /* Build a display_sensors json keyed by id, matching State::get_display_sensors
   * shape - but bypass the Moonraker-dependent extruder/heater/sensor lookups. */
  json display_sensors;
  for (auto &s : user_sensors) {
    std::string id = s["id"].template get<std::string>();
    display_sensors[id] = s;
  }
  create_sensors(display_sensors);

  /* Set initial displayed values. */
  for (auto &kv : sensors) {
    const std::string &key = kv.first;
    auto &s = kv.second;
    if (key.find("extruder") != std::string::npos) {
      s->update_value(25); s->update_target(0);
    } else if (key.find("heater_bed") != std::string::npos) {
      s->update_value(24); s->update_target(0);
    } else {
      s->update_value(31);
      mcu_seen = getenv("GUPPY_SIM_NO_MCU") == NULL;
    }
  }

  /* Pre-populate the chart with ~200 historical points so the graph
   * looks alive immediately rather than starting empty. */
  for (int i = 0; i < 200; i++) {
    for (auto &kv : sensors) {
      const std::string &key = kv.first;
      auto &s = kv.second;
      int v;
      if (key.find("extruder") != std::string::npos) {
        v = 25 + (i % 2);
      } else if (key.find("heater_bed") != std::string::npos) {
        v = 24 + (i % 2);
      } else {
        v = 30 + (i % 2);
      }
      s->update_series(v);
    }
  }

  /* Seed fans so the Fans screen shows an editable slider (output_pin fan0)
   * plus read-only rows: a binary heater_fan (On/Off) and a PWM output_pin
   * (percentage). */
  {
    json objs;
    objs["result"]["objects"] = json::array({
      "output_pin fan0", "output_pin MainBoardFan", "heater_fan nozzle_fan"});
    State::get_instance()->set_data("printer_objs", objs, "/result");

    json ps;
    ps["params"][0]["output_pin fan0"]["value"] = 0.5;
    ps["params"][0]["output_pin MainBoardFan"]["value"] = 0.4;
    ps["params"][0]["heater_fan nozzle_fan"]["speed"] = 1.0;
    auto &set = ps["params"][0]["configfile"]["settings"];
    set["output_pin fan0"]["pwm"] = true;
    // MainBoardFan has no pwm key on KE (digital-only pin) -> shows On/Off
    State::get_instance()->set_data("printer_state", ps, "/params/0");

    json editable;
    editable["output_pin fan0"] = {{"id", "output_pin fan0"}, {"display_name", "Part Cooling Fan"}};
    create_fans(editable);

    json lobj;
    lobj["result"]["objects"] = json::array({"output_pin fan0", "output_pin MainBoardFan",
      "heater_fan nozzle_fan", "output_pin luz_logo", "output_pin luz_cabezal", "output_pin enabled_relay",
      "neopixel hotend_rgb"});
    State::get_instance()->set_data("printer_objs", lobj, "/result");
    json lps;
    auto &lset = lps["params"][0]["configfile"]["settings"];
    lset["output_pin luz_logo"]["pwm"] = true;
    lset["neopixel hotend_rgb"]["color_order"] = json::array({"GRB"});
    lps["params"][0]["output_pin luz_logo"]["value"] = 0.6;
    lps["params"][0]["output_pin luz_cabezal"]["value"] = 1.0;
    lps["params"][0]["neopixel hotend_rgb"]["color_data"] = json::array({json::array({0.0, 0.16, 0.8, 0.0})});
    State::get_instance()->set_data("printer_state", lps, "/params/0");
    json leds = State::get_instance()->get_display_leds();
    create_leds(leds);
    json nm;
    nm["result"]["hostname"] = "btt-cb1";
    State::get_instance()->set_data("printer_info", nm, "/result");
  }

  /* Seed a handful of gcode_macros into printer_state so the Macros panel
   * has realistic data to render in the sim: a mix of param/no-param macros,
   * a couple of `_`-private ones (which parse_macros filters out), and enough
   * entries to require scrolling. One is pre-favorited via the guppyscreen DB
   * namespace so the Favorites view isn't empty. */
  {
    auto mock_macro = [](const std::string &gcode) {
      json m;
      m["gcode"] = gcode;
      return m;
    };

    json cfg;
    cfg["gcode_macro LOAD_FILAMENT"] =
      mock_macro("{% set t = params.TEMP|default(220) %}\nM109 S{t}\nG1 E50 F300");
    cfg["gcode_macro UNLOAD_FILAMENT"] =
      mock_macro("{% set t = params.TEMP|default(220) %}\nM109 S{t}\nG1 E-50 F300");
    cfg["gcode_macro HEAT_SOAK"] =
      mock_macro("{% set t = params.TEMP|default(60) %}{% set d = params.DURATION|default(10) %}\nM140 S{t}");
    cfg["gcode_macro START_PRINT"] =
      mock_macro("{% set bed = params.BED|default(60) %}{% set hot = params.EXTRUDER|default(200) %}\nM140 S{bed}");
    cfg["gcode_macro END_PRINT"]    = mock_macro("M104 S0\nM140 S0\nG28 X Y");
    cfg["gcode_macro PURGE"]        = mock_macro("G1 E20 F200");
    cfg["gcode_macro CLEAN_NOZZLE"] = mock_macro("G28\nG1 X10 Y10 F3000");
    cfg["gcode_macro PARK"]         = mock_macro("G1 X0 Y0 F6000");
    cfg["gcode_macro BEEP"]         = mock_macro("M300 S1000 P200");
    cfg["gcode_macro LED_ON"]       = mock_macro("SET_PIN PIN=caselight VALUE=1");
    cfg["gcode_macro LED_OFF"]      = mock_macro("SET_PIN PIN=caselight VALUE=0");
    cfg["gcode_macro PROBE_CALIBRATE"] =
      mock_macro("{% set sp = params.SPEED|default(5) %}\nPROBE_CALIBRATE");
    cfg["gcode_macro CALIBRATE_PRESSURE_ADVANCE_LONG_NAME_TEST"] =
      mock_macro("TUNING_TOWER COMMAND=SET_PRESSURE_ADVANCE");
    cfg["gcode_macro _PRIVATE_HELPER"] = mock_macro("G4 P100");
    cfg["gcode_macro _CG28"]           = mock_macro("G28");

    json ps;
    ps["params"][0]["configfile"]["config"] = cfg;
    State::get_instance()->set_data("printer_state", ps, "/params/0");

    json fav;
    fav["params"][0]["macros"]["settings"]["START_PRINT"]["favorite"] = true;
    State::get_instance()->set_data("guppysettings", fav, "/params/0");

    macros_panel.populate();
  }

  /* Seed gcode_move so the FineTune / Z-Offset panels and the print-status
   * Z-offset cell render a live value in the sim (no Moonraker to provide it). */
  {
    json gm;
    auto &o = gm["params"][0]["gcode_move"];
    o["homing_origin"] = json::array({0.0, 0.0, -0.040});
    o["speed_factor"] = 1.0;
    o["extrude_factor"] = 1.0;
    State::get_instance()->set_data("printer_state", gm, "/params/0");
  }

  /* Seed the console: recent history, favorites, a gcode.help list spanning the
   * quick-filter chip groups, and some output lines. */
  {
    json hist;
    hist["params"][0]["commandHistory"] = json::array({
      "SAVE_CONFIG", "SET_PRESSURE_ADVANCE ADVANCE=0.04", "QUERY_PROBE",
      "M117 hello", "BED_MESH_CALIBRATE", "G28"});
    State::get_instance()->set_data("console", hist, "/params/0");

    json cfav;
    cfav["params"][0]["console"]["favorites"] = json::array({"G28", "BED_MESH_CALIBRATE"});
    State::get_instance()->set_data("guppysettings", cfav, "/params/0");

    static const char *CMDS[] = {
      "G28","G29","M204","M205","M106","M107","M117","M600",
      "SET_VELOCITY_LIMIT","FORCE_MOVE","SET_KINEMATIC_POSITION","SET_GCODE_OFFSET",
      "SET_HEATER_TEMPERATURE","TEMPERATURE_WAIT","PID_CALIBRATE",
      "BED_MESH_CALIBRATE","BED_MESH_CLEAR","BED_MESH_MAP","BED_MESH_PROFILE","BED_MESH_OFFSET",
      "PROBE","PROBE_ACCURACY","PROBE_CALIBRATE","QUERY_PROBE","Z_OFFSET_APPLY_PROBE",
      "INPUTSHAPER","TEST_RESONANCES","ACCELEROMETER_QUERY","SET_PRESSURE_ADVANCE","SHAPER_CALIBRATE",
      "SET_TMC_CURRENT","DUMP_TMC","INIT_TMC","SET_TMC_FIELD",
      "SET_PIN","SET_FILAMENT_SENSOR","SET_DISPLAY_TEXT","SET_IDLE_TIMEOUT",
      "QUERY_ENDSTOPS","QUERY_ADC","QUERY_FILAMENT_SENSOR",
      "CAM_BRIGHTNESS","CAM_CONTRAST","CAM_HUE","CAM_SATURATION",
      "SAVE_CONFIG","SAVE_GCODE_STATE","SAVE_VARIABLE",
      "RESPOND","STATUS","EXCLUDE_OBJECT","RESTART","FIRMWARE_RESTART",
      "_HOME_Z","_CG28", NULL};
    json help;
    for (int i = 0; CMDS[i] != NULL; i++) {
      help["result"][CMDS[i]] = "mock help";
    }
    console_panel.handle_macros(help);
    json resp;
    resp["params"] = json::array({"Klipper state: Ready", "// probe: open", "> G28 #x", "!! Error: Move out of range", "Warning: bed temp low", "ok #1 fine"});
    console_panel.handle_macro_response(resp);
  }

  /* Drive the print status panel when requested by env var for visual QA. */
  if (getenv("GUPPY_SIM_PRINT_STATUS")) {
    json sim_fans = {{"fan", 1}};
    json fan_state = {{"params", {{{"fan", {{"speed", 0.8}}}}}}};
    State::get_instance()->consume(fan_state);
    print_status_panel.init(sim_fans);
    print_status_panel.sim_setup_mock_data();
  }
  {
    json ej;
    ej["params"][0]["extruder"]["temperature"] = 25;
    ej["params"][0]["extruder"]["target"] = 0;
    extruder_panel.consume(ej);
  }

  /* Then bring the extruder panel up in its busy state so #48's spinner is
   * visible at startup. Foregrounded *after* the print status panel so the
   * extruder is what we see; press Back from there to inspect each panel. */
  // extruder_panel.sim_show_busy();

  /* Enable the Spoolman entry points and populate the panel with fake spools
   * so the Spoolman UI is testable without a live Moonraker + Spoolman backend.
   * Foregrounded last so it covers the others - press Back to step back through
   * the stack (spoolman → extruder → home). */
  setting_panel.enable_spoolman();
  extruder_panel.enable_spoolman();
  print_panel.enable_spoolman();
  spoolman_panel.sim_setup_mock_data();
  print_status_panel.update_spool_btn();
  if (getenv("GUPPY_SIM_NO_MMU") == NULL) mmu_panel.sim_setup_mock_data();
  if (getenv("GUPPY_SIM_NO_MMU") == NULL) show_mmu();
  // spoolman_panel.foreground();

  /* Top-most: the System settings panel, so the new brightness slider is the
   * first thing visible in the sim. Press Back to step back through the stack:
   * sysinfo → spoolman → extruder → home. */
  // setting_panel.get_sysinfo_panel().foreground();

  /* Faster timer (300ms) gives a denser live chart since SIMULATOR mode
   * bypasses the 1s throttle in SensorContainer::update_series. */
  lv_timer_t *t = lv_timer_create([](lv_timer_t *timer) {
    auto *self = static_cast<MainPanel *>(timer->user_data);
    static int n = 0;
    n++;
    for (auto &kv : self->sensors) {
      const std::string &key = kv.first;
      auto &s = kv.second;
      int v;
      if (key.find("extruder") != std::string::npos) {
        v = 25 + (n % 2);
      } else if (key.find("heater_bed") != std::string::npos) {
        v = 24 + (n % 2);
      } else {
        v = 31 + (n % 2);
        if (self->mcu_temp_lbl && self->mcu_seen) lv_label_set_text_fmt(self->mcu_temp_lbl, "MCU %d°C", v);
      }
      s->update_value(v);
      s->update_series(v);
    }
  }, 300, this);
  (void)t;
}
#endif
