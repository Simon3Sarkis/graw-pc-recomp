// graw - the mouse in the game's own menus (graw_menu_mouse; NOTES 51).
#pragma once

namespace rex::ui {
class Window;
}

namespace graw {

// Each program's own answer to "is one of the game's menus up now" (any thread; cheap): the front end is
// always its menus; the campaign and multiplayer read the game's pause state.
bool MenuShown();
// While the port's own pause menu is up: the cursor stays, the clicks and the wheel are that menu's.
void SetMenuMouseOff(bool off);

// The pointer in the game's picture (0..1 each way; 16:9 in the middle of the window) while the menu mouse is on and a
// menu is up. False otherwise.
bool PointerInMenu(float* x, float* y);

// What the pointer is on, told by the program that can read its rows (graw_rs_menu.h): beside them, a left click
// does nothing; unknown (no list, or a program that can't tell) and on a row, it confirms.
enum class PointerRow { kUnknown, kOnRow, kBesideRows };
void SetPointerOnRow(PointerRow on);

// Starts the menu mouse and gives the window the game-style cursor (once; UI thread, from OnPostSetup).
void StartMenuMouse(rex::ui::Window* window);
// Before the window goes (UI thread, from OnShutdown).
void StopMenuMouse();

}  // namespace graw
