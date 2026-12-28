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
  bool mmu = false;    // de una bobina del MMU: ya sale en su panel
  bool missing() const { return enabled && !detected && !cutter; }
};

namespace FilamentSensors {

const std::vector<FilamentSensor> &all();
void load();                  // lista completa, al conectar
// Aplica un notify_status_update. runout: alguno encendido acaba de quedarse sin filamento
// pauses: ese sensor ya para el solo la impresion (pause_on_runout o su runout_gcode)
bool apply(json &status, bool &runout, bool &pauses);
const FilamentSensor *first_missing();
int watched();                // cuantos dicen si hay filamento
void on_change(std::function<void()> cb);   // se pueden apuntar varios

/* Pause on runout, sin reiniciar Klipper. Klipper no deja cambiar pause_on_runout en marcha:
 *   sensor que no pausa solo: pausa GuppyV, si el ajuste esta puesto (se guarda)
 *   sensor que pausa solo:    se enciende o apaga el sensor; sigue diciendo si hay filamento */
bool can_pause();             // hay algun sensor que valga y no los lleva un MMU
bool pause_on();
bool pause_wanted();          // el ajuste guardado: le toca pausar a GuppyV
void set_pause(KWebSocketClient &ws, bool on, std::function<void()> undo);   // undo: al final no se cambia
bool filament_ok();           // todos ven filamento, aunque esten apagados

}  // namespace FilamentSensors

/* Fila de Extrude: una tarjeta por sensor. Caben dos; con mas, la siguiente asoma y se
 * desliza de lado. Al tocarla salen todos, con su interruptor y un ojo (verlo o no aqui).
 * Uno escondido que se queda sin filamento sale el primero hasta que se arregla. */
class FilamentSensorRow {
 public:
  FilamentSensorRow(KWebSocketClient &ws, std::mutex &l, lv_obj_t *parent, std::function<void(bool)> layout);
  lv_obj_t *get_container() { return row; }

 private:
  struct Line { lv_obj_t *state; lv_obj_t *sw; lv_obj_t *eye; std::string key; };
  struct Chip { lv_obj_t *card; lv_obj_t *dot; lv_obj_t *text; };
  static bool chosen(const FilamentSensor &s);   // con el ojo abierto
  void build_chips(size_t n);
  void refresh();
  void open();
  void close();
  void toggled(lv_obj_t *sw);
  void eye_toggled(lv_obj_t *eye);

  KWebSocketClient &ws;
  std::mutex &lv_lock;
  std::function<void(bool)> layout;   // la pantalla hace o quita el hueco
  lv_obj_t *row;
  std::vector<Chip> chips;
  std::string chip_keys;
  lv_obj_t *overlay = NULL;
  std::vector<Line> lines;
  lv_obj_t *pause_sw = NULL;
  bool shown = false;
};

#endif // __FILAMENT_SENSORS_H__
