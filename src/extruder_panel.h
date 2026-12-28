#ifndef __EXTRUDER_PANEL_H__
#define __EXTRUDER_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include "spoolman_panel.h"
#include "selector.h"
#include "button_container.h"
#include "sensor_container.h"
#include "filament_sensors.h"
#include "numpad.h"
#include "lvgl/lvgl.h"

#include <map>
#include <string>
#include <vector>

class ExtruderPanel : public NotifyConsumer {
 public:
  ExtruderPanel(KWebSocketClient &ws, std::mutex &l, Numpad &np, SpoolmanPanel &sm);
  ~ExtruderPanel();

  void foreground();
  void enable_spoolman();
  void set_cooldown_guard(std::function<bool()> cb) { cooldown_guard_cb = cb; }
  void set_mmu_filament(std::function<bool(bool)> cb) { mmu_filament_cb = cb; }
  void consume(json &j);
  void handle_callback(lv_event_t *e);

  static void _handle_callback(lv_event_t *event) {
    ExtruderPanel *panel = (ExtruderPanel*)event->user_data;
    panel->handle_callback(event);
  };

  // Ajustes de Load (engranaje). Los mm valen tambien para el Load del aviso sin filamento
  static int load_mm();
  static int load_temp();                // 0: pregunta el filamento cada vez

  void handle_filament_btns(lv_event_t *event);
  static void _handle_filament_btns(lv_event_t *event) {
    ExtruderPanel *panel = (ExtruderPanel*)event->user_data;
    panel->handle_filament_btns(event);
  };

 private:
  KWebSocketClient &ws;
  lv_obj_t *panel_cont;
  SpoolmanPanel &spoolman_panel;
  SensorContainer extruder_temp;
  Selector temp_selector;
  Selector length_selector;
  Selector speed_selector;
  lv_obj_t *rightside_btns_cont;
  lv_obj_t *leftside_btns_cont;
  ButtonContainer load_btn;
  ButtonContainer unload_btn;
  ButtonContainer cooldown_btn;
  ButtonContainer spoolman_btn;
  ButtonContainer extrude_btn;
  ButtonContainer retract_btn;
  ButtonContainer back_btn;
  FilamentSensorRow sensor_row;
  lv_obj_t *right_col = NULL;        // horizontal: temperatura, sensor y botones
  void layout_sensor_row(bool on);   // hueco para los sensores, si los hay
  std::string cooldown_macro;
  std::function<bool()> cooldown_guard_cb;
  std::function<bool(bool)> mmu_filament_cb;   // true: Load / Unload lo hace el MMU

  // Kalico: "Hotend" y el desplegable con el montado (hotends.h), en la tarjeta de temperatura
  lv_obj_t *hotend_btn = NULL;
  lv_obj_t *hotend_name = NULL;
  void layout_hotend();

  // Load / Unload: elegir filamento (bobina de Spoolman o material), que da la temperatura
  bool spoolman_enabled = false;
  bool fil_load = true;                  // Load o Unload
  lv_obj_t *fil_cont = NULL;
  std::map<lv_obj_t *, int> fil_temps;   // boton -> temperatura; 0 = Spoolman, -1 = cerrar
  void show_filament_dialog(bool load);
  void close_filament_dialog();

  lv_obj_t *load_gear = NULL;
  lv_obj_t *cfg_cont = NULL;
  lv_obj_t *cfg_mm = NULL;
  void show_load_settings();
  void close_load_settings();

  // Live extruder telemetry, updated from consume().
  int current_temp = 0;
  int current_target = 0;

  // Temperatura de Load / Unload. heat_want = 0: nada en marcha o la han cambiado desde fuera
  bool pending = false;     // esperando a llegar a heat_want
  int heat_want = 0;
  int heat_back = 0;        // la de antes, a la que se vuelve
  bool heat_seen = false;   // Klipper ya ha confirmado heat_want

  // Extrude / Retract: no bloquean nada, cada toque manda otro movimiento
  int moves = 0;                 // mandados y sin acabar
  bool cooling = false;          // apagado y aun caliente (solo se avisa en horizontal)
  uint32_t last_move = 0;
  const char *move_text = "Extruding";
  std::string cold_gcode;        // el que espera el si en frio
  void send_move(const std::string &gcode, bool cold);

  // Human-readable name of the action currently heating or running (matches the
  // button the user pressed: "Extrude", "Load", ...). Drives the busy caption.
  std::string action_name;

  // True between sending an action gcode and receiving its JSON-RPC response
  // (Moonraker only replies when the script has finished executing).
  bool action_in_flight = false;

  // Load / Unload a trozos: Stop y Back lo paran entre uno y otro
  bool load_active = false;
  bool load_stop = false;
  struct Feed { int mm, f; };            // mm, mm/min
  std::vector<Feed> feed_steps;
  int feed_total = 0;
  size_t feed_step = 0;
  int fed_mm = 0;

  // One timer at a time, used for whichever wait we're currently in:
  //   pending                   -> heat timeout (clears pending if temp stalls)
  //   action_in_flight          -> response timeout (fallback unlock if ws dies)
  lv_timer_t *safety_timer = NULL;

  // Floating spinner shown over the panel while we're heating or executing a
  // gcode script, so the user sees something is still happening (#48).
  lv_obj_t *busy_card = NULL;
  lv_obj_t *busy_spinner = NULL;

  // Caption under the spinner describing the current phase ("Heating 25->220C,
  // Extrude when ready" / "Extrude in progress..."), so a heat-then-fire action
  // never looks like nothing happened.
  lv_obj_t *busy_label = NULL;

  void send_action(const std::string &gcode);
  void on_action_response();
  void mark_target();
  void sync_temps();
  void start_filament(bool load, int temp);
  void end_heat();          // vuelve a la temperatura de antes
  void clear_pending();
  void begin_feed();
  void send_feed_chunk();
  void finish_feed();
  void move_extruder(bool retract);
  void cold_extrude();
  void refresh_button_state();
  void update_busy_caption();
  void arm_safety_timer(uint32_t ms);
  void cancel_safety_timer();

#ifdef SIMULATOR
 public:
  // Foreground the panel with the busy spinner showing so the #48 spinner
  // change can be visually verified without driving the websocket.
  void sim_show_busy();
#endif
};

#endif // __EXTRUDER_PANEL_H__
