#ifndef __FILAMENT_SENSORS_H__
#define __FILAMENT_SENSORS_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"

#include <functional>
#include <string>
#include <vector>

/* Sensores de filamento de Klipper (filament_switch_sensor y filament_motion_sensor).
 * La lista la mantiene FilamentRunoutPanel; todo se usa con lv_lock cogido. */
struct FilamentSensor {
  std::string key;     // objeto de Klipper
  std::string name;    // para SET_FILAMENT_SENSOR
  std::string label;   // para la pantalla
  bool detected = true;
  bool enabled = true;
  bool cutter = false; // el del cortador no dice si hay filamento
  bool missing() const { return enabled && !detected && !cutter; }
};

namespace FilamentSensors {

const std::vector<FilamentSensor> &all();
void load();                  // lista completa, al conectar
// Aplica un notify_status_update. runout: alguno encendido acaba de quedarse sin filamento
// pauses: ese sensor lleva pause_on_runout, Klipper pausa solo
bool apply(json &status, bool &runout, bool &pauses);
const FilamentSensor *first_missing();
int watched();                // cuantos dicen si hay filamento
void on_change(std::function<void()> cb);

}  // namespace FilamentSensors

/* Fila de Extrude con el estado; al tocarla salen todos los sensores con su interruptor */
class FilamentSensorRow {
 public:
  FilamentSensorRow(KWebSocketClient &ws, std::mutex &l, lv_obj_t *parent, std::function<void(bool)> layout);
  lv_obj_t *get_container() { return row; }

 private:
  struct Line { lv_obj_t *state; lv_obj_t *sw; std::string key; };
  void refresh();
  void open();
  void close();
  void toggled(lv_obj_t *sw);

  KWebSocketClient &ws;
  std::mutex &lv_lock;
  std::function<void(bool)> layout;   // la pantalla hace o quita el hueco
  lv_obj_t *row;
  lv_obj_t *dot;
  lv_obj_t *text;
  lv_obj_t *overlay = NULL;
  std::vector<Line> lines;
  bool shown = false;
};

#endif // __FILAMENT_SENSORS_H__
