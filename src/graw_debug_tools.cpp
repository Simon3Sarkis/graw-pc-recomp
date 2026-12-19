// Research commands for all three programs (test only): find text in guest memory, look at guest memory.

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

// graw_find_wide <text>: finds the text (UTF-16, big-endian) in guest memory and the words that point at
// it or up to 64 bytes before it (research: from a menu row's text to its objects). "a:<text>" looks for
// 8-bit text instead. Test only.
namespace {
void FindWide(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  if (!runtime || args.empty()) return;
  uint8_t* base = runtime->virtual_membase();
  // Big-endian UTF-16 (the PowerPC's order) and little-endian (data the game keeps as read from a PC-made
  // file); '_' for a space (one-token args).
  const std::string label(args);
  std::string needle, needle_le;
  if (args.substr(0, 2) == "a:") {  // "a:<text>": plain 8-bit text (e.g. a: MAGMA)
    for (char c : args.substr(2)) needle += (c == '_' ? ' ' : c);
    needle_le = needle;
    args = {};
  }
  for (char c : args) {
    const char ch = c == '_' ? ' ' : c;
    needle += '\0', needle += ch;
    needle_le += ch, needle_le += '\0';
  }
  std::vector<std::pair<uint32_t, uint32_t>> regions;  // committed, readable guest ranges
  for (uint64_t a = 0; a < 0x100000000ull;) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(base + a, &mbi, sizeof(mbi))) break;
    const uint64_t start = uint64_t(static_cast<uint8_t*>(mbi.BaseAddress) - base);
    const uint64_t end = std::min<uint64_t>(start + mbi.RegionSize, 0x100000000ull);
    if (mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && start < 0xE0000000ull)
      regions.emplace_back(uint32_t(start), uint32_t(end - start));
    a = end;
  }
  std::vector<uint32_t> hits;
  for (auto [s, n] : regions) {
    const std::string_view mem(reinterpret_cast<const char*>(base + s), n);
    for (const std::string& n2 : {needle, needle_le})
      for (size_t at = mem.find(n2); at != std::string_view::npos && hits.size() < 32; at = mem.find(n2, at + 2))
        hits.push_back(uint32_t(s + at));
  }
  std::sort(hits.begin(), hits.end());
  hits.erase(std::unique(hits.begin(), hits.end()), hits.end());
  REXLOG_INFO("[graw] find '{}': {} hits", label, hits.size());
  for (uint32_t h : hits) {
    std::string refs;
    int count = 0;
    for (auto [s, n] : regions) {
      for (uint32_t o = 0; o + 4 <= n && count < 12; o += 4) {
        const uint8_t* p = base + s + o;
        const uint32_t v = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
        if (v <= h && v + 64 >= h) refs += fmt::format(" {:08X}(->{:08X})", s + o, v), ++count;
      }
    }
    REXLOG_INFO("[graw]   {:08X} referenced by{}", h, refs);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_find_wide, FindWide, "GRAW/Debug",
                            "Find UTF-16 text in guest memory and the words pointing at it ('_' = space)");

// graw_peek <hex address>,<hex length>: logs guest virtual memory as hex words with text (test only).
namespace {
void Peek(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  const size_t comma = args.find(',');
  if (!runtime || comma == std::string_view::npos) return;
  const uint32_t address = uint32_t(std::stoul(std::string(args.substr(0, comma)), nullptr, 16)) & ~3u;
  const uint32_t length = std::min<uint32_t>(uint32_t(std::stoul(std::string(args.substr(comma + 1)), nullptr, 16)), 0x2000);
  uint8_t* base = runtime->virtual_membase();
  MEMORY_BASIC_INFORMATION mbi{};
  if (!VirtualQuery(base + address, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) {
    REXLOG_INFO("[peek] {:08X}: not mapped", address);
    return;
  }
  for (uint32_t o = 0; o < length; o += 32) {
    std::string hex, text;
    for (uint32_t i = 0; i < 32; i += 4) {
      const uint8_t* p = base + address + o + i;
      hex += fmt::format(" {:02X}{:02X}{:02X}{:02X}", p[0], p[1], p[2], p[3]);
      for (int k = 0; k < 4; ++k) text += (p[k] >= 32 && p[k] < 127) ? char(p[k]) : '.';
    }
    REXLOG_INFO("[peek] {:08X}:{}  {}", address + o, hex, text);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_peek, Peek, "GRAW/Debug", "Log guest memory: <hex address>,<hex length>");

// graw_dump <hex address>,<hex length>: writes guest virtual memory to graw_dump_<address>_<n>.bin in the
// current folder (test only; with readback_resolve, GPU results can be compared between runs).
namespace {
void Dump(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  const size_t comma = args.find(',');
  if (!runtime || comma == std::string_view::npos) return;
  const uint32_t address = uint32_t(std::stoul(std::string(args.substr(0, comma)), nullptr, 16));
  const uint32_t length = std::min<uint32_t>(uint32_t(std::stoul(std::string(args.substr(comma + 1)), nullptr, 16)), 0x4000000);
  uint8_t* base = runtime->virtual_membase();
  MEMORY_BASIC_INFORMATION mbi{};
  if (!VirtualQuery(base + address, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) {
    REXLOG_INFO("[dump] {:08X}: not mapped", address);
    return;
  }
  static int count = 0;
  const std::string name = fmt::format("graw_dump_{:08X}_{}.bin", address, count++);
  if (FILE* f = fopen(name.c_str(), "wb")) {
    fwrite(base + address, 1, length, f);
    fclose(f);
    char cwd[MAX_PATH] = {};
    GetCurrentDirectoryA(MAX_PATH, cwd);
    REXLOG_INFO("[dump] {:08X}+{:X} -> {}\\{}", address, length, cwd, name);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_dump, Dump, "GRAW/Debug", "Write guest memory to a file: <hex address>,<hex length>");
