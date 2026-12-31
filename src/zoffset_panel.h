#ifndef __ZOFFSET_PANEL_H__
#define __ZOFFSET_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include "selector.h"
#include "lvgl/lvgl.h"

#include <mutex>

// First-layer Z-offset / baby-stepping aid. A focused live control reachable
// from the Tune tab. Adjusts the live gcode offset (SET_GCODE_OFFSET Z_ADJUST ... MOVE=1),
// same as FineTune's Z column, but with a big readout, clear closer/farther
// direction, and fine first-layer steps.
//
// The adjustment is lost when Klipper restarts, so there is a separate Save
// button (see z_save.h). Only with the Creality Helper Script's Save Z-Offset
// macros is every change saved at once; then the button is hidden.
class ZOffsetPanel : public NotifyConsumer {
 public:
  ZOffsetPanel(KWebSocketClient &ws, std::mutex &lock);
  ~ZOffsetPanel();

  void foreground();
  void background() { lv_obj_move_background(panel_cont); }
  void refresh();              // con lv_lock
  void consume(json &j);
  void handle_callback(lv_event_t *e);
  static void _handle_callback(lv_event_t *e) {
    ((ZOffsetPanel *)e->user_data)->handle_callback(e);
  }

 private:
  void apply_step(bool raise); // raise = nozzle up / farther from bed

  KWebSocketClient &ws;
  lv_obj_t *panel_cont;
  lv_obj_t *value_label;       // big live readout
  lv_obj_t *up_btn;            // raise — farther from bed / less squish
  lv_obj_t *down_btn;          // lower — closer to bed / more squish
  lv_obj_t *reset_btn;
  lv_obj_t *hint;              // si esta guardado o no
  lv_obj_t *back_btn;
  lv_obj_t *save_btn;
  lv_obj_t *test_btn;          // prueba de los cinco cuadros (z_test.h)
  Selector step_selector;
};

#endif  // __ZOFFSET_PANEL_H__
