#ifndef __FILAMENT_RUNOUT_PANEL_H__
#define __FILAMENT_RUNOUT_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "notify_consumer.h"

#include <functional>
#include <mutex>
#include <string>

/* Aviso cuando un sensor encendido se queda sin filamento imprimiendo. Klipper
 * decide si pausa (pause_on_runout), o GuppyV si esta puesto su Pause on runout; la ventana se adapta a lo que haga:
 *   imprimiendo: Keep printing / Pause / Cancel print
 *   en pausa:    Load (o Stop) / Resume / Cancel print
 * Con pause_on_runout Klipper avisa del filamento un poco antes que de la pausa:
 * sale ya la de pausa, con los botones apagados hasta que este parada.
 * Nunca obliga a nada: la X la cierra, y sin filamento tambien se puede seguir.
 *
 * Con la macro M600 (Creality), es ella quien pausa y pregunta: aqui solo se
 * avisa si falla ("!! ") antes de ensenar su ventana. Con un MMU (Happy Hare)
 * activo no se avisa: vacia los sensores en cada cambio y lleva sus runouts. */
class FilamentRunoutPanel : public NotifyConsumer {
 public:
  FilamentRunoutPanel(KWebSocketClient &ws, std::mutex &lock,
    std::function<bool()> is_prompt_visible);
  ~FilamentRunoutPanel();

  void consume(json &j);
  void init();   // al conectar, con printer_state ya completo

  // InitPanel lo saca de objects/list: las gcode_macro no estan en printer_state
  void set_has_m600_macro(bool present) { has_m600_macro = present; }

 private:
  enum Mode { RUNNING, PAUSED };
  enum Quiet { NO, THIS_PAUSE, THIS_PRINT };

  void show(bool klipper_pauses = false);
  void close();
  void stop_pause_timeout();
  void dismiss();                    // la X
  void refresh();                    // botones y texto segun imprima o este en pausa
  void handle_btn();
  void ask_cancel();
  void not_paused();                 // se esperaba la pausa y no ha llegado: se pregunta
  void cancel_print();
  void set_mbox_text(const std::string &txt);
  std::string idle_text() const;

  // Carga por trozos, para poder pararla. Solo en pausa: imprimiendo meteria
  // el filamento en la pieza.
  void begin_load();
  void send_load_chunk();
  void finish_load();

  KWebSocketClient &ws;
  lv_obj_t *mbox = NULL;
  lv_obj_t *cancel_box = NULL;
  Mode mode = RUNNING;
  Quiet quiet = NO;
  bool pausing = false;
  lv_timer_t *pause_timeout = NULL;  // si Klipper no llega a pausar, se pregunta

  bool has_m600_macro = false;
  bool pending_m600_fallback = false;
  std::function<bool()> is_prompt_visible_fn;

  bool load_active = false;
  bool load_stop = false;
  int load_remaining_mm = 0;

  // CANCEL_PRINT tarda unos segundos: la ventana espera a que acabe, o a cancel_timeout
  bool cancelling = false;
  lv_timer_t *cancel_timeout = NULL;
};

#endif  // __FILAMENT_RUNOUT_PANEL_H__
