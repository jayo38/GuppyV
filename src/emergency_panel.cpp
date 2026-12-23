#include "emergency_panel.h"
#include "portrait_ui.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <cstdlib>
#include <cstring>

LV_IMG_DECLARE(emergency);

static const uint32_t POLL_MS = 2000;
static const uint32_t DOWN_MS = 20000;        // un reinicio normal no llega a tanto
static const uint32_t BUSY_MIN_MS = 5000;     // Klipper tarda en soltar el estado viejo
static const uint32_t BUSY_MAX_MS = 60000;

EmergencyPanel::EmergencyPanel(KWebSocketClient &c, MainPanel &mp, InitPanel &ip, NotificationManager &nm)
  : ws(c), main_panel(mp), init_panel(ip), notices(nm) {
  ws.register_method_callback("notify_klippy_ready", "EmergencyPanel", [this](json &) { set(READY); });
  ws.register_method_callback("notify_klippy_disconnected", "EmergencyPanel", [this](json &) { set(DOWN); });
  ws.register_method_callback("notify_klippy_shutdown", "EmergencyPanel", [this](json &) { set(SHUTDOWN); });
  ws.register_method_callback("notify_status_update", "EmergencyPanel", [this](json &j) {
    if (!j.contains("params") || !j["params"].is_array() || j["params"].empty()) return;
    auto &p = j["params"][0];
    if (!p.is_object() || !p.contains("webhooks")) return;
    const St s = parse(p["webhooks"].value("state", ""));
    if (s == SHUTDOWN || s == FAILED) set(s, p["webhooks"].value("state_message", ""));
  });
#ifdef SIMULATOR
  const char *k = getenv("GUPPY_SIM_KLIPPY");
  st = parse(k ? k : "ready");
  if (st == SHUTDOWN) msg = "Shutdown due to webhooks request\nOnce the underlying issue is corrected, use the\n\"FIRMWARE_RESTART\" command";
  if (getenv("GUPPY_SIM_KLIPPY_MSG")) msg = "MCU 'EBB42' shutdown: Timer too close\nThis often indicates the host computer is overloaded. Check\nfor other processes consuming excessive CPU time, high swap\nusage, disk errors, overheating, unstable voltage, or similar\nsystem problems on the host computer.\nOnce the underlying issue is corrected, use the";
  if (st == FAILED) msg = "Option 'step_pin' in section 'stepper_x' must be specified\n\nOnce the underlying issue is corrected, use the \"RESTART\"\ncommand to reload the config and restart the host software.\nPrinter is halted";
#endif
  lv_timer_create([](lv_timer_t *t) { ((EmergencyPanel *)t->user_data)->tick(); }, 500, this);
}

EmergencyPanel::St EmergencyPanel::parse(const std::string &s) {
  if (s == "ready") return READY;
  if (s == "startup") return STARTUP;
  if (s == "shutdown") return SHUTDOWN;
  if (s == "error") return FAILED;
  if (s == "disconnected") return DOWN;
  return UNKNOWN;
}

void EmergencyPanel::set(St s, const std::string &message) {
  std::lock_guard<std::mutex> g(m);
  gen++;
  if (s != st || !message.empty()) msg = message;
  st = s;
}

/* Moonraker no avisa si Klipper arranca con un error: hay que preguntarle. */
void EmergencyPanel::poll() {
#ifndef SIMULATOR
  uint32_t g0;
  { std::lock_guard<std::mutex> g(m); g0 = gen; }
  auto apply = [this, g0](St s, const std::string &message) {
    std::lock_guard<std::mutex> g(m);
    if (gen != g0) return;   // ha llegado un aviso mas nuevo
    if (s != st || !message.empty()) msg = message;
    st = s;
  };
  ws.send_jsonrpc("server.info", [this, apply](json &j) {
    if (!j.contains("result") || !j["result"].is_object()) return;
    const St s = parse(j["result"].value("klippy_state", ""));
    if (s != SHUTDOWN && s != FAILED) return apply(s, "");
    ws.send_jsonrpc("printer.info", [apply, s](json &i) {
      std::string text;
      if (i.contains("result") && i["result"].is_object()) text = i["result"].value("state_message", "");
      apply(s, text);
    });
  });
#endif
}

void EmergencyPanel::restart(bool firmware) {
  bool down;
  {
    std::lock_guard<std::mutex> g(m);
    if (busy) return;
    busy = true;
    down = st == DOWN;
  }
  busy_at = lv_tick_get();
  auto done = [this](json &j) {
    if (!j.contains("error")) return;
    std::string why = "Couldn't restart Klipper.";
    if (j["error"].is_object() && j["error"].contains("message") && j["error"]["message"].is_string())
      why += "\n" + j["error"]["message"].template get<std::string>();
    std::lock_guard<std::mutex> g(m);
    busy = false;
    failure = why;
  };
  // sin Klipper en marcha no hay a quien pedirle el reinicio: se arranca su servicio
  if (down) ws.send_jsonrpc("machine.services.restart", json{{"service", "klipper"}}, done);
  else ws.send_jsonrpc(firmware ? "printer.firmware_restart" : "printer.restart", done);
}

/* El texto de Klipper sin la coletilla de los comandos que hay que escribir */
static std::string tidy(std::string s) {
  if (s.find("webhooks request") != std::string::npos || s.find("M112") != std::string::npos)
    return "Emergency stop pressed.\nHeaters and motors are off.";
  for (const char *cut : {"Once the underlying issue", "Printer is shutdown", "Printer is halted"}) {
    const size_t p = s.find(cut);
    if (p != std::string::npos) s.erase(p);
  }
  while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
  return s;
}

static lv_obj_t *add_btn(lv_obj_t *parent, const char *txt, const lv_font_t *font, bool primary,
                         lv_event_cb_t cb, void *user, lv_obj_t **label = NULL) {
  lv_obj_t *b = lv_btn_create(parent);
  lv_obj_set_style_radius(b, 14, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 4, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(primary ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL), 0);
  lv_obj_t *l = pui_label(b, txt, font, TC_TITLE);
  if (primary) lv_obj_set_style_text_color(l, lv_color_white(), 0);
  lv_obj_center(l);
  if (label) *label = l;
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  return b;
}

void EmergencyPanel::open() {
  spdlog::info("emergency screen on");
  lv_disp_trig_activity(NULL);   // si la pantalla dormia, se enciende
  init_panel.set_quiet(true);
  notices.set_muted(true);
  KUtils::set_printer_stopped(true);
  main_panel.set_emergency(true);

  const bool land = ui::landscape();
  cont = lv_obj_create(main_panel.get_home_tab());
  lv_obj_add_flag(cont, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_align(cont, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_radius(cont, 0, 0);
  lv_obj_set_style_border_width(cont, 0, 0);
  lv_obj_set_style_bg_color(cont, lv_color_hex(TC_BG), 0);
  lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(cont, 10, 0);
  lv_obj_set_style_pad_row(cont, 10, 0);
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);

  lv_obj_t *head = pui_row(cont);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t *ic = lv_img_create(head);
  lv_img_set_src(ic, &emergency);
  lv_obj_set_style_img_recolor(ic, lv_color_hex(TC_DANGER), 0);
  lv_obj_set_style_img_recolor_opa(ic, LV_OPA_COVER, 0);
  title = pui_label(head, "", &lv_font_montserrat_20, TC_DANGER);

  lv_obj_t *card = pui_card(cont, TC_DANGER);
  lv_obj_set_flex_grow(card, 1);
  lv_obj_set_style_pad_all(card, 12, 0);
  lv_obj_add_flag(card, LV_OBJ_FLAG_SCROLLABLE);   // los errores largos se leen desplazando
  lv_obj_set_scroll_dir(card, LV_DIR_VER);
  text = pui_label(card, "", land && ui::width() >= 480 ? &lv_font_montserrat_16 : &lv_font_montserrat_14, TC_TITLE);
  lv_obj_set_width(text, LV_PCT(100));
  lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);

  main_btn = add_btn(cont, "", &lv_font_montserrat_20, true,
    [](lv_event_t *e) { ((EmergencyPanel *)lv_event_get_user_data(e))->restart(true); }, this, &main_lbl);
  lv_obj_set_size(main_btn, LV_PCT(100), land ? 60 : 76);

  lv_obj_t *row = pui_row(cont);
  klipper_btn = add_btn(row, "Restart Klipper", &lv_font_montserrat_14, false,
    [](lv_event_t *e) { ((EmergencyPanel *)lv_event_get_user_data(e))->restart(false); }, this);
  lv_obj_t *power = add_btn(row, LV_SYMBOL_POWER "  Power", &lv_font_montserrat_14, false,
    [](lv_event_t *e) {
      ((EmergencyPanel *)lv_event_get_user_data(e))->main_panel.get_tune_panel().get_power_panel().foreground();
    }, this);
  for (lv_obj_t *b : {klipper_btn, power}) {
    lv_obj_set_size(b, 10, 46);
    lv_obj_set_flex_grow(b, b == power ? 2 : 3);
  }

  lv_obj_t *hint = pui_label(cont, land ? "Settings and Console still work." : "Settings, Wi-Fi and Console still work.",
                             &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(hint, LV_PCT(100));
  lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
}

void EmergencyPanel::close(bool ready) {
  if (cont == NULL) return;
  spdlog::info("emergency screen off, ready={}", ready);
  lv_obj_del(cont);
  cont = NULL;
  main_panel.set_emergency(false);
  notices.set_muted(false);
  KUtils::set_printer_stopped(false);
  init_panel.set_quiet(false);
}

static void put(lv_obj_t *l, const char *t) {   // cada set_text redibuja
  if (strcmp(lv_label_get_text(l), t) != 0) lv_label_set_text(l, t);
}

void EmergencyPanel::refresh(St s, const std::string &message, bool working) {
  const char *t = "Printer stopped";
  std::string body = tidy(message);
  if (s == FAILED) t = "Klipper error";
  else if (s == DOWN) t = "Klipper is off";
  if (working || s == STARTUP || s == UNKNOWN) {
    t = "Restarting...";
    body = "Waiting for Klipper to be ready.\nHome comes back by itself.";
  } else if (s == DOWN) body = "Klipper is not running.";
  else if (body.empty()) body = "Klipper stopped. No reason given.";
  put(title, t);
  put(text, body.c_str());
  put(main_lbl, working ? "Restarting..." : s == DOWN ? "Start Klipper" : LV_SYMBOL_REFRESH "  Restart Firmware");
  for (lv_obj_t *b : {main_btn, klipper_btn}) {
    if (working) lv_obj_add_state(b, LV_STATE_DISABLED);
    else         lv_obj_clear_state(b, LV_STATE_DISABLED);
  }
  if (s == DOWN) lv_obj_add_flag(klipper_btn, LV_OBJ_FLAG_HIDDEN);
  else           lv_obj_clear_flag(klipper_btn, LV_OBJ_FLAG_HIDDEN);
}

void EmergencyPanel::tick() {
  if (!ws.is_online()) {   // sin Moonraker ya avisa InitPanel
    { std::lock_guard<std::mutex> g(m); st = UNKNOWN; gen++; msg.clear(); busy = false; }
    is_down = false;
    last_poll = 0;
    close(false);
    return;
  }
  St s;
  std::string message, fail;
  bool working;
  {
    std::lock_guard<std::mutex> g(m);
    if (busy) {
      const uint32_t ms = lv_tick_elaps(busy_at);
      if (ms > BUSY_MAX_MS || (ms > BUSY_MIN_MS && (st == SHUTDOWN || st == FAILED))) busy = false;
    }
    if (st == READY) busy = false;
    s = st; message = msg; working = busy;
    fail.swap(failure);
  }
  if (s != READY && (last_poll == 0 || lv_tick_elaps(last_poll) >= POLL_MS)) {
    last_poll = lv_tick_get() | 1;
    poll();
  }
  if (s != DOWN) is_down = false;
  else if (!is_down) { is_down = true; down_at = lv_tick_get(); }

  if (s == READY) { close(true); return; }
  if (cont == NULL) {
    const bool want = s == SHUTDOWN || s == FAILED || (s == DOWN && lv_tick_elaps(down_at) >= DOWN_MS);
    if (!want) return;
    open();
  }
  // recien desconectado casi siempre es un reinicio en marcha
  refresh(s, message, working || (s == DOWN && lv_tick_elaps(down_at) < DOWN_MS));
  if (!fail.empty()) KUtils::notify_toast(fail, 4000);
}
