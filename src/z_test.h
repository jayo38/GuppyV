#ifndef __Z_TEST_H__
#define __Z_TEST_H__

#include "websocket_client.h"

#include <mutex>
#include <string>

/* Prueba de primera capa sin pasar por el laminador. Cinco cuadros, cada uno a una
 * altura, colocados como el 5 de un dado; al acabar se toca el que mejor ha quedado y se
 * puede repetir ese en una zona libre, ajustando la Z a mano mientras sale. El G-code se
 * genera aqui y se sube a Moonraker. Todo con lv_lock cogido. */
namespace ZTest {
  void setup(KWebSocketClient &ws, std::mutex &lock);
  void open();                                  // elegir material y boquilla
  enum Kind { NONE = 0, FIVE, SQUARE };
  Kind kind(const std::string &file);           // que prueba es ese archivo
  void close();                                 // empieza otra impresion
  void finished(Kind k);                        // ha terminado bien: preguntar
}

#endif // __Z_TEST_H__
