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
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/kernel/xam/module.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/windowed_app_context.h>

#include "graw_shader_prep.h"

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#endif

REXCVAR_DECLARE(std::string, graw_launch_data);
REXCVAR_DECLARE(int32_t, graw_launch_flags);
REXCVAR_DECLARE(std::string, graw_launched_input_script);
REXCVAR_DECLARE(bool, graw_relaunch);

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

class GrawApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<GrawApp>(new GrawApp(ctx, GRAW_APP_NAME, GRAW_IMAGE_CONFIG));
  }

 protected:
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (paths.game_data_root.empty() && std::filesystem::is_directory(exe_dir / "game")) {
      paths.game_data_root = exe_dir / "game";
    }
    user_data_root_ = paths.user_data_root;
    cache_root_ = paths.cache_root;
    game_data_root_ = paths.game_data_root;
  }

  void OnLoadXexImage(std::string& xex_image) override { xex_image = GRAW_IMAGE_PATH; }

  // Launch data handed over by the other program (written by it just before it ended).
  void OnPreLaunchModule() override {
    // Shaders and pipelines from the recipe, before the shader cache loads (graw_shader_prep.cpp).
    graw::PrepareShaders(runtime(), cache_root_);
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

  void OnShutdown() override {
    if (next_exe_.empty() || !REXCVAR_GET(graw_relaunch)) return;
    StartNext();
  }

 private:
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
#endif
  }

  std::filesystem::path user_data_root_, cache_root_, game_data_root_;
  std::string next_exe_;
  uint32_t next_flags_ = 0;
  std::vector<uint8_t> next_data_;
  std::filesystem::path next_data_file_;
};

}  // namespace graw
