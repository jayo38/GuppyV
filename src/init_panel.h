#ifndef __INIT_PANEL_H__
#define __INIT_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "main_panel.h"
#include "bedmesh_panel.h"
#include "print_status_panel.h"
#include "filament_runout_panel.h"

#include <mutex>

class InitPanel {
 public:
  InitPanel(MainPanel &mp, BedMeshPanel &bmp, FilamentRunoutPanel &frp, std::mutex &l);
  ~InitPanel();

  void connected(KWebSocketClient &ws);
  void disconnected(KWebSocketClient &ws);
  void set_message(const char *message);
  void set_quiet(bool q);   // la pantalla de emergencia ya lo cuenta; con lv_lock
#ifdef SIMULATOR
  /* Hide the "Waiting for printer..." overlay in simulator mode. */
  void sim_hide();
#endif

 private:
  bool quiet = false;
  bool waiting = true;
  lv_obj_t *cont;
  lv_obj_t *label;
  MainPanel &main_panel;
  BedMeshPanel &bedmesh_panel;
  FilamentRunoutPanel &filament_runout_panel;
  std::mutex &lv_lock;
};

#endif // __INIT_PANEL_H__
