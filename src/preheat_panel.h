#ifndef __PREHEAT_PANEL_H__
#define __PREHEAT_PANEL_H__

/* Precalentar por material: una tarjeta por preset, boquilla y/o cama. Las
 * temperaturas se editan con el lapiz y se guardan en guppyconfig.json
 * ("preheat" de cada impresora). */

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "button_container.h"

#include <string>
#include <vector>

class PreheatPanel {
 public:
  explicit PreheatPanel(KWebSocketClient &ws);
  ~PreheatPanel();

  void foreground();
  /* Que hacer al pulsar Cooldown: lo mismo que el boton de Home */
  void set_cooldown_cb(std::function<void()> f) { cooldown_cb = f; }

 private:
  struct Preset {
    std::string name;
    int nozzle;
    int bed;
    lv_obj_t *card = NULL;
    lv_obj_t *info = NULL;
  };
  enum Target { BOTH = 0, NOZZLE, BED };

  KWebSocketClient &ws;
  lv_obj_t *cont;
  lv_obj_t *target_btns = NULL;
  lv_timer_t *refresh_timer = NULL;
  std::vector<Preset> presets;
  std::function<void()> cooldown_cb;
  ButtonContainer cooldown_btn;
  ButtonContainer back_btn;

  // editor
  lv_obj_t *editor = NULL;
  size_t edit_idx = 0;
  int edit_val[2] = {0, 0};
  lv_obj_t *edit_lbl[2] = {NULL, NULL};

  void load();
  void save();
  void refresh();
  void heat(const Preset &p);
  void open_editor(size_t idx);
  void step(int which, int delta);
  static int max_temp(const char *heater, int fallback);
  static void on_click(lv_event_t *e);
};

#endif // __PREHEAT_PANEL_H__
