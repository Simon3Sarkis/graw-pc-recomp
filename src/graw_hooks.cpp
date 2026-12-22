// graw.exe (front end, default.xex): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <algorithm>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>

#include "generated/default/graw_init.h"
#include "graw_menu_mouse.h"
#include "graw_fence_wait.h"
#include "graw_rs_menu.h"
#include "graw_shader_prep.h"

REXCVAR_DEFINE_BOOL(graw_log_shader_compile, false, "GRAW/Debug",
                    "Log every D3DXCompileShader call of the front end (entry, profile, result)");

namespace {
std::string GuestString(uint8_t* base, uint32_t addr, size_t max = 200) {
  std::string s;
  if (!addr) return "(null)";
  for (size_t i = 0; i < max; ++i) {
    char c = char(REX_LOAD_U8(addr + uint32_t(i)));
    if (!c) break;
    s.push_back(c);
  }
  return s;
}
}  // namespace

// sub_822272F0: D3DXCompileShader(src, len, defines, include, entry, profile, flags, ppShader, ppErrors,
// ppConstants), the XDK's HLSL compiler linked into the XEX. The front end compiles its embedded HLSL at
// start (blit shaders at 0x8203AE30...). Boot 1 crashed calling into an empty result: logging only.
REX_HOOK_RAW(sub_822272F0) {
  const uint32_t src = ctx.r3.u32, len = ctx.r4.u32, entry = ctx.r7.u32, profile = ctx.r8.u32,
                 flags = ctx.r9.u32, pp_shader = ctx.r10.u32;
  const uint32_t lr = uint32_t(ctx.lr);
  // 9th argument (ppErrors) on the caller's stack (parameter area at sp+0x54).
  const uint32_t pp_errors = REX_LOAD_U32(ctx.r1.u32 + 0x54);
  __imp__sub_822272F0(ctx, base);
  if (REXCVAR_GET(graw_log_shader_compile) || ctx.r3.s32 < 0) {
    const uint32_t errors = pp_errors ? REX_LOAD_U32(pp_errors) : 0;
    if (errors) {
      // ID3DXBuffer: vtable, then fields; print each word and any text it points at.
      for (uint32_t i = 0; i < 6; ++i) {
        const uint32_t w = REX_LOAD_U32(errors + 4 * i);
        REXLOG_INFO("[graw]   errors+{:X} = {:08X} {}", 4 * i, w,
                    (w >= 0x40000000 && w < 0xA0000000) ? GuestString(base, w, 400) : "");
      }
    }
    const uint32_t shader = pp_shader ? REX_LOAD_U32(pp_shader) : 0;
    REXLOG_INFO("[graw] D3DXCompileShader from {:08X}: entry '{}' profile '{}' flags {:X} len {} -> hr {:08X} "
                "shader {:08X}; source starts '{}'",
                lr, GuestString(base, entry), GuestString(base, profile), flags, len, ctx.r3.u32, shader,
                GuestString(base, src, 60));
  }
  // The compiled ID3DXBuffer (vtable, 1, size, data pointer): the container at its data pointer goes to
  // the shader prep like the constant table reader's containers. Shaders compiled by D3DXCompileShader
  // and used straight without a constant lookup (the menu / HDR ones) only pass through here.
  if (ctx.r3.s32 >= 0 && pp_shader) {
    const uint32_t buffer = REX_LOAD_U32(pp_shader);
    if (buffer >= 0x10000 && buffer < 0xF0000000u - 16) {
      graw::GiveCompiledShader(base, REX_LOAD_U32(buffer + 12));
    }
  }
}

// sub_82205C20: XMemAlloc(size, attributes) (XAPI, linked into the XEX). Logging only: failures, and every
// call while graw_log_xmemalloc is on.
REXCVAR_DEFINE_BOOL(graw_log_xmemalloc, false, "GRAW/Debug", "Log every XMemAlloc call of the front end");
REX_HOOK_RAW(sub_82205C20) {
  const uint32_t size = ctx.r3.u32, attrs = ctx.r4.u32, lr = uint32_t(ctx.lr);
  __imp__sub_82205C20(ctx, base);
  if (ctx.r3.u32 == 0 || REXCVAR_GET(graw_log_xmemalloc)) {
    REXLOG_INFO("[graw] XMemAlloc({:X}, attrs {:08X}) from {:08X} -> {:08X}", size, attrs, lr, ctx.r3.u32);
  }
}

// sub_8224FD80: the shader compiler's pool allocator (pool, size, align). Logging only: null results.
REX_HOOK_RAW(sub_8224FD80) {
  const uint32_t pool = ctx.r3.u32, size = ctx.r4.u32, align = ctx.r5.u32, lr = uint32_t(ctx.lr);
  __imp__sub_8224FD80(ctx, base);
  if (ctx.r3.u32 == 0) {
    REXLOG_INFO("[graw] compiler pool {:08X} alloc({:X}, align {}) from {:08X} -> null; pool words {:08X} {:08X} "
                "{:08X} {:08X} {:08X} {:08X}",
                pool, size, align, lr, pool ? REX_LOAD_U32(pool) : 0, pool ? REX_LOAD_U32(pool + 4) : 0,
                pool ? REX_LOAD_U32(pool + 8) : 0, pool ? REX_LOAD_U32(pool + 12) : 0,
                pool ? REX_LOAD_U32(pool + 16) : 0, pool ? REX_LOAD_U32(pool + 20) : 0);
  }
}

// The shader compiler's "internal error: production failed!" checks (node == null). Logging only: which
// production handed over a null node.
#define GRAW_PRODUCTION_CHECK(fn)                                                                     \
  REX_HOOK_RAW(fn) {                                                                                  \
    if (ctx.r4.u32 == 0) {                                                                            \
      REXLOG_INFO("[graw] " #fn ": production failed, called from {:08X} (r29 {:08X} r30 {:08X})",    \
                  uint32_t(ctx.lr), ctx.r29.u32, ctx.r30.u32);                                        \
    }                                                                                                 \
    __imp__##fn(ctx, base);                                                                           \
  }
GRAW_PRODUCTION_CHECK(sub_82228240)
GRAW_PRODUCTION_CHECK(sub_8222EF80)
GRAW_PRODUCTION_CHECK(sub_82254848)

// sub_8222D3A0: the shader compiler's error reporter (ctx, location, code, message, ...). Logging only.
REX_HOOK_RAW(sub_8222D3A0) {
  REXLOG_INFO("[graw] compiler error report from {:08X}: code {} '{}'", uint32_t(ctx.lr), ctx.r5.u32,
              GuestString(base, ctx.r6.u32));
  __imp__sub_8222D3A0(ctx, base);
}

// sub_8229EE38: printf-style error of the shader compiler's back end (this, location, code, format, ...).
REX_HOOK_RAW(sub_8229EE38) {
  REXLOG_INFO("[graw] compiler error (fmt) from {:08X}: '{}'", uint32_t(ctx.lr), GuestString(base, ctx.r6.u32));
  __imp__sub_8229EE38(ctx, base);
}
GRAW_PRODUCTION_CHECK(sub_8229EEC0)

// sub_8224FE80: the shader compiler's operator new (size, kind): pool = *TlsGetValue(tls[0x827DCE48]).
REX_HOOK_RAW(sub_8224FE80) {
  const uint32_t size = ctx.r3.u32, kind = ctx.r4.u32, lr = uint32_t(ctx.lr);
  __imp__sub_8224FE80(ctx, base);
  if (ctx.r3.u32 == 0) {
    REXLOG_INFO("[graw] compiler new({:X}, {}) from {:08X} -> null; tls index {:08X}", size, kind, lr,
                REX_LOAD_U32(0x827DCE48));
  }
}

// sub_82227178: the XDK's shader constant table reader (D3DXGetShaderConstantTable's body), r3 = a shader
// container (0x102A0E00 pixel / 0x102A0E01 vertex). Red Storm's compile function (sub_825BCE88) calls it
// right after each HLSL compile; other callers look up constants of existing shaders (NOTES boot 28).
// Every container goes to the shader prep, which takes each distinct one once and builds its pipelines
// before the first draw.
REX_HOOK_RAW(sub_82227178) {
  const uint32_t container = ctx.r3.u32;
  __imp__sub_82227178(ctx, base);
  graw::GiveCompiledShader(base, container);
}

// MAGMA menu packages (research for PC SETTINGS / EXIT GAME rows). sub_822D7348(loader): the package
// header check, the same code as GRAW 2's campaign sub_826C1D50 with the reader at loader+52 (reader+4 =
// stream; reader vt+28 reads a u32, vt+40 n bytes, all through the stream's method 4, sub_822E5068 for
// the package streams, vt 0x82035230). Logging only.
REXCVAR_DEFINE_BOOL(graw_log_magma, false, "GRAW/Debug",
                    "Front end: log each MAGMA package (its first bytes: name) as the game opens it");
REXCVAR_DEFINE_STRING(graw_log_magma_page, "", "GRAW/Debug",
                      "Front end: log every read of the MAGMA package whose first bytes contain this text "
                      "(position, size, bytes, the deserializer that asked)");
namespace {
struct MagmaStream {
  uint32_t pos = 0;
  std::string name;
  bool target = false;
};
thread_local std::string t_magma_name;  // the package being opened (sub_822D9288)
std::mutex g_magma_mutex;
std::map<uint32_t, MagmaStream> g_magma_streams;
}  // namespace

REX_HOOK_RAW(sub_822D7348) {
  const uint32_t loader = ctx.r3.u32;
  if (REXCVAR_GET(graw_log_magma) || !REXCVAR_GET(graw_log_magma_page).empty()) {
    const uint32_t stream = REX_LOAD_U32(REX_LOAD_U32(loader + 52) + 4);
    std::lock_guard<std::mutex> lock(g_magma_mutex);
    MagmaStream ms;
    ms.name = t_magma_name;
    const std::string& want = REXCVAR_GET(graw_log_magma_page);
    ms.target = !want.empty() && ms.name.find(want) != std::string::npos;
    g_magma_streams[stream] = ms;
    if (REXCVAR_GET(graw_log_magma) || ms.target)
      REXLOG_INFO("[graw] magma package {} stream {:08X}{}", ms.name, stream, ms.target ? " (logging)" : "");
  }
  __imp__sub_822D7348(ctx, base);
}

// sub_822D9288(loader r3, name r4): opens a MAGMA package (calls the header check). Logging only.
REX_HOOK_RAW(sub_822D9288) {
  if (REXCVAR_GET(graw_log_magma) || !REXCVAR_GET(graw_log_magma_page).empty()) {
    auto text = [&](uint32_t a) {
      std::string t;
      if (a < 0x40000000 || a >= 0xA0000000) return t;
      for (uint32_t i = 0; i < 48; ++i) {
        const uint8_t c = REX_LOAD_U8(a + i);
        if (!c) break;
        t += (c >= 32 && c < 127) ? char(c) : '.';
      }
      return t;
    };
    // r4: the name, a string object: 16-byte buffer at +4 (or a pointer there when capacity at +24 >= 16).
    const uint32_t name = ctx.r4.u32;
    const uint32_t chars = REX_LOAD_U32(name + 24) >= 16 ? REX_LOAD_U32(name + 4) : name + 4;
    t_magma_name = text(chars);
    if (REXCVAR_GET(graw_log_magma))
      REXLOG_INFO("[graw] magma open lr {:08X}: loader {:08X} name '{}'", uint32_t(ctx.lr), ctx.r3.u32, t_magma_name);
  }
  __imp__sub_822D9288(ctx, base);
}

// sub_822E5068(stream r3, dst r4, n r5): a package stream's read.
REX_HOOK_RAW(sub_822E5068) {
  const uint32_t stream = ctx.r3.u32, dst = ctx.r4.u32, n = ctx.r5.u32;
  const uint32_t lr = uint32_t(ctx.lr), sp = ctx.r1.u32;
  __imp__sub_822E5068(ctx, base);
  if (!REXCVAR_GET(graw_log_magma) && REXCVAR_GET(graw_log_magma_page).empty()) return;
  std::lock_guard<std::mutex> lock(g_magma_mutex);
  auto it = g_magma_streams.find(stream);
  if (it == g_magma_streams.end()) return;
  MagmaStream& s = it->second;
  // The deserializer that asked: the reader methods with a frame (0x826DA9xx-0x826DACxx) keep its return
  // address in their caller's frame; the others jump to the read with it still in LR.
  const uint32_t caller = (lr >= 0x826DA900 && lr < 0x826DAD00) ? REX_LOAD_U32(REX_LOAD_U32(sp) - 8) : lr;
  const uint8_t* p = base + dst;
  if (s.target) {
    std::string hex;
    for (uint32_t i = 0; i < std::min<uint32_t>(n, 48); ++i) hex += fmt::format("{:02x}", p[i]);
    REXLOG_INFO("[mg] {:6} {:4} {} caller {:08X}", s.pos, n, hex, caller);
  }
  s.pos += n;
}


// sub_82171900(this): the main menu's setup (finds P_Main Menu and its list L_MainMenu, kept at this+44).
// Logging only (graw_log_magma): this, the list, and the list's method table.
REX_HOOK_RAW(sub_82171900) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82171900(ctx, base);
  if (!REXCVAR_GET(graw_log_magma)) return;
  const uint32_t list = REX_LOAD_U32(self + 44), vt = list ? REX_LOAD_U32(list) : 0;
  std::string methods;
  if (vt >= 0x82000000 && vt < 0x83000000)
    for (uint32_t i = 0; i < 48; ++i) methods += fmt::format(" {:08X}", REX_LOAD_U32(vt + i * 4));
  REXLOG_INFO("[graw] main menu {:08X}: list L_MainMenu {:08X} vt {:08X}:{}", self, list, vt, methods);
}

// The menu mouse (graw_menu_mouse.cpp): the front end is always its menus.
bool graw::MenuShown() { return true; }

// The pointer on the rows (graw_rs_menu.h): the same functions as the multiplayer program's.
GRAW_RS_MENU_HOOKS(sub_822CE4C0, sub_822C9798, sub_82402C68, &sub_822C9D98, 0x820854C8)

// Direct3D's GPU waits (graw_fence_wait.h).
GRAW_FENCE_HOOKS(sub_8221FBA0, sub_82216298, sub_82216348)
