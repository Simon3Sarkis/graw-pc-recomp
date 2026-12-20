// GRAW (Xbox 360) PC port - host app shared by the two recompiled programs.
//
// The disc holds two programs that hand over to each other as a title relaunch:
//   default.xex           front end, multiplayer, co-op (Red Storm)      -> graw.exe
//   Yeti_Final_Xenon.exe  single-player campaign (Ubisoft Paris, YETI)   -> graw_campaign.exe
// The game switches with XamLoaderLaunchTitle(path) (+ XamLoaderSetLaunchData). The SDK stores the
// path and data and ends the title; here, when the title has ended, the host starts the exe that
// holds the requested program with the same folders and the launch data, as the console reboots
// into the other XEX. The launch data travels in a file in the user data folder.
//
// Include after the generated <name>_init.h, with GRAW_IMAGE_PATH (guest path of this program's
// XEX), GRAW_APP_NAME and GRAW_IMAGE_CONFIG defined.

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/kernel/xam/module.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/overlay/launcher_overlay.h>
#include <rex/ui/windowed_app_context.h>

#include "graw_icon.h"
#include "graw_install.h"
#include "graw_launcher.h"
#include "graw_menu_mouse.h"
#include "graw_pc_menu.h"
#include "graw_settings.h"
#include "graw_shader_prep.h"

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/types.h>
#include <unistd.h>
#endif

REXCVAR_DECLARE(std::string, graw_launch_data);
REXCVAR_DECLARE(int32_t, graw_launch_flags);
REXCVAR_DECLARE(std::string, graw_launched_input_script);
REXCVAR_DECLARE(bool, graw_relaunch);
REXCVAR_DECLARE(std::string, graw_mp_centroid_patterns);
REXCVAR_DECLARE(double, graw_wide_aspect_test);
REXCVAR_DECLARE(bool, graw_mp_wide_hud);
REXCVAR_DECLARE(bool, graw_campaign_wide_hud);

namespace graw {

inline std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

// Which host exe holds the program a guest launch path names ("" = none of ours).
inline std::string HostExeFor(const std::string& guest_path) {
  const std::string p = Lower(guest_path);
  const auto name = p.substr(p.find_last_of("\\/:") == std::string::npos ? 0 : p.find_last_of("\\/:") + 1);
  if (name == "default.xex") return "graw.exe";
  if (name == "yeti_final_xenon.exe") return "graw_campaign.exe";
  if (name == "gr3xenon_release.exe") return "graw_mp.exe";
  return "";
}

void StartDebugTimers();  // graw_debug_tools.cpp
void AffineGameThreadTick();  // graw_debug_tools.cpp: graw_affine_scan game:<command>

class GrawApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<GrawApp>(new GrawApp(ctx, GRAW_APP_NAME, GRAW_IMAGE_CONFIG));
  }

 protected:
  // The player's settings (graw.user.toml, shared by the three programs) sit on top of the shipped
  // settings; scripted runs (tests, benchmarks) leave them out so they stay reproducible. The game
  // location: the command line or the settings, else a "game" folder or a disc image next to the exe. A
  // portable.txt beside the exe keeps saves and caches there too (an explicit user_data_root / cache_root,
  // as test runs pass, still wins).
  void OnConfigurePaths(rex::PathConfig& paths) override {
    graw::KeepRecompLauncherSession();  // under RecompLauncher, the first graw.exe only waits for the game
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (!graw::IsScriptedRun()) {
      paths.config_path = graw::UserSettingsPath();
      rex::cvar::LoadConfig(paths.config_path);
      // First start: the internal resolution that matches the display (1440p -> 2x, 4K -> 3x).
      graw::ApplyDisplayDefaults(paths.config_path);
    }
    graw::ApplyRecompLauncherWindow();
    graw::PlaceLinuxLogs();
    paths.game_data_root = graw::FindGame(exe_dir);
#if defined(GRAW_FRONT_END)
    // No playable game (the first start), an update that redoes part of the install, or a new graphics driver:
    // the setup window (graw_install.cpp) before the game's window. Closed, or the installed copy started in
    // this one's place: this process ends here.
    if (!graw::RunSetup(exe_dir, graw::IsScriptedRun(), &paths.game_data_root)) {
      std::exit(0);
    }
#endif
    if (paths.game_data_root.empty()) paths.game_data_root = exe_dir / "game";
    // RecompLauncher's data folder (it wins over portable.txt): saves, caches and the hand-over file. The other
    // programs get the same variables (StartNext passes the environment on), so all three share it.
    if (const auto data = graw::RecompLauncherData(); !data.empty()) {
      if (!rex::cvar::HasNonDefaultValue("user_data_root")) paths.user_data_root = data;
      if (!rex::cvar::HasNonDefaultValue("cache_root")) paths.cache_root = data / "cache";
    } else if (std::filesystem::exists(exe_dir / "portable.txt")) {
      if (!rex::cvar::HasNonDefaultValue("user_data_root")) paths.user_data_root = exe_dir / "userdata";
      if (!rex::cvar::HasNonDefaultValue("cache_root")) paths.cache_root = paths.user_data_root / "cache";
    }
    user_data_root_ = paths.user_data_root;
    cache_root_ = paths.cache_root;
    game_data_root_ = paths.game_data_root;
  }

  // Just the game's name: no version, build or other numbers.
  std::string GetWindowTitle() const override { return graw::kGameName; }

  // The game's icon on the window and the taskbar: an installed copy's graw.ico (made by the setup from the
  // player's disc), else the one the front end saves from the player's default.xex on its first start.
  void OnPostSetup() override {
    graw::LogDisplayDefaults();
    graw::ApplyRecompLauncherPad();
    if (graw::UnderRecompLauncher()) {
      REXLOG_INFO("[graw] RecompLauncher: user data {}, cache {}", rex::path_to_utf8(user_data_root_),
                  rex::path_to_utf8(cache_root_));
    }
    auto* w = window();
    if (!w) return;
    graw::StartMenuMouse();  // the mouse in the game's menus (graw_menu_mouse)
    // PC SETTINGS on the game's own pages (graw_settings.h): the SDK's settings model behind them (values and
    // applying only, used on the UI thread).
    rex::ui::SettingsModel::Config config;
    config.settings_path = SettingsPath();
    config.defaults_path = rex::filesystem::GetExecutableFolder() / (std::string(GRAW_APP_NAME) + ".toml");
    config.in_game = true;
    config.reset_gpu_context = [this]() {
      auto* gs = runtime() ? runtime()->graphics_system() : nullptr;
      return gs && gs->RequestContextReset();
    };
    graw::SetSettingsDefaults(config.defaults_path);  // Restore defaults: the shipped values of the port's rows
    settings_model_ = std::make_unique<rex::ui::SettingsModel>(w, std::move(config));
    graw::SetSettingsModel(settings_model_.get(), [this](std::function<void()> task) {
      app_context().CallInUIThreadDeferred(std::move(task));
    });
    if (graw::ApplyInstalledIcon(w->GetNativeWindowHandle())) return;
    graw::ApplyGameIcon(w, user_data_root_);
  }

  // The player's settings file (a test run's own one in its user data).
  std::filesystem::path SettingsPath() const {
    return graw::IsScriptedRun() && !user_data_root_.empty() ? user_data_root_ / "graw.user.toml"
                                                             : graw::UserSettingsPath();
  }

  void OnLoadXexImage(std::string& xex_image) override { xex_image = GRAW_IMAGE_PATH; }

  // Launch data handed over by the other program (written by it just before it ended).
  void OnPreLaunchModule() override {
    graw::StartDebugTimers();  // test switches (graw_debug_tools.cpp)
    // Multiplayer above 1x: half a guest pixel with the SDK's edge fill (graw_mp_host_half_pixel_offset).
    if (std::string_view(GRAW_APP_NAME) == "graw_mp" && !REXCVAR_QUERY(bool, graw_mp_host_half_pixel_offset)) {
      rex::cvar::SetFlagByName("draw_resolution_scaled_half_pixel_offset", "false");
    }
    // Multiplayer: its own centre masks for the offline pipelines (graw_mp_centroid_patterns, NOTES 48).
    if (std::string_view(GRAW_APP_NAME) == "graw_mp") {
      const std::string patterns = REXCVAR_GET(graw_mp_centroid_patterns);
      if (!patterns.empty()) rex::cvar::SetFlagByName("vulkan_offline_centroid_patterns", patterns);
      // Hor+ test (graw_mp_hooks.cpp, NOTES 50): a wider render target and the picture shown at its shape.
      const double wide = REXCVAR_GET(graw_wide_aspect_test);
      if (wide > 16.0 / 9.0 + 0.01) {
        rex::cvar::SetFlagByName("draw_resolution_scale_x_factor", std::to_string(wide / (16.0 / 9.0)));
        rex::cvar::SetFlagByName("present_display_aspect", std::to_string(wide));
        // The HUD at its own shape, its corners at the picture's sides (NOTES 51, wide_mp219h): the HUD's
        // shader C2BAA63F (screen pixels) with its four pixel shaders, mode r, depth on too (the HUD's draws
        // test depth; the team's markers in the world use other pixel shaders and stay where the world is).
        if (REXCVAR_GET(graw_mp_wide_hud)) {
          rex::cvar::SetFlagByName("ui_squeeze_vs",
                                   "C2BAA63F38182E9F/9567C79307ACC6F5:r,C2BAA63F38182E9F/46E16128D157D50B:r,"
                                   "C2BAA63F38182E9F/891FE2310533D068:r,C2BAA63F38182E9F/E2E92E827728FCF0:r");
          rex::cvar::SetFlagByName("ui_squeeze_x", std::to_string((16.0 / 9.0) / wide));
          rex::cvar::SetFlagByName("ui_squeeze_depth_off_only", "false");
          rex::cvar::SetFlagByName("ui_wide_hud", "true");
        }
      }
    }
    // Campaign Hor+ test (graw_campaign_hooks.cpp, NOTES 51): a wider render target and the picture at its shape.
    if (std::string_view(GRAW_APP_NAME) == "graw_campaign") {
      const double wide = REXCVAR_GET(graw_wide_aspect_test);
      if (wide > 16.0 / 9.0 + 0.01) {
        rex::cvar::SetFlagByName("draw_resolution_scale_x_factor", std::to_string(wide / (16.0 / 9.0)));
        rex::cvar::SetFlagByName("present_display_aspect", std::to_string(wide));
        // The menus and the HUD at their own shape (NOTES 51, chud5): their shader 163102E6 (clip x = dot(c0, pos),
        // mode s), depth on too; the full-screen backgrounds (753D3872) stay across the picture. The HUD's
        // corners go to the picture's sides only in play (ui_wide_hud, switched by graw_campaign_hooks.cpp).
        if (REXCVAR_GET(graw_campaign_wide_hud)) {
          rex::cvar::SetFlagByName("ui_squeeze_vs", "163102E6668FF616:s");
          rex::cvar::SetFlagByName("ui_squeeze_x", std::to_string((16.0 / 9.0) / wide));
          rex::cvar::SetFlagByName("ui_squeeze_depth_off_only", "false");
          rex::cvar::SetFlagByName("ui_wide_hud", "false");
        }
      }
    }
    // Shaders and pipelines from the recipe, before the shader cache loads (graw_shader_prep.cpp).
    graw::PrepareShaders(runtime(), cache_root());
    // Exit Game > ACCEPT (graw_pc_menu.cpp): close the game the way the window's close does.
    graw::SetExitHandler([this]() {
      app_context().CallInUIThreadDeferred([this]() {
        if (auto* w = window()) w->RequestClose();
      });
    });
    // Pause menu > PC settings (graw_campaign_hooks.cpp): the PC SETTINGS pages over the paused game.
    graw::SetPcSettingsHandler([this]() { app_context().CallInUIThreadDeferred([this]() { OpenPcSettings(); }); });
#if defined(GRAW_FRONT_END)
    // The game's icon from the player's default.xex (title image), once.
    if (graw::SaveGameIcon(runtime()->virtual_membase(), user_data_root())) {
      graw::ApplyGameIcon(window(), user_data_root());  // no window when building shaders
    }
#endif
    const std::string file = REXCVAR_GET(graw_launch_data);
    auto xam = REX_KERNEL_STATE()->GetKernelModule<rex::kernel::xam::XamModule>("xam.xex");
    if (!xam) return;
    auto& ld = xam->loader_data();
    ld.launch_flags = uint32_t(REXCVAR_GET(graw_launch_flags));
    if (file.empty()) return;
    std::ifstream in(std::filesystem::u8path(file), std::ios::binary);
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ld.launch_data_present = true;
    ld.launch_data = std::move(data);
    REXLOG_INFO("[graw] launch data from the previous program: {} bytes, flags {:X}", ld.launch_data.size(),
                ld.launch_flags);
  }

  // The title ended. If it asked for another program, remember it; it starts at shutdown.
  void OnGuestThreadExit(rex::system::XThread*) override {
    auto xam = REX_KERNEL_STATE()->GetKernelModule<rex::kernel::xam::XamModule>("xam.xex");
    if (!xam) return;
    const auto& ld = xam->loader_data();
    if (ld.launch_path.empty()) return;
    REXLOG_INFO("[graw] title asked to launch '{}' (flags {:X}, launch data {} bytes)", ld.launch_path,
                ld.launch_flags, ld.launch_data_present ? ld.launch_data.size() : 0);
    next_exe_ = HostExeFor(ld.launch_path);
    if (next_exe_.empty()) {
      REXLOG_ERROR("[graw] no host program holds '{}': not started", ld.launch_path);
      return;
    }
    next_flags_ = ld.launch_flags;
    next_data_.clear();
    if (ld.launch_data_present) {
      next_data_file_ = user_data_root_ / "graw_launch_data.bin";
      std::ofstream out(next_data_file_, std::ios::binary | std::ios::trunc);
      out.write(reinterpret_cast<const char*>(ld.launch_data.data()), std::streamsize(ld.launch_data.size()));
    }
  }

  // Test only (graw_settings_overlay): the SDK's settings overlay over the paused game. Players get PC SETTINGS
  // on the game's own pages (graw_settings.h).
  void OnPcSettingsClosed() {
    app_context().CallInUIThreadDeferred([this]() {
      settings_.reset();
      SetGuestInputBlocked(false);
    });
  }
  void OpenPcSettings() {
    if (settings_ || !imgui_drawer()) return;
    rex::ui::LauncherDialog::Options options;
    options.title = "PC SETTINGS";
    options.subtitle = "Ghost Recon Advanced Warfighter";
    options.settings_path = SettingsPath();
    options.defaults_path = rex::filesystem::GetExecutableFolder() / (std::string(GRAW_APP_NAME) + ".toml");
    options.in_game = true;
    options.in_game_note = "B: back to the game";
    options.game_menus_note.clear();
    // A new render scale applies at once (the GPU's host state rebuilt) instead of at the next start.
    options.reset_gpu_context = [this]() {
      auto* gs = runtime() ? runtime()->graphics_system() : nullptr;
      return gs && gs->RequestContextReset();
    };
    // Controls tab: the game's actions (Controller configuration A, docs/CONTROLS.md), in the order a player
    // reads them.
    options.key_bindings = {{"Move forward", "keybind_lstick_up"},
                            {"Move back", "keybind_lstick_down"},
                            {"Move left", "keybind_lstick_left"},
                            {"Move right", "keybind_lstick_right"},
                            {"Stance", "keybind_lstick_press"},
                            {"Fire", "keybind_right_trigger"},
                            {"Aim", "keybind_left_trigger"},
                            {"Reload / fire mode", "keybind_a"},
                            {"Select weapon", "keybind_b"},
                            {"Action", "keybind_y"},
                            {"Vision", "keybind_x"},
                            {"Scope", "keybind_rstick_press"},
                            {"Engagement mode", "keybind_left_shoulder"},
                            {"Switch camera side", "keybind_right_shoulder"},
                            {"Give orders (up)", "keybind_dpad_up"},
                            {"Give orders (down)", "keybind_dpad_down"},
                            {"Cycle speaker (left)", "keybind_dpad_left"},
                            {"Cycle speaker (right)", "keybind_dpad_right"},
                            {"Tactical map", "keybind_back"},
                            {"Pause menu", "keybind_start"}};
    settings_ = std::make_unique<rex::ui::LauncherDialog>(
        imgui_drawer(), window(), std::move(options), graw::CheckGame,
        [this](const std::filesystem::path&) { OnPcSettingsClosed(); },
        [this]() {
          app_context().CallInUIThreadDeferred([this]() {
            settings_.reset();
            if (auto* w = window()) w->RequestClose();
          });
        });
    SetGuestInputBlocked(true);
    REXLOG_INFO("[graw] PC SETTINGS opened over the game");
  }

  void OnShutdown() override {
    graw::SetSettingsModel(nullptr, {});
    if (next_exe_.empty() || !REXCVAR_GET(graw_relaunch)) return;
    StartNext();
  }

 private:
  std::unique_ptr<rex::ui::LauncherDialog> settings_;  // test only: the SDK's overlay
  std::unique_ptr<rex::ui::SettingsModel> settings_model_;  // behind the game's own PC SETTINGS pages
  void StartNext() {
#if defined(_WIN32)
    // This program's own arguments, minus the hand-over ones, plus the hand-over for the next one.
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring cmd = L"\"" + (rex::filesystem::GetExecutableFolder() / next_exe_).wstring() + L"\"";
    auto quote = [](const std::wstring& a) {
      return a.find_first_of(L" \t\"") == std::wstring::npos ? a : L"\"" + a + L"\"";
    };
    for (int i = 1; i < argc; ++i) {
      std::wstring a = argv[i];
      if (a.rfind(L"--graw_launch_", 0) == 0 || a.rfind(L"--input_script=", 0) == 0) continue;
      // A path in --x=path with spaces: keep it one argument.
      const auto eq = a.find(L'=');
      if (eq != std::wstring::npos && a.find(L' ') != std::wstring::npos) {
        a = a.substr(0, eq + 1) + L"\"" + a.substr(eq + 1) + L"\"";
        cmd += L" " + a;
      } else {
        cmd += L" " + quote(a);
      }
    }
    LocalFree(argv);
    cmd += L" --graw_launch_flags=" + std::to_wstring(next_flags_);
    if (!next_data_file_.empty()) {
      cmd += L" \"--graw_launch_data=" + next_data_file_.wstring() + L"\"";
    }
    // A scripted test may give the next program its own input script.
    if (const std::string s = REXCVAR_GET(graw_launched_input_script); !s.empty()) {
      cmd += L" \"--input_script=" + std::filesystem::u8path(s).wstring() + L"\"";
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    const auto dir = rex::filesystem::GetExecutableFolder().wstring();
    if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
      REXLOG_INFO("[graw] started {} (pid {})", next_exe_, pi.dwProcessId);
      CloseHandle(pi.hThread);
      CloseHandle(pi.hProcess);
    } else {
      REXLOG_ERROR("[graw] could not start {}: error {}", next_exe_, GetLastError());
    }
#else
    // Linux: the same hand-over with fork + execv; our own arguments from /proc/self/cmdline, minus
    // the hand-over ones, plus the hand-over for the next program (its file name without .exe).
    std::string exe = next_exe_;
    if (exe.size() > 4 && exe.compare(exe.size() - 4, 4, ".exe") == 0) {
      exe.resize(exe.size() - 4);
    }
    const std::filesystem::path exe_path = rex::filesystem::GetExecutableFolder() / exe;
    std::vector<std::string> args;
    args.push_back(exe_path.string());
    {
      std::ifstream cmdline("/proc/self/cmdline", std::ios::binary);
      std::string all((std::istreambuf_iterator<char>(cmdline)), std::istreambuf_iterator<char>());
      size_t pos = 0;
      bool first = true;
      while (pos < all.size()) {
        size_t end = all.find('\0', pos);
        if (end == std::string::npos) end = all.size();
        std::string a = all.substr(pos, end - pos);
        pos = end + 1;
        if (first) {
          first = false;
          continue;
        }
        if (a.rfind("--graw_launch_", 0) == 0 || a.rfind("--input_script=", 0) == 0) continue;
        args.push_back(a);
      }
    }
    args.push_back("--graw_launch_flags=" + std::to_string(next_flags_));
    if (!next_data_file_.empty()) {
      args.push_back("--graw_launch_data=" + next_data_file_.string());
    }
    if (const std::string s = REXCVAR_GET(graw_launched_input_script); !s.empty()) {
      args.push_back("--input_script=" + s);
    }
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    const pid_t pid = fork();
    if (pid == 0) {
      execv(exe_path.c_str(), argv.data());
      _exit(127);
    } else if (pid > 0) {
      REXLOG_INFO("[graw] started {} (pid {})", exe, int(pid));
    } else {
      REXLOG_ERROR("[graw] could not start {}: fork failed", exe);
    }
#endif
  }

  std::filesystem::path user_data_root_, cache_root_, game_data_root_;
  std::string next_exe_;
  uint32_t next_flags_ = 0;
  std::vector<uint8_t> next_data_;
  std::filesystem::path next_data_file_;
};

}  // namespace graw
