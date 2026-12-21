// graw_campaign: direct mouse aim. The mouse turns the camera by an exact angle per count instead of moving an
// imitated right stick.
//
// The campaign's camera is a script (YETI's own VM; NOTES 58 has the way to read them). Its turn function, script
// function C40071DD (angle, length of the right stick), runs once per game frame and does:
//
//   dt = FrameTime()                                   first native call                       (kFirst)
//   aim mode: turn the camera towards the crosshair the stick has moved (a spring)
//   x, y = C400725D(angle, length)                     response curve, aim-assist slowdown, smoothing: rad/s
//   x, y = limits near a gunner's stops; in aim mode the stick moves the crosshair instead and x, y = 0
//   m = the camera's matrix                            native 0x154, or 0xF1 on a vehicle       (kRates...)
//   yaw = -x * dt + aim-assist pull; gunner's limits
//   if (yaw is under 0.001) skip it, else turn m       native 0x88                             (kNearZero)
//   pitch = y * dt + pull - ..., clamped to the stance's limits, and set
//
// So the mouse goes in as x and y after everything made for a stick: x += angle / dt, and the function's own dt
// turns it back into exactly that angle. Limits, clamps and everything that reads the camera stay the game's.
// While the mouse is the one aiming:
// - aim mode turns the camera itself, with the crosshair in the middle (the spring is a stick's way of aiming);
// - the aim assist's pull is left out (graw_mouse_aim_assist brings it back);
// - a turn under 0.001 rad is not skipped (at 0.022 degrees a count that lost every movement of 1 or 2 counts).
// Moving the right stick gives all of it back to the stick.
//
// Above 60 FPS the 0.001 rad test also swallows the stick's slow turns (at 240 FPS everything under 0.24 rad/s, of
// ~0.6 at full stick): graw_high_fps_slow_turns lowers it with the frame time.

#include "graw_campaign_aim.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>

#include "campaign/generated/default/grawsp_init.h"  // REX_LOAD_*, REX_STORE_*

REXCVAR_DECLARE(bool, graw_mouse_aim);
REXCVAR_DECLARE(double, graw_mouse_aim_ratio);
REXCVAR_DECLARE(double, graw_mouse_degrees);
REXCVAR_DECLARE(bool, graw_mouse_aim_assist);
REXCVAR_DECLARE(double, mnk_sensitivity);
REXCVAR_DECLARE(bool, graw_log_mouse_aim);
REXCVAR_DECLARE(bool, graw_high_fps_slow_turns);

namespace graw {
namespace {

// Byte offsets of the native calls from the function's first instruction, and what stands there. Bits 6 and 7 of
// the opcode byte are the VM's own marks.
constexpr uint32_t kOpMask = 0xFFFF3FFFu;
enum Site : int { kNone = 0, kFirst, kRates, kRatesVehicle, kNearZero };
struct SiteWord {
  uint32_t offset, word;
};
constexpr SiteWord kSites[] = {{0x000, 0x028B0050}, {0x018, 0xE2A80FEE}, {0x680, 0xE1540F8E},
                               {0x66C, 0xE0F10FFC}, {0x720, 0xE0880FAB}};

// The function's locals and the camera script's variables.
constexpr int32_t kArgLength = -16, kLocalDt = 8, kLocalX = 48, kLocalY = 52, kLocalYaw = 152;
constexpr uint32_t kVarPullYaw = 0x494, kVarPullPitch = 0x498, kVarAimMode = 0x578, kVarControlMode = 0x60A,
                   kVarReturning = 0x60B;
constexpr uint8_t kScriptedCamera = 0x14;  // the control mode whose stick the game itself switches off

constexpr double kRadians = 3.14159265358979323846 / 180.0;

struct State {
  uint32_t seen_code = 0;  // the last function base checked against kSites
  bool seen_ok = false;
  bool active = false;     // the mouse is the one aiming
  bool turning = false;    // this frame has mouse movement
  bool aim_mode = false;   // the aim mode flag taken away for this call
  double yaw = 0.0, pitch = 0.0;  // still to turn, right / down positive
};
State g;  // the scripts run on one thread
std::atomic<int64_t> g_player_camera_ms{-1000};

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

float LoadF(uint8_t* base, uint32_t a) {
  const uint32_t bits = REX_LOAD_U32(a);
  float v;
  std::memcpy(&v, &bits, 4);
  return v;
}

void StoreF(uint8_t* base, uint32_t a, float v) {
  uint32_t bits;
  std::memcpy(&bits, &v, 4);
  REX_STORE_U32(a, bits);
}

// The running script module's own variables (as opcode 03, sub_820D59D8, finds them).
uint32_t Vars(uint8_t* base, uint32_t vm) {
  const uint32_t object = REX_LOAD_U32(vm + 0x30);
  uint32_t module = REX_LOAD_U8(vm + 0x38);
  if (module == 0xFF) module = REX_LOAD_U8(object + 8 * REX_LOAD_U8(vm + 0x18) + 0x9A);
  return REX_LOAD_U32(object + 4 * (module + 10));
}

Site Find(uint8_t* base, uint32_t vm, uint32_t insn) {
  const uint32_t code = REX_LOAD_U32(vm + 0x28);
  if (!code) return kNone;
  const uint32_t offset = insn - code;
  const Site site = offset == kSites[1].offset   ? kFirst
                    : offset == kSites[2].offset ? kRates
                    : offset == kSites[3].offset ? kRatesVehicle
                    : offset == kSites[4].offset ? kNearZero
                                                 : kNone;
  if (site == kNone || REX_LOAD_U32(code) != kSites[0].word) return kNone;
  if (code != g.seen_code) {
    g.seen_code = code;
    g.seen_ok = true;
    for (const SiteWord& s : kSites) {
      if ((REX_LOAD_U32(code + s.offset) & kOpMask) != (s.word & kOpMask)) g.seen_ok = false;
    }
    REXLOG_INFO("[graw] mouse aim: the camera's turn function at {:08X}{}", code,
                g.seen_ok ? "" : " is not the known one, left alone");
  }
  return g.seen_ok ? site : kNone;
}

void Begin(uint8_t* base, uint32_t vm) {
  const uint32_t locals = REX_LOAD_U32(vm + 0x2C), vars = Vars(base, vm);
  float dx = 0.0f, dy = 0.0f;
  rex::input::mnk::TakeMouseLookDirect(&dx, &dy);
  if (REX_LOAD_U8(vars + kVarControlMode) == kScriptedCamera) {
    dx = dy = 0.0f;
    g.yaw = g.pitch = 0.0;
  }
  if (dx != 0.0f || dy != 0.0f) {
    g.active = true;
  } else if (LoadF(base, locals + kArgLength) > 0.0f) {
    g.active = false;  // the stick (its length is already past the dead zone)
    g.yaw = g.pitch = 0.0;
  }
  g.aim_mode = false;
  if (!g.active) return;
  const bool aiming = REX_LOAD_U8(vars + kVarAimMode) != 0;
  const double per_count = REXCVAR_GET(graw_mouse_degrees) * REXCVAR_GET(mnk_sensitivity) * kRadians *
                           (aiming ? REXCVAR_GET(graw_mouse_aim_ratio) : 1.0);
  g.yaw += double(dx) * per_count;
  g.pitch += double(dy) * per_count;
  g.turning = g.yaw != 0.0 || g.pitch != 0.0;
  if (aiming) {
    g.aim_mode = true;
    REX_STORE_U8(vars + kVarAimMode, 0);
  }
  // The camera swinging back to a set view ends when the player looks around; the stick does it by its length.
  if (g.turning) REX_STORE_U8(vars + kVarReturning, 0);
}

void AddTurn(uint8_t* base, uint32_t vm) {
  if (!g.active) return;
  const uint32_t locals = REX_LOAD_U32(vm + 0x2C), vars = Vars(base, vm);
  if (!REXCVAR_GET(graw_mouse_aim_assist)) {
    StoreF(base, vars + kVarPullYaw, 0.0f);
    StoreF(base, vars + kVarPullPitch, 0.0f);
  }
  const double dt = LoadF(base, locals + kLocalDt);
  if (!g.turning) return;
  if (!(dt > 1e-6)) {
    g.turning = false;  // no time passed: the movement waits for the next frame
    return;
  }
  StoreF(base, locals + kLocalX, float(LoadF(base, locals + kLocalX) + g.yaw / dt));
  StoreF(base, locals + kLocalY, float(LoadF(base, locals + kLocalY) + g.pitch / dt));
  if (REXCVAR_GET(graw_log_mouse_aim)) {
    REXLOG_INFO("[graw] mouse aim: right {:.5f} down {:.5f} rad, dt {:.5f}, aim mode {}, control mode {:02X}", g.yaw,
                g.pitch, dt, g.aim_mode, REX_LOAD_U8(vars + kVarControlMode));
  }
  g.yaw = g.pitch = 0.0;
}

}  // namespace

bool PlayerCamera() { return NowMs() - g_player_camera_ms.load(std::memory_order_relaxed) < 250; }

int AimBeforeNative(uint8_t* base, uint32_t vm, uint32_t insn) {
  const Site site = Find(base, vm, insn);
  if (site == kNone) return kNone;
  if (site == kFirst) {
    g.turning = false;
    if (REX_LOAD_U8(Vars(base, vm) + kVarControlMode) != kScriptedCamera) {
      g_player_camera_ms.store(NowMs(), std::memory_order_relaxed);
    }
    if (!REXCVAR_GET(graw_mouse_aim)) {
      g.active = false;
      g.aim_mode = false;
      return kNone;
    }
    Begin(base, vm);
  } else if (site == kRates || site == kRatesVehicle) {
    AddTurn(base, vm);
  } else if (g.aim_mode) {
    g.aim_mode = false;
    REX_STORE_U8(Vars(base, vm) + kVarAimMode, 1);
  }
  return site;
}

void AimAfterNative(uint8_t* base, uint32_t vm, int site) {
  // "Is the turn next to nothing?" on top of the VM's stack: not when the mouse made it.
  if (site != kNearZero) return;
  bool turn = g.turning;
  if (!turn && REXCVAR_GET(graw_high_fps_slow_turns)) {
    // The stick above 60 FPS: the same slow turns per second as at 60 (0.001 rad a frame there).
    const uint32_t locals = REX_LOAD_U32(vm + 0x2C);
    const float dt = LoadF(base, locals + kLocalDt);
    turn = dt > 0.0f && dt < 1.0f / 61.0f && std::fabs(LoadF(base, locals + kLocalYaw)) >= 0.001f * 60.0f * dt;
  }
  if (turn) REX_STORE_U32(REX_LOAD_U32(vm + 8) - 4, 0);
}

}  // namespace graw
