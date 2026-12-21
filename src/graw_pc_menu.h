// GRAW - PC rows in the game's own menus (graw_pc_menu.cpp).

#pragma once

#include <functional>

namespace graw {

// How the app closes the game (EXIT GAME > ACCEPT): set by the app, called on the game thread.
void SetExitHandler(std::function<void()> handler);
void RequestExit();

}  // namespace graw
