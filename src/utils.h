#ifndef __K_UTILS_H__
#define __K_UTILS_H__

#include "hv/json.hpp"
#include "lvgl/lvgl.h"
#include <vector>
#include <map>
#include <functional>
#include <algorithm>
#include <utility>

using json = nlohmann::json;

class KWebSocketClient;

namespace KUtils {
  // Kobra 3: pantalla girada a vertical (display_rotate 1/3)
  inline bool is_portrait() { return lv_disp_get_hor_res(NULL) < lv_disp_get_ver_res(NULL); }

  bool is_homed();
  // Actionable "Homing required" modal (Home / Cancel); the Home button sends
  // G28. Shared by the notification manager (on a Klipper "Must home axis first"
  // error) and by panels that guard a homing-dependent action before sending it.
  // Self-deduping: a second call while one is open is a no-op.
  void show_homing_prompt(KWebSocketClient &ws);
  // True while a print job is active (printing or paused). Panels that move axes,
  // home, or run calibration must not act in this state.
  bool is_printing();
  // True only while the print is paused. When paused the toolhead is parked, so
  // jogging/extruding (filament runout, manual M600 colour change) is safe and
  // we let Homing/Extrude through.
  bool is_paused();
  // Modal "Unavailable while printing" notice (single OK button).
  void notify_locked();
  // Transient, auto-dismissing message (no buttons). Used for non-blocking
  // feedback like "Heating, press again when ready".
  // pantalla de emergencia abierta: cierra los avisos sueltos y calla los de Klipper; con lv_lock
  void set_printer_stopped(bool on);
  bool is_printer_stopped();
  void notify_toast(const std::string &msg, uint32_t timeout_ms = 1800);
  // Runs cb immediately when idle; while printing, shows a Confirm/Cancel modal
  // and only runs cb if the user confirms the override.
  lv_obj_t *confirm(const std::string &msg, const std::function<void()> &cb);  // pregunta siempre
  void restart_guppy();
  // shortcuts: añade abajo Firmware Restart y Restart GuppyV (nunca con una impresion a medias)
  void emergency_stop(KWebSocketClient &ws, bool shortcuts = false);  // pregunta segun Prompt Emergency Stop
  void confirm_if_printing(const std::string &msg, const std::function<void()> &cb);
  // Sitio del boton Print en Home: true = abajo del todo, false = bajo las
  // temperaturas. Se elige en Ajustes para cada orientacion; si no, vertical
  // arriba y horizontal abajo.
  bool print_below();
  void set_print_below(bool below);
  void on_print_below_changed(const std::function<void()> &cb);
  bool is_running_local();
  // Nombre de la impresora: el de Mainsail o Fluidd, si no el del equipo y si
  // no el de guppyconfig.json.
  std::string printer_name();
  std::string get_root_path(const std::string root_name);

  // ---- Shared dialog look ----------------------------------------------------
  // One definition of the app's modal look so every popup matches and can't
  // drift. Custom dialogs (their own overlay + box) use the first three; the
  // last styles an LVGL lv_msgbox to the same card look. Sizes/alignment stay
  // per-dialog; these set only the shared visuals (dim backdrop, rounded grey
  // bordered card, montserrat_14 title).
  void style_dialog_overlay(lv_obj_t *overlay);  // full-screen dim backdrop
  void style_dialog_box(lv_obj_t *box);          // the centered card
  void style_dialog_title(lv_obj_t *title);      // top-aligned header label
  void style_dialog_msgbox(lv_obj_t *mbox);      // card look for an lv_msgbox
  // Full modal look for an lv_msgbox: card + centered body + floating, centered
  // button row (btns_pct = button-row width). Matches the print-lock dialogs.
  void style_lock_mbox(lv_obj_t *mbox);

  // path, width
  std::pair<std::string, std::pair<size_t, size_t>> get_thumbnail(const std::string &gcode_file, json &j);

  std::string download_file(const std::string &root,
    const std::string &fname,
    const std::string &dest);

  std::vector<std::string> get_interfaces();
  std::string interface_ip(const std::string &interface);
  std::string get_wifi_interface();
  std::string gateway_ip(const std::string &iface);
  bool gateway_in_arp(const std::string &gw_ip);

  template <typename Out>
  void split(const std::string &s, char delim, Out result);

  std::vector<std::string> split(const std::string &s, char delim);

  std::string get_obj_name(const std::string &id);
  std::string to_title(std::string s);
  // Friendly display name for a fan object key (e.g. "output_pin fan0" ->
  // "Part Cooling Fan", "heater_fan nozzle_fan" -> "Hotend Fan").
  std::string fan_display_name(const std::string &key);
  std::string eta_string(int64_t s);
  size_t bytes_to_mb(size_t s);

  // Backlight helpers. Scan /sys/class/backlight/ on first call; pick the first
  // device. backlight_max() returns 0 if no device is found, in which case the
  // callers should hide the brightness UI and skip writes. backlight_set() is
  // a no-op when no device is available (or in SIMULATOR builds where it just
  // caches the value for the sysinfo slider to read back).
  int backlight_max();
  int backlight_get();
  void backlight_set(int value);

  // WiFi power-save. on=true disables NIC power-save (Broadcom `wl PM 0`) for
  // lower/steadier latency; on=false restores fast power-save (`wl PM 2`).
  // Shells out to /usr/bin/wl; a harmless no-op when that tool is absent
  // (non-Broadcom hardware / simulator). Returns true if the command was run.
  bool set_wifi_low_latency(bool on);

  // Runs `cmd` via popen (stdout+stderr combined into one stream) and blocks
  // until it exits, returning {exit_code, combined_output}. Blocking - the
  // only precedent for shelling out in this codebase (set_wifi_low_latency,
  // set_bluetooth_running) is fire-and-forget system() with no output
  // capture, so callers on the LVGL thread must run this on a background
  // std::thread and re-acquire their panel's lv_lock before touching any
  // LVGL object with the result (see wifi_panel.cpp's wait_for_connectivity
  // for the established pattern).
  std::pair<int, std::string> exec_capture(const std::string &cmd);

  template<typename T, typename U> void sort_map_values(std::map<T, U> v,
    std::vector<U> &out_vect,
    std::function<bool(U &, U &)> sorter) {
    for (auto &el : v) {
      out_vect.push_back(el.second);
    }

    std::sort(out_vect.begin(), out_vect.end(), sorter);
  };

  std::map<std::string, std::map<std::string, std::string>> parse_macros(json &m);

};

#endif // __K_UTILS_H__
