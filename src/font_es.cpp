/* La ene con tilde: las letras de LVGL solo traen ASCII. Se dibuja con la "n" y la "~" de la
 * misma letra, asi sale en cualquier texto y tamano. El Makefile desvia aqui (--wrap) las tres
 * funciones con las que LVGL pide un caracter. */
#include "font_es.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

extern "C" {
bool __real_lv_font_get_glyph_dsc(const lv_font_t *, lv_font_glyph_dsc_t *, uint32_t, uint32_t);
const uint8_t *__real_lv_font_get_glyph_bitmap(const lv_font_t *, uint32_t);
}

namespace {

struct Glyph {
  bool ok = false;
  lv_font_glyph_dsc_t dsc;
  std::vector<uint8_t> px;
};

struct Part {
  lv_font_glyph_dsc_t d;
  std::vector<uint8_t> px;   // 0-255
  bool load(const lv_font_t *f, uint32_t c) {
    if (!__real_lv_font_get_glyph_dsc(f, &d, c, 0) || d.resolved_font == NULL || d.bpp == 0 || d.bpp > 8) return false;
    const uint8_t *b = __real_lv_font_get_glyph_bitmap(d.resolved_font, c);
    if (b == NULL || d.box_w == 0 || d.box_h == 0) return false;
    px.resize(d.box_w * d.box_h);
    const int top = (1 << d.bpp) - 1;
    for (size_t i = 0; i < px.size(); i++) {
      const size_t bit = i * d.bpp;
      px[i] = ((b[bit / 8] >> (8 - d.bpp - bit % 8)) & top) * 255 / top;
    }
    return true;
  }
  double at(int x, int y) const {
    return x < 0 || y < 0 || x >= d.box_w || y >= d.box_h ? 0 : px[y * d.box_w + x];
  }
};

bool is_enye(uint32_t c) { return c == 0xF1 || c == 0xD1; }

const Glyph &enye(const lv_font_t *f, uint32_t c) {
  static std::map<std::pair<const lv_font_t *, uint32_t>, Glyph> done;
  auto it = done.find({f, c});
  if (it != done.end()) return it->second;
  Glyph &g = done[{f, c}];
  Part n, t;
  if (!n.load(f, c == 0xF1 ? 'n' : 'N') || !t.load(f, '~')) return g;

  const int w = n.d.box_w;
  const int tw = std::max(4L, std::lround(w * (c == 0xF1 ? 0.8 : 0.66)));
  const int th = std::max(2L, std::lround((double)tw * t.d.box_h / t.d.box_w));
  const int gap = std::max(1L, std::lround(f->line_height * 0.07));
  g.dsc = n.d;
  g.dsc.bpp = 8;
  g.dsc.box_h = n.d.box_h + gap + th;
  g.px.assign(w * g.dsc.box_h, 0);
  const int left = (w - tw) / 2;
  for (int y = 0; y < th; y++)
    for (int x = 0; x < tw; x++) {
      const double fx = (x + 0.5) * t.d.box_w / tw - 0.5, fy = (y + 0.5) * t.d.box_h / th - 0.5;
      const int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
      const double kx = fx - x0, ky = fy - y0;
      const double v = (t.at(x0, y0) * (1 - kx) + t.at(x0 + 1, y0) * kx) * (1 - ky)
                     + (t.at(x0, y0 + 1) * (1 - kx) + t.at(x0 + 1, y0 + 1) * kx) * ky;
      g.px[y * w + left + x] = (uint8_t)std::min(255.0, v * 1.25);   // al encoger pierde fuerza
    }
  std::copy(n.px.begin(), n.px.end(), g.px.begin() + (gap + th) * w);
  g.ok = true;
  return g;
}

}  // namespace

extern "C" bool __wrap_lv_font_get_glyph_dsc(const lv_font_t *f, lv_font_glyph_dsc_t *out, uint32_t c, uint32_t next) {
  if (is_enye(c)) {
    const Glyph &g = enye(f, c);
    if (g.ok) {
      *out = g.dsc;
      out->resolved_font = f;
      out->is_placeholder = false;
      return true;
    }
  }
  return __real_lv_font_get_glyph_dsc(f, out, c, next);
}

extern "C" const uint8_t *__wrap_lv_font_get_glyph_bitmap(const lv_font_t *f, uint32_t c) {
  if (is_enye(c)) {
    const Glyph &g = enye(f, c);
    if (g.ok) return g.px.data();
  }
  return __real_lv_font_get_glyph_bitmap(f, c);
}

// la de LVGL llama a la suya por dentro: sin esto la ene no ocuparia sitio
extern "C" uint16_t __wrap_lv_font_get_glyph_width(const lv_font_t *f, uint32_t c, uint32_t next) {
  lv_font_glyph_dsc_t g;
  __wrap_lv_font_get_glyph_dsc(f, &g, c, next);
  return g.adv_w;
}

/* Teclado espanol: el de LVGL con la ene tras la L. LVGL guarda los mapas una vez para
 * todos los teclados, asi que basta con cambiarlos al arrancar. */
#define KEY(w) (LV_BTNMATRIX_CTRL_POPOVER | (w))
#define ROW2(shift, ...) shift, __VA_ARGS__, LV_SYMBOL_NEW_LINE, "\n"
#define ROW4 LV_SYMBOL_KEYBOARD, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_OK, ""

void keyboard_es() {
  static const char *lower[] = {
    "1#", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", LV_SYMBOL_BACKSPACE, "\n",
    ROW2("ABC", "a", "s", "d", "f", "g", "h", "j", "k", "l", "ñ"),
    "_", "-", "z", "x", "c", "v", "b", "n", "m", ".", ",", ":", "\n", ROW4};
  static const char *upper[] = {
    "1#", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", LV_SYMBOL_BACKSPACE, "\n",
    ROW2("abc", "A", "S", "D", "F", "G", "H", "J", "K", "L", "Ñ"),
    "_", "-", "Z", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n", ROW4};
  const int F = LV_KEYBOARD_CTRL_BTN_FLAGS, C = LV_BTNMATRIX_CTRL_CHECKED;
  static std::vector<lv_btnmatrix_ctrl_t> ctrl;
  if (!ctrl.empty()) return;
  auto add = [](int v, int times = 1) { while (times--) ctrl.push_back((lv_btnmatrix_ctrl_t)v); };
  add(F | 5); add(KEY(4), 10); add(C | 7);
  add(F | 5); add(KEY(3), 10); add(C | 5);
  add(C | KEY(1), 2); add(KEY(1), 7); add(C | KEY(1), 3);
  add(F | 2); add(C | 2); add(6); add(C | 2); add(F | 2);

  lv_obj_t *kb = lv_keyboard_create(lv_scr_act());
  lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_LOWER, lower, ctrl.data());
  lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_UPPER, upper, ctrl.data());
  lv_obj_del(kb);
}
