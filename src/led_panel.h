#ifndef __LED_PANEL_H__
#define __LED_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "notify_consumer.h"
#include "slider_container.h"
#include "button_container.h"

#include <mutex>
#include <map>
#include <memory>
#include <string>

class LedPanel : public NotifyConsumer {
 public:
  LedPanel(KWebSocketClient &, std::mutex &);
  ~LedPanel();

  void consume(json &j);

  lv_obj_t *get_container();
  void init(json&);
  void foreground();
  void handle_callback(lv_event_t *event);
  void handle_led_update(lv_event_t *event);

  static void _handle_callback(lv_event_t *event) {
    LedPanel *panel = (LedPanel*)event->user_data;
    panel->handle_callback(event);
  };

  static void _handle_led_update(lv_event_t *event) {
    LedPanel *panel = (LedPanel*)event->user_data;
    panel->handle_led_update(event);
  };


 private:
  KWebSocketClient &ws;
  lv_obj_t *ledpanel_cont;
  lv_obj_t *leds_cont;
  struct Light {
    std::shared_ptr<SliderContainer> ui;
    bool pin = false;              // output_pin (SET_PIN) o tira (SET_LED)
    bool rgb = false, white = false;
    float color[4] = {0, 0, 0, 1};  // color a brillo maximo (r, g, b, w)
    lv_obj_t *swatches = NULL;
  };
  std::map<std::string, Light> leds;

  void apply_state(const std::string &key, Light &l, const json &state);
  void send(const std::string &key, Light &l, int pct);
  void add_swatches(Light &l);
  void mark_swatch(Light &l);
  ButtonContainer back_btn;

};

#endif // __LED_PANEL_H__
