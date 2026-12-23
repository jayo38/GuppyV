#include "power_panel.h"
#include "theme_colors.h"
#include "utils.h"
#include "portrait_ui.h"
#include "spdlog/spdlog.h"

#include <map>
#include <fstream>

LV_IMG_DECLARE(back);

PowerPanel::PowerPanel(KWebSocketClient &websocket_client, std::mutex &l)
  : ws(websocket_client)
  , lv_lock(l)
  , cont(lv_obj_create(lv_scr_act()))
  , back_btn(cont, &back, "Back", &PowerPanel::_handle_callback, this)
{
  lv_obj_move_background(cont);
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  if (ui::modern()) {
    lv_obj_set_style_pad_all(cont, 8, 0);
    lv_obj_set_style_pad_row(cont, 8, 0);
    lv_obj_set_style_border_width(cont, 0, 0);
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    pui_title(cont, LV_SYMBOL_CHARGE "  Power Settings");
    list = pui_list(cont);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    build_recovery_section();
    build_host_section();
    if (ui::landscape()) {
      lv_obj_set_flex_flow(list, LV_FLEX_FLOW_ROW_WRAP);
      lv_obj_set_style_pad_column(list, 8, 0);
      for (uint32_t i = 0; i < lv_obj_get_child_cnt(list); i++) {
        lv_obj_set_width(lv_obj_get_child(list, i), LV_PCT(49));
        lv_obj_set_style_min_height(lv_obj_get_child(list, i), 100, 0);
      }
    }
    pui_back(back_btn);
#ifdef SIMULATOR
    { json d1 = {{"device", "Printer PSU"}, {"status", "on"}};
      json d2 = {{"device", "Chamber light"}, {"status", "off"}};
      create_device(d1); create_device(d2); }
#endif
    return;
  }

  // Power-loss recovery sits at the top, above the power-device toggles.
  build_recovery_section();
  build_host_section();

  lv_obj_add_flag(back_btn.get_container(), LV_OBJ_FLAG_FLOATING);
  lv_obj_align(back_btn.get_container(), LV_ALIGN_BOTTOM_RIGHT, 0, 0);
}

void PowerPanel::build_recovery_section() {
  const bool portrait = ui::modern();
  recovery_cont = lv_obj_create(portrait ? list : cont);
  lv_obj_set_size(recovery_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(recovery_cont, 4, 0);
  lv_obj_set_flex_flow(recovery_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(recovery_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_clear_flag(recovery_cont, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *heading = lv_label_create(recovery_cont);
  lv_label_set_text(heading, LV_SYMBOL_CHARGE " Power Loss Recovery");
  if (portrait) {
    pui_card_style(recovery_cont);
    lv_obj_set_style_pad_all(recovery_cont, 10, 0);
    lv_obj_set_style_pad_row(recovery_cont, 6, 0);
    lv_obj_set_style_text_font(heading, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(TC_WHITE), 0);
  }

  recovery_status = lv_label_create(recovery_cont);
  lv_obj_set_width(recovery_status, LV_PCT(100));
  lv_label_set_long_mode(recovery_status, LV_LABEL_LONG_WRAP);
  lv_label_set_text(recovery_status, "No interrupted print");
  if (portrait) {
    lv_obj_set_style_text_font(recovery_status, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(recovery_status, lv_color_hex(TC_TEXT2), 0);
  }

  lv_obj_t *btn_row = lv_obj_create(recovery_cont);
  lv_obj_set_size(btn_row, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(btn_row, 0, 0);
  lv_obj_set_style_pad_column(btn_row, 8, 0);
  lv_obj_set_flex_flow(btn_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(btn_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(btn_row, LV_OBJ_FLAG_SCROLLABLE);

  recovery_resume_btn = lv_btn_create(btn_row);
  lv_obj_t *rl = lv_label_create(recovery_resume_btn);
  lv_label_set_text(rl, LV_SYMBOL_PLAY " Resume Print");
  lv_obj_center(rl);
  lv_obj_add_event_cb(recovery_resume_btn, &PowerPanel::_handle_callback, LV_EVENT_CLICKED, this);
  if (portrait) {
    lv_obj_set_style_bg_color(recovery_resume_btn, lv_color_hex(TC_OK_BG), 0);
    lv_obj_set_style_radius(recovery_resume_btn, 12, 0);
  }

  recovery_dismiss_btn = lv_btn_create(btn_row);
  lv_obj_t *dl = lv_label_create(recovery_dismiss_btn);
  lv_label_set_text(dl, LV_SYMBOL_CLOSE " Dismiss");
  lv_obj_center(dl);
  lv_obj_add_event_cb(recovery_dismiss_btn, &PowerPanel::_handle_callback, LV_EVENT_CLICKED, this);
  if (portrait) {
    lv_obj_set_style_bg_color(recovery_dismiss_btn, lv_color_hex(TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_radius(recovery_dismiss_btn, 12, 0);
  }

  // Hidden until refresh_recovery() finds a recoverable print.
  lv_obj_add_flag(recovery_resume_btn, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(recovery_dismiss_btn, LV_OBJ_FLAG_HIDDEN);
}

/* Reiniciar o apagar la placa (no la impresora entera) como es debido: cortar
 * la corriente sin apagar puede estropear la tarjeta o el pendrive. */
void PowerPanel::build_host_section() {
  lv_obj_t *card = pui_card(ui::modern() ? list : cont);
  pui_label(card, LV_SYMBOL_POWER "  Printer Computer", &lv_font_montserrat_16, TC_WHITE);
  lv_obj_t *row = pui_row(card);
  for (int off = 0; off < 2; off++) {
    lv_obj_t *b = lv_btn_create(row);
    lv_obj_set_height(b, 42);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(off ? TC_DANGER_DARK : TC_BTN_NEUTRAL), 0);
    lv_obj_t *l = pui_label(b, off ? "Shut down" : "Reboot", &lv_font_montserrat_14, TC_TITLE);
    if (off) lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, off
      ? [](lv_event_t *e) { ((PowerPanel *)lv_event_get_user_data(e))->host_action(true); }
      : [](lv_event_t *e) { ((PowerPanel *)lv_event_get_user_data(e))->host_action(false); },
      LV_EVENT_CLICKED, this);
  }
}

void PowerPanel::host_action(bool shutdown) {
  std::string msg = shutdown ? "Shut down the printer's computer?" : "Reboot the printer's computer?";
  if (KUtils::is_printing()) msg += "\n\nThis will stop the print!";
  KUtils::confirm(msg, [this, shutdown]() {
    ws.send_jsonrpc(shutdown ? "machine.shutdown" : "machine.reboot");
    KUtils::notify_toast(shutdown ? "Shutting down..." : "Rebooting...", 4000);
  });
}

void PowerPanel::refresh_recovery() {
  if (recovery_cont == nullptr) {
    return;
  }
  auto show = [this](const std::string &txt, bool actions) {
    lv_label_set_text(recovery_status, txt.c_str());
    if (actions) {
      lv_obj_clear_flag(recovery_resume_btn, LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(recovery_dismiss_btn, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(recovery_resume_btn, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(recovery_dismiss_btn, LV_OBJ_FLAG_HIDDEN);
    }
  };
  if (KUtils::is_printing()) {
    show("A print is running. If power is lost, reopen this screen to resume.", false);
    return;
  }
  // Klipper side: recuperacion.cfg keeps the data in the _PLR_DATOS macro
  // (activo = 1 when a print was cut by a power loss).
  json params = {{"objects", {{"gcode_macro _PLR_DATOS", json::array({"activo", "archivo", "z"})}}}};
  ws.send_jsonrpc("printer.objects.query", params, [this, show](json &j) {
    std::lock_guard<std::mutex> lock(lv_lock);
    if (recovery_cont == nullptr) return;
    try {
      auto &st = j["result"]["status"];
      if (!st.contains("gcode_macro _PLR_DATOS")) {
        show("Recovery is not installed on the printer (recuperacion.cfg).", false);
        return;
      }
      auto &d = st["gcode_macro _PLR_DATOS"];
      bool active = d.contains("activo") && d["activo"].is_number() && d["activo"].template get<int>() != 0;
      if (!active) {
        recovery_relpath = "";
        show("No interrupted print to recover.", false);
        return;
      }
      std::string name = d.contains("archivo") && d["archivo"].is_string() ? d["archivo"].template get<std::string>() : "?";
      std::string zs;
      if (d.contains("z") && d["z"].is_number()) {
        char buf[32];
        snprintf(buf, sizeof(buf), "  (Z %.2f)", d["z"].template get<double>());
        zs = buf;
      }
      recovery_relpath = name;
      show("Interrupted print: " + name + zs + "\nDon't move the head. Resume heats up, waits, lifts, homes X/Y and continues.", true);
    } catch (...) {
      show("Could not read the recovery state.", false);
    }
  });
}

PowerPanel::~PowerPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }

  devices.clear();
}

void PowerPanel::create_device(json &j) {
  std::string name = j["device"].template get<std::string>();

  lv_obj_t *power_device_toggle;
  auto entry = devices.find(name);
  if (entry == devices.end()) {
    const bool portrait = ui::modern();
    lv_obj_t *power_device_toggle_cont = lv_obj_create(portrait ? list : cont);
    lv_obj_set_size(power_device_toggle_cont, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(power_device_toggle_cont, 0, 0);
    if (portrait) {
      pui_card_style(power_device_toggle_cont);
      lv_obj_set_style_pad_all(power_device_toggle_cont, 12, 0);
      lv_obj_set_height(power_device_toggle_cont, 56);
      if (ui::landscape()) lv_obj_set_width(power_device_toggle_cont, LV_PCT(49));
    }

    lv_obj_t *l = lv_label_create(power_device_toggle_cont);
    lv_label_set_text(l, name.c_str());
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    if (portrait) {
      lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
      lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
      lv_obj_set_width(l, LV_PCT(74));
    }

    power_device_toggle = lv_switch_create(power_device_toggle_cont);
    if (portrait) lv_obj_set_size(power_device_toggle, 48, 26);
    lv_obj_align(power_device_toggle, LV_ALIGN_RIGHT_MID, 0, 0);

    lv_obj_add_event_cb(power_device_toggle, &PowerPanel::_handle_callback,
	        LV_EVENT_VALUE_CHANGED, this);

    devices.insert({name, power_device_toggle});
  } else {
    power_device_toggle = entry->second;
  }
  
  std::string status = j["status"].template get<std::string>();
  spdlog::debug("Fetched initial status for power device {}: {}", name, status);
  
  if (status == "on") {
    lv_obj_add_state(power_device_toggle, LV_STATE_CHECKED);
  } else {
    lv_obj_clear_state(power_device_toggle, LV_STATE_CHECKED);
  }
}

void PowerPanel::create_devices(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);

  if (j.contains("result")) {
    json result = j["result"];
    if (result.contains("devices")) {
      json devices = result["devices"];
      for (auto &device : devices.items()) {
        create_device(device.value());
      }
    }
  }
}

void PowerPanel::handle_device_callback(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);

  if (j.contains("result")) {
    json result = j["result"];
    for (auto &device : result.items()) {
      auto entry = devices.find(device.key());
      if (entry != devices.end()) {
        std::string new_status = device.value();

        spdlog::debug("Fetched new status for power device {}: {}", entry->first, new_status);

        if (new_status == "on") {
          lv_obj_add_state(entry->second, LV_STATE_CHECKED);
        } else {
          lv_obj_clear_state(entry->second, LV_STATE_CHECKED);
        }
      }
    }
  }
}

void PowerPanel::foreground() {
  lv_obj_move_foreground(cont);

  // Re-check for a recoverable print each time the screen is opened.
  refresh_recovery();

  json params;
  for (auto &device : devices) {
    params[device.first] = 0; // value is ignored by moonraker
  }
  ws.send_jsonrpc("machine.device_power.status", params, [this](json& j) {
    this->handle_device_callback(j);
  });
}

void PowerPanel::handle_callback(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);
    if (btn == back_btn.get_container()) {
      lv_obj_move_background(cont);
    } else if (btn == recovery_resume_btn) {
      if (!recovery_relpath.empty()) {
        ws.gcode_script("PLR_REANUDAR");
        KUtils::notify_toast("Resuming print after power loss...", 2500);
        lv_label_set_text(recovery_status, "Resuming...");
        lv_obj_add_flag(recovery_resume_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(recovery_dismiss_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_background(cont);
      }
    } else if (btn == recovery_dismiss_btn) {
      ws.gcode_script("PLR_DESCARTAR");
      recovery_relpath = "";
      lv_label_set_text(recovery_status, "No interrupted print to recover.");
      lv_obj_add_flag(recovery_resume_btn, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(recovery_dismiss_btn, LV_OBJ_FLAG_HIDDEN);
    }
  } else if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
    lv_obj_t *obj = lv_event_get_target(e);
    for (auto &device : devices) {
      if (obj == device.second) {
        bool turnOn = lv_obj_has_state(device.second, LV_STATE_CHECKED);
        std::string status = turnOn ? "on" : "off";

        spdlog::debug("Turning power device {} {}", device.first, status);

        json params;
        params["device"] = device.first;
        params["action"] = status;
        ws.send_jsonrpc("machine.device_power.post_device", params, [this](json& j) {
          this->handle_device_callback(j);
        });
	      break;
      }
    }
  }
}
