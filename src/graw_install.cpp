// GRAW - setup: a small install window on the first start, as a PC game's setup (Windows).
//
// The owner's ask (2026-12-18): no configuration window before the game; the settings live in PC SETTINGS inside
// the game. The first start shows a small window (SDK rex/ui/native_setup.h, from Forza 3's port, as GRAW 2 uses
// it) that asks for the GRAW disc image or an extracted game folder and where to install. It checks the disc's
// three programs (default.xex, Yeti_Final_Xenon.exe, GR3Xenon_Release.exe) against the release this port was
// recompiled from (another game or version is refused before anything is copied), then: copies the port's
// files there (the three programs), extracts the disc into game\, prepares every shader (each installed program
// with --build_shaders: the campaign's, multiplayer's, then the front end's), makes the icon from the disc's
// own title thumbnail and the Start menu and desktop shortcuts, and ends with Play. setup.txt in the install
// folder marks it done; later starts go straight into the game. The window comes back when a port update needs
// part of the install redone (kSetupVersion), when no playable game is found, and, as a small "Updating shaders"
// window, when the graphics card or driver changed since the shaders were prepared (gpu.txt).
//
// Switches: graw_setup (false: never show it), graw_setup_force (tests: show it even with a game), graw_gpu_check,
// and the SDK's setup_* test switches (setup_test_choices, setup_shortcut_folder, setup_test_snap_dir).

#include "graw_install.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/system/xtypes.h>
#include <rex/ui/image_decode.h>
#include <rex/ui/native_setup.h>

#include "graw_launcher.h"

#if REX_PLATFORM_WIN32
#include <windows.h>
#include <shellapi.h>
#endif

REXCVAR_DEFINE_BOOL(graw_setup, true, "GRAW",
                    "Show the setup window (disc, install location, shortcuts) when no playable game is found, "
                    "and after an update that has to redo part of the install");
REXCVAR_DEFINE_BOOL(graw_setup_force, false, "GRAW/Debug",
                    "Tests: show the setup window even when a playable game is found");
REXCVAR_DEFINE_BOOL(graw_gpu_check, true, "GRAW",
                    "Installed copies: when the graphics card or driver changed since the shaders were prepared "
                    "(gpu.txt), prepare them again in a small window before the game starts");

namespace graw {

namespace fs = std::filesystem;
namespace setup = rex::ui::setup;

#if !REX_PLATFORM_WIN32

bool RunSetup(const fs::path&, bool, fs::path*) { return true; }
bool ApplyInstalledIcon(void*) { return false; }

#else

namespace {

// Raised when a port update needs part of the install done again (setup.txt holds the last one done).
constexpr int kSetupVersion = 1;
constexpr const char* kMarker = "setup.txt";
constexpr const char* kGpuFile = "gpu.txt";
constexpr const char* kIcon = "graw.ico";

// The dump this port was made from (config/supported-discs.json).
constexpr const char* kDiscName = "Tom Clancy's Ghost Recon - Advanced Warfighter.iso";
constexpr uint64_t kDiscSize = 7834892288ull;
constexpr const char* kDiscSha1 = "7B5CD0D7F6A0DA0DF8702890DB65B440C17D6A3D";

// The three programs, in the order their shaders are prepared (the campaign has the most: the .sdf's 154).
constexpr const char* kPrograms[] = {"graw_campaign.exe", "graw_mp.exe", "graw.exe"};

int ReadMarker(const fs::path& dir) {
  int version = 0;
  if (FILE* f = rex::filesystem::OpenFile(dir / kMarker, "rb")) {
    if (fscanf(f, "%d", &version) != 1) version = 0;
    fclose(f);
  }
  return version;
}

std::string WriteMarker(const fs::path& dir) {
  FILE* f = rex::filesystem::OpenFile(dir / kMarker, "wb");
  if (!f) return "Couldn't write setup.txt in the install folder.";
  fprintf(f, "%d\n", kSetupVersion);
  return fclose(f) == 0 ? std::string() : std::string("Couldn't write setup.txt in the install folder.");
}

std::string ReadGpuFile(const fs::path& dir) {
  std::string line;
  if (FILE* f = rex::filesystem::OpenFile(dir / kGpuFile, "rb")) {
    char buffer[512] = {};
    if (fgets(buffer, sizeof(buffer), f)) line = buffer;
    fclose(f);
  }
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
  return line;
}

// "<done> <total>" from a shader build's progress file (0 0 if none yet).
void ReadProgress(const fs::path& file, uint64_t* done, uint64_t* total) {
  *done = *total = 0;
  if (FILE* f = rex::filesystem::OpenFile(file, "rb")) {
    unsigned long long d = 0, t = 0;
    if (fscanf(f, "%llu %llu", &d, &t) == 2) {
      *done = d;
      *total = t;
    }
    fclose(f);
  }
}

// An installed copy keeps its saves, settings, logs and shaders in the install folder (graw_app.h: portable.txt).
void MakePortable(const fs::path& install) {
  std::error_code ec;
  if (!fs::exists(install / "portable.txt", ec)) {
    if (FILE* f = rex::filesystem::OpenFile(install / "portable.txt", "wb")) fclose(f);
  }
}

// Files of a disc image or an extracted game folder.
class GameReader {
 public:
  explicit GameReader(const fs::path& path) : path_(path) {
    std::error_code ec;
    folder_ = fs::is_directory(path, ec);
    if (!folder_) {
      device_ = std::make_unique<rex::filesystem::DiscImageDevice>("\\Device\\GrawSetup", path);
      if (!device_->Initialize()) device_.reset();
    }
  }
  bool Read(const std::string& name, std::vector<uint8_t>& out) {
    out.clear();
    if (folder_) {
      const fs::path p = path_ / name;
      FILE* f = rex::filesystem::OpenFile(p, "rb");
      if (!f) return false;
      std::error_code ec;
      out.resize(size_t(fs::file_size(p, ec)));
      out.resize(fread(out.data(), 1, out.size(), f));
      fclose(f);
      return true;
    }
    if (!device_) return false;
    rex::filesystem::Entry* entry = device_->ResolvePath(name);
    rex::filesystem::File* file = nullptr;
    if (!entry || XFAILED(entry->Open(0x80000000 /* GENERIC_READ */, &file)) || !file) return false;
    out.resize(entry->size());
    size_t got = 0;
    const bool ok = !XFAILED(file->ReadSync(std::span<uint8_t>(out), 0, &got)) && got == out.size();
    file->Destroy();
    return ok;
  }

 private:
  fs::path path_;
  bool folder_ = false;
  std::unique_ptr<rex::filesystem::DiscImageDevice> device_;
};

// The icon: the disc's title thumbnail (XContentThumbnail.png, what the console's dashboard shows; the same
// picture as default.xex's title image), read from the player's copy. Nothing of the game is shipped.
std::string MakeIconFromGame(const fs::path& game, const fs::path& ico) {
  GameReader reader(game);
  std::vector<uint8_t> png;
  if (!reader.Read("XContentThumbnail.png", png) || png.empty()) {
    return "The game's thumbnail (XContentThumbnail.png) can't be read.";
  }
  int w = 0, h = 0;
  const std::vector<uint8_t> rgba = rex::ui::DecodeImageRGBA(png.data(), png.size(), w, h);
  if (rgba.empty() || w <= 0 || h <= 0) return "The game's thumbnail can't be decoded.";
  if (!setup::WriteIcon(rgba, w, h, ico)) return "Couldn't write the icon (graw.ico).";
  return {};
}

// Compiling shaders: each installed program with --build_shaders (no window): it prepares the shaders it knows
// (the campaign's from the player's .sdf, the recorded pipelines) and builds them and their pipelines on all
// cores, into the install's shader store; the driver keeps its compiled code. Then the graphics card and driver
// the pipelines were built for go to gpu.txt.
setup::Step ShaderStep(const fs::path& install) {
  return {"Compiling shaders", 2.0, [=](setup::StepContext& ctx) {
            const fs::path progress = install / "setup_progress.txt";
            std::error_code ec;
            const size_t count = std::size(kPrograms);
            for (size_t i = 0; i < count; ++i) {
              const fs::path exe = install / kPrograms[i];
              const char* part = i == 0 ? "Campaign" : i == 1 ? "Multiplayer" : "Menus";
              fs::remove(progress, ec);
              ctx.Detail(fmt::format("{}: reading the game's shaders", part));
              const std::vector<std::string> args = {"--build_shaders=true",
                                                     "--shader_build_progress_file=" + rex::path_to_utf8(progress)};
              std::string error = setup::RunProgram(exe, args, install, ctx, [&]() {
                uint64_t done, total;
                ReadProgress(progress, &done, &total);
                if (!total) return;
                ctx.Progress((double(i) + double(done) / double(total)) / double(count));
                ctx.Detail(fmt::format("{}: {} of {} compiled", part, done, total));
              });
              if (!error.empty()) return error;
              ctx.Progress(double(i + 1) / double(count));
            }
            fs::remove(progress, ec);
            const std::string gpu = setup::GpuFingerprint();
            if (FILE* f = rex::filesystem::OpenFile(install / kGpuFile, "wb")) {
              fprintf(f, "%s\n", gpu.c_str());
              fclose(f);
            }
            REXLOG_INFO("Setup: shaders compiled for {}", gpu);
            return std::string();
          }};
}

std::vector<setup::Step> MakeSteps(const setup::Choices& c, const fs::path& exe_dir, bool update_only) {
  const fs::path install = c.install_dir;
  std::vector<setup::Step> steps;
  if (!update_only) {
    const fs::path disc = c.discs[0];
    // Again just before copying: the disc may have changed since it was picked.
    steps.push_back({"Checking the disc", 0.05, [=](setup::StepContext& ctx) {
                       ctx.Detail(rex::path_to_utf8(disc.filename()));
                       const auto check = CheckGame(disc);
                       ctx.Progress(1.0);
                       return check.ok ? std::string() : check.message;
                     }});
    steps.push_back({"Installing the game", 0.3, [=](setup::StepContext& ctx) {
                       std::error_code ec;
                       if (fs::equivalent(install, exe_dir, ec)) {  // in place: nothing to copy
                         MakePortable(install);
                         return std::string();
                       }
                       for (const char* exe : kPrograms) {
                         if (!fs::exists(exe_dir / exe, ec)) {
                           return fmt::format("{} isn't next to graw.exe: the port is incomplete.", exe);
                         }
                       }
                       // The port's files: the three programs, their settings and the SDK's libraries. Not the
                       // player's settings, logs, test or build files, nor a game folder in a build folder.
                       std::string error = setup::CopyFolder(
                           exe_dir, install, {},
                           {"graw.user.toml", "graw.ico", "setup.txt", "gpu.txt", "setup_progress.txt",
                            "portable.txt", "graw_launch_data.bin", "*.iso", "*.pdb", "*.ilk", "*.exp", "*.lib",
                            "*.bin", "*.part", "*.ninja", ".ninja_deps", ".ninja_log", "*.cmake", "*.rc", "*.in",
                            "*.pc", "*.lnk", "*.log", "CMakeCache.txt", "compile_commands.json"},
                           ctx);
                       if (!error.empty()) return error;
                       for (const char* exe : kPrograms) {
                         if (!fs::exists(install / exe, ec)) {
                           return fmt::format("{} isn't in the install folder.", exe);
                         }
                       }
                       MakePortable(install);
                       return std::string();
                     }});
    steps.push_back({"Installing the game", 6.0, [=](setup::StepContext& ctx) {
                       std::error_code ec;
                       // An extracted game folder is copied as it is; a disc image is extracted.
                       if (fs::is_directory(disc, ec)) return setup::CopyFolder(disc, install / "game", {"*"}, {}, ctx);
                       return setup::ExtractDiscImage(disc, install / "game", ctx);
                     }});
  }
  steps.push_back(ShaderStep(install));
  const bool desktop = c.desktop_shortcut, start_menu = c.start_menu_shortcut;
  steps.push_back({"Creating shortcuts", 0.2, [=](setup::StepContext& ctx) {
                     ctx.Detail("Icon");
                     const fs::path icon = install / kIcon;
                     std::string error = MakeIconFromGame(install / "game", icon);
                     if (!error.empty()) return error;
                     const fs::path exe = install / "graw.exe";
                     const std::string lnk = std::string(kGameName) + ".lnk";
                     if (start_menu) {
                       ctx.Detail("Start menu");
                       error = setup::MakeShortcut(setup::StartMenuFolder() / fs::u8path(lnk), exe, icon, kGameName);
                       if (!error.empty()) return error;
                     }
                     if (desktop) {
                       ctx.Detail("Desktop");
                       error = setup::MakeShortcut(setup::DesktopFolder() / fs::u8path(lnk), exe, icon, kGameName);
                       if (!error.empty()) return error;
                     }
                     ctx.Progress(1.0);
                     return WriteMarker(install);
                   }});
  return steps;
}

// Bytes of the game: a disc image's files, or an extracted folder's.
uint64_t GameBytes(const fs::path& game) {
  std::error_code ec;
  if (!fs::is_directory(game, ec)) return setup::DiscImageBytes(game);
  uint64_t bytes = 0;
  for (const auto& entry : fs::recursive_directory_iterator(game, ec)) {
    if (entry.is_regular_file(ec)) bytes += entry.file_size(ec);
  }
  return bytes;
}

// The disc check of the setup window: the game's three programs must be the version this port was recompiled
// from (CheckGame). The dump this port was tested with is told by its size (the owner's ISO); any other dump of
// the same version is accepted with a short note.
setup::DiscCheck CheckDisc(const fs::path& path) {
  const auto c = CheckGame(path);
  if (!c.ok) return {false, c.message, false};
  std::error_code ec;
  const bool folder = fs::is_directory(path, ec);
  if (!folder && fs::file_size(path, ec) == kDiscSize) return {true, c.message, false};
  return {true,
          folder ? "A game folder: the game's programs are the version this port was made from. Its other files "
                   "weren't compared with the tested dump."
                 : "Not the dump this port was tested with, but the game's programs are the version it was made "
                   "from: it should work.",
          true};
}

bool StartInstalled(const fs::path& install) {
  const fs::path exe = install / "graw.exe";
  std::wstring cmd = L"\"" + exe.wstring() + L"\"";
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, install.c_str(), &si, &pi)) {
    REXLOG_ERROR("Setup: couldn't start {} ({})", rex::path_to_utf8(exe), GetLastError());
    return false;
  }
  REXLOG_INFO("Setup: started the installed game (pid {})", pi.dwProcessId);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

// Started by the campaign or multiplayer program (back to the menus): that start already went through here.
bool IsHandOver() {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  bool found = false;
  for (int i = 1; i < argc && !found; ++i) found = std::wstring_view(argv[i]).rfind(L"--graw_launch_", 0) == 0;
  LocalFree(argv);
  return found;
}

}  // namespace

bool ApplyInstalledIcon(void* native_window_handle) {
  const fs::path ico = rex::filesystem::GetExecutableFolder() / kIcon;
  std::error_code ec;
  if (!native_window_handle || !fs::exists(ico, ec)) return false;
  setup::ApplyWindowIcon(native_window_handle, ico);
  return true;
}

bool RunSetup(const fs::path& exe_dir, bool scripted, fs::path* game_path) {
  const bool test = !rex::cvar::GetFlagByName("setup_test_choices").empty();
  if (!REXCVAR_GET(graw_setup) || rex::cvar::GetFlagByName("build_shaders") == "true" || IsHandOver()) {
    return true;
  }
  const bool playable = CheckGame(*game_path).ok;
  const int marker = ReadMarker(exe_dir);
  // An installed copy (scripted runs too): a new graphics card or driver gets its pipelines before play.
  if (playable && marker >= kSetupVersion && !test && !REXCVAR_GET(graw_setup_force)) {
    if (!REXCVAR_GET(graw_gpu_check)) return true;
    const std::string gpu = setup::GpuFingerprint();
    const std::string saved = ReadGpuFile(exe_dir);
    if (gpu.empty() || gpu == saved) return true;
    REXLOG_INFO("Setup: graphics card or driver changed ({} -> {}): updating the shaders",
                saved.empty() ? std::string("none saved") : saved, gpu);
    setup::Options update;
    update.game_name = kGameName;
    update.window_title = kGameName;
    update.intro = "Updating shaders for your new graphics driver.";
    update.run_at_once = true;
    update.play_when_done = true;
    update.preset.install_dir = exe_dir;
    update.window_icon = exe_dir / kIcon;
    update.make_steps = [exe_dir](const setup::Choices&) {
      return std::vector<setup::Step>{ShaderStep(exe_dir)};
    };
    return setup::Run(update, nullptr) != setup::Outcome::kClosed;
  }
  if (scripted && !test) return true;
  const bool update = playable && marker > 0 && marker < kSetupVersion;
  if (playable && !update && !REXCVAR_GET(graw_setup_force) && !test) return true;

  setup::Options options;
  options.game_name = kGameName;
  options.intro = "Installs the game from your own disc image or extracted game folder. They are only read.";
  setup::DiscSlot slot{"Game disc", kDiscName, kDiscSize, kDiscSha1, false, ""};
  slot.allow_folder = true;  // a disc image, or a folder already extracted from one
  options.discs.push_back(slot);
  options.check_disc = [](size_t, const fs::path& p) { return CheckDisc(p); };
  options.disc_icon = [](size_t, const fs::path& p) -> fs::path {
    wchar_t temp[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, temp)) return {};
    const fs::path ico = fs::path(temp) / L"graw_setup.ico";
    return MakeIconFromGame(p, ico).empty() ? ico : fs::path();
  };
  options.window_icon = exe_dir / kIcon;
  options.space_needed = [](const setup::Choices& c) {
    uint64_t bytes = uint64_t(1536) << 20;  // the programs, shaders, saves, logs
    if (!c.discs.empty() && !c.discs[0].empty()) bytes += GameBytes(c.discs[0]);
    return bytes;
  };
  // Under RecompLauncher (DEVELOPERS.md "Where your game writes"): the game goes into this folder, the programs
  // are never copied anywhere and no shortcuts are made (the launcher has its own).
  const bool launcher = UnderRecompLauncher();
  options.make_steps = [exe_dir, update, launcher](const setup::Choices& chosen) {
    setup::Choices c = chosen;
    if (launcher) {
      c.install_dir = exe_dir;
      c.desktop_shortcut = c.start_menu_shortcut = false;
    }
    return MakeSteps(c, exe_dir, update);
  };
  options.done_text =
      "Start it from the Start menu or the desktop. Your disc image isn't needed any more. The options are in "
      "PC SETTINGS in the game's main menu and pause menus.";
  options.preset.discs.resize(1);
  if (launcher) {
    options.preset.install_dir = exe_dir;
    options.preset.desktop_shortcut = false;
    options.preset.start_menu_shortcut = false;
    options.done_text =
        "Your disc image isn't needed any more. The options are in PC SETTINGS in the game's main menu and pause "
        "menus.";
  }
  if (update) {
    options.run_at_once = true;
    options.preset.install_dir = exe_dir;
    options.preset.desktop_shortcut = false;  // kept as they are
    options.preset.start_menu_shortcut = false;
    options.intro = "Updating the install for this version of the port.";
  } else {
    if (marker > 0) options.preset.install_dir = exe_dir;  // run again where it is installed (repair)
    // A disc image next to the program, or the one in the settings, is filled in.
    if (game_path->extension() == ".iso") options.preset.discs[0] = *game_path;
  }

  setup::Choices chosen;
  switch (setup::Run(options, &chosen)) {
    case setup::Outcome::kUnavailable:
      return playable;
    case setup::Outcome::kClosed:
      return false;
    case setup::Outcome::kPlay:
      break;
  }
  std::error_code ec;
  if (launcher || fs::equivalent(chosen.install_dir, exe_dir, ec)) {
    if (!update) *game_path = exe_dir / "game";
    return true;
  }
  StartInstalled(chosen.install_dir);
  return false;
}

#endif

}  // namespace graw
