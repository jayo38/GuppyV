#include "utils.h"
#include "theme_colors.h"
#include "setting_panel.h"
#include "config.h"
#include "spdlog/spdlog.h"
#include "subprocess.hpp"

#include <experimental/filesystem>
#include <cstdlib>

namespace fs = std::experimental::filesystem;
namespace sp = subprocess;

LV_IMG_DECLARE(network_img);
LV_IMG_DECLARE(refresh_img);
LV_IMG_DECLARE(spoolman_img);
LV_IMG_DECLARE(update_img);

#ifdef ZBOLT
LV_IMG_DECLARE(info_img);
#else
LV_IMG_DECLARE(sysinfo_img);
#endif

LV_IMG_DECLARE(print);

SettingPanel::SettingPanel(KWebSocketClient &c, std::mutex &l, lv_obj_t *parent, SpoolmanPanel &sm)
  : ws(c)
  , cont(lv_obj_create(parent))
#ifndef OS_ANDROID
  , wifi_panel(l)
#endif
  , sysinfo_panel()
  , spoolman_panel(sm)
  , wifi_btn(cont, &network_img, "WIFI", &SettingPanel::_handle_callback, this)
  , restart_klipper_btn(cont, &refresh_img, "Restart Klipper", &SettingPanel::_handle_callback, this)
  , restart_firmware_btn(cont, &refresh_img, "Restart Firmware", &SettingPanel::_handle_callback, this)
#ifdef ZBOLT
  , sysinfo_btn(cont, &info_img, "System", &SettingPanel::_handle_callback, this)
#else
  , sysinfo_btn(cont, &sysinfo_img, "System", &SettingPanel::_handle_callback, this)
#endif
  , spoolman_btn(cont, &spoolman_img, "Spoolman", &SettingPanel::_handle_callback, this)
  , guppy_restart_btn(cont, &refresh_img, "Restart GuppyV", &SettingPanel::_handle_callback, this)
  , guppy_update_btn(cont, &update_img, "Update GuppyV", &SettingPanel::_handle_callback, this)
  , printer_select_btn(cont, &print, "Printers", &SettingPanel::_handle_callback, this)
{
  lv_obj_set_style_bg_color(cont, lv_color_hex(TC_BG), 0); lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));

  spoolman_btn.disable();
#ifdef SIMULATOR
  spoolman_btn.enable();
#endif
#ifdef OS_ANDROID
  wifi_btn.disable();
#endif

  static lv_coord_t grid_main_row_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(5), LV_GRID_FR(5), LV_GRID_FR(1),
    LV_GRID_TEMPLATE_LAST};
  static lv_coord_t grid_main_col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_TEMPLATE_LAST};

  lv_obj_set_grid_dsc_array(cont, grid_main_col_dsc, grid_main_row_dsc);

  if (KUtils::is_portrait()) {
    static lv_coord_t p_row[] = {22, LV_GRID_FR(1), LV_GRID_FR(1), 26, 44, 44, LV_GRID_TEMPLATE_LAST};
    static lv_coord_t p_col[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(cont, p_col, p_row);
    lv_obj_set_style_pad_row(cont, 8, 0);
    lv_obj_set_style_pad_column(cont, 8, 0);
    lv_obj_set_style_pad_all(cont, 8, 0);
    auto sect = [&](const char *t, int row) {
      lv_obj_t *l = lv_label_create(cont);
      lv_label_set_text(l, t);
      lv_obj_set_style_text_color(l, lv_color_hex(TC_MUTED), 0);
      lv_obj_set_style_text_letter_space(l, 1, 0);
      lv_obj_set_grid_cell(l, LV_GRID_ALIGN_START, 0, 2, LV_GRID_ALIGN_END, row, 1);
    };
    sect("CONFIGURATION", 0);
    sect("RESTART & UPDATES", 3);
    struct T { ButtonContainer *bc; int col, row; uint32_t color; };
    T tiles[] = {
      {&wifi_btn, 0, 1, TC_ACCENT}, {&printer_select_btn, 1, 1, TC_INDIGO},
      {&spoolman_btn, 0, 2, TC_PURPLE}, {&sysinfo_btn, 1, 2, TC_TEAL},
      {&restart_klipper_btn, 0, 4, TC_WARN}, {&restart_firmware_btn, 1, 4, TC_WARN},
      {&guppy_restart_btn, 0, 5, TC_WARN}, {&guppy_update_btn, 1, 5, TC_ACCENT},
    };
    for (auto &t : tiles) {
      lv_obj_set_grid_cell(t.bc->get_container(), LV_GRID_ALIGN_STRETCH, t.col, 1, LV_GRID_ALIGN_STRETCH, t.row, 1);
      t.bc->set_accent(lv_color_hex(t.color));
    }
    wifi_btn.make_wide("Network", 44);
    printer_select_btn.make_wide("Select", 44);
    spoolman_btn.make_wide("Spools", 44);
    sysinfo_btn.make_wide("Info", 44);
    restart_klipper_btn.make_wide(NULL, 0);
    restart_firmware_btn.make_wide(NULL, 0);
    guppy_restart_btn.make_wide(NULL, 0);
    guppy_update_btn.make_wide(NULL, 0);
    return;
  }
  // row 1
  lv_obj_set_grid_cell(restart_klipper_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(restart_firmware_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(guppy_restart_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(guppy_update_btn.get_container(), LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 1, 1);

  // row 2
  lv_obj_set_grid_cell(wifi_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  lv_obj_set_grid_cell(printer_select_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  lv_obj_set_grid_cell(spoolman_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
  lv_obj_set_grid_cell(sysinfo_btn.get_container(), LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 2, 1);

}

SettingPanel::~SettingPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

lv_obj_t *SettingPanel::get_container() {
  return cont;
}

void SettingPanel::handle_callback(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(event);

    if (btn == wifi_btn.get_container()) {
      spdlog::trace("wifi pressed");
#ifndef OS_ANDROID
      wifi_panel.foreground();
#endif
    } else if (btn == sysinfo_btn.get_container()) {
      spdlog::trace("setting system info pressed");
      sysinfo_panel.foreground();
    } else if (btn == restart_klipper_btn.get_container()) {
      spdlog::trace("setting restart klipper pressed");
      ws.send_jsonrpc("printer.restart");
    } else if (btn == restart_firmware_btn.get_container()) {
      spdlog::trace("setting restart klipper pressed");
      ws.send_jsonrpc("printer.firmware_restart");
    } else if (btn == spoolman_btn.get_container()) {
      spdlog::trace("setting spoolman pressed");
      spoolman_panel.foreground();
    } else if (btn == guppy_restart_btn.get_container()) {
      spdlog::trace("restart guppy pressed");
      Config *conf = Config::get_instance();
      auto init_script = conf->get<std::string>("/guppy_init_script");
      const fs::path script(init_script);
      if (fs::exists(script) || init_script.rfind("service guppyscreen", 0) == 0) {
        sp::call({init_script, "restart"});
      } else {
        spdlog::warn("Failed to restart Guppy Screen. Did not find restart script.");
      }
    } else if (btn == guppy_update_btn.get_container()) {
      spdlog::trace("update guppy pressed");
      // GuppyV: update.sh baja la ultima release de GitHub y reinicia; va desacoplado
      // (setsid) para que no muera cuando el reinicio mate a este proceso.
      auto update_script = fs::canonical("/proc/self/exe").parent_path() / "update.sh";
      if (fs::exists(update_script)) {
        std::remove("/tmp/guppyv_update.status");
        std::string cmd = "setsid sh \"" + update_script.string() + "\" > /tmp/guppyv_update.log 2>&1 < /dev/null &";
        if (std::system(cmd.c_str()) != 0) {
          spdlog::warn("Failed to launch GuppyV update script");
        }
        /* Dialogo con barra de progreso: update.sh escribe "pct texto" en
         * /tmp/guppyv_update.status (pct -1 = error). Sin ese fichero (script
         * antiguo) se muestra la ultima linea del log. */
        lv_obj_t *mb = lv_msgbox_create(NULL, "Update GuppyV", "Starting...", NULL, true);
        lv_obj_set_width(mb, LV_PCT(90));
        lv_obj_t *txt = lv_msgbox_get_text(mb);
        lv_obj_t *bar = lv_bar_create(lv_msgbox_get_content(mb));
        lv_obj_set_size(bar, LV_PCT(100), 14);
        lv_bar_set_range(bar, 0, 100);
        lv_obj_set_style_bg_color(bar, lv_color_hex(TC_ACCENT), LV_PART_INDICATOR);
        lv_obj_center(mb);
        lv_timer_t *t = lv_timer_create([](lv_timer_t *tm) {
          lv_obj_t *box = (lv_obj_t *)tm->user_data;
          lv_obj_t *tx = lv_msgbox_get_text(box);
          lv_obj_t *br = lv_obj_get_child(lv_msgbox_get_content(box), -1);
          char line[160] = {0};
          int pct = -2;
          if (FILE *f = std::fopen("/tmp/guppyv_update.status", "r")) {
            if (std::fscanf(f, "%d %159[^\n]", &pct, line) < 1) pct = -2;
            std::fclose(f);
          } else if (FILE *f = std::fopen("/tmp/guppyv_update.log", "r")) {
            char l[160];
            while (std::fgets(l, sizeof l, f)) if (l[0] && l[0] != '\n') std::snprintf(line, sizeof line, "%s", l);
            std::fclose(f);
          }
          if (line[0]) {
            std::string s = line;
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
            if (pct >= 0) s += "  (" + std::to_string(pct) + "%)";
            lv_label_set_text(tx, s.c_str());
          }
          if (pct >= 0) lv_bar_set_value(br, pct, LV_ANIM_ON);
          lv_obj_set_style_bg_color(br, lv_color_hex(pct == -1 ? TC_DANGER : TC_ACCENT), LV_PART_INDICATOR);
        }, 500, mb);
        lv_obj_add_event_cb(mb, [](lv_event_t *e) {
          lv_timer_del((lv_timer_t *)lv_event_get_user_data(e));
        }, LV_EVENT_DELETE, t);
        (void)txt;
      } else {
        spdlog::warn("Failed to update GuppyV. Did not find update script.");
      }
    } else if (btn == printer_select_btn.get_container()) {
      spdlog::trace("setting printers pressed");
      printer_select_panel.foreground();
    }
  }
}

void SettingPanel::enable_spoolman() {
  spoolman_btn.enable();
}
