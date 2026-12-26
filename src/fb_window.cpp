#include "fb_window.h"

namespace {
  std::string touch_dev = "/dev/input/event0";
}

const std::string &FbWindow::touch_device() { return touch_dev; }

#if !defined(SIMULATOR) && !defined(OS_ANDROID)

#include "config.h"
#include "display_config.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace {

fb_var_screeninfo vinfo;
fb_fix_screeninfo finfo;
uint8_t *fb = nullptr;
int off_x = 0, off_y = 0;   // esquina de la ventana en la pantalla

int touch_fd = -1;
int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
int raw_x = 0, raw_y = 0, slot = 0;
lv_indev_state_t raw_state = LV_INDEV_STATE_REL;

std::string conf_str(const char *key) {
  auto v = Config::get_instance()->get_json(key);
  return v.is_string() ? v.template get<std::string>() : "";
}

bool has_bit(const unsigned long *bits, int n) {
  const int w = 8 * sizeof(unsigned long);
  return (bits[n / w] >> (n % w)) & 1UL;
}

/* Rango de un eje; prueba el eje simple y luego el multitactil */
bool axis_range(int fd, int code, int mt_code, int &lo, int &hi) {
  input_absinfo a;
  for (int c : {code, mt_code}) {
    memset(&a, 0, sizeof(a));
    if (ioctl(fd, EVIOCGABS(c), &a) >= 0 && a.maximum > a.minimum) {
      lo = a.minimum;
      hi = a.maximum;
      return true;
    }
  }
  return false;
}

/* Abre el dispositivo solo si es una pantalla tactil (ejes X/Y y BTN_TOUCH) */
bool open_touch(const std::string &dev) {
  int fd = open(dev.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) return false;
  unsigned long keys[KEY_CNT / (8 * sizeof(unsigned long)) + 1] = {0};
  if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 || !has_bit(keys, BTN_TOUCH)
      || !axis_range(fd, ABS_X, ABS_MT_POSITION_X, min_x, max_x)
      || !axis_range(fd, ABS_Y, ABS_MT_POSITION_Y, min_y, max_y)) {
    close(fd);
    return false;
  }
  touch_fd = fd;
  touch_dev = dev;
  return true;
}

inline uint32_t channel(uint8_t v, const fb_bitfield &f) {
  return f.length ? ((uint32_t)v >> (8 - std::min<uint32_t>(f.length, 8))) << f.offset : 0;
}

}  // namespace

bool FbWindow::wanted() {
  Config *conf = Config::get_instance();
  auto w = conf->get_json("/window_width");
  auto h = conf->get_json("/window_height");
  return w.is_number_integer() && h.is_number_integer()
      && w.template get<int>() >= 0 && h.template get<int>() >= 0;
}

bool FbWindow::init(int &w, int &h) {
  std::string dev = conf_str("/fb_device");
  if (dev.empty()) dev = "/dev/fb0";
  int fd = open(dev.c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0 || ioctl(fd, FBIOGET_FSCREENINFO, &finfo) < 0
      || ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) < 0) {
    spdlog::error("ventana: no puedo abrir {}: {}", dev, strerror(errno));
    if (fd >= 0) close(fd);
    return false;
  }
  DisplayConfig::set_screen(vinfo.xres, vinfo.yres);
  if (w <= 0 || h <= 0) {
    w = vinfo.xres;
    h = vinfo.yres;
  }
  if ((int)vinfo.xres < w || (int)vinfo.yres < h) {
    spdlog::error("ventana: {}x{} no cabe en la pantalla de {}x{}", w, h, vinfo.xres, vinfo.yres);
    close(fd);
    return false;
  }
  if (vinfo.bits_per_pixel != 32 && vinfo.bits_per_pixel != 16) {
    spdlog::error("ventana: pantalla de {} bpp no soportada", vinfo.bits_per_pixel);
    close(fd);
    return false;
  }
  void *m = mmap(nullptr, finfo.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (m == MAP_FAILED) {
    spdlog::error("ventana: mmap de {}: {}", dev, strerror(errno));
    return false;
  }
  fb = (uint8_t *)m;
  off_x = ((int)vinfo.xres - w) / 2;
  off_y = ((int)vinfo.yres - h) / 2;
  for (uint32_t y = 0; y < vinfo.yres; y++) {
    memset(fb + (y + vinfo.yoffset) * finfo.line_length
             + vinfo.xoffset * (vinfo.bits_per_pixel / 8),
           0, vinfo.xres * (vinfo.bits_per_pixel / 8));
  }

  std::string touch = conf_str("/touch_device");
  bool ok = false;
  if (!touch.empty()) {
    ok = open_touch(touch);
  } else {
    for (int i = 0; i < 32 && !ok; i++) ok = open_touch(fmt::format("/dev/input/event{}", i));
  }
  if (!ok) {
    spdlog::error("ventana: no encuentro el tactil {}", touch);
    return false;
  }
  spdlog::info("ventana {}x{} en {},{} de {} ({}x{}, {} bpp), tactil {}", w, h, off_x, off_y,
               dev, vinfo.xres, vinfo.yres, vinfo.bits_per_pixel, touch_dev);
  return true;
}

void FbWindow::flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *px) {
  const int w = lv_area_get_width(area);
  const uint32_t bytes = vinfo.bits_per_pixel / 8;
  const bool same = bytes == 4 && vinfo.red.offset == 16 && vinfo.green.offset == 8
                 && vinfo.blue.offset == 0;
  for (int y = area->y1; y <= area->y2; y++, px += w) {
    uint8_t *row = fb + (y + off_y + vinfo.yoffset) * finfo.line_length
                      + (area->x1 + off_x + vinfo.xoffset) * bytes;
    if (same) {
      memcpy(row, px, w * 4);
      continue;
    }
    for (int x = 0; x < w; x++) {
      uint32_t c = channel(px[x].ch.red, vinfo.red) | channel(px[x].ch.green, vinfo.green)
                 | channel(px[x].ch.blue, vinfo.blue);
      if (bytes == 4) ((uint32_t *)row)[x] = c;
      else ((uint16_t *)row)[x] = (uint16_t)c;
    }
  }
  lv_disp_flush_ready(drv);
}

void FbWindow::read_touch(lv_indev_drv_t *, lv_indev_data_t *data) {
  static lv_indev_state_t sent = LV_INDEV_STATE_REL;
  input_event ev;
  while (read(touch_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
    // Un toque corto puede llegar entero (bajar y levantar) si se estaba dibujando:
    // cada cambio se entrega por separado o el toque se pierde.
    if (ev.type == EV_SYN && ev.code == SYN_REPORT && raw_state != sent) {
      data->continue_reading = true;
      break;
    }
    if (ev.type == EV_ABS) {
      if (ev.code == ABS_MT_SLOT) slot = ev.value;
      else if (ev.code == ABS_X) raw_x = ev.value;
      else if (ev.code == ABS_Y) raw_y = ev.value;
      else if (slot != 0) continue;   // solo cuenta el primer dedo
      else if (ev.code == ABS_MT_POSITION_X) raw_x = ev.value;
      else if (ev.code == ABS_MT_POSITION_Y) raw_y = ev.value;
      else if (ev.code == ABS_MT_TRACKING_ID)
        raw_state = ev.value < 0 ? LV_INDEV_STATE_REL : LV_INDEV_STATE_PR;
    } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
      raw_state = ev.value ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
    }
  }
  // Pixeles de la pantalla entera respecto a la ventana, sin recortar: la
  // calibracion necesita el punto real aunque los ejes vengan girados.
  data->point.x = (int64_t)(raw_x - min_x) * ((int)vinfo.xres - 1) / (max_x - min_x) - off_x;
  data->point.y = (int64_t)(raw_y - min_y) * ((int)vinfo.yres - 1) / (max_y - min_y) - off_y;
  data->state = sent = raw_state;
}

void FbWindow::confine(lv_indev_data_t *data) {
  static bool down = false, ignored = false;
  // LVGL gira el punto despues: aqui aun son coordenadas fisicas de la ventana
  const lv_disp_drv_t *d = lv_disp_get_default()->driver;
  const int w = d->hor_res, h = d->ver_res;
  if (data->state == LV_INDEV_STATE_PR) {
    if (!down) {
      down = true;
      ignored = data->point.x < 0 || data->point.y < 0 || data->point.x >= w || data->point.y >= h;
    }
    if (ignored) data->state = LV_INDEV_STATE_REL;
  } else {
    down = false;
  }
  data->point.x = std::max(0, std::min<int>(data->point.x, w - 1));
  data->point.y = std::max(0, std::min<int>(data->point.y, h - 1));
}

#endif
