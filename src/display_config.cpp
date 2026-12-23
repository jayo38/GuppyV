#include "display_config.h"
#include "config.h"
#include "portrait_ui.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <unistd.h>

namespace {

const int CONFIRM_S = 15;
const char *KEYS[] = {"window_width", "window_height", "display_rotate",
                      "touch_calibration_coeff"};
int phys_w = 0, phys_h = 0;

lv_obj_t *box_lbl = NULL;
int left_s = CONFIRM_S;

[[noreturn]] void restart(const char *why) {
  spdlog::info("pantalla: {}, reiniciando", why);
  spdlog::default_logger()->flush();
  _exit(0);
}

/* Pone los valores guardados en display_trial. No reinicia */
void revert() {
  Config *conf = Config::get_instance();
  json prev = conf->get_json("/display_trial/prev");
  for (const char *k : KEYS) {
    conf->set<json>(std::string("/") + k, prev.is_object() && prev.contains(k) ? prev[k] : json());
  }
  conf->set<json>("/display_trial", json());
  conf->save();
}

bool windowed() {
  Config *conf = Config::get_instance();
  return conf->get_json("/window_width").is_number_integer()
      && conf->get_json("/window_height").is_number_integer();
}

/* La calibracion va respecto a la esquina de la ventana. Al cambiar de tamano
 * la esquina se mueve: se corrige el desplazamiento y no hay que repetirla. */
void move_touch(const DisplayConfig::Size &s, int rotate) {
  Config *conf = Config::get_instance();
  json &c = conf->get_json("/touch_calibration_coeff");
  if (!c.is_array() || c.size() < 6) return;
  auto corner = [](int w, int h, int rot, int &x, int &y) {
    if (w <= 0 || h <= 0) { x = y = 0; return; }
    if (rot % 2) std::swap(w, h);
    x = (phys_w - w) / 2;
    y = (phys_h - h) / 2;
  };
  int x0, y0, x1, y1;
  corner(conf->get<int>("/window_width"), conf->get<int>("/window_height"), DisplayConfig::rotation(), x0, y0);
  corner(s.w, s.h, rotate, x1, y1);
  const float dx = x1 - x0, dy = y1 - y0;
  auto v = c.template get<std::vector<float>>();
  v[2] += v[0] * dx + v[1] * dy - dx;
  v[5] += v[3] * dx + v[4] * dy - dy;
  c = v;
}

void make_btn(lv_obj_t *row, const char *txt, bool primary, lv_event_cb_t cb) {
  lv_obj_t *b = lv_btn_create(row);
  lv_obj_set_height(b, 48);
  lv_obj_set_flex_grow(b, 1);
  lv_obj_set_style_radius(b, 12, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(primary ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL), 0);
  lv_obj_t *l = pui_label(b, txt, &lv_font_montserrat_16, TC_TITLE);
  if (primary) lv_obj_set_style_text_color(l, lv_color_white(), 0);
  lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
}

void show_box() {
  lv_obj_t *ov = lv_obj_create(lv_layer_top());
  KUtils::style_dialog_overlay(ov);
  lv_obj_set_style_bg_color(ov, lv_color_black(), 0);
  lv_obj_t *box = lv_obj_create(ov);
  KUtils::style_dialog_box(box);
  lv_obj_set_size(box, LV_PCT(92), LV_SIZE_CONTENT);
  lv_obj_set_style_max_width(box, 360, 0);
  lv_obj_set_style_radius(box, 16, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, 14, 0);
  lv_obj_center(box);
  pui_title(box, "Keep this display?");
  box_lbl = pui_label(box, "", &lv_font_montserrat_14, TC_TEXT2);
  lv_obj_set_width(box_lbl, LV_PCT(100));
  lv_label_set_long_mode(box_lbl, LV_LABEL_LONG_WRAP);
  lv_obj_t *row = pui_row(box);
  make_btn(row, "Go back", false, [](lv_event_t *) {
    revert();
    restart("cambio cancelado");
  });
  make_btn(row, "Keep", true, [](lv_event_t *e) {
    Config *conf = Config::get_instance();
    conf->set<json>("/display_trial", json());
    conf->save();
    lv_obj_t *o = lv_event_get_current_target(e);
    while (lv_obj_get_parent(o) != lv_layer_top()) o = lv_obj_get_parent(o);
    lv_obj_del_async(o);
    box_lbl = NULL;
  });
}

}  // namespace

void DisplayConfig::startup() {
  Config *conf = Config::get_instance();
  json &t = conf->get_json("/display_trial");
  if (!t.is_object()) return;
  if (t.value("started", false)) {
    // ya se arranco una vez asi y nadie lo confirmo: se cerro o se colgo
    spdlog::warn("pantalla: el cambio no se confirmo, vuelvo a lo anterior");
    revert();
    return;
  }
  t["started"] = true;
  conf->save();
}

void DisplayConfig::set_screen(int w, int h) {
  phys_w = w;
  phys_h = h;
}

bool DisplayConfig::failed() {
  if (!Config::get_instance()->get_json("/display_trial").is_object()) return false;
  revert();
  return true;
}

int DisplayConfig::rotation() {
  auto r = Config::get_instance()->get_json("/display_rotate");
  int v = r.is_number_integer() ? r.template get<int>() : 0;
  return v >= 0 && v <= 3 ? v : 0;
}

std::vector<DisplayConfig::Size> DisplayConfig::sizes(int rotate) {
  const int w = rotate % 2 ? phys_h : phys_w;
  const int h = rotate % 2 ? phys_w : phys_h;
  std::vector<Size> out;
  if (w <= 0 || h <= 0) return out;
  out.push_back({w, h, true});
  static const int common[][2] = {{1280, 720}, {1024, 600}, {800, 480}, {480, 320}, {480, 272}};
  // solo las que van en el mismo sentido que la pantalla, y la que ya este puesta
  Config *conf = Config::get_instance();
  const int uw = windowed() ? conf->get<int>("/window_width") : 0;
  const int uh = windowed() ? conf->get<int>("/window_height") : 0;
  for (auto &c : common) {
    for (int flip = 0; flip < 2; flip++) {
      const int cw = flip ? c[1] : c[0], ch = flip ? c[0] : c[1];
      const bool same_way = (cw >= ch) == (w >= h), in_use = cw == uw && ch == uh;
      if (cw <= w && ch <= h && !(cw == w && ch == h) && (same_way || in_use)) out.push_back({cw, ch, false});
    }
  }
  return out;
}

int DisplayConfig::current_size() {
  if (!windowed()) return 0;
  Config *conf = Config::get_instance();
  const int w = conf->get<int>("/window_width"), h = conf->get<int>("/window_height");
  auto s = sizes(rotation());
  for (size_t i = 1; i < s.size(); i++) if (s[i].w == w && s[i].h == h) return (int)i;
  return 0;
}

void DisplayConfig::apply(const Size &s, int rotate) {
  Config *conf = Config::get_instance();
  json prev;
  for (const char *k : KEYS) prev[k] = conf->get_json(std::string("/") + k);
  // El driver clasico no se cambia por el de ventana si no hace falta: la
  // escala del tactil es otra y habria que calibrar.
  const bool was = windowed();
  if (was || !s.recommended) {
    if (!was) conf->set<json>("/touch_calibration_coeff", json());
    else move_touch(s, rotate);
    conf->set<int>("/window_width", s.recommended ? 0 : s.w);
    conf->set<int>("/window_height", s.recommended ? 0 : s.h);
  }
  conf->set<int>("/display_rotate", rotate);
  conf->set<json>("/display_trial", {{"prev", prev}, {"started", false}});
  conf->save();
  restart("cambio a prueba");
}

void DisplayConfig::confirm_if_trial() {
  if (!Config::get_instance()->get_json("/display_trial").is_object()) return;
  static lv_obj_t *home;
  home = NULL;
  left_s = CONFIRM_S;
  lv_timer_create([](lv_timer_t *t) {
    static int waited = 0;
    // la calibracion del tactil usa otra pantalla: se espera a que acabe
    auto coeff = Config::get_instance()->get_json("/touch_calibration_coeff");
    auto cal = Config::get_instance()->get_json("/touch_calibrated");
    if (home == NULL && cal.is_boolean() && cal.template get<bool>() && coeff.is_null()) {
#ifndef SIMULATOR
      if (++waited > 90) {
        revert();
        restart("nadie calibro el tactil");
      }
      return;
#endif
    }
    if (home == NULL) {
      home = lv_scr_act();
      show_box();
    }
    if (box_lbl == NULL) {   // confirmado
      lv_timer_del(t);
      return;
    }
    if (left_s <= 0) {
      revert();
      restart("sin respuesta");
    }
    lv_label_set_text_fmt(box_lbl, "If you don't answer, it goes back to the previous display in %d s.", left_s);
    left_s--;
  }, 1000, NULL);
}
