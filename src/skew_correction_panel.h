#ifndef __SKEW_CORRECTION_PANEL_H__
#define __SKEW_CORRECTION_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"

/* Skew: corrige las piezas cuadradas que salen como un rombo. Se imprime un cuadrado
 * sin correccion, se miden las dos diagonales y un lado, y se guarda como perfil.
 * Klipper no carga ninguno al arrancar: lo hace restore() si esta encendida. */
class SkewCorrectionPanel {
 public:
  SkewCorrectionPanel(KWebSocketClient &ws);
  ~SkewCorrectionPanel();

  static bool is_enabled();                    // [skew_correction] en printer.cfg
  static void restore(KWebSocketClient &ws);   // Klipper listo

  void foreground();

 private:
  void show_kb(lv_obj_t *field);   // NULL la esconde
  void refresh();
  void toggle();
  void save();

  KWebSocketClient &ws;
  lv_obj_t *panel_cont;
  lv_obj_t *list;
  lv_obj_t *status;
  lv_obj_t *toggle_btn;
  lv_obj_t *ta[3];
  lv_obj_t *foot;
  lv_obj_t *kb;
};

#endif  // __SKEW_CORRECTION_PANEL_H__
