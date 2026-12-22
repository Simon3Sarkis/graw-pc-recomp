// PC SETTINGS for the game's own menu pages (graw_campaign_hooks / graw_pc_menu draw them with the game's
// rows): the settings, as categories of rows with a label and a value, and a step to the next or previous
// value. While the pages are open (BeginSettings .. EndSettings) a change is held until Apply: the pages ask
// "Apply these settings?" with the game's own question popup. Behind it: the SDK's SettingsModel (values and
// applying, no drawing; HoldChanges / ApplyChanges / RevertChanges) and a few of the port's own settings
// (cvars), held the same way. Any thread; the model is used on the UI thread.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace rex::ui {
class SettingsModel;
struct PauseMenuExtras;
}

namespace graw {

// Set by the app once its window exists (nullptr to clear). run_in_ui runs a task on the UI thread.
void SetSettingsModel(rex::ui::SettingsModel* model, std::function<void(std::function<void()>)> run_in_ui);
// The shipped settings file (graw.toml next to the program): Restore defaults takes the port's rows' values from
// it (mnk_mode = true there), else the cvar's built-in default.
void SetSettingsDefaults(const std::filesystem::path& path);

struct SettingRow {
  std::string label;
  std::string value;  // the choice shown (the pending one while held)
  std::string help;
  bool locked = false;   // shown, not changeable here
  bool key = false;      // a key binding: A asks for the new key (BeginKeyCapture)
  bool changed = false;  // differs from what is applied (not applied yet)
  bool restart = false;  // takes effect the next time the game starts
};

// The categories, in order ("Display", "Graphics", "Performance", "Audio", "Controls").
const std::vector<std::string>& SettingCategories();

// The port's own settings the SDK's settings model doesn't know: it saves them with the rest.
std::vector<std::string> OwnSettings();
// The rows of a category, as they stand now.
std::vector<SettingRow> SettingRows(int category);
// Moves row `row` of `category` by `delta` choices (wraps). Held until ApplySettings while the pages are
// open, else applied and saved at once. False if it can't change.
bool StepSetting(int category, int row, int delta);
// "Label: Value", as the game's own option rows read ("Music: ON"); a changed row ends with " *".
std::string SettingText(const SettingRow& row);

// The pages opened / closed: changes are held from BeginSettings until ApplySettings or RevertSettings.
void BeginSettings();
void EndSettings();
bool HasPendingChanges();
// Applies every held change (live where it can be) and saves them.
void ApplySettings();
// Puts the applied settings back ("No" on leaving with changes).
void RevertSettings();
// Every setting to its default (the key bindings stay), applied and saved.
void RestoreDefaultSettings();
// The held changes that still need a restart, and why ("" if none): for the question's message.
std::string PendingRestartText();
// The same, short: "Restart needed: Internal resolution." ("" if none).
std::string PendingRestartShort();

// Key binding rows: A on one waits for the next key, mouse button or wheel notch on the game window (the SDK's
// CaptureNextKey; the game doesn't see it). It becomes the action's first key, its other keys stay; Escape keeps
// the old one. Held until Apply like every change. While waiting the row reads "Press a key (Esc: keep)".
// The page redraws when SettingsGeneration() changes (it counts finished captures). False if not a key row.
bool BeginKeyCapture(int category, int row);
bool KeyCaptureWaiting();
// Ends a waiting capture (the page closed, or a controller button pressed meanwhile).
void CancelKeyCaptureNow();
uint32_t SettingsGeneration();

// The port's rows and keys for the port's pause menu (graw_pause_menu.h); the paths are the app's to fill in.
rex::ui::PauseMenuExtras PauseMenuSettingsExtras();

}  // namespace graw
