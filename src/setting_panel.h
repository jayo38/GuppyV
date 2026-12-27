#ifndef __SETTING_PANEL_H__
#define __SETTING_PANEL_H__

#include "platform.h"

#ifndef OS_ANDROID
#include "wifi_panel.h"
#endif

#include "sysinfo_panel.h"
#include "spoolman_panel.h"
#include "printer_select_panel.h"
#include "button_container.h"
#include "websocket_client.h"
#include <functional>
#include "lvgl/lvgl.h"

#include <mutex>

class SettingPanel {
 public:
  SettingPanel(KWebSocketClient &c, std::mutex &l, lv_obj_t *parent, SpoolmanPanel &sm);
  ~SettingPanel();

  lv_obj_t *get_container();
  void enable_spoolman();
  void on_console(std::function<void()> cb) { console_cb = cb; }
  // hay un aviso de Klipper en pantalla: el de actualizar espera
  void on_prompt_check(std::function<bool()> cb) { prompt_cb = cb; }
  SysInfoPanel &get_sysinfo_panel() { return sysinfo_panel; }

  void handle_callback(lv_event_t *event);

  static void _handle_callback(lv_event_t *event) {
    SettingPanel *panel = (SettingPanel*)event->user_data;
    panel->handle_callback(event);
  };

 private:
  KWebSocketClient &ws;
  lv_obj_t *cont;
  lv_obj_t *net_pill = NULL;  // vertical: Online / Offline (conexion con Moonraker)
  lv_obj_t *net_dot  = NULL;
  lv_obj_t *net_lbl  = NULL;
  lv_obj_t *printer_lbl = NULL;
  std::string shown_name;
  int net_shown = -1;
  void update_online();

#ifndef OS_ANDROID
  WifiPanel wifi_panel;
#endif

  SysInfoPanel sysinfo_panel;
  SpoolmanPanel &spoolman_panel;
  PrinterSelectPanel printer_select_panel;
  ButtonContainer wifi_btn;
  ButtonContainer restart_klipper_btn;
  ButtonContainer restart_firmware_btn;
  ButtonContainer sysinfo_btn;
  ButtonContainer spoolman_btn;
  ButtonContainer guppy_restart_btn;
  ButtonContainer guppy_update_btn;
  ButtonContainer printer_select_btn;
  ButtonContainer console_btn;   // solo en vertical: en horizontal tiene su pestana
  std::function<void()> console_cb;

  void start_update();

  // Al arrancar se mira una vez en GitHub si hay version nueva y se pregunta
  void check_update();
  void ask_update(const std::string &tag);
  std::function<bool()> prompt_cb;
  lv_timer_t *check_timer = NULL;
  int check_tries = 0;
  uint32_t check_last = 0;
  lv_obj_t *update_box = NULL;
  
};

#endif // __SETTING_PANEL_H__

