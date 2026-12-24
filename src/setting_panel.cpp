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
LV_IMG_DECLARE(tab_console_22);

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
  , console_btn(cont, &tab_console_22, "Console", &SettingPanel::_handle_callback, this)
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

  if (ui::modern()) {
    /* 05 SETTINGS 2026: cabecera + pill Online, 2x2 tarjetas Bento alineadas izq,
     * y caja agrupada System & Updates con Update GuppyV destacado en azul solido. */
    const bool low = ui::height() < 350;   // 480x320: sin subtitulos, para que quepan los botones
    lv_obj_set_layout(cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(cont, 10, 0);
    lv_obj_set_style_pad_row(cont, 8, 0);

    // Header: Settings + Online pill
    lv_obj_t *hdr = lv_obj_create(cont);
    lv_obj_set_size(hdr, LV_PCT(100), 26);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_pad_all(hdr, 0, 0);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *title = lv_label_create(hdr);
    lv_label_set_text(title, "Settings");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(TC_WHITE), 0);

    lv_obj_t *pill = lv_obj_create(hdr);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, 22);
    lv_obj_set_style_bg_color(pill, lv_color_hex(TC_OK_BG), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pill, 1, 0);
    lv_obj_set_style_border_color(pill, lv_color_hex(TC_OK_BORDER), 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(pill, 8, 0);
    lv_obj_set_style_pad_ver(pill, 2, 0);
    lv_obj_set_style_pad_column(pill, 5, 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *pdot = lv_obj_create(pill);
    lv_obj_set_size(pdot, 6, 6);
    lv_obj_set_style_radius(pdot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pdot, lv_color_hex(TC_OK), 0);
    lv_obj_set_style_bg_opa(pdot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pdot, 0, 0);
    lv_obj_t *plbl = lv_label_create(pill);
    lv_obj_set_style_text_font(plbl, &lv_font_montserrat_10, 0);
    net_pill = pill; net_dot = pdot; net_lbl = plbl;
    update_online();
    lv_timer_create([](lv_timer_t *t) {
      ((SettingPanel *)t->user_data)->update_online();
    }, 1000, this);

    // 2x2 Bento Grid (amplio y comodo para el dedo)
    lv_obj_t *grid = lv_obj_create(cont);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_height(grid, 10);
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    lv_obj_set_style_pad_all(grid, 0, 0);
    lv_obj_set_style_pad_row(grid, 8, 0);
    lv_obj_set_style_pad_column(grid, 8, 0);
    lv_obj_clear_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
    static lv_coord_t gcol[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t grow[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(grid, gcol, grow);

    struct Bento { ButtonContainer *bc; int col, row; uint32_t col32; const char *sub; };
    Bento items[] = {
      {&wifi_btn,           0, 0, TC_ACCENT, "Network"},
      {&printer_select_btn, 1, 0, TC_INDIGO, "Select printer"},
      {&spoolman_btn,       0, 1, TC_PURPLE, "Filament spools"},
      {&sysinfo_btn,        1, 1, TC_TEAL,   "Display & Info"},
    };
    for (auto &it : items) {
      lv_obj_t *c = it.bc->get_container();
      lv_obj_set_parent(c, grid);
      lv_obj_set_grid_cell(c, LV_GRID_ALIGN_STRETCH, it.col, 1, LV_GRID_ALIGN_STRETCH, it.row, 1);
      it.bc->set_accent(lv_color_hex(it.col32));
      lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_flex_align(c, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
      lv_obj_set_style_pad_all(c, ui::landscape() ? 8 : 12, 0);
      lv_obj_set_style_pad_row(c, low ? 0 : 2, 0);
      lv_obj_set_style_text_align(it.bc->get_label(), LV_TEXT_ALIGN_LEFT, 0);
      lv_obj_set_style_text_font(it.bc->get_label(), &lv_font_montserrat_14, 0);
      lv_obj_t *sub = lv_label_create(c);
      lv_label_set_text(sub, it.sub);
      lv_obj_set_style_text_font(sub, &lv_font_montserrat_10, 0);
      lv_obj_set_style_text_color(sub, lv_color_hex(TC_TEXT2), 0);
      if (low) {   // icono y nombre en una fila
        lv_obj_add_flag(sub, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(c, 8, 0);
        lv_obj_set_width(it.bc->get_label(), 10);
        lv_obj_set_flex_grow(it.bc->get_label(), 1);
      }
      if (it.bc == &printer_select_btn) {
        printer_lbl = sub;
        lv_obj_set_width(sub, LV_PCT(100));
        lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);
      }
    }

    // Console: una linea fina de lado a lado
    if (ui::landscape()) console_btn.hide();
    else {
      console_btn.set_accent(lv_color_hex(TC_CYAN));
      console_btn.make_wide(NULL, 22);
      lv_obj_set_size(console_btn.get_container(), LV_PCT(100), 40);
      lv_obj_set_style_pad_ver(console_btn.get_container(), 4, 0);
      lv_obj_move_foreground(console_btn.get_container());   // justo debajo de las tarjetas
    }

    // Seccion inferior: System & Updates en rejilla 2x2
    lv_obj_t *sl = lv_label_create(cont);
    lv_label_set_text(sl, "RESTART & UPDATES");
    lv_obj_set_style_text_font(sl, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(sl, lv_color_hex(TC_MUTED), 0);
    lv_obj_set_style_text_letter_space(sl, 1, 0);
    if (low) lv_obj_add_flag(sl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_pad_top(sl, 2, 0);

    lv_obj_t *sys_grid = lv_obj_create(cont);
    lv_obj_set_size(sys_grid, LV_PCT(100), 98);
    lv_obj_set_style_bg_opa(sys_grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(sys_grid, 0, 0);
    lv_obj_set_style_pad_all(sys_grid, 0, 0);
    lv_obj_set_style_pad_row(sys_grid, 8, 0);
    lv_obj_set_style_pad_column(sys_grid, 8, 0);
    lv_obj_clear_flag(sys_grid, LV_OBJ_FLAG_SCROLLABLE);
    static lv_coord_t scol[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t srow[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(sys_grid, scol, srow);

    struct SysBtn { ButtonContainer *bc; int col, row; bool primary; };
    SysBtn sbtns[] = {
      {&restart_klipper_btn,  0, 0, false},
      {&restart_firmware_btn, 1, 0, false},
      {&guppy_restart_btn,    0, 1, false},
      {&guppy_update_btn,     1, 1, true},
    };
    for (auto &sb : sbtns) {
      lv_obj_t *c = sb.bc->get_container();
      lv_obj_set_parent(c, sys_grid);
      lv_obj_set_grid_cell(c, LV_GRID_ALIGN_STRETCH, sb.col, 1, LV_GRID_ALIGN_STRETCH, sb.row, 1);
      sb.bc->set_accent(lv_color_hex(sb.primary ? TC_ACCENT : TC_WARN));
      sb.bc->make_wide(NULL, 0);
      lv_obj_set_style_text_font(sb.bc->get_label(), &lv_font_montserrat_12, 0);
      lv_obj_set_style_radius(c, 12, 0);
      if (sb.primary) {
        lv_obj_set_style_bg_color(c, lv_color_hex(TC_BTN_PRIMARY), 0);
        lv_obj_set_style_border_color(c, lv_color_hex(TC_BTN_PRIMARY), 0);
        lv_obj_set_style_text_color(sb.bc->get_label(), lv_color_white(), 0);
      }
    }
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

void SettingPanel::update_online() {
  if (printer_lbl != NULL) {
    const std::string name = KUtils::printer_name();
    if (!name.empty() && name != shown_name) {
      shown_name = name;
      lv_label_set_text(printer_lbl, name.c_str());
    }
  }
  const int on = ws.is_online() ? 1 : 0;
  if (net_lbl == NULL || on == net_shown) return;
  net_shown = on;
  const uint32_t col = on ? TC_OK : TC_DANGER;
  lv_label_set_text(net_lbl, on ? "Online" : "Offline");
  lv_obj_set_style_text_color(net_lbl, lv_color_hex(col), 0);
  lv_obj_set_style_bg_color(net_dot, lv_color_hex(col), 0);
  lv_obj_set_style_bg_color(net_pill, lv_color_mix(lv_color_hex(col), lv_color_hex(TC_CARD), 56), 0);
  lv_obj_set_style_border_color(net_pill, lv_color_mix(lv_color_hex(col), lv_color_hex(TC_CARD), 140), 0);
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
    } else if (btn == console_btn.get_container()) {
      if (console_cb) console_cb();
    } else if (btn == sysinfo_btn.get_container()) {
      spdlog::trace("setting system info pressed");
      sysinfo_panel.foreground();
    } else if (btn == restart_klipper_btn.get_container()) {
      spdlog::trace("setting restart klipper pressed");
      KUtils::confirm_if_printing("Printer is printing.\nThis will stop the print. Restart anyway?",
        [this]() { ws.send_jsonrpc("printer.restart"); });
    } else if (btn == restart_firmware_btn.get_container()) {
      spdlog::trace("setting restart klipper pressed");
      KUtils::confirm_if_printing("Printer is printing.\nThis will stop the print. Restart anyway?",
        [this]() { ws.send_jsonrpc("printer.firmware_restart"); });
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
        KUtils::notify_toast("Restart script not found:\n" + init_script, 3000);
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
         * /tmp/guppyv_update.status (pct -1 = error, -3 sin red, -4 sin internet). Sin ese fichero (script
         * antiguo) se muestra la ultima linea del log. */
        lv_obj_t *mb = lv_msgbox_create(NULL, "Update GuppyV", "Starting...", NULL, true);
        KUtils::style_lock_mbox(mb);
        lv_obj_t *txt = lv_msgbox_get_text(mb);
        lv_obj_set_flex_flow(lv_msgbox_get_content(mb), LV_FLEX_FLOW_COLUMN);   // sin esto la barra tapa el texto
        lv_obj_set_style_pad_row(lv_msgbox_get_content(mb), 12, 0);
        lv_obj_t *bar = lv_bar_create(lv_msgbox_get_content(mb));
        lv_obj_set_size(bar, LV_PCT(100), 14);
        lv_bar_set_range(bar, 0, 100);
        lv_obj_set_style_bg_color(bar, lv_color_hex(TC_ACCENT), LV_PART_INDICATOR);
#ifndef OS_ANDROID
        // solo si falla por la red
        lv_obj_t *net = lv_btn_create(lv_msgbox_get_content(mb));
        lv_obj_set_size(net, LV_PCT(100), 44);
        lv_obj_set_style_bg_color(net, lv_color_hex(TC_BTN_PRIMARY), 0);
        lv_obj_t *nl = lv_label_create(net);
        lv_label_set_text(nl, LV_SYMBOL_WIFI "  Open Wi-Fi");
        lv_obj_set_style_text_font(nl, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(nl, lv_color_white(), 0);
        lv_obj_center(nl);
        lv_obj_add_flag(net, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(net, [](lv_event_t *e) {
          auto *self = (SettingPanel *)lv_event_get_user_data(e);
          lv_obj_t *b = lv_event_get_current_target(e);
          lv_msgbox_close_async(lv_obj_get_parent(lv_obj_get_parent(b)));   // boton > contenido > ventana
          self->wifi_panel.foreground();
        }, LV_EVENT_CLICKED, this);
#endif
        lv_obj_center(mb);
        lv_timer_t *t = lv_timer_create([](lv_timer_t *tm) {
          lv_obj_t *box = (lv_obj_t *)tm->user_data;
          lv_obj_t *tx = lv_msgbox_get_text(box);
          lv_obj_t *br = lv_obj_get_child(lv_msgbox_get_content(box), 1);   // texto, barra, boton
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
          lv_obj_t *net = lv_obj_get_child(lv_msgbox_get_content(box), 2);
          if (net && (pct == -3 || pct == -4)) {   // sin red / con red pero sin internet
            lv_obj_add_flag(br, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(net, LV_OBJ_FLAG_HIDDEN);
          }
        }, 500, mb);
        lv_obj_add_event_cb(mb, [](lv_event_t *e) {
          lv_timer_del((lv_timer_t *)lv_event_get_user_data(e));
        }, LV_EVENT_DELETE, t);
        (void)txt;
      } else {
        spdlog::warn("Failed to update GuppyV. Did not find update script.");
        KUtils::notify_toast("This installation can't update itself (update.sh is missing).", 3000);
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
