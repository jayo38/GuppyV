#ifndef __CALIBRATION_MENU_PANEL_H__
#define __CALIBRATION_MENU_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "esteps_calibration_panel.h"
#include "inputshaper_panel.h"
#include "axis_twist_panel.h"
#include "skew_correction_panel.h"
#include "tmc_tune_panel.h"

#include <mutex>
#include <vector>

/* Tune > Calibration: una lista. Mantener pulsada una fila la manda al apartado
 * Hidden del final, o la devuelve; se guarda por impresora (calibration_hidden).
 * Las ocultas se pueden abrir igual. */
class CalibrationMenuPanel {
 public:
  CalibrationMenuPanel(KWebSocketClient &, std::mutex &, InputShaperPanel &,
                       AxisTwistPanel &, SkewCorrectionPanel &, TmcTunePanel &);
  ~CalibrationMenuPanel();

  void init(json &j);   // busca motor_database.cfg para TMC Autotune
  void foreground();

 private:
  struct Row { const char *id, *name; lv_obj_t *obj; };

  void add_row(const char *id, const void *icon, const char *name, const char *what);
  void open(const std::string &id);
  void ask_toggle(const Row &row);
  void arrange();

  KWebSocketClient &ws;
  lv_obj_t *panel_cont;
  lv_obj_t *list_cont;
  lv_obj_t *hidden_label;
  std::vector<Row> rows;   // en el orden de la lista

  EstepsCalibrationPanel esteps_calibration_panel;
  InputShaperPanel &inputshaper_panel;
  AxisTwistPanel &axis_twist_panel;
  SkewCorrectionPanel &skew_correction_panel;
  TmcTunePanel &tmc_tune_panel;
  bool tmc_tune_available;
};

#endif  // __CALIBRATION_MENU_PANEL_H__
