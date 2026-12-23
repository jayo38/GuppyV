#include "print_panel.h"
#include "portrait_ui.h"
#include "theme_colors.h"
#include "file_panel.h"
#include "spoolman_panel.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <cstdlib>
#include <map>
#include <sstream>

LV_IMG_DECLARE(info_img);
LV_IMG_DECLARE(print);
LV_IMG_DECLARE(back);

#define SORTED_BY_NAME 1 << 0
#define SORTED_BY_MODIFIED  1 << 1

PrintPanel::PrintPanel(KWebSocketClient &websocket, std::mutex &lock, PrintStatusPanel &ps, SpoolmanPanel &spool)
  : NotifyConsumer(lock)
  , ws(websocket)
  , sm(spool)
  , files_cont(lv_obj_create(lv_scr_act()))
  , filament_cont(lv_obj_create(lv_scr_act()))
  , filament_box(lv_obj_create(filament_cont))
  , filament_content_cont(lv_obj_create(filament_box))
  , filament_row_cont(lv_obj_create(filament_content_cont))
  , filament_swatch(lv_obj_create(filament_row_cont))
  , filament_name_label(lv_label_create(filament_row_cont))
  , filament_detail_label(lv_label_create(filament_content_cont))
  , filament_enough_label(lv_label_create(filament_content_cont))
  , filament_yes_btn(lv_btn_create(filament_box))
  , filament_no_btn(lv_btn_create(filament_box))
  , left_cont(lv_obj_create(files_cont))
  , file_table_btns(lv_obj_create(left_cont))
  , refresh_btn(lv_btn_create(file_table_btns))
  , modified_sort_btn(lv_btn_create(file_table_btns))
  , az_sort_btn(lv_btn_create(file_table_btns))
  , file_table(lv_table_create(left_cont))
  , file_view(lv_obj_create(files_cont))
  , status_btn(file_view, &info_img, "Status", &PrintPanel::_handle_status_btn, this)
  , print_btn(file_view, &print, "Print", &PrintPanel::_handle_print_callback, this)
  , back_btn(file_view, &back, "Back", &PrintPanel::_handle_back_btn, this)
  , root("", "", 0)
  , cur_dir(&root)
  , cur_file(NULL)
  , file_panel(file_view)
  , print_status(ps)
  , sort_mode(SORTED_BY_MODIFIED)
  , sort_reversed(true)
{
  spdlog::trace("building print panel");
  lv_obj_move_background(files_cont);

  lv_obj_set_size(files_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(files_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(files_cont, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_all(files_cont, 0, 0);

  // left side cont
  lv_obj_set_height(left_cont, LV_PCT(100));
  lv_obj_clear_flag(left_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(left_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_grow(left_cont, 1);
  lv_obj_set_style_pad_all(left_cont, 0, 0);

  // file view buttons
  lv_obj_t *label = NULL;

  /* Explicit m10 override - theme cascade alone isn't reaching these labels for
   * some reason, possibly because they're children of plain lv_btn which carries
   * its own default style. Forcing the font here matches the rest of the UI. */
  label = lv_label_create(refresh_btn);
  lv_label_set_text(label, LV_SYMBOL_REFRESH " Reload");
  lv_obj_set_style_text_font(label, &lv_font_montserrat_12, 0);
  lv_obj_center(label);

  label = lv_label_create(modified_sort_btn);
  lv_label_set_text(label, LV_SYMBOL_LIST " Modified");
  lv_obj_set_style_text_font(label, &lv_font_montserrat_12, 0);
  lv_obj_center(label);

  label = lv_label_create(az_sort_btn);
  lv_label_set_text(label, LV_SYMBOL_LIST " A-Z");
  lv_obj_set_style_text_font(label, &lv_font_montserrat_12, 0);
  lv_obj_center(label);

  lv_obj_add_event_cb(refresh_btn, &PrintPanel::_handle_btns, LV_EVENT_CLICKED, this);
  lv_obj_add_event_cb(modified_sort_btn, &PrintPanel::_handle_btns, LV_EVENT_CLICKED, this);
  lv_obj_add_event_cb(az_sort_btn, &PrintPanel::_handle_btns, LV_EVENT_CLICKED, this);

  lv_obj_set_style_pad_hor(refresh_btn, 19, 0);
  lv_obj_set_style_pad_hor(modified_sort_btn, 19, 0);
  lv_obj_set_style_pad_hor(az_sort_btn, 19, 0);

  lv_obj_set_size(file_table_btns, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(file_table_btns, 0, 0);

  lv_obj_clear_flag(file_table_btns, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(file_table_btns, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(file_table_btns, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_set_size(file_table, LV_PCT(100), LV_PCT(100));
  lv_table_set_col_width(file_table, 0, LV_PCT(100));
  lv_table_set_col_cnt(file_table, 1);
  lv_obj_add_event_cb(file_table, &PrintPanel::_handle_callback, LV_EVENT_ALL, this);
  lv_obj_set_scroll_dir(file_table, LV_DIR_TOP | LV_DIR_BOTTOM);

  lv_obj_set_height(file_view, LV_PCT(100));
  lv_obj_clear_flag(file_view, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_grow(file_view, 1);

  static lv_coord_t grid_main_row_dsc[] = {LV_GRID_FR(3), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t grid_main_col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(file_view, grid_main_col_dsc, grid_main_row_dsc);
  lv_obj_set_grid_cell(file_panel.get_container(), LV_GRID_ALIGN_STRETCH, 0, 3, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_style_pad_all(file_panel.get_container(), 0, 0);

  lv_obj_set_grid_cell(status_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(print_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
  lv_obj_set_grid_cell(back_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 1, 1);

  if (ui::modern()) {
    /* Vertical: lista de archivos arriba a lo ancho, vista previa y botones debajo. */
    lv_obj_set_flex_flow(files_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_width(left_cont, LV_PCT(100));
    lv_obj_set_height(left_cont, 10);
    lv_obj_set_flex_grow(left_cont, 1);
    lv_obj_set_width(file_view, LV_PCT(100));
    lv_obj_set_height(file_view, LV_PCT(50));
    lv_obj_set_flex_grow(file_view, 0);

    // Titulo + chips arriba
    lv_obj_set_style_pad_hor(left_cont, 8, 0);
    lv_obj_set_style_pad_top(left_cont, 8, 0);
    lv_obj_set_style_pad_row(left_cont, 6, 0);
    lv_obj_t *fm_title = lv_label_create(left_cont);
    lv_label_set_text(fm_title, LV_SYMBOL_FILE "  G-code list");
    lv_obj_set_style_text_font(fm_title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(fm_title, lv_color_hex(TC_TITLE), 0);
    lv_obj_move_to_index(fm_title, 0);
    lv_obj_t *chips[] = {refresh_btn, modified_sort_btn, az_sort_btn};
    for (lv_obj_t *c : chips) {
      lv_obj_set_style_pad_hor(c, 10, 0);
      lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_bg_color(c, lv_color_hex(TC_ACCENT_BG2), 0);
      lv_obj_set_style_text_color(c, lv_color_hex(TC_TITLE), 0);   // en los temas claros salia blanco
      lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
      lv_obj_set_style_shadow_width(c, 0, 0);
    }

    // Lista de archivos: filas tipo tarjeta, la elegida resaltada en azul
    lv_obj_set_style_bg_opa(file_table, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(file_table, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(file_table, 0, LV_PART_MAIN);
    lv_obj_set_style_text_font(file_table, &lv_font_montserrat_16, LV_PART_ITEMS);
    lv_obj_set_style_text_color(file_table, lv_color_hex(TC_SEL_TEXT), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(file_table, lv_color_hex(TC_CARD), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(file_table, LV_OPA_COVER, LV_PART_ITEMS);
    // filas altas y sueltas: el borde, del color del fondo, hace de separacion
    lv_obj_set_style_pad_top(file_table, 18, LV_PART_ITEMS);
    lv_obj_set_style_pad_bottom(file_table, 18 + 4, LV_PART_ITEMS);
    lv_obj_set_style_pad_hor(file_table, 14, LV_PART_ITEMS);
    lv_obj_set_style_border_side(file_table, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS);
    lv_obj_set_style_border_width(file_table, 8, LV_PART_ITEMS);
    lv_obj_set_style_border_color(file_table, lv_color_hex(TC_BG), LV_PART_ITEMS);
    lv_obj_add_event_cb(file_table, [](lv_event_t *e) {
      auto *self = static_cast<PrintPanel *>(lv_event_get_user_data(e));
      lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
      if (dsc->part != LV_PART_ITEMS || self->cur_file == NULL) return;
      if (dsc->id < self->rows.size() && self->rows[dsc->id].file && self->rows[dsc->id].name == self->cur_file->name) {
        dsc->rect_dsc->bg_color = lv_color_hex(TC_BTN_PRIMARY);
        dsc->label_dsc->color = lv_color_white();
      }
    }, LV_EVENT_DRAW_PART_BEGIN, this);

    // Zona inferior: ficha del archivo + botones Print / Status / Back
    static lv_coord_t fm_row_dsc[] = {LV_GRID_FR(1), 48, LV_GRID_TEMPLATE_LAST};
    if (ui::landscape()) fm_row_dsc[1] = 58;
    static lv_coord_t fm_col_dsc[] = {LV_GRID_FR(4), LV_GRID_FR(3), LV_GRID_FR(4), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(file_view, fm_col_dsc, fm_row_dsc);
    lv_obj_set_style_pad_all(file_view, 6, 0);
    lv_obj_set_style_pad_row(file_view, 6, 0);
    lv_obj_set_style_pad_column(file_view, 6, 0);
    lv_obj_set_grid_cell(file_panel.get_container(), LV_GRID_ALIGN_STRETCH, 0, 3, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(print_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_grid_cell(status_btn.get_container(), LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_grid_cell(back_btn.get_container(), LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_style_pad_all(file_panel.get_container(), 8, 0);
    print_btn.make_wide(NULL, 0);
    status_btn.make_wide(NULL, 0);
    back_btn.make_wide(NULL, 0);
    print_btn.set_text(LV_SYMBOL_DOWNLOAD "  Print");
    status_btn.set_accent(lv_color_hex(TC_TEXT2));
    print_btn.set_accent(lv_color_hex(TC_ACCENT));
    lv_obj_set_style_bg_color(print_btn.get_container(), lv_color_hex(TC_BTN_PRIMARY), 0);
    lv_obj_set_style_border_color(print_btn.get_container(), lv_color_hex(TC_BTN_PRIMARY), 0);
    lv_obj_set_style_text_color(print_btn.get_label(), lv_color_white(), 0);
    if (ui::landscape()) {   // lista a la izquierda, ficha y botones a la derecha
      lv_obj_set_flex_flow(files_cont, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(left_cont, 10, LV_PCT(100));
      lv_obj_set_size(file_view, LV_PCT(46), LV_PCT(100));
      if (ui::width() < 560) lv_obj_set_style_text_font(file_table, &lv_font_montserrat_14, LV_PART_ITEMS);
    }
  }
  lv_obj_move_foreground(back_btn.get_container());
  lv_obj_move_foreground(print_btn.get_container());
  lv_obj_move_foreground(status_btn.get_container());

  // spoolman "use the same filament?" confirm dialog (shared dialog look)
  KUtils::style_dialog_overlay(filament_cont);
  lv_obj_add_flag(filament_cont, LV_OBJ_FLAG_HIDDEN);

  KUtils::style_dialog_box(filament_box);
  lv_obj_set_size(filament_box, LV_PCT(80), LV_PCT(74));
  lv_obj_align(filament_box, LV_ALIGN_CENTER, 0, 0);

  // header (text swapped per spool state in show_filament_dialog)
  filament_title_label = lv_label_create(filament_box);
  lv_label_set_text(filament_title_label, "Use the same filament?");
  KUtils::style_dialog_title(filament_title_label);

  // content block: a centered group of rows, centered in the box
  lv_obj_remove_style_all(filament_content_cont);
  lv_obj_set_width(filament_content_cont, LV_PCT(100));
  lv_obj_set_height(filament_content_cont, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(filament_content_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(filament_content_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(filament_content_cont, 7, 0);
  lv_obj_clear_flag(filament_content_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(filament_content_cont, LV_ALIGN_CENTER, 0, 2);

  // swatch + name, centered together as a group
  lv_obj_remove_style_all(filament_row_cont);
  lv_obj_set_width(filament_row_cont, LV_SIZE_CONTENT);
  lv_obj_set_height(filament_row_cont, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(filament_row_cont, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(filament_row_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(filament_row_cont, 8, 0);
  lv_obj_clear_flag(filament_row_cont, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_set_size(filament_swatch, 20, 20);
  lv_obj_set_style_border_width(filament_swatch, 1, 0);
  lv_obj_set_style_border_color(filament_swatch, lv_color_white(), 0);
  lv_obj_set_style_radius(filament_swatch, 4, 0);
  lv_obj_clear_flag(filament_swatch, LV_OBJ_FLAG_SCROLLABLE);

  lv_label_set_long_mode(filament_name_label, LV_LABEL_LONG_DOT);
  lv_obj_set_style_max_width(filament_name_label, 280, 0);
  lv_obj_set_style_text_font(filament_name_label, &lv_font_montserrat_16, 0);
  lv_label_set_text(filament_name_label, "");

  lv_obj_set_style_text_align(filament_detail_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(filament_detail_label, "");
  lv_obj_set_style_text_align(filament_enough_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(filament_enough_label, "");

  lv_obj_set_size(filament_yes_btn, 96, LV_SIZE_CONTENT);
  lv_obj_add_event_cb(filament_yes_btn, &PrintPanel::_handle_filament_btns, LV_EVENT_CLICKED, this);
  lv_obj_align(filament_yes_btn, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  label = lv_label_create(filament_yes_btn);
  lv_label_set_text(label, "Yes");
  lv_obj_center(label);

  lv_obj_set_size(filament_no_btn, 96, LV_SIZE_CONTENT);
  lv_obj_add_event_cb(filament_no_btn, &PrintPanel::_handle_filament_btns, LV_EVENT_CLICKED, this);
  lv_obj_align(filament_no_btn, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  label = lv_label_create(filament_no_btn);
  lv_label_set_text(label, "No");
  lv_obj_center(label);

  show_status_btn(false);
  file_panel.on_edit([](lv_event_t *e) { ((PrintPanel *)lv_event_get_user_data(e))->edit_file(); }, this);

  ws.register_notify_update(this);
}

PrintPanel::~PrintPanel() {
  if (files_cont != NULL) {
    lv_obj_del(files_cont);
    files_cont = NULL;
  }

}

void PrintPanel::populate_files(json &j) {
  sort_mode = SORTED_BY_MODIFIED;
  sort_reversed = true;
  show_dir(cur_dir);
}

void PrintPanel::consume(json &j) {
  if (j["method"] == "notify_filelist_changed") {
    if (refreshing_files) {
      refresh_pending = true;
    } else {
      subscribe();
    }
    return;
  }
  json &pstat_state = j["/params/0/print_stats/state"_json_pointer];
  if (pstat_state.is_null()) {
    return;
  }

  std::lock_guard<std::mutex> lock(lv_lock);
  if (pstat_state.template get<std::string>() != "printing"
    && pstat_state.template get<std::string>() != "paused") {
    show_status_btn(false);
  } else {
    show_status_btn(true);
  }
}

void PrintPanel::subscribe() {
  refreshing_files = true;
  refresh_pending = false;
  ws.send_jsonrpc("server.files.list", R"({"root":"gcodes"})"_json, [this](json &d) {
    std::lock_guard<std::mutex> lock(lv_lock);
    std::string cur_path = cur_dir->full_path;
    root.clear();
    cur_file = NULL;
    cur_dir = NULL;

    if (d.contains("result")) {
      for (auto f : d["result"]) {
        root.add_path(KUtils::split(f["path"], '/'), f["path"], f["modified"].template get<uint32_t>());
      }
    }
    Tree *dir = root.find_path(KUtils::split(cur_path, '/'));
    // need to simply this using the directory endpoint
    cur_dir = dir;
    this->populate_files(d);
    refreshing_files = false;
    if (refresh_pending) {
      refresh_pending = false;
      subscribe();
    }
    });
}

void PrintPanel::foreground() {
  json pstat_state = State::get_instance()
    ->get_data("/printer_state/print_stats/state"_json_pointer);
  spdlog::debug("print panel print stats {}",
    pstat_state.is_null() ? "nil" : pstat_state.template get<std::string>());

  const std::string st = pstat_state.is_string() ? pstat_state.template get<std::string>() : "";
  show_status_btn(st == "printing" || st == "paused");

  lv_obj_move_foreground(files_cont);
#ifdef SIMULATOR
  if (root.children.empty()) {
    const char *mock[] = {"Calibration_cube.gcode", "Benchy_v2.gcode", "Toolhead_cover.gcode",
                          "Voron_cube_PETG.gcode", getenv("GUPPY_SIM_LONG") ? "Soporte_telefono_plegable_PETG_0.2mm_v3.gcode" : "Phone_stand_v3.gcode"};
    uint32_t t = 1766000000;
    for (const char *m : mock) { root.add_path({m}, m, t); t -= 86400; }
    cur_dir = &root;
    for (auto &kv : root.children) {
      json md = {{"result", {{"size", 218000000}, {"modified", kv.second.date_modified},
                             {"estimated_time", 5400}, {"filament_weight_total", 24}}}};
      kv.second.set_metadata(md);
    }
  }
#endif
  show_dir(cur_dir);
#ifndef SIMULATOR
  subscribe();
#endif
}

void PrintPanel::handle_callback(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);

  if (code == LV_EVENT_VALUE_CHANGED) {
    uint16_t row;
    uint16_t col;

    lv_table_get_selected_cell(file_table, &row, &col);
    uint16_t row_count = lv_table_get_row_cnt(file_table);
    if (row == LV_TABLE_CELL_NONE || col == LV_TABLE_CELL_NONE || row >= row_count) {
      return;
    }

    if (row >= rows.size()) return;
    const std::string filename = rows[row].name;   // copia: show_dir rehace rows
    if (!rows[row].file) {
      if (filename == "..") {
        if (cur_dir->parent != cur_dir) {
          cur_dir = cur_dir->parent;
          show_dir(cur_dir);
        }
      } else {
        Tree *dir = cur_dir->get_child(filename);
        if (dir != NULL) {
          cur_dir = dir;
          show_dir(cur_dir);
        }
      }
    } else {
      Tree *next = cur_dir->get_child(filename);
      if (next != nullptr && (cur_file == nullptr || cur_file->full_path != next->full_path)) {
        cur_file = next;
        show_file_detail(cur_file);
      }
    }
  }
}

void PrintPanel::show_dir(Tree *dir) {
  uint32_t index = 0;
  rows.clear();
  auto add_row = [&](const std::string &name, bool file) {
    rows.push_back({name, file});
    // sin ".gcode", que se repetia en todas; el nombre entero sale en la ficha
    std::string shown = name;
    if (file && shown.size() > 6 && shown.compare(shown.size() - 6, 6, ".gcode") == 0) shown.erase(shown.size() - 6);
    lv_table_set_cell_value_fmt(file_table, index, 0, "%s  %s", file ? LV_SYMBOL_FILE : LV_SYMBOL_DIRECTORY, shown.c_str());
    lv_table_add_cell_ctrl(file_table, index, 0, LV_TABLE_CELL_CTRL_TEXT_CROP);   // una linea por archivo
    index++;
  };
  if (dir != &root) add_row("..", false);

  std::vector<Tree> sorted_files;
  if (sort_mode == SORTED_BY_MODIFIED) {
    KUtils::sort_map_values<std::string, Tree>(dir->children, sorted_files, [this](Tree &x, Tree &y) {
      if (x.is_leaf() && !y.is_leaf()) {
        return false;
      } else if (!x.is_leaf() && y.is_leaf()) {
        return true;
      }

      return sort_reversed ? x.date_modified > y.date_modified : y.date_modified > x.date_modified;
      });
  } else {
    KUtils::sort_map_values<std::string, Tree>(dir->children, sorted_files, [this](Tree &x, Tree &y) {
      if (x.is_leaf() && !y.is_leaf()) {
        return false;
      } else if (!x.is_leaf() && y.is_leaf()) {
        return true;
      }

      return sort_reversed ? x.name > y.name : y.name > x.name;
      });
  }
  for (const auto &c : sorted_files) {
    add_row(c.name, c.is_leaf());
  }

  if (index == 0) {   // LVGL se cae con una tabla de 0 filas; esta no esta en rows: no hace nada al tocarla
    lv_table_set_cell_value(file_table, 0, 0, "No files yet");
    index = 1;
  }
  lv_table_set_row_cnt(file_table, index);
  lv_obj_scroll_to_y(file_table, 0, LV_ANIM_OFF);

  // XXX: maybe use the directory instead of file endpoint in moonraker
  for (auto &c : sorted_files) {
    if (c.is_leaf()) {
      const auto &selected = dir->children.find(c.name);
      if (selected != dir->children.cend()) {
        cur_file = &selected->second;
        show_file_detail(cur_file);
      }
      break;
    }
  }
  if (cur_file == NULL) file_panel.show_empty();
}

// ---- renombrar y borrar ----

void PrintPanel::edit_file() {
  if (cur_file == NULL || !cur_file->is_leaf()) return;
  auto playing = State::get_instance()->get_data("/printer_state/print_stats/filename"_json_pointer);
  if (KUtils::is_printing() && playing.is_string() && playing.template get<std::string>() == cur_file->full_path) {
    KUtils::notify_toast("This file is being printed.", 2500);
    return;
  }
  // se guarda la ruta: la lista puede recargarse con la ventana abierta
  struct Ctx { PrintPanel *self; std::string path, name; };
  auto *ctx = new Ctx{this, cur_file->full_path, cur_file->name};
  static const char *btns[] = {"Rename", "Delete", "Cancel", ""};
  lv_obj_t *mbox = lv_msgbox_create(NULL, NULL, ctx->name.c_str(), btns, false);
  lv_obj_add_event_cb(mbox, [](lv_event_t *e) {
    lv_obj_t *obj = lv_obj_get_parent(lv_event_get_target(e));
    auto *c = (Ctx *)lv_event_get_user_data(e);
    const uint16_t b = lv_msgbox_get_active_btn(obj);
    PrintPanel *self = c->self;
    const std::string path = c->path, name = c->name;
    delete c;
    lv_msgbox_close(obj);
    if (b == 0) self->ask_rename(path);
    else if (b == 1) KUtils::confirm("Delete \"" + name + "\"?\nThis can't be undone.", [self, path]() { self->delete_file(path); });
  }, LV_EVENT_VALUE_CHANGED, ctx);
  KUtils::style_lock_mbox(mbox);
}

static size_t stem_end(const std::string &path) {   // donde empieza ".gcode"
  const size_t slash = path.rfind('/'), dot = path.rfind('.');
  const size_t start = slash == std::string::npos ? 0 : slash + 1;
  return dot == std::string::npos || dot <= start ? path.size() : dot;
}

void PrintPanel::ask_rename(const std::string &path) {
  if (rename_cont) return;
  struct Ctx { PrintPanel *self; std::string path; };
  auto *ctx = new Ctx{this, path};
  const size_t slash = path.rfind('/'), start = slash == std::string::npos ? 0 : slash + 1;

  rename_cont = lv_obj_create(lv_scr_act());
  lv_obj_set_size(rename_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_radius(rename_cont, 0, 0);
  lv_obj_set_style_border_width(rename_cont, 0, 0);
  lv_obj_set_style_pad_all(rename_cont, 8, 0);
  lv_obj_set_style_pad_row(rename_cont, 8, 0);
  lv_obj_clear_flag(rename_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(rename_cont, LV_FLEX_FLOW_COLUMN);
  pui_title(rename_cont, LV_SYMBOL_EDIT "  Rename");
  lv_obj_t *ta = lv_textarea_create(rename_cont);
  lv_textarea_set_one_line(ta, true);
  lv_textarea_set_max_length(ta, 120);
  lv_obj_set_width(ta, LV_PCT(100));
  lv_obj_set_style_text_font(ta, &lv_font_montserrat_16, 0);
  lv_textarea_set_text(ta, path.substr(start, stem_end(path) - start).c_str());
  pui_label(rename_cont, LV_SYMBOL_OK " saves, Back cancels", &lv_font_montserrat_12, TC_TEXT2);
  lv_obj_t *kb = lv_keyboard_create(rename_cont);
  lv_obj_set_width(kb, LV_PCT(100));
  lv_obj_set_flex_grow(kb, 1);
  lv_keyboard_set_textarea(kb, ta);
  pui_kb_back(kb);
  lv_obj_add_event_cb(rename_cont, [](lv_event_t *e) { delete (Ctx *)lv_event_get_user_data(e); }, LV_EVENT_DELETE, ctx);
  lv_obj_add_event_cb(kb, [](lv_event_t *e) {
    const lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_READY && code != LV_EVENT_CANCEL) return;
    auto *c = (Ctx *)lv_event_get_user_data(e);
    PrintPanel *self = c->self;
    if (self->rename_cont == NULL) return;
    const std::string path = c->path, stem = lv_textarea_get_text(lv_keyboard_get_textarea(lv_event_get_target(e)));
    lv_obj_del_async(self->rename_cont);
    self->rename_cont = NULL;
    if (code == LV_EVENT_READY) self->rename_file(path, stem);
  }, LV_EVENT_ALL, ctx);
}

void PrintPanel::rename_file(const std::string &path, const std::string &new_stem) {
  const size_t a = new_stem.find_first_not_of(' '), b = new_stem.find_last_not_of(' ');
  const std::string stem = a == std::string::npos ? "" : new_stem.substr(a, b - a + 1);
  if (stem.empty() || stem[0] == '.' || stem.find_first_of("/\\") != std::string::npos) {
    KUtils::notify_toast("That name isn't valid.", 2500);
    return;
  }
  const size_t slash = path.rfind('/');
  const std::string dir = slash == std::string::npos ? "" : path.substr(0, slash + 1);
  const std::string dest = dir + stem + path.substr(stem_end(path));
  if (dest == path) return;
  // Moonraker sobrescribe sin avisar: se le pregunta antes si ya existe
  ws.send_jsonrpc("server.files.list", R"({"root":"gcodes"})"_json, [this, path, dest](json &d) {
    bool taken = !d.contains("result") || !d["result"].is_array();
    if (!taken) for (auto &f : d["result"]) if (f.value("path", "") == dest) taken = true;
    if (taken) {
      std::lock_guard<std::mutex> lock(lv_lock);
      KUtils::notify_toast(d.contains("result") ? "There is already a file with that name." : "Couldn't rename the file.", 3000);
      return;
    }
    ws.send_jsonrpc("server.files.move", {{"source", "gcodes/" + path}, {"dest", "gcodes/" + dest}},
                    [this](json &j) { show_error(j, "Couldn't rename the file."); });
  });
}

void PrintPanel::delete_file(const std::string &path) {
  ws.send_jsonrpc("server.files.delete_file", {{"path", "gcodes/" + path}},
                  [this](json &j) { show_error(j, "Couldn't delete the file."); });
}

/* Si fue bien no hace falta nada: Moonraker avisa y la lista se recarga sola. */
void PrintPanel::show_error(json &j, const char *what) {
  if (!j.contains("error")) return;
  std::string msg = what;
  if (j["error"].contains("message") && j["error"]["message"].is_string())
    msg += "\n" + j["error"]["message"].template get<std::string>();
  std::lock_guard<std::mutex> lock(lv_lock);
  KUtils::notify_toast(msg, 4000);
}

void PrintPanel::show_file_detail(Tree *f) {
  if (!f->is_leaf()) return;
  lv_obj_invalidate(file_table);
  if (f->contains_metadata()) {
    file_panel.refresh_view(f->metadata, f->full_path);
  } else {
    spdlog::trace("getting metadata for {}", f->name);
    file_panel.show_loading(f->full_path);
    std::string path = f->full_path;
    ws.send_jsonrpc("server.files.metadata",
      json{{"filename", path}},
      [path, this](json &d) {
        std::lock_guard<std::mutex> lock(lv_lock);
        if (cur_file == nullptr || cur_file->full_path != path) return;
        if (d.contains("result")) {
          cur_file->set_metadata(d);
          file_panel.refresh_view(cur_file->metadata, cur_file->full_path);
        } else {
          // File not in Moonraker's metadata DB (normal for USB files).
          // metascan forces a parse + thumbnail extraction and returns
          // the same data shape as metadata — pipe it straight through.
          spdlog::info("metadata not cached for {}, requesting metascan", path);
          ws.send_jsonrpc("server.files.metascan",
            json{{"filename", path}},
            [path, this](json &d2) {
              std::lock_guard<std::mutex> lock(lv_lock);
              if (cur_file == nullptr || cur_file->full_path != path) return;
              if (d2.contains("result")) {
                cur_file->set_metadata(d2);
                file_panel.refresh_view(cur_file->metadata, cur_file->full_path);
              } else {
                spdlog::warn("metascan failed for {}", path);
                file_panel.show_no_metadata();
              }
            });
        }
      });
  }
}

void PrintPanel::handle_back_btn(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == back_btn.get_container()) {
    lv_obj_move_background(files_cont);
    print_status.background();
  }
}

void PrintPanel::handle_print_callback(lv_event_t *event) {
  lv_event_code_t code = lv_event_get_code(event);
  if (code == LV_EVENT_CLICKED && cur_file != NULL) {

    json pstat_state = State::get_instance()
      ->get_data("/printer_state/print_stats/state"_json_pointer);
    spdlog::debug("print panel print stats {}",
      pstat_state.is_null() ? "nil" : pstat_state.template get<std::string>());

    if (!pstat_state.is_null()
      && pstat_state.template get<std::string>() != "printing"
      && pstat_state.template get<std::string>() != "paused") {

      // ws.send_jsonrpc("printer.gcode.script",
      // 		    json::parse(R"({"script":"PRINT_PREPARE_CLEAR"})"));

      pending_print_path = cur_file->full_path;

      // filament required by this print, from the cached gcode metadata
      pending_needed_g = -1;
      pending_needed_mm = -1;
      if (cur_file->contains_metadata()) {
        auto w = cur_file->metadata["/result/filament_weight_total"_json_pointer];
        if (!w.is_null()) {
          pending_needed_g = w.template get<double>();
        }
        auto l = cur_file->metadata["/result/filament_total"_json_pointer];
        if (!l.is_null()) {
          pending_needed_mm = l.template get<double>();
        }
      }

      if (spoolman_enabled) {
        // ask whether to keep the currently selected spool before printing
        show_filament_dialog();
      } else {
        start_pending_print();
      }

    } else {
      KUtils::notify_toast("A print is already in progress.", 2500);
    }
  }
}

void PrintPanel::start_pending_print() {
  if (pending_print_path.empty()) {
    return;
  }
  spdlog::debug("printer ready to print. print file {}", pending_print_path);
  json fname_input = {{"filename", pending_print_path}};
  ws.send_jsonrpc("printer.print.start", fname_input);
  pending_print_path.clear();
  print_status.foreground();
}

void PrintPanel::show_filament_dialog() {
  json spool = sm.get_active_spool();

  if (spool.is_null()) {
    lv_label_set_text(filament_title_label, "No spool selected - print anyway?");
    lv_obj_add_flag(filament_swatch, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(filament_name_label, "");
    lv_label_set_text(filament_detail_label, "");
    lv_label_set_text(filament_enough_label, "");
  } else {
    lv_label_set_text(filament_title_label, "Use the same filament?");
    // name: "Vendor - Name"
    auto vendor_json = spool["/filament/vendor/name"_json_pointer];
    auto vendor = !vendor_json.is_null() ? vendor_json.template get<std::string>() : "";
    auto name_json = spool["/filament/name"_json_pointer];
    auto name = !name_json.is_null() ? name_json.template get<std::string>() : "";
    lv_label_set_text(filament_name_label, fmt::format("{} - {}", vendor, name).c_str());

    // color swatch from color_hex ("RRGGBB")
    auto color_json = spool["/filament/color_hex"_json_pointer];
    if (!color_json.is_null()) {
      uint32_t rgb = static_cast<uint32_t>(strtol(color_json.template get<std::string>().c_str(), NULL, 16));
      lv_obj_set_style_bg_color(filament_swatch, lv_color_hex(rgb), 0);
      lv_obj_clear_flag(filament_swatch, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(filament_swatch, LV_OBJ_FLAG_HIDDEN);
    }

    // material + remaining weight
    auto material_json = spool["/filament/material"_json_pointer];
    auto material = !material_json.is_null() ? material_json.template get<std::string>() : "?";
    auto remaining_json = spool["/remaining_weight"_json_pointer];
    if (!remaining_json.is_null()) {
      lv_label_set_text(filament_detail_label,
        fmt::format("{}, {:.0f} g left", material, remaining_json.template get<double>()).c_str());
    } else {
      lv_label_set_text(filament_detail_label, material.c_str());
    }

    // enough for this print? compare grams first, fall back to length
    lv_color_t ok_col = lv_palette_main(LV_PALETTE_GREEN);
    lv_color_t no_col = lv_palette_main(LV_PALETTE_RED);
    std::string verdict;
    bool known = false, enough = false;
    if (pending_needed_g > 0 && !remaining_json.is_null()) {
      known = true;
      enough = remaining_json.template get<double>() >= pending_needed_g;
      verdict = fmt::format("Print needs {:.0f} g  {}", pending_needed_g,
        enough ? LV_SYMBOL_OK " enough" : LV_SYMBOL_CLOSE " not enough");
    } else {
      auto rem_len_json = spool["/remaining_length"_json_pointer];
      if (pending_needed_mm > 0 && !rem_len_json.is_null()) {
        known = true;
        enough = rem_len_json.template get<double>() >= pending_needed_mm;
        verdict = fmt::format("Print needs {:.1f} m  {}", pending_needed_mm / 1000.0,
          enough ? LV_SYMBOL_OK " enough" : LV_SYMBOL_CLOSE " not enough");
      }
    }
    if (known) {
      lv_obj_set_style_text_color(filament_enough_label, enough ? ok_col : no_col, 0);
      lv_label_set_text(filament_enough_label, verdict.c_str());
    } else {
      lv_obj_set_style_text_color(filament_enough_label, lv_color_hex(TC_WHITE), 0);
      lv_label_set_text(filament_enough_label, "Filament usage unknown");
    }
  }

  lv_obj_clear_flag(filament_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(filament_cont);
}

void PrintPanel::handle_filament_btns(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  lv_obj_t *btn = lv_event_get_current_target(event);

  // dismiss the dialog regardless of choice
  lv_obj_move_background(filament_cont);
  lv_obj_add_flag(filament_cont, LV_OBJ_FLAG_HIDDEN);

  if (btn == filament_yes_btn) {
    start_pending_print();
  } else if (btn == filament_no_btn) {
    // open Spoolman; once a spool is chosen there, re-show this dialog with the
    // newly selected filament so the user confirms before the print starts.
    sm.request_select_for_print([this]() { this->show_filament_dialog(); });
    sm.foreground();
  }
}

/* Status solo existe mientras se imprime; si no, Print ocupa su sitio */
void PrintPanel::show_status_btn(bool on) {
  lv_obj_t *s = status_btn.get_container();
  if (on == !lv_obj_has_flag(s, LV_OBJ_FLAG_HIDDEN) && lv_obj_has_flag(s, LV_OBJ_FLAG_USER_3)) return;
  lv_obj_add_flag(s, LV_OBJ_FLAG_USER_3);   // ya colocado una vez
  if (on) lv_obj_clear_flag(s, LV_OBJ_FLAG_HIDDEN);
  else    lv_obj_add_flag(s, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_grid_cell(print_btn.get_container(), LV_GRID_ALIGN_STRETCH, 0, on ? 1 : 2, LV_GRID_ALIGN_STRETCH, 1, 1);
}

void PrintPanel::enable_spoolman() {
  spoolman_enabled = true;
}

void PrintPanel::handle_status_btn(lv_event_t *event) {
  lv_event_code_t code = lv_event_get_code(event);
  if (code == LV_EVENT_CLICKED && cur_file != NULL) {
    spdlog::trace("status button clicked");
    print_status.foreground();
  }
}

void PrintPanel::handle_btns(lv_event_t *event) {
  lv_event_code_t code = lv_event_get_code(event);
  if (code == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(event);
    if (btn == refresh_btn) {
      subscribe();

    } else if (btn == modified_sort_btn) {
      if (sort_mode == SORTED_BY_MODIFIED) sort_reversed = !sort_reversed;
      else { sort_mode = SORTED_BY_MODIFIED; sort_reversed = false; }
      show_dir(cur_dir);

    } else if (btn == az_sort_btn) {
      if (sort_mode == SORTED_BY_NAME) sort_reversed = !sort_reversed;
      else { sort_mode = SORTED_BY_NAME; sort_reversed = false; }
      show_dir(cur_dir);
    }
  }
}
