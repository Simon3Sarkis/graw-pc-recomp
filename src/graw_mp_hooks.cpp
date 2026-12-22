// graw_mp.exe (multiplayer, GR3Xenon_Release.exe): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/runtime.h>

#include "mp/generated/default/grawmp_init.h"
#include "graw_menu_mouse.h"
#include "graw_fence_wait.h"
#include "graw_rs_menu.h"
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


// Direct mouse aim (NOTES 58), as in the campaign (graw_campaign_aim.cpp): the mouse turns the player by an exact
// angle per count instead of moving an imitated right stick.
//
// sub_824C4DF0 is a local player's update, once per game frame. It takes the turn rates the stick's events left
// (player + 0x3C0 yaw, + 0x3C8 pitch, rad/s: sub_820F4AE0's curve for the zoom), slows them near a target
// (sub_824C0720, the only aim assist) and calls
//   sub_8244BDF8(player, yaw rate)     + 0x510 = the last rate; a faster one may only grow by turnAccelZoom<n> * dt;
//   sub_82447AD0(player, pitch rate)   + 0x514 the same;
// each adds rate * dt to the angle (+ 0x254 yaw, + 0x258 pitch) and keeps it inside the stance's limits. The mouse's
// angle / dt is added to the rate, and the last rate is set to it for the call, so the acceleration limit, made for
// a stick, doesn't hold it back; the stick's own last rate is put back after.
// Signs, from pictures (mmp_d, NOTES 66): a growing yaw turns left, a growing pitch looks down.
REXCVAR_DECLARE(bool, graw_mouse_aim);
REXCVAR_DECLARE(double, graw_mouse_aim_ratio);
REXCVAR_DECLARE(double, graw_mouse_degrees);
REXCVAR_DECLARE(double, mnk_sensitivity);
REXCVAR_DECLARE(bool, graw_log_mouse_aim);

namespace {
constexpr uint32_t kGameTime = 0x82950D38;  // -> the clock: + 0xB8 this frame's time in seconds
// The game's own "is this a person" (vtable + 0x98, sub_82450570, asked by its aim assist): the AI's soldiers go
// through the same turn functions.
constexpr uint32_t kFlags = 0x690, kHuman = 2;
constexpr uint32_t kZoom = 0x50C, kLastYawRate = 0x510, kLastPitchRate = 0x514;
double g_mouse_pitch = 0.0;  // down, for the pitch call that follows the yaw call
uint32_t g_mouse_player = 0;

std::atomic<int64_t> g_player_ms{0};  // when a local player last turned

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

double FrameSeconds(uint8_t* base) {
  const uint32_t clock = rex::memory::load_and_swap<uint32_t>(base + kGameTime);
  return clock ? double(LoadFloat(base, clock + 0xB8)) : 0.0;
}

// Two local people (split screen): the mouse stays with the pad emulation, which knows whose it is.
bool OnlyLocalPlayer(uint32_t player) {
  static uint32_t last = 0;
  static std::chrono::steady_clock::time_point two_until{};
  const auto now = std::chrono::steady_clock::now();
  static std::chrono::steady_clock::time_point last_time{};
  if (last && player != last && now - last_time < std::chrono::milliseconds(250)) {
    two_until = now + std::chrono::seconds(2);
  }
  last = player;
  last_time = now;
  return now >= two_until;
}

// Runs one of the two turn functions with the mouse's angle on top of the stick's rate.
template <typename Call>
void TurnWithMouse(PPCContext& ctx, uint8_t* base, uint32_t last_rate, double angle, double dt, Call call) {
  if (angle == 0.0) {
    call();
    return;
  }
  const uint32_t player = ctx.r3.u32;
  const float stick = float(ctx.f1.f64), rate = float(double(stick) + angle / dt);
  const float before = LoadFloat(base, player + last_rate);
  StoreFloat(base, player + last_rate, rate);
  ctx.f1.f64 = double(rate);
  call();
  StoreFloat(base, player + last_rate, std::fabs(stick) < std::fabs(before) ? stick : before);
}
}  // namespace

REX_HOOK_RAW(sub_8244BDF8) {
  const uint32_t player = ctx.r3.u32;
  const bool person = (base[player + kFlags] & kHuman) != 0;
  if (person) g_player_ms.store(NowMs(), std::memory_order_relaxed);
  g_mouse_pitch = 0.0;
  g_mouse_player = 0;
  double yaw = 0.0;
  const double dt = FrameSeconds(base);
  if (REXCVAR_GET(graw_mouse_aim) && person && dt > 1e-6 && OnlyLocalPlayer(player)) {
    float dx = 0.0f, dy = 0.0f;
    rex::input::mnk::TakeMouseLookDirect(&dx, &dy);
    if (dx != 0.0f || dy != 0.0f) {
      const float zoom = LoadFloat(base, player + kZoom);
      const double per_count = REXCVAR_GET(graw_mouse_degrees) * REXCVAR_GET(mnk_sensitivity) *
                               (3.14159265358979323846 / 180.0) *
                               (zoom > 0.0f ? REXCVAR_GET(graw_mouse_aim_ratio) : 1.0);
      yaw = -double(dx) * per_count;
      g_mouse_pitch = double(dy) * per_count;
      g_mouse_player = player;
      if (REXCVAR_GET(graw_log_mouse_aim)) {
        REXLOG_INFO("[graw] mouse aim: right {:.5f} up {:.5f} rad, dt {:.5f}, zoom {:.1f}, was yaw {:.5f} pitch {:.5f}",
                    -yaw, -g_mouse_pitch, dt, zoom, LoadFloat(base, player + 0x254), LoadFloat(base, player + 0x258));
      }
    }
  }
  TurnWithMouse(ctx, base, kLastYawRate, yaw, dt, [&] { __imp__sub_8244BDF8(ctx, base); });
}

REX_HOOK_RAW(sub_82447AD0) {
  const double pitch = g_mouse_player && g_mouse_player == ctx.r3.u32 ? g_mouse_pitch : 0.0;
  g_mouse_player = 0;
  TurnWithMouse(ctx, base, kLastPitchRate, pitch, FrameSeconds(base), [&] { __imp__sub_82447AD0(ctx, base); });
}

// The pointer on the rows of the menus (graw_rs_menu.h).
GRAW_RS_MENU_HOOKS(sub_822CFA18, sub_822C9A18, sub_82402E80, &sub_822CA018, 0x82085508)

// Direct3D's GPU waits (graw_fence_wait.h).
GRAW_FENCE_HOOKS(sub_82209540, sub_821FFC38, sub_821FFCE8)

// Is a menu up (graw_menu_mouse.cpp, NOTES 59): the in-match menu's own flag, else a page with a focus on the stack
// while no local player is being updated (the pages before and after a match).
//   *0x8281A330 = the in-match menu (page "P_Pause_Menu"), + 0x52 = shown, set by sub_821863B8(menu, show, pad).
bool graw::MenuShown() {
  auto* runtime = rex::Runtime::instance();
  if (!runtime) return false;
  uint8_t* base = runtime->virtual_membase();
  const uint32_t menu = rex::memory::load_and_swap<uint32_t>(base + 0x8281A330);
  if (graw::rs::GuestPointer(menu) && base[menu + 0x52]) return true;
  if (NowMs() - g_player_ms.load(std::memory_order_relaxed) < 1000) return false;
  const uint32_t page = graw::rs::TopPage(base);
  return page && graw::rs::GuestPointer(graw::rs::U32(base, page + 0x28));
}
