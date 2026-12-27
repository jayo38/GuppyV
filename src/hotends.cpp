#include "hotends.h"
#include "calib_tools.h"
#include "config.h"
#include "portrait_ui.h"
#include "state.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cctype>
#include <vector>

namespace {

KWebSocketClient *ws = NULL;
std::mutex *lv_lock = NULL;
std::function<void()> changed;
lv_obj_t *overlay = NULL;
std::vector<std::string> shown;     // perfil de cada fila
lv_timer_t *restore_timer = NULL;
std::string fresh;                  // recien calibrado: ponerlo cuando vuelva Klipper

// pantalla del nombre
lv_obj_t *name_page = NULL, *step_name = NULL, *step_nozzle = NULL, *name_ta = NULL, *name_hint = NULL, *letters = NULL;
const char *NOZZLES[] = {"0.2", "0.4", "0.6", "0.8"};
lv_obj_t *noz_btns[4];
int nozzle = -1;                                             // cual de NOZZLES; -1, ninguna
std::function<std::string(const std::string &)> name_done;   // "" = bien; si no, que esta mal

const std::string PREFIX = "pid_profile extruder ";

json state(const std::string &path) {
  return State::get_instance()->get_data(json::json_pointer("/printer_state/" + path));
}

json &conf(const char *key) {
  Config *c = Config::get_instance();
  return c->get_json(c->df() + "hotends/" + key);
}

bool is_saved(const std::string &p) {
  if (p == "default") return true;
  json s = state("configfile/settings");
  return s.is_object() && s.contains(PREFIX + p);
}

std::vector<std::string> profiles() {
  std::vector<std::string> v = {"default"};
  json s = state("configfile/settings");
  if (s.is_object())
    for (auto &kv : s.items())
      if (kv.key().rfind(PREFIX, 0) == 0) v.push_back(kv.key().substr(PREFIX.size()));
  const std::string now = Hotends::current();
  if (std::find(v.begin(), v.end(), now) == v.end()) v.push_back(now);   // calibrado y sin guardar
  return v;
}

void remember(const std::string &p) {
  json &a = conf("active");
  if (a.is_string() && a.get<std::string>() == p) return;
  a = p;
  Config::get_instance()->save();
}

/* Una macro HOTEND PERFIL=nombre que carga el PID y lo recuerda por su cuenta */
bool has_macro() {
  json g = state("configfile/settings/gcode_macro hotend/gcode");
  if (!g.is_string()) return false;
  const std::string s = g.template get<std::string>();
  return s.find("params.PERFIL") != std::string::npos && s.find("PID_PROFILE") != std::string::npos;
}

void load(const std::string &p, bool tell) {
  const std::string g = has_macro() && is_saved(p) ? "HOTEND PERFIL=" + p
    : "PID_PROFILE LOAD=" + p + " HEATER=extruder KEEP_TARGET=1";
  ws->gcode_script(g, [p, tell](json &j) {
    if (j.contains("error")) return;   // el error ya sale como aviso
    std::lock_guard<std::mutex> lock(*lv_lock);
    remember(p);
    if (tell) KUtils::notify_toast("Hotend: " + Hotends::label(p));
  });
}

void close_list() {
  if (overlay == NULL) return;
  lv_obj_del_async(overlay);   // se cierra desde un boton suyo
  overlay = NULL;
}

void close_name() {
  if (name_page == NULL) return;
  lv_obj_del_async(name_page);
  name_page = NULL;
  letters = NULL;
}

/* "Grande 0.6" -> grande_06: en la configuracion solo minusculas, cifras y _ */
std::string to_profile(const std::string &s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    const unsigned char c = s[i];
    if (std::isalnum(c)) out += std::tolower(c);
    else if (c == 0xC3) out += 'n';   // ene: C3 B1 o C3 91
    else if (c >= 0x80) continue;
    else if (c == '.' && i > 0 && std::isdigit((unsigned char)s[i - 1])
             && i + 1 < s.size() && std::isdigit((unsigned char)s[i + 1])) continue;
    else if (!out.empty() && out.back() != '_') out += '_';
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  return out;
}

std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(' ');
  return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(' ') - a + 1);
}

void name_accept() {
  if (name_page == NULL) return;
  std::string n = trim(lv_textarea_get_text(name_ta));
  if (!n.empty() && nozzle >= 0) n += std::string(" ") + NOZZLES[nozzle];
  const std::string bad = name_done(n);
  if (bad.empty()) return;
  lv_label_set_text(name_hint, bad.c_str());
  lv_obj_set_style_text_color(name_hint, lv_color_hex(TC_WARN), 0);
}

void mark_nozzle() {
  for (int i = 0; i < 4; i++) {
    lv_obj_set_style_bg_color(noz_btns[i], lv_color_hex(i == nozzle ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(noz_btns[i], 0), i == nozzle ? lv_color_white() : lv_color_hex(TC_TITLE), 0);
  }
}

void style_keys(lv_obj_t *m, const lv_font_t *f) {
  lv_obj_set_style_bg_opa(m, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(m, 0, 0);
  lv_obj_set_style_pad_all(m, 0, 0);
  lv_obj_set_style_pad_gap(m, 6, 0);
  lv_obj_set_style_radius(m, 10, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(m, 0, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(m, lv_color_hex(TC_BTN_NEUTRAL), LV_PART_ITEMS);
  lv_obj_set_style_bg_color(m, lv_color_hex(TC_CARD_PRESSED), LV_PART_ITEMS | LV_STATE_PRESSED);
  lv_obj_set_style_text_color(m, lv_color_hex(TC_TITLE), LV_PART_ITEMS);
  lv_obj_set_style_text_font(m, f, LV_PART_ITEMS);
}

/* Vertical: varias letras por tecla, en el orden del teclado del movil. Al tocar una, sus letras
 * salen grandes bajo el nombre y ahi se elige. Los numeros entran directos. */
const char *PAD_ABC[] = {"qwe", "rty", "uiop", "\n", "asd", "fgh", "jklñ", "\n", "zxc", "vb", "nm", "\n",
                         "123", ". - _", "space", ""};
const char *PAD_123[] = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n",
                         "abc...", "0", "space", ""};
const char *NO_KEYS[] = {" ", ""};
std::string key_txt[4];
const char *key_map[5];
std::string key_now;   // la tecla cuyas letras estan a la vista

void show_letters(const std::string &k) {
  int n = 0;
  const std::string t = lv_textarea_get_text(name_ta);
  const bool up = t.empty() || t.back() == ' ';   // mayuscula al empezar palabra
  key_now = k;
  for (size_t i = 0; i < k.size() && n < 4; i++) {
    if (k[i] == ' ') continue;
    if ((unsigned char)k[i] >= 0x80) { key_txt[n] = up ? "Ñ" : "ñ"; i++; }   // dos bytes
    else key_txt[n] = std::string(1, up ? std::toupper((unsigned char)k[i]) : k[i]);
    key_map[n] = key_txt[n].c_str();
    n++;
  }
  key_map[n] = "";
  lv_btnmatrix_set_map(letters, n ? key_map : NO_KEYS);
  if (n) lv_obj_clear_flag(letters, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(letters, LV_OBJ_FLAG_HIDDEN);
}

void pad_cb(lv_event_t *e) {
  lv_obj_t *m = lv_event_get_target(e);
  const uint16_t id = lv_btnmatrix_get_selected_btn(m);
  const char *t = id == LV_BTNMATRIX_BTN_NONE ? NULL : lv_btnmatrix_get_btn_text(m, id);
  if (t == NULL) return;
  const std::string k = t;
  if (k == "space") { lv_textarea_add_char(name_ta, ' '); show_letters(""); }
  else if (k == "123") { show_letters(""); lv_btnmatrix_set_map(m, PAD_123); }
  else if (k == "abc...") lv_btnmatrix_set_map(m, PAD_ABC);
  else if (k.size() == 1) lv_textarea_add_text(name_ta, t);
  else show_letters(k);
}

lv_obj_t *btn(lv_obj_t *parent, const char *txt, uint32_t bg, uint32_t fg, lv_event_cb_t cb) {
  lv_obj_t *b = lv_btn_create(parent);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_center(pui_label(b, txt, &lv_font_montserrat_16, fg));
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  return b;
}

lv_obj_t *nozzle_btn(lv_obj_t *parent, int i) {
  noz_btns[i] = btn(parent, NOZZLES[i], TC_BTN_NEUTRAL, TC_TITLE, [](lv_event_t *e) {
    const int k = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e));
    nozzle = nozzle == k ? -1 : k;   // otro toque la quita
    mark_nozzle();
  });
  lv_obj_set_user_data(noz_btns[i], (void *)(intptr_t)i);
  lv_obj_set_style_pad_hor(noz_btns[i], 0, 0);
  return noz_btns[i];
}

lv_obj_t *wrap_hint(lv_obj_t *parent, const char *txt) {
  lv_obj_t *l = pui_label(parent, txt, &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  return l;
}

lv_obj_t *step(bool on) {
  lv_obj_t *s = lv_obj_create(name_page);
  lv_obj_remove_style_all(s);
  lv_obj_set_width(s, LV_PCT(100));
  lv_obj_set_flex_grow(s, 1);
  lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(s, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(s, 8, 0);
  if (!on) lv_obj_add_flag(s, LV_OBJ_FLAG_HIDDEN);
  return s;
}

void steps_foot(lv_obj_t *parent, const char *ok, lv_event_cb_t back, lv_event_cb_t next) {
  lv_obj_t *foot = pui_row(parent);
  lv_obj_t *no = btn(foot, LV_SYMBOL_LEFT "  Back", TC_BACK_BG, TC_TITLE, back);
  lv_obj_t *go = btn(foot, ok, TC_BTN_PRIMARY, TC_WHITE, next);
  lv_obj_set_style_text_color(lv_obj_get_child(go, 0), lv_color_white(), 0);
  for (lv_obj_t *b : {no, go}) {
    lv_obj_set_size(b, 10, 44);
    lv_obj_set_flex_grow(b, 1);
  }
}

/* Vertical: primero el nombre y luego la boquilla. "r" es la fila del nombre */
void portrait_steps(lv_obj_t *r, const char *hint, const char *ok) {
  step_name = step(true);
  step_nozzle = step(false);

  lv_obj_t *del = btn(r, LV_SYMBOL_BACKSPACE, TC_DANGER, TC_WHITE, NULL);
  lv_obj_set_size(del, 54, LV_PCT(100));
  lv_obj_set_style_radius(del, 0, 0);
  lv_obj_set_style_clip_corner(r, true, 0);
  lv_obj_set_style_text_color(lv_obj_get_child(del, 0), lv_color_white(), 0);
  lv_obj_set_style_text_font(lv_obj_get_child(del, 0), &lv_font_montserrat_20, 0);
  auto erase = [](lv_event_t *) { lv_textarea_del_char(name_ta); show_letters(""); };
  lv_obj_add_event_cb(del, erase, LV_EVENT_SHORT_CLICKED, NULL);
  lv_obj_add_event_cb(del, erase, LV_EVENT_LONG_PRESSED_REPEAT, NULL);

  lv_obj_t *bar = lv_obj_create(step_name);   // el hueco se queda aunque no haya letras
  lv_obj_remove_style_all(bar);
  lv_obj_set_size(bar, LV_PCT(84), 52);
  letters = lv_btnmatrix_create(bar);
  lv_obj_set_size(letters, LV_PCT(100), LV_PCT(100));
  style_keys(letters, &lv_font_montserrat_20);
  lv_obj_set_style_bg_color(letters, lv_color_hex(TC_CARD), LV_PART_ITEMS);
  lv_obj_set_style_border_width(letters, 1, LV_PART_ITEMS);
  lv_obj_set_style_border_color(letters, lv_color_hex(TC_ACCENT), LV_PART_ITEMS);
  show_letters("");
  lv_obj_add_event_cb(letters, [](lv_event_t *) {
    const uint16_t id = lv_btnmatrix_get_selected_btn(letters);
    const char *t = id == LV_BTNMATRIX_BTN_NONE ? NULL : lv_btnmatrix_get_btn_text(letters, id);
    if (t == NULL) return;
    lv_textarea_add_text(name_ta, t);
    show_letters(std::string(key_now));   // siguen ahi, por si la letra se repite
  }, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_t *pad = lv_btnmatrix_create(step_name);
  lv_btnmatrix_set_map(pad, PAD_ABC);
  lv_obj_set_width(pad, LV_PCT(100));
  lv_obj_set_flex_grow(pad, 1);
  style_keys(pad, &lv_font_montserrat_20);
  lv_obj_add_event_cb(pad, pad_cb, LV_EVENT_VALUE_CHANGED, NULL);
  steps_foot(step_name, "Next", [](lv_event_t *) { close_name(); }, [](lv_event_t *) {
    if (trim(lv_textarea_get_text(name_ta)).empty()) { KUtils::notify_toast("Type a name, for example Large."); return; }
    lv_obj_add_flag(step_name, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(lv_obj_get_parent(name_ta), LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(step_nozzle, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text_fmt(lv_obj_get_child(step_nozzle, 0), "%s: which nozzle?", trim(lv_textarea_get_text(name_ta)).c_str());
  });

  pui_label(step_nozzle, "", &lv_font_montserrat_16, TC_TITLE);
  lv_obj_t *g = lv_obj_create(step_nozzle);
  lv_obj_remove_style_all(g);
  lv_obj_set_size(g, LV_PCT(100), LV_PCT(50));
  static const lv_coord_t c[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(g, c, c);
  lv_obj_set_style_pad_gap(g, 8, 0);
  for (int i = 0; i < 4; i++) {
    lv_obj_set_grid_cell(nozzle_btn(g, i), LV_GRID_ALIGN_STRETCH, i % 2, 1, LV_GRID_ALIGN_STRETCH, i / 2, 1);
    lv_obj_set_style_text_font(lv_obj_get_child(noz_btns[i], 0), &lv_font_montserrat_20, 0);
  }
  mark_nozzle();
  std::string h = hint;   // estrecho: el salto de linea dejaria una palabra suelta
  std::replace(h.begin(), h.end(), '\n', ' ');
  name_hint = wrap_hint(step_nozzle, h.c_str());
  steps_foot(step_nozzle, ok, [](lv_event_t *) {
    lv_obj_add_flag(step_nozzle, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(step_name, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(lv_obj_get_parent(name_ta), LV_OBJ_FLAG_HIDDEN);
  }, [](lv_event_t *) { name_accept(); });
}

void ask_name(const char *title, const char *hint, const std::string &text, const char *ok,
              std::function<std::string(const std::string &)> done) {
  close_name();
  name_done = done;
  name_page = lv_obj_create(lv_layer_top());
  lv_obj_set_size(name_page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(name_page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_radius(name_page, 0, 0);
  lv_obj_set_style_border_width(name_page, 0, 0);
  lv_obj_set_style_bg_color(name_page, lv_color_hex(TC_BG), 0);
  lv_obj_set_style_bg_opa(name_page, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(name_page, 8, 0);
  lv_obj_set_style_pad_row(name_page, 6, 0);
  lv_obj_set_flex_flow(name_page, LV_FLEX_FLOW_COLUMN);
  pui_title(name_page, title);

  // "Grande 0.6": el numero ya va en su boton
  std::string name = text;
  nozzle = -1;
  for (int i = 0; i < 4; i++) {
    const std::string z = std::string(" ") + NOZZLES[i];
    if (name.size() > z.size() && name.compare(name.size() - z.size(), z.size(), z) == 0) {
      name.resize(name.size() - z.size());
      nozzle = i;
      break;
    }
  }

  const bool land = ui::landscape();
  lv_obj_t *r = pui_row(name_page);
  lv_obj_t *box = land ? lv_obj_create(r) : r;   // en vertical, con borrar dentro
  lv_obj_set_height(box, land ? 42 : 48);
  lv_obj_set_style_pad_all(box, 0, 0);
  lv_obj_set_style_radius(box, 10, 0);
  lv_obj_set_style_bg_color(box, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(box, 1, 0);
  lv_obj_set_style_border_color(box, lv_color_hex(TC_BORDER), 0);
  if (land) {
    lv_obj_set_width(box, 10);
    lv_obj_set_flex_grow(box, 1);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  }
  name_ta = lv_textarea_create(box);
  lv_obj_set_style_bg_opa(name_ta, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(name_ta, 0, 0);
  lv_obj_set_style_text_font(name_ta, &lv_font_montserrat_18, 0);
  lv_textarea_set_one_line(name_ta, true);
  lv_textarea_set_max_length(name_ta, 12);
  lv_textarea_set_accepted_chars(name_ta, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZñÑ0123456789 .-_");
  lv_textarea_set_placeholder_text(name_ta, "Name");
  lv_textarea_set_text(name_ta, name.c_str());
  lv_obj_set_width(name_ta, 10);
  lv_obj_set_flex_grow(name_ta, 1);
  lv_obj_add_state(name_ta, LV_STATE_FOCUSED);

  if (!land) {
    portrait_steps(r, hint, ok);
    return;
  }
  for (int i = 0; i < 4; i++) lv_obj_set_size(nozzle_btn(r, i), 44, 42);
  mark_nozzle();
  name_hint = wrap_hint(name_page, hint);
  lv_obj_set_style_pad_ver(name_hint, 6, 0);   // aire entre el nombre y el teclado

  lv_obj_t *go = btn(r, ok, TC_BTN_PRIMARY, TC_WHITE, [](lv_event_t *) { name_accept(); });
  lv_obj_set_size(go, 74, 42);
  lv_obj_set_style_text_color(lv_obj_get_child(go, 0), lv_color_white(), 0);
  lv_obj_t *kb = lv_keyboard_create(name_page);
  lv_obj_set_width(kb, LV_PCT(100));   // llena lo que queda
  lv_obj_set_flex_grow(kb, 1);
  lv_obj_set_style_text_font(kb, &lv_font_montserrat_18, LV_PART_ITEMS);
  lv_keyboard_set_mode(kb, name.empty() ? LV_KEYBOARD_MODE_TEXT_UPPER : LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(kb, name_ta);
  pui_kb_back(kb);
  lv_obj_add_event_cb(kb, [](lv_event_t *) { name_accept(); }, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(kb, [](lv_event_t *) { close_name(); }, LV_EVENT_CANCEL, NULL);
}

void add_hotend() {
  close_list();
  ask_name("Add hotend", "Fit the new hotend first, with the printer off.\nNext: temperature and calibration.",
    "", "Next", [](const std::string &n) -> std::string {
    const std::string p = to_profile(n);
    if (p.empty()) return "Type a name, for example Large.";
    for (auto &q : profiles())
      if (q == p || Hotends::label(q) == n) return "There is already a hotend with that name.";
    close_name();
    CalibTools::calibrate_hotend(*ws, p, n, [p, n]() {
      conf("names")[p] = n;
      Config::get_instance()->save();
      fresh = p;
    });
    return "";
  });
}

void rename(const std::string &p) {
  close_list();
  ask_name("Rename hotend", "Only the name on this screen changes.", Hotends::label(p), "Save",
    [p](const std::string &n) -> std::string {
    if (n.empty()) return "Type a name, for example Large.";
    for (auto &q : profiles())
      if (q != p && Hotends::label(q) == n) return "There is already a hotend with that name.";
    conf("names")[p] = n;
    Config::get_instance()->save();
    close_name();
    if (changed) changed();
    Hotends::open();
    return "";
  });
}

bool blocked() {
  if (KUtils::is_printing()) { KUtils::notify_locked(); return true; }
  if (CalibTools::running()) { KUtils::notify_toast("A calibration is already running.", 2500); return true; }
  return false;
}

}  // namespace

void Hotends::setup(KWebSocketClient &w, std::mutex &lock, std::function<void()> on_change) {
  ws = &w;
  lv_lock = &lock;
  changed = on_change;
}

bool Hotends::supported() { return state("extruder/pid_profile").is_string(); }

std::string Hotends::current() {
  json p = state("extruder/pid_profile");
  return p.is_string() ? p.template get<std::string>() : "default";
}

/* El nombre puesto en la pantalla; si no, el del perfil: grande_06 -> Grande 0.6 */
std::string Hotends::label(const std::string &p) {
  const json &n = conf("names");
  if (n.is_object() && n.contains(p) && n[p].is_string()) return n[p].get<std::string>();
  std::string s = p;
  const size_t z = s.size();
  if (z > 3 && s[z - 3] == '_' && s[z - 2] == '0' && std::isdigit((unsigned char)s[z - 1])) s.insert(z - 1, ".");
  std::replace(s.begin(), s.end(), '_', ' ');
  if (!s.empty()) s[0] = std::toupper((unsigned char)s[0]);
  return s;
}

void Hotends::init() {
  if (restore_timer) lv_timer_del(restore_timer);
  restore_timer = NULL;
  close_list();
  if (changed) changed();
  if (!supported()) return;
  if (fresh.empty() && has_macro()) return;   // lo recuerda ella
  // con la macro, detras de su arranque, que pone el de antes
  restore_timer = lv_timer_create([](lv_timer_t *) {
    restore_timer = NULL;
    std::string want = fresh;
    fresh.clear();
    if (want.empty() || !is_saved(want)) {
      want.clear();
      const json &a = conf("active");
      if (a.is_string()) want = a.get<std::string>();
    }
    if (want.empty() || want == Hotends::current() || !is_saved(want) || KUtils::is_printing()) return;
    spdlog::info("hotend: loading {}", want);
    load(want, true);
  }, has_macro() ? 5000 : 1500, NULL);
  lv_timer_set_repeat_count(restore_timer, 1);
}

void Hotends::consume(json &j) {
  auto &p = j["/params/0/extruder/pid_profile"_json_pointer];
  if (!p.is_string()) return;
  // cambiado aqui, en Mainsail o con una macro
  if (is_saved(p.get<std::string>())) remember(p.get<std::string>());
  else fresh = p.get<std::string>();   // calibrado fuera (Mainsail): ponerlo si lo guardan
  if (changed) changed();
}

void Hotends::open() {
  if (overlay != NULL || blocked()) return;
  overlay = lv_obj_create(lv_layer_top());
  KUtils::style_dialog_overlay(overlay);
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_add_event_cb(overlay, [](lv_event_t *e) {
    if (lv_event_get_target(e) == lv_event_get_current_target(e)) close_list();
  }, LV_EVENT_CLICKED, NULL);
  lv_obj_t *box = lv_obj_create(overlay);
  KUtils::style_dialog_box(box);
  lv_obj_set_size(box, std::min<lv_coord_t>(ui::landscape() ? 380 : 256, ui::width() - 16), LV_SIZE_CONTENT);
  lv_obj_center(box);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, 10, 0);

  pui_title(box, "Hotend");
  lv_obj_t *body = pui_list(box);
  lv_obj_set_flex_grow(body, 0);
  lv_obj_set_height(body, LV_SIZE_CONTENT);
  lv_obj_set_style_max_height(body, ui::height() - 170, 0);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);

  shown = profiles();
  const std::string now = current();
  for (size_t i = 0; i < shown.size(); i++) {
    const bool on = shown[i] == now;
    lv_obj_t *r = pui_card(body, on ? TC_ACCENT : TC_BORDER, TC_BTN_NEUTRAL);
    lv_obj_set_height(r, 46);
    lv_obj_set_style_pad_ver(r, 0, 0);
    lv_obj_set_style_pad_left(r, 14, 0);
    lv_obj_set_style_pad_right(r, 4, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(r, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_user_data(r, (void *)(intptr_t)i);
    lv_obj_add_event_cb(r, [](lv_event_t *e) {
      const std::string p = shown[(size_t)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e))];
      close_list();
      if (p != Hotends::current() && !blocked()) load(p, true);
    }, LV_EVENT_CLICKED, NULL);
    lv_obj_t *n = pui_label(r, label(shown[i]).c_str(), &lv_font_montserrat_16, TC_TITLE);
    lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
    lv_obj_set_size(n, 10, 20);
    lv_obj_set_flex_grow(n, 1);
    if (on) pui_label(r, LV_SYMBOL_OK, &lv_font_montserrat_16, TC_ACCENT);
    lv_obj_t *ed = btn(r, LV_SYMBOL_EDIT, TC_BTN_NEUTRAL, TC_TEXT2, [](lv_event_t *e) {
      rename(shown[(size_t)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e))]);
    });
    lv_obj_set_style_bg_opa(ed, LV_OPA_TRANSP, 0);
    lv_obj_set_size(ed, 42, 40);
    lv_obj_set_user_data(ed, (void *)(intptr_t)i);
  }

  lv_obj_t *hint = pui_label(box, "Pick the one fitted now: each has its own PID.", &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_set_width(hint, LV_PCT(100));
  lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);

  lv_obj_t *foot = pui_row(box);
  lv_obj_t *add = btn(foot, LV_SYMBOL_PLUS "  Add", TC_BTN_PRIMARY, TC_WHITE, [](lv_event_t *) { add_hotend(); });
  lv_obj_set_style_text_color(lv_obj_get_child(add, 0), lv_color_white(), 0);
  lv_obj_t *cl = btn(foot, "Close", TC_BTN_NEUTRAL, TC_TITLE, [](lv_event_t *) { close_list(); });
  for (lv_obj_t *b : {add, cl}) {
    lv_obj_set_size(b, 10, 42);
    lv_obj_set_flex_grow(b, 1);
  }
}
