#include "theme_colors.h"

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

void tc_apply(const std::string &ui_theme, const std::string &accent) {
  TcPalette p{};
  if (ui_theme == "medio")      theme_medio(p);
  else if (ui_theme == "claro") theme_claro(p);
  else                          theme_oscuro(p);

  uint32_t acc = accent_of(accent);
  if (!p.dark) acc = mix(acc, 0x000000, 0.78f);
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
