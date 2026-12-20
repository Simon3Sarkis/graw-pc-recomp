// GRAW - setup: where the game is, the player's settings file, and the disc check (after Top Spin 3's).

#pragma once

#include <filesystem>

#include <rex/ui/overlay/launcher_overlay.h>

namespace graw {

// The game's name: the window title, the setup window and the shortcuts.
inline constexpr const char* kGameName = "Tom Clancy's Ghost Recon Advanced Warfighter";

// graw.user.toml next to the exe: the player's choices (game location, settings), shared by the three
// programs (the game starts the campaign and multiplayer ones itself); never shipped in a release.
std::filesystem::path UserSettingsPath();
// Where the settings (and on Linux the logs) go: beside the exe on Windows; on Linux RECOMPLAUNCHER_DATA,
// else beside the program with portable.txt, else ~/.local/share/graw.
std::filesystem::path WritableFolder();
// Linux: logs in WritableFolder()/logs (log_file), unless portable or set on the command line. Called from
// OnConfigurePaths, before the SDK opens the log.
void PlaceLinuxLogs();

// Runs driven by an input script (tests, benchmarks) use the shipped settings only and no setup window.
bool IsScriptedRun();

// The game location: game_data_root (command line or the player's settings), else an extracted game
// folder next to the exe ("game"), else a disc image next to the exe. Empty if none.
std::filesystem::path FindGame(const std::filesystem::path& exe_dir);

// Whether a disc image or extracted folder is the GRAW this port supports (config/supported-discs.json:
// the SHA-1 of all three programs, which are recompiled). Others are refused.
rex::ui::LauncherDialog::GameCheck CheckGame(const std::filesystem::path& path);

// First start: an internal resolution that matches the primary display (the game draws 1280x720: the exact
// multiple or the next one above, downsampled: 1080p and 1440p -> 2x, 4K -> 3x, 800p and 720p -> 1x), unless the
// player chose one in PC SETTINGS (user_settings) or it is given. LogDisplayDefaults logs it once the log is up.
void ApplyDisplayDefaults(const std::filesystem::path& user_settings);
void LogDisplayDefaults();

// RecompLauncher (_shared/recomplauncher-docs/DEVELOPERS.md, "start" and "Where your game writes"). Its variables
// reach the game only when the launcher starts it; without them none of this changes anything.
// - UnderRecompLauncher: RECOMPLAUNCHER=1.
// - RecompLauncherData: RECOMPLAUNCHER_DATA ({install}/recompdata), the root for saves and caches; empty if unset.
// - KeepRecompLauncherSession: the launcher's session (save backup, play time, Close Game) follows the program it
//   started, but GRAW ends that program to start the campaign or multiplayer one. So the first graw.exe starts
//   the game again as its child in a job and only waits (no window, no game, no log) until the last program of
//   the chain has ended, then exits with that program's code. Returns at once in the programs that play.
// - ApplyRecompLauncherWindow: RECOMPLAUNCHER_MODE=bigpicture starts full screen (before the window is made).
// - ApplyRecompLauncherPad: with input_prompts on auto, RECOMPLAUNCHER_PAD (xbox / playstation) is the family the
//   prompts start with, until the player uses another device (once the log is up).
bool UnderRecompLauncher();
std::filesystem::path RecompLauncherData();
void KeepRecompLauncherSession();
void ApplyRecompLauncherWindow();
void ApplyRecompLauncherPad();

}  // namespace graw
