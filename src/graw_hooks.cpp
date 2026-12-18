// graw.exe (front end, default.xex): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <cstdint>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/graw_init.h"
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
