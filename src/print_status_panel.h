#ifndef __PRINT_STATUS_PANEL_H__
#define __PRINT_STATUS_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include "button_container.h"
#include "image_label.h"
#include "finetune_panel.h"
#include "zoffset_panel.h"
#include "exclude_object_panel.h"
#include "mini_print_status.h"
#include "spoolman_panel.h"
#include "lvgl/lvgl.h"

#include <mutex>
#include <ctime>
#include <functional>
#include <map>

class PrintStatusPanel : public NotifyConsumer {
 public:
  /* PrintStatusPanel(KWebSocketClient &ws, std::mutex &lock, json &j); */
  PrintStatusPanel(KWebSocketClient &ws, std::mutex &lock, lv_obj_t *mini_parent);
  ~PrintStatusPanel();

  void init(json &fans);
  void reset();
  void populate();
  void foreground();
  void background();

  void handle_metadata(const std::string &gcode_file, json &j);
  void handle_callback(lv_event_t *event);

  static void _handle_callback(lv_event_t *event) {
    PrintStatusPanel *panel = (PrintStatusPanel*)event->user_data;
    panel->handle_callback(event);
  };

  void consume(json &j);
  void show_completion(const std::string &state);  // print finished -> result + stats + Done
  void update_time_progress(uint32_t time_passed);
  void update_flow_rate(double filament_used);
  void update_layers(json &info);
  int max_layer(json &info);
  int current_layer(json &info);

  // Boton de la bobina: con Spoolman abre su lista; con MMU, lo que diga action
  void set_spoolman(SpoolmanPanel *sm) { spoolman = sm; }
  void update_spool_btn();
  void fit_btn_font();
  const lv_font_t *btn_font = NULL;
  void set_spool_action(std::function<void()> action);
  FineTunePanel &get_finetune_panel();
  ZOffsetPanel &get_zoffset_panel();
  // The floating print overlay container, so the home panel can position it
  // relative to its button cluster.
  lv_obj_t *get_mini_container() { return mini_print_status.get_container(); }
  // The tiny "Paused" chip, so the home panel can park it in a corner clear of
  // the Homing/Extrude buttons.
  lv_obj_t *get_mini_chip() { return mini_print_status.get_chip(); }

#ifdef SIMULATOR
  // Populate fake print state (filename, progress, elapsed) so the panel can be
  // visually verified without a Moonraker connection.
  void sim_setup_mock_data();
#endif

 private:
  KWebSocketClient &ws;
  FineTunePanel finetune_panel;
  ZOffsetPanel zoffset_panel;
  ExcludeObjectPanel exclude_object_panel;
  MiniPrintStatus mini_print_status;
  lv_obj_t *status_cont;
  lv_obj_t *buttons_cont;
  ButtonContainer finetune_btn;
  ButtonContainer objects_btn;
  ButtonContainer pause_btn;
  ButtonContainer resume_btn;
  lv_obj_t *printing_lbl = NULL;
  ButtonContainer cancel_btn;
  ButtonContainer emergency_btn;
  ButtonContainer back_btn;
  lv_obj_t *thumbnail_cont;
  lv_obj_t *filename_label;
  lv_obj_t *thumbnail;
  lv_obj_t *pbar_cont;
  lv_obj_t *progress_bar;
  lv_obj_t *progress_label;
  lv_obj_t *progress_arc = nullptr;  // anillo de progreso (solo vertical)
  lv_obj_t *detail_cont;

  // completion overlay (shown when a print finishes, instead of auto-dismissing)
  lv_obj_t *complete_cont;
  lv_obj_t *complete_title;
  lv_obj_t *complete_file;
  lv_obj_t *complete_stats;
  lv_obj_t *complete_done_btn;
  lv_obj_t *complete_again_btn;
  lv_obj_t *complete_z;          // la Z ha cambiado y no esta guardada
  lv_obj_t *complete_z_btn;
  std::string last_file;         // el ultimo impreso: Klipper puede olvidarlo al acabar

  ImageLabel extruder_temp;
  ImageLabel bed_temp;
  ImageLabel chamber_temp;
  ImageLabel print_speed;
  ImageLabel z_offset;
  ImageLabel flow_rate;
  ImageLabel layers;
  ImageLabel mesh;               // malla en uso; se toca para elegir la siguiente
  ImageLabel fan0;
  ImageLabel elapsed;
  /* ImageLabel fan1; */
  ImageLabel time_left;
  /* ImageLabel fan2; */

  /* json &metadata; */
  uint32_t estimated_time_s;

  // Latest virtual_sdcard/progress value (0.0 .. 1.0) and print_stats/filament_used
  // (mm). update_time_progress blends them with the slicer's estimate: the slicer
  // rules at the start, the real pace at the end (see remaining_secs).
  double current_progress = 0.0;
  double current_filament_used = 0.0;
  // Tracks the previous /printer_state/print_stats/state so we can dismiss the
  // panel only when we transition out of an active print (#94).
  std::string last_print_state;

  // flow rate
  std::time_t flow_ts;
  double last_filament_used;
  double filament_diameter;
  double flow;
  int extruder_target;
  int heater_bed_target;
  int chamber_target;
  json current_file;

  void open_adjust(lv_obj_t *metric);

  // Reanudar tras un corte de luz (PLR_REANUDAR): se abre ya, antes de que haya G-code
  bool resuming = false;

  // Fila de arriba: icono (verde: hay filamento) y Pause on runout
  void refresh_runout();
  void refresh_mesh();
  bool has_chamber = false;
  void refresh_resume();         // Resume enviado: calentando, sin poder repetirlo
  lv_obj_t *runout_chip = NULL;
  lv_obj_t *runout_icon = NULL;
  lv_obj_t *runout_sw = NULL;

  void on_plr(const std::string &line);
  void end_resuming(bool ok);

  // Z cambiada durante la impresion: al acabar se ofrece guardarla
  void track_z(json &j);
  void ask_save_z();
  void z_forget();
  void z_refresh();
  bool z_unsaved = false;
  bool z_track = false;        // hay una impresion en marcha
  bool z_fixed = false;        // la macro de inicio ya ha acabado: z_start es firme
  double z_start = 0.0;        // ajuste con el que empezo
  double z_screen0 = 0.0;      // ZSave::by_screen() al acabar la anterior
  double z_left = 0.0;         // ajuste que quedo puesto al acabar la anterior...
  double z_left0 = 0.0;        // ...y con cual habia empezado: sigue sin guardar
  bool z_resumed = false;      // la que empieza viene de un corte de luz
  double z_file_pos = -1.0;    // posicion en el archivo al salir el primer filamento
  SpoolmanPanel *spoolman = NULL;
  std::function<void()> spool_action;
  lv_obj_t *spool_btn = NULL;
  uint32_t spool_rgb = 0;

  std::map<std::string, int> fan_speeds;
};

#endif // __PRINT_STATUS_PANEL_H__
