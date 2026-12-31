#include "filament_runout_panel.h"
#include "filament_sensors.h"
#include "extruder_panel.h"
#include "state.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cstring>

static const int RUNOUT_LOAD_CHUNK_MM = 10;
static const int RUNOUT_LOAD_FEED = 300;   // mm/min
static const int HEAT_MARGIN = 3;          // C por debajo que ya valen

// LVGL guarda el puntero al mapa. "\n" no cuenta como boton.
static const char *BTNS_RUNNING[] = {"Keep printing", "\n", "Pause", "Cancel print", ""};
static const char *BTNS_PAUSED[]  = {"Load", "Resume", "\n", "Cancel print", ""};
static const char *BTNS_LOADING[] = {"Stop", "Resume", "\n", "Cancel print", ""};
static const char *BTNS_CANCEL[]  = {"Go back", "Cancel print", ""};

// Azul lo que sigue adelante, rojo lo que tira la impresion, gris el resto
static void draw_btn(lv_event_t *e) {
  lv_obj_draw_part_dsc_t *d = lv_event_get_draw_part_dsc(e);
  if (d->part != LV_PART_ITEMS) return;
  const char *t = lv_btnmatrix_get_btn_text(lv_event_get_target(e), d->id);
  if (t == NULL) return;
  const bool go = !strcmp(t, "Keep printing") || !strcmp(t, "Resume");
  const bool bad = !strcmp(t, "Cancel print");
  if (lv_obj_has_state(lv_event_get_target(e), LV_STATE_DISABLED)) {   // pausando o cancelando
    d->rect_dsc->bg_color = lv_color_hex(TC_BTN_NEUTRAL);
    d->label_dsc->color = lv_color_hex(TC_MUTED);
    return;
  }
  d->rect_dsc->bg_color = lv_color_hex(bad ? TC_DANGER_DARK : go ? TC_BTN_PRIMARY2 : TC_BTN_NEUTRAL);
  d->label_dsc->color = lv_color_hex(go || bad ? TC_WHITE : TC_TITLE);
}

static void style_btns(lv_obj_t *box, lv_coord_t h) {
  lv_obj_t *m = lv_msgbox_get_btns(box);
  lv_obj_set_height(m, h);
  lv_obj_set_style_text_font(m, &lv_font_montserrat_14, LV_PART_ITEMS);
  lv_obj_add_event_cb(m, draw_btn, LV_EVENT_DRAW_PART_BEGIN, NULL);
}

FilamentRunoutPanel::FilamentRunoutPanel(KWebSocketClient &websocket_client, std::mutex &lock,
  std::function<bool()> is_prompt_visible)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , is_prompt_visible_fn(std::move(is_prompt_visible))
{
  ws.register_notify_update(this);
  ws.register_method_callback("notify_gcode_response", "FilamentRunoutPanel",
    [this](json &d) { consume(d); });
}

FilamentRunoutPanel::~FilamentRunoutPanel() {
  ws.unregister_notify_update(this);
  close();
}

void FilamentRunoutPanel::init() {
  std::lock_guard<std::mutex> lock(lv_lock);
  close();
  quiet = NO;
  resume_sent = false;   // si Klipper se ha reiniciado, aquella respuesta no llega
  pending_m600_fallback = false;
  FilamentSensors::load();
  auto e = State::get_instance()->get_data("/printer_state/extruder"_json_pointer);
  auto b = State::get_instance()->get_data("/printer_state/heater_bed"_json_pointer);
  json st = json::object();
  if (e.is_object()) st["extruder"] = e;
  if (b.is_object()) st["heater_bed"] = b;
  track_temp(st);
}

/* La temperatura de la impresion se apunta mientras imprime: al pausar, la macro
 * de pausa o idle_timeout la bajan y ya no hay de donde sacarla. */
int FilamentRunoutPanel::print_temp = 0;
int FilamentRunoutPanel::print_bed = 0;
std::atomic<bool> FilamentRunoutPanel::resume_sent{false};
std::function<void()> FilamentRunoutPanel::on_resume_reply;

void FilamentRunoutPanel::track_temp(json &st) {
  if (!st.is_object()) return;
  // is_paused cambia antes que print_stats si la pausa sale del propio archivo
  auto pr = State::get_instance()->get_data("/printer_state/pause_resume/is_paused"_json_pointer);
  const bool printing = KUtils::is_printing() && !KUtils::is_paused() && !(pr.is_boolean() && pr.get<bool>());
  if (printing && st.contains("heater_bed")) {
    auto &b = st["heater_bed"];
    if (b.contains("target") && b["target"].is_number()) print_bed = (int)b["target"].get<double>();
  }
  if (!st.contains("extruder")) return;
  auto &e = st["extruder"];
  if (e.contains("temperature") && e["temperature"].is_number()) nozzle_temp = e["temperature"].get<double>();
  if (e.contains("target") && e["target"].is_number()) {
    nozzle_target = (int)e["target"].get<double>();
    if (nozzle_target > 0 && printing) print_temp = nozzle_target;
  }
}

void FilamentRunoutPanel::resume_print(KWebSocketClient &ws) {
  // Otro RESUME en la cola saldria con la pieza ya imprimiendo: limpiaria la boquilla encima
  if (resume_sent.exchange(true)) {
    KUtils::notify_toast("Already resuming: it is heating.");
    return;
  }
  auto num = [](const char *heater, const char *k) {
    auto v = State::get_instance()->get_data(json::json_pointer(fmt::format("/printer_state/{}/{}", heater, k)));
    return v.is_number() ? v.get<double>() : 0.0;
  };
  std::string g;
  bool wait = false;
  if (print_bed > 0) {     // primero la cama: la boquilla caliente y parada gotea
    if ((int)num("heater_bed", "target") != print_bed) g += fmt::format("M140 S{}\n", print_bed);
    if (num("heater_bed", "temperature") < print_bed - HEAT_MARGIN) {
      g += fmt::format("TEMPERATURE_WAIT SENSOR=heater_bed MINIMUM={}\n", print_bed - HEAT_MARGIN);
      wait = true;
    }
  }
  if (print_temp > 0 && ((int)num("extruder", "target") != print_temp
      || num("extruder", "temperature") < print_temp - HEAT_MARGIN)) {
    g += fmt::format("M109 S{}\n", print_temp);
    wait = true;
  }
  if (wait) KUtils::notify_toast(print_bed > 0
    ? fmt::format("Heating to {} / {} °C, then it resumes.", print_temp, print_bed)
    : fmt::format("Heating to {} °C, then it resumes.", print_temp));
  spdlog::info("resume: nozzle {} bed {}", print_temp, print_bed);
  ws.gcode_script(g + "RESUME", [](json &j) {
    resume_sent = false;   // bien o mal: si sigue en pausa, el boton vuelve
    if (j.contains("error")) spdlog::warn("resume failed: {}", j["error"].dump());
    if (on_resume_reply) on_resume_reply();
  });
}

std::string FilamentRunoutPanel::idle_text() const {
  const FilamentSensor *s = FilamentSensors::first_missing();
  if (s == NULL) return "Filament detected.\nThe print is paused.";
  const std::string where = FilamentSensors::watched() > 1 ? "Sensor: " + s->label + "\n" : "";
  return where + (mode == PAUSED ? "The print is paused." : "The print is still running.");
}

void FilamentRunoutPanel::show(bool klipper_pauses) {
  if (mbox != NULL) return;
  mode = KUtils::is_paused() ? PAUSED : RUNNING;
  pausing = klipper_pauses && mode == RUNNING;
  mbox = lv_msgbox_create(NULL, "No filament", pausing ? "Pausing..." : idle_text().c_str(),
    mode == PAUSED || pausing ? BTNS_PAUSED : BTNS_RUNNING, false);
  KUtils::style_lock_mbox(mbox);
  style_btns(mbox, 100);
  lv_obj_add_event_cb(mbox, [](lv_event_t *e) {
    ((FilamentRunoutPanel *)lv_event_get_user_data(e))->handle_btn();
  }, LV_EVENT_VALUE_CHANGED, this);

  if (pausing) {
    lv_obj_add_state(lv_msgbox_get_btns(mbox), LV_STATE_DISABLED);
    pause_timeout = lv_timer_create([](lv_timer_t *tm) {
      auto *self = (FilamentRunoutPanel *)tm->user_data;
      self->pause_timeout = NULL;   // LVGL borra solo este temporizador
      self->not_paused();
    }, 15000, this);
    lv_timer_set_repeat_count(pause_timeout, 1);
  }

  // el titulo deja sitio a la X
  lv_obj_t *title = ((lv_msgbox_t *)mbox)->title;
  lv_obj_set_style_pad_hor(title, 24, 0);
  lv_obj_t *x = lv_btn_create(mbox);
  lv_obj_add_flag(x, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(x, 36, 36);
  lv_obj_align(x, LV_ALIGN_TOP_RIGHT, 8, -8);
  lv_obj_set_ext_click_area(x, 8);
  lv_obj_set_style_bg_opa(x, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_color(x, lv_color_hex(TC_BTN_NEUTRAL), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(x, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(x, 0, 0);
  lv_obj_set_style_border_width(x, 0, 0);
  lv_obj_set_style_radius(x, 10, 0);
  lv_obj_t *xl = lv_label_create(x);
  lv_label_set_text(xl, LV_SYMBOL_CLOSE);
  lv_obj_set_style_text_font(xl, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(xl, lv_color_hex(TC_TEXT2), 0);
  lv_obj_center(xl);
  lv_obj_add_event_cb(x, [](lv_event_t *e) {
    ((FilamentRunoutPanel *)lv_event_get_user_data(e))->dismiss();
  }, LV_EVENT_CLICKED, this);
}

void FilamentRunoutPanel::not_paused() {
  stop_pause_timeout();
  pausing = false;
  if (mbox != NULL && !KUtils::is_paused())
    lv_btnmatrix_set_map(lv_msgbox_get_btns(mbox), BTNS_RUNNING);
  refresh();
}

void FilamentRunoutPanel::stop_pause_timeout() {
  if (pause_timeout == NULL) return;
  lv_timer_del(pause_timeout);
  pause_timeout = NULL;
}

void FilamentRunoutPanel::close() {
  stop_pause_timeout();
  load_stop = true;      // el siguiente trozo ya no sale
  load_active = false;
  heating = false;
  cancelling = false;
  pausing = false;
  if (cancel_timeout != NULL) {
    lv_timer_del(cancel_timeout);
    cancel_timeout = NULL;
  }
  if (cancel_box != NULL) {
    lv_msgbox_close(cancel_box);
    cancel_box = NULL;
  }
  if (mbox != NULL) {
    lv_msgbox_close(mbox);
    mbox = NULL;
  }
}

void FilamentRunoutPanel::dismiss() {
  quiet = mode == PAUSED || pause_timeout != NULL ? THIS_PAUSE : THIS_PRINT;
  close();
}

void FilamentRunoutPanel::set_mbox_text(const std::string &txt) {
  if (mbox != NULL) lv_label_set_text(lv_msgbox_get_text(mbox), txt.c_str());
}

void FilamentRunoutPanel::refresh() {
  if (mbox == NULL || cancelling) return;
  const Mode now = KUtils::is_paused() ? PAUSED : RUNNING;
  if (now == RUNNING && FilamentSensors::first_missing() == NULL && !pausing) {
    close();             // ha vuelto y nadie ha parado: nada que preguntar
    return;
  }
  if (now != mode) {
    mode = now;
    pausing = false;
    stop_pause_timeout();
    load_active = false;
    heating = false;
    load_stop = true;
    lv_btnmatrix_set_map(lv_msgbox_get_btns(mbox), mode == PAUSED ? BTNS_PAUSED : BTNS_RUNNING);
  }
  if (!pausing) lv_obj_clear_state(lv_msgbox_get_btns(mbox), LV_STATE_DISABLED);
  if (!load_active && !pausing) set_mbox_text(idle_text());
}

void FilamentRunoutPanel::begin_load() {
  load_active = true;
  load_stop = false;
  resume_wanted = false;
  load_remaining_mm = ExtruderPanel::load_mm();   // el engranaje de Load, en Extrude
  lv_btnmatrix_set_map(lv_msgbox_get_btns(mbox), BTNS_LOADING);
  if (print_temp > 0) {
    heat_to_load();
    return;
  }
  // GuppyV arranco con la impresion ya en pausa: la apunta el PAUSE de Mainsail
  set_mbox_text("Loading filament...\nPress Stop to halt.");
  ws.send_jsonrpc("printer.objects.query", {{"objects", {{"gcode_macro RESUME", {"last_extruder_temp"}}}}},
    [this](json &j) {
      std::lock_guard<std::mutex> lock(lv_lock);
      auto t = j["/result/status/gcode_macro RESUME/last_extruder_temp/temp"_json_pointer];
      if (t.is_number()) print_temp = (int)t.get<double>();
      if (print_temp <= 0) print_temp = nozzle_target > 0 ? nozzle_target : ExtruderPanel::load_temp();
      if (!load_active || mbox == NULL) return;
      if (load_stop || print_temp <= 0) {
        finish_load();
        if (print_temp <= 0) set_mbox_text("The hotend is off.\nHeat it in Extrude first.");
        return;
      }
      heat_to_load();
    });
}

void FilamentRunoutPanel::heat_to_load() {
  heat_back = nozzle_target;
  if (nozzle_target != print_temp)
    ws.gcode_script(fmt::format("SET_HEATER_TEMPERATURE HEATER=extruder TARGET={}", print_temp));
  heating = true;
  load_step();
}

/* Sin M109: bloquearia a Klipper y Stop no podria parar nada */
void FilamentRunoutPanel::load_step() {
  if (!heating || mbox == NULL) return;
  if (nozzle_temp < print_temp - HEAT_MARGIN) {
    set_mbox_text(fmt::format("Heating {} / {} °C\nIt loads when ready.", (int)nozzle_temp, print_temp));
    return;
  }
  heating = false;
  set_mbox_text("Loading filament...\nPress Stop to halt.");
  send_load_chunk();
}

void FilamentRunoutPanel::stop_heating(bool restore) {
  if (!heating) return;
  heating = false;
  if (restore && heat_back != print_temp)
    ws.gcode_script(fmt::format("SET_HEATER_TEMPERATURE HEATER=extruder TARGET={}", heat_back));
}

void FilamentRunoutPanel::send_load_chunk() {
  if (!load_active || mbox == NULL) return;
  if (load_stop || load_remaining_mm <= 0) {
    finish_load();
    return;
  }
  int chunk = std::min(RUNOUT_LOAD_CHUNK_MM, load_remaining_mm);
  load_remaining_mm -= chunk;
  // el siguiente trozo sale de esta respuesta: Stop para en un trozo como mucho
  ws.gcode_script(fmt::format("M83\nG1 E{} F{}", chunk, RUNOUT_LOAD_FEED),
    [this](json &j) {
      std::lock_guard<std::mutex> lock(lv_lock);
      if (j.contains("error")) load_stop = true;   // boquilla fria, por ejemplo
      send_load_chunk();
    });
}

void FilamentRunoutPanel::finish_load() {
  load_active = false;
  load_stop = false;
  load_remaining_mm = 0;
  if (mbox == NULL || cancelling) return;
  if (resume_wanted) {
    resume_now();
    return;
  }
  lv_btnmatrix_set_map(lv_msgbox_get_btns(mbox), BTNS_PAUSED);
  set_mbox_text(idle_text());
}

void FilamentRunoutPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  auto &st = j["/params/0"_json_pointer];

  // respuestas de gcode: solo importan esperando a M600
  if (st.is_string()) {
    if (pending_m600_fallback && FilamentSensors::first_missing() != NULL && !is_prompt_visible_fn()
        && st.get<std::string>().rfind("!! ", 0) == 0) {
      pending_m600_fallback = false;
      show();
    }
    return;
  }

  if (pending_m600_fallback && is_prompt_visible_fn()) pending_m600_fallback = false;

  track_temp(st);
  load_step();

  bool runout = false;
  bool pauses = false;
  const bool changed = FilamentSensors::apply(st, runout, pauses);
  if (!changed && !(st.is_object() && st.contains("print_stats"))) return;

  if (!KUtils::is_printing()) {   // ni imprimiendo ni en pausa
    print_temp = print_bed = 0;
    quiet = NO;
    pending_m600_fallback = false;
    close();
    return;
  }
  if (quiet == THIS_PAUSE && !KUtils::is_paused()) quiet = NO;
  if (FilamentSensors::first_missing() == NULL) pending_m600_fallback = false;

  if (runout && quiet == NO && mbox == NULL) {
    auto mmu = State::get_instance()->get_data("/printer_state/mmu/enabled"_json_pointer);
    if (mmu.is_boolean() && mmu.get<bool>()) return;
    if (!pauses && FilamentSensors::pause_wanted() && !KUtils::is_paused()) {
      spdlog::info("filament runout: pausing the print");
      show(true);
      ws.send_jsonrpc("printer.print.pause", [this](json &r) {
        if (!r.contains("error")) return;
        std::lock_guard<std::mutex> lock(lv_lock);
        if (pausing) not_paused();
      });
    } else if (has_m600_macro) pending_m600_fallback = true;
    else show(pauses);
    return;
  }
  refresh();
}

void FilamentRunoutPanel::handle_btn() {
  if (mbox == NULL || cancelling) return;
  const char *t = lv_msgbox_get_active_btn_text(mbox);
  if (t == NULL) return;
  const std::string b = t;
  if (b == "Keep printing") {
    dismiss();
  } else if (b == "Pause") {
    if (pausing) return;
    pausing = true;
    set_mbox_text("Pausing...");
    lv_obj_add_state(lv_msgbox_get_btns(mbox), LV_STATE_DISABLED);
    ws.send_jsonrpc("printer.print.pause", [this](json &j) {
      if (!j.contains("error")) return;
      std::lock_guard<std::mutex> lock(lv_lock);
      pausing = false;
      refresh();
    });
  } else if (b == "Load") {
    begin_load();
  } else if (b == "Stop") {
    if (heating) {
      stop_heating(true);
      finish_load();
      return;
    }
    load_stop = true;
    set_mbox_text("Stopping load...");
  } else if (b == "Resume") {
    if (heating) {
      stop_heating(false);
      finish_load();
    }
    if (load_active) {
      load_stop = true;
      resume_wanted = true;
      set_mbox_text("Stopping load, then it resumes...");
      return;
    }
    resume_now();
  } else if (b == "Cancel print") {
    ask_cancel();
  }
}

void FilamentRunoutPanel::resume_now() {
  resume_wanted = false;
  // sin filamento segun el sensor: el usuario sabe mas, no se vuelve a avisar. Con
  // filamento, si el sensor parpadea mientras calienta tampoco: ya ha dicho que siga
  quiet = FilamentSensors::first_missing() != NULL ? THIS_PRINT : THIS_PAUSE;
  resume_print(ws);
  close();
}

void FilamentRunoutPanel::ask_cancel() {
  if (cancel_box != NULL) return;
  cancel_box = lv_msgbox_create(NULL, "Cancel the print?", "It can't be resumed afterwards.", BTNS_CANCEL, false);
  KUtils::style_lock_mbox(cancel_box);
  style_btns(cancel_box, 48);
  lv_obj_add_event_cb(cancel_box, [](lv_event_t *e) {
    auto *self = (FilamentRunoutPanel *)lv_event_get_user_data(e);
    const uint16_t id = lv_msgbox_get_active_btn(self->cancel_box);
    if (id == LV_BTNMATRIX_BTN_NONE) return;
    lv_msgbox_close(self->cancel_box);
    self->cancel_box = NULL;
    if (id == 1) self->cancel_print();
  }, LV_EVENT_VALUE_CHANGED, this);
}

void FilamentRunoutPanel::cancel_print() {
  if (mbox == NULL) return;
  stop_heating(false);
  load_stop = true;
  cancelling = true;
  ws.gcode_script("CANCEL_PRINT");
  set_mbox_text("Cancelling print...");
  lv_obj_add_state(lv_msgbox_get_btns(mbox), LV_STATE_DISABLED);
  cancel_timeout = lv_timer_create([](lv_timer_t *tm) {
    auto *self = (FilamentRunoutPanel *)tm->user_data;
    self->cancel_timeout = NULL;   // LVGL borra solo este temporizador
    self->close();
  }, 10000, this);
  lv_timer_set_repeat_count(cancel_timeout, 1);
}
