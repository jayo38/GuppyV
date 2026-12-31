#ifndef __MESH_PICK_H__
#define __MESH_PICK_H__

#include "websocket_client.h"

#include <functional>
#include <mutex>
#include <string>

/* Elegir la malla de la cama desde la pantalla de impresion. Cambiarla a media pieza
 * moveria la Z de golpe: se apunta y se carga al acabar, para la siguiente. */
namespace MeshPick {
  void setup(KWebSocketClient &ws, std::mutex &lock);
  bool any();                                   // hay mallas guardadas
  std::string active();                         // "" = ninguna cargada
  std::string next();                           // elegida para la siguiente; "" = la misma
  void open(std::function<void()> changed);     // la lista; con lv_lock
  void apply_next();                            // ya no se imprime: carga la elegida; con lv_lock
  std::string clean(const std::string &name);   // nombre que Klipper puede guardar
}

#endif // __MESH_PICK_H__
