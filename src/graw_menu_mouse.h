// graw - the mouse in the game's own menus (graw_menu_mouse; NOTES 51).
#pragma once

namespace graw {

// Each program's own answer to "is one of the game's menus up now" (any thread; cheap): the front end is
// always its menus; the campaign and multiplayer read the game's pause state.
bool MenuShown();

// Starts the menu mouse (once; from OnPostSetup).
void StartMenuMouse();

}  // namespace graw
