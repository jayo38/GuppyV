#ifndef __CALIB_TOOLS_H__
#define __CALIB_TOOLS_H__

#include "websocket_client.h"

#include <functional>
#include <string>

/* Herramientas que solo ocupan memoria mientras se ven: los tornillos de la cama
 * (screws_tilt_adjust), el PID/MPC de cada calentador y los asistentes por pasos
 * (Maintenance y E-Steps). */
namespace CalibTools {
  void open_screws(KWebSocketClient &ws);
  void open_pid(KWebSocketClient &ws);
  // Hotend nuevo (Kalico): pide la temperatura, calibra ese perfil y ofrece guardarlo.
  // on_save: justo antes de SAVE_CONFIG
  void calibrate_hotend(KWebSocketClient &ws, const std::string &profile, const std::string &label,
                        std::function<void()> on_save);
  bool running();
  void open_maintenance(KWebSocketClient &ws);   // cold pull y pegote en la boquilla
  void open_esteps(KWebSocketClient &ws);
  void setup(KWebSocketClient &ws);              // una vez, al crear las pantallas
  void restore_esteps();                         // Klipper listo: vuelve a poner lo calibrado
}

#endif // __CALIB_TOOLS_H__
