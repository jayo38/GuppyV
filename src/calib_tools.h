#ifndef __CALIB_TOOLS_H__
#define __CALIB_TOOLS_H__

#include "websocket_client.h"

/* Dos herramientas de Calibration que solo ocupan memoria mientras se ven:
 * los tornillos de la cama (screws_tilt_adjust) y el PID/MPC de cada calentador. */
namespace CalibTools {
  void open_screws(KWebSocketClient &ws);
  void open_pid(KWebSocketClient &ws);
}

#endif // __CALIB_TOOLS_H__
