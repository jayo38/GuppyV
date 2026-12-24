#include "z_save.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <atomic>
#include <cstdlib>

namespace ZSave {

static std::atomic<double> screen_total{0.0};

static json setting(const std::string &path) {
  return State::get_instance()->get_data(json::json_pointer("/printer_state/configfile/settings/" + path));
}

double current() {
  auto v = State::get_instance()->get_data("/printer_state/gcode_move/homing_origin/2"_json_pointer);
  return v.is_number() ? v.template get<double>() : 0.0;
}

bool auto_saved() {
  // Klipper pasa a minusculas las secciones de "settings"
  auto g = setting("gcode_macro set_gcode_offset/gcode");
  return g.is_string() && g.template get<std::string>().find("SAVE_VARIABLE") != std::string::npos;
}

std::string script() {
  // Lo que cuenta es con que hace home la Z: puede haber sonda (solo para la
  // malla) y un final de carrera. Mainsail lo decide igual.
  auto pin = setting("stepper_z/endstop_pin");
  if (pin.is_string()) {
    const bool probe = pin.template get<std::string>().find("z_virtual_endstop") != std::string::npos;
    return probe ? "Z_OFFSET_APPLY_PROBE" : "Z_OFFSET_APPLY_ENDSTOP";
  }
  if (setting("stepper_a/endstop_pin").is_string()) return "Z_OFFSET_APPLY_DELTA_ENDSTOPS";
  return "";
}

void save(KWebSocketClient &ws) {
  const std::string cmd = script();
  if (cmd.empty() || KUtils::is_printing()) return;
  spdlog::info("saving z offset {:.3f} with {}", current(), cmd);
  ws.gcode_script(cmd + "\nSAVE_CONFIG");   // si falla lo primero, Klipper no sigue
  KUtils::notify_toast("Saving Z offset...\nKlipper will restart.", 3000);
}

static void add(double d) { screen_total = screen_total.load() + d; }

void adjust(KWebSocketClient &ws, bool raise, const std::string &step) {
  // SET_GCODE_OFFSET works in Klipper's normalized gcode frame: negative is
  // always closer to the bed, whatever invert_z_direction says (that one only
  // corrects the jog arrows, see homing_panel.cpp).
  const double d = (raise ? 1 : -1) * std::atof(step.c_str());
  ws.gcode_script(fmt::format("SET_GCODE_OFFSET Z_ADJUST={}{} MOVE=1", raise ? "+" : "-", step),
                  [d](json &j) { if (!j.contains("error")) add(d); });
}

void reset(KWebSocketClient &ws) {
  ws.gcode_script("SET_GCODE_OFFSET Z=0 MOVE=1", [](json &j) { if (!j.contains("error")) add(-current()); });
}

double by_screen() { return screen_total; }

}  // namespace ZSave
