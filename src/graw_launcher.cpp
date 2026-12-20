// GRAW - where the game is, the player's settings file, and the disc check (used by the setup window,
// graw_install.cpp). The settings go to graw.user.toml next to the exe, read by all three programs. GRAW has
// three recompiled programs on the disc, and all three must be the ones this port was made from
// (config/supported-discs.json). Other discs are refused.

#include "graw_launcher.h"
#include "graw_pc_menu.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <span>
#include <string_view>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/input/active_device.h>
#include <rex/logging.h>
#include <rex/system/xtypes.h>

#include "../third_party/rexglue-sdk/thirdparty/crypto/TinySHA1.hpp"

#if defined(_WIN32)
#include <windows.h>
#endif

namespace graw {

namespace {

// The supported disc (config/supported-discs.json): each program's size and SHA-1. Keep in step.
struct Program {
  const char* name;
  uint64_t size;
  const char* sha1;
};
constexpr Program kPrograms[] = {
    {"default.xex", 8826880, "09619B6967B086F9EB7B0D48DFFDB14142AE4FAA"},
    {"Yeti_Final_Xenon.exe", 6922240, "5243428702092FA5A99A9EE5E1542AD71B003245"},
    {"GR3Xenon_Release.exe", 8826880, "C8007F5DA2D20E4CB141E762D7B962C722325B89"},
};
constexpr uint32_t kTitleId = 0x555307D5;

std::string Sha1Hex(std::span<const uint8_t> data) {
  sha1::SHA1 sha;
  sha.processBytes(data.data(), data.size());
  uint8_t digest[20];
  sha.finalize(digest);
  std::string hex;
  for (uint8_t b : digest) {
    hex += fmt::format("{:02X}", b);
  }
  return hex;
}

uint32_t ReadBe32(const std::vector<uint8_t>& d, size_t at) {
  return at + 4 <= d.size() ? uint32_t(d[at]) << 24 | uint32_t(d[at + 1]) << 16 | uint32_t(d[at + 2]) << 8 |
                                  uint32_t(d[at + 3])
                            : 0;
}

// Title ID and version from the XEX2 execution info header (key 0x00040006); 0 if absent.
void ReadExecutionInfo(const std::vector<uint8_t>& xex, uint32_t& title_id, uint32_t& version) {
  title_id = version = 0;
  const uint32_t count = ReadBe32(xex, 0x14);
  for (uint32_t i = 0; i < count && i < 64; ++i) {
    const size_t entry = 0x18 + size_t(i) * 8;
    if (ReadBe32(xex, entry) == 0x00040006) {
      const size_t info = ReadBe32(xex, entry + 4);
      version = ReadBe32(xex, info + 4);
      title_id = ReadBe32(xex, info + 12);
      return;
    }
  }
}

// Checks the three programs read by `read` (name -> bytes; empty if missing).
template <typename Read>
rex::ui::LauncherDialog::GameCheck CheckPrograms(Read read) {
  std::vector<uint8_t> xex = read(kPrograms[0].name);
  if (xex.size() < 4 || std::memcmp(xex.data(), "XEX2", 4) != 0) {
    return {false, fmt::format("This isn't {} for Xbox 360: it has no default.xex. It can't be installed.",
                               kGameName)};
  }
  uint32_t title_id, version;
  ReadExecutionInfo(xex, title_id, version);
  if (title_id != kTitleId) {
    REXLOG_WARN("Game check: not GRAW: title {:08X}", title_id);
    return {false, fmt::format("This isn't {} for Xbox 360 (title ID {:08X} is another game). It can't be "
                               "installed.",
                               kGameName, title_id)};
  }
  for (const Program& p : kPrograms) {
    std::vector<uint8_t> data = &p == &kPrograms[0] ? std::move(xex) : read(p.name);
    const std::string sha1 = data.empty() ? std::string() : Sha1Hex(data);
    if (data.size() != p.size || sha1 != p.sha1) {
      // Logged so a report says which disc it was.
      REXLOG_WARN("Game check: unsupported disc: {} {} bytes, SHA-1 {} (version {:08X})", p.name, data.size(),
                  sha1, version);
      return {false, fmt::format("This isn't {} version 0.0.0.1, the version this port was made from (its {} "
                                 "differs). It can't be installed.",
                                 kGameName, p.name)};
    }
  }
  return {true, "Ready: Ghost Recon Advanced Warfighter (Xbox 360), the disc this port was made and tested "
                "with."};
}

std::vector<uint8_t> ReadHostFile(const std::filesystem::path& path) {
  std::vector<uint8_t> data;
  std::error_code ec;
  if (FILE* f = rex::filesystem::OpenFile(path, "rb")) {
    data.resize(size_t(std::filesystem::file_size(path, ec)));
    data.resize(std::fread(data.data(), 1, data.size(), f));
    std::fclose(f);
  }
  return data;
}

}  // namespace

namespace {
std::string g_display_defaults_note;  // logged by LogDisplayDefaults (the log isn't up yet at the start)
}

void LogDisplayDefaults() {
  REXLOG_INFO("[graw] internal resolution {}x ({})", REXCVAR_QUERY(int32_t, draw_resolution_scale_x),
              g_display_defaults_note.empty() ? std::string("chosen in PC SETTINGS or given")
                                              : g_display_defaults_note);
}

void ApplyDisplayDefaults(const std::filesystem::path& user_settings) {
#if defined(_WIN32)
  if (FILE* f = rex::filesystem::OpenFile(user_settings, "rb")) {
    std::string text;
    char buffer[4096];
    for (size_t n; (n = std::fread(buffer, 1, sizeof(buffer), f)) > 0;) text.append(buffer, n);
    std::fclose(f);
    if (text.find("draw_resolution_scale_x") != std::string::npos) return;
  }
  // The primary display's mode in pixels (not DPI-scaled).
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  if (!EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) || !mode.dmPelsHeight) return;
  const int scale = std::clamp(int(std::ceil(double(mode.dmPelsHeight) / 720.0 - 0.15)), 1, 4);
  // A GPU plugin cvar, registered after this: given as a command-line value, which waits for it (a plain set
  // was lost: run inst1). A scale on the real command line wins.
  if (std::wstring_view(GetCommandLineW()).find(L"draw_resolution_scale") != std::wstring_view::npos) return;
  g_display_defaults_note =
      fmt::format("matches the {}x{} display; not chosen in PC SETTINGS yet", mode.dmPelsWidth, mode.dmPelsHeight);
  rex::cvar::SetFlagFromCommandLine("draw_resolution_scale_x", std::to_string(scale));
  rex::cvar::SetFlagFromCommandLine("draw_resolution_scale_y", std::to_string(scale));
#else
  (void)user_settings;
#endif
}

// Where the player's settings and (Linux) the logs go: beside the exe on Windows; on Linux RECOMPLAUNCHER_DATA,
// else beside the program with portable.txt, else ~/.local/share/graw (an unpacked AppImage's usr/bin is
// replaced by every update, and a mounted one is read only).
std::filesystem::path WritableFolder() {
  const auto exe_dir = rex::filesystem::GetExecutableFolder();
#ifdef _WIN32
  return exe_dir;
#else
  if (auto data = RecompLauncherData(); !data.empty()) return data;
  std::error_code ec;
  if (std::filesystem::exists(exe_dir / "portable.txt", ec)) return exe_dir;
  return rex::filesystem::GetUserFolder() / "graw";
#endif
}

std::filesystem::path UserSettingsPath() {
  return WritableFolder() / "graw.user.toml";
}

void PlaceLinuxLogs() {
#ifndef _WIN32
  const auto dir = WritableFolder();
  if (dir == rex::filesystem::GetExecutableFolder() || !rex::cvar::Query<std::string>("log_file").empty()) {
    return;  // portable: the SDK's logs/ beside the program
  }
  std::error_code ec;
  std::filesystem::create_directories(dir / "logs", ec);
  rex::cvar::SetFlagFromCommandLine("log_file", rex::path_to_utf8(dir / "logs" / "graw.log"));
#endif
}

bool IsScriptedRun() { return !rex::cvar::Query<std::string>("input_script").empty(); }

std::filesystem::path FindGame(const std::filesystem::path& exe_dir) {
  // 1. The command line or the player's settings file.
  std::filesystem::path configured = rex::cvar::Query<std::string>("game_data_root");
  if (!configured.empty()) {
    return configured.is_relative() ? exe_dir / configured : configured;
  }
  std::error_code ec;
  // 2. An extracted game folder next to the exe.
  if (std::filesystem::is_regular_file(exe_dir / "game" / "default.xex", ec)) {
    return exe_dir / "game";
  }
  // 3. A disc image next to the exe (the first one in name order).
  std::vector<std::filesystem::path> isos;
  for (const auto& entry : std::filesystem::directory_iterator(exe_dir, ec)) {
    auto ext = entry.path().extension().string();
    for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".iso" && entry.is_regular_file(ec)) {
      isos.push_back(entry.path());
    }
  }
  std::sort(isos.begin(), isos.end());
  return isos.empty() ? std::filesystem::path() : isos.front();
}

rex::ui::LauncherDialog::GameCheck CheckGame(const std::filesystem::path& path) {
  std::error_code ec;
  if (path.empty() || !std::filesystem::exists(path, ec)) {
    return {false, fmt::format("Select your {} (Xbox 360) disc image (.iso), or the folder it was extracted to.",
                               kGameName)};
  }
  if (std::filesystem::is_directory(path, ec)) {
    if (!std::filesystem::is_regular_file(path / "default.xex", ec)) {
      return {false,
              "This folder has no default.xex. Select the folder the game was extracted to, or the disc "
              "image."};
    }
    return CheckPrograms([&](const char* name) { return ReadHostFile(path / name); });
  }
  rex::filesystem::DiscImageDevice device("\\Device\\LauncherCheck", path);
  if (!device.Initialize()) {
    return {false, "This file isn't an Xbox 360 game disc image."};
  }
  return CheckPrograms([&](const char* name) {
    std::vector<uint8_t> data;
    rex::filesystem::Entry* entry = device.ResolvePath(name);
    rex::filesystem::File* file = nullptr;
    if (!entry || XFAILED(entry->Open(0x80000000 /* GENERIC_READ */, &file)) || !file) {
      return data;
    }
    data.resize(entry->size());
    size_t read = 0;
    if (XFAILED(file->ReadSync(std::span<uint8_t>(data), 0, &read))) {
      read = 0;
    }
    data.resize(read);
    file->Destroy();
    return data;
  });
}

}  // namespace graw

// Exit Game (graw_pc_menu.cpp): how the app closes the game, set by the app.
namespace graw {
namespace {
std::function<void()> g_exit_handler;
std::mutex g_exit_mutex;
}  // namespace

void SetExitHandler(std::function<void()> handler) {
  std::lock_guard<std::mutex> lock(g_exit_mutex);
  g_exit_handler = std::move(handler);
}

void RequestExit() {
  std::lock_guard<std::mutex> lock(g_exit_mutex);
  REXLOG_INFO("[graw] Exit Game: closing");
  if (g_exit_handler) g_exit_handler();
}

namespace {
std::function<void()> g_pc_settings_handler;
}  // namespace

void SetPcSettingsHandler(std::function<void()> handler) {
  std::lock_guard<std::mutex> lock(g_exit_mutex);
  g_pc_settings_handler = std::move(handler);
}

void RequestPcSettings() {
  std::lock_guard<std::mutex> lock(g_exit_mutex);
  REXLOG_INFO("[graw] PC Settings: opening");
  if (g_pc_settings_handler) g_pc_settings_handler();
}
// ---- RecompLauncher ----

namespace {

std::wstring LauncherEnv(const wchar_t* name) {
#if defined(_WIN32)
  std::vector<wchar_t> buffer(32768);
  const DWORD n = GetEnvironmentVariableW(name, buffer.data(), DWORD(buffer.size()));
  return n && n < buffer.size() ? std::wstring(buffer.data(), n) : std::wstring();
#else
  const char* v = std::getenv(std::filesystem::path(name).string().c_str());
  return v ? std::filesystem::path(v).wstring() : std::wstring();
#endif
}

}  // namespace

bool UnderRecompLauncher() { return LauncherEnv(L"RECOMPLAUNCHER") == L"1"; }

std::filesystem::path RecompLauncherData() {
  const std::wstring data = LauncherEnv(L"RECOMPLAUNCHER_DATA");
  return data.empty() ? std::filesystem::path() : std::filesystem::path(data);
}

void KeepRecompLauncherSession() {
#if defined(_WIN32)
  // GRAW_LAUNCHER_CHAIN: set for the child, so it and every program it hands over to play instead.
  if (!UnderRecompLauncher() || !LauncherEnv(L"GRAW_LAUNCHER_CHAIN").empty()) return;
  SetEnvironmentVariableW(L"GRAW_LAUNCHER_CHAIN", L"1");
  wchar_t exe[MAX_PATH * 4] = {};
  if (!GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe)))) return;
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  HANDLE port = job ? CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1) : nullptr;
  JOBOBJECT_ASSOCIATE_COMPLETION_PORT link{};
  link.CompletionKey = job;
  link.CompletionPort = port;
  bool in_job = port && SetInformationJobObject(job, JobObjectAssociateCompletionPortInformation, &link, sizeof(link));
  const std::wstring line = GetCommandLineW();
  std::vector<wchar_t> cmd(line.begin(), line.end());
  cmd.push_back(0);
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) {
    return;  // play in this program, as without the launcher
  }
  if (in_job && !AssignProcessToJobObject(job, pi.hProcess)) in_job = false;
  ResumeThread(pi.hThread);
  CloseHandle(pi.hThread);
  DWORD last = 0;
  if (!in_job) {  // no job: wait for the child only
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &last);
    std::exit(int(last));
  }
  // Every program of the chain is in the job (a child's children join it): note each one's exit code; the
  // job empty, the last one's is the session's.
  std::map<DWORD, HANDLE> programs{{pi.dwProcessId, pi.hProcess}};
  for (;;) {
    DWORD message = 0;
    ULONG_PTR key = 0;
    LPOVERLAPPED overlapped = nullptr;
    if (!GetQueuedCompletionStatus(port, &message, &key, &overlapped, INFINITE)) break;
    const DWORD pid = DWORD(reinterpret_cast<uintptr_t>(overlapped));
    if (message == JOB_OBJECT_MSG_NEW_PROCESS) {
      if (!programs.count(pid)) {
        if (HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) programs[pid] = h;
      }
    } else if (message == JOB_OBJECT_MSG_EXIT_PROCESS || message == JOB_OBJECT_MSG_ABNORMAL_EXIT_PROCESS) {
      if (auto it = programs.find(pid); it != programs.end()) {
        DWORD code = 0;
        if (GetExitCodeProcess(it->second, &code)) last = code;
        CloseHandle(it->second);
        programs.erase(it);
      }
    } else if (message == JOB_OBJECT_MSG_ACTIVE_PROCESS_ZERO) {
      break;
    }
  }
  for (const auto& [pid, h] : programs) {  // exit messages still queued: the codes are there
    DWORD code = 0;
    if (GetExitCodeProcess(h, &code) && code != STILL_ACTIVE && code != 0) last = code;
  }
  std::exit(int(last));
#endif
}

void ApplyRecompLauncherWindow() {
  if (UnderRecompLauncher() && LauncherEnv(L"RECOMPLAUNCHER_MODE") == L"bigpicture") {
    rex::cvar::SetFlagByName("fullscreen", "true");
  }
}

void ApplyRecompLauncherPad() {
  if (!UnderRecompLauncher() || rex::cvar::GetFlagByName("input_prompts") != "auto") return;
  const std::wstring pad = LauncherEnv(L"RECOMPLAUNCHER_PAD");
  if (pad == L"playstation") rex::input::NoteInputUsed(rex::input::InputFamily::kPlayStation);
  if (pad == L"xbox") rex::input::NoteInputUsed(rex::input::InputFamily::kXbox);
}


}  // namespace graw
