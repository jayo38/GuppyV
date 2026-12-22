#include "mmu_settings_panel.h"
#include "mmu_panel.h"
#include "utils.h"
#include "theme_colors.h"
#include "left_scrollbar.h"
#include "spdlog/spdlog.h"

#include <algorithm>

LV_IMG_DECLARE(back);

enum {
  ID_RESET_MAP = 1, ID_PRELOAD, ID_CHECK, ID_CHECK_ALL,
  ID_UNLOCK, ID_MOTORS_OFF, ID_GRIP, ID_RELEASE, ID_RESET_MMU,
  ID_TOOL_BASE = 100,  // 100 + tool*2 + (0: minus, 1: plus)
};

static int jint(const json &j, const char *k, int def) {
  if (j.contains(k) && j[k].is_number()) return j[k].template get<int>();
  return def;
}
static bool jbool(const json &j, const char *k, bool def) {
  if (!j.contains(k)) return def;
  if (j[k].is_boolean()) return j[k].template get<bool>();
  if (j[k].is_number()) return j[k].template get<int>() != 0;
  return def;
}

static lv_obj_t *mk_card(lv_obj_t *parent, const char *title) {
  lv_obj_t *c = lv_obj_create(parent);
  lv_obj_set_width(c, lv_pct(100));
  lv_obj_set_height(c, LV_SIZE_CONTENT);
  lv_obj_set_style_radius(c, 14, 0);
  lv_obj_set_style_pad_all(c, 10, 0);
  lv_obj_set_style_pad_row(c, 6, 0);
  lv_obj_set_style_bg_color(c, lv_color_hex(TC_CARD), 0);
  lv_obj_set_style_border_width(c, 1, 0);
  lv_obj_set_style_border_color(c, lv_color_hex(TC_BORDER), 0);
  lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_t *t = lv_label_create(c);
  lv_label_set_text(t, title);
  lv_obj_set_style_text_font(t, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(t, lv_color_hex(TC_TITLE), 0);
  return c;
}

static lv_obj_t *mk_row(lv_obj_t *parent) {
  lv_obj_t *r = lv_obj_create(parent);
  lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(r, 0, 0);
  lv_obj_set_style_pad_column(r, 6, 0);
  lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(r, 0, 0);
  lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return r;
}

static lv_obj_t *mk_label(lv_obj_t *parent, const char *txt, uint32_t col) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  return l;
}

static lv_obj_t *mk_btn(lv_obj_t *parent, const char *txt, uint32_t col, int w, int id,
                        lv_event_cb_t cb, void *ud) {
  lv_obj_t *b = lv_btn_create(parent);
  if (w > 0) lv_obj_set_size(b, w, 36); else { lv_obj_set_height(b, 36); lv_obj_set_flex_grow(b, 1); }
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_40, LV_STATE_DISABLED);
  lv_obj_set_user_data(b, (void *)(intptr_t)id);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, txt);
  lv_obj_center(l);
  if (col == TC_BTN_NEUTRAL) {
    lv_obj_set_style_bg_color(b, lv_color_hex(TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(TC_TITLE), 0);
  } else {
    lv_color_t c = lv_color_hex(col), base = lv_color_hex(TC_CARD);
    lv_obj_set_style_bg_color(b, lv_color_mix(c, base, 48), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_mix(c, lv_color_hex(TC_BORDER), 140), 0);
    lv_obj_set_style_text_color(l, c, 0);
  }
  return b;
}

static lv_obj_t *mk_switch_row(lv_obj_t *parent, const char *txt, lv_event_cb_t cb, void *ud) {
  lv_obj_t *r = mk_row(parent);
  lv_obj_t *l = mk_label(r, txt, TC_TEXT2);
  lv_obj_set_flex_grow(l, 1);
  lv_obj_t *sw = lv_switch_create(r);
  lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, ud);
  return sw;
}

MmuSettingsPanel::MmuSettingsPanel(KWebSocketClient &websocket)
  : ws(websocket)
  , cont(lv_obj_create(lv_scr_act()))
  , list(lv_obj_create(cont))
{
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, lv_pct(100), lv_pct(100));
  lv_obj_set_style_pad_all(cont, 8, 0);
  lv_obj_set_style_pad_row(cont, 4, 0);
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);

  lv_obj_t *title = lv_label_create(cont);
  lv_obj_move_to_index(title, 0);
  lv_label_set_text(title, "MMU Settings");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(TC_TITLE), 0);

  lv_obj_set_width(list, lv_pct(100));
  lv_obj_set_height(list, 10);
  lv_obj_set_flex_grow(list, 1);
  lv_obj_set_style_pad_all(list, 0, 0);
  lv_obj_set_style_pad_row(list, 8, 0);
  lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);

  auto cb = [](lv_event_t *e) { ((MmuSettingsPanel *)e->user_data)->on_event(e); };

  // 1. Tools
  lv_obj_t *c1 = mk_card(list, "Tools (T -> gate)");
  tools_box = lv_obj_create(c1);
  lv_obj_set_size(tools_box, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(tools_box, 0, 0);
  lv_obj_set_style_pad_row(tools_box, 4, 0);
  lv_obj_set_style_bg_opa(tools_box, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(tools_box, 0, 0);
  lv_obj_clear_flag(tools_box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(tools_box, LV_FLEX_FLOW_COLUMN);
  lv_obj_t *r = mk_row(c1);
  mk_btn(r, "Reset map", TC_WARN, 0, ID_RESET_MAP, cb, this);
  endless_sw = mk_switch_row(c1, "Endless spool", cb, this);

  // 2. Selected gate
  lv_obj_t *c2 = mk_card(list, "Selected gate");
  gate_lbl = mk_label(c2, "Gate -", TC_TEXT2);
  r = mk_row(c2);
  btn_preload = mk_btn(r, "Preload", TC_OK, 0, ID_PRELOAD, cb, this);
  btn_check = mk_btn(r, "Check", TC_ACCENT, 0, ID_CHECK, cb, this);
  r = mk_row(c2);
  mk_btn(r, "Check all gates", TC_TEAL, 0, ID_CHECK_ALL, cb, this);

  // 3. State
  lv_obj_t *c3 = mk_card(list, "State");
  r = mk_row(c3);
  mk_btn(r, "Unlock", TC_ACCENT, 0, ID_UNLOCK, cb, this);
  mk_btn(r, "Motors off", TC_BTN_NEUTRAL, 0, ID_MOTORS_OFF, cb, this);
  r = mk_row(c3);
  mk_btn(r, "Grip", TC_PURPLE, 0, ID_GRIP, cb, this);
  mk_btn(r, "Release", TC_PURPLE, 0, ID_RELEASE, cb, this);
  enable_sw = mk_switch_row(c3, "MMU enabled", cb, this);
  r = mk_row(c3);
  mk_btn(r, "Reset state", TC_DANGER, 0, ID_RESET_MMU, cb, this);

  add_left_scrollbar(list);

  back_btn = std::make_unique<ButtonContainer>(cont, &back, "Back", [](lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED)
      lv_obj_move_background(((MmuSettingsPanel *)e->user_data)->cont);
  }, this);
  back_btn->make_wide(NULL, 0);
  lv_obj_set_size(back_btn->get_container(), LV_PCT(100), 42);

  lv_obj_move_background(cont);
}

MmuSettingsPanel::~MmuSettingsPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

void MmuSettingsPanel::foreground() {
  rebuild_tools();
  update(mmu);
  lv_obj_move_foreground(cont);
#ifdef SIMULATOR
  const char *s = getenv("GUPPY_SIM_MMU_SET");
  if (s && s[0] == '2') {
    lv_obj_update_layout(cont);
    lv_obj_scroll_to_y(list, LV_COORD_MAX, LV_ANIM_OFF);
  }
#endif
}

void MmuSettingsPanel::rebuild_tools() {
  json ttg = mmu.value("ttg_map", json::array());
  int n = (int)ttg.size();
  if (n == tools_shown) return;
  tools_shown = n;
  lv_obj_clean(tools_box);
  tool_vals.clear();
  auto cb = [](lv_event_t *e) { ((MmuSettingsPanel *)e->user_data)->on_event(e); };
  for (int t = 0; t < n; t++) {
    lv_obj_t *r = mk_row(tools_box);
    lv_obj_t *l = mk_label(r, ("T" + std::to_string(t)).c_str(), TC_TITLE);
    lv_obj_set_width(l, 36);
    mk_btn(r, LV_SYMBOL_MINUS, TC_BTN_NEUTRAL, 44, ID_TOOL_BASE + t * 2, cb, this);
    lv_obj_t *v = mk_label(r, "Gate -", TC_TEXT2);
    lv_obj_set_flex_grow(v, 1);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
    tool_vals.push_back(v);
    mk_btn(r, LV_SYMBOL_PLUS, TC_BTN_NEUTRAL, 44, ID_TOOL_BASE + t * 2 + 1, cb, this);
  }
}

void MmuSettingsPanel::refresh_tools() {
  json ttg = mmu.value("ttg_map", json::array());
  for (int t = 0; t < (int)tool_vals.size() && t < (int)ttg.size(); t++) {
    int g = ttg[t].is_number() ? ttg[t].template get<int>() : -1;
    lv_label_set_text_fmt(tool_vals[t], "Gate %d", g);
  }
}

void MmuSettingsPanel::set_state(lv_obj_t *obj, bool disabled) {
  if (disabled) lv_obj_add_state(obj, LV_STATE_DISABLED);
  else lv_obj_clear_state(obj, LV_STATE_DISABLED);
}

void MmuSettingsPanel::update(const json &m) {
  mmu = m;
  rebuild_tools();
  refresh_tools();
  int gate = jint(mmu, "gate", -1);
  if (gate >= 0) lv_label_set_text_fmt(gate_lbl, "Gate %d", gate);
  else lv_label_set_text(gate_lbl, "No gate selected");
  set_state(btn_preload, gate < 0);
  set_state(btn_check, gate < 0);
  if (jbool(mmu, "endless_spool_enabled", false)) lv_obj_add_state(endless_sw, LV_STATE_CHECKED);
  else lv_obj_clear_state(endless_sw, LV_STATE_CHECKED);
  if (jbool(mmu, "enabled", true)) lv_obj_add_state(enable_sw, LV_STATE_CHECKED);
  else lv_obj_clear_state(enable_sw, LV_STATE_CHECKED);
}

void MmuSettingsPanel::on_event(lv_event_t *e) {
  lv_obj_t *obj = lv_event_get_current_target(e);
  if (KUtils::is_printing() && !KUtils::is_paused()) {
    KUtils::notify_locked();
    update(mmu);  // put switches back
    return;
  }
  if (obj == endless_sw) {
    bool on = lv_obj_has_state(obj, LV_STATE_CHECKED);
    ws.gcode_script(fmt::format("MMU_ENDLESS_SPOOL ENABLE={}", on ? 1 : 0));
    KUtils::notify_toast(on ? "Endless spool on" : "Endless spool off");
    return;
  }
  if (obj == enable_sw) {
    bool on = lv_obj_has_state(obj, LV_STATE_CHECKED);
    ws.gcode_script(fmt::format("MMU ENABLE={}", on ? 1 : 0));
    KUtils::notify_toast(on ? "MMU enabled" : "MMU disabled");
    return;
  }
  int id = (int)(intptr_t)lv_obj_get_user_data(obj);
  int gate = jint(mmu, "gate", -1);
  if (id >= ID_TOOL_BASE) {
    int tool = (id - ID_TOOL_BASE) / 2;
    int d = ((id - ID_TOOL_BASE) % 2) ? 1 : -1;
    json ttg = mmu.value("ttg_map", json::array());
    int n = jint(mmu, "num_gates", 0);
    if (tool >= (int)ttg.size() || n <= 0) return;
    int cur = ttg[tool].is_number() ? ttg[tool].template get<int>() : 0;
    int ng = (cur + d + n) % n;
    ttg[tool] = ng;  // optimistic; Klipper's update confirms
    mmu["ttg_map"] = ttg;
    refresh_tools();
    ws.gcode_script(fmt::format("MMU_TTG_MAP TOOL={} GATE={}", tool, ng));
    return;
  }
  switch (id) {
  case ID_RESET_MAP:
    ws.gcode_script("MMU_TTG_MAP RESET=1");
    KUtils::notify_toast("Tool map reset");
    break;
  case ID_PRELOAD:
    if (gate < 0) return;
    ws.gcode_script(fmt::format("MMU_PRELOAD GATE={}", gate));
    KUtils::notify_toast(fmt::format("Preloading gate {}", gate));
    break;
  case ID_CHECK:
    if (gate < 0) return;
    ws.gcode_script(fmt::format("MMU_CHECK_GATE GATE={}", gate));
    KUtils::notify_toast(fmt::format("Checking gate {}", gate));
    break;
  case ID_CHECK_ALL:
    ws.gcode_script("MMU_CHECK_GATES ALL=1");
    KUtils::notify_toast("Checking all gates");
    break;
  case ID_UNLOCK:
    ws.gcode_script("MMU_UNLOCK");
    KUtils::notify_toast("MMU unlocked");
    break;
  case ID_MOTORS_OFF:
    ws.gcode_script("MMU_MOTORS_OFF");
    KUtils::notify_toast("MMU motors off");
    break;
  case ID_GRIP:
    ws.gcode_script("MMU_SERVO POS=down");
    KUtils::notify_toast("Grip");
    break;
  case ID_RELEASE:
    ws.gcode_script("MMU_SERVO POS=up");
    KUtils::notify_toast("Release");
    break;
  case ID_RESET_MMU: {
    static const char *btns[] = {"Reset", "Cancel", ""};
    mmu_ask("Reset the MMU state?\nHappy Hare forgets the loaded filament and gate.",
            btns, [this](uint16_t i) {
      if (i != 0) return;
      ws.gcode_script("MMU_RESET");
      KUtils::notify_toast("MMU reset");
    });
    break;
  }
  }
}
