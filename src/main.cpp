#include "theme_colors.h"
#include "lvgl/lvgl.h"
#include "lv_drivers/display/fbdev.h"
#include "lv_drivers/indev/evdev.h"
#include "lv_tc.h"
#include "lv_tc_screen.h"

#include <unistd.h>
#include <sys/stat.h>
#include <pthread.h>
#include <time.h>
#include <sys/time.h>
#include <experimental/filesystem>

namespace fs = std::experimental::filesystem;


#ifdef SIMULATOR
#define SDL_MAIN_HANDLED /*To fix SDL's "undefined reference to WinMain" issue*/
#include <SDL2/SDL.h>
#include "lv_drivers/sdl/sdl.h"

static int tick_thread(void *data);

#endif // SIMUALTOR

static void hal_init(lv_color_t p, lv_color_t s);
static void ui_init(lv_disp_drv_t &drv, lv_color_t primary, lv_color_t secondary);

#include "guppyscreen.h"
#include "hv/hlog.h"
#include "config.h"
#include "touch_beep.h"
#include "fb_window.h"
#include "display_config.h"

#include <algorithm>

using namespace hv;

#define DISP_BUF_SIZE (128 * 1024)

// Si el binario en disco se reemplaza (update desde Mainsail/Moonraker o update.sh),
// /proc/self/exe pasa a "... (deleted)". Cuando el nuevo esta completo y estable,
// salimos y el vigilante de S90 arranca la version nueva.
static void exe_watch_cb(lv_timer_t *) {
  static off_t last_size = -1;
  char buf[512];
  ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (n <= 0) return;
  buf[n] = 0;
  std::string exe(buf);
  const std::string suf = " (deleted)";
  if (exe.size() <= suf.size() || exe.compare(exe.size() - suf.size(), suf.size(), suf) != 0) {
    last_size = -1;
    return;
  }
  exe.resize(exe.size() - suf.size());
  struct stat st;
  if (stat(exe.c_str(), &st) != 0 || !(st.st_mode & S_IXUSR) || st.st_size < 1024) {
    last_size = -1;
    return;
  }
  if (st.st_size == last_size) {
    spdlog::info("binario actualizado, reiniciando");
    _exit(0);
  }
  last_size = st.st_size;
}

int main(int argc, char **argv)
{
    // sirve para comprobar que el binario funciona en esta placa sin abrir la pantalla
    if (argc > 1 && std::string(argv[1]) == "--version") {
#ifdef GUPPYSCREEN_VERSION
      puts(GUPPYSCREEN_VERSION);
#endif
      return 0;
    }

    // config
    spdlog::debug("current path {}", std::string(fs::canonical("/proc/self/exe").parent_path()));

    Config *conf = Config::get_instance();
    auto config_path = fs::canonical("/proc/self/exe").parent_path() / "guppyconfig.json";
    conf->init(config_path.string(), "/usr/data/printer_data/thumbnails");
    DisplayConfig::startup();

    GuppyScreen::init(hal_init);
    DisplayConfig::confirm_if_trial();
    lv_timer_create(exe_watch_cb, 5000, NULL);
    GuppyScreen::loop();
    return 0;
}

/* Escala segun el tamano ya girado, registro de la pantalla y tema */
static void ui_init(lv_disp_drv_t &drv, lv_color_t primary, lv_color_t secondary) {
    const bool turned = drv.sw_rotate && (drv.rotated == LV_DISP_ROT_90 || drv.rotated == LV_DISP_ROT_270);
    ui::set_screen(turned ? drv.ver_res : drv.hor_res, turned ? drv.hor_res : drv.ver_res);
    drv.dpi = LV_DPI_DEF * ui::scale();
    lv_disp_t *disp = lv_disp_drv_register(&drv);
    lv_disp_set_theme(disp, lv_theme_default_init(NULL, primary, secondary, tc_pal.dark, ui::font(&lv_font_montserrat_12)));
}

#ifndef SIMULATOR

// Touch input smoothing. The ns2009 resistive panel reports at ~50Hz while we
// render at ~60Hz, so scrolling follows coarse position jumps (a fast flick
// moves ~26px between samples) and looks steppy. Ease the reported point
// toward each new sample with an exponential filter so those jumps are spread
// across the in-between frames. Snap on a fresh press so taps land precisely
// and a new touch doesn't slide in from the previous location.
static void (*s_base_read_cb)(lv_indev_drv_t *, lv_indev_data_t *) = NULL;
static bool s_window = false;

static void evdev_read_smoothed(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    s_base_read_cb(drv, data);
    if (s_window) FbWindow::confine(data);

    static int32_t sx = 0, sy = 0;
    static bool was_pressed = false;

    if (data->state == LV_INDEV_STATE_PR) {
        if (!was_pressed) {
            sx = data->point.x;
            sy = data->point.y;
        } else {
            // alpha = 1/3 -> ~2 samples (~36ms) of trailing latency, smoother
            sx += (data->point.x - sx) / 3;
            sy += (data->point.y - sy) / 3;
        }
        was_pressed = true;
        data->point.x = sx;
        data->point.y = sy;
    } else {
        was_pressed = false;
    }
}

static void hal_init(lv_color_t primary, lv_color_t secondary) {
    /*A small buffer for LittlevGL to draw the screen's content*/
    static lv_color_t buf[DISP_BUF_SIZE];
    static lv_color_t buf2[DISP_BUF_SIZE];

    /*Initialize a descriptor for the buffer*/
    static lv_disp_draw_buf_t disp_buf;
    lv_disp_draw_buf_init(&disp_buf, buf, buf2, DISP_BUF_SIZE);

    /*Initialize and register a display driver*/
    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.draw_buf   = &disp_buf;
    disp_drv.flush_cb   = fbdev_flush;

    uint32_t width;
    uint32_t height;
    uint32_t dpi;
    fbdev_get_sizes(&width, &height, &dpi);
    DisplayConfig::set_screen(width, height);

    s_window = FbWindow::wanted();
    if (s_window) {
      Config *c = Config::get_instance();
      width = c->get<uint32_t>("/window_width");
      height = c->get<uint32_t>("/window_height");
      auto r = c->get_json("/display_rotate");
      // con 90/270 grados el lado largo de la ventana va tumbado en la pantalla
      if (r.is_number_integer() && (r.template get<int>() == 1 || r.template get<int>() == 3)) std::swap(width, height);
      int w = width, h = height;
      if (!FbWindow::init(w, h)) {
        DisplayConfig::failed();   // si era un cambio a prueba, lo deshace
        spdlog::default_logger()->flush();
        _exit(1);
      }
      width = w;
      height = h;
      disp_drv.flush_cb = FbWindow::flush;
    }
    
    disp_drv.hor_res    = width;
    disp_drv.ver_res    = height;
    Config *conf = Config::get_instance();
    auto rotate = conf->get_json("/display_rotate");
    if (!rotate.is_null()) {
      auto rotate_value = rotate.template get<uint32_t>();
      if (rotate_value > 0 && rotate_value < 4) {
        disp_drv.sw_rotate = 1;
        disp_drv.rotated = rotate_value;
      }
    }

    spdlog::debug("resolution {} x {}", width, height);
    ui_init(disp_drv, primary, secondary);

    auto touch_read = s_window ? FbWindow::read_touch : evdev_read;
    if (!s_window) evdev_init();
    static lv_indev_drv_t indev_drv_1;
    lv_indev_drv_init(&indev_drv_1);
    indev_drv_1.read_cb = touch_read; // no calibration
    indev_drv_1.type = LV_INDEV_TYPE_POINTER;

    auto touch_calibrated = conf->get_json("/touch_calibrated");
    if (!touch_calibrated.is_null()) {
      auto is_calibrated = touch_calibrated.template get<bool>();
      if (is_calibrated) {
        spdlog::info("using touch calibration");
        lv_tc_indev_drv_init(&indev_drv_1, touch_read);
      }
    }

    // Wrap whichever read_cb is active (raw or calibrated) with the smoother.
    s_base_read_cb = indev_drv_1.read_cb;
    indev_drv_1.read_cb = evdev_read_smoothed;

    // Optional audible click feedback on the hardware buzzer (opt-in).
    auto touch_beep = conf->get_json("/touch_beep");
    TouchBeep::set_enabled(touch_beep.is_boolean() && touch_beep.template get<bool>());
    indev_drv_1.feedback_cb = TouchBeep::feedback_cb;

    lv_indev_drv_register(&indev_drv_1);
}

#else // SIMULATOR

extern "C" { int guppy_sim_w = 272, guppy_sim_h = 480, guppy_sim_zoom = 2; }

/**
 * Initialize the Hardware Abstraction Layer (HAL) for the LVGL graphics
 * library
 */
static void hal_init(lv_color_t primary, lv_color_t secondary)
{
  if (const char *s = getenv("GUPPY_SIM_SIZE")) {   // tamano real de la ventana, p. ej. 800x480
    int w = 0, h = 0;
    if (sscanf(s, "%dx%d", &w, &h) == 2 && w >= 240 && h >= 240) {
      guppy_sim_w = w; guppy_sim_h = h; guppy_sim_zoom = 1;
    }
  }
  /* Use the 'monitor' driver which creates window on PC's monitor to simulate a display*/
  sdl_init();
  /* Tick init.
   * You have to call 'lv_tick_inc()' in periodically to inform LittelvGL about
   * how much time were elapsed Create an SDL thread to do this*/
  SDL_CreateThread(tick_thread, "tick", NULL);

  DisplayConfig::set_screen(MONITOR_HOR_RES, MONITOR_VER_RES);
  if (const char *s = getenv("GUPPY_SIM_SCREEN")) {   // pantalla fisica fingida, para ver los ajustes
    int w = 0, h = 0;
    if (sscanf(s, "%dx%d", &w, &h) == 2) DisplayConfig::set_screen(w, h);
  }
  /*Create a display buffer*/
  static lv_disp_draw_buf_t disp_buf1;
  static lv_color_t buf1_1[1920 * 100];
  static lv_color_t buf1_2[1920 * 100];
  lv_disp_draw_buf_init(&disp_buf1, buf1_1, buf1_2, MONITOR_HOR_RES * 100);

  /*Create a display*/
  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv); /*Basic initialization*/
  disp_drv.draw_buf = &disp_buf1;
  disp_drv.flush_cb = sdl_display_flush;
  spdlog::debug("resolution {} x {}", MONITOR_VER_RES, MONITOR_HOR_RES);
  disp_drv.hor_res = MONITOR_HOR_RES;
  disp_drv.ver_res = MONITOR_VER_RES;
  // disp_drv.sw_rotate = 1;
  // disp_drv.rotated = LV_DISP_ROT_270;
  disp_drv.antialiasing = 1;

  ui_init(disp_drv, primary, secondary);
 
  lv_group_t * g = lv_group_create();
  lv_group_set_default(g);

  /* Add the mouse as input device
   * Use the 'mouse' driver which reads the PC's mouse*/
  // mouse_init();
  static lv_indev_drv_t indev_drv_1;
  lv_indev_drv_init(&indev_drv_1); /*Basic initialization*/
  indev_drv_1.type = LV_INDEV_TYPE_POINTER;

  /*This function will be called periodically (by the library) to get the mouse position and state*/
  indev_drv_1.read_cb = sdl_mouse_read;
  lv_indev_t *mouse_indev = lv_indev_drv_register(&indev_drv_1);

  // keyboard_init();
  static lv_indev_drv_t indev_drv_2;
  lv_indev_drv_init(&indev_drv_2); /*Basic initialization*/
  indev_drv_2.type = LV_INDEV_TYPE_KEYPAD;
  indev_drv_2.read_cb = sdl_keyboard_read;
  lv_indev_t *kb_indev = lv_indev_drv_register(&indev_drv_2);
  lv_indev_set_group(kb_indev, g);
  // mousewheel_init();
  static lv_indev_drv_t indev_drv_3;
  lv_indev_drv_init(&indev_drv_3); /*Basic initialization*/
  indev_drv_3.type = LV_INDEV_TYPE_ENCODER;
  indev_drv_3.read_cb = sdl_mousewheel_read;

  lv_indev_t * enc_indev = lv_indev_drv_register(&indev_drv_3);
  lv_indev_set_group(enc_indev, g);

  // /*Set a cursor for the mouse*/
  // LV_IMG_DECLARE(mouse_cursor_icon); /*Declare the image file.*/
  // lv_obj_t * cursor_obj = lv_img_create(lv_scr_act()); /*Create an image object for the cursor */
  // lv_img_set_src(cursor_obj, &mouse_cursor_icon);           /*Set the image source*/
  // lv_indev_set_cursor(mouse_indev, cursor_obj);             /*Connect the image  object to the driver*/
}

/**
 * A task to measure the elapsed time for LVGL
 * @param data unused
 * @return never return
 */
static int tick_thread(void *data) {
  (void)data;

  while(1) {
    SDL_Delay(5);
    lv_tick_inc(5); /*Tell LittelvGL that 5 milliseconds were elapsed*/
  }

  return 0;
}

#endif // SIMULATOR
