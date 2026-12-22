#ifndef __FB_WINDOW_H__
#define __FB_WINDOW_H__

/* Modo ventana: GuppyV se dibuja a un tamano fijo (p. ej. 272x480) centrado en
 * una pantalla mas grande, con marco negro. Se activa en guppyconfig.json con
 * "window_width" y "window_height"; sin esas claves nada de esto se usa.
 * Opcionales: "fb_device" y "touch_device" (por defecto se detectan). */

#include "lvgl/lvgl.h"
#include <string>

namespace FbWindow {
  /* true si la configuracion pide ventana */
  bool wanted();
  /* Abre pantalla y tactil y pinta el marco. w/h = tamano fisico de la ventana
   * (ya girado); con 0 usa toda la pantalla. Devuelve false, con el motivo en el log, si no puede. */
  bool init(int &w, int &h);
  void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *px);
  void read_touch(lv_indev_drv_t *drv, lv_indev_data_t *data);
  /* Descarta los toques que empiezan en el marco negro (tras calibrar) */
  void confine(lv_indev_data_t *data);
  /* Tactil en uso; /dev/input/event0 fuera del modo ventana */
  const std::string &touch_device();
}

#endif
