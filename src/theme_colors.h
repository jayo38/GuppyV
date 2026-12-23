#ifndef __THEME_COLORS_H__
#define __THEME_COLORS_H__
// Paleta de la interfaz vertical, elegida al arrancar (paso 5).
// Temas: "oscuro", "medio" (por defecto) y "claro"; acento: blue, red,
// green, purple, pink. Se aplican con tc_apply() antes de crear la UI.
#include <cstdint>
#include <string>
#include <vector>

#define TC_FIELDS(X) \
  X(ACCENT) X(CARD) X(BORDER) X(TITLE) X(WARN) X(TEAL) X(TEXT2) X(DANGER) \
  X(PURPLE) X(MUTED) X(OK) X(DANGER_DARK) X(BACK_BG) X(WHITE) X(BTN_NEUTRAL) \
  X(BTN_PRIMARY) X(BTN_PRIMARY2) X(CARD_HI) X(ACCENT_BG) X(TEAL_BG) X(DEEP) \
  X(YELLOW) X(CYAN) X(DISABLED) X(PILL) X(LINE) X(BAR_BG) X(ORANGE) X(ORANGE2) \
  X(CORAL) X(WARN_TEXT) X(TEXT_HI) X(TEXT_TABLE) X(CONSOLE_TEXT) X(SEL_TEXT) \
  X(ACCENT_LIGHT) X(ICON_DISABLED) X(INDIGO) X(ACCENT_GRAD) X(BLUE2) X(WARN_BG) \
  X(WARN_BG2) X(CARD_PRESSED) X(OK_BORDER) X(SCROLL_TRACK) X(ACCENT_BG2) \
  X(JOY_GRAD) X(TABLE_HEAD) X(ROW_ALT) X(OK_BG) X(ACCENT_BG3) X(CONSOLE_BG) \
  X(TEAL_BG2) X(BG)

struct TcPalette {
#define TC_X(n) uint32_t n;
  TC_FIELDS(TC_X)
#undef TC_X
  bool dark;
};

extern TcPalette tc_pal;

// ui_theme: oscuro | medio | claro ; accent: blue | red | green | purple | pink
// preset: gama completa (fondo, tarjetas, texto e iconos). Si existe, manda sobre
// los otros dos; vacio o desconocido = tema + acento.
void tc_apply(const std::string &ui_theme, const std::string &accent, const std::string &preset = "");
const std::vector<std::string> &tc_presets();

#define TC_ACCENT        (tc_pal.ACCENT)
#define TC_CARD          (tc_pal.CARD)
#define TC_BORDER        (tc_pal.BORDER)
#define TC_TITLE         (tc_pal.TITLE)
#define TC_WARN          (tc_pal.WARN)
#define TC_TEAL          (tc_pal.TEAL)
#define TC_TEXT2         (tc_pal.TEXT2)
#define TC_DANGER        (tc_pal.DANGER)
#define TC_PURPLE        (tc_pal.PURPLE)
#define TC_MUTED         (tc_pal.MUTED)
#define TC_OK            (tc_pal.OK)
#define TC_DANGER_DARK   (tc_pal.DANGER_DARK)
#define TC_BACK_BG       (tc_pal.BACK_BG)
#define TC_WHITE         (tc_pal.WHITE)
#define TC_BTN_NEUTRAL   (tc_pal.BTN_NEUTRAL)
#define TC_BTN_PRIMARY   (tc_pal.BTN_PRIMARY)
#define TC_BTN_PRIMARY2  (tc_pal.BTN_PRIMARY2)
#define TC_CARD_HI       (tc_pal.CARD_HI)
#define TC_ACCENT_BG     (tc_pal.ACCENT_BG)
#define TC_TEAL_BG       (tc_pal.TEAL_BG)
#define TC_DEEP          (tc_pal.DEEP)
#define TC_YELLOW        (tc_pal.YELLOW)
#define TC_CYAN          (tc_pal.CYAN)
#define TC_DISABLED      (tc_pal.DISABLED)
#define TC_PILL          (tc_pal.PILL)
#define TC_LINE          (tc_pal.LINE)
#define TC_BAR_BG        (tc_pal.BAR_BG)
#define TC_ORANGE        (tc_pal.ORANGE)
#define TC_ORANGE2       (tc_pal.ORANGE2)
#define TC_CORAL         (tc_pal.CORAL)
#define TC_WARN_TEXT     (tc_pal.WARN_TEXT)
#define TC_TEXT_HI       (tc_pal.TEXT_HI)
#define TC_TEXT_TABLE    (tc_pal.TEXT_TABLE)
#define TC_CONSOLE_TEXT  (tc_pal.CONSOLE_TEXT)
#define TC_SEL_TEXT      (tc_pal.SEL_TEXT)
#define TC_ACCENT_LIGHT  (tc_pal.ACCENT_LIGHT)
#define TC_ICON_DISABLED (tc_pal.ICON_DISABLED)
#define TC_INDIGO        (tc_pal.INDIGO)
#define TC_ACCENT_GRAD   (tc_pal.ACCENT_GRAD)
#define TC_BLUE2         (tc_pal.BLUE2)
#define TC_WARN_BG       (tc_pal.WARN_BG)
#define TC_WARN_BG2      (tc_pal.WARN_BG2)
#define TC_CARD_PRESSED  (tc_pal.CARD_PRESSED)
#define TC_OK_BORDER     (tc_pal.OK_BORDER)
#define TC_SCROLL_TRACK  (tc_pal.SCROLL_TRACK)
#define TC_ACCENT_BG2    (tc_pal.ACCENT_BG2)
#define TC_JOY_GRAD      (tc_pal.JOY_GRAD)
#define TC_TABLE_HEAD    (tc_pal.TABLE_HEAD)
#define TC_ROW_ALT       (tc_pal.ROW_ALT)
#define TC_OK_BG         (tc_pal.OK_BG)
#define TC_ACCENT_BG3    (tc_pal.ACCENT_BG3)
#define TC_CONSOLE_BG    (tc_pal.CONSOLE_BG)
#define TC_TEAL_BG2      (tc_pal.TEAL_BG2)
#define TC_BG            (tc_pal.BG)

/* Color para ir al lado de ACCENT: morado, o el siguiente de la paleta que no
 * sea de la misma gama (en los presets de un solo color, el del texto). */
uint32_t tc_second();

#endif // __THEME_COLORS_H__
