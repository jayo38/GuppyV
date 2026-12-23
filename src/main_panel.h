#ifndef __MAIN_PANEL_H__
#define __MAIN_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include "sensor_container.h"
#include "button_container.h"
#include "prompt_panel.h"
#include "numpad.h"
#include "homing_panel.h"
#include "extruder_panel.h"
#include "fan_panel.h"
#include "led_panel.h"
#include "preheat_panel.h"
#include "mmu_panel.h"
#include "print_panel.h"
#include "macros_panel.h"
#include "console_panel.h"
#include "printertune_panel.h"
#include "setting_panel.h"
#include "print_status_panel.h"
#include "spoolman_panel.h"
#include "lvgl/lvgl.h"

#include <mutex>
#include <map>
#include <memory>

class MainPanel : public NotifyConsumer {
 public:
  MainPanel(KWebSocketClient &ws,
	    std::mutex &lv_lock,
	    SpoolmanPanel &sm);

  ~MainPanel();
  void consume(json &data);
  void init(json &data);
  void subscribe();
  PrinterTunePanel& get_tune_panel();
  void enable_spoolman();
  bool is_prompt_visible() const { return prompt_panel.is_visible(); }
  
  void create_panel();
  void create_sensors(json &temp_sensors);
  void create_fans(json &temp_fans);
  void create_leds(json &leds);
#ifdef SIMULATOR
  /* Populate sensors directly from config and start a periodic timer that
   * pushes mock temperature values, so the home panel is visible without
   * a live Moonraker connection. */
  void sim_setup_mock_data();
#endif
  void handle_homing_cb(lv_event_t *event);
  void handle_extrude_cb(lv_event_t *event);
  void handle_fanpanel_cb(lv_event_t *event);
  void handle_slot_cb(lv_event_t *event);
  void handle_print_cb(lv_event_t *event);
  void handle_cooldown_cb(lv_event_t *event);
  void cooldown();
  void layout_home();
  static void _handle_cooldown_cb(lv_event_t *event) {
    ((MainPanel*)event->user_data)->handle_cooldown_cb(event);
  };

  lv_obj_t *create_button(lv_obj_t *parent,
			  const void *btn_img,
			  const char* text,
			  lv_event_cb_t cb);

  lv_obj_t *create_heater_info(lv_obj_t *parent,
			       const void *heater_img,
			       const char* text,
			       lv_color_t color);
  
  static void _handle_homing_cb(lv_event_t *event) {
    MainPanel *panel = (MainPanel*)event->user_data;
    panel->handle_homing_cb(event);
  };

  static void _handle_extrude_cb(lv_event_t *event) {
    MainPanel *panel = (MainPanel*)event->user_data;
    panel->handle_extrude_cb(event);
  };

  static void _handle_fanpanel_cb(lv_event_t *event) {
    MainPanel *panel = (MainPanel*)event->user_data;
    panel->handle_fanpanel_cb(event);
  };

  static void _handle_slot_cb(lv_event_t *event) {
    MainPanel *panel = (MainPanel*)event->user_data;
    panel->handle_slot_cb(event);
  };

  static void _handle_preheat_cb(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED)
      ((MainPanel*)event->user_data)->preheat_panel.foreground();
  };

  static void _handle_print_cb(lv_event_t *event) {
    MainPanel *panel = (MainPanel*)event->user_data;
    panel->handle_print_cb(event);
  };

  void handle_tab_changed(lv_event_t *event);
  static void _handle_tab_changed(lv_event_t *event) {
    MainPanel *panel = (MainPanel*)event->user_data;
    panel->handle_tab_changed(event);
  };

  // re-tapping the already-active tab button (no value change) — used so the
  // Console tab always drops back to its terminal even when already selected
  void handle_tab_btn_clicked(lv_event_t *event);
  static void _handle_tab_btn_clicked(lv_event_t *event) {
    MainPanel *panel = (MainPanel*)event->user_data;
    panel->handle_tab_btn_clicked(event);
  };

  // jump to the console terminal (e.g. after running a macro from the Macros tab)
  void show_console();

  // Klipper parado: vuelve a Home y bloquea Macros, Tune y STOP; con lv_lock
  void set_emergency(bool on);
  lv_obj_t *get_home_tab() { return main_tab; }

 private:
  void create_main(lv_obj_t *parent);
  void show_mmu();
  bool mcu_seen = false;
  void update_tab_labels();
  lv_obj_t *tab_labels[5] = {NULL, NULL, NULL, NULL, NULL};
  lv_obj_t *tab_icons[5]  = {NULL, NULL, NULL, NULL, NULL};
  lv_obj_t *tab_bars[5]   = {NULL, NULL, NULL, NULL, NULL};
  lv_obj_t *stop_btn      = NULL;
  lv_obj_t *mcu_temp_lbl  = NULL;
  lv_obj_t *status_row    = NULL;
  lv_obj_t *status_dot    = NULL;
  lv_obj_t *status_lbl    = NULL;
  void update_status_row();
  KWebSocketClient &ws;
  HomingPanel homing_panel;
  FanPanel fan_panel;
  LedPanel led_panel;
  PreheatPanel preheat_panel;
  lv_obj_t *tabview;
  lv_obj_t *main_tab;
  lv_obj_t *macros_tab;
  MacrosPanel macros_panel;
  lv_obj_t *console_tab;
  ConsolePanel console_panel;
  lv_obj_t *printertune_tab;
  lv_obj_t *setting_tab;
  SettingPanel setting_panel;
  lv_obj_t *main_cont;
  PrintStatusPanel print_status_panel;
  PrintPanel print_panel;
  PrinterTunePanel printertune_panel;
  Numpad numpad;
  ExtruderPanel extruder_panel;
  MmuPanel mmu_panel;
  PromptPanel prompt_panel;
  SpoolmanPanel &spoolman_panel;
  
  lv_style_t style;

  lv_obj_t *temp_cont;
  lv_obj_t *temp_chart;

  std::map<std::string, std::shared_ptr<SensorContainer>> sensors;
  
  ButtonContainer homing_btn;
  ButtonContainer extrude_btn;
  ButtonContainer action_btn;
  ButtonContainer slot_btn;     // Preheat, o MMU si hay Happy Hare
  ButtonContainer print_btn;
  ButtonContainer cooldown_btn;
  ButtonContainer preheat_btn;  // junto a Cooldown cuando slot_btn es MMU
};
#endif // __MAIN_PANEL_H__
