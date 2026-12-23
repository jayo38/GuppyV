#ifndef __FILE_PANEL_H__
#define __FILE_PANEL_H__

#include "lvgl/lvgl.h"
#include "button_container.h"
#include "hv/json.hpp"

#include <string>

using json = nlohmann::json;

class FilePanel {
public:
  FilePanel(lv_obj_t *parent);
  ~FilePanel();

  void foreground();
  void refresh_view(json &j, const std::string &gcode_path);
  void show_loading(const std::string &gcode_path);
  void show_no_metadata();
  void show_empty();                                  // carpeta sin archivos
  void on_edit(lv_event_cb_t cb, void *user_data);    // lapiz: renombrar o borrar
  lv_obj_t *get_container();
  const char *get_thumbnail_path();

private:
  lv_obj_t *file_cont;
  lv_obj_t *thumbnail_container;
  lv_obj_t *thumbnail;
  lv_obj_t *fname_label;
  lv_obj_t *detail_label;
  // horizontal: imagen grande arriba y cuatro datos debajo, de dos en dos
  lv_obj_t *stats = NULL;
  lv_obj_t *stat_val[4] = {NULL, NULL, NULL, NULL};
  lv_obj_t *no_thumb = NULL;
  lv_obj_t *edit_btn = NULL;
  void set_detail(const char *txt);   // un texto en lugar de los datos
};

#endif // __FILE_PANEL_H__
