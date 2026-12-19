#ifndef __BUTTON_CONTAINER_H__
#define __BUTTON_CONTAINER_H__

#include "lvgl/lvgl.h"

#include <string>
#include <functional>

class ButtonContainer {
 public:
  ButtonContainer(lv_obj_t *parent,
		  const void *btn_img,
		  const char *text,
		  lv_event_cb_t cb,
		  void *user_data,
		  const std::string &prompt_text = {},
		  const std::function<void()> &prompt_callback = {});
  ~ButtonContainer();

  lv_obj_t *get_container();
  void set_accent(lv_color_t c);
  void make_wide(const char *desc, int bubble_size);
  /* sin tarjeta gris: solo el globo del icono (cuadrado redondeado si bubble>0) */
  void make_flat(int bubble = 0);
  void make_compact(int bubble, uint16_t zoom);
  lv_obj_t *get_button();
  lv_obj_t *get_label();
  void disable();
  void enable();
  void hide();

  void set_image(const void *img);
  void set_text(const char *text);

  void handle_callback(lv_event_t *event);

  void handle_prompt();
  void run_callback();
  
  static void _handle_callback(lv_event_t *event) {
    ButtonContainer *button_container = (ButtonContainer*)event->user_data;
    button_container->handle_callback(event);
  };

 private:
  lv_obj_t *btn_cont;
  lv_obj_t *btn;
  lv_obj_t *label;
  std::string prompt_text;
  std::function<void()> prompt_callback;
};

#endif // __BUTTON_CONTAINER_H__
