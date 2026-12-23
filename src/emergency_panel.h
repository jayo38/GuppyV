#ifndef __EMERGENCY_PANEL_H__
#define __EMERGENCY_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "main_panel.h"
#include "init_panel.h"
#include "notification_manager.h"

#include <mutex>
#include <string>

/* Pantalla de emergencia: tapa Home cuando Klipper se para (STOP, fallo) o no
 * arranca (error en printer.cfg). Settings y Console siguen en la barra; Macros,
 * Tune y STOP se bloquean. Se cierra sola cuando Klipper vuelve a estar listo.
 * Los callbacks del websocket solo apuntan datos; la pantalla la toca unicamente
 * el temporizador de LVGL. */
class EmergencyPanel {
 public:
  EmergencyPanel(KWebSocketClient &ws, MainPanel &mp, InitPanel &ip, NotificationManager &nm);

 private:
  enum St { UNKNOWN, READY, STARTUP, DOWN, SHUTDOWN, FAILED };
  static St parse(const std::string &klippy_state);
  void set(St s, const std::string &message = "");
  void poll();
  void restart(bool firmware);
  void tick();
  void open();
  void close(bool ready);
  void refresh(St s, const std::string &message, bool working);

  KWebSocketClient &ws;
  MainPanel &main_panel;
  InitPanel &init_panel;
  NotificationManager &notices;

  std::mutex m;              // protege este bloque
  St st = UNKNOWN;
  uint32_t gen = 0;          // cambia con cada aviso: descarta respuestas viejas
  std::string msg, failure;
  bool busy = false;         // reinicio pedido

  uint32_t busy_at = 0, last_poll = 0, down_at = 0;   // solo hilo de LVGL
  bool is_down = false;
  lv_obj_t *cont = NULL, *title = NULL, *text = NULL, *main_btn = NULL, *main_lbl = NULL, *klipper_btn = NULL;
};

#endif // __EMERGENCY_PANEL_H__
