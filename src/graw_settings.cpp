// PC SETTINGS rows for the game's own menu pages (graw_settings.h).

#include "graw_settings.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <string_view>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/overlay/launcher_overlay.h>

REXCVAR_DEFINE_BOOL(graw_settings_overlay, false, "GRAW/Debug",
                    "Test only: PC settings opens the SDK's settings overlay instead of the game's own pages");

namespace graw {

namespace {

using ModelRow = rex::ui::SettingsModel::Row;

std::mutex g_mutex;
rex::ui::SettingsModel* g_model = nullptr;
std::function<void(std::function<void()>)> g_run_in_ui;

// Runs `task` on the UI thread and waits for it (two seconds at most: the game never hangs on it).
bool InUi(std::function<void()> task) {
  std::function<void(std::function<void()>)> run;
  {
    std::lock_guard lock(g_mutex);
    run = g_run_in_ui;
  }
  if (!run) return false;
  auto done = std::make_shared<std::promise<void>>();
  auto future = done->get_future();
  run([task = std::move(task), done]() {
    task();
    done->set_value();
  });
  if (future.wait_for(std::chrono::seconds(2)) != std::future_status::ready) {
    REXLOG_WARN("[graw] PC SETTINGS: the UI thread didn't answer in time");
    return false;
  }
  return true;
}

rex::ui::SettingsModel* Model() {
  std::lock_guard lock(g_mutex);
  return g_model;
}

struct Category {
  const char* title;
  const char* model_page;  // the settings model's page
};
constexpr Category kCategories[] = {
    {"Display", "Display"}, {"Graphics", "Graphics"}, {"Performance", "Performance"},
    {"Audio", "Audio"},     {"Controls", "Controller"},
};
constexpr int kControls = 4;

// A setting of the port's own: a cvar and the values its choices stand for (empty: a key binding, shown).
struct CvarRow {
  const char* cvar;
  const char* label;
  std::vector<std::pair<const char*, const char*>> choices;  // {shown, cvar value}
};

const std::vector<CvarRow>& ControlsCvarRows() {
  static const std::vector<CvarRow> rows = [] {
    const std::vector<std::pair<const char*, const char*>> off_on = {{"Off", "false"}, {"On", "true"}};
    const std::vector<std::pair<const char*, const char*>> buttons = {
        {"None", "none"}, {"A", "a"},   {"B", "b"},       {"X", "x"},         {"Y", "y"},     {"LB", "lb"},
        {"RB", "rb"},     {"LT", "lt"}, {"RT", "rt"},     {"LS", "ls"},       {"RS", "rs"},   {"Back", "back"},
        {"Start", "start"}, {"Up", "up"}, {"Down", "down"}, {"Left", "left"}, {"Right", "right"}};
    std::vector<CvarRow> r;
    r.push_back({"input_prompts", "Prompts",
                 {{"Automatic", "auto"}, {"Keyboard", "keyboard"}, {"Xbox", "xbox"}, {"PlayStation", "playstation"},
                  {"Nintendo", "nintendo"}, {"Steam", "steam"}}});
    r.push_back({"mnk_mode", "Keyboard and mouse", off_on});
    r.push_back({"mnk_mouse", "Mouse camera", off_on});
    r.push_back({"mnk_sensitivity", "Mouse sensitivity",
                 {{"0.25", "0.250000"}, {"0.5", "0.500000"}, {"0.75", "0.750000"}, {"1", "1.000000"},
                  {"1.25", "1.250000"}, {"1.5", "1.500000"}, {"2", "2.000000"}, {"3", "3.000000"}}});
    r.push_back({"mnk_invert_y", "Invert mouse", off_on});
    r.push_back({"hid_paddle_right1", "Paddle upper right", buttons});
    r.push_back({"hid_paddle_left1", "Paddle upper left", buttons});
    r.push_back({"hid_paddle_right2", "Paddle lower right", buttons});
    r.push_back({"hid_paddle_left2", "Paddle lower left", buttons});
    // The game's actions (Controller configuration A, docs/CONTROLS.md) and their keys.
    static constexpr std::pair<const char*, const char*> kKeys[] = {
        {"keybind_lstick_up", "Move forward"},       {"keybind_lstick_down", "Move back"},
        {"keybind_lstick_left", "Move left"},        {"keybind_lstick_right", "Move right"},
        {"keybind_lstick_press", "Stance"},          {"keybind_right_trigger", "Fire"},
        {"keybind_left_trigger", "Aim"},             {"keybind_a", "Reload / fire mode"},
        {"keybind_b", "Select weapon"},              {"keybind_y", "Action"},
        {"keybind_x", "Vision"},                     {"keybind_rstick_press", "Scope"},
        {"keybind_left_shoulder", "Engagement mode"}, {"keybind_right_shoulder", "Switch camera side"},
        {"keybind_dpad_up", "Give orders (up)"},     {"keybind_dpad_down", "Give orders (down)"},
        {"keybind_dpad_left", "Cycle speaker (left)"}, {"keybind_dpad_right", "Cycle speaker (right)"},
        {"keybind_back", "Tactical map"},            {"keybind_start", "Pause menu"}};
    for (const auto& [cvar, label] : kKeys) r.push_back({cvar, label, {}});
    return r;
  }();
  return rows;
}

std::string CvarHelp(std::string_view cvar) {
  if (cvar == "input_prompts") return "The button pictures in the game's prompts.";
  if (cvar == "mnk_mode") return "Play with the keyboard and mouse.";
  if (cvar == "mnk_mouse") return "The mouse moves the camera (the right stick).";
  if (cvar == "mnk_sensitivity") return "How far the camera turns for a mouse move.";
  if (cvar == "mnk_invert_y") return "Mouse up looks down.";
  if (cvar.starts_with("hid_paddle")) return "The button a controller paddle presses.";
  return "The keys for this action (Controller configuration A).";
}

bool SameValue(std::string a, std::string b) {
  auto norm = [](std::string& s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (s == "1" || s == "true") s = "true";
    if (s == "0" || s == "false") s = "false";
  };
  norm(a);
  norm(b);
  if (a == b) return true;
  // Numbers as numbers ("1" vs "1.000000").
  char* end_a = nullptr;
  char* end_b = nullptr;
  const double da = std::strtod(a.c_str(), &end_a), db = std::strtod(b.c_str(), &end_b);
  return end_a && !*end_a && end_b && !*end_b && !a.empty() && !b.empty() && da == db;
}

// The model's rows of one page (on the UI thread).
std::vector<ModelRow> ModelRows(const char* page) {
  std::vector<ModelRow> rows;
  rex::ui::SettingsModel* model = Model();
  if (!model) return rows;
  auto all = std::make_shared<std::vector<ModelRow>>();
  if (!InUi([model, all]() { *all = model->Rows(); })) return rows;
  for (auto& r : *all) {
    if (r.page == page) rows.push_back(std::move(r));
  }
  return rows;
}

int CvarIndex(const CvarRow& c) {
  const std::string value = rex::cvar::GetFlagByName(c.cvar);
  for (size_t i = 0; i < c.choices.size(); ++i) {
    if (SameValue(value, c.choices[i].second)) return int(i);
  }
  return 0;
}

std::string KeysText(std::string keys) {
  if (keys.empty()) return "None";
  for (size_t p = keys.find(','); p != std::string::npos; p = keys.find(',')) keys.replace(p, 1, " or ");
  return keys;
}

// Saves the settings file (the model writes every setting it knows, the port's cvars among them).
void Save() {
  rex::ui::SettingsModel* model = Model();
  if (!model) return;
  InUi([model]() {
    const auto snapshot = model->TakeSnapshot();
    model->ApplyChoices(snapshot);
  });
}

}  // namespace

void SetSettingsModel(rex::ui::SettingsModel* model, std::function<void(std::function<void()>)> run_in_ui) {
  std::lock_guard lock(g_mutex);
  g_model = model;
  g_run_in_ui = std::move(run_in_ui);
}

const std::vector<std::string>& SettingCategories() {
  static const std::vector<std::string> titles = [] {
    std::vector<std::string> t;
    for (const auto& c : kCategories) t.push_back(c.title);
    return t;
  }();
  return titles;
}

std::vector<SettingRow> SettingRows(int category) {
  std::vector<SettingRow> rows;
  if (category < 0 || category >= int(std::size(kCategories))) return rows;
  for (const ModelRow& m : ModelRows(kCategories[category].model_page)) {
    SettingRow r;
    r.label = m.label;
    r.help = m.help;
    if (m.key == "resolution") r.label = "Internal resolution";
    r.value = m.index >= 0 && m.index < int(m.choices.size()) ? m.choices[m.index] : std::string();
    if (m.restart) r.value += " (next start)";
    rows.push_back(std::move(r));
  }
  if (category == kControls) {
    for (const CvarRow& c : ControlsCvarRows()) {
      SettingRow r;
      r.label = c.label;
      r.help = CvarHelp(c.cvar);
      if (c.choices.empty()) {
        r.value = KeysText(rex::cvar::GetFlagByName(c.cvar));
        r.locked = true;
      } else {
        r.value = c.choices[CvarIndex(c)].first;
      }
      rows.push_back(std::move(r));
    }
  }
  return rows;
}

bool StepSetting(int category, int row, int delta) {
  if (category < 0 || category >= int(std::size(kCategories)) || row < 0) return false;
  const std::vector<ModelRow> model_rows = ModelRows(kCategories[category].model_page);
  if (row < int(model_rows.size())) {
    const ModelRow& m = model_rows[row];
    const int n = int(m.choices.size());
    if (n < 2) return false;
    const int index = ((m.index + delta) % n + n) % n;
    rex::ui::SettingsModel* model = Model();
    if (!model) return false;
    const std::string key = m.key;
    bool ok = false;
    InUi([model, key, index, &ok]() {
      const auto applied = model->TakeSnapshot();
      ok = model->Choose(key, index);
      if (ok) model->ApplyChoices(applied);
    });
    REXLOG_INFO("[graw] PC SETTINGS: {} -> {} ({})", key, index < n ? m.choices[index] : "?", ok ? "applied" : "not applied");
    return ok;
  }
  if (category != kControls) return false;
  const int c_index = row - int(model_rows.size());
  const auto& cvars = ControlsCvarRows();
  if (c_index >= int(cvars.size())) return false;
  const CvarRow& c = cvars[c_index];
  if (c.choices.empty()) return false;  // a key binding: shown only
  const int n = int(c.choices.size());
  const int index = ((CvarIndex(c) + delta) % n + n) % n;
  rex::cvar::SetFlagByName(c.cvar, c.choices[index].second);
  Save();
  REXLOG_INFO("[graw] PC SETTINGS: {} -> {}", c.cvar, c.choices[index].second);
  return true;
}

bool SettingsOverlayForTests() { return REXCVAR_GET(graw_settings_overlay); }

std::string SettingText(const SettingRow& row) {
  if (row.value.empty()) return row.label;
  return row.label + ": " + row.value;
}

}  // namespace graw
