#include "theme_colors.h"

#include <algorithm>
#include <cmath>

// Tema por defecto (Medio). tc_apply() lo rehace al arrancar.
TcPalette tc_pal;

static uint32_t mix(uint32_t a, uint32_t b, float t) {
  // t = peso de a (0..1)
  uint32_t r = 0;
  for (int s = 0; s <= 16; s += 8) {
    float ca = (a >> s) & 0xFF, cb = (b >> s) & 0xFF;
    uint32_t c = (uint32_t)(ca * t + cb * (1.0f - t) + 0.5f);
    r |= (c & 0xFF) << s;
  }
  return r;
}

static void base_common(TcPalette &p) {
  p.WARN = 0xF59E0B; p.TEAL = 0x14B8A6; p.DANGER = 0xEF4444; p.DANGER_DARK = 0x991B1B;
  p.PURPLE = 0xA855F7; p.OK = 0x22C55E; p.YELLOW = 0xFACC15; p.CYAN = 0x38BDF8;
  p.ORANGE = 0xFF6B35; p.ORANGE2 = 0xFB923C; p.CORAL = 0xF43F5E; p.INDIGO = 0x818CF8;
  p.BLUE2 = 0x60A5FA;
}

static void theme_medio(TcPalette &p) {
  /* Grafito 2026 calibrado para LCD de bajo contraste (alternativa al negro puro). */
  base_common(p);
  p.dark = true;
  p.BG = 0x141821;
  p.CARD = 0x1E2432; p.CARD_HI = 0x262E3F; p.BORDER = 0x334057;
  p.BACK_BG = 0x252D3E; p.BTN_NEUTRAL = 0x252D3E; p.PILL = 0x252D3E; p.CARD_PRESSED = 0x323D52;
  p.DEEP = 0x0F131B; p.DISABLED = 0x202634; p.LINE = 0x2A3347; p.BAR_BG = 0x10141C;
  p.SCROLL_TRACK = 0x2A3347; p.JOY_GRAD = 0x232B3B; p.ROW_ALT = 0x191F2B;
  p.CONSOLE_BG = 0x0F131B;
  p.TITLE = 0xF1F5F9; p.TEXT2 = 0x9CA9BC; p.MUTED = 0x768396; p.WHITE = 0xFFFFFF;
  p.TEXT_HI = 0xE8EEF5; p.TEXT_TABLE = 0xE2E8F0; p.CONSOLE_TEXT = 0xD5DCE6;
  p.SEL_TEXT = 0xC2CDDC; p.ICON_DISABLED = 0x64748B; p.WARN_TEXT = 0xFDE68A;
}

static void theme_oscuro(TcPalette &p) {
  /* Negro carbon 2026 (estilo iOS / Spotify / Bambu Lab):
   * fondo negro profundo con tarjetas y bordes de alto contraste. */
  base_common(p);
  p.dark = true;
  p.BG = 0x080B10;
  p.CARD = 0x151A24; p.CARD_HI = 0x1D2432; p.BORDER = 0x2B364B;
  p.BACK_BG = 0x1E2534; p.BTN_NEUTRAL = 0x1E2534; p.PILL = 0x1E2534; p.CARD_PRESSED = 0x2D384D;
  p.DEEP = 0x0E121A; p.DISABLED = 0x181D27; p.LINE = 0x222B3C; p.BAR_BG = 0x0D1017;
  p.SCROLL_TRACK = 0x222B3C; p.JOY_GRAD = 0x1B2230; p.ROW_ALT = 0x121721;
  p.CONSOLE_BG = 0x0C1017;
  p.TITLE = 0xF8FAFC; p.TEXT2 = 0x94A3B8; p.MUTED = 0x64748B; p.WHITE = 0xFFFFFF;
  p.TEXT_HI = 0xEFF4FA; p.TEXT_TABLE = 0xE2E8F0; p.CONSOLE_TEXT = 0xD8E0EA;
  p.SEL_TEXT = 0xC0CAD8; p.ICON_DISABLED = 0x525D6E; p.WARN_TEXT = 0xFDE68A;
}

static void theme_claro(TcPalette &p) {
  /* Light 2026 estilo iOS: fondo gris hielo suave + tarjetas blancas puras + bordes limpios */
  p.dark = false;
  p.BG = 0xEDF1F6;
  p.CARD = 0xFFFFFF; p.CARD_HI = 0xF4F7FB; p.BORDER = 0xCBD5E1;
  p.BACK_BG = 0xE2E8F0; p.BTN_NEUTRAL = 0xE2E8F0; p.PILL = 0xE2E8F0; p.CARD_PRESSED = 0xCBD5E1;
  p.DEEP = 0xE2E8F0; p.DISABLED = 0xE2E8F0; p.LINE = 0xCBD5E1; p.BAR_BG = 0xF8FAFC;
  p.SCROLL_TRACK = 0xCBD5E1; p.JOY_GRAD = 0xE2E8F0; p.ROW_ALT = 0xF1F5F9;
  p.CONSOLE_BG = 0xFFFFFF;
  p.TITLE = 0x161E29; p.TEXT2 = 0x4A5868; p.MUTED = 0x5B6978; p.WHITE = 0x161E29;
  p.TEXT_HI = p.TEXT_TABLE = 0x1C2633; p.CONSOLE_TEXT = 0x24303D;
  p.SEL_TEXT = 0x334150; p.ICON_DISABLED = 0x8E9AA8; p.WARN_TEXT = 0x6B4E10;
  // colores de estado mas oscuros para que se lean sobre fondo claro
  p.WARN = 0xB7790F; p.TEAL = 0x13887E; p.DANGER = p.DANGER_DARK = 0xD03B38;
  p.PURPLE = 0x7A45D6; p.OK = 0x168A59; p.YELLOW = 0xA87A00; p.CYAN = 0x1A84B8;
  p.ORANGE = 0xC8650A; p.ORANGE2 = 0xC9561A; p.CORAL = 0xD33F44; p.INDIGO = 0x4E5CD0;
  p.BLUE2 = 0x3B66D6;
}

static uint32_t accent_of(const std::string &name) {
  if (name == "red")    return 0xEF4444;
  if (name == "green")  return 0x16A34A;
  if (name == "purple") return 0xA855F7;
  if (name == "pink")   return 0xEC4899;
  return 0x3B82F6; // blue (iOS / Linear)
}

/* Presets. Los colores de estado (OK, WARN, DANGER) no cambian: significan lo
 * mismo en todos. ACC lleva texto blanco encima, asi que no puede ser muy claro. */
struct Preset {
  const char *name;
  bool dark;
  uint32_t bg, card, border, text2, acc;
  uint32_t nozzle, violet, teal, sky, gold;   // iconos
};

static const Preset PRESETS[] = {
  // Fondo negro y un solo color
  {"Black Blue",   true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x2F6FED, 0x5B9BFF, 0x8AB8FF, 0x5B9BFF, 0x8AB8FF, 0x8AB8FF},
  {"Black Purple", true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x8B3FF0, 0xB583FF, 0xCDAAFF, 0xB583FF, 0xCDAAFF, 0xCDAAFF},
  {"Black Red",    true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xDC2626, 0xFF6B6B, 0xFF9A9A, 0xFF6B6B, 0xFF9A9A, 0xFF9A9A},
  {"Black Green",  true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x15903F, 0x3DDC75, 0x8AEFAE, 0x3DDC75, 0x8AEFAE, 0x8AEFAE},
  {"Black Orange", true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xD9600F, 0xFF9142, 0xFFB884, 0xFF9142, 0xFFB884, 0xFFB884},
  {"Black Pink",   true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xDB2777, 0xFF6CB0, 0xFFA6D0, 0xFF6CB0, 0xFFA6D0, 0xFFA6D0},
  {"Black Gold",   true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xA87A14, 0xF2C14E, 0xE8DCC0, 0xF2C14E, 0xE8DCC0, 0xF2C14E},
  {"Black White",  true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x5F626B, 0xF4F4F5, 0xD4D4D8, 0xF4F4F5, 0xD4D4D8, 0xF4F4F5},
  // Fondo negro y colores que contrastan
  {"Volt",         true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x2563EB, 0xFF8A1F, 0x5AA2FF, 0xFF8A1F, 0xFFFFFF, 0xFFC46B},
  {"Unit 00",      true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x2A62C9, 0xFFD21F, 0xF4F6FA, 0xFFD21F, 0x7DB2FF, 0xFFD21F},
  {"Unit 01",      true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x7C2FE0, 0x86F13A, 0xB08BFF, 0x86F13A, 0xFF8A1F, 0x86F13A},
  {"Unit 02",      true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xD32222, 0xFF9A1F, 0xF4F4F5, 0x6EE05A, 0xFF9A1F, 0xFF9A1F},
  {"Joker",        true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x15903F, 0xB583FF, 0xB583FF, 0x3DDC75, 0xFFB020, 0xB583FF},
  {"Miami",        true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xE0358B, 0x22D3EE, 0xFF86C0, 0x22D3EE, 0x22D3EE, 0xFDE047},
  {"Cyber",        true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x0A83A6, 0xFDE047, 0xFF5CA8, 0x22D3EE, 0xFDE047, 0xFDE047},
  {"Galaxy",       true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x5B4BEA, 0xFF7AC6, 0xA99BFF, 0x4FD8F0, 0xFF7AC6, 0xFFD166},
  {"Fire Ice",     true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xDC3A1E, 0xFF8A4C, 0x8AD8FF, 0x8AD8FF, 0x8AD8FF, 0xFFC46B},
  {"Watermelon",   true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xE0355C, 0x4ADE80, 0xFF8FA6, 0x4ADE80, 0x4ADE80, 0xFF8FA6},
  {"Racing",       true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0xD81E2C, 0xF4F6FA, 0x5B9BFF, 0xF4F6FA, 0x5B9BFF, 0xF4F6FA},
  {"Retro",        true,  0x050506, 0x131316, 0x2E2E34, 0xA3A3AD, 0x0E8577, 0xFF9142, 0xF6E3B4, 0xFF9142, 0xF6E3B4, 0xF6E3B4},
  // Fondo tenido
  {"Ocean",        true,  0x04121C, 0x0B2233, 0x1C4660, 0x8FB4C9, 0x0E86C4, 0xFF8A5C, 0x7C9CFF, 0x2DD4BF, 0x67E8F9, 0xFFD166},
  {"Synthwave",    true,  0x120A24, 0x1F1338, 0x452B73, 0xB6A3DB, 0xD9309F, 0xFF7A59, 0xA78BFA, 0x22D3EE, 0x60A5FA, 0xFDE047},
  {"Sunset",       true,  0x1A0D10, 0x2A171B, 0x573037, 0xD0A9A6, 0xE2572B, 0xFFA94D, 0xF472B6, 0xFBBF24, 0xFDA4AF, 0xFFD166},
  {"Forest",       true,  0x09130D, 0x13231A, 0x2B4A38, 0x9DBBA8, 0x2E8B57, 0xF0A15E, 0xB9A3E3, 0x5EEAD4, 0xA3E635, 0xE9C46A},
  {"Nord",         true,  0x242933, 0x2E3440, 0x4C566A, 0xB4BECF, 0x5E81AC, 0xD08770, 0xB48EAD, 0x8FBCBB, 0x88C0D0, 0xEBCB8B},
  // Claros
  {"White Blue",   false, 0xF2F3F5, 0xFFFFFF, 0xD3D6DC, 0x565B66, 0x1D5FD6, 0xC2500F, 0x1D5FD6, 0xC2500F, 0x1D5FD6, 0x8F6B00},
  {"White Red",    false, 0xF2F3F5, 0xFFFFFF, 0xD3D6DC, 0x565B66, 0xC92A2A, 0xC92A2A, 0x3A3F4A, 0xC92A2A, 0x3A3F4A, 0x8F6B00},
  {"White Purple", false, 0xF2F3F5, 0xFFFFFF, 0xD3D6DC, 0x565B66, 0x7433CC, 0x1F7F45, 0x7433CC, 0x1F7F45, 0x7433CC, 0x8F6B00},
  {"Sakura",       false, 0xFBEFF3, 0xFFFFFF, 0xEBC7D3, 0x74505E, 0xC93A6E, 0xC8590F, 0x8A4FC4, 0x1D8577, 0x3578B8, 0x9A7000},
  {"Mint",         false, 0xE9F6F0, 0xFFFFFF, 0xBFE0D1, 0x47655A, 0x14805E, 0xD0483C, 0x14805E, 0xD0483C, 0x2B7A9B, 0x8F6B00},
  {"Sand",         false, 0xF5EFE4, 0xFFFCF6, 0xDDCFB6, 0x685A44, 0xA8622A, 0xC2500F, 0x7D5AA6, 0x2F7F6D, 0x3A74A0, 0x8F6B00},
};

const std::vector<std::string> &tc_presets() {
  static const std::vector<std::string> names = [] {
    std::vector<std::string> v;
    for (auto &q : PRESETS) v.push_back(q.name);
    return v;
  }();
  return names;
}

static void apply_preset(TcPalette &p, const Preset &q) {
  if (q.dark) theme_oscuro(p); else theme_claro(p);
  auto up = [&](float t) { return mix(q.border, q.card, t); };
  p.BG = q.bg; p.CARD = q.card; p.BORDER = q.border;
  p.CARD_HI = up(0.25f); p.JOY_GRAD = up(0.25f); p.LINE = p.SCROLL_TRACK = up(0.6f);
  p.BACK_BG = p.BTN_NEUTRAL = p.PILL = up(0.4f); p.CARD_PRESSED = up(0.85f);
  p.DEEP = q.dark ? mix(q.bg, q.card, 0.6f) : up(0.35f);
  p.DISABLED = q.dark ? mix(q.bg, q.card, 0.35f) : up(0.35f);
  p.BAR_BG = mix(q.card, q.bg, 0.4f); p.ROW_ALT = mix(q.bg, q.card, 0.5f);
  p.CONSOLE_BG = q.dark ? mix(q.bg, q.card, 0.7f) : q.card;
  p.TEXT2 = q.text2; p.MUTED = mix(q.text2, q.card, q.dark ? 0.72f : 0.85f);
  p.ICON_DISABLED = mix(q.text2, q.card, 0.5f);
  p.ORANGE = p.ORANGE2 = q.nozzle; p.PURPLE = p.INDIGO = q.violet; p.TEAL = q.teal;
  p.CYAN = p.BLUE2 = q.sky; p.YELLOW = q.gold;
}

void tc_apply(const std::string &ui_theme, const std::string &accent, const std::string &preset) {
  TcPalette p{};
  const Preset *pre = nullptr;
  for (auto &q : PRESETS) if (preset == q.name) pre = &q;
  if (pre)                      apply_preset(p, *pre);
  else if (ui_theme == "medio")      theme_medio(p);
  else if (ui_theme == "claro") theme_claro(p);
  else                          theme_oscuro(p);

  uint32_t acc = accent_of(accent);
  if (pre) acc = pre->acc;
  else if (!p.dark) acc = mix(acc, 0x000000, 0.78f);
  p.ACCENT = p.BTN_PRIMARY = p.BTN_PRIMARY2 = p.ACCENT_GRAD = acc;
  p.ACCENT_LIGHT = p.dark ? mix(acc, 0xFFFFFF, 0.55f) : mix(acc, 0x000000, 0.8f);
  p.ACCENT_BG  = mix(acc, p.CARD, p.dark ? 0.22f : 0.16f);
  p.ACCENT_BG2 = mix(acc, p.CARD, p.dark ? 0.30f : 0.22f);
  p.ACCENT_BG3 = mix(acc, p.BG,   p.dark ? 0.18f : 0.12f);
  p.TABLE_HEAD = mix(acc, p.BG,   p.dark ? 0.18f : 0.12f);

  // fondos teñidos derivados del color de estado y el fondo
  p.TEAL_BG   = mix(p.TEAL, p.CARD, 0.22f);
  p.TEAL_BG2  = mix(p.TEAL, p.BG,   0.15f);
  p.WARN_BG   = mix(p.WARN, p.CARD, 0.20f);
  p.WARN_BG2  = mix(p.WARN, p.BG,   0.14f);
  p.OK_BORDER = mix(p.OK, p.CARD,   0.55f);
  p.OK_BG     = mix(p.OK, p.CARD,   0.22f);

  tc_pal = p;
}

// Valores validos antes de leer la config (por si algo se crea antes).
static struct TcInit { TcInit() { tc_apply("oscuro", "blue"); } } tc_init_once;

static void hue_sat(uint32_t c, float &h, float &s) {
  const float r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
  const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
  s = mx > 0 ? d / mx : 0;
  if (d <= 0) h = 0;
  else if (mx == r) h = 60 * (g - b) / d;
  else if (mx == g) h = 60 * (b - r) / d + 120;
  else h = 60 * (r - g) / d + 240;
  if (h < 0) h += 360;
}

uint32_t tc_second() {
  float ha, sa;
  hue_sat(tc_pal.ACCENT, ha, sa);
  for (uint32_t c : {tc_pal.PURPLE, tc_pal.CYAN, tc_pal.YELLOW}) {
    float h, s;
    hue_sat(c, h, s);
    if ((s < 0.2f) != (sa < 0.2f)) return c;   // gris o blanco junto a un color
    const float d = std::fabs(h - ha);
    if (std::min(d, 360 - d) >= 40) return c;
  }
  return tc_pal.TITLE;
}
