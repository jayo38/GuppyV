#ifndef __DISPLAY_CONFIG_H__
#define __DISPLAY_CONFIG_H__

/* Resolucion y giro de la pantalla, con vuelta atras automatica.
 *
 * guppyconfig.json:
 *   window_width / window_height  tamano de la interfaz tal como se ve (ya
 *       girada); 0 y 0 = toda la pantalla; sin las claves = driver clasico.
 *   display_rotate                0..3 (x90 grados)
 *   display_trial                 cambio sin confirmar: guarda lo anterior
 *
 * Un cambio reinicia GuppyV y pregunta si se ve bien. Si nadie contesta, si se
 * cierra o si la pantalla no arranca asi, se vuelve a lo de antes. */

#include <string>
#include <vector>

namespace DisplayConfig {
  struct Size { int w, h; bool recommended; };

  /* Al arrancar, justo despues de leer la configuracion */
  void startup();
  /* Tamano fisico de la pantalla, sin girar. Lo pone hal_init */
  void set_screen(int w, int h);
  /* La pantalla no ha podido abrirse asi. true si habia un cambio a prueba y
   * se ha deshecho (hay que reiniciar) */
  bool failed();

  int rotation();
  /* Tamanos que caben con ese giro; el primero es el recomendado */
  std::vector<Size> sizes(int rotate);
  /* Indice en sizes(rotation()) del tamano en uso */
  int current_size();
  /* Guarda el cambio a prueba y reinicia */
  void apply(const Size &s, int rotate);
  /* Si hay un cambio a prueba, pregunta con cuenta atras */
  void confirm_if_trial();
}

#endif // __DISPLAY_CONFIG_H__
