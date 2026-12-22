#include "printertune_panel.h"
#include "theme_colors.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"

LV_IMG_DECLARE(bedmesh_img);
LV_IMG_DECLARE(fine_tune_img);
LV_IMG_DECLARE(light_img);
LV_IMG_DECLARE(home_z);
LV_IMG_DECLARE(calibration_img);

#ifndef ZBOLT
LV_IMG_DECLARE(power_devices_img);
#else
LV_IMG_DECLARE(print);
#endif

PrinterTunePanel::PrinterTunePanel(KWebSocketClient &c, std::mutex &l, lv_obj_t *parent, FineTunePanel &finetune, ZOffsetPanel &zoffset)
  : cont(lv_obj_create(parent))
  , bedmesh_panel(c, l)
  , finetune_panel(finetune)
  , zoffset_panel(zoffset)
  , inputshaper_panel(c, l)
  , tmc_tune_panel(c)
  , tmc_status_panel(c, l)
  , power_panel(c, l)
  , axis_twist_panel(c, l)
  , skew_correction_panel(c)
  , calibration_menu_panel(c, l, bedmesh_panel, inputshaper_panel, axis_twist_panel, skew_correction_panel, tmc_tune_panel)
  , bedmesh_btn(cont, &bedmesh_img, "Bed Mesh", &PrinterTunePanel::_handle_callback, this)
  , finetune_btn(cont, &fine_tune_img, "Fine Tune", &PrinterTunePanel::_handle_callback, this)
  , led_btn(cont, &light_img, "LED", &PrinterTunePanel::_handle_callback, this)
#ifndef ZBOLT
  , power_devices_btn(cont, &power_devices_img, "Power Settings", &PrinterTunePanel::_handle_callback, this)
#else
  , power_devices_btn(cont, &print, "Power Settings", &PrinterTunePanel::_handle_callback, this)
#endif
  , zoffset_btn(cont, &home_z, "Z Offset", &PrinterTunePanel::_handle_callback, this)
  , calibration_btn(cont, &calibration_img, "Calibration", &PrinterTunePanel::_handle_callback, this)
{
  lv_obj_move_background(cont);

  lv_obj_set_style_bg_color(cont, lv_color_hex(TC_BG), 0); lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));

  // 6 botones: 2x3 en vertical, 3x2 en horizontal
  const bool portrait = KUtils::is_portrait();
  static lv_coord_t two[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t three[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(cont, portrait ? two : three, portrait ? three : two);
  lv_obj_set_style_pad_all(cont, 8, 0);
  lv_obj_set_style_pad_row(cont, 8, 0);
  lv_obj_set_style_pad_column(cont, 8, 0);
  power_devices_btn.set_text("Power");

  struct Item { ButtonContainer *btn; uint32_t accent; };
  const Item items[] = {
    {&finetune_btn, TC_ACCENT}, {&zoffset_btn, TC_PURPLE},
    {&bedmesh_btn, TC_TEAL},    {&calibration_btn, TC_BLUE2},
    {&led_btn, TC_WARN},        {&power_devices_btn, TC_ORANGE},
  };
  const int cols = portrait ? 2 : 3;
  for (int i = 0; i < 6; i++) {
    lv_obj_set_grid_cell(items[i].btn->get_container(), LV_GRID_ALIGN_STRETCH, i % cols, 1,
                         LV_GRID_ALIGN_STRETCH, i / cols, 1);
    if (portrait) {
      items[i].btn->make_compact(52, 256);
      lv_obj_set_style_text_font(items[i].btn->get_label(), &lv_font_montserrat_16, 0);
    }
    items[i].btn->set_accent(lv_color_hex(items[i].accent));
  }
}

PrinterTunePanel::~PrinterTunePanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

lv_obj_t *PrinterTunePanel::get_container() {
  return cont;
}

BedMeshPanel &PrinterTunePanel::get_bedmesh_panel() {
  return bedmesh_panel;
}

PowerPanel &PrinterTunePanel::get_power_panel() {
  return power_panel;
}

void PrinterTunePanel::init(json &j) {
  tmc_status_panel.init(j);

  // TMC Autotune's motor_database.cfg detection now lives with the row itself,
  // inside the Calibration hub.
  calibration_menu_panel.init(j);
}

void PrinterTunePanel::handle_callback(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(event);

    if (btn == finetune_btn.get_container()) {
      spdlog::trace("tune finetune pressed");
      finetune_panel.foreground();
    } else if (btn == bedmesh_btn.get_container()) {
      spdlog::trace("tune bedmesh pressed");
      // Viewing the mesh mid-print is fine; the mutating actions (Calibrate /
      // Clear / Save) are blocked inside the panel instead.
      bedmesh_panel.foreground();
    } else if (btn == led_btn.get_container()) {
      spdlog::trace("led pressed");
      if (led_cb) led_cb();
    } else if (btn == power_devices_btn.get_container()) {
      spdlog::trace("power devices pressed");
      KUtils::confirm_if_printing("Printer is printing.\nChange power devices anyway?",
        [this]() { power_panel.foreground(); });
    } else if (btn == zoffset_btn.get_container()) {
      spdlog::trace("z offset pressed");
      zoffset_panel.foreground();
    } else if (btn == calibration_btn.get_container()) {
      spdlog::trace("calibration menu pressed");
      // The wizard inside probes the bed and ends in a SAVE_CONFIG restart;
      // never mid-print.
      if (KUtils::is_printing()) { KUtils::notify_locked(); return; }
      calibration_menu_panel.foreground();
    }
  }
}
