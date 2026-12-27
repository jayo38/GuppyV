#ifndef __MMU_PANEL_H__
#define __MMU_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "notify_consumer.h"
#include "button_container.h"
#include "extruder_panel.h"
#include "mmu_settings_panel.h"

#include <mutex>
#include <vector>
#include <string>
#include <functional>

// Dialogo con botones; cb recibe el indice del boton pulsado.
void mmu_ask(const std::string &msg, const char **btns, std::function<void(uint16_t)> cb);

/* Happy Hare (MMU) panel: gate status, select gate/bypass, load/unload,
 * eject, home, recover. Shown instead of "Extrude" on home when an [mmu]
 * object exists. */
class MmuPanel : public NotifyConsumer {
 public:
  MmuPanel(KWebSocketClient &ws, std::mutex &lock, ExtruderPanel &extruder_panel);
  ~MmuPanel();

  void consume(json &j);
  void init(json &mmu);
  void foreground();
  // Cooldown con el MMU ocupado: ofrece parada de emergencia. true si lo gestiona.
  bool cooldown_guard();
  bool present() { return is_present; }
  // Load / Unload de Extrude: con una bobina del MMU los hace el MMU. false = bypass o sin MMU
  bool filament(bool load);

  void handle_action(lv_event_t *e);
  void handle_gate(lv_event_t *e);
  void open_editor(int gate);
  void close_editor();
  void save_editor();

  static void _handle_action(lv_event_t *e) {
    ((MmuPanel*)e->user_data)->handle_action(e);
  }
  static void _handle_gate(lv_event_t *e) {
    ((MmuPanel*)e->user_data)->handle_gate(e);
  }

#ifdef SIMULATOR
  void sim_setup_mock_data();
#endif

 private:
  void build_gates();
  void refresh_sensors();
  void editor_mark_color();
  void load_spools();
  void fill_spools(json &r);
  void spool_picked();
  void refresh();
  bool locked();

  KWebSocketClient &ws;
  ExtruderPanel &extruder_panel;
  bool is_present = false;
  json mmu;

  lv_obj_t *cont;
  lv_obj_t *title;
  lv_obj_t *status1;
  lv_obj_t *status2;
  lv_obj_t *gates_cont;
  lv_obj_t *bypass_card;
  lv_obj_t *bypass_label;
  lv_obj_t *btn_grid;
  lv_obj_t *sensors_cont;
  std::string sensors_keys;

  // filament position strip (spool > gate > bowden > extruder > nozzle)
  lv_obj_t *strip;
  lv_obj_t *strip_chip[5];
  lv_obj_t *edit_hint;
  // pause / error card
  lv_obj_t *pause_card;
  lv_obj_t *pause_reason;
  lv_obj_t *pause_hint;
  void build_strip_and_pause();
  void refresh_strip(int fpos);
  void refresh_pause(bool enabled);

  // long-press gate editor (material / color / status / spoolman id)
  int ed_gate = -1;
  std::string ed_color;
  lv_obj_t *ed = NULL;
  lv_obj_t *ed_mat = NULL;
  lv_obj_t *ed_spool_dd = NULL;   // Spoolman spool dropdown
  std::vector<json> ed_spools;    // options 1..n of the dropdown
  int ed_spool_orig = -1;         // spool id when the editor opened
  int ed_gen = 0;                 // bumps on close: stale replies do nothing
  bool ed_spools_ok = false;      // the spool list arrived
  lv_obj_t *ed_status = NULL;
  lv_obj_t *ed_kb = NULL;
  lv_obj_t *ed_swatches = NULL;

  struct Gate {
    lv_obj_t *card;
    lv_obj_t *tool;
    lv_obj_t *swatch;
    lv_obj_t *state;
    lv_obj_t *material;
    lv_obj_t *sensor;
  };
  std::vector<Gate> gates;

  ButtonContainer load_btn;
  ButtonContainer unload_btn;
  ButtonContainer eject_btn;
  ButtonContainer home_btn;
  ButtonContainer recover_btn;
  ButtonContainer extrude_btn;
  ButtonContainer back_btn;
  MmuSettingsPanel settings;
  lv_obj_t *gear_btn;
};

#endif // __MMU_PANEL_H__
