#include "spoolman_panel.h"
#include "theme_colors.h"
#include "utils.h"
#include "portrait_ui.h"
#include "left_scrollbar.h"
#include "spdlog/spdlog.h"

LV_IMG_DECLARE(back);
LV_IMG_DECLARE(refresh_img);

#define SORTED_BY_ID   1 << 0
#define SORTED_BY_NAME 1 << 1
#define SORTED_BY_MAT  1 << 2
#define SORTED_BY_WT   1 << 3
#define SORTED_BY_LEN  1 << 4

SpoolmanPanel::SpoolmanPanel(KWebSocketClient &c, std::mutex &l)
  : ws(c)
  , lv_lock(l)
  , cont(lv_obj_create(lv_scr_act()))
  , spool_table(lv_table_create(cont))
  , list_cont(lv_obj_create(cont))
  , controls(lv_obj_create(cont))
  , switch_cont(lv_obj_create(controls))
  , show_archived(lv_switch_create(switch_cont))
  , reload_btn(controls, &refresh_img, "Reload", &SpoolmanPanel::_handle_callback, this)
  , back_btn(controls, &back, "Back", &SpoolmanPanel::_handle_callback, this)
  , active_id(-1)
  , sorted_by(SORTED_BY_ID)
{
  lv_obj_add_flag(list_cont, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_FLOATING);
  lv_obj_add_flag(cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_background(cont);

  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_all(cont, 0, 0);
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);

  lv_obj_set_height(spool_table, LV_PCT(75));
  lv_obj_align(spool_table, LV_ALIGN_TOP_MID, 0, 5);

  lv_table_set_col_cnt(spool_table, 8);
  auto screen_width = lv_disp_get_physical_hor_res(NULL);
  auto scale = (double)lv_disp_get_physical_hor_res(NULL) / 800.0;
  lv_table_set_col_width(spool_table, 0, 64 * scale); // id
  lv_table_set_col_width(spool_table, 3, 50 * scale); // color
  lv_table_set_col_width(spool_table, 6, 60 * scale); // set active
  lv_table_set_col_width(spool_table, 7, 60 * scale); // archive

  auto remain_width = screen_width - scale * (60 + 50 + 60 + 60);
  double len_field_width = 0.23 * remain_width;
  double material_width = 0.17 * remain_width;
  int name_width = remain_width - (2 * len_field_width) - material_width;
  lv_table_set_col_width(spool_table, 1, name_width); // name - product
  lv_table_set_col_width(spool_table, 2, material_width); // material
  lv_table_set_col_width(spool_table, 4, len_field_width);
  lv_table_set_col_width(spool_table, 5, len_field_width);
  
  // controls
  lv_obj_set_width(controls, LV_PCT(100));
  lv_obj_set_flex_flow(controls, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(controls, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END);

  // switch
  lv_obj_set_width(switch_cont, LV_PCT(50)); // push right
  lv_obj_t *label = lv_label_create(switch_cont);
  lv_label_set_text(label, "Show Archived");
  lv_obj_align(label, LV_ALIGN_BOTTOM_LEFT, 0, -10);
  lv_obj_align(show_archived, LV_ALIGN_LEFT_MID, 30, -10);
  lv_obj_clear_state(show_archived, LV_STATE_CHECKED);
  lv_obj_add_event_cb(show_archived, &SpoolmanPanel::_handle_spoolman_action, LV_EVENT_VALUE_CHANGED, this);

  lv_obj_align(back_btn.get_container(), LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  lv_obj_add_event_cb(spool_table, &SpoolmanPanel::_handle_spoolman_action, LV_EVENT_VALUE_CHANGED, this);
  lv_obj_add_event_cb(spool_table, &SpoolmanPanel::_handle_spoolman_action, LV_EVENT_DRAW_PART_BEGIN, this);

  if (ui::modern()) {
    lv_obj_set_style_pad_all(cont, 8, 0);
    lv_obj_set_style_pad_row(cont, 8, 0);
    lv_obj_set_style_border_width(cont, 0, 0);
    lv_obj_t *hdr = pui_row(cont);
    lv_obj_move_to_index(hdr, 0);
    pui_title(hdr, LV_SYMBOL_LIST "  Spoolman");
    lv_obj_t *sort_btn = lv_btn_create(hdr);
    lv_obj_set_height(sort_btn, 28);
    lv_obj_set_style_radius(sort_btn, 10, 0);
    lv_obj_set_style_shadow_width(sort_btn, 0, 0);
    lv_obj_set_style_pad_hor(sort_btn, 10, 0);
    lv_obj_set_style_bg_color(sort_btn, lv_color_hex(TC_BTN_NEUTRAL), 0);
    lv_obj_set_style_border_width(sort_btn, 1, 0);
    lv_obj_set_style_border_color(sort_btn, lv_color_hex(TC_BORDER), 0);
    lv_obj_t *sort_lbl = lv_label_create(sort_btn);
    lv_label_set_text(sort_lbl, LV_SYMBOL_SHUFFLE " ID");
    lv_obj_set_style_text_font(sort_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(sort_lbl, lv_color_hex(TC_TITLE), 0);
    lv_obj_center(sort_lbl);
    lv_obj_add_event_cb(sort_btn, [](lv_event_t *e) {
      auto *self = static_cast<SpoolmanPanel *>(lv_event_get_user_data(e));
      lv_obj_t *lbl = lv_obj_get_child(lv_event_get_current_target(e), 0);
      std::vector<json> sorted;
      if (self->sorted_by & SORTED_BY_ID) {
        self->sorted_by = SORTED_BY_NAME;
        lv_label_set_text(lbl, LV_SYMBOL_SHUFFLE " Name");
        KUtils::sort_map_values<uint32_t, json>(self->spools, sorted, [](json &a, json &b) {
          auto na = a["/filament/name"_json_pointer];
          auto nb = b["/filament/name"_json_pointer];
          return (na.is_string() ? na.get<std::string>() : "") < (nb.is_string() ? nb.get<std::string>() : "");
        });
      } else if (self->sorted_by & SORTED_BY_NAME) {
        self->sorted_by = SORTED_BY_WT;
        lv_label_set_text(lbl, LV_SYMBOL_SHUFFLE " Left");
        KUtils::sort_map_values<uint32_t, json>(self->spools, sorted, [](json &a, json &b) {
          auto wa = a["/remaining_weight"_json_pointer];
          auto wb = b["/remaining_weight"_json_pointer];
          return (wa.is_number() ? wa.get<double>() : 0.0) > (wb.is_number() ? wb.get<double>() : 0.0);
        });
      } else {
        self->sorted_by = SORTED_BY_ID;
        lv_label_set_text(lbl, LV_SYMBOL_SHUFFLE " ID");
        KUtils::sort_map_values<uint32_t, json>(self->spools, sorted, [](json &a, json &b) {
          return a["id"].template get<uint32_t>() < b["id"].template get<uint32_t>();
        });
      }
      self->populate_spools(sorted);
    }, LV_EVENT_CLICKED, this);

    // lista de tarjetas en vez de tabla (la tabla queda oculta para la logica heredada)
    lv_obj_add_flag(spool_table, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_FLOATING);
    lv_obj_clear_flag(list_cont, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_FLOATING);
    lv_obj_set_style_bg_color(cont, lv_color_hex(TC_BG), 0);
    lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
    lv_obj_set_size(list_cont, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(list_cont, 1);
    lv_obj_set_style_bg_opa(list_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list_cont, 0, 0);
    lv_obj_set_style_pad_all(list_cont, 0, 0);
    lv_obj_set_style_pad_row(list_cont, 6, 0);
    lv_obj_set_flex_flow(list_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list_cont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list_cont, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(list_cont, LV_OBJ_FLAG_SCROLLABLE);

    // (tabla heredada, ya sin uso en vertical)
    lv_obj_set_width(spool_table, LV_PCT(100));
    lv_obj_set_height(spool_table, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(spool_table, 1);
    lv_obj_align(spool_table, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_bg_color(spool_table, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_bg_opa(spool_table, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(spool_table, 14, 0);
    lv_obj_set_style_border_width(spool_table, 1, 0);
    lv_obj_set_style_border_color(spool_table, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_pad_all(spool_table, 0, 0);
    lv_obj_set_style_text_font(spool_table, &lv_font_montserrat_12, LV_PART_ITEMS);
    lv_obj_set_style_pad_all(spool_table, 4, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(spool_table, LV_OPA_TRANSP, LV_PART_ITEMS);
    lv_obj_set_style_border_width(spool_table, 0, LV_PART_ITEMS);
    int w = 272 - 16 - 2;
    lv_obj_set_style_bg_color(spool_table, lv_color_hex(TC_CARD), LV_PART_ITEMS);
    lv_obj_set_style_text_color(spool_table, lv_color_hex(TC_TEXT_TABLE), LV_PART_ITEMS);
    lv_obj_set_style_pad_all(spool_table, 3, LV_PART_ITEMS);
    lv_table_set_col_width(spool_table, 0, 18);
    lv_table_set_col_width(spool_table, 3, 10);
    lv_table_set_col_width(spool_table, 4, 40);
    lv_table_set_col_width(spool_table, 5, 38);
    lv_table_set_col_width(spool_table, 6, 26);
    lv_table_set_col_width(spool_table, 7, 26);
    lv_table_set_col_width(spool_table, 2, 38);
    lv_table_set_col_width(spool_table, 1, w - 18 - 10 - 40 - 38 - 26 - 26 - 38 - 4);

    lv_obj_set_style_bg_opa(controls, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(controls, 0, 0);
    lv_obj_set_style_pad_all(controls, 0, 0);
    lv_obj_set_style_pad_row(controls, 8, 0);
    lv_obj_set_style_pad_column(controls, 8, 0);
    lv_obj_set_height(controls, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(controls, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(controls, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(controls, LV_OBJ_FLAG_SCROLLABLE);

    reload_btn.make_wide(NULL, 0);
    lv_obj_set_size(reload_btn.get_container(), 100, 40);
    reload_btn.set_accent(lv_color_hex(TC_ACCENT));

    pui_card_style(switch_cont);
    lv_obj_set_height(switch_cont, 40);
    lv_obj_set_flex_grow(switch_cont, 1);
    lv_obj_set_style_pad_all(switch_cont, 0, 0);
    lv_obj_t *sl = lv_obj_get_child(switch_cont, 1);
    lv_obj_set_style_text_font(sl, &lv_font_montserrat_14, 0);
    lv_label_set_text(sl, "Archived");
    lv_obj_align(sl, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_align(show_archived, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_move_to_index(reload_btn.get_container(), 0);

    pui_back(back_btn);
  }

  ws.register_method_callback("notify_active_spool_set",
			      "SpoolmanPanel",
			      [this](json& d) { this->handle_active_id_update(d); });

}

SpoolmanPanel::~SpoolmanPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

void SpoolmanPanel::init() {
  json param = {
    { "request_method", "GET" },
    { "path", "/v1/spool?allow_archived=true" },
  };

  ws.send_jsonrpc("server.spoolman.proxy", param, [this](json &d) {
    auto &s = d["/result"_json_pointer];
    if (!s.is_null() && !s.empty()) {
      spools.clear();
      for (auto &e : s) {
        if (e.contains("id")) {
          uint32_t spool_id = e["id"].template get<uint32_t>();
          spools.insert({spool_id, e});
        }
      }

      std::vector<json> sorted_spools;
      KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [](json &a, json &b) {
	return a["id"].template get<uint32_t>() < b["id"].template get<uint32_t>();
      });
      sorted_by = SORTED_BY_ID;
      
      std::lock_guard<std::mutex> lock(this->lv_lock);
      populate_spools(sorted_spools);
    }
  });

  ws.send_jsonrpc("server.spoolman.get_spool_id", [this](json &d) {
    spdlog::trace("got spool active id {}", d.dump());
    auto &v = d["/result/spool_id"_json_pointer];
    if (!v.is_null()) {
      this->active_id = v.template get<int>();

      std::vector<json> sorted_spools;
      KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [](json &a, json &b) {
	return a["id"].template get<uint32_t>() < b["id"].template get<uint32_t>();
      });
      sorted_by = SORTED_BY_ID;
      
      std::lock_guard<std::mutex> lock(this->lv_lock);
      populate_spools(sorted_spools);

    }
  });
}

void SpoolmanPanel::foreground() {
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(cont);
}

std::string SpoolmanPanel::get_active_spool_name() {
  if (active_id < 0) {
    return "";
  }
  auto it = spools.find(static_cast<uint32_t>(active_id));
  if (it == spools.end()) {
    return "";
  }
  auto &el = it->second;
  auto vendor_json = el["/filament/vendor/name"_json_pointer];
  auto vendor = !vendor_json.is_null() ? vendor_json.template get<std::string>() : "";
  auto name_json = el["/filament/name"_json_pointer];
  auto name = !name_json.is_null() ? name_json.template get<std::string>() : "";
  return fmt::format("{} - {}", vendor, name);
}

json SpoolmanPanel::get_active_spool() {
  if (active_id < 0) {
    return json();
  }
  auto it = spools.find(static_cast<uint32_t>(active_id));
  if (it == spools.end()) {
    return json();
  }
  return it->second;
}

void SpoolmanPanel::request_select_for_print(std::function<void()> cb) {
  select_for_print_cb = std::move(cb);
}

void SpoolmanPanel::select_spool(int id) {
  json param = {
    {"spool_id", id}
  };
  ws.send_jsonrpc("server.spoolman.post_spool_id", param);
  // si un print espera la eleccion de filamento, devolver el control a PrintPanel
  if (select_for_print_cb) {
    active_id = id;
    auto cb = select_for_print_cb;
    select_for_print_cb = nullptr;
    lv_obj_move_background(cont);
    cb();
  }
}

/* Archivada o borrada: que Moonraker no le siga descontando lo que se imprime */
void SpoolmanPanel::clear_if_active(uint32_t id) {
  if ((int32_t)id != active_id) return;
  active_id = -1;
  ws.send_jsonrpc("server.spoolman.post_spool_id", json::object());
}

void SpoolmanPanel::set_archived(uint32_t id, bool archived) {
  if (archived) clear_if_active(id);
  json param = {
    { "request_method", "PATCH" },
    { "path", fmt::format("/v1/spool/{}", id) },
    { "body", { { "archived", archived } } }
  };
  ws.send_jsonrpc("server.spoolman.proxy", param, [this](json &d) {
    this->init();
  });
}

std::string SpoolmanPanel::spool_title(uint32_t id) {
  auto it = spools.find(id);
  if (it == spools.end()) return "";
  auto &n = it->second["/filament/name"_json_pointer];
  auto &w = it->second["/remaining_weight"_json_pointer];
  return fmt::format("{}\n#{}, {:.0f} g left", n.is_string() ? n.get<std::string>() : "Spool", id,
    w.is_number() ? w.get<double>() : 0.0);
}

void SpoolmanPanel::ask_remove(uint32_t id) {
  auto it = spools.find(id);
  if (it == spools.end()) return;
  static const char *hide[] = {"Archive", "Delete", "\n", "Go back", ""};
  static const char *bring[] = {"Restore", "Delete", "\n", "Go back", ""};
  const bool archived = it->second["archived"].template get<bool>();
  asked_id = id;
  lv_obj_t *m = lv_msgbox_create(NULL, archived ? "Archived spool" : "Remove spool",
    spool_title(id).c_str(), archived ? bring : hide, false);
  KUtils::style_lock_mbox(m);
  lv_obj_set_height(lv_msgbox_get_btns(m), 100);
  lv_obj_add_event_cb(m, [](lv_event_t *e) {
    auto *self = (SpoolmanPanel *)lv_event_get_user_data(e);
    lv_obj_t *box = lv_event_get_current_target(e);
    const char *t = lv_msgbox_get_active_btn_text(box);
    if (t == NULL) return;
    const std::string b = t;
    lv_msgbox_close(box);
    if (b == "Delete") self->ask_delete(self->asked_id);
    else if (b != "Go back") self->set_archived(self->asked_id, b == "Archive");
  }, LV_EVENT_VALUE_CHANGED, this);
}

void SpoolmanPanel::ask_delete(uint32_t id) {
  static const char *btns[] = {"Go back", "Delete", ""};
  lv_obj_t *m = lv_msgbox_create(NULL, "Delete for good?",
    (spool_title(id) + "\nIts history is lost too.").c_str(), btns, false);
  KUtils::style_lock_mbox(m);
  lv_obj_add_event_cb(m, [](lv_event_t *e) {
    auto *self = (SpoolmanPanel *)lv_event_get_user_data(e);
    lv_obj_t *box = lv_event_get_current_target(e);
    const uint16_t b = lv_msgbox_get_active_btn(box);
    if (b == LV_BTNMATRIX_BTN_NONE) return;
    lv_msgbox_close(box);
    if (b == 1) self->delete_spool(self->asked_id);
  }, LV_EVENT_VALUE_CHANGED, this);
}

void SpoolmanPanel::delete_spool(uint32_t id) {
  json param = {
    { "request_method", "DELETE" },
    { "path", fmt::format("/v1/spool/{}", id) }
  };
  ws.send_jsonrpc("server.spoolman.proxy", param, [this, id](json &d) {
    {
      std::lock_guard<std::mutex> lock(lv_lock);
      if (d.contains("error")) {
        KUtils::notify_toast("Spoolman could not delete it.");
        return;
      }
      clear_if_active(id);
      spools.erase(id);
      if (spools.empty()) lv_obj_clean(list_cont);
    }
    init();
  });
}

void SpoolmanPanel::handle_card_click(lv_event_t *e) {
  lv_obj_t *t = lv_event_get_current_target(e);
  auto it = card_ids.find(t);
  if (it == card_ids.end()) return;
  uint32_t id = it->second;
  // los botones de papelera guardan su id con el bit 31 puesto
  if (id & 0x80000000u) {
    ask_remove(id & 0x7fffffffu);
    return;
  }
  auto sp = spools.find(id);
  if (sp == spools.end()) return;
  bool archived = sp->second["archived"].template get<bool>();
  if (!archived && (int32_t)id != active_id) select_spool((int)id);
}

void SpoolmanPanel::populate_cards(std::vector<json> &sorted_spools) {
  card_ids.clear();
  lv_obj_clean(list_cont);
  bool skip_archive = !lv_obj_has_state(show_archived, LV_STATE_CHECKED);

  for (auto &el : sorted_spools) {
    bool is_archived = el["archived"].template get<bool>();
    if (skip_archive && is_archived) continue;
    uint32_t id = el["/id"_json_pointer].template get<uint32_t>();
    bool is_active = (int32_t)id == active_id;

    auto s = [&](const char *p) { auto &v = el[json::json_pointer(p)]; return v.is_string() ? v.template get<std::string>() : std::string(); };
    std::string vendor = s("/filament/vendor/name"), name = s("/filament/name"), mat = s("/filament/material");
    auto &rw = el["/remaining_weight"_json_pointer];
    auto &rl = el["/remaining_length"_json_pointer];
    double weight = rw.is_number() ? rw.template get<double>() : 0.0;
    double len = rl.is_number() ? rl.template get<double>() / 1000.0 : 0.0;

    lv_obj_t *card = lv_obj_create(list_cont);
    lv_obj_set_size(card, LV_PCT(100), 62);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_set_style_bg_color(card, lv_color_hex(is_active ? TC_CARD_HI : TC_CARD), 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(TC_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(is_active ? TC_ACCENT : TC_BORDER), 0);
    lv_obj_set_style_pad_all(card, 8, 0);
    lv_obj_set_style_pad_column(card, 10, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    card_ids[card] = id;
    lv_obj_add_event_cb(card, &SpoolmanPanel::_handle_card_click, LV_EVENT_CLICKED, this);

    lv_obj_t *dot = lv_obj_create(card);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dot, 30, 30);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dot, 1, 0);
    lv_obj_set_style_border_color(dot, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    uint32_t rgb = TC_BTN_NEUTRAL;
    auto &ch = el["/filament/color_hex"_json_pointer];
    if (ch.is_string()) { try { rgb = std::stoul(ch.template get<std::string>(), nullptr, 16); } catch (...) {} }
    lv_obj_set_style_bg_color(dot, lv_color_hex(rgb), 0);

    lv_obj_t *col = lv_obj_create(card);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_style_pad_all(col, 0, 0);
    lv_obj_set_style_pad_row(col, 1, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *nm = lv_label_create(col);
    lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
    lv_obj_set_width(nm, LV_PCT(100));
    lv_obj_set_height(nm, 18);
    lv_label_set_text(nm, name.c_str());
    lv_obj_set_style_text_font(nm, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(nm, lv_color_hex(is_archived ? TC_MUTED : TC_TITLE), 0);

    lv_obj_t *sub = lv_label_create(col);
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);
    lv_obj_set_width(sub, LV_PCT(100));
    lv_label_set_text(sub, (vendor.empty() ? mat : (mat.empty() ? vendor : vendor + "  |  " + mat)).c_str());
    lv_obj_set_style_text_font(sub, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(TC_TEXT2), 0);

    lv_obj_t *st = lv_label_create(col);
    lv_label_set_text(st, fmt::format("{:.0f} g   {:.0f} m", weight, len).c_str());
    lv_obj_set_style_text_font(st, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(st, lv_color_hex(TC_TEXT2), 0);

    if (is_active) {
      lv_obj_t *ok = lv_label_create(card);
      lv_label_set_text(ok, LV_SYMBOL_OK);
      lv_obj_set_style_text_font(ok, &lv_font_montserrat_22, 0);
      lv_obj_set_style_text_color(ok, lv_color_hex(TC_ACCENT), 0);
    }
    {
      lv_obj_t *ab = lv_btn_create(card);
      lv_obj_set_size(ab, 36, 36);
      lv_obj_set_style_radius(ab, 12, 0);
      lv_obj_set_style_shadow_width(ab, 0, 0);
      lv_obj_set_style_bg_color(ab, lv_color_hex(TC_BTN_NEUTRAL), 0);
      lv_obj_t *al = lv_label_create(ab);
      lv_label_set_text(al, LV_SYMBOL_TRASH);
      lv_obj_center(al);
      card_ids[ab] = id | 0x80000000u;
      lv_obj_add_event_cb(ab, &SpoolmanPanel::_handle_card_click, LV_EVENT_CLICKED, this);
    }
  }
}

void SpoolmanPanel::populate_spools(std::vector<json> &sorted_spools) {
  if (ui::modern()) {
    if (!spools.empty()) populate_cards(sorted_spools);
    return;
  }
  if (!spools.empty()) {
    const bool portrait = ui::modern();
    lv_table_set_cell_value(spool_table, 0, 0, portrait ? "#" : "ID");
    lv_table_set_cell_value(spool_table, 0, 1, "Name");
    lv_table_set_cell_value(spool_table, 0, 2, portrait ? "Mat" : "MAT");
    lv_table_set_cell_value(spool_table, 0, 4, portrait ? "Wt" : "Remain\nWeight");
    lv_table_set_cell_value(spool_table, 0, 5, portrait ? "Len" : "Remain\nLength");

    bool skip_archive = !lv_obj_has_state(show_archived, LV_STATE_CHECKED);

    size_t row_idx = 1;
    for (auto &el : sorted_spools) {
      spdlog::trace("spool {}", el.dump());
      bool is_archived = el["archived"].template get<bool>();
      if (skip_archive && is_archived) {
	continue;
      }
      
      auto id = el["/id"_json_pointer].template get<uint32_t>();
      bool is_active = id == active_id;

      auto vendor_json = el["/filament/vendor/name"_json_pointer];
      auto vendor = !vendor_json.is_null() ? vendor_json.template get<std::string>() : "";

      auto filament_name_json =  el["/filament/name"_json_pointer];
      auto filament_name = !filament_name_json.is_null() ? filament_name_json.template get<std::string>() : "";

      auto material_json = el["/filament/material"_json_pointer];
      auto material = !material_json.is_null() ? material_json.template get<std::string>(): "";

      auto remaining_weight_json = el["/remaining_weight"_json_pointer];
      auto remaining_weight = !remaining_weight_json.is_null() ? remaining_weight_json.template get<double>() : 0.0;

      auto remaining_len_json = el["/remaining_length"_json_pointer];
      auto remaining_len = !remaining_len_json.is_null()
      	? remaining_len_json.template get<double>() / 1000 // mm to m;
      	: 0.0;

      lv_table_set_cell_value(spool_table, row_idx, 0, std::to_string(id).c_str());
      lv_table_set_cell_value(spool_table, row_idx, 1,
			      portrait ? filament_name.c_str()
			               : fmt::format("{} - {}", vendor, filament_name).c_str());
      lv_table_set_cell_value(spool_table, row_idx, 2, material.c_str());
      lv_table_set_cell_value(spool_table, row_idx, 3, "");

      lv_table_set_cell_value(spool_table, row_idx, 4,
			      fmt::format(portrait ? "{:.0f} g" : "{:.1f} g", remaining_weight).c_str());
      lv_table_set_cell_value(spool_table, row_idx, 5,
			      fmt::format(portrait ? "{:.0f} m" : "{:.1f} m", remaining_len).c_str());

      lv_table_clear_cell_ctrl(spool_table, row_idx, 6, LV_TABLE_CELL_CTRL_MERGE_RIGHT);

      if (is_archived) {
	lv_table_set_cell_value(spool_table, row_idx, 7, LV_SYMBOL_UPLOAD);
      } else {
	if (!is_active) {
	  // prevent archiving active spool
	  lv_table_set_cell_value(spool_table, row_idx, 7, LV_SYMBOL_DRIVE);
	}
      }

      if (is_active) {
	lv_table_add_cell_ctrl(spool_table, row_idx, 6, LV_TABLE_CELL_CTRL_MERGE_RIGHT);
	lv_table_set_cell_value(spool_table, row_idx, 6, portrait ? LV_SYMBOL_OK : "(active)");
      } else {
	if (is_archived) {
	  lv_table_set_cell_value(spool_table, row_idx, 6, "");
	} else {
	  lv_table_set_cell_value(spool_table, row_idx, 6, LV_SYMBOL_PLAY);
	}
      }

      row_idx++;
    }
    lv_table_set_row_cnt(spool_table, row_idx);
  }
}

void SpoolmanPanel::handle_active_id_update(json &j) {
  spdlog::trace("active spool id update {}", j.dump());
  auto &v = j["/params/0/spool_id"_json_pointer];
  if (!v.is_null()) {
    active_id = v.template get<int>();

    std::vector<json> sorted_spools;
    KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [](json &a, json &b) {
      return a["id"].template get<uint32_t>() < b["id"].template get<uint32_t>();
    });
    sorted_by = SORTED_BY_ID;

    std::lock_guard<std::mutex> lock(lv_lock);
    populate_spools(sorted_spools);
  }
}

#ifdef SIMULATOR
void SpoolmanPanel::sim_setup_mock_data() {
  // Build a small fixture matching Spoolman's REST shape: enough variety to
  // exercise the color column, archived rendering, active highlight, and the
  // two-line "Remain Weight / Length" cells.
  std::vector<json> fake_spools = {
    {
      {"id", 1}, {"archived", false},
      {"filament", {{"name", "PolyTerra Sunshine Yellow"},
                    {"vendor", {{"name", "Polymaker"}}},
                    {"material", "PLA"}, {"color_hex", "FFD700"}}},
      {"remaining_weight", 832.4}, {"remaining_length", 277500.0}
    },
    {
      {"id", 2}, {"archived", false},
      {"filament", {{"name", "Galaxy Black"},
                    {"vendor", {{"name", "Prusament"}}},
                    {"material", "PETG"}, {"color_hex", "1A1A2E"}}},
      {"remaining_weight", 612.8}, {"remaining_length", 196900.0}
    },
    {
      {"id", 3}, {"archived", false},
      {"filament", {{"name", "Carbon Fiber Nylon"},
                    {"vendor", {{"name", "Fiberlogy"}}},
                    {"material", "PA-CF"}, {"color_hex", "2B2B2B"}}},
      {"remaining_weight", 425.0}, {"remaining_length", 132800.0}
    },
    {
      {"id", 4}, {"archived", false},
      {"filament", {{"name", "Silk Ruby Red"},
                    {"vendor", {{"name", "eSUN"}}},
                    {"material", "PLA"}, {"color_hex", "C0392B"}}},
      {"remaining_weight", 998.2}, {"remaining_length", 332100.0}
    },
    {
      {"id", 5}, {"archived", true},
      {"filament", {{"name", "Mint Green (empty)"},
                    {"vendor", {{"name", "Sunlu"}}},
                    {"material", "PLA"}, {"color_hex", "98FB98"}}},
      {"remaining_weight", 12.4}, {"remaining_length", 4100.0}
    }
  };

  spools.clear();
  for (auto &e : fake_spools) {
    spools.insert({e["id"].template get<uint32_t>(), e});
  }
  active_id = 2;  // Galaxy Black is loaded

  std::vector<json> sorted_spools;
  KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [](json &a, json &b) {
    return a["id"].template get<uint32_t>() < b["id"].template get<uint32_t>();
  });
  populate_spools(sorted_spools);
}
#endif

void SpoolmanPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == back_btn.get_container()) {
    spdlog::trace("spoolman back button pressed");
    // backed out without choosing a spool: drop any pending print confirmation
    select_for_print_cb = nullptr;
    lv_obj_move_background(cont);
  } else if (btn == reload_btn.get_container()) {
    spdlog::trace("spoolman reload button pressed");
    init();
  }
}

void SpoolmanPanel::handle_spoolman_action(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_VALUE_CHANGED) {
    lv_obj_t *clicked = lv_event_get_target(e);
    if (clicked == show_archived) {
      std::vector<json> sorted_spools;
      KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [](json &a, json &b) {
	return a["id"].template get<uint32_t>() < b["id"].template get<uint32_t>();
      });
      sorted_by = SORTED_BY_ID;

      populate_spools(sorted_spools);
      return;
    }

    uint16_t row;
    uint16_t col;

    lv_table_get_selected_cell(spool_table, &row, &col);
    uint16_t row_count = lv_table_get_row_cnt(spool_table);
    if (row == LV_TABLE_CELL_NONE || col == LV_TABLE_CELL_NONE || row >= row_count) {
      return;
    }

    if (row == 0) {
      if (col == 0) {
	// sort by id
	bool reversed = sorted_by & SORTED_BY_ID;
	std::vector<json> sorted_spools;
	KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [reversed](json &a, json &b) {
	  auto x = a["/id"_json_pointer].template get<uint32_t>();
	  auto y = b["/id"_json_pointer].template get<uint32_t>();

	  return reversed ? x > y : y > x;
	});

	sorted_by = (sorted_by ^ SORTED_BY_ID) & SORTED_BY_ID;

	populate_spools(sorted_spools);
	
      } else if (col == 1) {
	// sort by name
	bool reversed = sorted_by & SORTED_BY_NAME;
	std::vector<json> sorted_spools;
	KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [reversed](json &a, json &b) {
	  auto vendor = a["/filament/vendor/name"_json_pointer].template get<std::string>();
	  auto filament_name = a["/filament/name"_json_pointer].template get<std::string>();
	  auto x = fmt::format("{} - {}", vendor, filament_name);

	  vendor = b["/filament/vendor/name"_json_pointer].template get<std::string>();
	  filament_name = b["/filament/name"_json_pointer].template get<std::string>();
	  auto y = fmt::format("{} - {}", vendor, filament_name);

	  return reversed ? x > y : y > x;
	});
	sorted_by = (sorted_by ^ SORTED_BY_NAME) & SORTED_BY_NAME;

	populate_spools(sorted_spools);
	
      } else if (col == 2) {
	// sort by material
	bool reversed = sorted_by & SORTED_BY_MAT;
	std::vector<json> sorted_spools;
	KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [reversed](json &a, json &b) {
	  auto x = a["/filament/material"_json_pointer].template get<std::string>();
	  auto y = b["/filament/material"_json_pointer].template get<std::string>();

	  return reversed ? x > y : y > x;
	});
	sorted_by = (sorted_by ^ SORTED_BY_MAT) & SORTED_BY_MAT;

	populate_spools(sorted_spools);
	
      } else if (col == 3) {
	// sort by color
	// TODO: calculate color distance

      } else if (col == 4) {
	// sort by weight
	bool reversed = sorted_by & SORTED_BY_WT;
	std::vector<json> sorted_spools;
	KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [reversed](json &a, json &b) {
	  auto x = a["/remaining_weight"_json_pointer].template get<double>();
	  auto y = b["/remaining_weight"_json_pointer].template get<double>();	  

	  return reversed ? x > y : y > x;
	});
	sorted_by = (sorted_by ^ SORTED_BY_WT) & SORTED_BY_WT;

	populate_spools(sorted_spools);
	
      } else if (col == 5) {
	// sort by length
	bool reversed = sorted_by & SORTED_BY_LEN;
	std::vector<json> sorted_spools;
	KUtils::sort_map_values<uint32_t, json>(spools, sorted_spools, [reversed](json &a, json &b) {
	  auto x = a["/remaining_length"_json_pointer].template get<double>();
	  auto y = b["/remaining_length"_json_pointer].template get<double>();
	  return reversed ? x > y : y > x;
	});
	sorted_by = (sorted_by ^ SORTED_BY_LEN) & SORTED_BY_LEN;

	populate_spools(sorted_spools);

      }
    }
    
    const char *selected = lv_table_get_cell_value(spool_table, row, col);
    const char *spool_id = lv_table_get_cell_value(spool_table, row, 0);
    spdlog::trace("selected {}, {}, value {}", row, col, spool_id);
    if (row != 0) {
      if (col == 6 && selected != NULL && strlen(selected) != 0
	  && std::memcmp(LV_SYMBOL_PLAY, selected, 3) == 0) {
	// set active spool
	int id = std::stoi(spool_id);
	spdlog::trace("set active spool id {}", id);
	json param = {
	  {"spool_id", id}
	};

	ws.send_jsonrpc("server.spoolman.post_spool_id", param);

	// if a print is waiting on a filament choice, optimistically reflect the
	// new active spool, hide this screen and hand control back to PrintPanel
	// to re-confirm before starting the print.
	if (select_for_print_cb) {
	  active_id = id;
	  auto cb = select_for_print_cb;
	  select_for_print_cb = nullptr;
	  lv_obj_move_background(cont);
	  cb();
	}

      }

      if (col == 7 && selected != NULL && strlen(selected) != 0) {
	if (std::memcmp(LV_SYMBOL_DRIVE, selected, 3) == 0) {
	  // archive
	  json param = {
	    { "request_method", "PATCH" },
	    { "path", fmt::format("/v1/spool/{}", spool_id) },
	    { "body", {
		{ "archived", true }
	      }
	    }
	  };
	  
	  ws.send_jsonrpc("server.spoolman.proxy", param, [this](json &d) {
	    this->init();
	  });
	} else if (std::memcmp(LV_SYMBOL_UPLOAD, selected, 3) == 0) {
	  // unarchive
	  json param = {
	    { "request_method", "PATCH" },
	    { "path", fmt::format("/v1/spool/{}", spool_id) },
	    { "body", {
		{ "archived", false }
	      }
	    }
	  };
	  
	  ws.send_jsonrpc("server.spoolman.proxy", param, [this](json &d) {
	    this->init();
	  });
	}
      }
      
    }
  } else if (code == LV_EVENT_DRAW_PART_BEGIN) {
    lv_obj_draw_part_dsc_t * dsc = lv_event_get_draw_part_dsc(e);
    if(dsc->part == LV_PART_ITEMS) {
      uint32_t row = dsc->id /  lv_table_get_col_cnt(spool_table);
      uint32_t col = dsc->id - row * lv_table_get_col_cnt(spool_table);

      if (ui::modern()) {
	if (row == 0) {
	  dsc->label_dsc->align = LV_TEXT_ALIGN_CENTER;
	  dsc->label_dsc->color = lv_color_hex(TC_TEXT2);
	  dsc->rect_dsc->bg_color = lv_color_hex(TC_TABLE_HEAD);
	  dsc->rect_dsc->bg_opa = LV_OPA_COVER;
	} else if (col == 3) {
	  const char *spool_id = lv_table_get_cell_value(spool_table, row, 0);
	  const auto &spool = spools.find(std::stoi(spool_id));
	  if (spool != spools.end()) {
	    auto &c = spool->second["/filament/color_hex"_json_pointer];
	    if (!c.is_null()) {
	      dsc->rect_dsc->bg_color = lv_color_hex(std::stoul(c.template get<std::string>(), nullptr, 16));
	      dsc->rect_dsc->bg_opa = LV_OPA_COVER;
	    }
	  }
	} else {
	  dsc->rect_dsc->bg_color = (row % 2) ? lv_color_hex(TC_CARD) : lv_color_hex(TC_ROW_ALT);
	  dsc->rect_dsc->bg_opa = LV_OPA_COVER;
	}
	return;
      }
      if(row == 0) {
	dsc->label_dsc->align = LV_TEXT_ALIGN_CENTER;
	dsc->rect_dsc->bg_color = lv_color_mix(lv_palette_main(LV_PALETTE_BLUE),
					       dsc->rect_dsc->bg_color, LV_OPA_20);
	dsc->rect_dsc->bg_opa = LV_OPA_COVER;
      }

      if (row != 0 && col == 3) {
	const char *spool_id = lv_table_get_cell_value(spool_table, row, 0);
	uint32_t id = std::stoi(spool_id);
	const auto &spool = spools.find(id);
	if (spool != spools.end()) {
	  auto &c = spool->second["/filament/color_hex"_json_pointer];
	  if (!c.is_null()) {
	    dsc->rect_dsc->bg_color = lv_color_hex(std::stoul(c.template get<std::string>(),
							      nullptr, 16));
	  }
	}
      }

      if((row != 0 && row % 2) == 0) {
	dsc->rect_dsc->bg_color = lv_color_mix(lv_palette_main(LV_PALETTE_GREY),
					       dsc->rect_dsc->bg_color, LV_OPA_10);
	dsc->rect_dsc->bg_opa = LV_OPA_COVER;
      }
    }
  }
}
