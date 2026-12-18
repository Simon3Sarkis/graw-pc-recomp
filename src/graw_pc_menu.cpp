// graw.exe (default.xex, front end): PC SETTINGS and EXIT GAME rows in the game's own main menu.
//
// The main menu (page "P_Main Menu" of Menus_Global.mgb, list "L_MainMenu") gets its rows from code:
// sub_82170C50 adds 3 rows to the list (sub_822D2110 list, template "", 0) and sets their text
// (sub_822D1758 list, row, column 0, text) from strings 954-956 (Campaign, Multiplayer, Instant Action).
// sub_82172178 shows the selected row's description (string 1219 + row) in the info window, and
// sub_821722F0 acts on the list's accept (row 1 = Multiplayer, else sub_82171DA0 with 0). Here two rows are
// added after them, with their own descriptions, and their accept is handled here. EXIT GAME asks with
// the game's own confirmation popup (the dialog manager sub_8218C4F8, request sub_8218CD30, style 2 =
// ACCEPT / CANCEL as in "Leave Multiplayer?"); ACCEPT closes the game the way the window's close does.
// Switch: graw_pc_menu_rows (on). Texts are English for now.

#include <atomic>
#include <cstdint>
#include <cstring>
#include <functional>
#include <mutex>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <rex/runtime.h>

#include "generated/default/graw_init.h"
#include "graw_pc_menu.h"

REXCVAR_DEFINE_BOOL(graw_pc_menu_rows, true, "GRAW/PC",
                    "Front end main menu: add PC Settings and Exit Game after Instant Action (Exit Game asks "
                    "with the game's own popup and closes the game)");

namespace graw {
namespace {
std::function<void()> g_exit_handler;
std::mutex g_exit_mutex;
}  // namespace

void SetExitHandler(std::function<void()> handler) {
  std::lock_guard<std::mutex> lock(g_exit_mutex);
  g_exit_handler = std::move(handler);
}

void RequestExit() {
  std::lock_guard<std::mutex> lock(g_exit_mutex);
  REXLOG_INFO("[graw] Exit Game: closing");
  if (g_exit_handler) g_exit_handler();
}
}  // namespace graw

namespace {
constexpr int kStockRows = 3;  // Campaign, Multiplayer, Instant Action
constexpr int kRowPcSettings = 3, kRowExitGame = 4;
constexpr uint32_t kEmptyName = 0x8200A5B8;  // "" (the row template name the game passes)
constexpr uint32_t kDialogExitGame = 0x45584954, kDialogPcSettings = 0x50435345;  // dialog ids (ours)

// Guest memory for the texts, their string objects ({1, characters}: the game's copies read +4 only),
// and the popup's listener (an object whose method table points at two functions that return at once;
// the first, ACCEPT, is hooked below for this listener only).
struct Guest {
  uint32_t pc_settings = 0, exit_game = 0, pc_settings_desc = 0, exit_game_desc = 0;
  uint32_t exit_title = 0, exit_message = 0, pc_title = 0, pc_message = 0, empty = 0;
  uint32_t listener = 0;
};
Guest g;
std::once_flag g_once;
std::atomic<bool> g_probe{false}, g_probe_hit{false};

uint32_t PutText(uint8_t* base, uint32_t& at, std::u16string_view text) {
  // A string object {1, characters} followed by the characters (UTF-16, big-endian, 0-terminated).
  const uint32_t object = at;
  REX_STORE_U32(object, 1);
  REX_STORE_U32(object + 4, object + 8);
  uint32_t p = object + 8;
  for (char16_t c : text) REX_STORE_U16(p, uint16_t(c)), p += 2;
  REX_STORE_U16(p, 0);
  at = (p + 2 + 7) & ~7u;
  return object;
}

void Setup(uint8_t* base) {
  std::call_once(g_once, [base]() {
    auto* memory = rex::Runtime::instance()->memory();
    uint32_t at = memory->SystemHeapAlloc(0x1000);
    const uint32_t start = at;
    g.pc_settings = PutText(base, at, u"PC Settings");
    g.exit_game = PutText(base, at, u"Exit Game");
    g.pc_settings_desc = PutText(base, at, u"Display, graphics and controls of the PC version.");
    g.exit_game_desc = PutText(base, at, u"Close the game and return to Windows.");
    g.exit_title = PutText(base, at, u"Exit Game?");
    g.exit_message = PutText(base, at, u"Are you sure you want to exit the game?");
    g.pc_title = PutText(base, at, u"PC Settings");
    g.pc_message = PutText(base, at, u"The PC settings pages are not ready yet.");
    g.empty = PutText(base, at, u"");
    // Listener: {method table}; methods 0 (ACCEPT) = sub_822C8800 (li r3,0; blr), 1-4 = sub_826CC860 (blr).
    const uint32_t table = at;
    REX_STORE_U32(table, 0x822C8800);
    for (uint32_t i = 1; i < 8; ++i) REX_STORE_U32(table + i * 4, 0x826CC860);
    g.listener = table + 32;
    REX_STORE_U32(g.listener, table);
    REXLOG_INFO("[graw] main menu rows: guest texts at {:08X} ({} bytes)", start, g.listener + 8 - start);
  });
}

// Calls a guest function in a frame of its own below the current one (r3-r10, then stack arguments at
// sp+84, +92...); returns its r3. The caller's registers are kept.
uint32_t CallGuest(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*),
                   std::initializer_list<uint32_t> regs, std::initializer_list<uint32_t> stack = {}) {
  PPCContext saved = ctx;
  const uint32_t sp = (ctx.r1.u32 - 0x200) & ~15u;
  REX_STORE_U32(sp, ctx.r1.u32);  // back chain
  uint32_t i = 0;
  for (uint32_t v : stack) REX_STORE_U32(sp + 84 + 8 * i++, v);
  PPCRegister* r[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  i = 0;
  for (uint32_t v : regs) r[i++]->u64 = v;
  ctx.r1.u64 = sp;
  fn(ctx, base);
  const uint32_t result = ctx.r3.u32;
  ctx = saved;
  return result;
}

void ShowPopup(PPCContext& ctx, uint8_t* base, uint32_t id, uint32_t title, uint32_t message, uint32_t style) {
  const uint32_t manager = CallGuest(ctx, base, sub_8218C4F8, {});  // the dialog manager (made once)
  // sub_8218CD30(manager, id, title, message, listener, style, 0, button 1; stack: buttons 2-5).
  CallGuest(ctx, base, sub_8218CD30, {manager, id, title, message, g.listener, style, 0, g.empty},
            {g.empty, g.empty, g.empty, g.empty});
}
}  // namespace

// The main menu's rows: the 3 stock rows, then PC Settings and Exit Game.
REX_HOOK_RAW(sub_82170C50) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82170C50(ctx, base);
  if (!REXCVAR_GET(graw_pc_menu_rows)) return;
  Setup(base);
  const uint32_t list = REX_LOAD_U32(self + 44);
  int row = kStockRows;
  for (uint32_t text : {g.pc_settings, g.exit_game}) {
    CallGuest(ctx, base, sub_822D2110, {list, kEmptyName, 0});
    CallGuest(ctx, base, sub_822D1758, {list, uint32_t(row++), 0, REX_LOAD_U32(text + 4)});
  }
}

// The selected row's description (info window this+40): ours for the added rows.
REX_HOOK_RAW(sub_82172178) {
  const uint32_t self = ctx.r3.u32;
  const int16_t row = int16_t(REX_LOAD_U16(REX_LOAD_U32(self + 44) + 172));
  if (!REXCVAR_GET(graw_pc_menu_rows) || row < kStockRows || REX_LOAD_U8(self + 61)) {
    __imp__sub_82172178(ctx, base);
    return;
  }
  const uint32_t text = row == kRowPcSettings ? g.pc_settings_desc : g.exit_game_desc;
  CallGuest(ctx, base, sub_821718A0, {REX_LOAD_U32(self + 40), REX_LOAD_U32(text + 4)});
  ctx.r3.u64 = 0;
}

// The list's accept. For an added row: run the stock handler with the row set to Multiplayer and its
// action (sub_82171DA0) held back; if it got there, the event was the list's accept: act on our row.
REX_HOOK_RAW(sub_821722F0) {
  const uint32_t self = ctx.r3.u32;
  const uint32_t list = REX_LOAD_U32(self + 44);
  const int16_t row = int16_t(REX_LOAD_U16(list + 172));
  if (!REXCVAR_GET(graw_pc_menu_rows) || row < kStockRows) {
    __imp__sub_821722F0(ctx, base);
    return;
  }
  REX_STORE_U16(list + 172, 1);
  g_probe = true;
  g_probe_hit = false;
  __imp__sub_821722F0(ctx, base);
  g_probe = false;
  REX_STORE_U16(list + 172, uint16_t(row));
  if (!g_probe_hit) return;
  if (row == kRowExitGame) {
    REXLOG_INFO("[graw] main menu: Exit Game");
    ShowPopup(ctx, base, kDialogExitGame, g.exit_title, g.exit_message, 2);
  } else {
    REXLOG_INFO("[graw] main menu: PC Settings");
    ShowPopup(ctx, base, kDialogPcSettings, g.pc_title, g.pc_message, 3);
  }
}

REX_HOOK_RAW(sub_82171DA0) {
  if (g_probe) {
    g_probe_hit = true;
    return;
  }
  __imp__sub_82171DA0(ctx, base);
}

// sub_822C8800 (li r3,0; blr): a default method of many classes; method 0 (ACCEPT) of our popup's
// listener. r4 = the dialog id.
REX_HOOK_RAW(sub_822C8800) {
  if (g.listener && ctx.r3.u32 == g.listener && ctx.r4.u32 == kDialogExitGame) {
    graw::RequestExit();
  }
  ctx.r3.u64 = 0;
}
