#include "file_panel.h"
#include "theme_colors.h"
#include "config.h"
#include "state.h"
#include "utils.h"
#include "portrait_ui.h"
#include "spdlog/spdlog.h"

#include <ctime>
#include <iomanip>
#include <sstream>
#include <vector>
#include <experimental/filesystem>

namespace fs = std::experimental::filesystem;

FilePanel::FilePanel(lv_obj_t *parent)
  : file_cont(lv_obj_create(parent))
  , thumbnail_container(lv_obj_create(file_cont))
  , thumbnail(lv_img_create(thumbnail_container))
  , fname_label(lv_label_create(file_cont))
  , detail_label(lv_label_create(file_cont))
{
  // Setup main container
  lv_obj_set_size(file_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(file_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(file_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(file_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_all(file_cont, 0, 0);
  lv_obj_set_style_pad_row(file_cont, 0, 0);

  // Setup thumbnail container inside main container
  lv_obj_set_width(thumbnail_container, LV_PCT(100));
  lv_obj_clear_flag(thumbnail_container, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(thumbnail_container, 0, 0);
  lv_obj_set_flex_grow(thumbnail_container, 1);
  // Prevent the container's own background/border from showing through when there is no thumbnail
  lv_obj_set_style_bg_opa(thumbnail_container, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_opa(thumbnail_container, LV_OPA_TRANSP, 0);

  // Now set thumbnail parent to container and setup
  lv_obj_clear_flag(thumbnail, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(thumbnail, 0, 0);
  // Start invisible; revealed by refresh_view once positioned correctly
  lv_obj_set_style_opa(thumbnail, LV_OPA_TRANSP, 0);

  // Setup filename label
  lv_label_set_long_mode(fname_label, LV_LABEL_LONG_SCROLL);
  lv_obj_set_width(fname_label, LV_PCT(100));
  lv_obj_set_style_pad_all(fname_label, 0, 0);
  lv_obj_set_style_text_font(fname_label, &lv_font_montserrat_12, 0);

  // Setup detail label
  lv_obj_set_width(detail_label, LV_PCT(100));
  lv_obj_set_style_pad_all(detail_label, 0, 0);
  lv_obj_set_style_text_font(detail_label, &lv_font_montserrat_12, 0);

  if (ui::modern()) {
    /* Vertical: tarjeta con la miniatura a la izquierda y nombre + datos a la derecha. */
    lv_obj_set_style_bg_color(file_cont, lv_color_hex(TC_CARD), 0);
    lv_obj_set_style_bg_opa(file_cont, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(file_cont, 16, 0);
    lv_obj_set_style_border_width(file_cont, 1, 0);
    lv_obj_set_style_border_color(file_cont, lv_color_hex(TC_BORDER), 0);
    lv_obj_set_style_pad_all(file_cont, 8, 0);
    lv_obj_set_style_pad_column(file_cont, 10, 0);
    lv_obj_set_flex_flow(file_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(file_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_set_size(thumbnail_container, 72, 72);
    lv_obj_set_flex_grow(thumbnail_container, 0);
    lv_obj_set_style_bg_opa(thumbnail_container, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(thumbnail_container, lv_color_hex(TC_LINE), 0);
    lv_obj_set_style_radius(thumbnail_container, 12, 0);

    lv_obj_t *col = lv_obj_create(file_cont);
    lv_obj_remove_style_all(col);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(col, 4, 0);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_parent(fname_label, col);
    lv_obj_set_parent(detail_label, col);
    lv_label_set_long_mode(fname_label, LV_LABEL_LONG_SCROLL_CIRCULAR);   // si no cabe, va girando
    lv_obj_set_style_text_font(fname_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(fname_label, lv_color_hex(TC_TITLE), 0);
    lv_obj_set_style_text_font(detail_label, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(detail_label, lv_color_hex(TC_TEXT2), 0);

    no_thumb = pui_label(thumbnail_container, LV_SYMBOL_IMAGE, &lv_font_montserrat_24, TC_MUTED);
    lv_obj_center(no_thumb);

    if (ui::roomy()) {
      lv_obj_set_size(thumbnail_container, 140, 140);
      lv_obj_set_style_text_font(detail_label, &lv_font_montserrat_14, 0);
    }

    if (ui::landscape()) {
      lv_obj_set_flex_flow(file_cont, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_flex_align(file_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_row(file_cont, 6, 0);
      lv_obj_set_width(thumbnail_container, LV_PCT(100));
      lv_obj_set_flex_grow(thumbnail_container, 1);
      lv_obj_set_flex_grow(col, 0);
      lv_obj_set_width(col, LV_PCT(100));
      lv_obj_set_style_text_font(no_thumb, &lv_font_montserrat_36, 0);
      lv_obj_set_style_text_font(fname_label, &lv_font_montserrat_16, 0);

      stats = lv_obj_create(col);
      lv_obj_remove_style_all(stats);
      lv_obj_set_size(stats, LV_PCT(100), LV_SIZE_CONTENT);
      static lv_coord_t sc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
      static lv_coord_t sr[] = {LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
      lv_obj_set_grid_dsc_array(stats, sc, sr);
      lv_obj_set_style_pad_row(stats, 4, 0);
      lv_obj_set_style_pad_column(stats, 8, 0);
      const char *names[] = {"Time", "Weight", "Size", "Modified"};
      for (int i = 0; i < 4; i++) {
        lv_obj_t *cell = lv_obj_create(stats);
        lv_obj_remove_style_all(cell);
        lv_obj_set_height(cell, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_grid_cell(cell, LV_GRID_ALIGN_STRETCH, i % 2, 1, LV_GRID_ALIGN_START, i / 2, 1);
        pui_label(cell, names[i], &lv_font_montserrat_10, TC_TEXT2);
        stat_val[i] = pui_label(cell, "-", &lv_font_montserrat_14, TC_TITLE);
      }
      lv_obj_add_flag(stats, LV_OBJ_FLAG_HIDDEN);
    }
  }
}

void FilePanel::set_detail(const char *txt) {
  lv_label_set_text(detail_label, txt);
  lv_obj_clear_flag(detail_label, LV_OBJ_FLAG_HIDDEN);
  if (stats) lv_obj_add_flag(stats, LV_OBJ_FLAG_HIDDEN);
}

FilePanel::~FilePanel() {
  if (file_cont != NULL) {
    lv_obj_del(file_cont);
    file_cont = NULL;
  }
}

void FilePanel::refresh_view(json &j, const std::string &gcode_path) {
  auto v = j["/result/modified"_json_pointer];
  std::stringstream time_stream;
  if (!v.is_null()) {
    std::time_t timestamp = v.template get<std::time_t>();
    std::tm lt = *std::localtime(&timestamp);
    time_stream << std::put_time(&lt, "%Y-%m-%d %H:%M");
  } else {
    time_stream << "(unknown)";
  }

  v = j["/result/estimated_time"_json_pointer];
  int eta = v.is_null() ? -1 : v.template get<int>();
  v = j["/result/filament_weight_total"_json_pointer];
  int fweight = v.is_null() ? -1 : v.template get<int>();

  v = j["/result/size"_json_pointer];
  const size_t size = v.is_number() ? v.template get<size_t>() : 0;

  auto filename = fs::path(gcode_path).filename();
  // Only set when text changes to avoid restarting the scroll animation mid-scroll
  if (filename.string() != lv_label_get_text(fname_label)) {
    lv_label_set_text(fname_label, filename.string().c_str());
  }

  std::string detail = ui::modern()
    ? fmt::format("Weight: {} g\nTime: {}\nSize: {} MB\n{}",
        fweight > 0 ? std::to_string(fweight) : "-",
        eta > 0 ? KUtils::eta_string(eta) : "-",
        KUtils::bytes_to_mb(size),
        time_stream.str())
    : fmt::format("Filament Weight: {} g\nPrint Time: {}\nSize: {} MB\nModified: {}",
        fweight > 0 ? std::to_string(fweight) : "(unknown)",
        eta > 0 ? KUtils::eta_string(eta) : "(unknown)",
        KUtils::bytes_to_mb(size),
        time_stream.str());

  auto thumb_result = KUtils::get_thumbnail(gcode_path, j);
  std::string fullpath = thumb_result.first;
  size_t raw_thumb_w = thumb_result.second.first;
  size_t raw_thumb_h = thumb_result.second.second;

  set_detail(detail.c_str());
  if (stats) {
    std::string when = "-";
    if (j["/result/modified"_json_pointer].is_number()) {
      const std::time_t ts = j["/result/modified"_json_pointer].template get<std::time_t>();
      char buf[32];
      std::strftime(buf, sizeof buf, "%d %b %H:%M", std::localtime(&ts));
      when = buf;
    }
    const std::string vals[] = {eta > 0 ? KUtils::eta_string(eta) : "-",
      fweight > 0 ? fmt::format("{} g", fweight) : "-",
      fmt::format("{} MB", KUtils::bytes_to_mb(size)), when};
    for (int i = 0; i < 4; i++) lv_label_set_text(stat_val[i], vals[i].c_str());
    lv_obj_add_flag(detail_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(stats, LV_OBJ_FLAG_HIDDEN);
  }
#ifdef SIMULATOR
  if (const char *t = getenv("GUPPY_SIM_THUMB")) { fullpath = t; raw_thumb_w = raw_thumb_h = 300; }
#endif
  if (no_thumb) {
    if (fullpath.empty()) lv_obj_clear_flag(no_thumb, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(no_thumb, LV_OBJ_FLAG_HIDDEN);
  }

  if (!fullpath.empty()) {
    lv_obj_set_style_opa(thumbnail, LV_OPA_TRANSP, 0);
    lv_img_set_src(thumbnail, ("A:" + fullpath).c_str());
    lv_refr_now(NULL);

    lv_coord_t cont_w = lv_obj_get_width(thumbnail_container);
    lv_coord_t cont_h = lv_obj_get_height(thumbnail_container);

    float scale_w = raw_thumb_w ? (float)cont_w / raw_thumb_w : 1.0f;
    float scale_h = raw_thumb_h ? (float)cont_h / raw_thumb_h : 1.0f;
    float scale = std::min(scale_w, scale_h);
    lv_img_set_zoom(thumbnail, (uint16_t)(scale * (ui::modern() ? 256 : 320)));
    lv_obj_align_to(thumbnail, thumbnail_container, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_opa(thumbnail, LV_OPA_COVER, 0);
  } else {
    lv_obj_set_style_opa(thumbnail, LV_OPA_TRANSP, 0);
  }
}

void FilePanel::on_edit(lv_event_cb_t cb, void *user_data) {
  edit_btn = lv_btn_create(file_cont);
  lv_obj_add_flag(edit_btn, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(edit_btn, 40, 40);
  lv_obj_set_style_radius(edit_btn, 12, 0);
  lv_obj_set_style_shadow_width(edit_btn, 0, 0);
  lv_obj_set_style_bg_color(edit_btn, lv_color_hex(TC_BTN_NEUTRAL), 0);
  lv_obj_align(edit_btn, ui::landscape() ? LV_ALIGN_TOP_RIGHT : LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  lv_obj_center(pui_label(edit_btn, LV_SYMBOL_EDIT, &lv_font_montserrat_16, TC_TITLE));
  lv_obj_add_event_cb(edit_btn, cb, LV_EVENT_CLICKED, user_data);
}

void FilePanel::show_empty() {
  lv_label_set_text(fname_label, "");
  show_no_metadata();
  set_detail("No files here");
}

void FilePanel::foreground() {
  lv_obj_move_foreground(file_cont);
}

void FilePanel::show_loading(const std::string &gcode_path) {
  auto filename = fs::path(gcode_path).filename();
  if (filename.string() != lv_label_get_text(fname_label)) {
    lv_label_set_text(fname_label, filename.string().c_str());
  }
  set_detail("Loading...");
  // Keep the previous thumbnail visible while metadata loads — refresh_view will
  // replace it once the RPC completes, avoiding a blank flash between files.
}

void FilePanel::show_no_metadata() {
  // fname_label already set by show_loading — only update the detail.
  // Hide the thumbnail so we don't show a stale image from a previous file.
  lv_obj_set_style_opa(thumbnail, LV_OPA_TRANSP, 0);
  if (no_thumb) lv_obj_clear_flag(no_thumb, LV_OBJ_FLAG_HIDDEN);
  set_detail("No metadata available");
}


lv_obj_t *FilePanel::get_container() {
  return file_cont;
}

const char *FilePanel::get_thumbnail_path() {
  return (const char *)lv_img_get_src(thumbnail);
}
