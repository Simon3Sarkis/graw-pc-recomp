// PC SETTINGS rows for the game's own menu pages (graw_settings.h).

#include "graw_settings.h"

#include <algorithm>
#include <atomic>
#include <sstream>
#include <cctype>
#include <cstdlib>
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>

#include <rex/cvar.h>
#include <rex/input/active_device.h>
#include <rex/logging.h>
#include <rex/ui/overlay/launcher_overlay.h>
#include <rex/ui/overlay/pause_menu.h>
#include <toml++/toml.hpp>

namespace graw {

namespace {

using ModelRow = rex::ui::SettingsModel::Row;

std::mutex g_mutex;
rex::ui::SettingsModel* g_model = nullptr;
std::function<void(std::function<void()>)> g_run_in_ui;

// While the pages are open: changes held until Apply. The model holds its own (HoldChanges); the port's cvar
// rows are held here, cvar -> value. g_applied: the model's choices as last applied (for "changed").
std::mutex g_held_mutex;
bool g_held = false;
std::string g_capture_cvar;  // the key row waiting for its key ("" none); under g_held_mutex
std::atomic<uint32_t> g_generation{0};
std::map<std::string, std::string> g_pending_cvars;
std::vector<std::pair<std::string, int>> g_applied;
std::filesystem::path g_defaults_path;

// A cvar's shipped default: its value in the shipped settings file, else the built-in one.
std::string ShippedDefault(const char* cvar) {
  if (!g_defaults_path.empty()) {
    try {
      const toml::table t = toml::parse_file(g_defaults_path.string());
      if (const toml::node* n = t.get(cvar)) {
        if (auto b = n->value<bool>()) return *b ? "true" : "false";
        if (auto i = n->as_integer()) return std::to_string(i->get());
        if (auto d = n->value<double>()) return std::to_string(*d);
        if (auto str = n->value<std::string>()) return *str;
      }
    } catch (const std::exception&) {
    }
  }
  const auto* info = rex::cvar::GetFlagInfo(cvar);
  return info ? info->default_value : std::string();
}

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
constexpr int kDisplay = 0, kControls = 4;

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
    r.push_back({"graw_mouse_aim_ratio", "Sensitivity while aiming",
                 {{"25%", "0.250000"}, {"50%", "0.500000"}, {"75%", "0.750000"}, {"100%", "1.000000"},
                  {"125%", "1.250000"}, {"150%", "1.500000"}}});
    r.push_back({"mnk_invert_y", "Invert mouse", off_on});
    r.push_back({"graw_mouse_aim", "Direct mouse aim", off_on});
    r.push_back({"graw_mouse_aim_assist", "Aim assist for the mouse", off_on});
    r.push_back({"menu_cursor", "Game cursor", off_on});
    r.push_back({"menu_cursor_scale", "Cursor size",
                 {{"75%", "0.750000"}, {"100%", "1.000000"}, {"125%", "1.250000"}, {"150%", "1.500000"},
                  {"200%", "2.000000"}}});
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
  if (cvar == "mnk_mouse") return "The mouse moves the camera.";
  if (cvar == "graw_mouse_aim") return "On: every mouse move turns the camera by the same angle. Off: the mouse plays as the right stick.";
  if (cvar == "graw_mouse_aim_ratio") return "The mouse sensitivity while aiming or zoomed in. 100%: the same as when not aiming.";
  if (cvar == "graw_mouse_aim_assist") return "Campaign: the game's pull towards targets also works with the mouse.";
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

std::string CvarValue(const char* cvar) {
  {
    std::lock_guard lock(g_held_mutex);
    if (auto it = g_pending_cvars.find(cvar); it != g_pending_cvars.end()) return it->second;
  }
  return rex::cvar::GetFlagByName(cvar);
}

bool CvarPending(const char* cvar) {
  std::lock_guard lock(g_held_mutex);
  return g_pending_cvars.count(cvar) != 0;
}

int CvarIndex(const CvarRow& c) {
  const std::string value = CvarValue(c.cvar);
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
  InUi([model]() { model->SaveAll(); });
}

int AppliedIndex(const std::string& key) {
  std::lock_guard lock(g_held_mutex);
  for (const auto& [k, index] : g_applied) {
    if (k == key) return index;
  }
  return -1;
}

}  // namespace

void SetSettingsModel(rex::ui::SettingsModel* model, std::function<void(std::function<void()>)> run_in_ui) {
  std::lock_guard lock(g_mutex);
  g_model = model;
  g_run_in_ui = std::move(run_in_ui);
}

void SetSettingsDefaults(const std::filesystem::path& path) {
  std::lock_guard lock(g_held_mutex);
  g_defaults_path = path;
}

// The port's own rows of a page, after the settings model's.
const std::vector<CvarRow>& CvarRows(int category) {
  static const std::vector<CvarRow> none;
  static const std::vector<CvarRow> display = {
      {"graw_campaign_fov", "Campaign field of view",
       {{"70 (console)", "70.000000"}, {"75", "75.000000"}, {"80", "80.000000"}, {"85", "85.000000"},
        {"90", "90.000000"}, {"95", "95.000000"}, {"100", "100.000000"}}}};
  return category == kControls ? ControlsCvarRows() : category == kDisplay ? display : none;
}

std::vector<std::string> OwnSettings() {
  return {"mnk_mode", "mnk_mouse", "graw_mouse_aim", "graw_mouse_aim_ratio", "graw_mouse_aim_assist",
          "menu_cursor", "menu_cursor_scale", "graw_campaign_fov"};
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
    r.restart = m.restart;
    if (m.restart) r.value += " (next start)";
    {
      std::lock_guard lock(g_held_mutex);
      r.changed = g_held && !g_applied.empty();
    }
    if (r.changed) r.changed = AppliedIndex(m.key) != m.index;
    rows.push_back(std::move(r));
  }
  {
    for (const CvarRow& c : CvarRows(category)) {
      SettingRow r;
      r.label = c.label;
      r.help = CvarHelp(c.cvar);
      if (c.choices.empty()) {
        r.key = true;
        bool waiting = false;
        {
          std::lock_guard lock(g_held_mutex);
          waiting = g_capture_cvar == c.cvar;
        }
        r.value = waiting ? "Press a key (Esc: keep)" : KeysText(CvarValue(c.cvar));
        r.changed = !waiting && CvarPending(c.cvar);
        if (!waiting) r.help = "A: press the new key (it replaces the first one; Esc keeps it).";
      } else {
        r.value = c.choices[CvarIndex(c)].first;
        r.changed = CvarPending(c.cvar);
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
    bool held = false;
    {
      std::lock_guard lock(g_held_mutex);
      held = g_held;
    }
    InUi([model, key, index, held, &ok]() {
      ok = model->Choose(key, index);  // held: only the choice (HoldChanges)
      if (ok && !held) model->SaveAll();
    });
    REXLOG_INFO("[graw] PC SETTINGS: {} -> {} ({})", key, index < n ? m.choices[index] : "?",
                !ok ? "can't change" : held ? "held until Apply" : "applied");
    return ok;
  }
  const int c_index = row - int(model_rows.size());
  const auto& cvars = CvarRows(category);
  if (c_index >= int(cvars.size())) return false;
  const CvarRow& c = cvars[c_index];
  if (c.choices.empty()) return false;  // a key binding: shown only
  const int n = int(c.choices.size());
  const int index = ((CvarIndex(c) + delta) % n + n) % n;
  {
    std::lock_guard lock(g_held_mutex);
    if (g_held) {
      if (SameValue(rex::cvar::GetFlagByName(c.cvar), c.choices[index].second)) {
        g_pending_cvars.erase(c.cvar);
      } else {
        g_pending_cvars[c.cvar] = c.choices[index].second;
      }
      REXLOG_INFO("[graw] PC SETTINGS: {} -> {} (held until Apply)", c.cvar, c.choices[index].second);
      return true;
    }
  }
  rex::cvar::SetFlagByName(c.cvar, c.choices[index].second);
  Save();
  REXLOG_INFO("[graw] PC SETTINGS: {} -> {}", c.cvar, c.choices[index].second);
  return true;
}

void BeginSettings() {
  rex::ui::SettingsModel* model = Model();
  auto applied = std::make_shared<std::vector<std::pair<std::string, int>>>();
  if (model) {
    InUi([model, applied]() {
      model->HoldChanges(true);
      *applied = model->TakeSnapshot();
    });
  }
  std::lock_guard lock(g_held_mutex);
  g_held = true;
  g_pending_cvars.clear();
  g_applied = std::move(*applied);
  REXLOG_INFO("[graw] PC SETTINGS: changes held until Apply");
}

// The port's own row `row` of `category`, or null.
const CvarRow* CvarRowAt(int category, int row) {
  if (category < 0 || category >= int(std::size(kCategories)) || row < 0) return nullptr;
  const int model_count = int(ModelRows(kCategories[category].model_page).size());
  const auto& cvars = CvarRows(category);
  const int c = row - model_count;
  return c >= 0 && c < int(cvars.size()) ? &cvars[c] : nullptr;
}

bool BeginKeyCapture(int category, int row) {
  const CvarRow* c = CvarRowAt(category, row);
  if (!c || !c->choices.empty()) return false;
  const std::string cvar = c->cvar;
  {
    std::lock_guard lock(g_held_mutex);
    g_capture_cvar = cvar;
  }
  REXLOG_INFO("[graw] PC SETTINGS: waiting for the key of {}", cvar);
  rex::input::CaptureNextKey([cvar](std::string key) {
    std::lock_guard lock(g_held_mutex);
    if (g_capture_cvar != cvar) return;  // cancelled meanwhile
    g_capture_cvar.clear();
    if (!key.empty()) {
      // The new key first; the action's other keys stay (as GRAW 2's pages).
      std::string current;
      if (auto it = g_pending_cvars.find(cvar); it != g_pending_cvars.end()) {
        current = it->second;
      } else {
        current = rex::cvar::GetFlagByName(cvar);
      }
      std::vector<std::string> keys{key};
      std::stringstream ss(current);
      std::string k;
      std::getline(ss, k, ',');  // the old first key goes
      while (std::getline(ss, k, ',')) {
        if (!k.empty() && k != key) keys.push_back(k);
      }
      std::string value;
      for (const auto& x : keys) value += (value.empty() ? "" : ",") + x;
      if (!g_held) {
        rex::cvar::SetFlagByName(cvar, value);  // (pages always hold; this is only a safety net)
      } else if (SameValue(rex::cvar::GetFlagByName(cvar), value)) {
        g_pending_cvars.erase(cvar);
      } else {
        g_pending_cvars[cvar] = value;
      }
      REXLOG_INFO("[graw] PC SETTINGS: {} -> {} (held until Apply)", cvar, value);
    } else {
      REXLOG_INFO("[graw] PC SETTINGS: {} kept (Esc)", cvar);
    }
    g_generation.fetch_add(1);
  });
  return true;
}

bool KeyCaptureWaiting() { return rex::input::IsCapturingKey(); }

void CancelKeyCaptureNow() {
  rex::input::CancelKeyCapture();
  std::lock_guard lock(g_held_mutex);
  if (!g_capture_cvar.empty()) {
    g_capture_cvar.clear();
    g_generation.fetch_add(1);
  }
}

uint32_t SettingsGeneration() { return g_generation.load(); }

void EndSettings() {
  CancelKeyCaptureNow();
  if (HasPendingChanges()) RevertSettings();  // (the pages ask first; nothing held is left half-applied)
  rex::ui::SettingsModel* model = Model();
  if (model) InUi([model]() { model->HoldChanges(false); });
  std::lock_guard lock(g_held_mutex);
  g_held = false;
  g_pending_cvars.clear();
  g_applied.clear();
}

bool HasPendingChanges() {
  {
    std::lock_guard lock(g_held_mutex);
    if (!g_held) return false;
    if (!g_pending_cvars.empty()) return true;
  }
  rex::ui::SettingsModel* model = Model();
  if (!model) return false;
  bool pending = false;
  InUi([model, &pending]() { pending = model->HasPendingChanges(); });
  return pending;
}

void ApplySettings() {
  std::map<std::string, std::string> cvars;
  {
    std::lock_guard lock(g_held_mutex);
    cvars.swap(g_pending_cvars);
  }
  for (const auto& [cvar, value] : cvars) rex::cvar::SetFlagByName(cvar, value);
  rex::ui::SettingsModel* model = Model();
  auto applied = std::make_shared<std::vector<std::pair<std::string, int>>>();
  if (model) {
    InUi([model, applied]() {
      model->ApplyChanges();  // live where it can be, then saved (the port's cvars too)
      *applied = model->TakeSnapshot();
    });
  }
  std::lock_guard lock(g_held_mutex);
  g_applied = std::move(*applied);
  REXLOG_INFO("[graw] PC SETTINGS: changes applied ({} of the port's own)", cvars.size());
}

void RevertSettings() {
  {
    std::lock_guard lock(g_held_mutex);
    g_pending_cvars.clear();
  }
  rex::ui::SettingsModel* model = Model();
  if (model) InUi([model]() { model->RevertChanges(); });
  REXLOG_INFO("[graw] PC SETTINGS: changes put back");
}

void RestoreDefaultSettings() {
  {
    std::lock_guard lock(g_held_mutex);
    g_pending_cvars.clear();
    for (const CvarRow& c : ControlsCvarRows()) {
      if (c.choices.empty()) continue;  // the key bindings stay
      const std::string value = ShippedDefault(c.cvar);
      if (!value.empty() && !SameValue(rex::cvar::GetFlagByName(c.cvar), value)) g_pending_cvars[c.cvar] = value;
    }
  }
  rex::ui::SettingsModel* model = Model();
  if (model) InUi([model]() { model->RestoreDefaults(); });  // held: the choices only
  REXLOG_INFO("[graw] PC SETTINGS: defaults");
  ApplySettings();
}

namespace {
std::string PendingRestartList() {
  std::vector<std::string> names;
  for (int cat = 0; cat < int(std::size(kCategories)); ++cat) {
    for (const SettingRow& r : SettingRows(cat)) {
      if (r.changed && r.restart) names.push_back(r.label);
    }
  }
  std::string list;
  for (size_t i = 0; i < names.size(); ++i) {
    list += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
  }
  return list;
}
}  // namespace

std::string PendingRestartShort() {
  const std::string list = PendingRestartList();
  return list.empty() ? std::string() : "Restart needed: " + list + " (read when the game starts).";
}

std::string PendingRestartText() {
  const std::string list = PendingRestartList();
  if (list.empty()) return {};
  const bool one = list.find(',') == std::string::npos && list.find(" and ") == std::string::npos;
  return list + (one ? " takes" : " take") + " effect at the next start: the game reads " + (one ? "it" : "them") +
         " only when it starts.";
}

std::string SettingText(const SettingRow& row) {
  if (row.value.empty()) return row.label;
  return row.label + ": " + row.value + (row.changed ? " *" : "");
}

rex::ui::PauseMenuExtras PauseMenuSettingsExtras() {
  rex::ui::PauseMenuExtras extras;
  for (int category = 0; category < int(std::size(kCategories)); ++category) {
    for (const CvarRow& c : CvarRows(category)) {
      if (c.choices.empty()) {
        extras.keys.push_back({c.label, c.cvar});
        continue;
      }
      rex::ui::PauseMenuExtras::CvarRow row;
      row.cvar = c.cvar;
      row.page = kCategories[category].model_page;
      row.label = c.label;
      row.help = CvarHelp(c.cvar);
      for (const auto& [shown, value] : c.choices) {
        row.choices.push_back(shown);
        row.values.push_back(value);
      }
      extras.rows.push_back(std::move(row));
    }
  }
  return extras;
}

}  // namespace graw
