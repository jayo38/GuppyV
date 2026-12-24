#define UI_SCALE_IMPL
#include "ui_scale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

namespace ui {

static double S = 1.0;
static int W = 272, H = 480;

void set_screen(int w, int h) {
  W = w;
  H = h;
  // en vertical manda el lado que antes se quede corto; en horizontal, el alto
  double s = w < h ? std::min(w / 272.0, h / 480.0) : std::min(h / 368.0, w / 540.0);
  S = std::max(1.0, s);
  if (S < 1.08) S = 1.0;   // tan poca diferencia no compensa: iconos y letra originales
}

double scale() { return S; }
bool landscape() { return W >= H; }
bool roomy() { return !landscape() && width() >= 320 && height() >= 460; }
lv_coord_t width() { return (lv_coord_t)lround(W / S); }
lv_coord_t height() { return (lv_coord_t)lround(H / S); }
// lo que sobra de ancho se lo lleva la barra; en pantallas justas (480) casi como antes
lv_coord_t rail() { return std::min(88, std::max(66, width() - 528)); }

lv_coord_t px(lv_coord_t v) {
  // los valores especiales (%, contenido, FR, circulo) quedan fuera de este rango
  if (S == 1.0 || !LV_COORD_IS_PX(v) || v > 3000 || v < -3000) return v;
  return (lv_coord_t)lround(v * S);
}

/* Letras que solo existen en un tamano (consola, iconos): se amplian al dibujarlas
 * y cada caracter se guarda. La letra original va en user_data. */
static bool scaled_dsc(const lv_font_t *f, lv_font_glyph_dsc_t *d, uint32_t c, uint32_t next) {
  const lv_font_t *b = (const lv_font_t *)f->user_data;
  if (!b->get_glyph_dsc(b, d, c, next)) return false;
  d->adv_w = lround(d->adv_w * S);
  d->box_w = lround(d->box_w * S);
  d->box_h = lround(d->box_h * S);
  d->ofs_x = lround(d->ofs_x * S);
  d->ofs_y = lround(d->ofs_y * S);
  if (d->box_w && d->box_h) d->bpp = 8;
  return true;
}

static const uint8_t *scaled_bitmap(const lv_font_t *f, uint32_t c) {
  static std::map<std::pair<const lv_font_t *, uint32_t>, uint8_t *> done;
  uint8_t *&out = done[{f, c}];
  if (out) return out;
  const lv_font_t *b = (const lv_font_t *)f->user_data;
  lv_font_glyph_dsc_t d;
  if (!b->get_glyph_dsc(b, &d, c, 0)) return NULL;
  const uint8_t *src = b->get_glyph_bitmap(b, c);
  const int sw = d.box_w, sh = d.box_h, bpp = d.bpp, dw = lround(sw * S), dh = lround(sh * S);
  if (!src || !dw || !dh || bpp > 8) return NULL;
  const int top = (1 << bpp) - 1;
  auto at = [&](int x, int y) -> double {   // los pixeles van seguidos, sin relleno por fila
    if (x < 0 || y < 0 || x >= sw || y >= sh) return 0;
    const int bit = (y * sw + x) * bpp;
    return ((src[bit / 8] >> (8 - bpp - bit % 8)) & top) * 255.0 / top;
  };
  out = (uint8_t *)malloc(dw * dh);
  if (!out) return NULL;
  for (int y = 0; y < dh; y++)
    for (int x = 0; x < dw; x++) {
      const double fx = (x + 0.5) * sw / dw - 0.5, fy = (y + 0.5) * sh / dh - 0.5;
      const int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
      const double kx = fx - x0, ky = fy - y0;
      const double v = (at(x0, y0) * (1 - kx) + at(x0 + 1, y0) * kx) * (1 - ky)
                     + (at(x0, y0 + 1) * (1 - kx) + at(x0 + 1, y0 + 1) * kx) * ky;
      out[y * dw + x] = (uint8_t)std::min(255.0, std::max(0.0, (v - 110) * std::min(S, 1.6) + 110));
    }
  return out;
}

static const lv_font_t *scaled_font(const lv_font_t *base) {
  static std::map<const lv_font_t *, const lv_font_t *> done;
  auto it = done.find(base);
  if (it != done.end()) return it->second;
  lv_font_t *n = new lv_font_t(*base);
  n->get_glyph_dsc = scaled_dsc;
  n->get_glyph_bitmap = scaled_bitmap;
  n->line_height = lround(base->line_height * S);
  n->base_line = lround(base->base_line * S);
  n->fallback = font(base->fallback);
  n->user_data = (void *)base;
  done[base] = n;
  done[n] = n;
  return n;
}

const lv_font_t *font(const lv_font_t *f) {
  if (S == 1.0 || f == NULL) return f;
  static const std::vector<std::pair<int, const lv_font_t *>> all = {
    {10, &lv_font_montserrat_10}, {12, &lv_font_montserrat_12}, {14, &lv_font_montserrat_14},
    {16, &lv_font_montserrat_16}, {18, &lv_font_montserrat_18}, {20, &lv_font_montserrat_20},
    {22, &lv_font_montserrat_22}, {24, &lv_font_montserrat_24}, {26, &lv_font_montserrat_26},
    {28, &lv_font_montserrat_28}, {30, &lv_font_montserrat_30}, {32, &lv_font_montserrat_32},
    {36, &lv_font_montserrat_36}, {40, &lv_font_montserrat_40}, {48, &lv_font_montserrat_48}};
  for (auto &a : all) {
    if (a.second != f) continue;
    const double want = a.first * S;
    const lv_font_t *best = f;
    double diff = 1000;
    for (auto &b : all) {
      double d = std::fabs(b.first - want);
      if (d < diff - 0.01) { diff = d; best = b.second; }
    }
    return best;
  }
  return scaled_font(f);
}

/* Copia ampliada de un icono (bilineal con el color ponderado por la opacidad) */
static const lv_img_dsc_t *scaled(const lv_img_dsc_t *src, double S) {
  static std::map<std::pair<const lv_img_dsc_t *, int>, const lv_img_dsc_t *> all;
  static std::map<const lv_img_dsc_t *, bool> copies;
  if (copies.count(src)) return src;   // volver a pasar una copia no la amplia otra vez
  const std::pair<const lv_img_dsc_t *, int> key(src, (int)lround(S * 1000));
  auto it = all.find(key);
  if (it != all.end()) return it->second;

  const uint8_t cf = src->header.cf;
  int color = -1;   // bytes de color por pixel; el ultimo byte es la opacidad
  if (cf == LV_IMG_CF_TRUE_COLOR_ALPHA) color = LV_IMG_PX_SIZE_ALPHA_BYTE - 1;   // a 32 bits la opacidad es el cuarto byte
  else if (cf == LV_IMG_CF_ALPHA_8BIT) color = 0;
  const int bpp = color + 1;
  const int sw = src->header.w, sh = src->header.h;
  if (color < 0 || color == 2 || (int)src->data_size < sw * sh * bpp) return all[key] = src;

  const int dw = std::max(1L, lround(sw * S)), dh = std::max(1L, lround(sh * S));
  uint8_t *out = (uint8_t *)malloc(dw * dh * bpp);
  if (!out) return src;
  for (int y = 0; y < dh; y++) {
    double fy = std::min(std::max((y + 0.5) * sh / dh - 0.5, 0.0), sh - 1.0);
    int y0 = (int)fy, y1 = std::min(y0 + 1, sh - 1);
    fy -= y0;
    for (int x = 0; x < dw; x++) {
      double fx = std::min(std::max((x + 0.5) * sw / dw - 0.5, 0.0), sw - 1.0);
      int x0 = (int)fx, x1 = std::min(x0 + 1, sw - 1);
      fx -= x0;
      const uint8_t *p[4] = {src->data + (y0 * sw + x0) * bpp, src->data + (y0 * sw + x1) * bpp,
                             src->data + (y1 * sw + x0) * bpp, src->data + (y1 * sw + x1) * bpp};
      const double k[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
      double a = 0;
      for (int i = 0; i < 4; i++) a += k[i] * p[i][color];
      uint8_t *d = out + (y * dw + x) * bpp;
      for (int c = 0; c < color; c++) {
        double v = 0;
        for (int i = 0; i < 4; i++) v += k[i] * p[i][color] * p[i][c];
        d[c] = a > 0 ? (uint8_t)std::min(255L, lround(v / a)) : 0;
      }
      // la ampliacion emborrona el borde: se le devuelve algo de contraste
      d[color] = (uint8_t)std::min(255.0, std::max(0.0, (a - 127.5) * std::min(std::max(S, 1.0), 1.8) + 127.5));
    }
  }
  lv_img_dsc_t *n = new lv_img_dsc_t(*src);
  n->header.w = dw;
  n->header.h = dh;
  n->data_size = dw * dh * bpp;
  n->data = out;
  all[key] = n;
  copies[n] = true;
  return n;
}

const void *img(const void *src) {
  if (S == 1.0 || src == NULL || lv_img_src_get_type(src) != LV_IMG_SRC_VARIABLE) return src;
  return scaled((const lv_img_dsc_t *)src, S);
}

const void *img_at(const void *src, int size) {
  const lv_img_dsc_t *i = (const lv_img_dsc_t *)src;
  const double k = size * S / i->header.w;
  return k == 1.0 ? src : scaled(i, k);
}

const lv_coord_t *grid(const lv_coord_t *dsc) {
  if (S == 1.0 || dsc == NULL) return dsc;
  // LVGL guarda el puntero: las copias viven siempre y se comparten si coinciden
  static std::map<std::vector<lv_coord_t>, const lv_coord_t *> done;
  std::vector<lv_coord_t> v;
  for (const lv_coord_t *p = dsc; ; p++) {
    v.push_back(*p == LV_GRID_TEMPLATE_LAST ? *p : px(*p));
    if (*p == LV_GRID_TEMPLATE_LAST) break;
  }
  auto it = done.find(v);
  if (it != done.end()) return it->second;
  lv_coord_t *keep = new lv_coord_t[v.size()];
  std::copy(v.begin(), v.end(), keep);
  return done[v] = keep;
}

}
