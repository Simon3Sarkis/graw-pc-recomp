// GRAW - setup: the small install window on the first start (Windows), as a PC game's setup. See
// graw_install.cpp.
#pragma once

#include <filesystem>

namespace graw {

// Called first thing at start (OnConfigurePaths, graw.exe only). Without a playable game (or after a port
// update that has to redo part of the install, or with a new graphics card or driver) a player's start shows
// the setup window. Returns true when this process goes on into the game (*game_path may be updated), false
// when it should end (setup closed, or the installed copy was started in its place). Scripted runs, the
// setup's own shader builds and hand-overs from the other programs never show the install window (a new
// graphics driver is still handled for an installed copy).
bool RunSetup(const std::filesystem::path& exe_dir, bool scripted, std::filesystem::path* game_path);

// The window's and taskbar's icon for an installed copy (graw.ico next to the exe, made by the setup from the
// player's disc). Returns false when there is none (a build folder: the game makes its own icon).
bool ApplyInstalledIcon(void* native_window_handle);

}  // namespace graw
