// graw_campaign.exe (Yeti_Final_Xenon.exe): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/input/active_device.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>
#include <rex/ui/overlay/pause_menu.h>

#include "campaign/generated/default/grawsp_init.h"
#include "graw_campaign_aim.h"
#include "graw_fence_wait.h"
#include "graw_pause_menu.h"
#include "graw_pc_menu.h"
#include "graw_settings.h"
#include "graw_menu_mouse.h"
#include "graw_shader_prep.h"

REXCVAR_DEFINE_BOOL(graw_log_save_flow, false, "GRAW/Debug",
                    "Campaign: log the save-name keyboard native and what it returns to the script");

namespace {
std::string GuestWide(uint8_t* base, uint32_t addr, size_t max = 64) {
  if (!addr) return "(null)";
  std::string s;
  for (size_t i = 0; i < max; ++i) {
    uint16_t c = REX_LOAD_U16(addr + uint32_t(i * 2));
    if (!c) break;
    s.push_back(c < 0x80 ? char(c) : '?');
  }
  return s;
}

// Guest call chain from stack pointer sp: each frame's back chain at +0, its caller's saved LR at back - 8.
std::string GuestChain(uint8_t* base, uint32_t sp, int max_frames) {
  std::string chain;
  uint32_t frame = sp;
  for (int i = 0; i < max_frames && frame >= 0x40000000u && frame < 0x80000000u; ++i) {
    const uint32_t back = REX_LOAD_U32(frame);
    // The outermost frame's back chain is the stack's end (64 KB aligned, not mapped past it).
    if (back <= frame || back - sp > 0x100000u || !(back & 0xFFFFu)) break;
    chain += fmt::format(" {:08X}", REX_LOAD_U32(back - 8));
    frame = back;
  }
  return chain;
}

// graw_dump_physical <hex physical address>,<hex length>: writes guest physical memory to
// dump_<address>.bin in the working folder (test only; input script: set graw_dump_physical 1E463000,4000).
// To compare texture data in memory with the disc.
void DumpPhysical(std::string_view args) {
  const size_t comma = args.find(',');
  auto* runtime = rex::Runtime::instance();
  if (comma == std::string_view::npos || !runtime || !runtime->memory()) {
    REXLOG_INFO("graw_dump_physical: usage: <hex address>,<hex length>");
    return;
  }
  const uint32_t address = uint32_t(std::stoul(std::string(args.substr(0, comma)), nullptr, 16));
  const uint32_t length = uint32_t(std::stoul(std::string(args.substr(comma + 1)), nullptr, 16));
  const uint8_t* p = runtime->memory()->TranslatePhysical(address);
  char path[64];
  std::snprintf(path, sizeof(path), "dump_%08X.bin", address);
  FILE* f = std::fopen(path, "wb");
  if (!f) {
    REXLOG_INFO("graw_dump_physical: cannot write {}", path);
    return;
  }
  std::fwrite(p, 1, length, f);
  std::fclose(f);
  REXLOG_INFO("graw_dump_physical: {:08X}+{:X} -> {}", address, length, path);
}
}  // namespace

REXCVAR_DEFINE_COMMAND_ARGS(graw_dump_physical, DumpPhysical, "GRAW/Debug",
                            "Write guest physical memory to dump_<address>.bin: <hex address>,<hex length>");

// sub_8210F950: script native "keyboard" (from the native table at 0x8209D898). Args as passed on to
// XShowKeyboardUI: r3 user, r4 default text, r5 title, r6 description, r7 flags, r8 length. Returns
// the (wide) result buffer to the script VM. Boot log 11: New game ends after it. Logging only.
REX_HOOK_RAW(sub_8210F950) {
  const uint32_t lr = uint32_t(ctx.lr), user = ctx.r3.u32, def = ctx.r4.u32, title = ctx.r5.u32,
                 desc = ctx.r6.u32, flags = ctx.r7.u32, len = ctx.r8.u32;
  __imp__sub_8210F950(ctx, base);
  if (REXCVAR_GET(graw_log_save_flow)) {
    REXLOG_INFO("[graw] keyboard native from {:08X}: user {} flags {:X} len {} default '{}' title '{}' "
                "desc '{}' -> {:08X} '{}'",
                lr, user, flags, len, GuestWide(base, def), GuestWide(base, title), GuestWide(base, desc),
                ctx.r3.u32, GuestWide(base, ctx.r3.u32));
  }
}

// sub_8240A208: the XDK's shader constant table reader (the same code as the front end's sub_82227178),
// r3 = a shader container. The campaign compiles a few shaders from HLSL while running (the HUD sprite
// shader among them, NOTES boot 28); every container goes to the shader prep (each distinct one once).
REX_HOOK_RAW(sub_8240A208) {
  const uint32_t container = ctx.r3.u32;
  __imp__sub_8240A208(ctx, base);
  graw::GiveCompiledShader(base, container);
}

// sub_8240A0A0: the D3DXCompileShader body (r3 = a parameter block on the stack: version, source,
// length, defines, include; r4 = entry, r5 = profile, r6 = flags, r7 = ppShader, r8 = ppErrors,
// r9 = ppConstants), also called by this exe's D3DXCompileShader thunk (sub_8240A2F8, matched to
// the front end's sub_822272F0). The campaign compiles its HDR shaders from HLSL at start; the
// container inside the returned ID3DXBuffer (vtable, 1, size, data pointer) goes to the shader
// prep like the constant table reader's containers.
REX_HOOK_RAW(sub_8240A0A0) {
  const uint32_t pp_shader = ctx.r7.u32;
  __imp__sub_8240A0A0(ctx, base);
  if (ctx.r3.s32 >= 0 && pp_shader) {
    const uint32_t buffer = REX_LOAD_U32(pp_shader);
    if (buffer >= 0x10000 && buffer < 0xF0000000u - 16) {
      graw::GiveCompiledShader(base, REX_LOAD_U32(buffer + 12));
    }
  }
}

// --- Shaders of a mission's materials, before their first draw (NOTES 69) -----------------------------------------
// At its start the campaign creates every shader of NewYetiShadersX360.sdf (sub_82198DE0), far more than a mission
// draws, so creation says nothing about need. The material resource's load function (sub_8219ACE8, registered in
// sub_82141A60; r3 = the material's number) does: the shader table (0x828F1420) lists, per material key, the shader
// pairs it was ever drawn with. The hook remembers the microcode each created shader object came from, and after a
// material has loaded hands the microcode of its pairs to the SDK, which builds them in the background.
//   material table entry: [0x828F12E8] + 24 -> 16 bytes per number, +8 the key
//   shader table: +0 entries (36 bytes: +0 key, +16 the pair), +6 their count (16 bits)
//   pair: +0 vertex, +4 pixel: each an object with the D3D shader at +4
// A key lists up to 42 pixel shaders, more than a mission draws: they are handed over as shaders that may never be drawn
// (built after everything else that waits, stored for the next start only once drawn).
REXCVAR_DEFINE_BOOL(graw_prepare_material_shaders, true, "GRAW",
                    "Campaign: build the shaders of each material as the mission loads it, not at the first draw that "
                    "uses them (needs graw_prepare_shaders)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DECLARE(bool, graw_prepare_shaders);

namespace {
struct CreatedShader {
  uint32_t type;
  std::vector<uint8_t> ucode;
};
std::mutex g_created_lock;
std::unordered_map<uint32_t, CreatedShader> g_created_shaders;  // by D3D shader object

bool ReadShaderContainer(uint8_t* base, uint32_t c, CreatedShader& out) {
  if (c < 0x10000 || c >= 0xF0000000u - 16) return false;
  const uint32_t flags = REX_LOAD_U32(c), vsize = REX_LOAD_U32(c + 4), psize = REX_LOAD_U32(c + 8);
  if ((flags & 0xFFFFFF00u) != 0x102A0E00u || vsize < 0x24 || vsize >= 0x10000 || !psize || psize % 4 ||
      psize >= 0x100000) {
    return false;
  }
  out.type = (flags & 1) ? 0 : 1;
  out.ucode.assign(base + c + vsize, base + c + vsize + psize);
  return true;
}

void RememberCreatedShader(uint32_t object, bool read, CreatedShader&& shader) {
  if (!object || !REXCVAR_GET(graw_prepare_material_shaders)) return;
  std::lock_guard<std::mutex> lock(g_created_lock);
  if (read) {
    g_created_shaders[object] = std::move(shader);
  } else {
    g_created_shaders.erase(object);  // the address of a freed shader, used again
  }
}
}  // namespace

// The D3D library's CreatePixelShader and CreateVertexShader: r3 = container, returns the shader object.
REX_HOOK_RAW(sub_824CA438) {
  CreatedShader shader;
  const bool read = REXCVAR_GET(graw_prepare_shaders) && REXCVAR_GET(graw_prepare_material_shaders) &&
                    ReadShaderContainer(base, ctx.r3.u32, shader);
  __imp__sub_824CA438(ctx, base);
  RememberCreatedShader(ctx.r3.u32, read, std::move(shader));
}
REX_HOOK_RAW(sub_824CA528) {
  CreatedShader shader;
  const bool read = REXCVAR_GET(graw_prepare_shaders) && REXCVAR_GET(graw_prepare_material_shaders) &&
                    ReadShaderContainer(base, ctx.r3.u32, shader);
  __imp__sub_824CA528(ctx, base);
  RememberCreatedShader(ctx.r3.u32, read, std::move(shader));
}

REX_HOOK_RAW(sub_8219ACE8) {
  const uint32_t material = ctx.r3.u32;
  __imp__sub_8219ACE8(ctx, base);
  if (!ctx.r3.u32 || !REXCVAR_GET(graw_prepare_shaders) || !REXCVAR_GET(graw_prepare_material_shaders)) return;
  const uint32_t manager = REX_LOAD_U32(0x828F12E8), table = REX_LOAD_U32(0x828F1420);
  const uint32_t materials = manager ? REX_LOAD_U32(manager + 24) : 0;
  const uint32_t entries = table ? REX_LOAD_U32(table) : 0;
  if (!materials || !entries) return;
  const uint32_t key = REX_LOAD_U32(materials + material * 16 + 8);
  const uint32_t count = REX_LOAD_U16(table + 6);
  uint32_t pairs = 0, given = 0, unknown = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t entry = entries + i * 36;
    if (REX_LOAD_U32(entry) != key) continue;
    const uint32_t pair = REX_LOAD_U32(entry + 16);
    if (!pair) continue;
    ++pairs;
    for (uint32_t half : {0u, 4u}) {  // the vertex shader first: cheap, and every draw needs one
      const uint32_t holder = REX_LOAD_U32(pair + half);
      const uint32_t object = holder ? REX_LOAD_U32(holder + 4) : 0;
      if (!object) continue;
      std::lock_guard<std::mutex> lock(g_created_lock);
      const auto it = g_created_shaders.find(object);
      if (it == g_created_shaders.end()) {
        ++unknown;
        continue;
      }
      given += graw::GiveShaderCode(it->second.type, it->second.ucode, false);
    }
  }
  static std::atomic<uint32_t> total_materials{0}, total_pairs{0}, total_given{0}, total_unknown{0};
  const uint32_t n = ++total_materials;
  const uint32_t all = total_given += given;
  total_pairs += pairs;
  total_unknown += unknown;
  static std::atomic<uint32_t> logged{0};
  if ((given && logged.fetch_add(1) < 60) || n % 200 == 0) {
    REXLOG_INFO("[graw] shader preparation: material {:08X} key {:08X}: {} pairs, {} shaders outside the recipe | "
                "{} materials, {} pairs, {} shaders handed over, {} unknown objects",
                material, key, pairs, given, n, total_pairs.load(), all, total_unknown.load());
  }
}


REXCVAR_DEFINE_BOOL(graw_log_texts, false, "GRAW/Debug",
                    "Campaign: log every language-file text the game asks for (key, text, callers)");

// Natives the script calls right after the pause rows' texts are fetched (graw_log_texts; research).
std::atomic<int> g_native_log_left{0};

// sub_820D80F0(vm r3, instruction r4): a script "call native" step. Native = *(vm + 4 * ((u16 at
// instruction & 0x1FFF) + 17)); its arguments are the u32s below the script stack top *(vm + 8).
REXCVAR_DEFINE_INT32(graw_log_natives, 0, "GRAW/Debug",
                     "Campaign: log the next N natives the script calls (arguments and the value left on the "
                     "script stack); set it again from an input script to log another N");

REX_HOOK_RAW(sub_820D80F0) {
  static int32_t asked = 0;
  if (const int32_t want = REXCVAR_GET(graw_log_natives); want != asked) {
    asked = want;
    g_native_log_left = want;
  }
  const uint32_t vm = ctx.r3.u32, insn = ctx.r4.u32;
  const int aim_site = graw::AimBeforeNative(base, vm, insn);
  if (g_native_log_left.load(std::memory_order_relaxed) <= 0) {
    __imp__sub_820D80F0(ctx, base);
    if (aim_site) graw::AimAfterNative(base, vm, aim_site);
    return;
  }
  --g_native_log_left;
  const uint32_t index = REX_LOAD_U16(insn) & 0x1FFFu;
  const uint32_t fn = REX_LOAD_U32(vm + 4 * (index + 17)), top = REX_LOAD_U32(vm + 8);
  const std::string args = fmt::format("{:08X} {:08X} {:08X} {:08X}", REX_LOAD_U32(top - 4), REX_LOAD_U32(top - 8),
                                       REX_LOAD_U32(top - 12), REX_LOAD_U32(top - 16));
  __imp__sub_820D80F0(ctx, base);
  const uint32_t after = REX_LOAD_U32(vm + 8);
  REXLOG_INFO("[graw] native {:04X} sub_{:08X} sig {:02X} stack {} -> top {:+d} {:08X}", index, fn,
              REX_LOAD_U8(insn + 3), args, int32_t(after - top) / 4, REX_LOAD_U32(after - 4));
  if (aim_site) graw::AimAfterNative(base, vm, aim_site);
}


// sub_821037B0(key): a text of the language file as a new big-endian UTF-16 copy (the same code as GRAW 2's
// sub_822F3F40); reached through a pointer. Research log for the pause menu's rows.
REX_HOOK_RAW(sub_821037B0) {
  const uint32_t key = ctx.r3.u32, lr = uint32_t(ctx.lr), sp = ctx.r1.u32;
  __imp__sub_821037B0(ctx, base);
  if (REXCVAR_GET(graw_log_texts) && key == 0xBC2) g_native_log_left = 600;
  if (REXCVAR_GET(graw_log_texts)) {
    std::string key_text;
    if (key >= 0x40000000u && key < 0xA0000000u) {
      for (uint32_t i = 0; i < 48; ++i) {
        const uint8_t c = REX_LOAD_U8(key + i);
        if (!c) break;
        key_text.push_back(c >= 32 && c < 127 ? char(c) : '.');
      }
    }
    const std::string chain = GuestChain(base, sp, 24);
    REXLOG_INFO("[graw] text {:08X} '{}' -> '{}' lr {:08X} chain{}", key, key_text,
                GuestWide(base, ctx.r3.u32, 48), lr, chain);
  }
}


REXCVAR_DEFINE_BOOL(graw_log_script_calls, false, "GRAW/Debug",
                    "Campaign: log each new native call chain into the YETI script runner (sub_820CA318), "
                    "once per chain (research for the pause menu's rows)");

// sub_820CA318: runs one script function (the interpreter at 0x820D5FB0 calls back into it for nested
// calls). Research log only.
REX_HOOK_RAW(sub_820CA318) {
  if (REXCVAR_GET(graw_log_script_calls)) {
    static std::mutex m;
    static std::set<std::string> seen;
    const std::string chain = fmt::format("{:08X}", uint32_t(ctx.lr)) + GuestChain(base, ctx.r1.u32, 10);
    std::lock_guard<std::mutex> lock(m);
    if (seen.insert(chain).second) {
      REXLOG_INFO("[graw] script call r3 {:08X} r4 {:08X} r5 {:08X} r6 {:08X} chain {}", ctx.r3.u32,
                  ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, chain);
    }
  }
  __imp__sub_820CA318(ctx, base);
}

REXCVAR_DEFINE_STRING(graw_log_read_find, "", "GRAW/Debug",
                      "Campaign: log each file read whose data holds this text (e.g. MenuInGame): buffer, "
                      "length, file offset and the callers");

// sub_82406508: ReadFile(handle r3, buffer r4, length r5, &read r6, overlapped r7). Research log: which
// code reads a given MAGMA package (graw_log_read_find).
REXCVAR_DEFINE_INT32(graw_log_slow_reads_ms, 0, "GRAW/Debug",
                     "Campaign: log each ReadFile that takes longer than this many ms (length, caller; 0 = off), "
                     "to match the game's long frames in play with its file reads");

REX_HOOK_RAW(sub_82406508) {
  const uint32_t buf = ctx.r4.u32, len = ctx.r5.u32, ov = ctx.r7.u32, lr = uint32_t(ctx.lr), sp = ctx.r1.u32;
  const uint32_t up = REX_LOAD_U32(REX_LOAD_U32(sp) - 8), up2 = REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(sp)) - 8);
  const int32_t slow_ms = REXCVAR_GET(graw_log_slow_reads_ms);
  const auto t0 = std::chrono::steady_clock::now();
  __imp__sub_82406508(ctx, base);
  if (slow_ms > 0) {
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (ms > slow_ms) {
      const uint64_t offset = ov ? (uint64_t(REX_LOAD_U32(ov + 12)) << 32 | REX_LOAD_U32(ov + 8)) : ~0ull;
      REXLOG_INFO("[graw] slow read {:.1f} ms: length {:X} file offset {:X} lr {:08X} up {:08X} {:08X}", ms, len,
                  offset, lr, up, up2);
    }
  }
  const std::string& want = REXCVAR_GET(graw_log_read_find);
  if (want.empty() || !buf || !len) return;
  const std::string_view data(reinterpret_cast<const char*>(base + buf), std::min<uint32_t>(len, 64u << 20));
  const size_t at = data.find(want);
  if (at == std::string_view::npos) return;
  const uint64_t offset = ov ? (uint64_t(REX_LOAD_U32(ov + 12)) << 32 | REX_LOAD_U32(ov + 8)) : ~0ull;
  REXLOG_INFO("[graw] read with '{}' at +{:X}: buffer {:08X} length {:X} file offset {:X} lr {:08X} up {:08X} {:08X}",
              want, at, buf, len, offset, lr, up, up2);
}

REXCVAR_DEFINE_STRING(graw_log_magma_page, "", "GRAW/Debug",
                      "Campaign: log every read of this MAGMA package (e.g. MenuInGame): position, size, "
                      "bytes and callers");

REXCVAR_DEFINE_BOOL(graw_pause_rows, true, "GRAW",
                    "Campaign pause menu: PC settings (after Options) and Exit game (after Quit game) rows; "
                    "Exit game asks with the game's own Quit popup, then closes the game");
REXCVAR_DEFINE_BOOL(graw_pause_menu, false, "GRAW",
                    "Campaign: the port's pause menu, with PC Settings and Quit to desktop, in place of the game's pause "
                    "list. Off = the game's own");
REXCVAR_DEFINE_BOOL(graw_pause_hide_hud, true, "GRAW",
                    "Campaign: nothing else of the game's menus and HUD is drawn behind the port's pause menu");

namespace {
// --- Pause menu rows (graw_pause_rows; NOTES 39) ---------------------------------------------------------
// The pause page (key 0x9318C61F in package MenuInGame: background, 6 rows of class 2, bottom bar) is read
// field by field through sub_8236CCB0; each read is known by the deserializer that asked (the typed
// reader's caller). Two rows are added after the page's 8 objects (copies of the Options and Quit game rows:
// other key, y, focus links), so the script's row handles (0x000N0706, N = object number) stay as they were.
constexpr uint32_t kRdPageKey = 0x8235D100;     // u32 page key
constexpr uint32_t kRdPageObjects = 0x8235D13C; // u32 object count
constexpr uint32_t kRdObjectClass = 0x8235D1C8; // u32 class, first read of an object
constexpr uint32_t kRdObjectKey = 0x8235D8C4;   // u32 object key
constexpr uint32_t kRdStateY = 0x8235DB00;      // u16 y of a state's rectangle
constexpr uint32_t kRdLinkFlag = 0x8235E26C;    // u8 per focus link (up, down, left, right): 1 = key follows
constexpr uint32_t kRdLinkKey = 0x8235E290;     // u32 key of the linked row
constexpr uint32_t kRdDefaultFocus = 0x8235E2C0;// u8 (1 on the first row)
constexpr uint32_t kRdRowEnd = 0x8235E2D4;      // u32, last read of a row

constexpr uint32_t kPagePause = 0x9318C61F;
constexpr uint32_t kRowOptions = 0x188FC220, kRowQuit = 0x8BCDF569;
constexpr uint32_t kRowPcSettings = 0x50435345, kRowExitGame = 0x45584954;  // not used by the package
constexpr int kStockObjects = 8;
// The pop-up's question is one list (Yes, No; No chosen when it opens). Picking either row posts this key, the list's;
// which one it was, the script reads from the list (native 0x937).
constexpr uint32_t kPopupYes = 0x34BDDAF6;
constexpr uint32_t kListVtable = 0x820007A8, kListChosen = 168;  // a list object; its chosen row (s16)

// On-screen order with the added rows; y of a row slot (was 175 + 60 * slot for 6 rows).
int RowSlot(uint32_t key) {
  static const uint32_t kRows[] = {0xE384BEBF, 0x5BB40145, 0xDAA5963E, 0x2F431AA0,
                                   kRowOptions, kRowPcSettings, kRowQuit, kRowExitGame};
  for (int i = 0; i < 8; ++i) {
    if (kRows[i] == key) return i;
  }
  return -1;
}
uint16_t RowY(int slot) { return uint16_t(165 + 53 * slot); }

struct Chunk {
  uint32_t caller;
  std::string bytes;
};

struct MagmaStream {
  uint32_t pos = 0;
  std::string head;     // first bytes: "MAGMA", byte order, version, u32 length + package name
  bool target = false;  // the logged package
  bool menu = false;    // MenuInGame: rows are added
  // Row adding.
  uint32_t page = 0, object = 0;
  int objects_read = -1;  // objects of the current page read so far
  bool next_key_is_object = false;
  int link = -1;           // focus link being read in the current object
  std::vector<Chunk> options, quit;  // reads of the Options and Quit game rows
  std::string pending;     // bytes served before the stream's own
};
std::mutex g_magma_mutex;
std::map<uint32_t, MagmaStream> g_magma_streams;  // by inner stream

uint32_t Le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
std::string Put32(uint32_t v) { return std::string{char(v), char(v >> 8), char(v >> 16), char(v >> 24)}; }
std::string Put16(uint16_t v) { return std::string{char(v), char(v >> 8)}; }

// A new row from the reads of a stock row: other key, y, focus links (up, down; no left, right).
std::string MakeRow(const std::vector<Chunk>& from, uint32_t key, uint32_t up, uint32_t down) {
  std::string out = Put32(2);  // class 2: a list row
  bool key_done = false;
  for (const Chunk& c : from) {
    if (c.caller == kRdObjectKey && !key_done) {
      out += Put32(key);
      key_done = true;
    } else if (c.caller == kRdStateY) {
      out += Put16(RowY(RowSlot(key)));
    } else if (c.caller == kRdLinkFlag || c.caller == kRdLinkKey || c.caller == kRdDefaultFocus ||
               c.caller == kRdRowEnd) {
      // written below
    } else {
      out += c.bytes;
    }
  }
  out += '\1' + Put32(up);
  out += down ? '\1' + Put32(down) : std::string(1, '\0');
  out += std::string(2, '\0');  // left, right
  out += '\0';                  // not the default focus
  out += Put32(0);              // row end
  return out;
}

// Before a read: true if it was served from pending bytes (the stream is not read).
bool ServePending(MagmaStream& st, uint8_t* base, uint32_t dst, uint32_t n) {
  if (st.pending.empty()) return false;
  const uint32_t k = std::min<uint32_t>(n, uint32_t(st.pending.size()));
  std::memcpy(base + dst, st.pending.data(), k);
  st.pending.erase(0, k);
  return true;
}

// After a read (bytes at p): changes the pause page in place and queues the added rows.
void PatchMenuRead(MagmaStream& st, uint32_t caller, uint8_t* p, uint32_t n) {
  const uint32_t v = n == 4 ? Le32(p) : n == 2 ? uint32_t(p[0] | p[1] << 8) : n ? p[0] : 0;
  const bool pause = st.page == kPagePause;
  switch (caller) {
    case kRdPageKey:
      st.page = v;
      st.objects_read = 0;
      st.object = 0;
      break;
    case kRdPageObjects:
      if (pause && v == kStockObjects) std::memcpy(p, Put32(v + 2).data(), 4);
      break;
    case kRdObjectClass:
      st.next_key_is_object = true;
      st.link = -1;
      st.object = 0;  // (its key comes next)
      ++st.objects_read;
      break;
    case kRdObjectKey:
      if (st.next_key_is_object) st.object = v;
      st.next_key_is_object = false;
      break;
    case kRdStateY:
      if (pause && n == 2 && RowSlot(st.object) >= 0) {
        const uint16_t y = RowY(RowSlot(st.object));
        p[0] = uint8_t(y), p[1] = uint8_t(y >> 8);
      }
      break;
    case kRdLinkFlag:
      ++st.link;
      if (pause && st.object == kRowQuit && st.link == 1 && n == 1 && p[0] == 0) {
        p[0] = 1;  // Quit game: down to Exit game
        st.pending += Put32(kRowExitGame);
      }
      break;
    case kRdLinkKey:
      if (pause && st.object == kRowOptions && st.link == 1 && v == kRowQuit)
        std::memcpy(p, Put32(kRowPcSettings).data(), 4);
      if (pause && st.object == kRowQuit && st.link == 0 && v == kRowOptions)
        std::memcpy(p, Put32(kRowPcSettings).data(), 4);
      break;
  }
  if (pause && (st.object == kRowOptions || st.object == kRowQuit) && caller != kRdPageKey) {
    (st.object == kRowOptions ? st.options : st.quit).push_back({caller, std::string(reinterpret_cast<char*>(p), n)});
  }
}
}  // namespace

REXCVAR_DEFINE_BOOL(graw_log_magma, false, "GRAW/Debug",
                    "Campaign: log each MAGMA package's stream (header check) and its method table");

// sub_8235CFC0(loader): MAGMA package header check ("MAGMA", byte 171, version 6) through the stream at
// loader+52 (methods: +4 string, +28 u32, +40 bytes). Research log for the pause menu's rows.
REX_HOOK_RAW(sub_8235CFC0) {
  const uint32_t loader = ctx.r3.u32;
  if (REXCVAR_GET(graw_log_magma)) {
    const uint32_t stream = REX_LOAD_U32(loader + 52), vt = REX_LOAD_U32(stream);
    std::string methods;
    for (uint32_t i = 0; i < 20; ++i) methods += fmt::format(" {:08X}", REX_LOAD_U32(vt + i * 4));
    const uint32_t inner = REX_LOAD_U32(stream + 4);
    REXLOG_INFO("[graw] magma package: loader {:08X} stream {:08X} methods{}; inner {:08X} read {:08X}", loader,
                stream, methods, inner, REX_LOAD_U32(REX_LOAD_U32(inner) + 16));
  }
  if (!REXCVAR_GET(graw_log_magma_page).empty() || REXCVAR_GET(graw_pause_rows)) {
    std::lock_guard<std::mutex> lock(g_magma_mutex);
    g_magma_streams[REX_LOAD_U32(REX_LOAD_U32(loader + 52) + 4)] = MagmaStream{};
  }
  __imp__sub_8235CFC0(ctx, base);
}

// sub_8236CCB0(inner r3, dst r4, n r5): the read every typed reader of a MAGMA stream ends in. Research
// log (graw_log_magma_page = package name, e.g. MenuInGame): position, size, bytes, the typed reader
// (lr) and the deserializer that asked (the typed reader's caller).
REX_HOOK_RAW(sub_8236CCB0) {
  const uint32_t inner = ctx.r3.u32, dst = ctx.r4.u32, n = ctx.r5.u32, lr = uint32_t(ctx.lr), sp = ctx.r1.u32;
  const uint32_t caller = REX_LOAD_U32(REX_LOAD_U32(sp) - 8);
  const std::string& want = REXCVAR_GET(graw_log_magma_page);
  const bool rows = REXCVAR_GET(graw_pause_rows);
  if (want.empty() && !rows) {
    __imp__sub_8236CCB0(ctx, base);
    return;
  }
  std::unique_lock<std::mutex> lock(g_magma_mutex);
  auto it = g_magma_streams.find(inner);
  if (it == g_magma_streams.end()) {
    lock.unlock();
    __imp__sub_8236CCB0(ctx, base);
    return;
  }
  MagmaStream& st = it->second;
  // The page's 9th object: the two added rows (Options and Quit game have been read by then).
  if (st.menu && st.page == kPagePause && caller == kRdObjectClass && st.objects_read == kStockObjects &&
      st.pending.empty() && !st.options.empty() && !st.quit.empty()) {
    st.pending = MakeRow(st.options, kRowPcSettings, kRowOptions, kRowQuit) +
                 MakeRow(st.quit, kRowExitGame, kRowQuit, 0);
    REXLOG_INFO("[graw] pause menu: PC settings and Exit game rows added ({} bytes)", st.pending.size());
  }
  bool served = ServePending(st, base, dst, n);
  if (!served) {
    lock.unlock();
    __imp__sub_8236CCB0(ctx, base);
    lock.lock();
  } else {
    ctx.r3.u64 = n;  // (the readers ignore the result)
  }
  uint8_t* p = base + dst;
  if (!served && st.head.size() < 64) st.head.append(reinterpret_cast<const char*>(p), std::min<uint32_t>(n, 64));
  if (!st.menu && rows && st.head.size() >= 18 && st.head.find("MenuInGame") != std::string::npos) st.menu = true;
  if (!st.target && !want.empty() && st.head.size() >= 18 && st.head.find(want) != std::string::npos) {
    st.target = true;
    REXLOG_INFO("[graw] magma package {} in stream {:08X} at {}", want, inner, st.pos);
  }
  if (st.menu && rows) PatchMenuRead(st, caller, p, n);
  if (st.target) {
    std::string hex;
    for (uint32_t i = 0; i < std::min<uint32_t>(n, 48); ++i) hex += fmt::format("{:02x}", p[i]);
    REXLOG_INFO("[mg] {:6} {:4} {} lr {:08X} caller {:08X}{}", st.pos, n, hex, lr, caller, served ? " (added)" : "");
  }
  if (!served) st.pos += n;
}

REXCVAR_DEFINE_BOOL(graw_log_menu_events, false, "GRAW/Debug",
                    "Campaign: log every event the native side posts to the script (sub_821B8390)");

namespace {
// Pause rows' picks. The menu posts {kind 0 = picked, 0, 0, row key} when A is let go on a row (kind 1 / 2:
// focus gained / lost). PC settings: the pick is not posted (the script knows no such row) and the app opens
// PC SETTINGS over the paused game. Exit game: posted as a pick of Quit game, so the game asks with its own
// popup ("You are about to quit the game..."); while that popup is up, its Yes closes the game instead of
// quitting to the menu.
constexpr uint32_t kEventPicked = 0, kEventPopupClosed = 3;
std::atomic<bool> g_exit_armed{false};
bool g_open_pc_page = false;  // PC settings picked: the Options page opens as PC SETTINGS
std::atomic<uint32_t> g_popup_list{0}, g_popup_handle{0};  // the pop-up's list: its object and its handle (sub_82104C10)

// The row chosen in the pop-up: 0 Yes, 1 No, -1 unknown.
int PopupChoice(uint8_t* base) {
  const uint32_t list = g_popup_list;
  return list && REX_LOAD_U32(list) == kListVtable ? int16_t(REX_LOAD_U16(list + kListChosen)) : -1;
}

bool OnMenuEvent(uint8_t* base, uint32_t e) {
  const uint32_t kind = REX_LOAD_U32(e), key = REX_LOAD_U32(e + 12);
  if (kind == kEventPopupClosed) {
    if (g_exit_armed.exchange(false)) REXLOG_INFO("[graw] pause menu: Exit game popup closed");
    return false;
  }
  if (kind != kEventPicked) return false;
  if (key == kRowPcSettings) {
    REXLOG_INFO("[graw] pause menu: PC settings picked");
    g_exit_armed = false;
    // The game's own Options page, as PC SETTINGS (graw_campaign_settings below): posted as a pick of
    // Options, so the script opens it; its rows get our texts once the event is posted.
    REX_STORE_U32(e + 12, kRowOptions);
    g_open_pc_page = true;
    return false;
  }
  if (key == kRowExitGame) {
    REXLOG_INFO("[graw] pause menu: Exit game picked (the game's Quit popup)");
    g_exit_armed = true;
    REX_STORE_U32(e + 12, kRowQuit);
    return false;
  }
  if (g_exit_armed.exchange(false)) {
    const int choice = PopupChoice(base);
    REXLOG_INFO("[graw] pause menu: Exit game popup answered with {:08X}, row {}", key, choice);
    if (key == kPopupYes && choice == 0) {
      graw::RequestExit();
      return true;
    }
  }
  return false;
}

// Calls a guest function in a frame of its own below the current one; returns its r3. The caller's registers
// are kept.
uint32_t CallGuest(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*),
                   std::initializer_list<uint32_t> regs) {
  PPCContext saved = ctx;
  const uint32_t sp = (ctx.r1.u32 - 0x200) & ~15u;
  REX_STORE_U32(sp, ctx.r1.u32);  // back chain
  PPCRegister* r[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  uint32_t i = 0;
  for (uint32_t v : regs) r[i++]->u64 = v;
  ctx.r1.u64 = sp;
  fn(ctx, base);
  const uint32_t result = ctx.r3.u32;
  ctx = saved;
  return result;
}

// Big-endian UTF-16 texts of the added rows, in guest memory of our own (made once).
uint32_t g_text_pc = 0, g_text_exit = 0;
void MakeRowTexts(uint8_t* base) {
  static std::once_flag once;
  std::call_once(once, [base]() {
    uint32_t at = rex::Runtime::instance()->memory()->SystemHeapAlloc(0x100);
    auto put = [&](std::u16string_view text) {
      const uint32_t start = at;
      for (char16_t c : text) REX_STORE_U16(at, uint16_t(c)), at += 2;
      REX_STORE_U16(at, 0);
      at += 2;
      return start;
    };
    g_text_pc = put(u"PC settings");
    g_text_exit = put(u"Exit game");
  });
}

// Whether guest object obj (or its component at +8) holds key within its first words.
bool HoldsKey(uint8_t* base, uint32_t obj, uint32_t key) {
  if (obj < 0x40000000u || obj >= 0xA0000000u) return false;
  const uint32_t comp = REX_LOAD_U32(obj + 8);
  for (uint32_t i = 0; i < 64; i += 4) {
    if (REX_LOAD_U32(obj + i) == key) return true;
    if (comp >= 0x40000000u && comp < 0xA0000000u && REX_LOAD_U32(comp + i) == key) return true;
  }
  return false;
}
}  // namespace

// --- PC SETTINGS on the game's own Options page (graw_settings.h; NOTES 43) ----------------------------------
// The campaign's pause menu > Options page (5 rows: Controller, Brightness, Camera view, Music: ON, Change device)
// is the game's own: its font, panel, sounds and button bar. PC settings opens it (as a pick of Options) and
// gives its rows our texts: first the categories (Display .. Controls), then a category's settings, 5 at a time
// ("Screen mode: Windowed"; DOWN on the bottom row / UP on the top one scrolls the list by a row). A, RIGHT: the
// next value, LEFT: the previous one, applied at once (graw_settings). B: back to the categories, then back to
// the pause menu with the page's own texts put back. The script that owns the page sees none of these picks.
// Row handles are 0x000N<tag> (N = 1..5 on screen); the page's tag is learnt from the script's set-text calls
// (the row holding Music's key), and so are the rows' own texts.
namespace {
constexpr uint32_t kOptionKeys[] = {0xACEECBDE, 0x70800964, 0x3209050E, 0x7991FB5F};  // rows 1-4 (row 5 learnt)
constexpr int kPageRows = 5;
constexpr uint32_t kButtonUp = 0x26, kButtonDown = 0x28, kButtonLeft = 0x25, kButtonRight = 0x27, kButtonX = 0x31;
constexpr uint32_t kButtonB = 0x30;
constexpr uint32_t kEventFocus = 1, kEventButtonDown = 12, kEventButtonUp = 13;

struct PcPage {
  // kQuestion: the page asks (Apply these settings? / Restore the defaults?) with Yes / No rows; kClosing: a
  // "leave" answer closes the page as B does (its close event ends PC SETTINGS).
  enum class Mode { kNone, kCategories, kCategory, kQuestion, kClosing } mode = Mode::kNone;
  enum class Ask { kNone, kApply, kLeave, kDefaults } ask = Ask::kNone;
  Mode back = Mode::kCategories;  // where an Apply / Restore defaults answer returns to
  int category = 0, first = 0, focus = 0, focus_at_button = 0;
  int back_first = 0, cat_first = 0;  // the list's scroll where the question was asked; the categories' scroll
  int yes_row = -1, no_row = -1;      // the question's answer rows (on screen)
  uint32_t tag = 0;  // the Options page's handle low half (0 = not seen yet)
  std::u16string stock[kPageRows];  // the rows' own texts (as the script last set them)
  std::u16string stock_title;  // the title component's own text (empty: the page data's "Options" is shown)
  uint32_t texts = 0;  // guest buffers for our texts, 256 bytes a row
  std::vector<graw::SettingRow> rows;
  std::vector<std::u16string> items;  // every row of the page now (5 shown from `first`)
  uint32_t generation = 0;  // graw::SettingsGeneration() when drawn (a key capture ended: draw again)
};
PcPage g_pc;
bool g_reopen_pc_page = false;  // B in a category: post a pick of Options after the page's close


bool IsPauseRow(uint32_t key) { return RowSlot(key) >= 0 || key == kRowQuit || key == kRowOptions; }

int OptionRow(uint32_t key) {
  for (int i = 0; i < 4; ++i) {
    if (kOptionKeys[i] == key) return i;
  }
  return IsPauseRow(key) ? -1 : 4;
}

std::u16string GuestText(uint8_t* base, uint32_t p) {
  std::u16string t;
  for (uint32_t i = 0; p && i < 200; ++i) {
    const uint16_t c = REX_LOAD_U16(p + 2 * i);
    if (!c) break;
    t.push_back(char16_t(c));
  }
  return t;
}

// The game's font has printable ASCII: other characters become '?'.
std::u16string ForGame(std::string_view text) {
  std::u16string t;
  for (unsigned char c : text) t.push_back(c >= 32 && c < 127 ? char16_t(c) : u'?');
  return t;
}

void SetRowText(PPCContext& ctx, uint8_t* base, int row, const std::u16string& text) {
  if (!g_pc.tag) return;
  if (!g_pc.texts) g_pc.texts = rex::Runtime::instance()->memory()->SystemHeapAlloc(256 * (kPageRows + 1));
  const uint32_t buf = g_pc.texts + 256 * row;
  const size_t n = std::min<size_t>(text.size(), 126);
  for (size_t i = 0; i < n; ++i) REX_STORE_U16(buf + uint32_t(2 * i), uint16_t(text[i]));
  REX_STORE_U16(buf + uint32_t(2 * n), 0);
  const uint32_t handle = uint32_t(row + 1) << 16 | g_pc.tag;
  const uint32_t obj = CallGuest(ctx, base, sub_821B7AD8, {REX_LOAD_U32(0x8264BA54), handle});
  if (!obj) return;
  CallGuest(ctx, base, sub_8216E568, {REX_LOAD_U32(obj + 8), buf});
}

// A text component's text (its std::wstring at +40: 8 characters inline at +4 or a pointer there, length at +20,
// capacity at +24; sub_8216E568 / sub_82171490).
std::u16string ComponentText(uint8_t* base, uint32_t comp) {
  const uint32_t str = comp + 40;
  const uint32_t len = std::min<uint32_t>(REX_LOAD_U32(str + 20), 200);
  const uint32_t p = REX_LOAD_U32(str + 24) >= 8 ? REX_LOAD_U32(str + 4) : str + 4;
  std::u16string t;
  for (uint32_t i = 0; p && i < len; ++i) t.push_back(char16_t(REX_LOAD_U16(p + 2 * i)));
  return t;
}

// The page's title (object 0 of the page, NOTES 43).
void SetTitle(PPCContext& ctx, uint8_t* base, const std::u16string& text, std::u16string* old = nullptr) {
  if (!g_pc.texts) g_pc.texts = rex::Runtime::instance()->memory()->SystemHeapAlloc(256 * (kPageRows + 1));
  const uint32_t obj = CallGuest(ctx, base, sub_821B7AD8, {REX_LOAD_U32(0x8264BA54), g_pc.tag});
  if (!obj) return;
  const uint32_t comp = REX_LOAD_U32(obj + 8);
  if (old) *old = ComponentText(base, comp);
  const uint32_t buf = g_pc.texts + 256 * kPageRows;
  const size_t n = std::min<size_t>(text.size(), 126);
  for (size_t i = 0; i < n; ++i) REX_STORE_U16(buf + uint32_t(2 * i), uint16_t(text[i]));
  REX_STORE_U16(buf + uint32_t(2 * n), 0);
  CallGuest(ctx, base, sub_8216E568, {comp, buf});
}

int CategoryCount() { return int(graw::SettingCategories().size()); }
int RowApply() { return CategoryCount(); }  // the categories page: the categories, Apply changes, Restore defaults
int RowDefaults() { return CategoryCount() + 1; }

// Words of `text` in lines of at most `width` characters.
std::vector<std::string> Wrap(const std::string& text, size_t width) {
  std::vector<std::string> lines;
  std::string line;
  size_t p = 0;
  while (p < text.size()) {
    size_t q = text.find(' ', p);
    if (q == std::string::npos) q = text.size();
    const std::string word = text.substr(p, q - p);
    if (!line.empty() && line.size() + 1 + word.size() > width) {
      lines.push_back(line);
      line.clear();
    }
    line += (line.empty() ? "" : " ") + word;
    p = q + 1;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

void ShowPcPage(PPCContext& ctx, uint8_t* base) {
  if (g_pc.mode == PcPage::Mode::kQuestion) {
    // Yes / No at the focused row (the page keeps its focus: No focused, as the game's own Quit question), the
    // message on the other rows.
    const bool apply = g_pc.ask != PcPage::Ask::kDefaults;
    SetTitle(ctx, base, apply ? u"Apply these settings?" : u"Restore the defaults?");
    std::string message;
    if (g_pc.ask == PcPage::Ask::kLeave) message = "No puts the old settings back.";
    if (g_pc.ask == PcPage::Ask::kDefaults) message = "The key bindings stay as they are.";
    if (apply) {
      if (const std::string r = graw::PendingRestartShort(); !r.empty()) message += (message.empty() ? "" : " ") + r;
    }
    const int f = std::clamp(g_pc.focus, 0, kPageRows - 1);
    g_pc.no_row = f;
    g_pc.yes_row = f > 0 ? f - 1 : 1;
    std::vector<std::string> lines = Wrap(message, 30);
    size_t next = 0;
    for (int i = 0; i < kPageRows; ++i) {
      if (i == g_pc.yes_row) {
        SetRowText(ctx, base, i, u"Yes");
      } else if (i == g_pc.no_row) {
        SetRowText(ctx, base, i, u"No");
      } else {
        SetRowText(ctx, base, i, next < lines.size() ? ForGame(lines[next++]) : u" ");
      }
    }
    return;
  }
  g_pc.items.clear();
  if (g_pc.mode == PcPage::Mode::kCategories) {
    SetTitle(ctx, base, u"PC settings");
    for (const auto& c : graw::SettingCategories()) g_pc.items.push_back(ForGame(c));
    g_pc.items.push_back(graw::HasPendingChanges() ? u"Apply changes *" : u"Apply changes");
    g_pc.items.push_back(u"Restore defaults");
  } else {
    SetTitle(ctx, base, ForGame(graw::SettingCategories()[g_pc.category]));
    g_pc.generation = graw::SettingsGeneration();
    g_pc.rows = graw::SettingRows(g_pc.category);
    for (const auto& r : g_pc.rows) g_pc.items.push_back(ForGame(graw::SettingText(r)));
  }
  for (int i = 0; i < kPageRows; ++i) {
    const int r = g_pc.first + i;
    SetRowText(ctx, base, i, r < int(g_pc.items.size()) ? g_pc.items[r] : u" ");
  }
}

void LeavePcPage(PPCContext& ctx, uint8_t* base) {
  if (g_pc.mode == PcPage::Mode::kNone) return;
  g_pc.mode = PcPage::Mode::kNone;
  graw::EndSettings();
  for (int i = 0; i < kPageRows; ++i) {
    if (!g_pc.stock[i].empty()) SetRowText(ctx, base, i, g_pc.stock[i]);
  }
  SetTitle(ctx, base, g_pc.stock_title);  // the page's own (empty: the title its page data gives, "Options")
  REXLOG_INFO("[graw] PC SETTINGS: closed, the Options page's own texts back");
}

void AskPc(PPCContext& ctx, uint8_t* base, PcPage::Ask ask) {
  if (g_pc.mode != PcPage::Mode::kQuestion) {
    g_pc.back = g_pc.mode;
    g_pc.back_first = g_pc.first;
  }
  g_pc.mode = PcPage::Mode::kQuestion;
  g_pc.ask = ask;
  REXLOG_INFO("[graw] PC SETTINGS: asks {}", ask == PcPage::Ask::kApply   ? "Apply these settings?"
                                             : ask == PcPage::Ask::kLeave ? "Apply these settings? (leaving)"
                                                                          : "Restore the defaults?");
  ShowPcPage(ctx, base);
}

bool g_close_pc_page = false;  // a leave answer: the page closes as with B (sub_8216E7B0's hook, next frame)

void AnswerPc(PPCContext& ctx, uint8_t* base, bool yes) {
  REXLOG_INFO("[graw] PC SETTINGS: answer {}", yes ? "Yes" : "No");
  switch (g_pc.ask) {
    case PcPage::Ask::kApply:
      if (yes) graw::ApplySettings();
      break;
    case PcPage::Ask::kDefaults:
      if (yes) graw::RestoreDefaultSettings();
      break;
    case PcPage::Ask::kLeave:
      if (yes) {
        graw::ApplySettings();
      } else {
        graw::RevertSettings();
      }
      g_pc.mode = PcPage::Mode::kClosing;
      g_close_pc_page = true;
      return;
    case PcPage::Ask::kNone:
      break;
  }
  g_pc.ask = PcPage::Ask::kNone;
  g_pc.mode = g_pc.back;
  g_pc.first = g_pc.back_first;
  ShowPcPage(ctx, base);
}

// An event of the Options page while it is PC SETTINGS. True: not posted to the script.
bool OnPcPageEvent(PPCContext& ctx, uint8_t* base, uint32_t e) {
  if (g_pc.mode == PcPage::Mode::kNone) return false;
  const uint32_t kind = REX_LOAD_U32(e), id = REX_LOAD_U32(e + 8) & 0xFFFFu, key = REX_LOAD_U32(e + 12);
  using Mode = PcPage::Mode;
  const Mode mode = g_pc.mode;
  if (mode == Mode::kClosing) {
    if (kind == kEventPopupClosed) LeavePcPage(ctx, base);
    return kind == kEventPicked;
  }
  switch (kind) {
    case kEventFocus: {
      const int row = OptionRow(key);
      if (row < 0) {  // the pause menu again (START, or the page closed another way)
        if (graw::HasPendingChanges()) graw::RevertSettings();
        LeavePcPage(ctx, base);
        return false;
      }
      g_pc.focus = row;
      return false;
    }
    case kEventPicked: {
      const int row = OptionRow(key);
      if (row < 0) {
        LeavePcPage(ctx, base);
        return false;
      }
      if (mode == Mode::kQuestion) {
        if (row == g_pc.yes_row || row == g_pc.no_row) AnswerPc(ctx, base, row == g_pc.yes_row);
        return true;
      }
      const int item = g_pc.first + row;
      if (mode == Mode::kCategories) {
        if (item == RowApply()) {
          if (graw::HasPendingChanges()) AskPc(ctx, base, PcPage::Ask::kApply);
          return true;
        }
        if (item == RowDefaults()) {
          AskPc(ctx, base, PcPage::Ask::kDefaults);
          return true;
        }
        if (item >= CategoryCount()) return true;
        g_pc.mode = Mode::kCategory;
        g_pc.category = item;
        g_pc.cat_first = g_pc.first;
        g_pc.first = 0;
        REXLOG_INFO("[graw] PC SETTINGS: {}", graw::SettingCategories()[item]);
      } else if (item < int(g_pc.rows.size()) && g_pc.rows[item].key) {
        if (!graw::BeginKeyCapture(g_pc.category, item)) return true;  // A key row: press the new key
      } else if (!graw::StepSetting(g_pc.category, item, +1)) {
        return true;
      }
      ShowPcPage(ctx, base);
      return true;
    }
    case kEventButtonDown:
    case kEventButtonUp: {
      if (REXCVAR_GET(graw_log_menu_events) && kind == kEventButtonDown) {
        REXLOG_INFO("[graw] PC SETTINGS: button {:X}", id);
      }
      // A controller button while a key row waits for its key: the wait ends, the key stays (B also closes the
      // page as usual).
      if (kind == kEventButtonDown && graw::KeyCaptureWaiting()) {
        graw::CancelKeyCaptureNow();
        ShowPcPage(ctx, base);
        if (id != kButtonB) return true;
      }
      if (id == kButtonX) {  // X: Apply these settings? (when something changed)
        if (kind == kEventButtonDown && mode != Mode::kQuestion && graw::HasPendingChanges())
          AskPc(ctx, base, PcPage::Ask::kApply);
        return true;
      }
      if (mode == Mode::kQuestion) return id == kButtonLeft || id == kButtonRight;
      if (mode == Mode::kCategory && (id == kButtonLeft || id == kButtonRight)) {
        if (kind == kEventButtonDown && g_pc.first + g_pc.focus < int(g_pc.rows.size()) &&
            graw::StepSetting(g_pc.category, g_pc.first + g_pc.focus, id == kButtonRight ? +1 : -1)) {
          ShowPcPage(ctx, base);
        }
        return true;
      }
      if (kind == kEventButtonDown && (id == kButtonDown || id == kButtonUp)) {
        // The focus moved (or not, at the end of the page) before the button's event: the row it was on.
        const int was = g_pc.focus_at_button;
        if (REXCVAR_GET(graw_log_menu_events)) {
          REXLOG_INFO("[graw] PC SETTINGS: {} with the focus on row {} (now {}), first {} of {}",
                      id == kButtonDown ? "DOWN" : "UP", was + 1, g_pc.focus + 1, g_pc.first + 1, g_pc.items.size());
        }
        // At the bottom (top) row the list scrolls by one: the focus stays, the rows move up (down).
        if (id == kButtonDown && was == kPageRows - 1 && g_pc.first + kPageRows < int(g_pc.items.size())) {
          ++g_pc.first;
          ShowPcPage(ctx, base);
        } else if (id == kButtonUp && was == 0 && g_pc.first > 0) {
          --g_pc.first;
          ShowPcPage(ctx, base);
        }
      }
      if (kind == kEventButtonDown) g_pc.focus_at_button = g_pc.focus;
      return false;
    }
    case kEventPopupClosed:  // B: the page has closed (the game's own back); it opens again (a posted pick)
      g_pc.focus_at_button = g_pc.focus;
      if (mode == Mode::kCategory) {
        g_pc.mode = Mode::kCategories;  // back to the categories
        g_pc.first = g_pc.cat_first;
        g_reopen_pc_page = true;
      } else if (mode == Mode::kQuestion) {
        if (g_pc.ask == PcPage::Ask::kLeave) {  // B on the leaving question: No (the page is closed already)
          graw::RevertSettings();
          LeavePcPage(ctx, base);
          return false;
        }
        g_pc.ask = PcPage::Ask::kNone;  // B on Apply / Restore defaults: back where it was asked
        g_pc.mode = g_pc.back;
        g_pc.first = g_pc.back_first;
        g_reopen_pc_page = true;
      } else if (graw::HasPendingChanges()) {
        g_pc.back = Mode::kCategories;
        g_pc.back_first = g_pc.first;
        g_pc.mode = Mode::kQuestion;  // leaving with changes: the page opens again with the question
        g_pc.ask = PcPage::Ask::kLeave;
        REXLOG_INFO("[graw] PC SETTINGS: asks Apply these settings? (leaving)");
        g_reopen_pc_page = true;
      } else {
        LeavePcPage(ctx, base);
      }
      return false;
  }
  return false;
}
}  // namespace

// sub_8216E7B0(): the menus' pad poll, once a frame: per user and button i, sub_8212BF20(input, user, i) "went
// down" -> sub_8216E6A0(user, {code, user}) and sub_8212C010 "went up" -> sub_8216E728; code = *(*(0x8264BA54) +
// 4 * (0x60 + i)). Each hands the button to the pages, then posts kind 12 / 13. After a "leave" answer the page
// closes as with B: the poll sees B go down for user 0 on one frame and up on the next (handing B to the pages
// from here, outside the poll, ran their B code but left the page open: run cask2).
namespace {
int g_fake_b = 0;  // 1: B goes down in this poll, 2: up
bool g_in_poll = false;

// --- The port's pause menu (graw_pause_menu; _shared/PAUSE-MENU.md, NOTES 61 and 68) ------------------------------
// The game's pause menu goes on working underneath: it stops the world and does what a pick does. Its list isn't drawn
// (sub_82343A40, a page's draw with all it holds), and what the player picks in ours is posted as the game's own event.
// Its script (8F0089ED) says when: only while state 03, the list, runs does it set the rows' states (native 0x93B, every
// frame). So those calls mean "the list waits for a pick", and tell which rows the game offers now.
// Rows with a question (reload, restart, quit) are asked in ours; the game then opens its own pop-up, which isn't drawn
// and gets its Yes from here. Rows with a page of their own (statistics, tips, options) show the game's page; ours comes
// back with the list.
constexpr uint32_t kRowStatistics = 0xE384BEBF, kRowTips = 0x5BB40145, kRowLoad = 0xDAA5963E, kRowRestart = 0x2F431AA0;
constexpr uint32_t kPauseRowKeys[] = {kRowStatistics, kRowTips, kRowLoad, kRowRestart, kRowOptions, kRowQuit};

std::recursive_mutex g_pause_menu_mutex;  // the pointer, not the menu; a row's action may open or close it
std::unique_ptr<rex::ui::PauseMenu> g_pause_menu;
std::atomic<bool> g_have_pause_menu{false};
std::atomic<bool> g_pause_menu_up{false};     // on the screen, fading included
std::atomic<int64_t> g_popup_hidden_until{0};  // the game's pop-up gets its answer from here

// The page and its rows are known by the tag of the rows' handles (0x000N<tag>), learnt when they get their texts.
std::atomic<uint32_t> g_pause_tag{0};
std::atomic<int64_t> g_pause_list_ms{0};    // the script's list ran last
std::atomic<uint32_t> g_pause_offered{~0u};  // bit N: the game offers row N now
std::atomic<uint32_t> g_menu_polls{0}, g_pause_list_poll{0};  // the menus' pad polls, and the one before the list ran last
std::atomic<int64_t> g_popup_ms{0};         // a pop-up with a Yes opened last
std::mutex g_pause_texts_mutex;
std::unordered_map<uint32_t, std::u16string> g_row_texts;  // by handle; the pause list's once its tag is known

int64_t SteadyMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// The page of a row handle, as sub_821B7AD8 finds it: the menu manager's screens (+464: 3 words each, the screen and
// its tag; +470 the number of words), a screen's pages (+8).
uint32_t PageOf(uint8_t* base, uint32_t tag) {
  const uint32_t manager = REX_LOAD_U32(0x8264BA54);
  if (!manager) return 0;
  const uint32_t list = REX_LOAD_U32(manager + 464), words = REX_LOAD_U16(manager + 470);
  for (uint32_t i = 0; i + 2 < words; i += 3) {
    if (REX_LOAD_U32(list + (i + 2) * 4) != (tag & 0xFF)) continue;
    const uint32_t screen = REX_LOAD_U32(list + i * 4), index = (tag >> 8) & 0xFF;
    const uint32_t begin = screen ? REX_LOAD_U32(screen + 8) : 0, end = begin ? REX_LOAD_U32(screen + 12) : 0;
    return begin + index * 4 < end ? REX_LOAD_U32(begin + index * 4) : 0;
  }
  return 0;
}

std::string Utf8(const std::u16string& text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    uint32_t c = text[i];
    if (c >= 0xD800 && c < 0xDC00 && i + 1 < text.size()) c = 0x10000 + ((c - 0xD800) << 10) + (text[++i] - 0xDC00u);
    if (c < 0x80) {
      out += char(c);
    } else if (c < 0x800) {
      out += char(0xC0 | c >> 6);
      out += char(0x80 | (c & 63));
    } else if (c < 0x10000) {
      out += char(0xE0 | c >> 12);
      out += char(0x80 | (c >> 6 & 63));
      out += char(0x80 | (c & 63));
    } else {
      out += char(0xF0 | c >> 18);
      out += char(0x80 | (c >> 12 & 63));
      out += char(0x80 | (c >> 6 & 63));
      out += char(0x80 | (c & 63));
    }
  }
  return out;
}

struct OwnPause {
  PPCContext* ctx = nullptr;  // of the poll the rows' actions run in
  uint8_t* base = nullptr;
  bool opened = false;        // ours stands for the list that is up now
  bool answer_yes = false;    // the game's pop-up, once it is there
  int64_t picked_ms = 0;
  uint32_t offered = 0;       // as shown
};
OwnPause g_own;

void PostPick(uint32_t key) {
  static uint32_t event = 0;
  if (!event) event = rex::Runtime::instance()->memory()->SystemHeapAlloc(16);
  uint8_t* base = g_own.base;
  REX_STORE_U32(event, kEventPicked);
  REX_STORE_U32(event + 4, 0);
  REX_STORE_U32(event + 8, 0);
  REX_STORE_U32(event + 12, key);
  CallGuest(*g_own.ctx, base, sub_821B8390, {0x8266B3DC, event});
}

void PickPauseRow(uint32_t key, bool answer_yes) {
  REXLOG_INFO("[graw] pause menu: {:08X} picked{}", key, answer_yes ? ", its question answered" : "");
  g_own.picked_ms = SteadyMs();
  g_own.answer_yes = answer_yes;
  if (answer_yes) {
    g_popup_ms = 0;
    g_popup_hidden_until = g_own.picked_ms + 1500;
  }
  PostPick(key);
}

std::vector<rex::ui::PauseMenuRow> PauseRows() {
  using Row = rex::ui::PauseMenuRow;
  std::vector<Row> rows;
  auto add = [&](Row::Place place, const char* id, std::string label, const char* help) -> Row& {
    Row& row = rows.emplace_back();
    row.place = place;
    row.id = id;
    row.label = std::move(label);
    row.help = help;
    return row;
  };
  // The game's own words for its rows, in its language; an English one where a text wasn't seen.
  auto text = [](uint32_t n, const char* english) {
    std::lock_guard lock(g_pause_texts_mutex);
    const auto it = g_row_texts.find(n << 16 | g_pause_tag.load());
    if (it == g_row_texts.end() || it->second.empty()) {
      REXLOG_WARN("[graw] pause menu: no text of the game's for row {}", n);
      return std::string(english);
    }
    return Utf8(it->second);
  };
  auto offered = [](uint32_t n) { return (g_own.offered >> n & 1) != 0; };
  add(Row::Place::kResume, "resume", "Resume", "Back to the mission.").action = [] {
    REXLOG_INFO("[graw] pause menu: resume");
    g_own.picked_ms = SteadyMs();
    g_fake_b = 1;  // the game's own B
  };
  if (offered(1)) {
    add(Row::Place::kGame, "statistics", text(1, "Statistics"), "How the mission is going.").action = [] {
      PickPauseRow(kRowStatistics, false);
    };
  }
  if (offered(2)) {
    add(Row::Place::kGame, "tips", text(2, "Tips"), "The game's short training films.").action = [] {
      PickPauseRow(kRowTips, false);
    };
  }
  // Two rows that lose progress: asked first. In Training the first one is "Skip the training".
  if (offered(3)) {
    Row& row = add(Row::Place::kGame, "load", text(3, "Load last save"), "Progress since the last save is lost.");
    row.confirm = row.label + "?";
    row.action = [] { PickPauseRow(kRowLoad, true); };
  }
  if (offered(4)) {
    Row& row = add(Row::Place::kGame, "restart", text(4, "Restart mission"), "Begin this mission again.");
    row.confirm = row.label + "?";
    row.action = [] { PickPauseRow(kRowRestart, true); };
  }
  if (offered(5)) {
    add(Row::Place::kGame, "options", text(5, "Options"), "The game's own options: controller, brightness, camera, music.")
        .action = [] { PickPauseRow(kRowOptions, false); };
  }
  add(Row::Place::kSettings, "settings", "PC Settings", "Picture, sound, controls and keys.");
  if (offered(6)) {
    Row& row = add(Row::Place::kLeave, "quit", text(6, "Quit game"), "Back to the campaign's menu.");
    row.confirm = "Quit to the campaign's menu? Progress since the last save is lost.";
    row.action = [] { PickPauseRow(kRowQuit, true); };
  }
  Row& row = add(Row::Place::kQuit, "exit", "Quit to desktop", "Close the game.");
  row.confirm = "Quit to desktop? Progress since the last save is lost.";
  row.stay_open = true;
  row.action = [] {
    REXLOG_INFO("[graw] pause menu: quit to desktop");
    graw::RequestExit();
  };
  return rows;
}

// Once a frame, before the menus' pad poll.
void RunPauseMenu(PPCContext& ctx, uint8_t* base) {
  if (!g_have_pause_menu) return;
  std::lock_guard lock(g_pause_menu_mutex);
  if (!g_pause_menu) return;
  static bool prepared = false;
  if (!prepared && REXCVAR_GET(graw_pause_menu)) {
    prepared = true;
    g_pause_menu->Prepare();  // the game's font, read ahead
  }
  g_own.ctx = &ctx;
  g_own.base = base;
  const int64_t now = SteadyMs();
  // The polls as well: one long picture (a new render scale) must not count as the list gone.
  const bool list = g_pause_list_ms && (now - g_pause_list_ms < 200 || g_menu_polls - g_pause_list_poll <= 3);
  // The picks first. They are queued before the menu says that it closed, so a menu closed by one finds it done below.
  const bool open = g_pause_menu->IsOpen();
  g_pause_menu->RunActions();
  // The game's pop-up is there, and its script has had time to fill its list and choose No: Yes is chosen and picked.
  // (A pop-up that never comes is drawn again after 1.5 s, for the player.)
  if (g_own.answer_yes && g_popup_ms) {
    if (now - g_popup_ms >= 120) {
      g_own.answer_yes = false;
      g_popup_hidden_until = now + 500;
      CallGuest(ctx, base, sub_82104C98, {g_popup_handle, 0, 0, 0});
      REXLOG_INFO("[graw] pause menu: the game's question gets its Yes (row {} chosen)", PopupChoice(base));
      PostPick(kPopupYes);
    }
  } else if (g_own.answer_yes && now > g_popup_hidden_until) {
    g_own.answer_yes = false;
    REXLOG_WARN("[graw] pause menu: the game asked nothing; its own menu goes on");
  }
  if (!list || !REXCVAR_GET(graw_pause_menu)) {
    // Left by a pick, or by the game itself; or the port's menu was switched off.
    if (g_pause_menu->IsOpen()) {
      REXLOG_INFO("[graw] pause menu: {}", list ? "switched off" : "the game left its pause list");
      g_pause_menu->Close();
    }
    g_own.opened = false;
  } else {
    const uint32_t offered = g_pause_offered;
    if (g_own.opened && !open && g_pause_list_ms - g_own.picked_ms > 1500) {
      g_own.opened = false;  // the pick changed nothing: never a pause without a menu
    }
    if (!g_own.opened || (open && offered != g_own.offered)) {
      REXLOG_INFO("[graw] pause menu: {} (rows offered {:02X})", g_own.opened ? "other rows" : "opened", offered & 0x7E);
      g_own.opened = true;
      g_own.offered = offered;
      g_own.picked_ms = now;
      g_pause_menu->Open(PauseRows());
    }
  }
  g_pause_menu_up = g_pause_menu->HidesGameMenu();
  graw::SetMenuMouseOff(g_pause_menu_up);  // it has the mouse itself
  g_own.ctx = nullptr;
}

bool IsB(uint8_t* base, uint32_t i) {
  return i < 16 && REX_LOAD_U32(REX_LOAD_U32(0x8264BA54) + 4 * (0x60 + i)) == kButtonB;
}
}  // namespace

// --- The mouse on the rows of the campaign's menus (graw_campaign_mouse_rows; NOTES 70) ----------------------------
// The same idea as GRAW 2's campaign (its graw2_menu_point.cpp), on this game's older MAGMA:
//   page   : + 8 / + 0xC its widgets (pointers), + 0x20 bit 0x40 = shown, + 0x24 the widget with the focus
//   widget : + 8 its object, + 0x18 bit 0x80 = shown, + 0x4C bit 0x40 = can have the focus, bit 0x10 = has it;
//            vtable + 0xC / + 0x10 = gained / lost the focus (they tell the script, which shows the row's text)
//   object : vtable + 0xC its type; a menu row is type 2, 3 or 4 (vtables 0x82001410, 0x82000D68, 0x82000DB8), bounds
//            sub_82364718(object, out: {x0, x1, y0, y1} s16)
//   list   : an object of type 10, vtable 0x820007A8 (the Yes / No of a question): + 0x2C its row template, + 0x6C / + 0x70
//            its rows (56 bytes each), + 0xA8 the chosen one; sub_823469F0(list, row, place) draws a row
//   the renderer (0x8264BC20): u8 + 0 places on its stack, 12 bytes each from + 4: + 8 / + 0xA x and y, already added up
// All menus are drawn by sub_8216E9F8, a page by sub_82343A40. The keys go to the page on top of two stacks (the menu
// manager + 0x1F4 and + 0x210, 8 bytes an entry; sub_8216E6A0). The D-pad moves the focus in sub_82351338: old "lost",
// new "gained"; sub_8234D698(page, widget) does the same and writes the page's focus too, as the script's own
// "focus this row" (sub_82170568). In a list a D-pad step is sub_82345FC8(list, row, 0, 1), then the widget's "gained"
// once more (sub_82346E80). The game picks a row when A is let go, so a click settles its row at once and the pointer moves
// nothing until that press is over.
REXCVAR_DEFINE_BOOL(graw_campaign_mouse_rows, true, "GRAW",
                    "Campaign menus: moving the mouse over a row selects it (off = the wheel and keys only)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DECLARE(bool, graw_log_menu_mouse);

namespace {
struct MenuRow {
  uint32_t page, widget;
  int index;           // the list's row, -1 = a widget of its own
  int x0, x1, y0, y1;  // 1280x720
};
thread_local bool t_drawing_menus = false;
thread_local uint32_t t_drawn_page = 0;
thread_local std::vector<MenuRow> t_rows;
std::mutex g_rows_mutex;
std::vector<MenuRow> g_shown_rows;  // the last picture's, from the drawing thread to the one that hands out the keys

bool GuestHeap(uint32_t a) { return a >= 0x40000000u && a < 0xC0000000u && !(a & 3); }

template <typename F>
void ForEachWidget(uint8_t* base, uint32_t page, F&& f) {
  const uint32_t begin = REX_LOAD_U32(page + 8), end = REX_LOAD_U32(page + 0xC);
  if (!GuestHeap(begin) || end < begin || end - begin > 4 * 256) return;
  for (uint32_t p = begin; p < end; p += 4) {
    const uint32_t widget = REX_LOAD_U32(p);
    if (GuestHeap(widget)) f(widget);
  }
}

// A page is about to be drawn: where its rows will be.
void NoteMenuRows(PPCContext& ctx, uint8_t* base, uint32_t page) {
  constexpr uint32_t kRowVtables[] = {0x82001410, 0x82000D68, 0x82000DB8};
  if (!t_drawing_menus || !GuestHeap(page) || !(REX_LOAD_U8(page + 0x20) & 0x40)) return;
  const uint32_t renderer = REX_LOAD_U32(0x8264BC20), depth = renderer ? REX_LOAD_U8(renderer) : 0;
  const uint32_t place = depth ? renderer + 4 + (depth - 1) * 12 : 0;
  const int px = place ? int16_t(REX_LOAD_U16(place + 8)) : 0, py = place ? int16_t(REX_LOAD_U16(place + 10)) : 0;
  const uint32_t out = ((ctx.r1.u32 - 0x200) & ~15u) + 0x100;  // free space in CallGuest's frame
  ForEachWidget(base, page, [&](uint32_t widget) {
    const uint32_t object = REX_LOAD_U32(widget + 8);
    if (!GuestHeap(object) || !(REX_LOAD_U8(widget + 0x18) & 0x80)) return;
    const uint32_t vtable = REX_LOAD_U32(object);
    if (std::find(std::begin(kRowVtables), std::end(kRowVtables), vtable) == std::end(kRowVtables)) return;
    REX_STORE_U32(out, 0);
    REX_STORE_U32(out + 4, 0);
    CallGuest(ctx, base, sub_82364718, {object, out});
    const auto at = [&](uint32_t i) { return int(int16_t(REX_LOAD_U16(out + i * 2))); };
    const MenuRow row{page, widget, -1, px + at(0), px + at(1), py + at(2), py + at(3)};
    if (row.x1 > row.x0 && row.y1 > row.y0 && t_rows.size() < 256) t_rows.push_back(row);
  });
}

// A list's row is about to be drawn at `place` (x and y, s16, at + 8 and + 0xA): its template's bounds there.
void NoteListRow(PPCContext& ctx, uint8_t* base, uint32_t list, int index, uint32_t place) {
  if (!t_drawing_menus || !t_drawn_page || REX_LOAD_U32(list) != kListVtable) return;
  const uint32_t row_template = REX_LOAD_U32(list + 0x2C);
  if (!GuestHeap(row_template) || index < 0) return;
  uint32_t widget = 0;
  ForEachWidget(base, t_drawn_page, [&](uint32_t w) {
    if (REX_LOAD_U32(w + 8) == list) widget = w;
  });
  if (!widget) return;  // a list inside something else: not one the page gives keys to
  const int px = int16_t(REX_LOAD_U16(place + 8)), py = int16_t(REX_LOAD_U16(place + 10));
  const uint32_t out = ((ctx.r1.u32 - 0x200) & ~15u) + 0x100;
  REX_STORE_U32(out, 0);
  REX_STORE_U32(out + 4, 0);
  CallGuest(ctx, base, sub_82343530, {row_template, out});
  const auto at = [&](uint32_t i) { return int(int16_t(REX_LOAD_U16(out + i * 2))); };
  const MenuRow row{t_drawn_page, widget, index, px + at(0), px + at(1), py + at(2), py + at(3)};
  if (row.x1 > row.x0 && row.y1 > row.y0 && t_rows.size() < 256) t_rows.push_back(row);
}

// The row gets the focus, as from a D-pad step.
void ChooseMenuRow(PPCContext& ctx, uint8_t* base, const MenuRow& row) {
  if (REX_LOAD_U32(row.page + 0x24) != row.widget) CallGuest(ctx, base, sub_8234D698, {row.page, row.widget});
  if (row.index < 0) return;
  CallGuest(ctx, base, sub_82345FC8, {REX_LOAD_U32(row.widget + 8), uint32_t(row.index), 0, 1});
  const uint32_t gained = REX_LOAD_U32(REX_LOAD_U32(row.widget) + 12);
  if (PPCFunc* fn = rex::runtime::ResolveIndirectFunction(gained)) CallGuest(ctx, base, fn, {row.widget});
}

// The page the keys go to, 0 = none with rows.
uint32_t KeyPage(uint8_t* base, const std::vector<MenuRow>& rows) {
  const uint32_t manager = REX_LOAD_U32(0x8264BA54);
  if (!manager) return 0;
  for (uint32_t stack : {manager + 0x210, manager + 0x1F4}) {
    const uint32_t begin = REX_LOAD_U32(stack + 4), end = REX_LOAD_U32(stack + 8);
    if (!GuestHeap(begin) || end < begin + 8) continue;
    const uint32_t page = REX_LOAD_U32(end - 8);
    for (const MenuRow& r : rows) {
      if (r.page == page) return page;
    }
  }
  return 0;
}

// Once per read of the pads, on the menus' own thread. A mouse that doesn't move leaves the focus to the keys and pad.
void PointAtMenuRows(PPCContext& ctx, uint8_t* base) {
  static float last_u = -1.0f, last_v = -1.0f;
  static uint32_t last_clicks = 0;
  float u = 0.0f, v = 0.0f;
  if (!REXCVAR_GET(graw_campaign_mouse_rows) || g_pause_menu_up || !graw::PointerInMenu(&u, &v)) {
    graw::SetPointerOnRow(graw::PointerRow::kUnknown);
    last_u = last_v = -1.0f;  // where the pointer is when the next menu opens is no move
    return;
  }
  std::vector<MenuRow> rows;
  {
    std::lock_guard<std::mutex> lock(g_rows_mutex);
    rows = g_shown_rows;
  }
  const int x = int(u * 1280.0f), y = int(v * 720.0f);
  const uint32_t page = KeyPage(base, rows), focus = page ? REX_LOAD_U32(page + 0x24) : 0;
  static int64_t logged_ms = 0;
  if (REXCVAR_GET(graw_log_menu_mouse) && SteadyMs() - logged_ms > 1000) {
    logged_ms = SteadyMs();
    REXLOG_INFO("[graw] menu rows: {} drawn, keys go to page {:08X}, pointer {} {}", rows.size(), page, x, y);
    for (const MenuRow& r : rows) {
      REXLOG_INFO("[graw] menu rows:   page {:08X} widget {:08X} row {} flags {:02X} x {}..{} y {}..{}", r.page, r.widget,
                  r.index, REX_LOAD_U8(r.widget + 0x4C), r.x0, r.x1, r.y0, r.y1);
    }
  }
  if (last_u < 0.0f) last_u = u, last_v = v;
  const uint32_t clicks = graw::MenuClicks();
  const bool clicked = clicks != last_clicks;
  last_clicks = clicks;
  // On pages without rows too, or the next page would take a move made there for one of its own.
  const bool moved = u != last_u || v != last_v;
  if (!graw::MenuClickPlaying() || clicked) last_u = u, last_v = v;
  // Pages whose focus is on something else than these rows: the click is the A it always was.
  if (std::none_of(rows.begin(), rows.end(), [&](const MenuRow& r) { return r.page == page && r.widget == focus; })) {
    graw::SetPointerOnRow(graw::PointerRow::kUnknown);
    return;
  }
  // A row's bounds hold its glow too, so neighbours can overlap: the one whose middle is nearest.
  const MenuRow* hit = nullptr;
  for (const MenuRow& r : rows) {
    if (r.page != page || x < r.x0 || x >= r.x1 || y < r.y0 || y >= r.y1) continue;
    if (!hit || std::abs(2 * y - r.y0 - r.y1) < std::abs(2 * y - hit->y0 - hit->y1)) hit = &r;
  }
  bool usable = false, focused = false;
  if (hit) {
    ForEachWidget(base, page, [&](uint32_t widget) {  // still there?
      if (widget != hit->widget) return;
      usable = (REX_LOAD_U8(widget + 0x18) & 0x80) && (REX_LOAD_U8(widget + 0x4C) & 0x40);
      focused = widget == focus;
      if (hit->index < 0) return;
      const uint32_t list = REX_LOAD_U32(widget + 8);
      const uint32_t begin = REX_LOAD_U32(list + 0x6C), end = REX_LOAD_U32(list + 0x70);
      usable = usable && REX_LOAD_U32(list) == kListVtable && begin && begin + uint32_t(hit->index + 1) * 56 <= end;
      focused = focused && int16_t(REX_LOAD_U16(list + kListChosen)) == hit->index;
    });
  }
  graw::SetPointerOnRow(usable ? graw::PointerRow::kOnRow : graw::PointerRow::kBesideRows);
  if (!usable || focused || !(clicked || (moved && !graw::MenuClickPlaying()))) return;
  if (REXCVAR_GET(graw_log_menu_mouse)) {
    REXLOG_INFO("[graw] menu mouse: widget {:08X} -> {:08X} row {}{}", focus, hit->widget, hit->index, clicked ? " (click)" : "");
  }
  ChooseMenuRow(ctx, base, *hit);
  g_pc.focus_at_button = g_pc.focus;  // PC SETTINGS scrolls when a step leaves its first or last row
}
}  // namespace

// sub_823469F0(list, row, place): draws one row of a list.
REX_HOOK_RAW(sub_823469F0) {
  NoteListRow(ctx, base, ctx.r3.u32, int16_t(ctx.r4.u32), ctx.r5.u32);
  __imp__sub_823469F0(ctx, base);
}

// All menus of a picture are drawn.
REX_HOOK_RAW(sub_8216E9F8) {
  t_rows.clear();
  t_drawing_menus = REXCVAR_GET(graw_campaign_mouse_rows) && graw::MenuShown();
  __imp__sub_8216E9F8(ctx, base);
  t_drawing_menus = false;
  std::lock_guard<std::mutex> lock(g_rows_mutex);
  g_shown_rows.swap(t_rows);
}

REX_HOOK_RAW(sub_8216E7B0) {
  ++g_menu_polls;
  if (g_close_pc_page) {
    g_close_pc_page = false;
    g_fake_b = 1;
    REXLOG_INFO("[graw] PC SETTINGS: the page closes (a B press)");
  }
  RunPauseMenu(ctx, base);
  PointAtMenuRows(ctx, base);
  g_in_poll = true;
  __imp__sub_8216E7B0(ctx, base);
  g_in_poll = false;
  // A key capture ended (a key row has its new key, or Esc kept the old one): the page draws again.
  if (g_pc.mode == PcPage::Mode::kCategory && graw::SettingsGeneration() != g_pc.generation) ShowPcPage(ctx, base);
  if (g_fake_b == 1) {
    g_fake_b = 2;
  } else if (g_fake_b == 2) {
    g_fake_b = 0;
  }
}

REX_HOOK_RAW(sub_8212BF20) {  // (input, user, button): went down this frame
  if (g_fake_b && g_in_poll && ctx.r4.u32 == 0 && IsB(base, ctx.r5.u32)) {
    ctx.r3.u64 = g_fake_b == 1 ? 1 : 0;
    return;
  }
  __imp__sub_8212BF20(ctx, base);
}

REX_HOOK_RAW(sub_8212C010) {  // (input, user, button): went up this frame
  if (g_fake_b && g_in_poll && ctx.r4.u32 == 0 && IsB(base, ctx.r5.u32)) {
    ctx.r3.u64 = g_fake_b == 2 ? 1 : 0;
    return;
  }
  __imp__sub_8212C010(ctx, base);
}

// sub_82104B40(handle r3, text r4): the script's "set a row's text" (native 0x940). handle 0x000N0706: N =
// the row's object number in the pause page (1 Statistics .. 6 Quit game). Object = sub_821B7AD8(*(0x8264BA54),
// handle); its component (object + 8) takes the text with sub_8216E568(component, text), a copy. After Quit
// game's text the added rows (objects 8 and 9) get theirs the same way.
REX_HOOK_RAW(sub_82104B40) {
  const uint32_t handle = ctx.r3.u32;
  const std::u16string text = GuestText(base, ctx.r4.u32);
  if (REXCVAR_GET(graw_log_menu_events)) {
    std::string t;
    for (char16_t c : text) t += c >= 32 && c < 127 ? char(c) : '?';
    REXLOG_INFO("[graw] script sets text: handle {:08X} '{}'", handle, t);
  }
  __imp__sub_82104B40(ctx, base);
  const uint32_t n = handle >> 16;
  if (n >= 1 && n <= std::size(kPauseRowKeys)) {
    std::lock_guard lock(g_pause_texts_mutex);
    g_row_texts[handle] = text;
    // Its script gives the list's rows their texts at the start of a mission, Quit game last.
    if (n == std::size(kPauseRowKeys) && (handle & 0xFFFFu) != g_pause_tag) {
      const uint32_t obj = CallGuest(ctx, base, sub_821B7AD8, {REX_LOAD_U32(0x8264BA54), handle});
      if (obj && HoldsKey(base, obj, kRowQuit)) {
        g_pause_tag = handle & 0xFFFFu;
        g_pause_offered = ~0u;
        REXLOG_INFO("[graw] pause menu: the list's rows are 0x000N{:04X}", handle & 0xFFFFu);
      }
    }
  }
  if (n >= 1 && n <= uint32_t(kPageRows)) {
    // Every page's row texts, by handle: the Options page's are kept once its tag is known.
    static std::unordered_map<uint32_t, std::u16string> seen;
    if (!g_pc.tag) seen[handle] = text;
    if (!g_pc.tag && n == 4) {
      const uint32_t obj = CallGuest(ctx, base, sub_821B7AD8, {REX_LOAD_U32(0x8264BA54), handle});
      if (obj && HoldsKey(base, obj, kOptionKeys[3])) {
        g_pc.tag = handle & 0xFFFFu;
        for (uint32_t i = 1; i <= uint32_t(kPageRows); ++i) {
          if (auto it = seen.find(i << 16 | g_pc.tag); it != seen.end()) g_pc.stock[i - 1] = it->second;
        }
        seen.clear();
        REXLOG_INFO("[graw] PC SETTINGS: the Options page's rows are 0x000N{:04X}", g_pc.tag);
      }
    }
    if (g_pc.tag && (handle & 0xFFFFu) == g_pc.tag) g_pc.stock[n - 1] = text;
  }
  if (!REXCVAR_GET(graw_pause_rows) || (handle >> 16) != 6) return;
  MakeRowTexts(base);
  const struct { uint32_t n, key, text; } rows[] = {{8, kRowPcSettings, g_text_pc}, {9, kRowExitGame, g_text_exit}};
  for (const auto& row : rows) {
    const uint32_t h = row.n << 16 | (handle & 0xFFFFu);
    const uint32_t obj = CallGuest(ctx, base, sub_821B7AD8, {REX_LOAD_U32(0x8264BA54), h});
    if (!obj || !HoldsKey(base, obj, row.key)) {
      if (REXCVAR_GET(graw_log_menu_events))
        REXLOG_INFO("[graw] pause menu: handle {:08X} is not the added row {:08X} (object {:08X})", h, row.key, obj);
      continue;
    }
    CallGuest(ctx, base, sub_8216E568, {REX_LOAD_U32(obj + 8), row.text});
    REXLOG_INFO("[graw] pause menu: row {:08X} labelled (handle {:08X})", row.key, h);
  }
}


void graw::SetPauseMenu(std::unique_ptr<rex::ui::PauseMenu> menu) {
  std::lock_guard lock(g_pause_menu_mutex);
  g_pause_menu = std::move(menu);
  g_have_pause_menu = g_pause_menu != nullptr;
}

std::unique_ptr<rex::ui::PauseMenu> graw::TakePauseMenu() {
  std::lock_guard lock(g_pause_menu_mutex);
  g_have_pause_menu = g_pause_menu_up = false;
  return std::move(g_pause_menu);
}

// sub_82104BC8(group, row handle, state): native 0x93B. State 1 = the row can be picked, 0 = not now, 2 = it gets the
// focus. The pause script's state 03, the list, sets Restart's row in every frame; no other state sets it to 0 or 1. The
// menus' pad poll comes before the script in each frame, so it sees what the last frame ended with.
REX_HOOK_RAW(sub_82104BC8) {
  const uint32_t row = ctx.r4.u32, n = row >> 16, tag = g_pause_tag;
  if (tag && (row & 0xFFFFu) == tag && n >= 1 && n <= std::size(kPauseRowKeys)) {
    if (ctx.r5.u32 == 1) {
      g_pause_offered.fetch_or(1u << n);
    } else if (ctx.r5.u32 == 0) {
      g_pause_offered.fetch_and(~(1u << n));
    }
    if (n == 4 && ctx.r5.u32 != 2) {
      g_pause_list_poll = g_menu_polls.load();
      g_pause_list_ms = SteadyMs();
    }
  }
  __imp__sub_82104BC8(ctx, base);
}

// sub_82104C10(row handle): native 0x936, empties a list. The pop-up's opening (fn1B) calls it for its Yes / No, then
// adds the two rows and chooses No.
REX_HOOK_RAW(sub_82104C10) {
  const uint32_t handle = ctx.r3.u32;
  __imp__sub_82104C10(ctx, base);
  const uint32_t obj = CallGuest(ctx, base, sub_821B7AD8, {REX_LOAD_U32(0x8264BA54), handle});
  if (!obj || !HoldsKey(base, obj, kPopupYes)) return;
  g_popup_list = REX_LOAD_U32(obj + 8);
  g_popup_handle = handle;
  g_popup_ms = SteadyMs();
}

// sub_82343A40(page): draws a menu page's rows, panel and title (its list, +8), each with sub_8234FB00.
REX_HOOK_RAW(sub_82343A40) {
  if (g_have_pause_menu && REXCVAR_GET(graw_pause_menu)) {
    const uint32_t page = ctx.r3.u32, tag = g_pause_tag;
    // The list itself: never. The others: not while ours is up or the game's question gets its answer from it.
    if (tag && page && page == PageOf(base, tag)) return;
    if ((g_pause_menu_up && REXCVAR_GET(graw_pause_hide_hud)) || SteadyMs() < g_popup_hidden_until) return;
  }
  NoteMenuRows(ctx, base, ctx.r3.u32);
  const uint32_t outer = std::exchange(t_drawn_page, ctx.r3.u32);
  __imp__sub_82343A40(ctx, base);
  t_drawn_page = outer;
}

// Research (graw_log_menu_events): sub_82351750(sender) tells the listeners at sender+0x2C (vector begin +4,
// end +8, last first; each enabled at +8) of a pick: method +0x10 (listener, sender). One posts the script's
// pick event (sub_821B8390); which one opens a row's popup?
REX_HOOK_RAW(sub_82351750) {
  if (REXCVAR_GET(graw_log_menu_events)) {
    const uint32_t self = ctx.r3.u32, v = self + 0x2C;
    const uint32_t b = REX_LOAD_U32(v + 4), e = REX_LOAD_U32(v + 8);
    std::string list;
    for (uint32_t p = b; p < e && p - b < 4 * 16; p += 4) {
      const uint32_t l = REX_LOAD_U32(p);
      if (!l) continue;
      const uint32_t vt = REX_LOAD_U32(l);
      list += fmt::format(" {:08X}(vt {:08X} m10 {:08X} on {})", l, vt, vt ? REX_LOAD_U32(vt + 0x10) : 0,
                          REX_LOAD_U8(l + 8));
    }
    REXLOG_INFO("[graw] pick listeners of {:08X} (words {:08X} {:08X}) from {:08X} chain{}:{}", self,
                REX_LOAD_U32(self), REX_LOAD_U32(self + 4), uint32_t(ctx.lr), GuestChain(base, ctx.r1.u32, 8), list);
  }
  __imp__sub_82351750(ctx, base);
}

// Research: sub_823518A8(sender), the same kind of loop for a page's close (its listeners post kind 3).
REX_HOOK_RAW(sub_823518A8) {
  if (REXCVAR_GET(graw_log_menu_events)) {
    REXLOG_INFO("[graw] close listeners of {:08X} (words {:08X} {:08X}) from {:08X} chain{}", ctx.r3.u32,
                REX_LOAD_U32(ctx.r3.u32), REX_LOAD_U32(ctx.r3.u32 + 4), uint32_t(ctx.lr),
                GuestChain(base, ctx.r1.u32, 10));
  }
  __imp__sub_823518A8(ctx, base);
}

// sub_821B8390(list r3, event r4): adds a 16-byte event {kind, ?, id, parameter} to the script's event list at
// 0x8266B3DC (read by natives 0x5BE count, 0x5BF kind, 0x93E id, 0x5C1 parameter). Kind 12 / 13: pad button
// down / up (sub_8216E6A0 / sub_8216E728), id = button (0x2F A, 0x30 B). Research log.
REX_HOOK_RAW(sub_821B8390) {
  const uint32_t list = ctx.r3.u32, e = ctx.r4.u32;
  if (REXCVAR_GET(graw_log_menu_events)) {
    REXLOG_INFO("[graw] menu event {:08X} {:08X} {:08X} {:08X} from {:08X} up {:08X}", REX_LOAD_U32(e),
                REX_LOAD_U32(e + 4), REX_LOAD_U32(e + 8), REX_LOAD_U32(e + 12), uint32_t(ctx.lr),
                REX_LOAD_U32(REX_LOAD_U32(ctx.r1.u32) - 8));
  }
  if (REXCVAR_GET(graw_pause_rows) && OnPcPageEvent(ctx, base, e)) return;  // not posted
  if (REXCVAR_GET(graw_pause_rows) && OnMenuEvent(base, e)) return;  // not posted
  __imp__sub_821B8390(ctx, base);
  if (g_reopen_pc_page) {
    g_reopen_pc_page = false;
    static uint32_t pick = 0;
    if (!pick) pick = rex::Runtime::instance()->memory()->SystemHeapAlloc(16);
    REX_STORE_U32(pick, kEventPicked);
    REX_STORE_U32(pick + 4, 0);
    REX_STORE_U32(pick + 8, 0);
    REX_STORE_U32(pick + 12, kRowOptions);
    CallGuest(ctx, base, __imp__sub_821B8390, {list, pick});
    ShowPcPage(ctx, base);
    REXLOG_INFO("[graw] PC SETTINGS: back to the categories");
  }
  if (g_open_pc_page) {
    g_open_pc_page = false;
    if (g_pc.tag) {
      g_pc.mode = PcPage::Mode::kCategories;
      g_pc.focus = g_pc.focus_at_button = 0;
      g_pc.first = g_pc.cat_first = 0;
      graw::BeginSettings();  // changes wait for Apply
      SetTitle(ctx, base, u"PC settings", &g_pc.stock_title);
      ShowPcPage(ctx, base);
      REXLOG_INFO("[graw] PC SETTINGS: opened on the game's Options page");
    } else {
      REXLOG_WARN("[graw] PC SETTINGS: the Options page wasn't seen; it opens as the game's Options");
    }
  }
}

REXCVAR_DEFINE_BOOL(graw_log_camera, false, "GRAW/Debug",
                    "Campaign: log who sets the sound listener from the camera (sub_8239E908, the sound "
                    "device's slot +92) with the matrix, and who reads the cameras' 4/3 aspect default "
                    "(sub_8216D118, sub_8225F060): research for the mouse camera and Hor+, once per chain");

namespace {
bool CameraLogOnce(const char* what, uint8_t* base, uint32_t lr, uint32_t sp) {
  static std::mutex m;
  static std::set<std::string> seen;
  const std::string chain = fmt::format("{:08X}", lr) + GuestChain(base, sp, 12);
  std::lock_guard<std::mutex> lock(m);
  if (seen.size() > 64 || !seen.insert(std::string(what) + chain).second) {
    return false;
  }
  REXLOG_INFO("[graw] camera {} chain {}", what, chain);
  return true;
}
}  // namespace

REXCVAR_DEFINE_DOUBLE(graw_camera_aspect_test, 0.0, "GRAW/Debug",
                      "Campaign test: overwrite the cameras' 4/3 aspect default at 0x8209B07C with this value "
                      "(0 = leave it): does it shape the 3D view (research for Hor+)");

void ApplyCameraAspectTest(uint8_t* base) {
  static bool done = false;
  const double v = REXCVAR_GET(graw_camera_aspect_test);
  if (done || v <= 0.0) {
    return;
  }
  done = true;
  const float f = float(v);
  uint32_t bits;
  std::memcpy(&bits, &f, 4);
  rex::memory::store_and_swap<uint32_t>(base + 0x8209B07C, bits);
  REXLOG_INFO("[graw] camera aspect default 0x8209B07C set to {:.4f} (test)", f);
}

// sub_8239E908(device, matrix r4): 3x3 rows at +0 / +12 / +24, position at +36 -> the listener.
namespace {
std::atomic<uint32_t> g_listener_matrix{0};  // the last matrix handed to the sound listener
// graw_arm_camera_watch [offset]: the SDK's write watch onto the matrix the game hands the sound listener
// (+offset, hex; default 0x20, the front vector's height: NOTES 49), through debug_watch_guest_file: the code
// that writes the camera's matrix each frame (test only).
void ArmCameraWatch(std::string_view args) {
  const uint32_t matrix = g_listener_matrix.load();
  const uint32_t offset = args.empty() ? 0x20u : uint32_t(std::stoul(std::string(args), nullptr, 16));
  const std::string file = rex::cvar::Query<std::string>("debug_watch_guest_file");
  if (!matrix || file.empty()) {
    REXLOG_INFO("[graw] camera watch: no matrix seen yet or no watch file");
    return;
  }
  if (FILE* f = std::fopen(file.c_str(), "wb")) {
    const std::string text = fmt::format("{:08X}:4", matrix + offset);
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    REXLOG_INFO("[graw] camera watch: armed {} (listener matrix {:08X} + {:X})", text, matrix, offset);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_arm_camera_watch, ArmCameraWatch, "GRAW/Debug",
                            "Campaign: the SDK's write watch onto the sound listener's camera matrix: [hex offset]");

// When the scene last handed the sound listener a camera (steady-clock ms): the menu mouse's "no play" signal.
static std::atomic<int64_t> g_listener_ms{0};
static int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

REXCVAR_DEFINE_BOOL(graw_log_look, false, "GRAW/Debug",
                    "Campaign: log the camera's yaw and pitch (from the sound listener's front vector) every frame, to "
                    "measure how the right stick turns it (mouse camera research, NOTES 51)");

namespace graw {
void AffineGameThreadTick();  // graw_debug_tools.cpp: graw_affine_scan game:<command>
}
REX_HOOK_RAW(sub_8239E908) {
  graw::AffineGameThreadTick();
  ApplyCameraAspectTest(base);
  if (REXCVAR_GET(graw_log_look)) {
    auto f = [base](uint32_t a) {
      const uint32_t bits = rex::memory::load_and_swap<uint32_t>(base + a);
      float v;
      std::memcpy(&v, &bits, 4);
      return double(v);
    };
    REXLOG_INFO("[graw] look {} yaw {:.5f} pitch {:.5f}", NowMs(), std::atan2(f(0x826514A4), f(0x826514A0)),
                std::asin(std::clamp(f(0x826514A8), -1.0, 1.0)));
  }
  if (ctx.r4.u32) g_listener_matrix.store(ctx.r4.u32);
  g_listener_ms.store(NowMs());
  if (REXCVAR_GET(graw_log_camera) && ctx.r4.u32) {
    static std::atomic<int> calls{0};
    const int n = calls.fetch_add(1);
    if (CameraLogOnce("listener", base, uint32_t(ctx.lr), ctx.r1.u32) || n % 600 == 0) {
      float f[12];
      for (int i = 0; i < 12; ++i) {
        uint32_t bits = rex::memory::load_and_swap<uint32_t>(base + ctx.r4.u32 + 4 * i);
        std::memcpy(&f[i], &bits, 4);
      }
      REXLOG_INFO("[graw] camera listener call {} matrix {:08X}: {:.3f} {:.3f} {:.3f} | {:.3f} {:.3f} {:.3f} | "
                  "{:.3f} {:.3f} {:.3f} | pos {:.2f} {:.2f} {:.2f}", n, ctx.r4.u32, f[0], f[1], f[2], f[3], f[4],
                  f[5], f[6], f[7], f[8], f[9], f[10], f[11]);
    }
  }
  __imp__sub_8239E908(ctx, base);
}

REX_HOOK_RAW(sub_8216D118) {
  ApplyCameraAspectTest(base);
  if (REXCVAR_GET(graw_log_camera)) {
    CameraLogOnce("aspect-reader-8216D118", base, uint32_t(ctx.lr), ctx.r1.u32);
  }
  __imp__sub_8216D118(ctx, base);
}

REX_HOOK_RAW(sub_8225F060) {
  ApplyCameraAspectTest(base);
  if (REXCVAR_GET(graw_log_camera)) {
    CameraLogOnce("aspect-reader-8225F060", base, uint32_t(ctx.lr), ctx.r1.u32);
  }
  __imp__sub_8225F060(ctx, base);
}

// The menu mouse (graw_menu_mouse.cpp): the game object's "paused" byte, *(0x828F179C) + 0x146: the script native
// sub_820FCDD0 sets it as it starts a pause (the list at +0x184), sub_820E52F8 / sub_820E5320 act only while it is
// set, and the menus' tick sub_821D68D8 skips the play-only updates while it is. Run pwatch1 checks it in play,
// in the pause menu and in the menus before a mission (NOTES 51). Those menus (title, New game, difficulty) don't
// set it: there no scene hands the sound listener a camera, so 300 ms without one counts as a menu too (GRAW 2's
// "no play" signal); loading screens with it.
bool graw::MenuShown() {
  auto* runtime = rex::Runtime::instance();
  if (!runtime) return false;
  if (NowMs() - g_listener_ms.load() > 300) return true;
  const uint8_t* base = runtime->virtual_membase();
  auto load = [base](uint32_t a) {
    const uint8_t* q = base + a;
    return uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3];
  };
  // No player yet: the title and the menus before a mission (the title menu has a 3D scene, so the
  // listener keeps going; NOTES 51, amat1: the player list *(0x828F1804) holds no player at +0x1C there).
  const uint32_t players = load(0x828F1804);
  if (players >= 0x40000000u && players < 0xA0000000u && load(players + 0x1C) == 0) return true;
  const uint32_t game = load(0x828F179C);
  if (game < 0x40000000u || game >= 0xA0000000u) return false;
  return base[game + 0x146] != 0;
}

// Campaign Hor+ research (NOTES 51): sub_824D8C38(ring r3, dirty mask r4, first register r5, shadow r6) copies the
// D3D device's shadow vertex constants into the GPU ring at a draw. graw_find_vs_shadow arms once: at the next such
// copy whose shadow holds the projection (x scale 0x3FB6EA1C at c4.x, y scale 0x4022973x at c5.z), the place is logged
// and the SDK's write watch (debug_watch_guest_file) is set on it, for writes that leave that value: the writer and
// its callers are the code that sets the projection.
namespace {
std::atomic<bool> g_find_vs_shadow{false};
void FindVsShadow(std::string_view) { g_find_vs_shadow = true; }
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_find_vs_shadow, FindVsShadow, "GRAW/Debug",
                            "Campaign: find the projection in the D3D device's shadow constants at the next draw and "
                            "watch its writer (needs debug_watch_guest_file; test only)");

REX_HOOK_RAW(sub_824D8C38) {
  if (g_find_vs_shadow.load(std::memory_order_relaxed)) {
    const uint32_t shadow = ctx.r6.u32, first = ctx.r5.u32, lr = uint32_t(ctx.lr);
    static int seen = 0;
    if (seen < 4 || seen % 5000 == 0) {
      // What the first 12 registers hold (c4 .. c7: the projection by the draw log).
      std::string regs;
      for (uint32_t r = 0; r < 12; ++r) {
        regs += fmt::format(" c{}:", r);
        for (uint32_t k = 0; k < 4; ++k) {
          const uint32_t bits = REX_LOAD_U32(shadow + r * 16 + k * 4);
          float v;
          std::memcpy(&v, &bits, 4);
          regs += fmt::format(" {:.4g}", v);
        }
      }
      REXLOG_INFO("[graw] vs shadow: copy {} shadow {:08X} first {} mask {:016X} lr {:08X}{}", seen, shadow, first,
                  ctx.r4.u64, lr, shadow == 0x40024100u ? regs : std::string());
    }
    ++seen;
    for (uint32_t o = 0; o + 24 <= 512 * 16; o += 4) {
      const uint32_t x = REX_LOAD_U32(shadow + o), y = REX_LOAD_U32(shadow + o + 24);  // c5.z (vsw3)
      if ((x & 0xFFFFFFF0u) != 0x3FB6EA10u || (y & 0xFFFFFFF0u) != 0x40229730u) continue;
      g_find_vs_shadow = false;
      REXLOG_INFO("[graw] vs shadow: projection at {:08X} (shadow {:08X} +{:X}, first register {}, mask {:016X}, lr "
                  "{:08X}): {:08X}",
                  shadow + o, shadow, o, first, ctx.r4.u64, lr, x);
      const std::string file = rex::cvar::Query<std::string>("debug_watch_guest_file");
      if (!file.empty()) {
        if (FILE* f = std::fopen(file.c_str(), "wb")) {
          const std::string watch = fmt::format("{:08X}:4={:08X}", shadow + o, x);
          std::fwrite(watch.data(), 1, watch.size(), f);
          std::fclose(f);
          REXLOG_INFO("[graw] vs shadow: write watch armed on {}", watch);
        }
      }
      break;
    }
  }
  __imp__sub_824D8C38(ctx, base);
}

// Mouse camera research (NOTES 51): sub_820DC230(action r3) is the script's read of an input action (a float in
// f1; sread1: the right stick's x comes this way, as (x - 0.07) / 0.93, and the script then applies its own dead
// zone of 0.35). graw_log_inputs logs each action's value when it changes; graw_input_scale_test multiplies every
// analog value over 0.05 by that number (test only: do values past 1 turn the aim faster, without the ramp?).
REXCVAR_DEFINE_BOOL(graw_log_inputs, false, "GRAW/Debug",
                    "Campaign: log the script's input actions (sub_820DC230) when their value changes");
REXCVAR_DEFINE_DOUBLE(graw_input_scale_test, 1.0, "GRAW/Debug",
                      "Campaign test: multiply the script's analog input values (over 0.05) by this (1 = off)");

REX_HOOK_RAW(sub_820DC230) {
  // r3: the pad (stored at 828F1298); r4: the action, passed on to the pad's lookup (iscale1: r3 alone was 0).
  const uint32_t action = (ctx.r3.u32 & 0xFF) << 16 | (ctx.r4.u32 & 0xFFFF);
  __imp__sub_820DC230(ctx, base);
  const double scale = REXCVAR_GET(graw_input_scale_test);
  if (scale != 1.0 && std::abs(ctx.f1.f64) > 0.05 && std::abs(ctx.f1.f64) < 1.01) ctx.f1.f64 *= scale;
  if (REXCVAR_GET(graw_log_inputs)) {
    static std::mutex m;
    static std::map<uint32_t, double> last;
    std::lock_guard lock(m);
    auto [it, fresh] = last.try_emplace(action, ctx.f1.f64);
    if (fresh || std::abs(it->second - ctx.f1.f64) > 0.02) {
      it->second = ctx.f1.f64;
      REXLOG_INFO("[graw] input action {:06X} = {:.4f}", action, ctx.f1.f64);
    }
  }
}

// --- Keyboard prompts in the campaign's menus (NOTES 51) ---------------------------------------------------------
// The campaign's pages draw every text through sub_82171228(text object r3, characters r4: big-endian UTF-16,
// 0-ended), each frame (pdraw1; the button bar's "Select" drew live after a write, ppoke1). With keyboard
// prompts (the SDK's input_prompts: auto after a key or the mouse, or keyboard) the bar's words get the bound
// key in front: "[Enter] Select", "[Backspace] Back". Only those whole words change (the bar's: Select, Accept,
// Continue -> A; Back, Cancel -> B); the pad pictures stay (not found yet). Switch: graw_campaign_key_prompts.
REXCVAR_DEFINE_BOOL(graw_campaign_key_prompts, true, "GRAW",
                    "Campaign menus with keyboard prompts: the button bar's words get the bound key in front "
                    "(\"[Enter] Select\", \"[Backspace] Back\"); off = the words as on the console");

namespace {
std::string CampaignMenuKey(const char* cvar, std::initializer_list<const char*> prefer) {
  const std::string bind = rex::cvar::Query<std::string>(cvar);
  std::vector<std::string> tokens;
  for (size_t at = 0; at <= bind.size();) {
    const size_t comma = std::min(bind.find(',', at), bind.size());
    if (comma > at) tokens.push_back(bind.substr(at, comma - at));
    at = comma + 1;
  }
  for (const char* want : prefer)
    for (const auto& t : tokens)
      if (t == want) return rex::input::KeyLabel(t);
  return tokens.empty() ? std::string() : rex::input::KeyLabel(tokens.front());
}

bool TextIs(uint8_t* base, uint32_t at, std::string_view word) {
  for (char c : word) {
    if (REX_LOAD_U16(at) != uint16_t(uint8_t(c))) return false;
    at += 2;
  }
  return REX_LOAD_U16(at) == 0;
}
}  // namespace

REX_HOOK_RAW(sub_82171228) {
  const uint32_t text = ctx.r4.u32;
  if (text >= 0x40000000u && text < 0xA0000000u && REXCVAR_GET(graw_campaign_key_prompts) &&
      rex::input::PromptFamily() == rex::input::InputFamily::kKeyboardMouse) {
    // The words and which button's keys they get (0 = A, 1 = B).
    static const struct { const char* word; int button; } kWords[] = {
        {"Select", 0}, {"Accept", 0}, {"Continue", 0}, {"Back", 1}, {"Cancel", 1}};
    static uint32_t buffers = 0;  // one 128-character text per word, rebuilt when the keys change
    static std::string built[std::size(kWords)];
    for (size_t i = 0; i < std::size(kWords); ++i) {
      if (!TextIs(base, text, kWords[i].word)) continue;
      std::string key = kWords[i].button == 0 ? CampaignMenuKey("keybind_a", {"Return", "Space"})
                                                    : CampaignMenuKey("keybind_b", {"Backspace", "Escape"});
      if (key.empty()) break;
      // The B word sits before the A picture (axkp1: "[Backspace] Back" ran into it): a short name.
      if (key == "Backspace") key = "Bksp";
      if (!buffers) buffers = rex::Runtime::instance()->memory()->SystemHeapAlloc(256 * uint32_t(std::size(kWords)));
      if (!buffers) break;
      const uint32_t out = buffers + uint32_t(i) * 256;
      const std::string line = "[" + key + "] " + kWords[i].word;
      if (built[i] != line) {
        uint32_t p = out;
        for (char c : line.substr(0, 126)) REX_STORE_U16(p, uint16_t(uint8_t(c))), p += 2;
        REX_STORE_U16(p, 0);
        built[i] = line;
      }
      ctx.r4.u64 = out;
      break;
    }
  }
  __imp__sub_82171228(ctx, base);
}

// --- Campaign Hor+ test (NOTES 51) --------------------------------------------------------------------------
// sub_821820C8(view r3, ...) builds a view's projection (vproj1): aspect = viewport width / height (u16 at
// view+604 / +606, kept at +588), then for a perspective view (view+8 != 1) sub_8212B1B0(out r3, vertical FOV
// f1, aspect f2, near f3, far f4); the matrices at view+140 / +332 follow, and the upload (sub_82181730, vsw4)
// and the game's own culling and screen markers use them. With graw_wide_aspect_test (the picture's shape, wider
// than 16:9) the aspect given to sub_8212B1B0 is that shape for screen-shaped views (16:9 viewports): more of
// the world at the sides, the same height (Hor+). Shadow maps and other square views are left alone.
//
// graw_campaign_fov: the same call gets a taller (so also wider) angle in the player's own view. The console's 0.75
// rad (70 degrees across at 16:9) gets the full step; narrower ones less, so a scope keeps its zoom; scripted cameras,
// menus and the small Cross-Com pictures (640x360) none. The game's culling and markers follow the projection.
REXCVAR_DECLARE(double, graw_wide_aspect_test);
REXCVAR_DECLARE(double, graw_campaign_fov);
namespace {
thread_local bool t_screen_view = false;
thread_local bool t_player_view = false;

double PlayerFov(double fov) {
  constexpr double kStockAcross = 70.0, kHalfDegree = 3.14159265358979323846 / 360.0, kFull = 0.70, kNone = 0.35;
  const double want = std::clamp(REXCVAR_GET(graw_campaign_fov), kStockAcross, 110.0);
  const double share = std::clamp((fov - kNone) / (kFull - kNone), 0.0, 1.0);
  const double wider = 1.0 + (std::tan(want * kHalfDegree) / std::tan(kStockAcross * kHalfDegree) - 1.0) * share;
  return 2.0 * std::atan(std::tan(fov * 0.5) * wider);
}
}
// The HUD's corners at the picture's sides in play, not in the menus (the menus are drawn by the same shader and
// keep their layout): ui_wide_hud follows graw::MenuShown, checked every 50 ms from the first view built.
REXCVAR_DECLARE(bool, graw_campaign_wide_hud);
namespace {
void StartWideHudSwitch() {
  static std::once_flag once;
  std::call_once(once, [] {
    std::thread([] {
      int last = -1;
      for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        const bool want = REXCVAR_GET(graw_campaign_wide_hud) && !graw::MenuShown();
        if (int(want) == last) continue;
        last = int(want);
        rex::cvar::SetFlagByName("ui_wide_hud", want ? "true" : "false");
        REXLOG_INFO("[graw] wide HUD: corners {}", want ? "at the picture's sides (play)" : "in the 16:9 frame (menus)");
      }
    }).detach();
  });
}
}  // namespace
REX_HOOK_RAW(sub_821820C8) {
  const uint32_t view = ctx.r3.u32;
  const double shape = REXCVAR_GET(graw_wide_aspect_test);
  bool screen = false;
  if (shape > 16.0 / 9.0 + 0.01) StartWideHudSwitch();
  if (shape > 16.0 / 9.0 + 0.01 && view >= 0x40000000u && view < 0xA0000000u && REX_LOAD_U32(view + 8) != 1) {
    const uint32_t w = REX_LOAD_U16(view + 604), h = REX_LOAD_U16(view + 606);
    screen = h && std::abs(double(w) / h - 16.0 / 9.0) < 0.02;
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) < 6) REXLOG_INFO("[graw] wide: view {:08X} {}x{}{}", view, w, h, screen ? " widened" : "");
  }
  t_player_view = false;
  if (REXCVAR_GET(graw_campaign_fov) > 70.01 && view >= 0x40000000u && view < 0xA0000000u &&
      REX_LOAD_U32(view + 8) != 1 && graw::PlayerCamera() && !graw::MenuShown()) {
    const uint32_t w = REX_LOAD_U16(view + 604), h = REX_LOAD_U16(view + 606);
    t_player_view = w >= 1024 && h && std::abs(double(w) / h - 16.0 / 9.0) < 0.02;
  }
  t_screen_view = screen;
  __imp__sub_821820C8(ctx, base);
  t_screen_view = t_player_view = false;
}
REX_HOOK_RAW(sub_8212B1B0) {
  if (t_player_view) {
    t_player_view = false;
    const double fov = ctx.f1.f64;
    ctx.f1.f64 = float(PlayerFov(fov));
    static float last = 0.0f;
    static int left = 40;
    if (std::abs(float(fov) - last) > 0.02f && left > 0) {
      --left;
      last = float(fov);
      REXLOG_INFO("[graw] field of view: {:.4f} -> {:.4f} rad", fov, ctx.f1.f64);
    }
  }
  if (t_screen_view) {
    t_screen_view = false;  // the view's own perspective only
    ctx.f2.f64 = REXCVAR_GET(graw_wide_aspect_test);
  }
  __imp__sub_8212B1B0(ctx, base);
}
// graw_find_view_proj: on the next upload of a view whose projection has the game's x scale (1.429), the SDK's
// write watch on that view's +332 for writes of that value (needs --debug_watch_guest_file): the code that builds it.
std::atomic<bool> g_find_view_proj{false};
void FindViewProj(std::string_view) { g_find_view_proj = true; }
REXCVAR_DEFINE_COMMAND_ARGS(graw_find_view_proj, FindViewProj, "GRAW/Debug",
                            "Campaign Hor+ research: write watch on the next 3D view's projection (view+332)");

REX_HOOK_RAW(sub_82181730) {
  const uint32_t view = ctx.r3.u32;
  if (g_find_view_proj.load(std::memory_order_relaxed) && view >= 0x40000000u && view < 0xA0000000u) {
    for (uint32_t off : {332u, 460u, 524u}) {
      const uint32_t x = REX_LOAD_U32(view + off);
      if ((x & 0xFFFFFFF0u) != 0x3FB6EA10u) continue;
      g_find_view_proj = false;
      const std::string file = rex::cvar::Query<std::string>("debug_watch_guest_file");
      const std::string watch = fmt::format("{:08X}:4={:08X}", view + off, x);
      if (FILE* f = file.empty() ? nullptr : std::fopen(file.c_str(), "wb")) {
        std::fwrite(watch.data(), 1, watch.size(), f);
        std::fclose(f);
      }
      REXLOG_INFO("[graw] view projection: view {:08X} +{} = {:08X}, write watch {}", view, off, x, watch);
      break;
    }
  }
  __imp__sub_82181730(ctx, base);
}

// Direct3D's GPU waits (graw_fence_wait.h).
GRAW_FENCE_HOOKS(sub_824E0A00, sub_824D6A60, sub_824D6B10)
