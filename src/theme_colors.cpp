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
  p.WARN = 0xF4B740; p.TEAL = 0x2EC4B6; p.DANGER = 0xEF5350; p.DANGER_DARK = 0xEF5350;
  p.PURPLE = 0xA66BFF; p.OK = 0x34C98B; p.YELLOW = 0xFFC94D; p.CYAN = 0x5BC8FF;
  p.ORANGE = 0xFF9A1F; p.ORANGE2 = 0xFF8A3D; p.CORAL = 0xFF5A5F; p.INDIGO = 0x7C8CFF;
  p.BLUE2 = 0x5B8CFF;
}

static void theme_medio(TcPalette &p) {
  base_common(p);
  p.dark = true;
  p.BG = 0x445465;
  p.CARD = p.BORDER = p.CARD_HI = 0x596B7E;
  p.BACK_BG = p.BTN_NEUTRAL = p.PILL = p.CARD_PRESSED = 0x6B7F94;
  p.DEEP = 0x34414F; p.DISABLED = 0x58636F; p.LINE = 0x56687B; p.BAR_BG = 0x3A4858;
  p.SCROLL_TRACK = 0x56687B; p.JOY_GRAD = 0x506276; p.ROW_ALT = 0x4C5D70;
  p.CONSOLE_BG = 0x3A4858;
  p.TITLE = 0xF2F6FA; p.TEXT2 = p.MUTED = 0xC6D0DA; p.WHITE = 0xFFFFFF;
  p.TEXT_HI = 0xF2F6FA; p.TEXT_TABLE = 0xEEF2F6; p.CONSOLE_TEXT = 0xDDE4EB;
  p.SEL_TEXT = 0xD4DCE5; p.ICON_DISABLED = 0x9AA6B2; p.WARN_TEXT = 0xF5E8C4;
}

static void theme_oscuro(TcPalette &p) {
  base_common(p);
  p.dark = true;
  p.BG = 0x293746;
  p.CARD = p.BORDER = p.CARD_HI = 0x3A4B5E;
  p.BACK_BG = p.BTN_NEUTRAL = p.PILL = p.CARD_PRESSED = 0x4A5D72;
  p.DEEP = 0x1F2A36; p.DISABLED = 0x3F4A57; p.LINE = 0x3A4859; p.BAR_BG = 0x222E3B;
  p.SCROLL_TRACK = 0x3A4859; p.JOY_GRAD = 0x34445A; p.ROW_ALT = 0x304050;
  p.CONSOLE_BG = 0x222E3B;
  p.TITLE = 0xF1F4F8; p.TEXT2 = p.MUTED = 0xA9B6C4; p.WHITE = 0xFFFFFF;
  p.TEXT_HI = 0xE6EBF5; p.TEXT_TABLE = 0xE6EAF2; p.CONSOLE_TEXT = 0xC4CCD8;
  p.SEL_TEXT = 0xBCC6D4; p.ICON_DISABLED = 0x8A96A3; p.WARN_TEXT = 0xEEDDB4;
}

static void theme_claro(TcPalette &p) {
  p.dark = false;
  p.BG = 0xD8DFE6;
  p.CARD = p.BORDER = p.CARD_HI = 0xC8D1DA;
  p.BACK_BG = p.BTN_NEUTRAL = p.PILL = p.CARD_PRESSED = 0xB6C2CE;
  p.DEEP = 0xBAC4CE; p.DISABLED = 0xC9CFD6; p.LINE = 0xBCC6D0; p.BAR_BG = 0xCBD3DB;
  p.SCROLL_TRACK = 0xBCC6D0; p.JOY_GRAD = 0xC2CCD6; p.ROW_ALT = 0xCFD7DF;
  p.CONSOLE_BG = 0xE6EBF0;
  p.TITLE = 0x18212B; p.TEXT2 = 0x4A5866; p.MUTED = 0x56636F; p.WHITE = 0x18212B;
  p.TEXT_HI = p.TEXT_TABLE = 0x1E2833; p.CONSOLE_TEXT = 0x26313D;
  p.SEL_TEXT = 0x34404D; p.ICON_DISABLED = 0x8A949E; p.WARN_TEXT = 0x6B4E10;
  // colores de estado mas oscuros para que se lean sobre fondo claro
  p.WARN = 0xB7790F; p.TEAL = 0x168A80; p.DANGER = p.DANGER_DARK = 0xD03B38;
  p.PURPLE = 0x7A45D6; p.OK = 0x17895A; p.YELLOW = 0xA87A00; p.CYAN = 0x1C86B8;
  p.ORANGE = 0xC8650A; p.ORANGE2 = 0xC9561A; p.CORAL = 0xD33F44; p.INDIGO = 0x4E5CD0;
  p.BLUE2 = 0x3E63D0;
}

static uint32_t accent_of(const std::string &name) {
  if (name == "red")    return 0xF0605D;
  if (name == "green")  return 0x3DBE7A;
  if (name == "purple") return 0x9B6BFF;
  if (name == "pink")   return 0xEC5F9A;
  return 0x5398FF; // blue
}

void tc_apply(const std::string &ui_theme, const std::string &accent) {
  TcPalette p{};
  if (ui_theme == "oscuro")     theme_oscuro(p);
  else if (ui_theme == "claro") theme_claro(p);
  else                          theme_medio(p);

  uint32_t acc = accent_of(accent);
  if (!p.dark) acc = mix(acc, 0x000000, 0.75f);
  p.ACCENT = p.BTN_PRIMARY = p.BTN_PRIMARY2 = p.ACCENT_GRAD = acc;
  p.ACCENT_LIGHT = p.dark ? mix(acc, 0xFFFFFF, 0.65f) : mix(acc, 0x000000, 0.8f);
  p.ACCENT_BG  = mix(acc, p.BG, 0.35f);
  p.ACCENT_BG2 = mix(acc, p.BG, 0.42f);
  p.ACCENT_BG3 = mix(acc, p.BG, 0.25f);
  p.TABLE_HEAD = mix(acc, p.BG, 0.20f);

  // fondos teñidos derivados del color de estado y el fondo
  p.TEAL_BG   = mix(p.TEAL, p.BG, 0.30f);
  p.TEAL_BG2  = mix(p.TEAL, p.BG, 0.15f);
  p.WARN_BG   = mix(p.WARN, p.BG, 0.25f);
  p.WARN_BG2  = mix(p.WARN, p.BG, 0.15f);
  p.OK_BORDER = mix(p.OK, p.BG, 0.60f);
  p.OK_BG     = mix(p.OK, p.BG, 0.45f);

  tc_pal = p;
}

// Valores validos antes de leer la config (por si algo se crea antes).
static struct TcInit { TcInit() { tc_apply("medio", "blue"); } } tc_init_once;
