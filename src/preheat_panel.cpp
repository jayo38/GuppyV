#include "preheat_panel.h"
#include "config.h"
#include "portrait_ui.h"
#include "state.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>

LV_IMG_DECLARE(back);
LV_IMG_DECLARE(cooldown_img);

static const char *TARGET_MAP[] = {"Both", "Nozzle", "Bed", ""};

PreheatPanel::PreheatPanel(KWebSocketClient &c)
  : ws(c)
  , cont(lv_obj_create(lv_scr_act()))
  , cooldown_btn(cont, &cooldown_img, "Cooldown", &PreheatPanel::on_click, this)
  , back_btn(cont, &back, "Back", &PreheatPanel::on_click, this)
{
  load();

  lv_obj_move_background(cont);
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(cont, lv_color_hex(TC_BG), 0);
  lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(cont, 0, 0);
  lv_obj_set_style_pad_all(cont, 8, 0);
  lv_obj_set_style_pad_row(cont, 8, 0);
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);

  pui_title(cont, "Preheat");

  target_btns = lv_btnmatrix_create(cont);
  lv_btnmatrix_set_map(target_btns, TARGET_MAP);
  lv_btnmatrix_set_btn_ctrl_all(target_btns, LV_BTNMATRIX_CTRL_CHECKABLE);
  lv_btnmatrix_set_one_checked(target_btns, true);
  lv_btnmatrix_set_btn_ctrl(target_btns, BOTH, LV_BTNMATRIX_CTRL_CHECKED);
  lv_obj_set_size(target_btns, LV_PCT(100), 40);
  lv_obj_set_style_pad_all(target_btns, 3, LV_PART_MAIN);
  lv_obj_set_style_pad_gap(target_btns, 3, LV_PART_MAIN);
  lv_obj_set_style_radius(target_btns, 12, LV_PART_MAIN);
  lv_obj_set_style_border_width(target_btns, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(target_btns, lv_color_hex(TC_BORDER), LV_PART_MAIN);
  lv_obj_set_style_bg_color(target_btns, lv_color_hex(TC_CARD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(target_btns, LV_OPA_TRANSP, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(target_btns, 0, LV_PART_ITEMS);
  lv_obj_set_style_border_width(target_btns, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(target_btns, 9, LV_PART_ITEMS);
  lv_obj_set_style_text_font(target_btns, &lv_font_montserrat_14, LV_PART_ITEMS);
  lv_obj_set_style_text_color(target_btns, lv_color_hex(TC_TEXT2), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(target_btns, LV_OPA_COVER, LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(target_btns, lv_color_hex(TC_BTN_PRIMARY), LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_text_color(target_btns, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);

  lv_obj_t *list = lv_obj_create(cont);
  lv_obj_set_width(list, LV_PCT(100));
  lv_obj_set_flex_grow(list, 1);
  lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_style_pad_all(list, 0, 0);
  lv_obj_set_style_pad_row(list, 8, 0);
  const bool portrait = !ui::landscape();   // en horizontal, dos por fila
  lv_obj_set_flex_flow(list, portrait ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW_WRAP);
  if (!portrait) {
    lv_obj_set_style_pad_column(list, 8, 0);
    lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  }

  for (size_t i = 0; i < presets.size(); i++) {
    Preset &p = presets[i];
    p.card = pui_card(list);
    lv_obj_set_flex_flow(p.card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(p.card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (portrait) {
      lv_obj_set_flex_grow(p.card, 1);
      lv_obj_set_style_max_height(p.card, 84, 0);
    } else {
      lv_obj_set_size(p.card, LV_PCT(49), LV_PCT(48));
    }
    lv_obj_set_style_pad_ver(p.card, 0, 0);
    lv_obj_set_style_pad_left(p.card, 14, 0);
    lv_obj_set_style_pad_right(p.card, 6, 0);
    lv_obj_add_flag(p.card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(p.card, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_event_cb(p.card, &PreheatPanel::on_click, LV_EVENT_CLICKED, this);

    lv_obj_t *col = lv_obj_create(p.card);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_style_pad_all(col, 0, 0);
    lv_obj_set_style_pad_row(col, 3, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    pui_label(col, p.name.c_str(), &lv_font_montserrat_18, TC_TITLE);
    p.info = pui_label(col, "", &lv_font_montserrat_14, TC_TEXT2);

    lv_obj_t *ed = lv_btn_create(p.card);
    lv_obj_set_size(ed, 44, 40);
    lv_obj_set_style_bg_color(ed, lv_color_hex(TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_radius(ed, 10, 0);
    lv_obj_set_style_shadow_width(ed, 0, 0);
    lv_obj_set_user_data(ed, (void *)(intptr_t)(i + 1));
    lv_obj_t *el = pui_label(ed, LV_SYMBOL_EDIT, &lv_font_montserrat_16, TC_TEXT2);
    lv_obj_center(el);
    lv_obj_add_event_cb(ed, [](lv_event_t *e) {
      auto *self = (PreheatPanel *)lv_event_get_user_data(e);
      self->open_editor((size_t)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e)) - 1);
    }, LV_EVENT_CLICKED, this);
  }

  lv_obj_t *foot = pui_row(cont);
  for (ButtonContainer *b : {&cooldown_btn, &back_btn}) {
    lv_obj_t *c = b->get_container();
    b->make_wide(NULL, 0);
    lv_obj_set_parent(c, foot);
    lv_obj_set_flex_grow(c, 1);
    lv_obj_set_height(c, 44);
  }
  cooldown_btn.set_accent(lv_color_hex(TC_CYAN));

  // solo trabaja con la pantalla a la vista; corre con lv_lock ya cogido
  refresh_timer = lv_timer_create([](lv_timer_t *t) {
    ((PreheatPanel *)t->user_data)->refresh();
  }, 1000, this);
  lv_timer_pause(refresh_timer);
  refresh();
}

PreheatPanel::~PreheatPanel() {
  if (refresh_timer) lv_timer_del(refresh_timer);
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

void PreheatPanel::load() {
  Config *conf = Config::get_instance();
  if (!conf->get_json("/default_printer").is_null()) {
    json &j = conf->get_json(conf->df() + "preheat");
    if (j.is_array()) {
      for (auto &p : j) {
        if (presets.size() < 4 && p.is_object() && p.value("nozzle", json()).is_number()
            && p.value("bed", json()).is_number() && p.value("name", json()).is_string()) {
          presets.push_back({p["name"].template get<std::string>(), p["nozzle"].template get<int>(),
                             p["bed"].template get<int>()});
        }
      }
    }
  }
  if (presets.empty()) {
    presets = {{"PLA", 210, 60}, {"PETG", 240, 75}, {"ABS / ASA", 250, 100}, {"TPU", 225, 45}};
  }
}

void PreheatPanel::save() {
  json j = json::array();
  for (auto &p : presets) j.push_back({{"name", p.name}, {"nozzle", p.nozzle}, {"bed", p.bed}});
  Config *conf = Config::get_instance();
  conf->set<json>(conf->df() + "preheat", j);
  conf->save();
}

int PreheatPanel::max_temp(const char *heater, int fallback) {
  auto v = State::get_instance()->get_data(
    json::json_pointer(fmt::format("/printer_state/configfile/settings/{}/max_temp", heater)));
  return v.is_number() ? (int)v.template get<double>() : fallback;
}

static int target_of(const char *heater) {
  auto v = State::get_instance()->get_data(
    json::json_pointer(fmt::format("/printer_state/{}/target", heater)));
  return v.is_number() ? (int)v.template get<double>() : 0;
}

/* Textos y borde de color en el material que ya se esta calentando */
void PreheatPanel::refresh() {
  const int n = target_of("extruder"), b = target_of("heater_bed");
  for (auto &p : presets) {
    std::string txt = fmt::format("{}°  /  {}° bed", p.nozzle, p.bed);
    if (txt != lv_label_get_text(p.info)) lv_label_set_text(p.info, txt.c_str());
    const bool on = (n > 0 || b > 0) && (n == p.nozzle || n == 0) && (b == p.bed || b == 0);
    lv_color_t c = lv_color_hex(on ? TC_ORANGE : TC_BORDER);
    if (lv_obj_get_style_border_color(p.card, 0).full != c.full) lv_obj_set_style_border_color(p.card, c, 0);
  }
}

void PreheatPanel::foreground() {
  refresh();
  lv_timer_resume(refresh_timer);
  lv_obj_move_foreground(cont);
}

void PreheatPanel::heat(const Preset &p) {
  if (KUtils::is_printing()) {
    KUtils::notify_locked();
    return;
  }
  const uint16_t t = [this]() {
    for (uint16_t i = 0; i < 3; i++)
      if (lv_btnmatrix_has_btn_ctrl(target_btns, i, LV_BTNMATRIX_CTRL_CHECKED)) return i;
    return (uint16_t)BOTH;
  }();
  const int n = std::min(p.nozzle, max_temp("extruder", 300));
  const int b = std::min(p.bed, max_temp("heater_bed", 120));
  std::string g;
  if (t != BED) g += fmt::format("SET_HEATER_TEMPERATURE HEATER=extruder TARGET={}\n", n);
  if (t != NOZZLE) g += fmt::format("SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET={}\n", b);
  g.pop_back();
  std::string what = t == BOTH ? fmt::format("Nozzle {}°  /  Bed {}°", n, b)
                   : t == NOZZLE ? fmt::format("Nozzle {}°", n) : fmt::format("Bed {}°", b);
  const std::string name = p.name;
  KUtils::confirm(fmt::format("Heat for {}?\n{}", name, what), [this, name, g]() {
    spdlog::info("preheat {}: {}", name, g);
    ws.gcode_script(g);
    KUtils::notify_toast(fmt::format("Heating for {}", name), 1500);
  });
}

void PreheatPanel::step(int which, int delta) {
  const int hi = which == 0 ? max_temp("extruder", 300) : max_temp("heater_bed", 120);
  edit_val[which] = std::max(0, std::min(hi, edit_val[which] + delta));
  lv_label_set_text_fmt(edit_lbl[which], "%d°", edit_val[which]);
}

void PreheatPanel::open_editor(size_t idx) {
  if (idx >= presets.size() || editor != NULL) return;
  edit_idx = idx;
  editor = lv_obj_create(lv_layer_top());
  KUtils::style_dialog_overlay(editor);
  lv_obj_set_style_bg_color(editor, lv_color_black(), 0);

  lv_obj_t *box = lv_obj_create(editor);
  KUtils::style_dialog_box(box);
  lv_obj_set_size(box, LV_PCT(92), LV_SIZE_CONTENT);
  lv_obj_set_style_max_width(box, 340, 0);
  lv_obj_set_style_radius(box, 16, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, 12, 0);
  lv_obj_center(box);
  pui_title(box, presets[idx].name.c_str());

  const char *names[] = {"Nozzle", "Bed"};
  const int vals[] = {presets[idx].nozzle, presets[idx].bed};
  for (int w = 0; w < 2; w++) {
    edit_val[w] = vals[w];
    pui_label(box, names[w], &lv_font_montserrat_14, TC_TEXT2);
    lv_obj_t *row = pui_row(box);
    for (int side = 0; side < 3; side++) {
      if (side == 1) {
        edit_lbl[w] = pui_label(row, "", &lv_font_montserrat_24, TC_TITLE);
        continue;
      }
      lv_obj_t *b = lv_btn_create(row);
      lv_obj_set_size(b, 64, 48);
      lv_obj_set_style_radius(b, 12, 0);
      lv_obj_set_style_shadow_width(b, 0, 0);
      lv_obj_set_style_bg_color(b, lv_color_hex(TC_BTN_NEUTRAL), 0);
      lv_obj_center(pui_label(b, side == 0 ? LV_SYMBOL_MINUS : LV_SYMBOL_PLUS, &lv_font_montserrat_18, TC_TITLE));
      lv_obj_set_user_data(b, (void *)(intptr_t)(w * 2 + (side ? 1 : 0)));
      auto cb = [](lv_event_t *e) {
        int id = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e));
        ((PreheatPanel *)lv_event_get_user_data(e))->step(id / 2, id % 2 ? 5 : -5);
      };
      lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, this);
      lv_obj_add_event_cb(b, cb, LV_EVENT_LONG_PRESSED_REPEAT, this);
    }
    step(w, 0);
  }

  lv_obj_t *foot = pui_row(box);
  for (int s = 0; s < 2; s++) {
    lv_obj_t *b = lv_btn_create(foot);
    lv_obj_set_height(b, 44);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(s ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL), 0);
    lv_obj_t *l = pui_label(b, s ? "Save" : "Cancel", &lv_font_montserrat_16, TC_TITLE);
    if (s) lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_center(l);
    lv_obj_set_user_data(b, (void *)(intptr_t)s);
    lv_obj_add_event_cb(b, [](lv_event_t *e) {
      auto *self = (PreheatPanel *)lv_event_get_user_data(e);
      if (lv_obj_get_user_data(lv_event_get_current_target(e)) != NULL) {
        self->presets[self->edit_idx].nozzle = self->edit_val[0];
        self->presets[self->edit_idx].bed = self->edit_val[1];
        self->save();
        self->refresh();
      }
      lv_obj_del_async(self->editor);
      self->editor = NULL;
    }, LV_EVENT_CLICKED, this);
  }
}

void PreheatPanel::on_click(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
  auto *self = (PreheatPanel *)lv_event_get_user_data(e);
  lv_obj_t *o = lv_event_get_current_target(e);
  if (o == self->back_btn.get_container()) {
    lv_timer_pause(self->refresh_timer);
    lv_obj_move_background(self->cont);
  } else if (o == self->cooldown_btn.get_container()) {
    if (self->cooldown_cb) self->cooldown_cb();
  } else {
    for (auto &p : self->presets) if (o == p.card) { self->heat(p); break; }
  }
}
