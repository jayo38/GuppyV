#include "touch_beep.h"
#include "spdlog/spdlog.h"

#include <atomic>
#include <fstream>
#include <string>

#ifndef SIMULATOR
#include <fstream>
#include <thread>
#include <chrono>
#include <unistd.h>
#endif

namespace {
  std::atomic<bool> s_enabled{false};

  // Suppress a follow-up beep that lands within this window of the last one.
  // The buzzer pulse is short and the panel reports at ~50Hz, so back-to-back
  // CLICKED events from a single jittery tap shouldn't double-fire, and a burst
  // of rapid taps shouldn't queue overlapping beep processes on the GPIO.
  constexpr uint32_t DEBOUNCE_MS = 120;
  uint32_t s_last_tick = 0;

  // Kobra 3 (RV1106): zumbador pasivo en pwmchip0/pwm0 (ff350000).
  // pwmchip1 es la retroiluminacion: no tocar.
  const char *PWM_CHIP = "/sys/class/pwm/pwmchip0";
  constexpr int BEEP_MS = 35;
  std::atomic<bool> s_busy{false};

  bool write_sys(const std::string &path, const std::string &val) {
    std::ofstream f(path);
    if (!f) return false;
    f << val;
    return (bool)f;
  }
}

namespace TouchBeep {

void set_enabled(bool enabled) {
  s_enabled.store(enabled);
}

bool available() {
#ifdef SIMULATOR
  return true;
#else
  static const bool ok = []() {
    std::ifstream f("/proc/device-tree/compatible", std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s.find("rv1106") != std::string::npos || s.find("rv1103") != std::string::npos;
  }();
  return ok;
#endif
}

bool is_enabled() {
  return s_enabled.load();
}

void beep() {
#ifndef SIMULATOR
  if (!available() || s_busy.exchange(true)) return;
  std::thread([]() {
    std::string pwm = std::string(PWM_CHIP) + "/pwm0";
    if (access(pwm.c_str(), F_OK) != 0) {
      write_sys(std::string(PWM_CHIP) + "/export", "0");
    }
    write_sys(pwm + "/period", "250000");      // 4 kHz
    write_sys(pwm + "/duty_cycle", "125000");  // 50%
    write_sys(pwm + "/enable", "1");
    std::this_thread::sleep_for(std::chrono::milliseconds(BEEP_MS));
    write_sys(pwm + "/enable", "0");
    s_busy.store(false);
  }).detach();
#else
  spdlog::debug("TouchBeep::beep() (no-op in simulator)");
#endif
}

void feedback_cb(lv_indev_drv_t * /*drv*/, uint8_t event_code) {
  if (!s_enabled.load()) {
    return;
  }
  // CLICKED only fires when a clickable widget is pressed and released without
  // scrolling - i.e. a real button tap, matching when stock Creality beeped.
  if (event_code != LV_EVENT_CLICKED) {
    return;
  }
  uint32_t now = lv_tick_get();
  if (s_last_tick != 0 && (now - s_last_tick) < DEBOUNCE_MS) {
    return;
  }
  s_last_tick = now;
  beep();
}

}
