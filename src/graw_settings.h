// PC SETTINGS for the game's own menu pages (graw_campaign_settings / graw_pc_menu draw them with the game's
// rows): the settings, as categories of rows with a label and a value, and a step to the next or previous
// value that applies at once and is saved. Behind it: the SDK's SettingsModel (values and applying, no
// drawing) and a few of the port's own settings (cvars). Any thread; the model is used on the UI thread.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace rex::ui {
class SettingsModel;
}

namespace graw {

// Set by the app once its window exists (nullptr to clear). run_in_ui runs a task on the UI thread.
void SetSettingsModel(rex::ui::SettingsModel* model, std::function<void(std::function<void()>)> run_in_ui);

struct SettingRow {
  std::string label;
  std::string value;  // the choice shown
  std::string help;
  bool locked = false;  // shown, not changeable here (key bindings: PC SETTINGS > CONTROLS later)
};

// The categories, in order ("Display", "Graphics", "Performance", "Audio", "Controls").
const std::vector<std::string>& SettingCategories();
// The rows of a category, as they stand now.
std::vector<SettingRow> SettingRows(int category);
// Moves row `row` of `category` by `delta` choices (wraps), applies it and saves. False if it can't change.
bool StepSetting(int category, int row, int delta);
// "Label: Value", as the game's own option rows read ("Music: ON").
std::string SettingText(const SettingRow& row);

// Test switch graw_settings_overlay (off): PC settings opens the SDK's settings overlay instead of the game's
// own pages. Never for players.
bool SettingsOverlayForTests();

}  // namespace graw
