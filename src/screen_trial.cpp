#include "screen_trial.h"
#include "config.h"
#include "portrait_ui.h"
#include "theme_colors.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <cstdlib>
#include <experimental/filesystem>
#include <string>

namespace fs = std::experimental::filesystem;

namespace {

lv_obj_t *chip = NULL;
lv_obj_t *overlay = NULL;

json trial() {
#ifdef SIMULATOR
  if (const char *s = getenv("GUPPY_SIM_TRIAL"))
    return {{"name", s}, {"removable", std::string(s) == "KlipperScreen"}};
#endif
  return Config::get_instance()->get_json("/screen_trial");
}

std::string other() {
  auto t = trial();
  return t.is_object() && t.contains("name") && t["name"].is_string() ? t["name"].get<std::string>() : "";
}

void close_box() {
  if (overlay) lv_obj_del_async(overlay);
  overlay = NULL;
}

/* screens.sh lo deja el instalador. Va fuera del servicio de GuppyV
 * (systemd-run): al volver a la otra pantalla, GuppyV se para. */
bool run(const std::string &action) {
#ifdef SIMULATOR
  spdlog::info("screens.sh {}", action);
  return true;
#else
  std::error_code ec;
  const auto script = fs::canonical("/proc/self/exe", ec).parent_path() / "screens.sh";
  if (ec || !fs::exists(script, ec)) return false;
  const std::string cmd = fmt::format("systemd-run --collect --quiet '{}' {} >/dev/null 2>&1", script.string(), action);
  return std::system(cmd.c_str()) == 0;
#endif
}

void finish() {
  Config *conf = Config::get_instance();
  conf->set<json>("/screen_trial", json());
  conf->save();
  close_box();
  if (chip) lv_obj_del_async(chip);
  chip = NULL;
}

void failed() { KUtils::notify_toast("It didn't work. Run the installer again by SSH.", 3500); }

void add_btn(lv_obj_t *box, const std::string &txt, bool primary, lv_event_cb_t cb) {
  lv_obj_t *b = lv_btn_create(box);
  lv_obj_set_size(b, LV_PCT(100), 46);
  lv_obj_set_style_radius(b, 12, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_hor(b, 4, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(primary ? TC_BTN_PRIMARY : TC_BTN_NEUTRAL), 0);
  lv_obj_t *l = pui_label(b, txt.c_str(), &lv_font_montserrat_14, TC_TITLE);
  if (primary) lv_obj_set_style_text_color(l, lv_color_white(), 0);
  lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
}

void keep() {
  finish();
  KUtils::notify_toast("GuppyV is now your screen", 2000);
}

void remove_other() {
  const std::string n = other();
  if (!run("remove")) return failed();
  finish();
  KUtils::notify_toast("Deleting " + n + "...", 2500);
}

/* Al quedarse con GuppyV se pregunta que hacer con la otra: despues ya no hay
 * otro sitio donde borrarla. */
void ask_delete_other() {
  static const char *btns[] = {"Delete", "Keep it off", ""};
  const std::string msg = "Delete " + other() + " too?\nIt can't be undone. If you keep it, it stays switched off.";
  lv_obj_t *mbox = lv_msgbox_create(NULL, NULL, msg.c_str(), btns, false);
  lv_obj_add_event_cb(mbox, [](lv_event_t *e) {
    lv_obj_t *obj = lv_obj_get_parent(lv_event_get_target(e));
    const bool del = lv_msgbox_get_active_btn(obj) == 0;
    lv_msgbox_close(obj);
    if (del) remove_other();
    else keep();
  }, LV_EVENT_VALUE_CHANGED, NULL);
  KUtils::style_lock_mbox(mbox);
}

void show_box() {
  if (overlay) return;
  const std::string name = other();
  const auto t = trial();
  const bool removable = t.is_object() && t.value("removable", false);

  overlay = lv_obj_create(lv_layer_top());
  KUtils::style_dialog_overlay(overlay);
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_t *box = lv_obj_create(overlay);
  KUtils::style_dialog_box(box);
  lv_obj_set_size(box, LV_PCT(92), LV_SIZE_CONTENT);
  lv_obj_set_style_max_width(box, 360, 0);
  lv_obj_set_style_radius(box, 16, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, 8, 0);
  lv_obj_center(box);
  pui_title(box, "Keep GuppyV?");
  lv_obj_t *l = pui_label(box, (name + " is switched off, but still installed.").c_str(), &lv_font_montserrat_14, TC_TEXT2);
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);

  add_btn(box, "Keep GuppyV", true, [](lv_event_t *) {
    const auto t = trial();
    if (!t.is_object() || !t.value("removable", false)) return keep();
    close_box();
    ask_delete_other();
  });
  if (removable) {
    add_btn(box, "Delete " + name, false, [](lv_event_t *) {
      close_box();
      KUtils::confirm("Delete " + other() + " from this printer? This can't be undone.", remove_other);
    });
  }
  add_btn(box, "Go back to " + name, false, [](lv_event_t *) {
    close_box();
    KUtils::confirm_if_printing("There is a print running. Change the screen anyway?", []() {
      KUtils::notify_toast("Going back to " + other() + "...", 5000);
      if (!run("back")) failed();
    });
  });
  add_btn(box, "Decide later", false, [](lv_event_t *) { close_box(); });
}

}  // namespace

bool ScreenTrial::pending() { return !other().empty(); }

void ScreenTrial::create_chip(lv_obj_t *parent) {
  if (!pending()) return;
  chip = lv_btn_create(parent);
  lv_obj_set_size(chip, LV_SIZE_CONTENT, 22);
  lv_obj_set_ext_click_area(chip, 10);
  lv_obj_set_style_radius(chip, 11, 0);
  lv_obj_set_style_pad_hor(chip, 10, 0);
  lv_obj_set_style_pad_ver(chip, 0, 0);
  lv_obj_set_style_shadow_width(chip, 0, 0);
  lv_obj_set_style_bg_color(chip, lv_color_hex(TC_ACCENT), 0);
  lv_obj_set_style_bg_opa(chip, LV_OPA_40, 0);
  lv_obj_center(pui_label(chip, "Keep GuppyV?", &lv_font_montserrat_12, TC_TITLE));
  lv_obj_add_event_cb(chip, [](lv_event_t *) { show_box(); }, LV_EVENT_CLICKED, NULL);
}
