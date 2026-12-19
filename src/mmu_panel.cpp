#include "mmu_panel.h"
#include "state.h"
#include "utils.h"
#include "theme_colors.h"
#include "spdlog/spdlog.h"

#include <algorithm>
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
  , load_btn(btn_grid, &load_filament_img, "Load", &MmuPanel::_handle_action, this)
  , unload_btn(btn_grid, &unload_filament_img, "Unload", &MmuPanel::_handle_action, this)
  , eject_btn(btn_grid, &cancel, "Eject", &MmuPanel::_handle_action, this)
  , home_btn(btn_grid, &home, "Home", &MmuPanel::_handle_action, this)
  , recover_btn(btn_grid, &refresh_img, "Recover", &MmuPanel::_handle_action, this)
  , extrude_btn(btn_grid, &extrude_img, "Extrude", &MmuPanel::_handle_action, this)
  , back_btn(cont, &back, "Back", &MmuPanel::_handle_action, this)
{
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, lv_pct(100), lv_pct(100));
  lv_obj_set_style_pad_all(cont, 8, 0);

  lv_label_set_text(title, "MMU");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(TC_TITLE), 0);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, 4, 2);

  lv_obj_set_style_text_font(status1, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(status1, lv_color_hex(TC_TEXT2), 0);
  lv_obj_align(status1, LV_ALIGN_TOP_LEFT, 4, 30);
  lv_label_set_text(status1, "");

  lv_obj_set_style_text_font(status2, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(status2, lv_color_hex(TC_MUTED), 0);
  lv_obj_align(status2, LV_ALIGN_TOP_LEFT, 4, 50);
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
  lv_obj_align(gates_cont, LV_ALIGN_TOP_MID, 0, 72);

  // bypass card
  lv_obj_set_size(bypass_card, lv_pct(100), 30);
  lv_obj_set_style_radius(bypass_card, 10, 0);
  lv_obj_set_style_pad_all(bypass_card, 0, 0);
  lv_obj_set_style_bg_color(bypass_card, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_border_width(bypass_card, 2, 0);
  lv_obj_set_style_border_color(bypass_card, lv_color_hex(TC_CARD), 0);
  lv_obj_clear_flag(bypass_card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(bypass_card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_user_data(bypass_card, (void*)(intptr_t)GATE_BYPASS);
  lv_obj_add_event_cb(bypass_card, &MmuPanel::_handle_gate, LV_EVENT_CLICKED, this);
  lv_label_set_text(bypass_label, "Bypass");
  lv_obj_set_style_text_color(bypass_label, lv_color_hex(TC_TEXT2), 0);
  lv_obj_center(bypass_label);
  lv_obj_align(bypass_card, LV_ALIGN_TOP_MID, 0, 182);
  lv_obj_add_flag(bypass_card, LV_OBJ_FLAG_HIDDEN);

  // action buttons 3x2
  lv_obj_set_style_pad_all(btn_grid, 0, 0);
  lv_obj_set_style_pad_column(btn_grid, 6, 0);
  lv_obj_set_style_pad_row(btn_grid, 6, 0);
  lv_obj_set_style_bg_opa(btn_grid, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(btn_grid, 0, 0);
  lv_obj_clear_flag(btn_grid, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(btn_grid, lv_pct(100), 160);
  static lv_coord_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t rows[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(btn_grid, cols, rows);

  ButtonContainer *btns[] = {&load_btn, &unload_btn, &eject_btn, &home_btn, &recover_btn, &extrude_btn};
  uint32_t accents[] = {TC_OK, TC_WARN, TC_DANGER, TC_ACCENT, TC_TEAL, TC_PURPLE};
  for (int i = 0; i < 6; i++) {
    btns[i]->set_accent(lv_color_hex(accents[i]));
    lv_obj_set_grid_cell(btns[i]->get_container(), LV_GRID_ALIGN_STRETCH, i % 3, 1,
                         LV_GRID_ALIGN_STRETCH, i / 3, 1);
  }
  lv_obj_align(btn_grid, LV_ALIGN_TOP_MID, 0, 216);
  lv_obj_align(back_btn.get_container(), LV_ALIGN_BOTTOM_RIGHT, 0, -4);

  ws.register_notify_update(this);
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
  int per_row = n <= 4 ? std::max(n, 1) : 4;
  for (int i = 0; i < n; i++) {
    Gate g;
    g.card = lv_obj_create(gates_cont);
    lv_obj_set_size(g.card, lv_pct(100 / per_row - 3), 104);
    lv_obj_set_style_radius(g.card, 10, 0);
    lv_obj_set_style_pad_all(g.card, 4, 0);
    lv_obj_set_style_bg_color(g.card, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_border_width(g.card, 2, 0);
    lv_obj_clear_flag(g.card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g.card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(g.card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(g.card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_user_data(g.card, (void*)(intptr_t)i);
    lv_obj_add_event_cb(g.card, &MmuPanel::_handle_gate, LV_EVENT_CLICKED, this);

    lv_obj_t *num = lv_label_create(g.card);
    lv_label_set_text_fmt(num, "%d", i);
    lv_obj_set_style_text_font(num, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(num, lv_color_hex(TC_TITLE), 0);

    g.swatch = lv_obj_create(g.card);
    lv_obj_set_size(g.swatch, 26, 26);
    lv_obj_set_style_radius(g.swatch, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(g.swatch, 2, 0);
    lv_obj_set_style_border_color(g.swatch, lv_color_hex(TC_MUTED), 0);
    lv_obj_clear_flag(g.swatch, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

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
  lv_obj_align(bypass_card, LV_ALIGN_TOP_MID, 0, 182);
}

static const char *filament_pos_text(int p) {
  switch (p) {
  case -1: return "Unknown";
  case 0:  return "Unloaded";
  case 1: case 2: case 3: return "In gate";
  case 4: case 5: return "In bowden";
  case 6: case 7: return "At extruder";
  case 8: return "In extruder";
  case 9: return "Unloaded";
  case 10: return "Loaded";
  default: return "";
  }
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
  std::string fil = filament;
  if (fpos != -100 && filament_pos_text(fpos)[0]) fil = filament_pos_text(fpos);
  lv_label_set_text_fmt(status1, "Gate %s  |  %s  |  %s", g.c_str(), t.c_str(), fil.c_str());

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
      lv_obj_set_style_bg_color(gw.swatch, c, 0);
      lv_obj_set_style_bg_opa(gw.swatch, LV_OPA_COVER, 0);
    } else {
      lv_obj_set_style_bg_opa(gw.swatch, LV_OPA_TRANSP, 0);
    }

    std::string m = (i < (int)mat.size() && mat[i].is_string()) ? mat[i].template get<std::string>() : "";
    lv_label_set_text(gw.material, m.empty() ? " " : m.c_str());

    bool sel = (i == gate);
    lv_obj_set_style_border_color(gw.card, lv_color_hex(sel ? TC_ACCENT : TC_CARD), 0);
    lv_obj_set_style_bg_color(gw.card, lv_color_hex(sel ? TC_CARD_HI : TC_CARD), 0);
    lv_obj_set_style_opa(gw.card, enabled ? LV_OPA_COVER : LV_OPA_50, 0);
  }

  if (jbool(mmu, "has_bypass", false)) {
    lv_obj_clear_flag(bypass_card, LV_OBJ_FLAG_HIDDEN);
    bool sel = gate == GATE_BYPASS;
    lv_obj_set_style_border_color(bypass_card, lv_color_hex(sel ? TC_ACCENT : TC_CARD), 0);
    lv_obj_set_style_bg_color(bypass_card, lv_color_hex(sel ? TC_CARD_HI : TC_CARD), 0);
  } else {
    lv_obj_add_flag(bypass_card, LV_OBJ_FLAG_HIDDEN);
  }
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

void MmuPanel::handle_gate(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
  if (locked()) return;
  lv_obj_t *obj = lv_event_get_current_target(e);
  int g = (int)(intptr_t)lv_obj_get_user_data(obj);
  if (g == GATE_BYPASS) {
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
    ws.gcode_script("MMU_RECOVER");
    KUtils::notify_toast("Recovering MMU state");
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
  };
  init(m);
}
#endif
