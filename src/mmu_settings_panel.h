#ifndef __MMU_SETTINGS_PANEL_H__
#define __MMU_SETTINGS_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "button_container.h"

#include <memory>
#include <vector>

/* MMU Settings screen (gear on the MMU panel): tool->gate map, endless spool,
 * Preload/Check of the selected gate, Check all gates, State controls.
 * MmuPanel feeds it the live "mmu" object through update(). */
class MmuSettingsPanel {
 public:
  MmuSettingsPanel(KWebSocketClient &ws);
  ~MmuSettingsPanel();

  void foreground();
  void update(const json &mmu);
  void on_event(lv_event_t *e);

 private:
  void rebuild_tools();
  void refresh_tools();
  void set_state(lv_obj_t *obj, bool disabled);

  KWebSocketClient &ws;
  json mmu;
  lv_obj_t *cont;
  lv_obj_t *list;
  lv_obj_t *tools_box = NULL;
  std::vector<lv_obj_t *> tool_vals;
  int tools_shown = -1;
  lv_obj_t *endless_sw = NULL;
  lv_obj_t *enable_sw = NULL;
  lv_obj_t *gate_lbl = NULL;
  lv_obj_t *btn_preload = NULL;
  lv_obj_t *btn_check = NULL;
  std::unique_ptr<ButtonContainer> back_btn;
};

#endif
