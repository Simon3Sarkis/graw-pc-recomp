// Research commands for all three programs (test only): find text in guest memory, look at guest memory.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <rex/memory/utils.h>
static inline uint32_t _byteswap_ulong(uint32_t v) { return __builtin_bswap32(v); }
static inline uint16_t _byteswap_ushort(uint16_t v) { return __builtin_bswap16(v); }
#endif

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

namespace {
// Walks the guest-memory regions in [lo, hi) and calls f(start, end, readable) for each: the host's
// VirtualQuery on Windows, rex::memory::QueryProtect (/proc/self/maps) on Linux.
// Whether the guest pages at address are mapped and readable for length bytes.
bool GuestReadable(uint8_t* base, uint32_t address, uint32_t length) {
#if defined(_WIN32)
  MEMORY_BASIC_INFORMATION mbi{};
  return VirtualQuery(base + address, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT &&
         !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD));
#else
  size_t n = 0;
  rex::memory::PageAccess a = rex::memory::PageAccess::kNoAccess;
  if (!rex::memory::QueryProtect(base + address, n, a)) return false;
  return a != rex::memory::PageAccess::kNoAccess && n >= length;
#endif
}

template <typename F>
void ForEachGuestRegion(uint8_t* base, uint64_t lo, uint64_t hi, F&& f) {
  for (uint64_t a = lo; a < hi;) {
    uint64_t start = a, end = a;
    bool readable = false;
#if defined(_WIN32)
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(base + a, &mbi, sizeof(mbi))) break;
    start = uint64_t(static_cast<uint8_t*>(mbi.BaseAddress) - base);
    end = std::min<uint64_t>(start + mbi.RegionSize, hi);
    readable = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD));
#else
    size_t length = 0;
    rex::memory::PageAccess access = rex::memory::PageAccess::kNoAccess;
    if (!rex::memory::QueryProtect(base + a, length, access) || !length) break;
    start = a;
    end = std::min<uint64_t>(a + length, hi);
    readable = access != rex::memory::PageAccess::kNoAccess;
#endif
    if (end <= a) break;
    f(start, end, readable);
    a = end;
  }
}
}  // namespace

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
  ForEachGuestRegion(base, 0, 0x100000000ull, [&](uint64_t start, uint64_t end, bool readable) {
    if (readable && start < 0xE0000000ull)
      regions.emplace_back(uint32_t(start), uint32_t(end - start));
  });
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
    std::string around;
    for (uint32_t q = h >= 16 ? h - 16 : 0; q < h + 32; ++q) around += fmt::format("{:02X}", base[q]);
    REXLOG_INFO("[graw]   {:08X} [-16..+32] {} referenced by{}", h, around, refs);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_find_wide, FindWide, "GRAW/Debug",
                            "Find UTF-16 text in guest memory and the words pointing at it ('_' = space)");

// graw_find_floats <a>[,<b>[,<window bytes>]]: finds big-endian floats near a (relative 1e-4), and with b only
// where b is within the window around it; logs each hit with the 16 floats around it (research: the
// camera's FOV / aspect pair for Hor+, NOTES 50). Test only.
namespace {
void FindFloats(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  if (!runtime || args.empty()) return;
  std::vector<double> v;
  std::string text(args);
  for (size_t at = 0; at <= text.size();) {
    const size_t comma = std::min(text.find(',', at), text.size());
    try { v.push_back(std::stod(text.substr(at, comma - at))); } catch (...) { return; }
    at = comma + 1;
  }
  const double a = v[0];
  const bool pair = v.size() > 1;
  const double b = pair ? v[1] : 0.0;
  const uint32_t window = v.size() > 2 ? uint32_t(v[2]) : 32;
  // A fourth number n >= 0: the n-th hit gets the SDK's write watch (debug_watch_guest_file), 4 bytes.
  const int arm = v.size() > 3 ? int(v[3]) : -1;
  // A fifth number: start the search there (e.g. 0xBF100000, past the GPU ring's copies).
  const uint64_t from = v.size() > 4 ? uint64_t(v[4]) : 0;
  uint32_t armed_at = 0;
  uint8_t* base = runtime->virtual_membase();
  auto read = [&](uint32_t addr) {
    const uint8_t* p = base + addr;
    const uint32_t bits = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    float f;
    std::memcpy(&f, &bits, 4);
    return double(f);
  };
  auto close_to = [](double x, double y) { return x == x && std::abs(x - y) <= 1e-4 * std::abs(y); };
  int hits = 0;
  ForEachGuestRegion(base, from, 0x100000000ull, [&](uint64_t start, uint64_t end, bool readable) {
    if (hits >= 40) return;
    if (!readable || start >= 0xE0000000ull) return;
    for (uint64_t o = std::max<uint64_t>(start, from & ~3ull); o + 4 <= end && hits < 40; o += 4) {
      if (!close_to(read(uint32_t(o)), a)) continue;
      if (pair) {
        bool found = false;
        for (int64_t d = -int64_t(window); d <= int64_t(window) && !found; d += 4) {
          const int64_t q = int64_t(o) + d;
          found = d != 0 && q >= int64_t(start) && q + 4 <= int64_t(end) && close_to(read(uint32_t(q)), b);
        }
        if (!found) continue;
      }
      std::string around;
      for (int64_t q = int64_t(o) - 32; q < int64_t(o) + 32; q += 4)
        if (q >= int64_t(start) && q + 4 <= int64_t(end)) around += fmt::format(" {:.5g}", read(uint32_t(q)));
      REXLOG_INFO("[graw] floats {} at {:08X}: [-32..+32]{}", text, uint32_t(o), around);
      if (hits == arm) armed_at = uint32_t(o);
      ++hits;
    }
  });
  REXLOG_INFO("[graw] floats {}: {} hits{}", text, hits, hits >= 40 ? " (first 40)" : "");
  const std::string file = rex::cvar::Query<std::string>("debug_watch_guest_file");
  if (armed_at && !file.empty()) {
    if (FILE* f = std::fopen(file.c_str(), "wb")) {
      // Only the writes that leave the value found there (a ring rewritten by other data, as the GPU's).
      const uint8_t* q = base + armed_at;
      const uint32_t bits = uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3];
      const std::string watch = fmt::format("{:08X}:4={:08X}", armed_at, bits);
      std::fwrite(watch.data(), 1, watch.size(), f);
      std::fclose(f);
      REXLOG_INFO("[graw] floats: write watch armed on {}", watch);
    }
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_find_floats, FindFloats, "GRAW/Debug",
                            "Find guest floats near a, with b within the window: <a>[,<b>[,<window bytes>[,<arm n>]]]");

// graw_arm_pitch_watch [n]: the campaign camera's pitch angle for the mouse camera (NOTES 49). The sound listener's
// copy at 0x826514A8 holds the front vector's height (the sine of the pitch, by the listener reading, NOTES 49); the angle
// itself is the heap float equal to asin of it (as GRAW 2 found its own, its NOTES 33). After a look up
// or down of 10 degrees or more, this finds those floats (0x40000000-0x80000000), logs them, and writes the n-th
// (default 0) as "ADDR:4" into the SDK's debug_watch_guest_file, which moves the write watch there. Test only.
namespace {
void ArmPitchWatch(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  if (!runtime) return;
  uint8_t* base = runtime->virtual_membase();
  auto read = [&](uint64_t addr) {
    const uint8_t* p = base + addr;
    const uint32_t bits = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    float f;
    std::memcpy(&f, &bits, 4);
    return double(f);
  };
  const double sine = read(0x826514A8);
  const double angle = std::asin(std::clamp(sine, -1.0, 1.0));
  // "find": remember every candidate (up to 4096), arm nothing. "track": keep the remembered ones that moved to
  // the new angle (after another look) and arm the first. A number n: candidates now, arm the n-th.
  static std::vector<std::pair<uint32_t, double>> remembered;  // address, scale (angle * scale = the float)
  const bool find_only = args == "find", track = args == "track";
  const int pick = args.empty() || find_only || track ? 0 : std::atoi(std::string(args).c_str());
  if (std::abs(angle) < 0.15) {
    REXLOG_INFO("[graw] pitch watch: listener height {:.4f} too small to tell the angle from its sine", sine);
    return;
  }
  std::vector<uint32_t> found;
  const size_t cap = find_only ? 4096 : 24;
  // The float may be the angle, its negative, or either in degrees.
  static const double kScales[4] = {1.0, -1.0, 57.29577951308232, -57.29577951308232};
  std::vector<double> scales;
  if (track) {
    for (auto [a, k] : remembered)
      if (std::abs(read(a) - angle * k) < 3e-4 * std::abs(k)) found.push_back(a), scales.push_back(k);
    REXLOG_INFO("[graw] pitch watch: {} of {} remembered followed the look", found.size(), remembered.size());
  }
  if (!track) {
    ForEachGuestRegion(base, 0x40000000ull, 0x80000000ull, [&](uint64_t start, uint64_t end, bool readable) {
      if (!readable || found.size() >= cap) return;
      for (uint64_t o = std::max<uint64_t>(start, 0x40000000ull); o + 4 <= end && found.size() < cap; o += 4) {
        const double v = read(o);
        if (v != v) continue;
        for (double k : kScales) {
          if (std::abs(v - angle * k) < 3e-4 * std::abs(k) && std::abs(std::abs(v) - std::abs(sine)) > 1e-3) {
            found.push_back(uint32_t(o));
            scales.push_back(k);
            break;
          }
        }
      }
    });
  }
  REXLOG_INFO("[graw] pitch watch: listener height {:.4f}, angle {:.4f}: {} candidates", sine, angle, found.size());
  if (find_only) {
    remembered.clear();
    for (size_t k = 0; k < found.size(); ++k) remembered.emplace_back(found[k], scales[k]);
    return;
  }
  for (size_t k = 0; k < found.size() && k < 24; ++k) {
    const uint32_t a = found[k];
    std::string around;
    for (int d = -16; d <= 16; d += 4) around += fmt::format(" {:.4g}", read(a + d));
    REXLOG_INFO("[graw]   {:08X} (angle x {:.4g}): [-16..+16]{}", a, scales[k], around);
  }
  const std::string file = rex::cvar::Query<std::string>("debug_watch_guest_file");
  if (found.empty() || file.empty() || pick < 0 || pick >= int(found.size())) return;
  if (FILE* f = std::fopen(file.c_str(), "wb")) {
    const std::string text = fmt::format("{:08X}:4", found[size_t(pick)]);
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    REXLOG_INFO("[graw] pitch watch: armed {} via {}", text, file);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_arm_pitch_watch, ArmPitchWatch, "GRAW/Debug",
                            "Campaign: find the camera's pitch angle and move the SDK's write watch onto it: [n]");

// graw_affine_scan start|step|arm [n]: the campaign's aim state for the mouse camera (NOTES 51), whatever its form
// (an angle, a normalised blend, a degree value). "start" copies the heap's floats (0x40000000-0x80000000) with the
// pitch angle r (asin of the listener's front height at 0x826514A8); the first "step" after a look keeps the floats
// that changed, with their two values; each later "step" keeps those still on the line through them, v = v0 + (v1 -
// v0) (r - r0) / (r1 - r0), within 0.5% of their change (sines of the pitch fall off it after a look of 15 degrees
// or more). Logs the survivors; "arm [n]" writes the n-th to debug_watch_guest_file (the SDK's write watch). Test only.
namespace {
struct AffineCandidate {
  uint32_t addr;
  double v0, v1;  // v1 unwrapped (a turn past +-pi or +-180 counts as going on)
  bool is_double;
  int kind = 0;  // 0 float, 1 double, 2 int32, 3 int16 (at addr), all big-endian
  // Which shapes of the angle it still follows (bit i = kAffineShapes[i]): the angle itself, or the sine or
  // cosine of it or of its half (a direction or a quaternion holds those).
  uint32_t shapes = 0x1F;
};
double AffineShape(int i, double r) {
  switch (i) {
    case 0: return r;
    case 1: return std::sin(r);
    case 2: return std::cos(r);
    case 3: return std::sin(r * 0.5);
    default: return std::cos(r * 0.5);
  }
}
const char* const kAffineShapeNames[] = {"angle", "sin", "cos", "sin(half)", "cos(half)"};
struct AffineScan {
  std::vector<std::pair<uint32_t, std::vector<uint32_t>>> copy;  // region start, words (big-endian as stored)
  double r0 = 0, r1 = 0;
  int steps = 0;
  std::vector<AffineCandidate> candidates;
};
AffineScan g_affine;

// A value that went past +-pi (radians) or +-180 (degrees) is taken as going on: the nearest of v, v +- 2 pi
// (or 360) to the one it is compared with.
double Unwrap(double ref, double v) {
  for (const double period : {6.283185307179586, 360.0}) {
    if (std::abs(v) <= period * 0.5 + 1e-3 && std::abs(ref) <= period * 2.0 && std::abs(v - ref) > period * 0.5) {
      return v + period * std::round((ref - v) / period);
    }
  }
  return v;
}

double ReadValue(const AffineCandidate& c) {
  uint8_t* base = rex::Runtime::instance()->virtual_membase();
  if (c.kind == 2) return double(int32_t(_byteswap_ulong(*reinterpret_cast<const uint32_t*>(base + c.addr))));
  if (c.kind == 3) return double(int16_t(_byteswap_ushort(*reinterpret_cast<const uint16_t*>(base + c.addr))));
  uint32_t hi, lo;
  std::memcpy(&hi, base + c.addr, 4);
  hi = _byteswap_ulong(hi);
  if (!c.is_double) {
    float f;
    std::memcpy(&f, &hi, 4);
    return f;
  }
  std::memcpy(&lo, base + c.addr + 4, 4);
  lo = _byteswap_ulong(lo);
  const uint64_t bits = uint64_t(hi) << 32 | lo;
  double d;
  std::memcpy(&d, &bits, 8);
  return d;
}

// "game:<command>": run the command on the game's thread at its next camera listener call (the campaign's
// sub_8239E908, once a frame), not on the input thread in the middle of a frame (yrot1-5: the turns written from
// the input thread were undone the next frame; the game may write back its own copy at the frame's end).
std::mutex g_affine_pending_mutex;
std::string g_affine_pending;
std::atomic<bool> g_affine_has_pending{false};

void AffineScanCommand(std::string_view args) {
  if (args.rfind("game:", 0) == 0 || args.rfind("game ", 0) == 0) {
    std::lock_guard lock(g_affine_pending_mutex);
    g_affine_pending = std::string(args.substr(5));
    g_affine_has_pending = true;
    REXLOG_INFO("[graw] affine scan: '{}' waits for the game's thread", g_affine_pending);
    return;
  }
  auto* runtime = rex::Runtime::instance();
  if (!runtime) return;
  uint8_t* base = runtime->virtual_membase();
  auto word = [&](uint64_t addr) {
    uint32_t w;
    std::memcpy(&w, base + addr, 4);
    return w;
  };
  auto as_float = [](uint32_t stored) {
    const uint32_t bits = _byteswap_ulong(stored);
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
  };
  // The reference: the pitch (asin of the listener's front height), or with "start yaw" the yaw (atan2 of the
  // front's y and x, at 0x826514A0 / A4).
  static bool yaw = false;
  std::string a(args);  // "start:yaw", "add:0.3", "arm:1" (input scripts cut a value at its first space)
  std::replace(a.begin(), a.end(), ':', ' ');  // script values stop at a space: "add:0.3", "rotfit:0.4:0:8"
  if (a.rfind("start", 0) == 0) yaw = a.rfind("start yaw", 0) == 0;
  const float sine = as_float(word(0x826514A8));
  double r = yaw ? std::atan2(double(as_float(word(0x826514A4))), double(as_float(word(0x826514A0))))
                 : std::asin(std::clamp(double(sine), -1.0, 1.0));
  // "start:at:<v>" / "step:at:<v>": the reference is that number (e.g. the stick deflection the script holds).
  if (const size_t at = a.find(" at "); at != std::string::npos) {
    r = std::atof(a.c_str() + at + 4);
    a.resize(at);
  }
  if (a.rfind("start", 0) == 0) {
    g_affine = AffineScan{};
    g_affine.r0 = r;
    size_t bytes = 0;
    // The virtual heaps (the 4 KB ones below 0x40000000 and at 0x90000000 too: yrot4 found nothing in the
    // others), the program's own data (0x82...) and the physical memory (its 0xA0000000 view; 0xC0000000 and
    // 0xE0000000 are the same memory).
    static const std::pair<uint64_t, uint64_t> kRanges[] = {{0x00010000ull, 0x40000000ull},
                                                            {0x40000000ull, 0xA0000000ull},
                                                            {0xA0000000ull, 0xC0000000ull}};
    for (const auto& [range_start, range_end] : kRanges)
      ForEachGuestRegion(base, range_start, range_end, [&](uint64_t start, uint64_t end, bool readable) {
        if (!readable) return;
        start = std::max<uint64_t>(start, range_start);
        end = std::min<uint64_t>(end, range_end);
        if (end <= start) return;
        std::vector<uint32_t> words((end - start) / 4);
        std::memcpy(words.data(), base + start, words.size() * 4);
        bytes += words.size() * 4;
        g_affine.copy.emplace_back(uint32_t(start), std::move(words));
      });
    REXLOG_INFO("[graw] affine scan: start at {} {:.4f}, {} MB copied", yaw ? "yaw" : "pitch", r, bytes >> 20);
    return;
  }
  if (a == "step") {
    if (g_affine.steps == 0) {
      if (g_affine.copy.empty() || std::abs(r - g_affine.r0) < 0.05) {
        REXLOG_INFO("[graw] affine scan: no start, or the look was too small ({:.4f} -> {:.4f})", g_affine.r0, r);
        return;
      }
      g_affine.r1 = r;
      for (const auto& [start, words] : g_affine.copy) {
        for (size_t i = 0; i < words.size(); ++i) {
          const uint32_t now = word(uint64_t(start) + i * 4);
          if (now == words[i]) continue;
          // As a float at this word, and as a double at this (8-aligned) word and the next.
          for (int as_double = 0; as_double < 2; ++as_double) {
            double v0, v1;
            if (!as_double) {
              v0 = as_float(words[i]);
              v1 = as_float(now);
            } else {
              if ((start + i * 4) % 8 != 0 || i + 1 >= words.size()) continue;
              auto as_d = [](uint32_t hi, uint32_t lo) {
                const uint64_t bits = uint64_t(_byteswap_ulong(hi)) << 32 | _byteswap_ulong(lo);
                double d;
                std::memcpy(&d, &bits, 8);
                return d;
              };
              v0 = as_d(words[i], words[i + 1]);
              v1 = as_d(now, word(uint64_t(start) + i * 4 + 4));
            }
            if (!std::isfinite(v0) || !std::isfinite(v1) || std::abs(v0) > 1e5 || std::abs(v1) > 1e5 ||
                std::abs(v1 - v0) < 1e-4)
              continue;
            v1 = Unwrap(v0, v1);
            AffineCandidate c{uint32_t(start + i * 4), v0, v1, as_double != 0};
            c.kind = as_double;
            g_affine.candidates.push_back(c);
          }
          // As whole numbers: a 32-bit word, or either 16-bit half (a binary angle, 65536 to the turn).
          {
            const double a0 = double(int32_t(_byteswap_ulong(words[i]))), a1 = double(int32_t(_byteswap_ulong(now)));
            if (std::abs(a1 - a0) >= 16 && std::abs(a1 - a0) < 1e7) {
              AffineCandidate c{uint32_t(start + i * 4), a0, a1, false};
              c.kind = 2;
              g_affine.candidates.push_back(c);
            }
            for (int half = 0; half < 2; ++half) {
              const uint16_t w0 = half ? uint16_t(_byteswap_ulong(words[i]) & 0xFFFF) : uint16_t(_byteswap_ulong(words[i]) >> 16);
              const uint16_t w1 = half ? uint16_t(_byteswap_ulong(now) & 0xFFFF) : uint16_t(_byteswap_ulong(now) >> 16);
              double h0 = double(int16_t(w0)), h1 = double(int16_t(w1));
              if (h1 - h0 > 32768) h1 -= 65536;
              if (h0 - h1 > 32768) h1 += 65536;
              if (std::abs(h1 - h0) < 16) continue;
              AffineCandidate c{uint32_t(start + i * 4 + half * 2), h0, h1, false};
              c.kind = 3;
              g_affine.candidates.push_back(c);
            }
          }
        }
      }
      g_affine.copy.clear();
      g_affine.copy.shrink_to_fit();
    } else {
      std::vector<AffineCandidate> kept;
      for (auto c : g_affine.candidates) {
        uint32_t still = 0;
        for (int i = 0; i < 5; ++i) {
          if (!(c.shapes & (1u << i))) continue;
          const double f0 = AffineShape(i, g_affine.r0), f1 = AffineShape(i, g_affine.r1);
          if (std::abs(f1 - f0) < 1e-3) continue;  // this shape hardly moved between the first two looks
          const double predicted = c.v0 + (c.v1 - c.v0) * (AffineShape(i, r) - f0) / (f1 - f0);
          double v = i == 0 ? Unwrap(predicted, ReadValue(c)) : ReadValue(c);
          if (c.kind == 3) v += 65536.0 * std::round((predicted - v) / 65536.0);
          if (std::abs(v - predicted) <= 0.005 * std::abs(c.v1 - c.v0) + 1e-6) still |= 1u << i;
        }
        c.shapes = still;
        if (still) kept.push_back(c);
      }
      g_affine.candidates.swap(kept);
    }
    ++g_affine.steps;
    REXLOG_INFO("[graw] affine scan: step {} at {} {:.4f}: {} candidates", g_affine.steps, yaw ? "yaw" : "pitch", r,
                g_affine.candidates.size());
    if (g_affine.steps >= 2) {
      int logged = 0;
      for (const auto& c : g_affine.candidates) {
        // Not the GPU's command memory (BF...) nor big numbers (screen positions); whole numbers and half-angle shapes
        // always.
        if (c.addr >= 0xBF000000u) continue;
        if (c.kind < 2 && !(c.shapes & 0x18) && std::abs(ReadValue(c)) > 1000) continue;
        if (logged++ >= 80) break;
        int shape = 0;
        while (shape < 4 && !(c.shapes & (1u << shape))) ++shape;
        const double f0 = AffineShape(shape, g_affine.r0), f1 = AffineShape(shape, g_affine.r1);
        const double k = (c.v1 - c.v0) / (f1 - f0);
        static const char* const kKinds[] = {"float", "double", "int32", "int16"};
        REXLOG_INFO("[graw] affine scan: {:08X} {} now {:.5f} (as the {}: x {:.4f} + {:.4f}; shapes {:X})", c.addr,
                    kKinds[c.kind], ReadValue(c), kAffineShapeNames[shape], k, c.v0 - k * f0, c.shapes);
      }
    }
    return;
  }
  if (a.rfind("add ", 0) == 0 && !g_affine.candidates.empty()) {
    // add <delta>: the first candidate += delta (does the camera follow a write there?).
    const uint32_t at = g_affine.candidates[0].addr;
    const float v = as_float(word(at)) + float(std::atof(a.c_str() + 4));
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    const uint32_t stored = _byteswap_ulong(bits);
    std::memcpy(base + at, &stored, 4);
    REXLOG_INFO("[graw] affine scan: {:08X} set to {:.4f}", at, v);
    return;
  }
  if (a.rfind("lookfit ", 0) == 0) {
    // lookfit <radians>: every pair of float candidates that follow b + R cos(angle) and b' + R sin(angle) with the
    // same R (> 1.5: a point R away in the aim's direction, a look-at target) 4 to 16 bytes apart is turned by that
    // angle about its centre (b, b'). The aim may be kept as such a point.
    double d = 0;
    std::sscanf(a.c_str() + 8, "%lf", &d);
    struct Fit { double k, b; };
    std::map<uint32_t, Fit> cosf, sinf;
    for (const auto& c : g_affine.candidates) {
      if (c.kind != 0 || c.addr >= 0xBF000000u) continue;
      for (int i : {1, 2}) {
        if (!(c.shapes & (1u << i))) continue;
        const double f0 = AffineShape(i, g_affine.r0), f1 = AffineShape(i, g_affine.r1);
        if (std::abs(f1 - f0) < 1e-3) continue;
        const double k = (c.v1 - c.v0) / (f1 - f0);
        if (std::abs(k) < 1.5) continue;
        (i == 2 ? cosf : sinf)[c.addr] = Fit{k, c.v0 - k * f0};
      }
    }
    auto store = [&](uint32_t where, double v) {
      const float f = float(v);
      uint32_t bits;
      std::memcpy(&bits, &f, 4);
      const uint32_t stored = _byteswap_ulong(bits);
      std::memcpy(base + where, &stored, 4);
    };
    int n = 0;
    std::set<uint32_t> used;
    for (const auto& [at, fc] : cosf) {
      for (int s : {4, 8, 12, 16, -4, -8, -12, -16}) {
        const uint32_t other = uint32_t(int64_t(at) + s);
        auto it = sinf.find(other);
        if (it == sinf.end() || used.count(at) || used.count(other)) continue;
        const Fit fs = it->second;
        if (std::abs(std::abs(fs.k) / std::abs(fc.k) - 1.0) > 0.03) continue;
        const double cy = (as_float(word(at)) - fc.b) / fc.k, sy = (as_float(word(other)) - fs.b) / fs.k;
        const double y = std::atan2(sy, cy);
        store(at, fc.b + fc.k * std::cos(y + d));
        store(other, fs.b + fs.k * std::sin(y + d));
        used.insert(at);
        used.insert(other);
        REXLOG_INFO("[graw] affine scan: look point x {:08X} (R {:.2f}, centre {:.2f}) y {:08X} (R {:.2f}, centre "
                    "{:.2f}): angle {:.4f} -> {:.4f}", at, fc.k, fc.b, other, fs.k, fs.b, y, y + d);
        ++n;
        break;
      }
    }
    REXLOG_INFO("[graw] affine scan: lookfit {:.4f}: {} points turned", d, n);
    return;
  }
  if (a.rfind("rotfit ", 0) == 0) {
    // rotfit <radians>[ <first> <count>]: every pair of float candidates side by side (x at A, y at A+4) that
    // follow the angle's cosine and sine (a unit vector turning about z: the rows of a yaw matrix) is turned by
    // that angle; optionally only pairs first .. first+count-1 in address order (to narrow down which one the
    // camera keeps).
    double d = 0;
    int first = 0, count = 1 << 30;
    std::sscanf(a.c_str() + 7, "%lf %d %d", &d, &first, &count);
    std::set<uint32_t> trig;
    std::set<uint32_t> halves;  // sin and cos of half the angle: a quaternion's z, w
    for (const auto& c : g_affine.candidates) {
      if (c.kind != 0 || c.addr >= 0xBF000000u) continue;
      if (c.shapes & 6) trig.insert(c.addr);
      if (c.shapes & 0x18) halves.insert(c.addr);
    }
    for (uint32_t at : halves) {
      if (!halves.count(at + 4)) continue;
      const double z = as_float(word(at)), w = as_float(word(at + 4));
      if (std::abs(z) > 1.0 || std::abs(w) > 1.0) continue;
      const double ch = std::cos(d * 0.5), sh = std::sin(d * 0.5);
      // (z, w) = (sin h, cos h) -> (sin(h + d/2), cos(h + d/2)); either order and sign the same turn
      const float nz = float(z * ch + w * sh), nw = float(w * ch - z * sh);
      for (const auto& [where, v] : {std::pair{at, nz}, std::pair{at + 4, nw}}) {
        uint32_t bits;
        std::memcpy(&bits, &v, 4);
        const uint32_t stored = _byteswap_ulong(bits);
        std::memcpy(base + where, &stored, 4);
      }
      REXLOG_INFO("[graw] affine scan: half pair at {:08X} ({:.4f}, {:.4f}) -> ({:.4f}, {:.4f})", at, z, w, nz, nw);
    }
    int index = 0, n = 0;
    const double cs = std::cos(d), sn = std::sin(d);
    // Side by side first, then 8, 12 and 16 bytes apart (tagged script values, a matrix's column); each place
    // turned once.
    std::set<uint32_t> used;
    for (uint32_t stride : {4u, 8u, 12u, 16u})
    for (uint32_t at : trig) {
      if (!trig.count(at + stride) || used.count(at) || used.count(at + stride)) continue;
      const double x = as_float(word(at)), y = as_float(word(at + stride));
      if (std::abs(x * x + y * y - 1.0) > 0.02) continue;
      if (index++ < first || index > first + count) continue;
      used.insert(at);
      used.insert(at + stride);
      const float nx = float(x * cs - y * sn), ny = float(x * sn + y * cs);
      for (const auto& [where, v] : {std::pair{at, nx}, std::pair{at + stride, ny}}) {
        uint32_t bits;
        std::memcpy(&bits, &v, 4);
        const uint32_t stored = _byteswap_ulong(bits);
        std::memcpy(base + where, &stored, 4);
      }
      REXLOG_INFO("[graw] affine scan: pair {} at {:08X} +{} ({:.4f}, {:.4f}) -> ({:.4f}, {:.4f})", index - 1, at,
                  stride, x, y, nx, ny);
      ++n;
    }
    REXLOG_INFO("[graw] affine scan: rotfit {:.4f}: {} pairs turned", d, n);
    return;
  }
  if (a.rfind("addfit ", 0) == 0) {
    // addfit <delta>: every float candidate that follows the angle itself one for one (|x| 0.9..1.1, not in the
    // GPU's memory) moves by delta radians of the angle (does the camera follow a write to one of them?).
    const double d = std::atof(a.c_str() + 7);
    int n = 0;
    for (const auto& c : g_affine.candidates) {
      if (c.is_double || !(c.shapes & 1) || c.addr >= 0xBF000000u) continue;
      const double k = (c.v1 - c.v0) / (g_affine.r1 - g_affine.r0);
      if (c.kind == 2 || c.kind == 3) {
        // A whole-number angle (any scale over 100 to the radian: binary angles 10430, tenths of a degree 573).
        if (std::abs(k) < 100) continue;
        const int64_t v = int64_t(std::llround(ReadValue(c) + d * k));
        if (c.kind == 2) {
          const uint32_t stored = _byteswap_ulong(uint32_t(int32_t(v)));
          std::memcpy(base + c.addr, &stored, 4);
        } else {
          const uint16_t stored = _byteswap_ushort(uint16_t(v & 0xFFFF));
          std::memcpy(base + c.addr, &stored, 2);
        }
        REXLOG_INFO("[graw] affine scan: {:08X} ({}) set to {} (x {:.1f})", c.addr, c.kind == 2 ? "int32" : "int16", v,
                    k);
        ++n;
        continue;
      }
      if (std::abs(k) < 0.9 || std::abs(k) > 1.1) continue;
      const float v = as_float(word(c.addr)) + float(d * k);
      uint32_t bits;
      std::memcpy(&bits, &v, 4);
      const uint32_t stored = _byteswap_ulong(bits);
      std::memcpy(base + c.addr, &stored, 4);
      REXLOG_INFO("[graw] affine scan: {:08X} set to {:.4f} (x {:.4f})", c.addr, v, k);
      ++n;
    }
    REXLOG_INFO("[graw] affine scan: addfit {:.4f}: {} written", d, n);
    return;
  }
  if (a.rfind("arm", 0) == 0) {
    // arm [n] / armrw [n]: the SDK's watch on candidate n (writes; armrw: reads too), floats outside the GPU's
    // memory only.
    const bool rw = a.rfind("armrw", 0) == 0;
    const size_t skip = rw ? 5 : 3;
    const size_t n = a.size() > skip + 1 ? size_t(std::atoi(a.c_str() + skip + 1)) : 0;
    const std::string file = rex::cvar::Query<std::string>("debug_watch_guest_file");
    std::vector<uint32_t> pick;
    for (const auto& c : g_affine.candidates)
      if (c.kind == 0 && c.addr < 0xA0000000u) pick.push_back(c.addr);
    if (n >= pick.size() || file.empty()) return;
    const std::string watch = fmt::format("{:08X}:4{}", pick[n], rw ? ":rw" : "");
    if (FILE* f = std::fopen(file.c_str(), "wb")) {
      std::fwrite(watch.data(), 1, watch.size(), f);
      std::fclose(f);
      REXLOG_INFO("[graw] affine scan: write watch armed on {}", watch);
    }
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_affine_scan, AffineScanCommand, "GRAW/Debug",
                            "Campaign: floats that follow the camera's pitch (or yaw) on a line: start[:yaw] | step | arm[:n] | add:<d>");

// graw_peek <hex address>,<hex length>: logs guest virtual memory as hex words with text (test only).
namespace {
// "P", "*P+O" (the pointer stored at P, plus O), "**P+O" (one more pointer step) or "P>O1>O2..." (a path); hex.
uint32_t ResolveAddr(uint8_t* base, std::string where) {
  // "P>O1>O2...": a pointer path, each step the pointer stored at the address so far, plus the next offset.
  if (where.find('>') != std::string::npos) {
    size_t at = where.find('>');
    uint32_t a = uint32_t(std::stoul(where.substr(0, at), nullptr, 16));
    while (at != std::string::npos) {
      const size_t next = where.find('>', at + 1);
      const uint32_t off = uint32_t(std::stoul(where.substr(at + 1, next - at - 1), nullptr, 16));
      const uint8_t* q = base + (a & ~3u);
      const uint32_t ptr = uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3];
      REXLOG_INFO("[peek] *{:08X} = {:08X}", a, ptr);
      if (ptr < 0x10000) return 0;
      a = ptr + off;
      at = next;
    }
    return a & ~3u;
  }
  size_t stars = 0;
  while (stars < where.size() && where[stars] == '*') ++stars;
  const size_t plus = where.find('+');
  uint32_t a = uint32_t(std::stoul(where.substr(stars, plus - stars), nullptr, 16));
  for (size_t i = 0; i < stars; ++i) {
    const uint8_t* q = base + (a & ~3u);
    const uint32_t ptr = uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3];
    REXLOG_INFO("[peek] *{:08X} = {:08X}", a, ptr);
    a = ptr;
    if (a < 0x10000) return 0;
  }
  if (plus != std::string::npos) a += uint32_t(std::stoul(where.substr(plus + 1), nullptr, 16));
  return a & ~3u;
}

void Peek(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  const size_t comma = args.find(',');
  if (!runtime || comma == std::string_view::npos) return;
  uint8_t* base = runtime->virtual_membase();
  const uint32_t address = ResolveAddr(base, std::string(args.substr(0, comma)));
  const uint32_t length = std::min<uint32_t>(uint32_t(std::stoul(std::string(args.substr(comma + 1)), nullptr, 16)), 0x2000);
  if (!GuestReadable(base, address, length)) {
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
REXCVAR_DEFINE_COMMAND_ARGS(graw_peek, Peek, "GRAW/Debug",
                            "Log guest memory: <hex address>,<hex length> (address P, *P+O or **P+O)");

// graw_rotate_z <address>,<count>,<hex stride>,<radians>: turns count 3-vectors (x y z floats, stride bytes apart)
// at the address (P, *P+O, **P+O or a path P>O1>O2) about the vertical axis z (test only: is it the aim's state?).
namespace {
void RotateZ(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  if (!runtime) return;
  std::vector<std::string> parts;
  std::string text(args);
  for (size_t at = 0; at <= text.size();) {
    const size_t comma = std::min(text.find(',', at), text.size());
    parts.push_back(text.substr(at, comma - at));
    at = comma + 1;
  }
  if (parts.size() < 4) return;
  uint8_t* base = runtime->virtual_membase();
  const uint32_t address = ResolveAddr(base, parts[0]);
  const int count = std::atoi(parts[1].c_str());
  const uint32_t stride = uint32_t(std::stoul(parts[2], nullptr, 16));
  const double angle = std::atof(parts[3].c_str());
  if (!address) return;
  auto load = [&](uint32_t a) {
    uint32_t w;
    std::memcpy(&w, base + a, 4);
    w = _byteswap_ulong(w);
    float f;
    std::memcpy(&f, &w, 4);
    return double(f);
  };
  auto store = [&](uint32_t a, double v) {
    const float f = float(v);
    uint32_t w;
    std::memcpy(&w, &f, 4);
    w = _byteswap_ulong(w);
    std::memcpy(base + a, &w, 4);
  };
  const double c = std::cos(angle), sn = std::sin(angle);
  for (int i = 0; i < count; ++i) {
    const uint32_t v = address + uint32_t(i) * stride;
    const double x = load(v), y = load(v + 4);
    store(v, x * c - y * sn);
    store(v + 4, x * sn + y * c);
    REXLOG_INFO("[graw] rotate z: {:08X} ({:.4f}, {:.4f}, {:.4f}) -> ({:.4f}, {:.4f})", v, x, y, load(v + 8),
                load(v), load(v + 4));
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_rotate_z, RotateZ, "GRAW/Debug",
                            "Turn 3-vectors about z: <address>,<count>,<hex stride>,<radians> (test only)");

// graw_poke_text <address>,<text>: writes the text there as big-endian UTF-16 with its 0 ('_' for a space; the
// address as graw_peek's), to see whether a page redraws a widget's text (test only).
namespace {
void PokeText(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  const size_t comma = args.find(',');
  if (!runtime || comma == std::string_view::npos) return;
  uint8_t* base = runtime->virtual_membase();
  const uint32_t address = ResolveAddr(base, std::string(args.substr(0, comma)));
  if (!address) return;
  const std::string_view text = args.substr(comma + 1);
  uint32_t at = address;
  for (char c : text) {
    base[at++] = 0;
    base[at++] = uint8_t(c == '_' ? ' ' : c);
  }
  base[at++] = 0;
  base[at++] = 0;
  REXLOG_INFO("[graw] poke text {:08X}: '{}'", address, std::string(text));
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_poke_text, PokeText, "GRAW/Debug",
                            "Write big-endian UTF-16 text: <address>,<text> ('_' = space; test only)");

// graw_watch <address>,<hex length>: the SDK's write watch (debug_watch_guest_file) on that address (P, *P+O or
// **P+O), to find the code that writes a value found by peeking (test only).
namespace {
void Watch(std::string_view args) {
  auto* runtime = rex::Runtime::instance();
  const size_t comma = args.find(',');
  const std::string file = rex::cvar::Query<std::string>("debug_watch_guest_file");
  if (!runtime || comma == std::string_view::npos || file.empty()) return;
  const uint32_t address = ResolveAddr(runtime->virtual_membase(), std::string(args.substr(0, comma)));
  if (!address) return;
  // A third part is passed on as is ("rw": reads too; "=XXXXXXXX": only writes leaving that word).
  const std::string rest(args.substr(comma + 1));
  const size_t comma2 = rest.find(',');
  std::string watch = fmt::format("{:08X}:{}", address, std::stoul(rest.substr(0, comma2), nullptr, 16));
  if (comma2 != std::string::npos) watch += ":" + rest.substr(comma2 + 1);
  if (FILE* f = std::fopen(file.c_str(), "wb")) {
    std::fwrite(watch.data(), 1, watch.size(), f);
    std::fclose(f);
    REXLOG_INFO("[graw] watch armed on {}", watch);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_watch, Watch, "GRAW/Debug",
                            "Write watch: <address>,<hex length>[,rw or =VALUE] (P, *P+O or **P+O; needs debug_watch_guest_file)");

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
  if (!GuestReadable(base, address, length)) {
    REXLOG_INFO("[dump] {:08X}: not mapped", address);
    return;
  }
  static int count = 0;
  const std::string name = fmt::format("graw_dump_{:08X}_{}.bin", address, count++);
  if (FILE* f = fopen(name.c_str(), "wb")) {
    fwrite(base + address, 1, length, f);
    fclose(f);
    std::string cwd;
    try {
      cwd = std::filesystem::current_path().string();
    } catch (...) {
    }
    REXLOG_INFO("[dump] {:08X}+{:X} -> {}/{}", address, length, cwd, name);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_dump, Dump, "GRAW/Debug", "Write guest memory to a file: <hex address>,<hex length>");

// graw_dump_stacks_at_s N: N seconds after the game starts, log every thread's call stack (test only: to see
// where a hung run waits). Each thread is suspended only while its frames are unwound (no allocation then);
// names are looked up after it runs again.
#if defined(_WIN32)
#include <dbghelp.h>
#include <tlhelp32.h>
#pragma comment(lib, "dbghelp.lib")
#endif
REXCVAR_DEFINE_INT32(graw_dump_stacks_at_s, 0, "GRAW/Debug",
                     "Seconds after the start at which every thread's call stack is logged (0 = never; test only)");
namespace {
void DumpAllStacks() {
#if defined(_WIN32)
  HANDLE proc = GetCurrentProcess();
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymInitialize(proc, nullptr, TRUE);
  const DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
  std::vector<DWORD> ids;
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
  THREADENTRY32 te{};
  te.dwSize = sizeof(te);
  for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
    if (te.th32OwnerProcessID == pid && te.th32ThreadID != self) ids.push_back(te.th32ThreadID);
  }
  CloseHandle(snap);
  REXLOG_INFO("[stacks] {} threads", ids.size());
  for (DWORD id : ids) {
    HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!th) continue;
    uint64_t pcs[48];
    int n = 0;
    if (SuspendThread(th) != DWORD(-1)) {
      CONTEXT c{};
      c.ContextFlags = CONTEXT_FULL;
      if (GetThreadContext(th, &c)) {
        for (; n < 48 && c.Rip; ++n) {
          pcs[n] = c.Rip;
          DWORD64 image_base = 0;
          PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &image_base, nullptr);
          if (!f) {  // leaf function
            c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp);
            c.Rsp += 8;
          } else {
            void* handler_data = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, c.Rip, f, &c, &handler_data, &establisher, nullptr);
          }
        }
      }
      ResumeThread(th);
    }
    std::string name;
    PWSTR desc = nullptr;
    if (SUCCEEDED(GetThreadDescription(th, &desc)) && desc) {
      for (const wchar_t* w = desc; *w; ++w) name.push_back(*w < 128 ? char(*w) : '?');
      LocalFree(desc);
    }
    CloseHandle(th);
    std::string frames;
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
    for (int i = 0; i < n; ++i) {
      auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
      sym->SizeOfStruct = sizeof(SYMBOL_INFO);
      sym->MaxNameLen = 255;
      DWORD64 disp = 0;
      if (SymFromAddr(proc, pcs[i], &disp, sym)) {
        frames += fmt::format(" < {}+{:X}", sym->Name, disp);
      } else {
        frames += fmt::format(" < {:X}", pcs[i]);
      }
    }
    REXLOG_INFO("[stacks] thread {} '{}':{}", id, name, frames);
  }
  SymCleanup(proc);
#endif
}
}  // namespace
namespace graw {
void AffineGameThreadTick() {
  if (!g_affine_has_pending.load(std::memory_order_relaxed)) return;
  std::string cmd;
  {
    std::lock_guard lock(g_affine_pending_mutex);
    cmd.swap(g_affine_pending);
    g_affine_has_pending = false;
  }
  REXLOG_INFO("[graw] affine scan: '{}' on the game's thread", cmd);
  AffineScanCommand(cmd);
}
void StartDebugTimers() {
  const int32_t at = REXCVAR_GET(graw_dump_stacks_at_s);
  if (at <= 0) return;
  std::thread([at]() {
    std::this_thread::sleep_for(std::chrono::seconds(at));
    DumpAllStacks();
  }).detach();
}
}  // namespace graw
