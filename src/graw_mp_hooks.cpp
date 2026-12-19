// graw_mp.exe (multiplayer, GR3Xenon_Release.exe): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <cmath>
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>

#include "mp/generated/default/grawmp_init.h"
#include "graw_menu_mouse.h"
#include "graw_shader_prep.h"

// sub_82210B18: the XDK's shader constant table reader, the same code as the front end's sub_82227178,
// r3 = a shader container. Red Storm's compile function (sub_825BC878) calls it right after each HLSL
// compile (NOTES boot 28). Every container goes to the shader prep (each distinct one once).
REX_HOOK_RAW(sub_82210B18) {
  const uint32_t container = ctx.r3.u32;
  __imp__sub_82210B18(ctx, base);
  graw::GiveCompiledShader(base, container);
}

// Hor+ test (NOTES 50, off): sub_823464B8 builds a camera's frustum and projection (camera+172) from FOV
// (+56), aspect (+60), near (+84), far (+88): right = near * tan(FOV / 2), top = right / aspect; its other
// branch (camera +4 != 0) is the orthographic one, right = FOV / 2. For a picture k = aspect / (16/9) wider:
// for this call only, the FOV is widened so the right edge goes k times further and the aspect times k, so
// the top stays: more at the sides, the same height. Both are put back after the call.
REXCVAR_DECLARE(double, graw_wide_aspect_test);

namespace {
float LoadFloat(uint8_t* base, uint32_t addr) {
  const uint32_t bits = rex::memory::load_and_swap<uint32_t>(base + addr);
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}
void StoreFloat(uint8_t* base, uint32_t addr, float f) {
  uint32_t bits;
  std::memcpy(&bits, &f, 4);
  rex::memory::store_and_swap<uint32_t>(base + addr, bits);
}
}  // namespace

REX_HOOK_RAW(sub_823464B8) {
  const double a = REXCVAR_GET(graw_wide_aspect_test);
  const double k = a / (16.0 / 9.0);
  const uint32_t cam = ctx.r3.u32;
  if (k <= 1.001 || !cam) {
    __imp__sub_823464B8(ctx, base);
    return;
  }
  const float fov = LoadFloat(base, cam + 56), aspect = LoadFloat(base, cam + 60);
  const bool ortho = rex::memory::load_and_swap<uint32_t>(base + cam + 4) != 0;
  const float wide_fov = ortho ? float(fov * k) : float(2.0 * std::atan(k * std::tan(0.5 * fov)));
  StoreFloat(base, cam + 56, wide_fov);
  StoreFloat(base, cam + 60, float(aspect * k));
  __imp__sub_823464B8(ctx, base);
  StoreFloat(base, cam + 56, fov);
  StoreFloat(base, cam + 60, aspect);
  static int logged = 0;
  if (logged < 6) {
    ++logged;
    REXLOG_INFO("[graw] wide camera {:08X}: FOV {:.4f} -> {:.4f}, aspect {:.4f} -> {:.4f}{}", cam, fov, wide_fov,
                aspect, aspect * k, ortho ? " (orthographic)" : "");
  }
}

// The menu mouse (graw_menu_mouse.cpp): no signal for the multiplayer program's menus yet (its lobby and Start
// Menu are another engine's; NOTES 51), so the mouse stays as in play there.
bool graw::MenuShown() { return false; }
