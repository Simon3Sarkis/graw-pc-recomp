// graw_mp.exe (multiplayer, GR3Xenon_Release.exe): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <cstdint>

#include <rex/hook.h>

#include "mp/generated/default/grawmp_init.h"
#include "graw_shader_prep.h"

// sub_82210B18: the XDK's shader constant table reader, the same code as the front end's sub_82227178,
// r3 = a shader container. Red Storm's compile function (sub_825BC878) calls it right after each HLSL
// compile (NOTES boot 28). Every container goes to the shader prep (each distinct one once).
REX_HOOK_RAW(sub_82210B18) {
  const uint32_t container = ctx.r3.u32;
  __imp__sub_82210B18(ctx, base);
  graw::GiveCompiledShader(base, container);
}
