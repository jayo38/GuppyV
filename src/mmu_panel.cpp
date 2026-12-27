#include "mmu_panel.h"
#include "state.h"
#include "utils.h"
#include "theme_colors.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <functional>
#include <cctype>

LV_IMG_DECLARE(back);
LV_IMG_DECLARE(load_filament_img);
LV_IMG_DECLARE(unload_filament_img);
LV_IMG_DECLARE(extrude_img);
LV_IMG_DECLARE(home);
LV_IMG_DECLARE(refresh_img);
LV_IMG_DECLARE(cancel);

static const int GATE_BYPASS = -2;

static int jint(const json &j, const char *k, int def) {
  if (j.contains(k) && j[k].is_number()) return j[k].template get<int>();
  return def;
}

static std::string jstr(const json &j, const char *k) {
  if (j.contains(k) && j[k].is_string()) return j[k].template get<std::string>();
  return "";
}

static bool jbool(const json &j, const char *k, bool def) {
  if (!j.contains(k)) return def;
  if (j[k].is_boolean()) return j[k].template get<bool>();
  if (j[k].is_number()) return j[k].template get<int>() != 0;
  return def;
}

/* gate_color: "FF8800", "#ff8800", "ff8800ff" or a name / empty */
static bool parse_color(std::string s, lv_color_t &out) {
  if (!s.empty() && s[0] == '#') s = s.substr(1);
  if (s.size() != 6 && s.size() != 8) return false;
  for (char c : s) if (!isxdigit((unsigned char)c)) return false;
  out = lv_color_hex(std::stoul(s.substr(0, 6), nullptr, 16));
  return true;
}

MmuPanel::MmuPanel(KWebSocketClient &websocket, std::mutex &lock, ExtruderPanel &ep)
  : NotifyConsumer(lock)
  , ws(websocket)
  , extruder_panel(ep)
  , cont(lv_obj_create(lv_scr_act()))
  , title(lv_label_create(cont))
  , status1(lv_label_create(cont))
  , status2(lv_label_create(cont))
  , gates_cont(lv_obj_create(cont))
  , bypass_card(lv_obj_create(cont))
  , bypass_label(lv_label_create(bypass_card))
  , btn_grid(lv_obj_create(cont))
  , sensors_cont(lv_obj_create(cont))
  , load_btn(btn_grid, &load_filament_img, "Load", &MmuPanel::_handle_action, this)
  , unload_btn(btn_grid, &unload_filament_img, "Unload", &MmuPanel::_handle_action, this)
  , eject_btn(btn_grid, &cancel, "Eject", &MmuPanel::_handle_action, this)
  , home_btn(btn_grid, &home, "Home", &MmuPanel::_handle_action, this)
  , recover_btn(btn_grid, &refresh_img, "Recover", &MmuPanel::_handle_action, this)
  , extrude_btn(btn_grid, &extrude_img, "Extrude", &MmuPanel::_handle_action, this)
  , back_btn(cont, &back, "Back", &MmuPanel::_handle_action, this)
  , settings(websocket)
  , gear_btn(lv_btn_create(cont))
{
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, lv_pct(100), lv_pct(100));
  lv_obj_set_style_pad_all(cont, 8, 0);

  lv_label_set_text(title, "MMU");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(TC_TITLE), 0);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, 4, 2);

  // gear (top right) -> MMU Settings
  lv_obj_set_size(gear_btn, 38, 34);
  lv_obj_align(gear_btn, LV_ALIGN_TOP_RIGHT, 0, 0);
  lv_obj_set_style_bg_color(gear_btn, lv_color_hex(TC_BTN_NEUTRAL), 0);
  lv_obj_set_style_border_width(gear_btn, 1, 0);
  lv_obj_set_style_border_color(gear_btn, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_shadow_width(gear_btn, 0, 0);
  lv_obj_set_style_radius(gear_btn, 10, 0);
  lv_obj_t *gl = lv_label_create(gear_btn);
  lv_label_set_text(gl, LV_SYMBOL_SETTINGS);
  lv_obj_set_style_text_font(gl, &lv_font_montserrat_18, 0);
  lv_obj_set_style_text_color(gl, lv_color_hex(TC_TITLE), 0);
  lv_obj_center(gl);
  lv_obj_add_event_cb(gear_btn, [](lv_event_t *e) {
    ((MmuPanel *)e->user_data)->settings.foreground();
  }, LV_EVENT_CLICKED, this);

  lv_obj_set_style_text_font(status1, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(status1, lv_color_hex(TC_TEXT2), 0);
  lv_obj_align(status1, LV_ALIGN_TOP_LEFT, 4, 30);
  lv_label_set_text(status1, "");

  lv_obj_set_style_text_font(status2, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(status2, lv_color_hex(TC_MUTED), 0);
  lv_obj_set_width(status2, 150);
  lv_label_set_long_mode(status2, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(status2, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(status2, LV_ALIGN_TOP_RIGHT, -46, 10);
  lv_label_set_text(status2, "");

  // gate cards row
  lv_obj_set_style_pad_all(gates_cont, 0, 0);
  lv_obj_set_style_pad_column(gates_cont, 6, 0);
  lv_obj_set_style_pad_row(gates_cont, 6, 0);
  lv_obj_set_style_bg_opa(gates_cont, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(gates_cont, 0, 0);
  lv_obj_set_size(gates_cont, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(gates_cont, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(gates_cont, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(gates_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(gates_cont, LV_ALIGN_TOP_MID, 0, 68);

  // bypass card
  lv_obj_set_size(bypass_card, lv_pct(100), 28);
  lv_obj_set_style_radius(bypass_card, 10, 0);
  lv_obj_set_style_pad_all(bypass_card, 0, 0);
  lv_obj_set_style_bg_color(bypass_card, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_border_width(bypass_card, 2, 0);
  lv_obj_set_style_border_color(bypass_card, lv_color_hex(TC_CARD), 0);
  lv_obj_clear_flag(bypass_card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(bypass_card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_user_data(bypass_card, (void*)(intptr_t)GATE_BYPASS);
  lv_obj_add_event_cb(bypass_card, &MmuPanel::_handle_gate, LV_EVENT_SHORT_CLICKED, this);
  lv_obj_add_event_cb(bypass_card, [](lv_event_t *e) {
    ((MmuPanel*)e->user_data)->open_editor(GATE_BYPASS);
  }, LV_EVENT_LONG_PRESSED, this);
  lv_label_set_text(bypass_label, "Bypass");
  lv_obj_set_style_text_color(bypass_label, lv_color_hex(TC_TEXT2), 0);
  lv_obj_center(bypass_label);
  lv_obj_align(bypass_card, LV_ALIGN_TOP_MID, 0, 176);
  lv_obj_add_flag(bypass_card, LV_OBJ_FLAG_HIDDEN);

  // action buttons 3x2
  lv_obj_set_style_pad_all(btn_grid, 0, 0);
  lv_obj_set_style_pad_column(btn_grid, 6, 0);
  lv_obj_set_style_pad_row(btn_grid, 6, 0);
  lv_obj_set_style_bg_opa(btn_grid, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(btn_grid, 0, 0);
  lv_obj_clear_flag(btn_grid, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(btn_grid, lv_pct(100), 134);
  static lv_coord_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t rows[] = {64, 64, LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(btn_grid, cols, rows);

  ButtonContainer *btns[] = {&load_btn, &unload_btn, &eject_btn, &home_btn, &recover_btn, &extrude_btn};
  uint32_t accents[] = {TC_OK, TC_WARN, TC_DANGER, TC_ACCENT, TC_TEAL, TC_PURPLE};
  back_btn.make_wide(NULL, 0);
  lv_obj_set_size(back_btn.get_container(), lv_pct(100), 40);
  for (int i = 0; i < 6; i++) {
    btns[i]->make_compact(34, 130);
    btns[i]->set_accent(lv_color_hex(accents[i]));
    lv_obj_set_grid_cell(btns[i]->get_container(), LV_GRID_ALIGN_STRETCH, i % 3, 1,
                         LV_GRID_ALIGN_STRETCH, i / 3, 1);
  }
  lv_obj_align(btn_grid, LV_ALIGN_TOP_MID, 0, 210);
  lv_obj_align(back_btn.get_container(), LV_ALIGN_BOTTOM_MID, 0, 0);

  // non-gate sensors (extruder, toolhead...) as chips, above Back
  lv_obj_set_style_pad_all(sensors_cont, 0, 0);
  lv_obj_set_style_pad_column(sensors_cont, 6, 0);
  lv_obj_set_style_pad_row(sensors_cont, 4, 0);
  lv_obj_set_style_bg_opa(sensors_cont, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(sensors_cont, 0, 0);
  lv_obj_clear_flag(sensors_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(sensors_cont, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(sensors_cont, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_align(sensors_cont, LV_ALIGN_BOTTOM_LEFT, 0, -46);

  build_strip_and_pause();

  if (ui::landscape()) {
    /* Horizontal: bobinas a todo el ancho; debajo, 2 filas de 3 acciones y Back al lado */
    static lv_coord_t l_cols[] = {LV_GRID_FR(5), LV_GRID_FR(5), LV_GRID_FR(5), LV_GRID_FR(4), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t l_rows[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(btn_grid, l_cols, l_rows);
    lv_obj_set_parent(back_btn.get_container(), btn_grid);
    lv_obj_set_grid_cell(back_btn.get_container(), LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 0, 2);
    for (int i = 0; i < 6; i++) {   // icono al lado del texto: caben en poca altura
      lv_obj_set_flex_flow(btns[i]->get_container(), LV_FLEX_FLOW_ROW);
      lv_obj_set_style_pad_column(btns[i]->get_container(), 6, 0);
      lv_obj_set_width(btns[i]->get_label(), LV_SIZE_CONTENT);
    }
    lv_obj_set_size(btn_grid, lv_pct(100), ui::height() - 16 - 196);
    lv_obj_align(btn_grid, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_align(gates_cont, LV_ALIGN_TOP_MID, 0, 70);
    // sensores y aviso en el centro de la cabecera
    lv_obj_set_width(sensors_cont, LV_SIZE_CONTENT);
    lv_obj_align(sensors_cont, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_align(edit_hint, LV_ALIGN_TOP_MID, 0, 30);
    // la pausa tapa la cabecera, no las bobinas ni los botones
    lv_obj_set_width(pause_card, ui::width() - 16 - 46);
    lv_obj_align(pause_card, LV_ALIGN_TOP_LEFT, 0, 0);
  }

  ws.register_notify_update(this);
  lv_obj_move_background(cont);  // start hidden: boot must land on Home, not MMU
}

MmuPanel::~MmuPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
  ws.unregister_notify_update(this);
}

// called with lv_lock held (MainPanel::init)
void MmuPanel::init(json &m) {
  is_present = true;
  mmu = m;
  build_gates();
  refresh();
}

void MmuPanel::build_gates() {
  int n = jint(mmu, "num_gates", 0);
  if ((int)gates.size() == n) return;
  lv_obj_clean(gates_cont);
  gates.clear();
  const int max_row = ui::landscape() ? 8 : 4;
  int per_row = n <= max_row ? std::max(n, 1) : max_row;
  for (int i = 0; i < n; i++) {
    Gate g;
    g.card = lv_obj_create(gates_cont);
    lv_obj_set_size(g.card, lv_pct(100 / per_row - (ui::landscape() ? 1 : 3)), ui::landscape() ? 88 : 104);
    lv_obj_set_style_radius(g.card, 10, 0);
    lv_obj_set_style_pad_all(g.card, 4, 0);
    lv_obj_set_style_bg_color(g.card, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_border_width(g.card, 2, 0);
    lv_obj_clear_flag(g.card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g.card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(g.card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(g.card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_user_data(g.card, (void*)(intptr_t)i);
    lv_obj_add_event_cb(g.card, &MmuPanel::_handle_gate, LV_EVENT_SHORT_CLICKED, this);
    lv_obj_add_event_cb(g.card, [](lv_event_t *e) {
      MmuPanel *self = (MmuPanel*)e->user_data;
      self->open_editor((int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e)));
    }, LV_EVENT_LONG_PRESSED, this);

    // entry sensor dot (top-right corner)
    g.sensor = lv_obj_create(g.card);
    lv_obj_add_flag(g.sensor, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g.sensor, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(g.sensor, 8, 8);
    lv_obj_set_style_radius(g.sensor, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(g.sensor, 1, 0);
    lv_obj_align(g.sensor, LV_ALIGN_TOP_RIGHT, -1, 1);

    /* Anillo grueso de carrete estilo Bambu AMS / Anycubic ACE con numero dentro */
    g.swatch = lv_obj_create(g.card);
    lv_obj_set_size(g.swatch, 36, 36);
    lv_obj_set_style_radius(g.swatch, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(g.swatch, lv_color_hex(TC_DEEP), 0);
    lv_obj_set_style_bg_opa(g.swatch, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g.swatch, 5, 0);
    lv_obj_set_style_border_color(g.swatch, lv_color_hex(TC_MUTED), 0);
    lv_obj_set_style_pad_all(g.swatch, 0, 0);
    lv_obj_clear_flag(g.swatch, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *num = lv_label_create(g.swatch);
    lv_label_set_text_fmt(num, "%d", i);
    lv_obj_set_style_text_font(num, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(num, lv_color_hex(TC_WHITE), 0);
    lv_obj_center(num);

    g.tool = lv_label_create(g.card);
    lv_obj_set_style_text_font(g.tool, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g.tool, lv_color_hex(TC_TEXT2), 0);

    g.state = lv_label_create(g.card);
    lv_obj_set_style_text_font(g.state, &lv_font_montserrat_10, 0);

    g.material = lv_label_create(g.card);
    lv_obj_set_style_text_font(g.material, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(g.material, lv_color_hex(TC_MUTED), 0);
    lv_label_set_long_mode(g.material, LV_LABEL_LONG_DOT);
    lv_obj_set_width(g.material, lv_pct(100));
    lv_obj_set_style_text_align(g.material, LV_TEXT_ALIGN_CENTER, 0);

    gates.push_back(g);
  }
  lv_obj_update_layout(cont);
  lv_obj_align(bypass_card, LV_ALIGN_TOP_MID, 0, 176);
  if (ui::landscape()) {
    lv_obj_align(bypass_card, LV_ALIGN_TOP_MID, 0, 162);
    if (n > 8) {   // mas de 8: una sola fila que se desliza de lado
      lv_obj_set_flex_flow(gates_cont, LV_FLEX_FLOW_ROW);
      lv_obj_set_flex_align(gates_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_add_flag(gates_cont, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_set_scroll_dir(gates_cont, LV_DIR_HOR);
    }
  }
}

// Dialogo con botones; cb recibe el indice del boton pulsado.
void mmu_ask(const std::string &msg, const char **btns, std::function<void(uint16_t)> cb) {
  lv_obj_t *mbox = lv_msgbox_create(NULL, NULL, msg.c_str(), btns, false);
  auto *f = new std::function<void(uint16_t)>(cb);
  lv_obj_add_event_cb(mbox, [](lv_event_t *e) {
    lv_obj_t *btnm = lv_event_get_target(e);
    auto *fn = (std::function<void(uint16_t)> *)lv_event_get_user_data(e);
    uint16_t i = lv_btnmatrix_get_selected_btn(btnm);
    lv_msgbox_close(lv_obj_get_parent(btnm));
    (*fn)(i);
    delete fn;
  }, LV_EVENT_VALUE_CHANGED, f);
  KUtils::style_lock_mbox(mbox);
}

static const char *STRIP_NAMES[5] = {"Spool", "Gate", "Bowden", "Extruder", "Nozzle"};

// filament_pos de Happy Hare -> etapa de la franja (-1 = desconocida)
static int strip_stage(int p) {
  if (p < 0) return -1;
  if (p == 0) return 0;
  if (p == 1) return 1;
  if (p <= 4) return 2;
  if (p <= 9) return 3;
  return 4;
}

void MmuPanel::build_strip_and_pause() {
  strip = lv_obj_create(cont);
  lv_obj_set_style_pad_all(strip, 0, 0);
  lv_obj_set_style_bg_opa(strip, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(strip, 0, 0);
  lv_obj_clear_flag(strip, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(strip, lv_pct(100), 20);
  lv_obj_set_flex_flow(strip, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(strip, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_align(strip, LV_ALIGN_TOP_MID, 0, 46);
  for (int i = 0; i < 5; i++) {
    lv_obj_t *c = lv_label_create(strip);
    lv_label_set_text(c, STRIP_NAMES[i]);
    lv_obj_set_style_text_font(c, &lv_font_montserrat_10, 0);
    lv_obj_set_style_radius(c, 10, 0);
    lv_obj_set_style_pad_hor(c, 4, 0);
    lv_obj_set_style_pad_ver(c, 3, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(c, 1, 0);
    strip_chip[i] = c;
  }

  edit_hint = lv_label_create(cont);
  lv_label_set_text(edit_hint, "Hold a gate to edit");
  lv_obj_set_style_text_font(edit_hint, &lv_font_montserrat_10, 0);
  lv_obj_set_style_text_color(edit_hint, lv_color_hex(TC_MUTED), 0);
  lv_obj_align(edit_hint, LV_ALIGN_TOP_LEFT, 2, 350);

  // red card under the buttons, full width above Back
  pause_card = lv_obj_create(cont);
  lv_obj_set_size(pause_card, lv_pct(100), 66);
  lv_obj_set_style_radius(pause_card, 10, 0);
  lv_obj_set_style_pad_hor(pause_card, 8, 0);
  lv_obj_set_style_pad_ver(pause_card, 5, 0);
  lv_obj_set_style_bg_color(pause_card, lv_color_hex(TC_DANGER_DARK), 0);
  lv_obj_set_style_bg_opa(pause_card, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(pause_card, 1, 0);
  lv_obj_set_style_border_color(pause_card, lv_color_hex(TC_DANGER), 0);
  lv_obj_clear_flag(pause_card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(pause_card, LV_ALIGN_TOP_MID, 0, 350);

  pause_reason = lv_label_create(pause_card);
  lv_obj_set_width(pause_reason, lv_pct(100));
  lv_label_set_long_mode(pause_reason, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_font(pause_reason, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(pause_reason, lv_color_white(), 0);
  lv_obj_align(pause_reason, LV_ALIGN_TOP_LEFT, 0, 0);

  pause_hint = lv_label_create(pause_card);
  lv_obj_set_width(pause_hint, lv_pct(100));
  lv_label_set_long_mode(pause_hint, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_font(pause_hint, &lv_font_montserrat_10, 0);
  lv_obj_set_style_text_color(pause_hint, lv_color_hex(0xFEE2E2), 0);
  lv_obj_align(pause_hint, LV_ALIGN_TOP_LEFT, 0, 15);

  const char *names[2] = {"Unlock", "Recover"};
  for (int i = 0; i < 2; i++) {
    lv_obj_t *b = lv_btn_create(pause_card);
    lv_obj_set_size(b, 114, 22);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(i == 0 ? TC_WARN : TC_TEAL), 0);
    lv_obj_align(b, i == 0 ? LV_ALIGN_BOTTOM_LEFT : LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, names[i]);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(TC_DEEP), 0);
    lv_obj_center(l);
    lv_obj_set_user_data(b, (void *)(intptr_t)i);
    lv_obj_add_event_cb(b, [](lv_event_t *e) {
      MmuPanel *self = (MmuPanel *)e->user_data;
      if (self->locked()) return;
      int k = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e));
      self->ws.gcode_script(k == 0 ? "MMU_UNLOCK" : "MMU_RECOVER");
      KUtils::notify_toast(k == 0 ? "Unlock sent" : "Recover sent - see the status line");
    }, LV_EVENT_CLICKED, this);
  }
  lv_obj_add_flag(pause_card, LV_OBJ_FLAG_HIDDEN);
}

void MmuPanel::refresh_strip(int fpos) {
  int st = strip_stage(fpos);
  for (int i = 0; i < 5; i++) {
    lv_obj_t *c = strip_chip[i];
    uint32_t bg, bd, tx;
    if (st < 0 || i > st) { bg = TC_CARD;  bd = TC_BORDER; tx = TC_MUTED; }
    else if (i == st)     { bg = TC_OK;    bd = TC_OK;     tx = TC_DEEP; }
    else                  { bg = TC_OK_BG; bd = TC_OK_BORDER; tx = TC_OK; }
    lv_obj_set_style_bg_color(c, lv_color_hex(bg), 0);
    lv_obj_set_style_border_color(c, lv_color_hex(bd), 0);
    lv_obj_set_style_text_color(c, lv_color_hex(tx), 0);
  }
}

void MmuPanel::refresh_pause(bool enabled) {
  std::string reason = jstr(mmu, "reason_for_pause");
  std::string hint = jstr(mmu, "pause_hint");
  bool paused = enabled && (jbool(mmu, "is_paused", false) || !reason.empty());
  if (paused) {
    lv_label_set_text(pause_reason, reason.empty() ? "MMU paused" : reason.c_str());
    lv_label_set_text(pause_hint, hint.empty() ? "Fix the problem, then Unlock" : hint.c_str());
    lv_obj_clear_flag(pause_card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(edit_hint, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sensors_cont, LV_OBJ_FLAG_HIDDEN);
    if (ui::landscape()) lv_obj_add_flag(strip, LV_OBJ_FLAG_HIDDEN);   // la tapa el aviso
  } else {
    lv_obj_add_flag(pause_card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(edit_hint, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(sensors_cont, LV_OBJ_FLAG_HIDDEN);
    if (ui::landscape()) lv_obj_clear_flag(strip, LV_OBJ_FLAG_HIDDEN);
  }
}

/* Happy Hare 4.x filament_pos enum (coincide con strip_stage):
 * 0 Unloaded, 1 Gate, 2-4 Bowden, 5-9 Extruder, 10 Nozzle/Loaded */
static const char *filament_pos_text(int p) {
  if (p < 0)  return "Unknown";
  if (p == 0) return "Unloaded";
  if (p == 1) return "In gate";
  if (p <= 4) return "In bowden";
  if (p <= 9) return "In extruder";
  return "Loaded";
}

void MmuPanel::refresh() {
  if (!is_present) return;
  int gate = jint(mmu, "gate", -1);
  int tool = jint(mmu, "tool", -1);
  bool enabled = jbool(mmu, "enabled", true);
  std::string filament = jstr(mmu, "filament");
  std::string action = jstr(mmu, "action");
  std::string print_state = jstr(mmu, "print_state");
  int fpos = jint(mmu, "filament_pos", -100);

  std::string g = gate == GATE_BYPASS ? "Bypass" : (gate < 0 ? "-" : std::to_string(gate));
  std::string t = tool == GATE_BYPASS ? "Bypass" : (tool < 0 ? "-" : "T" + std::to_string(tool));
  lv_label_set_text_fmt(status1, "Gate %s  |  %s", g.c_str(), t.c_str());
  refresh_strip(fpos == -100 ? -1 : fpos);
  refresh_pause(enabled);

  std::string s2;
  if (!enabled) {
    s2 = "MMU disabled";
  } else {
    s2 = action.empty() ? "Idle" : action;
    if (!jbool(mmu, "is_homed", true)) s2 += "  -  not homed";
    if (jbool(mmu, "is_paused", false)) s2 += "  -  PAUSED";
  }
  lv_label_set_text(status2, s2.c_str());
  lv_obj_set_style_text_color(status2, lv_color_hex(
    (!enabled || jbool(mmu, "is_paused", false)) ? TC_DANGER : TC_MUTED), 0);

  json ttg = mmu.value("ttg_map", json::array());
  json st = mmu.value("gate_status", json::array());
  json col = mmu.value("gate_color", json::array());
  json mat = mmu.value("gate_material", json::array());

  for (int i = 0; i < (int)gates.size(); i++) {
    Gate &gw = gates[i];
    // tools mapped to this gate
    std::string tools;
    for (int k = 0; k < (int)ttg.size(); k++) {
      if (ttg[k].is_number() && ttg[k].template get<int>() == i) {
        if (!tools.empty()) tools += ",";
        tools += "T" + std::to_string(k);
      }
    }
    lv_label_set_text(gw.tool, tools.empty() ? "-" : tools.c_str());

    int s = (i < (int)st.size() && st[i].is_number()) ? st[i].template get<int>() : -1;
    const char *stxt = s < 0 ? "?" : (s == 0 ? "Empty" : (s == 2 ? "Buffer" : "Ready"));
    uint32_t scol = s < 0 ? TC_MUTED : (s == 0 ? TC_DANGER : TC_OK);
    lv_label_set_text(gw.state, stxt);
    lv_obj_set_style_text_color(gw.state, lv_color_hex(scol), 0);

    lv_color_t c;
    std::string cs = (i < (int)col.size() && col[i].is_string()) ? col[i].template get<std::string>() : "";
    if (parse_color(cs, c)) {
      lv_obj_set_style_border_color(gw.swatch, c, 0);
    } else {
      lv_obj_set_style_border_color(gw.swatch, lv_color_hex(TC_BORDER), 0);
    }

    std::string m = (i < (int)mat.size() && mat[i].is_string()) ? mat[i].template get<std::string>() : "";
    lv_label_set_text(gw.material, m.empty() ? " " : m.c_str());

    bool sel = (i == gate);
    lv_obj_set_style_border_width(gw.card, sel ? 2 : 1, 0);
    lv_obj_set_style_border_color(gw.card, lv_color_hex(sel ? TC_OK : TC_BORDER), 0);
    lv_obj_set_style_bg_color(gw.card, sel ? lv_color_mix(lv_color_hex(TC_OK), lv_color_hex(TC_CARD), 55)
                                           : lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_opa(gw.card, enabled ? LV_OPA_COVER : LV_OPA_50, 0);
  }

  json sens = mmu.value("sensors", json::object());
  for (int i = 0; i < (int)gates.size(); i++) {
    std::string k = "mmu_entry_" + std::to_string(i);
    lv_obj_t *d = gates[i].sensor;
    if (!sens.is_object() || !sens.contains(k)) { lv_obj_add_flag(d, LV_OBJ_FLAG_HIDDEN); continue; }
    lv_obj_clear_flag(d, LV_OBJ_FLAG_HIDDEN);
    bool on = sens[k].is_boolean() && sens[k].template get<bool>();
    lv_obj_set_style_bg_color(d, lv_color_hex(TC_OK), 0);
    lv_obj_set_style_bg_opa(d, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(d, lv_color_hex(on ? TC_OK : TC_MUTED), 0);
  }
  refresh_sensors();

  if (jbool(mmu, "has_bypass", false)) {
    lv_obj_clear_flag(bypass_card, LV_OBJ_FLAG_HIDDEN);
    bool sel = gate == GATE_BYPASS;
    lv_obj_set_style_border_width(bypass_card, sel ? 2 : 1, 0);
    lv_obj_set_style_border_color(bypass_card, lv_color_hex(sel ? TC_OK : TC_BORDER), 0);
    lv_obj_set_style_bg_color(bypass_card, sel ? lv_color_mix(lv_color_hex(TC_OK), lv_color_hex(TC_CARD), 55)
                                               : lv_color_hex(TC_CARD), 0);
  } else {
    lv_obj_add_flag(bypass_card, LV_OBJ_FLAG_HIDDEN);
  }
  settings.update(mmu);
}

void MmuPanel::refresh_sensors() {
  json sens = mmu.value("sensors", json::object());
  if (!sens.is_object()) sens = json::object();
  std::string keys;
  for (auto &it : sens.items())
    if (it.key().rfind("mmu_entry_", 0) != 0) keys += it.key() + ",";
  if (keys != sensors_keys) {
    sensors_keys = keys;
    lv_obj_clean(sensors_cont);
    for (auto &it : sens.items()) {
      if (it.key().rfind("mmu_entry_", 0) == 0) continue;
      std::string name = it.key();
      for (auto &ch : name) if (ch == '_') ch = ' ';
      if (!name.empty()) name[0] = toupper((unsigned char)name[0]);
      lv_obj_t *chip = lv_label_create(sensors_cont);
      lv_label_set_text(chip, name.c_str());
      lv_obj_set_style_text_font(chip, &lv_font_montserrat_12, 0);
      lv_obj_set_style_radius(chip, 8, 0);
      lv_obj_set_style_pad_hor(chip, 8, 0);
      lv_obj_set_style_pad_ver(chip, 4, 0);
      lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
      lv_obj_set_style_border_width(chip, 2, 0);
    }
  }
  int i = 0;
  for (auto &it : sens.items()) {
    if (it.key().rfind("mmu_entry_", 0) == 0) continue;
    lv_obj_t *chip = lv_obj_get_child(sensors_cont, i++);
    if (!chip) break;
    bool on = it.value().is_boolean() && it.value().template get<bool>();
    bool known = it.value().is_boolean();
    lv_obj_set_style_bg_color(chip, lv_color_hex(on ? TC_OK_BG : TC_CARD), 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    lv_obj_set_style_border_color(chip, lv_color_hex(on ? TC_OK : TC_BORDER), 0);
    lv_obj_set_style_text_color(chip, lv_color_hex(on ? TC_OK : (known ? TC_TEXT2 : TC_MUTED)), 0);
  }
}

static const char *MATERIALS[] = {"PLA", "PETG", "ABS", "ASA", "\n", "TPU", "PA", "PC", "PVA", ""};
static const char *STATUS_BTNS[] = {"Empty", "Ready", ""};
static const uint32_t PALETTE[] = {
  0xFFFFFF, 0x9E9E9E, 0x000000, 0xE53935, 0xFB8C00, 0xFDD835,
  0x43A047, 0x00ACC1, 0x1E88E5, 0x8E24AA, 0xEC407A, 0x795548};

static lv_obj_t *ed_label(lv_obj_t *parent, const char *txt) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(TC_MUTED), 0);
  return l;
}

void MmuPanel::editor_mark_color() {
  if (!ed_swatches) return;
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(ed_swatches); i++) {
    lv_obj_t *s = lv_obj_get_child(ed_swatches, i);
    uint32_t rgb = (uint32_t)(uintptr_t)lv_obj_get_user_data(s);
    bool sel = ed_color == fmt::format("{:06X}", rgb);
    lv_obj_set_style_border_color(s, lv_color_hex(sel ? TC_ACCENT : TC_MUTED), 0);
    lv_obj_set_style_border_width(s, sel ? 4 : 1, 0);
  }
}

void MmuPanel::open_editor(int g) {
  if (ed || (g < 0 && g != GATE_BYPASS)) return;
  bool bp = g == GATE_BYPASS;
  ed_gate = g;
  auto at = [&](const char *k) -> json {
    json a = mmu.value(k, json::array());
    return (g >= 0 && a.is_array() && g < (int)a.size()) ? a[g] : json();
  };
  json jc = at("gate_color"), jm = at("gate_material"), js = at("gate_status"), jid = at("gate_spool_id");
  ed_spool_orig = (jid.is_number() && jid.get<int>() >= 0) ? jid.get<int>() : -1;
  ed_spools.clear();
  ed_spools_ok = false;
  ed_mat = ed_status = ed_swatches = NULL;
  ed_color.clear();
  lv_color_t tmp;
  if (jc.is_string() && parse_color(jc.get<std::string>(), tmp)) {
    std::string s = jc.get<std::string>();
    if (s[0] == '#') s = s.substr(1);
    ed_color = s.substr(0, 6);
    for (auto &ch : ed_color) ch = toupper((unsigned char)ch);
  }

  ed = lv_obj_create(lv_layer_top());
  lv_obj_set_size(ed, lv_pct(100), lv_pct(100));
  lv_obj_set_style_radius(ed, 0, 0);
  lv_obj_set_style_border_width(ed, 0, 0);
  lv_obj_set_style_bg_color(ed, lv_color_hex(TC_DEEP), 0);
  lv_obj_set_style_bg_opa(ed, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(ed, 8, 0);
  lv_obj_set_style_pad_row(ed, 5, 0);
  lv_obj_set_flex_flow(ed, LV_FLEX_FLOW_COLUMN);

  lv_obj_t *t = lv_label_create(ed);
  if (bp) lv_label_set_text(t, "Bypass");
  else lv_label_set_text_fmt(t, "Gate %d", g);
  lv_obj_set_style_text_font(t, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(t, lv_color_hex(TC_TITLE), 0);

  ed_kb = lv_keyboard_create(ed);
  lv_obj_add_flag(ed_kb, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_size(ed_kb, lv_pct(100), lv_pct(45));
  lv_obj_align(ed_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_add_event_cb(ed_kb, [](lv_event_t *e) {
    lv_obj_t *kb = lv_event_get_target(e);
    lv_obj_t *ta = lv_keyboard_get_textarea(kb);
    if (ta) lv_obj_clear_state(ta, LV_STATE_FOCUSED);
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  }, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(ed_kb, [](lv_event_t *e) {
    lv_obj_t *kb = lv_event_get_target(e);
    lv_obj_t *ta = lv_keyboard_get_textarea(kb);
    if (ta) lv_obj_clear_state(ta, LV_STATE_FOCUSED);
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  }, LV_EVENT_CANCEL, NULL);

  auto ta_cb = [](lv_event_t *e) {
    MmuPanel *self = (MmuPanel*)e->user_data;
    lv_obj_t *ta = lv_event_get_target(e);
    lv_keyboard_set_mode(self->ed_kb, LV_KEYBOARD_MODE_TEXT_UPPER);
    lv_keyboard_set_textarea(self->ed_kb, ta);
    lv_obj_clear_flag(self->ed_kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(self->ed_kb);
  };

  // Spoolman: pick one of the spools (fills material/color, tracks usage)
  ed_label(ed, "Spoolman spool");
  ed_spool_dd = lv_dropdown_create(ed);
  lv_obj_set_width(ed_spool_dd, lv_pct(100));
  lv_obj_set_style_bg_color(ed_spool_dd, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_border_width(ed_spool_dd, 1, 0);
  lv_obj_set_style_border_color(ed_spool_dd, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_radius(ed_spool_dd, 10, 0);
  lv_obj_set_style_text_color(ed_spool_dd, lv_color_hex(TC_TITLE), 0);
  lv_dropdown_set_options(ed_spool_dd, "Loading...");
  lv_obj_set_style_max_height(lv_dropdown_get_list(ed_spool_dd), 300, 0);
  lv_obj_add_event_cb(ed_spool_dd, [](lv_event_t *e) {
    ((MmuPanel*)e->user_data)->spool_picked();
  }, LV_EVENT_VALUE_CHANGED, this);
  load_spools();

  if (bp) {
    lv_obj_t *n = lv_label_create(ed);
    lv_label_set_long_mode(n, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(n, lv_pct(100));
    lv_label_set_text(n, "Filament fed by hand through the bypass. Choosing its spool lets Spoolman count what you print with it.");
    lv_obj_set_style_text_color(n, lv_color_hex(TC_MUTED), 0);
  } else {
  ed_label(ed, "Material (tap a type or write one)");
  ed_mat = lv_textarea_create(ed);
  lv_textarea_set_one_line(ed_mat, true);
  lv_textarea_set_max_length(ed_mat, 24);
  lv_obj_set_width(ed_mat, lv_pct(100));
  lv_obj_set_style_bg_color(ed_mat, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_border_width(ed_mat, 1, 0);
  lv_obj_set_style_border_color(ed_mat, lv_color_hex(TC_BORDER), 0);
  lv_obj_set_style_radius(ed_mat, 10, 0);
  lv_obj_set_style_text_color(ed_mat, lv_color_hex(TC_TITLE), 0);
  lv_textarea_set_text(ed_mat, jm.is_string() ? jm.get<std::string>().c_str() : "");
  lv_obj_add_event_cb(ed_mat, ta_cb, LV_EVENT_CLICKED, this);

  lv_obj_t *bm = lv_btnmatrix_create(ed);
  lv_btnmatrix_set_map(bm, MATERIALS);
  lv_obj_set_size(bm, lv_pct(100), 76);
  lv_obj_set_style_bg_color(bm, lv_color_hex(TC_CARD), LV_PART_MAIN);
  lv_obj_set_style_border_width(bm, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(bm, lv_color_hex(TC_BORDER), LV_PART_MAIN);
  lv_obj_set_style_radius(bm, 12, LV_PART_MAIN);
  lv_obj_set_style_pad_all(bm, 4, LV_PART_MAIN);
  lv_obj_set_style_pad_gap(bm, 4, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bm, lv_color_hex(TC_BTN_NEUTRAL), LV_PART_ITEMS);
  lv_obj_set_style_bg_color(bm, lv_color_hex(TC_CARD_PRESSED), LV_PART_ITEMS | LV_STATE_PRESSED);
  lv_obj_set_style_radius(bm, 8, LV_PART_ITEMS);
  lv_obj_set_style_text_color(bm, lv_color_hex(TC_TITLE), LV_PART_ITEMS);
  lv_obj_add_event_cb(bm, [](lv_event_t *e) {
    MmuPanel *self = (MmuPanel*)e->user_data;
    lv_obj_t *b = lv_event_get_target(e);
    const char *txt = lv_btnmatrix_get_btn_text(b, lv_btnmatrix_get_selected_btn(b));
    if (txt) lv_textarea_set_text(self->ed_mat, txt);
  }, LV_EVENT_VALUE_CHANGED, this);

  ed_label(ed, "Color");
  ed_swatches = lv_obj_create(ed);
  lv_obj_set_size(ed_swatches, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(ed_swatches, 0, 0);
  lv_obj_set_style_pad_column(ed_swatches, 8, 0);
  lv_obj_set_style_pad_row(ed_swatches, 6, 0);
  lv_obj_set_style_bg_opa(ed_swatches, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(ed_swatches, 0, 0);
  lv_obj_clear_flag(ed_swatches, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(ed_swatches, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(ed_swatches, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  for (uint32_t rgb : PALETTE) {
    lv_obj_t *s = lv_obj_create(ed_swatches);
    lv_obj_set_size(s, 32, 32);
    lv_obj_set_style_radius(s, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s, lv_color_hex(rgb), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_user_data(s, (void*)(uintptr_t)rgb);
    lv_obj_add_event_cb(s, [](lv_event_t *e) {
      MmuPanel *self = (MmuPanel*)e->user_data;
      uint32_t rgb = (uint32_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_current_target(e));
      self->ed_color = fmt::format("{:06X}", rgb);
      self->editor_mark_color();
    }, LV_EVENT_CLICKED, this);
  }
  editor_mark_color();

  ed_label(ed, "Status");
  ed_status = lv_btnmatrix_create(ed);
  lv_btnmatrix_set_map(ed_status, STATUS_BTNS);
  lv_btnmatrix_set_btn_ctrl_all(ed_status, LV_BTNMATRIX_CTRL_CHECKABLE);
  lv_btnmatrix_set_one_checked(ed_status, true);
  lv_obj_set_size(ed_status, lv_pct(100), 42);
  lv_obj_set_style_bg_color(ed_status, lv_color_hex(TC_CARD), LV_PART_MAIN);
  lv_obj_set_style_border_width(ed_status, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(ed_status, lv_color_hex(TC_BORDER), LV_PART_MAIN);
  lv_obj_set_style_radius(ed_status, 12, LV_PART_MAIN);
  lv_obj_set_style_pad_all(ed_status, 3, LV_PART_MAIN);
  lv_obj_set_style_pad_gap(ed_status, 3, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ed_status, LV_OPA_TRANSP, LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(ed_status, LV_OPA_COVER, LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(ed_status, lv_color_hex(TC_BTN_PRIMARY), LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_radius(ed_status, 9, LV_PART_ITEMS);
  lv_obj_set_style_text_color(ed_status, lv_color_hex(TC_TEXT2), LV_PART_ITEMS);
  lv_obj_set_style_text_color(ed_status, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);
  if (js.is_number()) lv_btnmatrix_set_btn_ctrl(ed_status, js.get<int>() == 0 ? 0 : 1, LV_BTNMATRIX_CTRL_CHECKED);
  }

  lv_obj_t *row = lv_obj_create(ed);
  lv_obj_set_size(row, lv_pct(100), 46);
  lv_obj_set_style_pad_all(row, 0, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(row, 0, 0);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  const char *names[] = {"Cancel", "Save"};
  for (int i = 0; i < 2; i++) {
    lv_obj_t *b = lv_btn_create(row);
    lv_obj_set_size(b, lv_pct(47), 42);
    lv_obj_set_style_bg_color(b, lv_color_hex(i ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_border_width(b, i ? 0 : 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, names[i]);
    lv_obj_set_style_text_color(l, i ? lv_color_white() : lv_color_hex(TC_TITLE), 0);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, i ? (lv_event_cb_t)[](lv_event_t *e) { ((MmuPanel*)e->user_data)->save_editor(); }
                             : (lv_event_cb_t)[](lv_event_t *e) { ((MmuPanel*)e->user_data)->close_editor(); },
                        LV_EVENT_CLICKED, this);
  }
}

void MmuPanel::close_editor() {
  if (ed) lv_obj_del_async(ed);
  ed = ed_mat = ed_spool_dd = ed_status = ed_kb = ed_swatches = NULL;
  ed_spools.clear();
  ed_spools_ok = false;
  ed_gen++;
  ed_gate = -1;
}

static std::string ascii_only(const std::string &s) {
  std::string o;
  for (unsigned char ch : s) if (ch >= 32 && ch < 127) o += ch;
  return o;
}

void MmuPanel::fill_spools(json &r) {
  if (!ed_spool_dd) return;
  ed_spools.clear();
  if (r.is_object() && r.contains("response")) r = r["response"];  // moonraker v2 proxy reply
  if (!r.is_array()) {
    lv_dropdown_set_options(ed_spool_dd, "Spoolman not available");
    lv_obj_add_state(ed_spool_dd, LV_STATE_DISABLED);
    return;
  }
  std::string opts = "None";
  int sel = 0;
  for (auto &s : r) {
    if (!s.is_object() || !s.contains("id") || !s["id"].is_number()) continue;
    if (s.value("archived", false) == true) continue;
    int id = s["id"].get<int>();
    json f = s.value("filament", json::object());
    std::string txt = fmt::format("#{}", id);
    if (f.contains("material") && f["material"].is_string()) txt += " " + f["material"].get<std::string>();
    if (f.contains("name") && f["name"].is_string()) txt += " - " + f["name"].get<std::string>();
    if (s.contains("remaining_weight") && s["remaining_weight"].is_number())
      txt += fmt::format(" - {}g", (int)s["remaining_weight"].get<double>());
    ed_spools.push_back(s);
    opts += "\n" + ascii_only(txt);
    if (id == ed_spool_orig) sel = ed_spools.size();
  }
  lv_dropdown_set_options(ed_spool_dd, opts.c_str());
  lv_dropdown_set_selected(ed_spool_dd, sel);
  ed_spools_ok = true;
}

void MmuPanel::load_spools() {
  int gen = ed_gen;
#ifdef SIMULATOR
  json mock = json::parse(R"([
    {"id":3,"remaining_weight":742.5,"filament":{"name":"Basic Red","material":"PLA","color_hex":"e53935"}},
    {"id":7,"remaining_weight":120,"filament":{"name":"Matte Black","material":"PETG","color_hex":"212121"}},
    {"id":9,"remaining_weight":980,"filament":{"name":"Ocean","material":"PLA","color_hex":"1e88e5"}}])");
  fill_spools(mock);
  return;
#endif
  auto ask_list = [this, gen]() {
    ws.send_jsonrpc("server.spoolman.proxy",
                    json{{"request_method", "GET"}, {"path", "/v1/spool"}},
                    [this, gen](json &d) {
      std::lock_guard<std::mutex> lock(this->lv_lock);
      if (gen != ed_gen || !ed_spool_dd) return;
      json r = d.contains("result") ? d["result"] : json();
      fill_spools(r);
    });
  };
  if (ed_gate != GATE_BYPASS) { ask_list(); return; }
  // the bypass has no gate map: the active spool lives in moonraker
  ws.send_jsonrpc("server.spoolman.get_spool_id", [this, gen, ask_list](json &d) {
    {
      std::lock_guard<std::mutex> lock(this->lv_lock);
      if (gen != ed_gen || !ed_spool_dd) return;
      auto p = json::json_pointer("/result/spool_id");
      ed_spool_orig = (d.contains(p) && d[p].is_number()) ? d[p].get<int>() : -1;
    }
    ask_list();
  });
}

void MmuPanel::spool_picked() {
  if (!ed_spool_dd || !ed_mat || !ed_spools_ok) return;
  int i = lv_dropdown_get_selected(ed_spool_dd);
  if (i <= 0 || i > (int)ed_spools.size()) return;
  json f = ed_spools[i - 1].value("filament", json::object());
  if (f.contains("material") && f["material"].is_string())
    lv_textarea_set_text(ed_mat, f["material"].get<std::string>().c_str());
  if (f.contains("color_hex") && f["color_hex"].is_string()) {
    std::string c = f["color_hex"].get<std::string>();
    if (!c.empty() && c[0] == '#') c = c.substr(1);
    if (c.size() >= 6) {
      c = c.substr(0, 6);
      for (auto &ch : c) ch = toupper((unsigned char)ch);
      ed_color = c;
      editor_mark_color();
    }
  }
}

void MmuPanel::save_editor() {
  if (!ed) return;
  int id = -1;
  if (ed_spools_ok) {
    int i = lv_dropdown_get_selected(ed_spool_dd);
    if (i > 0 && i <= (int)ed_spools.size()) id = ed_spools[i - 1]["id"].get<int>();
  }
  if (ed_gate == GATE_BYPASS) {
    if (ed_spools_ok && id != ed_spool_orig) {
      ws.send_jsonrpc("server.spoolman.post_spool_id", json{{"spool_id", id >= 0 ? json(id) : json(nullptr)}});
      KUtils::notify_toast(id >= 0 ? fmt::format("Bypass spool #{}", id) : std::string("Bypass spool cleared"));
    }
    close_editor();
    return;
  }
  std::string cmd = fmt::format("MMU_GATE_MAP GATE={}", ed_gate);
  std::string m = lv_textarea_get_text(ed_mat);
  std::string clean;
  for (char ch : m) if (isalnum((unsigned char)ch) || ch == '-' || ch == '+' || ch == '_') clean += toupper((unsigned char)ch);
  else if (ch == ' ') clean += '_';
  if (!clean.empty()) cmd += " MATERIAL=" + clean;
  if (!ed_color.empty()) cmd += " COLOR=" + ed_color;
  if (id >= 0) cmd += fmt::format(" SPOOLID={}", id);
  else if (ed_spools_ok && ed_spool_orig >= 0) cmd += " SPOOLID=-1";
  if (lv_btnmatrix_has_btn_ctrl(ed_status, 0, LV_BTNMATRIX_CTRL_CHECKED)) cmd += " AVAILABLE=0";
  else if (lv_btnmatrix_has_btn_ctrl(ed_status, 1, LV_BTNMATRIX_CTRL_CHECKED)) cmd += " AVAILABLE=1";
  spdlog::info("mmu editor: {}", cmd);
  ws.gcode_script(cmd);
  KUtils::notify_toast(fmt::format("Gate {} updated", ed_gate));
  close_editor();
}

void MmuPanel::consume(json &j) {
  auto &p = j[json::json_pointer("/params/0/mmu")];
  if (p.is_null() || !p.is_object()) return;
  std::lock_guard<std::mutex> lock(lv_lock);
  if (!is_present) return;
  mmu.merge_patch(p);
  build_gates();
  refresh();
}

void MmuPanel::foreground() {
  auto m = State::get_instance()->get_data(json::json_pointer("/printer_state/mmu"));
  if (m.is_object()) {
    mmu.merge_patch(m);
    build_gates();
  }
  refresh();
  lv_obj_move_foreground(cont);
}

bool MmuPanel::locked() {
  if (KUtils::is_printing() && !KUtils::is_paused()) {
    KUtils::notify_locked();
    return true;
  }
  return false;
}

bool MmuPanel::cooldown_guard() {
  if (!is_present) return false;
  std::string action = jstr(mmu, "action");
  if (action.empty() || action == "Idle") return false;
  static const char *btns[] = {"Emergency stop", "Wait", ""};
  mmu_ask(fmt::format("MMU is busy ({}).\nKlipper will only cool down when it finishes.\n"
                      "Emergency stop now? (heaters off, then firmware restart)", action),
          btns, [this](uint16_t i) {
    if (i != 0) return;
    ws.send_jsonrpc("printer.emergency_stop");
    KUtils::notify_toast("Emergency stop - restarting firmware", 3000);
    lv_timer_t *t = lv_timer_create([](lv_timer_t *tm) {
      ((MmuPanel *)tm->user_data)->ws.send_jsonrpc("printer.firmware_restart");
    }, 3000, this);
    lv_timer_set_repeat_count(t, 1);
  });
  return true;
}

bool MmuPanel::filament(bool load) {
  if (!is_present || !jbool(mmu, "enabled", true) || jint(mmu, "gate", -1) == GATE_BYPASS) return false;
  if (locked()) return true;
  ws.gcode_script(load ? "MMU_LOAD" : "MMU_UNLOAD");
  KUtils::notify_toast(load ? "Loading with the MMU" : "Unloading with the MMU");
  foreground();   // ahi se ve como va
  return true;
}

void MmuPanel::handle_gate(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) return;
  if (locked()) return;
  lv_obj_t *obj = lv_event_get_current_target(e);
  int g = (int)(intptr_t)lv_obj_get_user_data(obj);
  if (g == GATE_BYPASS) {
    int fpos = jint(mmu, "filament_pos", 0);
    int cur = jint(mmu, "gate", -1);
    if (cur == GATE_BYPASS) return;
    if (fpos != 0) {
      static const char *btns[] = {"Unload + bypass", "Force (nothing loaded)", "Cancel", ""};
      std::string msg = fmt::format("Filament from gate {} may still be loaded ({}).\n"
                                    "Unload it first, or force if it is already out?",
                                    cur < 0 ? std::string("?") : std::to_string(cur), filament_pos_text(fpos));
      mmu_ask(msg, btns, [this](uint16_t i) {
        if (i == 0) {
          ws.gcode_script("MMU_UNLOAD\nMMU_SELECT_BYPASS");
          KUtils::notify_toast("Unloading, then bypass");
        } else if (i == 1) {
          ws.gcode_script("MMU_RECOVER LOADED=0\nMMU_SELECT_BYPASS");
          KUtils::notify_toast("Forced unloaded, selecting bypass");
        }
      });
      return;
    }
    ws.gcode_script("MMU_SELECT_BYPASS");
    KUtils::notify_toast("Selecting bypass");
  } else {
    ws.gcode_script(fmt::format("MMU_SELECT GATE={}", g));
    KUtils::notify_toast(fmt::format("Selecting gate {}", g));
  }
}

void MmuPanel::handle_action(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
  lv_obj_t *btn = lv_event_get_current_target(e);

  if (btn == back_btn.get_container()) {
    lv_obj_move_background(cont);
    return;
  }
  if (locked()) return;

  if (btn == extrude_btn.get_container()) {
    extruder_panel.foreground();
  } else if (btn == load_btn.get_container()) {
    ws.gcode_script("MMU_LOAD");
    KUtils::notify_toast("Loading filament");
  } else if (btn == unload_btn.get_container()) {
    ws.gcode_script("MMU_UNLOAD");
    KUtils::notify_toast("Unloading filament");
  } else if (btn == eject_btn.get_container()) {
    ws.gcode_script("MMU_EJECT");
    KUtils::notify_toast("Ejecting filament");
  } else if (btn == home_btn.get_container()) {
    ws.gcode_script("MMU_HOME");
    KUtils::notify_toast("Homing MMU");
  } else if (btn == recover_btn.get_container()) {
    static const char *btns[] = {"Check sensors", "Nothing loaded", "Loaded", "Cancel", ""};
    mmu_ask("Recover MMU state.\nCheck sensors: let Happy Hare work it out.\n"
            "Or force what is really there:", btns, [this](uint16_t i) {
      if (i == 0) {
        ws.gcode_script("MMU_RECOVER");
        KUtils::notify_toast("Checking sensors... see the status line");
      } else if (i == 1) {
        ws.gcode_script("MMU_RECOVER LOADED=0");
        KUtils::notify_toast("Forced: nothing loaded");
      } else if (i == 2) {
        ws.gcode_script("MMU_RECOVER LOADED=1");
        KUtils::notify_toast("Forced: filament loaded");
      }
    });
  }
}

#ifdef SIMULATOR
void MmuPanel::sim_setup_mock_data() {
  json m = {
    {"enabled", true}, {"num_gates", 4}, {"is_homed", true},
    {"print_state", "initialized"}, {"tool", 1}, {"gate", 1},
    {"filament", "Loaded"}, {"filament_pos", 10}, {"action", "Idle"},
    {"is_paused", false}, {"has_bypass", true},
    {"ttg_map", {0, 1, 2, 3}},
    {"gate_status", {1, 1, 0, -1}},
    {"gate_color", {"E53935", "1E88E5", "", "FDD835"}},
    {"gate_material", {"PLA", "PETG", "", "PLA"}},
    {"sensors", {{"mmu_entry_0", true}, {"mmu_entry_1", true}, {"mmu_entry_2", false}, {"mmu_entry_3", false}, {"extruder", true}, {"toolhead", nullptr}}},
    {"endless_spool_enabled", 1}, {"spoolman_support", "readonly"}, {"gate_spool_id", {-1, 12, -1, -1}},
  };
  if (getenv("GUPPY_SIM_GATES")) {   // probar con mas bobinas
    const int n = atoi(getenv("GUPPY_SIM_GATES"));
    m["num_gates"] = n;
    for (int i = 4; i < n; i++) {
      m["ttg_map"].push_back(i);
      m["gate_status"].push_back(1);
      m["gate_color"].push_back("1E88E5");
      m["gate_material"].push_back("PETG");
      m["gate_spool_id"].push_back(-1);
    }
  }
  if (getenv("GUPPY_SIM_MMU_PAUSE")) {
    m["is_paused"] = true;
    m["action"] = "Idle";
    m["filament_pos"] = atoi(getenv("GUPPY_SIM_MMU_PAUSE")) ? 3 : 10;
    m["reason_for_pause"] = "Filament not detected at extruder sensor";
    m["pause_hint"] = "Check the bowden path, then press Unlock and Recover";
  }
  init(m);
  const char *ed_env = getenv("GUPPY_SIM_MMU_EDIT");
  if (ed_env) open_editor(ed_env[0] == 'b' ? GATE_BYPASS : 1);
  if (getenv("GUPPY_SIM_MMU_SET")) settings.foreground();
  else if (getenv("GUPPY_SIM_MMU_SHOW")) foreground();
}
#endif
