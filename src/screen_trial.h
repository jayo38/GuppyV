#ifndef __SCREEN_TRIAL_H__
#define __SCREEN_TRIAL_H__

#include "lvgl/lvgl.h"

/* Prueba de GuppyV en una impresora que ya tenia otra pantalla (KlipperScreen,
 * HelixScreen...). El instalador la apaga y guarda en guppyconfig.json
 *   "screen_trial": {"name": "KlipperScreen", "removable": true}
 * Mientras exista, Home ensena un boton para quedarse con GuppyV o volver. */
namespace ScreenTrial {
  bool pending();
  void create_chip(lv_obj_t *parent);   // no hace nada si no hay prueba
}

#endif
