// GRAW - setup: where the game is, the player's settings file, and the disc check (after Top Spin 3's).

#pragma once

#include <filesystem>

#include <rex/ui/overlay/launcher_overlay.h>

namespace graw {

// graw.user.toml next to the exe: the player's choices (game location, settings), shared by the three
// programs (the game starts the campaign and multiplayer ones itself); never shipped in a release.
std::filesystem::path UserSettingsPath();

// Runs driven by an input script (tests, benchmarks) use the shipped settings only and no setup.
bool IsScriptedRun();

// The game location: game_data_root (command line or the player's settings), else an extracted game
// folder next to the exe ("game"), else a disc image next to the exe. Empty if none.
std::filesystem::path FindGame(const std::filesystem::path& exe_dir);

// Whether a disc image or extracted folder is the GRAW this port supports (config/supported-discs.json:
// the SHA-1 of all three programs, which are recompiled). Others are refused.
rex::ui::LauncherDialog::GameCheck CheckGame(const std::filesystem::path& path);

}  // namespace graw
