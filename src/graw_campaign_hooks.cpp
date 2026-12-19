// graw_campaign.exe (Yeti_Final_Xenon.exe): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

#include "campaign/generated/default/grawsp_init.h"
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


REXCVAR_DEFINE_BOOL(graw_log_texts, false, "GRAW/Debug",
                    "Campaign: log every language-file text the game asks for (key, text, callers)");

// Natives the script calls right after the pause rows' texts are fetched (graw_log_texts; research).
std::atomic<int> g_native_log_left{0};

// sub_820D80F0(vm r3, instruction r4): a script "call native" step. Native = *(vm + 4 * ((u16 at
// instruction & 0x1FFF) + 17)); its arguments are the u32s below the script stack top *(vm + 8).
REX_HOOK_RAW(sub_820D80F0) {
  if (g_native_log_left.load(std::memory_order_relaxed) > 0) {
    --g_native_log_left;
    const uint32_t vm = ctx.r3.u32, insn = ctx.r4.u32;
    const uint32_t index = REX_LOAD_U16(insn) & 0x1FFFu;
    const uint32_t fn = REX_LOAD_U32(vm + 4 * (index + 17)), top = REX_LOAD_U32(vm + 8);
    REXLOG_INFO("[graw] native {:04X} sub_{:08X} sig {:02X} stack {:08X} {:08X} {:08X} {:08X}", index, fn,
                REX_LOAD_U8(insn + 3), REX_LOAD_U32(top - 4), REX_LOAD_U32(top - 8), REX_LOAD_U32(top - 12),
                REX_LOAD_U32(top - 16));
  }
  __imp__sub_820D80F0(ctx, base);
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
REX_HOOK_RAW(sub_82406508) {
  const uint32_t buf = ctx.r4.u32, len = ctx.r5.u32, ov = ctx.r7.u32, lr = uint32_t(ctx.lr), sp = ctx.r1.u32;
  const uint32_t up = REX_LOAD_U32(REX_LOAD_U32(sp) - 8), up2 = REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(sp)) - 8);
  __imp__sub_82406508(ctx, base);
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

namespace {
struct MagmaStream {
  uint32_t pos = 0;
  std::string head;     // first bytes: "MAGMA", byte order, version, u32 length + package name
  bool target = false;  // the logged package
};
std::mutex g_magma_mutex;
std::map<uint32_t, MagmaStream> g_magma_streams;  // by inner stream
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
  if (!REXCVAR_GET(graw_log_magma_page).empty()) {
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
  const std::string& want = REXCVAR_GET(graw_log_magma_page);
  __imp__sub_8236CCB0(ctx, base);
  if (want.empty()) return;
  std::lock_guard<std::mutex> lock(g_magma_mutex);
  auto it = g_magma_streams.find(inner);
  if (it == g_magma_streams.end()) return;
  MagmaStream& st = it->second;
  const uint8_t* p = base + dst;
  if (st.head.size() < 64) st.head.append(reinterpret_cast<const char*>(p), std::min<uint32_t>(n, 64));
  if (!st.target && st.head.size() >= 18 && st.head.find(want) != std::string::npos) {
    st.target = true;
    REXLOG_INFO("[graw] magma package {} in stream {:08X} at {}", want, inner, st.pos);
  }
  if (st.target) {
    std::string hex;
    for (uint32_t i = 0; i < std::min<uint32_t>(n, 48); ++i) hex += fmt::format("{:02x}", p[i]);
    REXLOG_INFO("[mg] {:6} {:4} {} lr {:08X} caller {:08X}", st.pos, n, hex, lr, REX_LOAD_U32(REX_LOAD_U32(sp) - 8));
  }
  st.pos += n;
}
