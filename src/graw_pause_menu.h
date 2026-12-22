// The port's pause menu in the campaign (SDK rex/ui/overlay/pause_menu.h, the look in graw_pause_style.h), in place of
// the game's pause list. graw_campaign_hooks.cpp opens it and does what is picked; the app makes it and takes it back.
#pragma once

#include <memory>

namespace rex::ui {
class PauseMenu;
}

namespace graw {

// UI thread. After Take the game shows its own pause list again.
void SetPauseMenu(std::unique_ptr<rex::ui::PauseMenu> menu);
std::unique_ptr<rex::ui::PauseMenu> TakePauseMenu();

}  // namespace graw
