#ifndef __BUSY_PANEL_H__
#define __BUSY_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"

#include <mutex>
#include <set>
#include <string>

/* Ventana "Calibrando": sale sola cuando GuppyV manda una calibracion larga
 * (desde Bed Mesh, Macros o Console) y se cierra cuando Klipper contesta.
 * Los callbacks del websocket solo apuntan datos; la pantalla la toca
 * unicamente el temporizador de LVGL. */
class BusyPanel {
 public:
  explicit BusyPanel(KWebSocketClient &ws);

 private:
  static std::string title_for(const std::string &gcode);
  void on_script(uint64_t id, const std::string &gcode);
  void on_done(uint64_t id);
  void on_response(json &j);
  void tick();
  void open(const std::string &title);
  void close();

  KWebSocketClient &ws;

  std::mutex m;                // protege este bloque
  bool active = false;
  bool hidden = false;         // el usuario ha pulsado Hide
  uint64_t job = 0;
  uint32_t started = 0;
  std::string title, line, heater;
  std::set<std::string> points;

  lv_obj_t *overlay = NULL;    // solo desde el hilo de LVGL
  uint64_t shown_job = 0;
  lv_obj_t *step_lbl = NULL, *line_lbl = NULL, *time_lbl = NULL, *bar = NULL;
};

#endif // __BUSY_PANEL_H__
