#ifndef __HOTENDS_H__
#define __HOTENDS_H__

#include "websocket_client.h"

#include <functional>
#include <mutex>
#include <string>

/* Hotends intercambiables (Kalico): cada uno es un perfil PID del extrusor,
 * [pid_profile extruder NOMBRE]; "default" es el de [extruder]. Klipper normal no
 * tiene perfiles: supported() es false y no sale nada. Todo con lv_lock cogido. */
namespace Hotends {
  void setup(KWebSocketClient &ws, std::mutex &lock, std::function<void()> on_change);
  void init();             // Klipper listo: vuelve a poner el elegido, que Kalico arranca con default
  void consume(json &j);   // notify_status_update
  bool supported();
  std::string current();
  std::string label(const std::string &profile);
  void open();             // la lista, con Add hotend y el lapiz del nombre
}

#endif // __HOTENDS_H__
