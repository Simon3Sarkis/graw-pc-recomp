// graw - a short sleep in Direct3D's own GPU waits (NOTES 63; idea and first measurement: the Forza 3 port).
//
// The XDK's Direct3D, the same code in all three programs, waits for the GPU by spinning: for a fence (sub_824D6A60
// in the campaign) and for room in the command ring (sub_824D6B10). Every turn of both loops asks one function
// "keep waiting?" (sub_824E0A00: 0 after 2 s without progress = the GPU hangs). graw_fence_pause_us sleeps after each
// "yes": the waiting thread gives its core back, which on the Steam Deck is power the GPU can have. 0 = spins as the
// console does. On the Deck any sleep makes the processor lower its clock, and every frame misses its vblank (NOTES
// 64), so graw_fence_spin_pauses keeps spinning with that many PAUSE instructions a turn instead: the core stays busy
// but does less. graw_log_fence_waits logs how long the game waited, i.e. how much of its time the GPU side holds it.
//
// Use once per program: GRAW_FENCE_HOOKS(<keep waiting?>, <wait for fence>, <wait for ring room>)
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

#include <immintrin.h>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DECLARE(int32_t, graw_fence_pause_us);
REXCVAR_DECLARE(int32_t, graw_fence_spin_pauses);
REXCVAR_DECLARE(bool, graw_log_fence_waits);

namespace graw {

inline void FencePause() {
  if (const int32_t us = REXCVAR_GET(graw_fence_pause_us); us > 0) {
    std::this_thread::sleep_for(std::chrono::microseconds(us));
  }
  for (int32_t i = REXCVAR_GET(graw_fence_spin_pauses); i > 0; --i) _mm_pause();
}

// Time from here to the end of the scope counts as waiting (only with graw_log_fence_waits). kind: 0 fence, 1 ring.
class FenceWaitTimer {
 public:
  explicit FenceWaitTimer(int kind) : kind_(kind), on_(REXCVAR_GET(graw_log_fence_waits)) {
    if (on_) start_ = Clock::now();
  }
  ~FenceWaitTimer() {
    if (!on_) return;
    const auto now = Clock::now();
    static std::atomic<int64_t> ns[2], calls[2], since{0};
    ns[kind_] += std::chrono::duration_cast<std::chrono::nanoseconds>(now - start_).count();
    ++calls[kind_];
    const int64_t t = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
    int64_t from = since.load();
    if (!from) since.compare_exchange_strong(from, t);
    if (!from || t - from < 2'000'000'000 || !since.compare_exchange_strong(from, t)) return;
    const double s = double(t - from) / 1e9;
    REXLOG_INFO("[graw] GPU waits per second: fence {:.1f} ms ({:.0f}x), ring {:.1f} ms ({:.0f}x)",
                double(ns[0].exchange(0)) / 1e6 / s, double(calls[0].exchange(0)) / s,
                double(ns[1].exchange(0)) / 1e6 / s, double(calls[1].exchange(0)) / s);
  }

 private:
  using Clock = std::chrono::steady_clock;
  int kind_;
  bool on_;
  Clock::time_point start_{};
};

}  // namespace graw

#define GRAW_FENCE_HOOKS(keep_waiting, wait_fence, wait_ring) \
  REX_HOOK_RAW(keep_waiting) {                                \
    __imp__##keep_waiting(ctx, base);                         \
    if (ctx.r3.u32) graw::FencePause();                       \
  }                                                           \
  REX_HOOK_RAW(wait_fence) {                                  \
    graw::FenceWaitTimer timer(0);                            \
    __imp__##wait_fence(ctx, base);                           \
  }                                                           \
  REX_HOOK_RAW(wait_ring) {                                   \
    graw::FenceWaitTimer timer(1);                            \
    __imp__##wait_ring(ctx, base);                            \
  }
