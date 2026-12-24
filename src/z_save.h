#ifndef __Z_SAVE_H__
#define __Z_SAVE_H__

#include "websocket_client.h"

#include <string>

/* Ajuste de Z en vivo (SET_GCODE_OFFSET): se pierde al reiniciar Klipper salvo
 * que se guarde. Lo comparten Z-Offset, Fine Tune y el fin de impresion. */
namespace ZSave {

double current();                // ajuste puesto ahora, en mm
inline bool is_zero(double z) { return z > -0.0005 && z < 0.0005; }
bool auto_saved();               // las macros de Creality (Helper Script) lo guardan solas
std::string script();            // "" = esta impresora no tiene como guardarlo
void save(KWebSocketClient &ws); // reinicia Klipper

// Cambios hechos desde la pantalla. by_screen() es la suma de los ya aplicados:
// sirve para no confundirlos con los que haga la macro de inicio.
void adjust(KWebSocketClient &ws, bool raise, const std::string &step);
void reset(KWebSocketClient &ws);
double by_screen();

}  // namespace ZSave

#endif // __Z_SAVE_H__
