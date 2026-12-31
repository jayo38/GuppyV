#ifndef __INPUTSHAPER_PANEL_H__
#define __INPUTSHAPER_PANEL_H__

#include "websocket_client.h"
#include "lvgl/lvgl.h"

#include <mutex>
#include <string>
#include <vector>

/* Calibration > Input Shaper. Mide con SHAPER_CALIBRATE, igual en Klipper y Kalico,
 * y guarda con SAVE_CONFIG. El progreso y STOP son de BusyPanel.
 * Los avisos del websocket solo apuntan datos; la pantalla la rehace el temporizador. */
class InputShaperPanel {
 public:
  InputShaperPanel(KWebSocketClient &c, std::mutex &l);
  void foreground();

 private:
  struct Fit { std::string name; double hz, vib, smooth; int accel; };
  struct Axis {
    std::vector<Fit> fits;            // lo que ha probado Klipper, en su orden
    std::string best;
    bool unsaved = false;
    double from = 0, to = 0, peak = 0;             // Hz
    std::vector<lv_coord_t> before, after;         // curva de 0 a 1000, sin y con el recomendado
  };

  void on_response(const std::string &line);
  void read_curve(Axis &a, const std::string &path);
  void measure(const std::vector<int> &which);
  void ask_measure(int axis);
  void save();
  void try_shaper(int axis, const Fit &f);
  lv_obj_t *new_page(const std::string &title, const char *help);
  void close();
  void show();                        // las dos tarjetas
  void show_axis(int axis);           // grafica y comparacion
  void tick();

  KWebSocketClient &ws;
  std::mutex &lv_lock;
  lv_obj_t *page = NULL;
  int shown = -1;                     // eje abierto, -1 = las dos tarjetas
  bool dirty = false, running = false;
  std::vector<Fit> reading;           // del eje que se esta calculando
  Axis axes[2];                       // X, Y
};

#endif // __INPUTSHAPER_PANEL_H__
