#include "mesh_pick.h"
#include "config.h"
#include "portrait_ui.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cctype>
#include <vector>

namespace {

KWebSocketClient *ws = NULL;
std::mutex *lv_lock = NULL;
lv_obj_t *overlay = NULL;
std::vector<std::string> shown;
std::function<void()> changed;

json &saved() {
  Config *c = Config::get_instance();
  return c->get_json(c->df() + "mesh_next");
}

void set_next(const std::string &name) {
  saved() = name;
  Config::get_instance()->save();
}

std::vector<std::string> names() {
  std::vector<std::string> out;
  json p = State::get_instance()->get_data("/printer_state/bed_mesh/profiles"_json_pointer);
  if (p.is_object()) for (auto &el : p.items()) out.push_back(el.key());
  return out;
}

void close_list() {
  if (overlay == NULL) return;
  lv_obj_del_async(overlay);   // se cierra desde un boton suyo
  overlay = NULL;
}

void load(const std::string &name) {
  ws->gcode_script(fmt::format("BED_MESH_PROFILE LOAD=\"{}\"", name));
}

void pick(const std::string &name) {
  close_list();
  if (KUtils::is_printing()) {
    const bool same = name == MeshPick::active();
    set_next(same ? "" : name);
    if (!same) KUtils::notify_toast("Saved for the next print.");
  } else {
    load(name);
  }
  if (changed) changed();
}

}  // namespace

namespace MeshPick {

void setup(KWebSocketClient &w, std::mutex &l) { ws = &w; lv_lock = &l; }

bool any() { return !names().empty(); }

std::string active() {
  json n = State::get_instance()->get_data("/printer_state/bed_mesh/profile_name"_json_pointer);
  return n.is_string() ? n.get<std::string>() : "";
}

std::string next() {
  const json &n = saved();
  return n.is_string() ? n.get<std::string>() : "";
}

void apply_next() {
  const std::string n = next();
  if (n.empty() || ws == NULL || KUtils::is_printing()) return;
  const auto all = names();
  if (std::find(all.begin(), all.end(), n) == all.end()) {   // borrada mientras tanto
    set_next("");
    return;
  }
  spdlog::info("mesh for the next print: {}", n);
  ws->gcode_script(fmt::format("BED_MESH_PROFILE LOAD=\"{}\"", n), [n](json &j) {
    if (j.contains("error")) return;   // se vuelve a intentar al reconectar
    std::lock_guard<std::mutex> lock(*lv_lock);
    if (next() == n) set_next("");
  });
}

std::string clean(const std::string &name) {
  std::string out;
  for (unsigned char c : name) {
    if (std::isalnum(c) || c == '_' || c == '-') out += c;
    else if (c == ' ' && !out.empty()) out += '_';
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  return out;
}

void open(std::function<void()> cb) {
  if (overlay != NULL || ws == NULL) return;
  shown = names();
  if (shown.empty()) return;
  changed = std::move(cb);
  const bool printing = KUtils::is_printing();
  const std::string sel = !next().empty() ? next() : active();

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

  pui_title(box, printing ? "Mesh for the next print" : "Bed mesh");
  if (printing) {
    lv_obj_t *t = pui_label(box, active().empty() ? "This print goes on as it is."
      : fmt::format("This print keeps \"{}\".", active()).c_str(), &lv_font_montserrat_14, TC_TEXT2);
    lv_obj_set_width(t, LV_PCT(100));
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  }
  lv_obj_t *body = pui_list(box);
  lv_obj_set_flex_grow(body, 0);
  lv_obj_set_height(body, LV_SIZE_CONTENT);
  lv_obj_set_style_max_height(body, ui::height() - 190, 0);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);
  for (size_t i = 0; i < shown.size(); i++) {
    const bool on = shown[i] == sel;
    lv_obj_t *r = pui_card(body, on ? TC_ACCENT : TC_BORDER, TC_BTN_NEUTRAL);
    lv_obj_set_height(r, 46);
    lv_obj_set_style_pad_ver(r, 0, 0);
    lv_obj_set_style_pad_hor(r, 14, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(r, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_user_data(r, (void *)(intptr_t)i);
    lv_obj_add_event_cb(r, [](lv_event_t *e) {
      pick(shown[(size_t)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e))]);
    }, LV_EVENT_CLICKED, NULL);
    lv_obj_t *n = pui_label(r, shown[i].c_str(), &lv_font_montserrat_16, TC_TITLE);
    lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
    lv_obj_set_size(n, 10, 20);
    lv_obj_set_flex_grow(n, 1);
    if (on) pui_label(r, LV_SYMBOL_OK, &lv_font_montserrat_16, TC_ACCENT);
  }
  lv_obj_t *no = lv_btn_create(box);
  lv_obj_set_size(no, LV_PCT(100), 44);
  lv_obj_set_style_radius(no, 10, 0);
  lv_obj_set_style_shadow_width(no, 0, 0);
  lv_obj_set_style_bg_color(no, lv_color_hex(TC_BACK_BG), 0);
  lv_obj_center(pui_label(no, "Close", &lv_font_montserrat_16, TC_TITLE));
  lv_obj_add_event_cb(no, [](lv_event_t *) { close_list(); }, LV_EVENT_CLICKED, NULL);
}

}  // namespace MeshPick
