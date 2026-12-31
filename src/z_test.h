#ifndef __Z_TEST_H__
#define __Z_TEST_H__

#include "websocket_client.h"

#include <mutex>
#include <string>

/* Prueba de primera capa sin pasar por el laminador. Un cuadrado grande en el que se ajusta
 * la Z a mano mientras sale; "Looks good" lo para y guarda. Como opcion, cinco cuadros, cada
 * uno a una altura, colocados como el 5 de un dado: al acabar se toca el que mejor ha
 * quedado y se puede repetir ese en una zona libre. El G-code se
 * genera aqui y se sube a Moonraker. Todo con lv_lock cogido. */
namespace ZTest {
  void setup(KWebSocketClient &ws, std::mutex &lock);
  void open();                                  // elegir material y boquilla
  enum Kind { NONE = 0, FIVE, SQUARE };
  Kind kind(const std::string &file);           // que prueba es ese archivo
  void close();                                 // empieza otra impresion
  void finished(Kind k);                        // ha terminado bien: preguntar
  bool adjusting();                             // el archivo en marcha es el cuadrado
  void accept();                                // "Looks good": para y guarda esta altura
  bool accepting();                             // parando
  bool save_accepted();                         // ya parada: guarda; false si no era eso
}

#endif // __Z_TEST_H__
