// graw - the mouse in the game's own menus (night list item 4; GRAW 2's graw2_menu_mouse design, through the SDK
// keyboard driver's menu hooks as Top Spin 3's topspin3_mouse.cpp).
//
// Keyboard and mouse play comes from the SDK's keyboard / mouse pad (mnk_mode, keys in the config). In the game's
// menus those binds are wrong (LMB fires, RMB aims, the wheel is the D-pad's left / right), so while a menu is up
// (graw::MenuShown, per program):
// - the cursor is free (the SDK's mouse look is off);
// - LMB confirms (A), RMB goes back (B), the wheel moves up / down (the D-pad);
// - in Red Storm's menus the pointer chooses the row it is on, and a click beside the rows does nothing
//   (graw_rs_menu.h);
// - LMB / RMB / the wheel don't also give their play buttons (they are taken from the bindings).
// - the cursor is the game-style one (graw_cursor.h, menu_cursor): it appears when the mouse moves and goes after
//   kCursorIdleMs without moving; in play, and with a pad, it is hidden.
// Esc stays START (the title's "press START", the pause menu's resume); Backspace is B, Enter / Space A.
// The presses go in as pad buttons (rex::input::mnk::HoldButtons), so every menu sees them as its own.
// Switch: graw_menu_mouse (off = the keys and mouse of mnk_mode only, as before).

#include "graw_menu_mouse.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>

#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>

#include "graw_cursor.h"

REXCVAR_DEFINE_BOOL(graw_menu_mouse, true, "GRAW",
                    "Keyboard / mouse play: in the game's menus the cursor is free, the left button confirms, the "
                    "right button goes back, the wheel moves up / down (off = the keys and mouse of mnk_mode only)");
REXCVAR_DEFINE_BOOL(graw_log_menu_mouse, false, "GRAW/Debug",
                    "Log menu / play changes and the presses the mouse gives in the game's menus");
REXCVAR_DECLARE(bool, mnk_mode);
REXCVAR_DECLARE(bool, menu_cursor);

namespace graw {
namespace {

using Clock = std::chrono::steady_clock;
constexpr uint16_t kDpadUp = 0x0001, kDpadDown = 0x0002, kA = 0x1000, kB = 0x2000;
// A press lasts this long (more than two frames at 30 FPS), and rests as long before the next one, so the game
// sees each.
constexpr int64_t kPressMs = 80;
constexpr uint32_t kCursorIdleMs = 10000;
constexpr int64_t kCursorCheckMs = 200;
std::atomic<bool> g_cursor_menu{false};
std::atomic<bool> g_cursor_queued{false};
std::atomic<bool> g_off{false};
std::atomic<uint32_t> g_clicks{0};
std::atomic<bool> g_click_playing{false};
std::atomic<uint32_t> g_row_polls{0};  // how often the program has told what the pointer is on
std::mutex g_window_mutex;
rex::ui::Window* g_window = nullptr;  // changed only on the UI thread, under the mutex
std::atomic<PointerRow> g_on_row{PointerRow::kUnknown};
const char* const kTaken[] = {"LMB", "RMB", "WheelUp", "WheelDown"};

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

// The cursor follows the menus. The keyboard driver also sets it (mouse look, pad in use) and puts back what it found,
// so this is checked again and again instead of only when a menu comes or goes. A no-op while nothing changed.
void KeepCursor() {
  std::lock_guard lock(g_window_mutex);
  if (!g_window || g_cursor_queued.exchange(true)) return;
  g_window->app_context().CallInUIThreadDeferred([] {
    g_cursor_queued = false;
    rex::ui::Window* window = g_window;
    if (!window || !REXCVAR_GET(menu_cursor) || !REXCVAR_GET(graw_menu_mouse)) return;
    using Visibility = rex::ui::Window::CursorVisibility;
    const Visibility want = g_cursor_menu ? Visibility::kAutoHidden : Visibility::kHidden;
    if (window->GetCursorVisibility() != want) window->SetCursorVisibility(want);
  });
}

void Loop() {
  namespace mnk = rex::input::mnk;
  bool menu = false;
  bool was[4] = {};
  bool give_back[4] = {};  // still down from the menu that closed: not play's until let go
  int64_t click_at = 0;    // a left click waits for the program's next word on what is under the pointer
  uint32_t click_polls = 0;
  std::deque<uint16_t> queue;
  uint16_t current = 0;
  int64_t current_until = 0, rest_until = 0, cursor_check = 0;
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    const int64_t now = NowMs();
    const bool shown = REXCVAR_GET(graw_menu_mouse) && REXCVAR_GET(mnk_mode) && MenuShown();
    if (shown != menu) {
      menu = shown;
      for (int i = 0; i < 4; ++i) {
        give_back[i] = !menu && mnk::KeyDown(kTaken[i]);
        if (!give_back[i]) mnk::TakeKey(kTaken[i], menu);
      }
      mnk::SetMouseLookActive(!menu);
      queue.clear();
      if (current) mnk::HoldButtons(0);
      current = 0;
      // A button held as the menu opens (aiming, firing) is no press in it.
      for (int i = 0; i < 4; ++i) was[i] = mnk::KeyDown(kTaken[i]);
      click_at = 0;
      if (REXCVAR_GET(graw_log_menu_mouse)) REXLOG_INFO("[graw] menu mouse: {}", menu ? "menu (cursor free)" : "play");
    }
    if (now >= cursor_check) {
      cursor_check = now + kCursorCheckMs;
      g_cursor_menu = menu;
      KeepCursor();
    }
    if (current && now >= current_until) {
      current = 0;
      mnk::HoldButtons(0);
      rest_until = now + kPressMs;
    }
    // The game has seen A let go some frames after that.
    if (g_click_playing && current != kA && now >= rest_until && std::find(queue.begin(), queue.end(), kA) == queue.end()) {
      g_click_playing = false;
    }
    for (int i = 0; i < 4; ++i) {
      if (give_back[i] && !mnk::KeyDown(kTaken[i])) {
        give_back[i] = false;
        mnk::TakeKey(kTaken[i], menu);
      }
    }
    if (!menu) continue;
    if (click_at && (g_row_polls != click_polls || now - click_at > 100)) {
      click_at = 0;
      if (g_on_row.load(std::memory_order_relaxed) != PointerRow::kBesideRows && !g_off && queue.size() < 4) {
        queue.push_back(kA);
        g_click_playing = true;
        ++g_clicks;
      }
    }
    // Edges: a button or wheel notch going down gives its menu press.
    static const uint16_t kPress[4] = {kA, kB, kDpadUp, kDpadDown};
    for (int i = 0; i < 4; ++i) {
      const bool down = mnk::KeyDown(kTaken[i]);
      if (down && !was[i] && i == 0) {
        click_at = now;
        click_polls = g_row_polls;
      } else if (down && !was[i] && !g_off && queue.size() < 4) {
        queue.push_back(kPress[i]);
      }
      was[i] = down;
    }
    if (!current && now >= rest_until && !queue.empty()) {
      current = queue.front();
      queue.pop_front();
      current_until = now + kPressMs;
      mnk::HoldButtons(current);
      if (REXCVAR_GET(graw_log_menu_mouse)) REXLOG_INFO("[graw] menu mouse: press {:04X}", current);
    }
  }
}

}  // namespace

uint32_t MenuClicks() { return g_clicks; }
bool MenuClickPlaying() { return g_click_playing; }

bool PointerInMenu(float* x, float* y) {
  if (!REXCVAR_GET(graw_menu_mouse) || !REXCVAR_GET(mnk_mode) || !MenuShown()) return false;
  float aspect = 0.0f;
  if (!rex::input::mnk::PointerInWindow(x, y, &aspect) || aspect <= 0.0f) return false;
  constexpr float kPicture = 16.0f / 9.0f;
  if (aspect > kPicture) {
    *x = (*x - 0.5f) * (aspect / kPicture) + 0.5f;
  } else {
    *y = (*y - 0.5f) * (kPicture / aspect) + 0.5f;
  }
  return true;
}

void SetMenuMouseOff(bool off) { g_off = off; }

void SetPointerOnRow(PointerRow on) {
  g_on_row = on;
  ++g_row_polls;
}

void StartMenuMouse(rex::ui::Window* window) {
  static std::once_flag once;
  std::call_once(once, [window] {
    window->SetCursorAutoHideDelayMs(kCursorIdleMs);
    window->SetMenuCursor(MakeMenuCursor());
    {
      std::lock_guard lock(g_window_mutex);
      g_window = window;
    }
    std::thread(Loop).detach();
  });
}

void StopMenuMouse() {
  std::lock_guard lock(g_window_mutex);
  g_window = nullptr;
}

}  // namespace graw
