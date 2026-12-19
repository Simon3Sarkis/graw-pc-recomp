// graw.exe (default.xex, front end) and graw_mp.exe (GR3Xenon_Release.exe, the same Red Storm menus):
// PC SETTINGS and EXIT GAME rows in the game's own main menu. Addresses are the front end's; the multiplayer
// program's (GRAW_PC_MENU_MP) are the same functions found by tools/match_funcs.py (exact matches).
//
// The main menu (page "P_Main Menu" of Menus_Global.mgb, list "L_MainMenu") gets its rows from code:
// sub_82170C50 adds 3 rows to the list (sub_822D2110 list, template "", 0) and sets their text
// (sub_822D1758 list, row, column 0, text) from strings 954-956 (Campaign, Multiplayer, Instant Action).
// sub_82172178 shows the selected row's description (string 1219 + row) in the info window, and
// sub_821722F0 acts on the list's accept (row 1 = Multiplayer, else sub_82171DA0 with 0). Here two rows are
// added after them, with their own descriptions, and their accept is handled here. EXIT GAME asks with
// the game's own confirmation popup (the dialog manager sub_8218C4F8, request sub_8218CD30, style 2 =
// ACCEPT / CANCEL as in "Leave Multiplayer?"); ACCEPT closes the game the way the window's close does.
// PC SETTINGS turns the main menu's list into the PC SETTINGS pages (below: categories, then a category's
// settings as "Label: Value" rows; the info window shows the row's help). The test switch graw_settings_overlay
// opens the SDK's overlay instead.
// Switch: graw_pc_menu_rows (on). Texts are English for now.

#include <atomic>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <mutex>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/active_device.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <rex/runtime.h>

#if defined(GRAW_PC_MENU_MP)
#include "mp/generated/default/grawmp_init.h"
#define FN_ROWS sub_8217F0A0
#define IMP_ROWS __imp__sub_8217F0A0
#define FN_DESC sub_8217FFD0
#define IMP_DESC __imp__sub_8217FFD0
#define FN_ACCEPT sub_82180148
#define IMP_ACCEPT __imp__sub_82180148
#define FN_ACTION sub_8217FBF8
#define IMP_ACTION __imp__sub_8217FBF8
#define FN_RET0 sub_822536E8  // li r3,0; blr
#define FN_RET0_ADDR 0x822536E8u
#define FN_RET_ADDR 0x827BFED8u  // blr
#define FN_RET sub_827BFED8
#define FN_DIALOGS sub_8219A010
#define FN_DIALOG sub_8219A848
#define FN_ADD_ROW sub_822D3708
#define IMP_ADD_ROW __imp__sub_822D3708
#define FN_ROW_TEXT sub_822D2D50
#define IMP_ROW_TEXT __imp__sub_822D2D50
#define FN_INFO_TEXT sub_82177730
#define FN_CLEAR sub_822D3870
#define FN_FOCUS sub_822CFA18
#define FN_KEY_DOWN sub_822D4948
#define IMP_KEY_DOWN __imp__sub_822D4948
#define FN_KEY_UP sub_822D48A0
#define IMP_KEY_UP __imp__sub_822D48A0
#define FN_TITLE sub_821875F8
#define FN_INPUT_UPDATE sub_82136178  // the input pump, each frame (hands out the frame's pad events)
#define IMP_INPUT_UPDATE __imp__sub_82136178
#define FN_TEXT_BY_ID sub_821721D0
#define FN_TEXT_FREE sub_820D2D58
constexpr uint32_t kTextTable = 0x8281A038;
constexpr uint32_t kEmptyName = 0x8200A8F4;  // "" (the row template name the game passes)
#define FN_BAR_SLOT sub_82177790   // button bar: (bar, area, slot, text characters, primary, r8)
#define IMP_BAR_SLOT __imp__sub_82177790
#define FN_NAME_ID sub_822CBAE8    // (out, name) -> a name id
#define FN_FIND_CHILD sub_822CB550 // (container, name id) -> child object
constexpr uint32_t kNavbarName = 0x8200A8AC, kBarImageNames = 0x8200A8BC;
#else
#include "generated/default/graw_init.h"
#define FN_ROWS sub_82170C50
#define IMP_ROWS __imp__sub_82170C50
#define FN_DESC sub_82172178
#define IMP_DESC __imp__sub_82172178
#define FN_ACCEPT sub_821722F0
#define IMP_ACCEPT __imp__sub_821722F0
#define FN_ACTION sub_82171DA0
#define IMP_ACTION __imp__sub_82171DA0
#define FN_RET0 sub_822C8800  // li r3,0; blr
#define FN_RET0_ADDR 0x822C8800u
#define FN_RET_ADDR 0x826CC860u  // blr
#define FN_RET sub_826CC860
#define FN_DIALOGS sub_8218C4F8
#define FN_DIALOG sub_8218CD30
#define FN_ADD_ROW sub_822D2110
#define IMP_ADD_ROW __imp__sub_822D2110
#define FN_ROW_TEXT sub_822D1758
#define IMP_ROW_TEXT __imp__sub_822D1758
#define FN_INFO_TEXT sub_821718A0
#define FN_CLEAR sub_822D2278
#define FN_FOCUS sub_822CE4C0
#define FN_KEY_DOWN sub_822D4760
#define IMP_KEY_DOWN __imp__sub_822D4760
#define FN_KEY_UP sub_822D46B8
#define IMP_KEY_UP __imp__sub_822D46B8
#define FN_TITLE sub_82184070
#define FN_INPUT_UPDATE sub_82132C90  // the input pump, each frame (hands out the frame's pad events)
#define IMP_INPUT_UPDATE __imp__sub_82132C90
#define FN_TEXT_BY_ID sub_8216ECE0
#define FN_TEXT_FREE sub_820D48A0
constexpr uint32_t kTextTable = 0x82819DC8;
constexpr uint32_t kEmptyName = 0x8200A5B8;  // "" (the row template name the game passes)
#define FN_BAR_SLOT sub_821754D0   // button bar: (bar, area, slot, text characters, primary, r8)
#define IMP_BAR_SLOT __imp__sub_821754D0
#define FN_NAME_ID sub_822CCD28    // (out, name) -> a name id
#define FN_FIND_CHILD sub_822CC790 // (container, name id) -> child object
constexpr uint32_t kNavbarName = 0x8200A8C0, kBarImageNames = 0x8200A8D0;
#endif
#include "graw_pc_menu.h"
#include "graw_settings.h"

REXCVAR_DEFINE_BOOL(graw_log_menu_rows, false, "GRAW/Debug",
                    "Log every menu list row the game adds or labels (caller, list, row, text)");

REXCVAR_DEFINE_BOOL(graw_pc_menu_rows, true, "GRAW/PC",
                    "Front end main menu: add PC Settings and Exit Game after Instant Action (Exit Game asks "
                    "with the game's own popup and closes the game)");


namespace {
constexpr int kStockRows = 3;  // Campaign, Multiplayer, Instant Action
constexpr int kRowPcSettings = 3, kRowExitGame = 4;
constexpr uint32_t kDialogExitGame = 0x45584954;  // dialog id (ours)
// PC SETTINGS' questions (dialog ids of ours): "Apply these settings?" (X or Apply changes), the same on leaving
// with changes (CANCEL puts the old settings back), Restore defaults, and a note with OK only.
constexpr uint32_t kDialogApply = 0x41504C59, kDialogLeave = 0x4C454156, kDialogDefaults = 0x44464C54,
                   kDialogNote = 0x4E4F5445;

// Guest memory for the texts, their string objects ({1, characters}: the game's copies read +4 only),
// and the popup's listener (an object whose method table points at two functions that return at once;
// the first, ACCEPT, is hooked below for this listener only).
struct Guest {
  uint32_t pc_settings = 0, exit_game = 0, pc_settings_desc = 0, exit_game_desc = 0;
  uint32_t exit_title = 0, exit_message = 0, empty = 0;
  uint32_t listener = 0;
  uint32_t ask = 0;  // the current question's title and message (string objects, 0x1000 bytes)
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
    g.empty = PutText(base, at, u"");
    // Listener: {method table}; method 0 (ACCEPT) = FN_RET0 (li r3,0; blr), 1-7 = FN_RET_ADDR (blr).
    const uint32_t table = at;
    REX_STORE_U32(table, FN_RET0_ADDR);
    for (uint32_t i = 1; i < 8; ++i) REX_STORE_U32(table + i * 4, FN_RET_ADDR);
    g.listener = table + 32;
    REX_STORE_U32(g.listener, table);
    REXLOG_INFO("[graw] main menu rows: guest texts at {:08X} ({} bytes)", start, g.listener + 8 - start);
  });
}

// Calls a guest function in a frame of its own below the current one (r3-r10, then stack arguments at
// sp+84, +92...); returns its r3. The caller's registers are kept.
// Guest call chain from stack pointer sp (each frame's back chain at +0, its caller's saved LR at back - 8).
std::string GuestChain(uint8_t* base, uint32_t sp, int max_frames) {
  std::string chain;
  uint32_t frame = sp;
  for (int i = 0; i < max_frames && frame >= 0x40000000u && frame < 0x80000000u; ++i) {
    const uint32_t back = REX_LOAD_U32(frame);
    if (back <= frame || back - sp > 0x100000u || !(back & 0xFFFFu)) break;
    chain += fmt::format(" {:08X}", REX_LOAD_U32(back - 8));
    frame = back;
  }
  return chain;
}

uint32_t CallGuest(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*),
                   std::initializer_list<uint32_t> regs, std::initializer_list<uint32_t> stack = {}) {
  PPCContext saved = ctx;
  const uint32_t sp = (ctx.r1.u32 - 0x200) & ~15u;
  REX_STORE_U32(sp, ctx.r1.u32);  // back chain
  uint32_t i = 0;
  // (REX_STORE_U32 names its address twice: an i++ inside it skipped every second slot, so buttons 3 and 5 of
  // the popup were stack garbage and some questions crashed: runs fap3, map1.)
  for (uint32_t v : stack) {
    const uint32_t at = sp + 84 + 8 * i++;
    REX_STORE_U32(at, v);
  }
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
  const uint32_t manager = CallGuest(ctx, base, FN_DIALOGS, {});  // the dialog manager (made once)
  // sub_8218CD30(manager, id, title, message, listener, style, 0, button 1; stack: buttons 2-5).
  CallGuest(ctx, base, FN_DIALOG, {manager, id, title, message, g.listener, style, 0, g.empty},
            {g.empty, g.empty, g.empty, g.empty});
}

std::u16string ToGame(std::string_view text) {
  std::u16string t;
  for (unsigned char c : text) t.push_back(c >= 32 && c < 127 ? char16_t(c) : u'?');
  return t;
}

// The game's question popup with texts of ours: style 2 = ACCEPT / CANCEL (its Yes / No, as in "Leave
// Multiplayer?"), 3 = OK. The answer comes to the listener's method 0 (ACCEPT, OK) or 1 (CANCEL), r4 = id.
void Ask(PPCContext& ctx, uint8_t* base, uint32_t id, std::string_view title, std::string_view message,
         uint32_t style = 2) {
  Setup(base);
  if (!g.ask) g.ask = rex::Runtime::instance()->memory()->SystemHeapAlloc(0x1000);
  uint32_t at = g.ask;
  const uint32_t t = PutText(base, at, ToGame(title));
  const uint32_t m = PutText(base, at, ToGame(message.substr(0, 700)));
  REXLOG_INFO("[graw] PC SETTINGS: asks '{}' ({:08X})", title, id);
  ShowPopup(ctx, base, id, t, m, style);
}
}  // namespace

// --- PC SETTINGS in the main menu's list (NOTES 43) --------------------------------------------------------------
// The list (menu+44) is cleared (FN_CLEAR) and gets our rows (FN_ADD_ROW / FN_ROW_TEXT), the focus with FN_FOCUS
// (list, row, 1, 1); the list scrolls by itself. Keys: the input's listener stack (input+0x30..0x34, the top one
// last) gets each key down through FN_KEY_DOWN (method +28) and up through FN_KEY_UP (+24), key code at event[0]: 0x25-0x28 arrows,
// 0x2F A, 0x30 B (measured, run fen1). While a PC page is the top listener, LEFT / RIGHT / B are taken there.
// A (the list's accept), RIGHT: the next value, LEFT: the previous one (applied at once, graw_settings);
// B: back to the categories, then to the menu. The multiplayer pause menu works the same way with its list.
namespace {
enum class PcMode { kNone, kCategories, kCategory };
struct PcMenu {
  PcMode mode = PcMode::kNone;
  bool pause = false;  // the multiplayer pause menu (list at +52; else the main menu, list at +44)
  int category = 0;
  uint32_t self = 0;
  uint32_t page = 0;  // the input listener on top when PC SETTINGS opened (the menu's page)
  std::vector<graw::SettingRow> rows;
  uint32_t generation = 0;  // graw::SettingsGeneration() the rows were drawn at (a key capture ends: redraw)
  uint32_t texts = 0;  // guest scratch for row texts (copied by the game) and the info text
};
PcMenu g_pc;
uint32_t g_swallow_up = 0;  // a key whose down a PC page took: its up is not passed on (the pause menu closes on B up)
uint64_t g_down_seen = 0;  // keys (codes < 64) whose down came to the listeners
uint32_t g_top_listener = 0;  // the top input listener of the last key down (the list accepts on the key's up)
constexpr uint32_t kTextMainMenu = 0x05700369;  // "MAIN MENU" (the menu's init: text by id, then FN_TITLE)
constexpr uint32_t kKeyLeft = 0x25, kKeyRight = 0x27, kKeyB = 0x30, kKeyX = 0x31;  // A 0x2F (as YETI's ids)
constexpr uint32_t kTagPcRow = 0x60;  // the pause menu's PC rows: tags 0x60 + row (the stock accept runs 0-4)

uint32_t PcList(uint8_t* base) { return REX_LOAD_U32(g_pc.self + (g_pc.pause ? 52 : 44)); }

std::u16string ForGame(std::string_view text) {
  std::u16string t;
  for (unsigned char c : text) t.push_back(c >= 32 && c < 127 ? char16_t(c) : u'?');
  return t;
}

uint32_t GuestChars(uint8_t* base, int slot, const std::u16string& text) {
  if (!g_pc.texts) g_pc.texts = rex::Runtime::instance()->memory()->SystemHeapAlloc(0x1000);
  const uint32_t p = g_pc.texts + 0x400 * uint32_t(slot);
  const size_t n = std::min<size_t>(text.size(), 0x1FE);
  for (size_t i = 0; i < n; ++i) REX_STORE_U16(p + uint32_t(2 * i), uint16_t(text[i]));
  REX_STORE_U16(p + uint32_t(2 * n), 0);
  return p;
}

// The categories page: the categories, then Apply changes and Restore defaults.
int CategoryCount() { return int(graw::SettingCategories().size()); }
int RowApply() { return CategoryCount(); }
int RowDefaults() { return CategoryCount() + 1; }

std::u16string PcRowText(int row) {
  if (g_pc.mode == PcMode::kCategories) {
    const auto& cats = graw::SettingCategories();
    if (row == RowApply()) return graw::HasPendingChanges() ? u"Apply changes *" : u"Apply changes";
    if (row == RowDefaults()) return u"Restore defaults";
    return row < int(cats.size()) ? ForGame(cats[row]) : u"";
  }
  return row < int(g_pc.rows.size()) ? ForGame(graw::SettingText(g_pc.rows[row])) : u"";
}

// The menu's title (FN_TITLE(*(menu+0x20), string object {?, characters})); text 0: the game's own MAIN MENU.
void SetPcTitle(PPCContext& ctx, uint8_t* base, const std::u16string& text) {
  if (g_pc.pause) return;  // (its title: not found yet)
  const uint32_t panel = REX_LOAD_U32(g_pc.self + 0x20);
  if (!panel) return;
  if (!g_pc.texts) GuestChars(base, 0, u"");
  const uint32_t object = g_pc.texts + 0xFF0;
  if (text.empty()) {
    CallGuest(ctx, base, FN_TEXT_BY_ID, {object, REX_LOAD_U32(kTextTable), kTextMainMenu});
    CallGuest(ctx, base, FN_TITLE, {panel, object});
    CallGuest(ctx, base, FN_TEXT_FREE, {object});
    return;
  }
  REX_STORE_U32(object, 1);
  REX_STORE_U32(object + 4, GuestChars(base, 2, text));
  CallGuest(ctx, base, FN_TITLE, {panel, object});
}

std::u16string Upper(std::u16string t) {
  for (auto& c : t) c = c >= u'a' && c <= u'z' ? char16_t(c - 32) : c;
  return t;
}

void ShowPcRows(PPCContext& ctx, uint8_t* base, int focus) {
  SetPcTitle(ctx, base, g_pc.mode == PcMode::kCategories ? u"PC SETTINGS"
                                                         : Upper(ForGame(graw::SettingCategories()[g_pc.category])));
  const uint32_t list = PcList(base);
  CallGuest(ctx, base, FN_CLEAR, {list});
  int count = CategoryCount() + 2;
  if (g_pc.mode == PcMode::kCategory) {
    g_pc.rows = graw::SettingRows(g_pc.category);
    g_pc.generation = graw::SettingsGeneration();
    count = int(g_pc.rows.size());
  }
  for (int i = 0; i < count; ++i) {
    CallGuest(ctx, base, FN_ADD_ROW, {list, kEmptyName, g_pc.pause ? kTagPcRow + uint32_t(i) : 0});
    CallGuest(ctx, base, FN_ROW_TEXT, {list, uint32_t(i), 0, GuestChars(base, 0, PcRowText(i))});
  }
  CallGuest(ctx, base, FN_FOCUS, {list, uint32_t(std::clamp(focus, 0, count - 1)), 1, 1});
}

std::u16string PcHelp(int row) {
  if (g_pc.mode == PcMode::kCategories) {
    static const char* const kHelp[] = {
        "Screen mode, monitor, refresh rate, vsync, picture shape and the performance overlay.",
        "The resolution the game draws at and texture filtering.",
        "Frame rate, frame pacing and how new shaders are built.",
        "Volume and speakers.",
        "Controller, keyboard and mouse: prompts, paddles, mouse camera and the keys."};
    if (row == RowApply()) {
      return graw::HasPendingChanges() ? u"Apply the changed settings (marked *). X does the same on any page."
                                       : u"No setting has changed yet.";
    }
    if (row == RowDefaults()) return u"Every setting back to its default; the key bindings stay.";
    return row >= 0 && row < int(std::size(kHelp)) ? ForGame(kHelp[row]) : u"";
  }
  if (row < 0 || row >= int(g_pc.rows.size())) return u"";
  const auto& r = g_pc.rows[row];
  return ForGame(r.help + (r.locked ? "" : r.key ? "  X: apply." : "  Left / right: change, X: apply."));
}

void RebuildPauseMenu(PPCContext& ctx, uint8_t* base, uint32_t self);  // (multiplayer, below)

// The front end's button bar for the main menu as it stands (stock, or with B Back on PC pages).
void PcBar(PPCContext& ctx, uint8_t* base, uint32_t self) {
#if !defined(GRAW_PC_MENU_MP)
  CallGuest(ctx, base, sub_82170BC8, {self});
#else
  (void)ctx, (void)base, (void)self;
#endif
}

void LeavePcMenu(PPCContext& ctx, uint8_t* base) {
  g_pc.mode = PcMode::kNone;
  graw::EndSettings();
  const uint32_t list = PcList(base);
  if (g_pc.pause) {
    RebuildPauseMenu(ctx, base, g_pc.self);
    REXLOG_INFO("[graw] PC SETTINGS: back to the pause menu");
    return;
  }
  CallGuest(ctx, base, FN_CLEAR, {list});
  CallGuest(ctx, base, FN_ROWS, {g_pc.self});  // the stock rows and ours (hook below)
  SetPcTitle(ctx, base, u"");
  CallGuest(ctx, base, FN_FOCUS, {list, uint32_t(kRowPcSettings), 1, 1});
  PcBar(ctx, base, g_pc.self);  // the menu's own bar again (A Accept)
  REXLOG_INFO("[graw] PC SETTINGS: back to the main menu");
}

void EnterPcMenu(PPCContext& ctx, uint8_t* base, uint32_t self, bool pause) {
  g_pc.self = self;
  g_pc.pause = pause;
  g_pc.page = g_top_listener;
  g_pc.mode = PcMode::kCategories;
  graw::BeginSettings();  // changes wait for Apply
  ShowPcRows(ctx, base, 0);
  if (!pause) {
    CallGuest(ctx, base, FN_DESC, {self});
    PcBar(ctx, base, self);  // B Back joins A Accept (hook below)
  }
}

// The questions. Apply: "Apply these settings?" and what still needs a restart.
std::string ApplyMessage(bool leaving) {
  std::string m = "Apply these settings?";
  if (leaving) m += " CANCEL puts the old settings back.";
  if (const std::string r = graw::PendingRestartText(); !r.empty()) m += " " + r;
  return m;
}
void AskApply(PPCContext& ctx, uint8_t* base, bool leaving) {
  Ask(ctx, base, leaving ? kDialogLeave : kDialogApply, "Apply Settings?", ApplyMessage(leaving));
}
void ShowPcRowsHere(PPCContext& ctx, uint8_t* base) {
  ShowPcRows(ctx, base, int16_t(REX_LOAD_U16(PcList(base) + 172)));
  if (!g_pc.pause) CallGuest(ctx, base, FN_DESC, {g_pc.self});
}

// A on a PC row: a category opens, a setting moves to its next value.
void PcAccept(PPCContext& ctx, uint8_t* base, int row);

void StepPcRow(PPCContext& ctx, uint8_t* base, int row, int delta) {
  if (row < 0 || row >= int(g_pc.rows.size()) || !graw::StepSetting(g_pc.category, row, delta)) return;
  g_pc.rows = graw::SettingRows(g_pc.category);
  CallGuest(ctx, base, FN_ROW_TEXT, {PcList(base), uint32_t(row), 0, GuestChars(base, 0, PcRowText(row))});
}

// The rows' texts again, in place (a key row now waiting, or its new key).
void RedrawPcRows(PPCContext& ctx, uint8_t* base) {
  g_pc.generation = graw::SettingsGeneration();
  if (g_pc.mode != PcMode::kCategory) return;
  g_pc.rows = graw::SettingRows(g_pc.category);
  const uint32_t list = PcList(base);
  for (int i = 0; i < int(g_pc.rows.size()); ++i) {
    CallGuest(ctx, base, FN_ROW_TEXT, {list, uint32_t(i), 0, GuestChars(base, 0, PcRowText(i))});
  }
}

void PcAccept(PPCContext& ctx, uint8_t* base, int row) {
  if (g_pc.mode == PcMode::kCategories) {
    if (row == RowApply()) {
      if (graw::HasPendingChanges()) {
        AskApply(ctx, base, false);
      } else {
        Ask(ctx, base, kDialogNote, "Apply Settings", "No setting has changed.", 3);
      }
      return;
    }
    if (row == RowDefaults()) {
      Ask(ctx, base, kDialogDefaults, "Restore Defaults?",
          "Put every setting back to its default? The key bindings stay as they are.");
      return;
    }
    if (row < 0 || row >= int(graw::SettingCategories().size())) return;
    g_pc.mode = PcMode::kCategory;
    g_pc.category = row;
    REXLOG_INFO("[graw] PC SETTINGS: {}", graw::SettingCategories()[row]);
    ShowPcRows(ctx, base, 0);
  } else if (row >= 0 && row < int(g_pc.rows.size()) && g_pc.rows[row].key) {
    if (graw::BeginKeyCapture(g_pc.category, row)) RedrawPcRows(ctx, base);
  } else {
    StepPcRow(ctx, base, row, +1);
  }
  if (!g_pc.pause) CallGuest(ctx, base, FN_DESC, {g_pc.self});
}

// Once a frame (after the input's update) and at each key event: a key capture that ended redraws the rows.
void PcTick(PPCContext& ctx, uint8_t* base) {
  if (g_pc.mode != PcMode::kCategory || graw::SettingsGeneration() == g_pc.generation) return;
  RedrawPcRows(ctx, base);
  if (!g_pc.pause) CallGuest(ctx, base, FN_DESC, {g_pc.self});
}
}  // namespace

// The main menu's rows: the 3 stock rows, then PC Settings and Exit Game.
REX_HOOK_RAW(FN_ROWS) {
  const uint32_t self = ctx.r3.u32;
  if (self == g_pc.self && g_pc.mode != PcMode::kNone) {
    g_pc.mode = PcMode::kNone;
    graw::EndSettings();
  }
  IMP_ROWS(ctx, base);
  if (!REXCVAR_GET(graw_pc_menu_rows)) return;
  Setup(base);
  const uint32_t list = REX_LOAD_U32(self + 44);
  int row = kStockRows;
  for (uint32_t text : {g.pc_settings, g.exit_game}) {
    CallGuest(ctx, base, FN_ADD_ROW, {list, kEmptyName, 0});
    CallGuest(ctx, base, FN_ROW_TEXT, {list, uint32_t(row++), 0, REX_LOAD_U32(text + 4)});
  }
}

// The selected row's description (info window this+40): ours for the added rows.
REX_HOOK_RAW(FN_DESC) {
  const uint32_t self = ctx.r3.u32;
  const int16_t row = int16_t(REX_LOAD_U16(REX_LOAD_U32(self + 44) + 172));
  if (g_pc.mode != PcMode::kNone && self == g_pc.self && !g_pc.pause && !REX_LOAD_U8(self + 61)) {
    CallGuest(ctx, base, FN_INFO_TEXT, {REX_LOAD_U32(self + 40), GuestChars(base, 1, PcHelp(row))});
    ctx.r3.u64 = 0;
    return;
  }
  if (!REXCVAR_GET(graw_pc_menu_rows) || row < kStockRows || REX_LOAD_U8(self + 61)) {
    IMP_DESC(ctx, base);
    return;
  }
  const uint32_t text = row == kRowPcSettings ? g.pc_settings_desc : g.exit_game_desc;
  CallGuest(ctx, base, FN_INFO_TEXT, {REX_LOAD_U32(self + 40), REX_LOAD_U32(text + 4)});
  ctx.r3.u64 = 0;
}

// The list's accept. For an added row: run the stock handler with the row set to Multiplayer and its
// action (sub_82171DA0) held back; if it got there, the event was the list's accept: act on our row.
REX_HOOK_RAW(FN_ACCEPT) {
  const uint32_t self = ctx.r3.u32;
  const uint32_t list = REX_LOAD_U32(self + 44);
  const int16_t row = int16_t(REX_LOAD_U16(list + 172));
  const bool pc = g_pc.mode != PcMode::kNone && self == g_pc.self && !g_pc.pause;
  if (!REXCVAR_GET(graw_pc_menu_rows) || (row < kStockRows && !pc)) {
    IMP_ACCEPT(ctx, base);
    return;
  }
  REX_STORE_U16(list + 172, 1);
  g_probe = true;
  g_probe_hit = false;
  IMP_ACCEPT(ctx, base);
  g_probe = false;
  REX_STORE_U16(list + 172, uint16_t(row));
  if (!g_probe_hit) return;
  if (pc) {
    PcAccept(ctx, base, row);
    return;
  }
  if (row == kRowExitGame) {
    REXLOG_INFO("[graw] main menu: Exit Game");
    ShowPopup(ctx, base, kDialogExitGame, g.exit_title, g.exit_message, 2);
  } else {
    REXLOG_INFO("[graw] main menu: PC Settings");
    if (graw::SettingsOverlayForTests()) {
      graw::RequestPcSettings();  // test only: the SDK's overlay (graw_app.h)
      return;
    }
    EnterPcMenu(ctx, base, self, false);
  }
}

// Key downs to the input's listeners (top one first). While a PC page is the top listener: LEFT / RIGHT / B.
REX_HOOK_RAW(FN_KEY_DOWN) {
  const uint32_t input = ctx.r3.u32, key = REX_LOAD_U32(ctx.r4.u32);
  const uint32_t first = REX_LOAD_U32(input + 0x30), last = REX_LOAD_U32(input + 0x34);
  const uint32_t top = last > first ? REX_LOAD_U32(last - 4) : 0;
  if (REXCVAR_GET(graw_log_menu_rows)) {
    REXLOG_INFO("[graw] key down {:X}: top listener {:08X} (PC page {:08X}) chain{}", key, top, g_pc.page,
                GuestChain(base, ctx.r1.u32, 8));
  }
  // Ours while the page that was on top when PC SETTINGS opened still is (a popup or the match: not).
  const bool ours = g_pc.mode != PcMode::kNone && top && top == g_pc.page;
  if (ours) PcTick(ctx, base);
  if (key < 64) g_down_seen |= 1ull << key;
  // A controller button while a key row waits for its key: the wait ends (the key stays), the button is taken.
  if (ours && graw::KeyCaptureWaiting()) {
    graw::CancelKeyCaptureNow();
    RedrawPcRows(ctx, base);
    g_swallow_up = key;
    ctx.r3.u64 = 1;
    return;
  }
  if (REXCVAR_GET(graw_log_menu_rows) && ours) REXLOG_INFO("[graw] PC SETTINGS: key {:X}", key);
  if (!ours || (key != kKeyB && key != kKeyLeft && key != kKeyRight && key != kKeyX)) {
    g_top_listener = top;
    IMP_KEY_DOWN(ctx, base);
    return;
  }
  const int row = int16_t(REX_LOAD_U16(PcList(base) + 172));
  g_swallow_up = key;
  if (key == kKeyX) {
    if (graw::HasPendingChanges()) AskApply(ctx, base, false);
  } else if (key == kKeyB) {
    if (g_pc.mode == PcMode::kCategory) {
      g_pc.mode = PcMode::kCategories;
      ShowPcRows(ctx, base, g_pc.category);
    } else if (graw::HasPendingChanges()) {
      AskApply(ctx, base, true);  // leaving with changes
    } else {
      LeavePcMenu(ctx, base);
    }
  } else if (g_pc.mode == PcMode::kCategory) {
    IMP_KEY_DOWN(ctx, base);  // (the list's own left / right: nothing)
    StepPcRow(ctx, base, row, key == kKeyRight ? +1 : -1);
  }
  if (!g_pc.pause && g_pc.self) CallGuest(ctx, base, FN_DESC, {g_pc.self});
  ctx.r3.u64 = 1;  // taken
}

// Key ups (method +24): the up of a key a PC page took goes nowhere.
// The up of a key whose down the game didn't get (the key a capture took, e.g. Return, which also means A:
// the list accepts on A's up) goes nowhere either.
// The input pump, each frame (sub_82132C90 front end / sub_82136178 multiplayer: a loop over the frame's pad
// event records, 0x14 bytes each, -> sub_82132970 -> ... -> sub_8211E178, the key down / up handler -> the
// listeners; call chains of runs key1 / mkey1): PC pages redraw after a key capture.
REX_HOOK_RAW(FN_INPUT_UPDATE) {
  IMP_INPUT_UPDATE(ctx, base);
  static uint32_t calls = 0;
  if (REXCVAR_GET(graw_log_menu_rows) && ++calls % 600 == 0) REXLOG_INFO("[graw] input pump: {} calls", calls);
  if (g_pc.mode == PcMode::kCategory) {
    const uint64_t r3 = ctx.r3.u64;
    PcTick(ctx, base);
    ctx.r3.u64 = r3;
  }
}

REX_HOOK_RAW(FN_KEY_UP) {
  const uint32_t key = REX_LOAD_U32(ctx.r4.u32);
  if (g_pc.mode != PcMode::kNone) PcTick(ctx, base);
  const bool seen = key < 64 && (g_down_seen >> key & 1);
  if (key < 64) g_down_seen &= ~(1ull << key);
  if ((g_swallow_up && key == g_swallow_up) || (g_pc.mode != PcMode::kNone && key < 64 && !seen)) {
    if (key == g_swallow_up) g_swallow_up = 0;
    ctx.r3.u64 = 1;
    return;
  }
  IMP_KEY_UP(ctx, base);
}


REX_HOOK_RAW(FN_ACTION) {
  if (g_probe) {
    g_probe_hit = true;
    return;
  }
  IMP_ACTION(ctx, base);
}

// FN_RET0 (li r3,0; blr): a default method of many classes; method 0 (ACCEPT) of our popup's
// listener. r4 = the dialog id.
#if !defined(GRAW_PC_MENU_MP)
namespace {
void RebuildPauseMenu(PPCContext&, uint8_t*, uint32_t) {}  // (no pause menu in the front end)
}  // namespace

// The main menu's button bar (sub_82170BC8(menu), also run by the game when the menu comes back on top):
// bar *(0x8281A080), area *(menu+0x20): clear sub_82175670(bar, area, 0, 1) + sub_82175658(bar, area, 0, 0, 1),
// then sub_82175720(bar, area, slot, text, 1, 1): slot 1 A "Accept" (0x057001A3). On PC pages B "Back"
// (slot 0, text 0x057001A5, as the game's own pages: 20 calls) is added.
REX_HOOK_RAW(sub_82170BC8) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82170BC8(ctx, base);
  if (g_pc.mode == PcMode::kNone || g_pc.pause || self != g_pc.self) return;
  CallGuest(ctx, base, sub_82175720, {REX_LOAD_U32(0x8281A080), REX_LOAD_U32(self + 0x20), 0, 0x057001A5, 0, 1});
}

#endif

// An answer to one of PC SETTINGS' questions (ACCEPT: yes).
void PcAnswer(PPCContext& ctx, uint8_t* base, uint32_t id, bool yes) {
  REXLOG_INFO("[graw] PC SETTINGS: answer {} to {:08X}", yes ? "ACCEPT" : "CANCEL", id);
  if (g_pc.mode == PcMode::kNone) return;
  switch (id) {
    case kDialogApply:
      if (yes) graw::ApplySettings();
      ShowPcRowsHere(ctx, base);
      break;
    case kDialogLeave:
      if (yes) {
        graw::ApplySettings();
      } else {
        graw::RevertSettings();
      }
      LeavePcMenu(ctx, base);
      break;
    case kDialogDefaults:
      if (yes) graw::RestoreDefaultSettings();
      ShowPcRowsHere(ctx, base);
      break;
    default:
      break;
  }
}

REX_HOOK_RAW(FN_RET0) {
  if (g.listener && ctx.r3.u32 == g.listener) {
    if (ctx.r4.u32 == kDialogExitGame) {
      graw::RequestExit();
    } else {
      PcAnswer(ctx, base, ctx.r4.u32, true);
    }
  }
  ctx.r3.u64 = 0;
}

// FN_RET (blr): methods 1-7 of our listener; method 1 = CANCEL.
REX_HOOK_RAW(FN_RET) {
  if (g.listener && ctx.r3.u32 == g.listener && ctx.r4.u32 != kDialogExitGame) {
    PcAnswer(ctx, base, ctx.r4.u32, false);
  }
}

// Research log (graw_log_menu_rows): every list row added (list, template) and labelled (row, text).
REX_HOOK_RAW(FN_ADD_ROW) {
  if (REXCVAR_GET(graw_log_menu_rows))
    REXLOG_INFO("[graw] menu row added: list {:08X} from {:08X}", ctx.r3.u32, uint32_t(ctx.lr));
  IMP_ADD_ROW(ctx, base);
}
REX_HOOK_RAW(FN_ROW_TEXT) {
  if (REXCVAR_GET(graw_log_menu_rows)) {
    std::string text;
    for (uint32_t a = ctx.r6.u32, i = 0; a && i < 64; ++i) {
      const uint16_t c = REX_LOAD_U16(a + i * 2);
      if (!c) break;
      text += c < 128 ? char(c) : '?';
    }
    REXLOG_INFO("[graw] menu row text: list {:08X} row {} column {} '{}' from {:08X}", ctx.r3.u32, ctx.r4.s32,
                ctx.r5.s32, text, uint32_t(ctx.lr));
  }
  IMP_ROW_TEXT(ctx, base);
}

#if defined(GRAW_PC_MENU_MP)
// The multiplayer program's in-match pause menu ("Start Menu": In-Game Options, Abort Mission, Multiplayer
// Menu...). sub_821840B8(menu) rebuilds its list (menu+52) after each action; each row carries an action
// tag (AddRow's third argument; row array at list+116, 56 bytes a row, tag at +28). The accept,
// sub_82185528, runs tags 0-4 and ignores others (unless menu+79 is set). PC Settings and Exit Game are
// added last with tags of their own and handled after the stock accept.
namespace {
constexpr uint32_t kTagPcSettings = 0x50, kTagExitGame = 0x51;
uint32_t RowCount(uint8_t* base, uint32_t list) {
  return (REX_LOAD_U32(list + 120) - REX_LOAD_U32(list + 116)) / 56;
}
}  // namespace

namespace {
void RebuildPauseMenu(PPCContext& ctx, uint8_t* base, uint32_t self) {
  CallGuest(ctx, base, sub_821840B8, {self, 0});
  const uint32_t list = REX_LOAD_U32(self + 52);
  CallGuest(ctx, base, FN_FOCUS, {list, RowCount(base, list) - 2, 1, 1});  // PC Settings
}
}  // namespace

REX_HOOK_RAW(sub_821840B8) {
  const uint32_t self = ctx.r3.u32;
  if (self == g_pc.self && g_pc.mode != PcMode::kNone) {  // the game's own rebuild (after an action)
    g_pc.mode = PcMode::kNone;
    graw::EndSettings();
  }
  __imp__sub_821840B8(ctx, base);
  if (!REXCVAR_GET(graw_pc_menu_rows)) return;
  Setup(base);
  const uint32_t list = REX_LOAD_U32(self + 52);
  for (auto [tag, text] : {std::pair{kTagPcSettings, g.pc_settings}, std::pair{kTagExitGame, g.exit_game}}) {
    CallGuest(ctx, base, FN_ADD_ROW, {list, kEmptyName, tag});
    CallGuest(ctx, base, FN_ROW_TEXT, {list, RowCount(base, list) - 1, 0, REX_LOAD_U32(text + 4)});
  }
}

// The pause list's cancel (B): its listener's method 1 (sub_821861C8, r3 = menu+4) closes the Start Menu
// (sub_82185FE0). A B that a PC page took (back to the categories or the pause rows) doesn't close it.
REX_HOOK_RAW(sub_821861C8) {
  if (g_swallow_up == kKeyB && ctx.r3.u32 - 4 == g_pc.self) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_821861C8(ctx, base);
}

REX_HOOK_RAW(sub_82185528) {
  const uint32_t self = ctx.r3.u32;
  const uint32_t list = REX_LOAD_U32(self + 52);
  const int16_t row = int16_t(REX_LOAD_U16(list + 172));
  const bool stock_dialog = REX_LOAD_U8(self + 79) != 0;
  const uint32_t tag = row >= 0 && uint32_t(row) < RowCount(base, list)
                           ? REX_LOAD_U32(REX_LOAD_U32(list + 116) + uint32_t(row) * 56 + 28)
                           : 0xFFFFFFFFu;
  if (g_pc.mode != PcMode::kNone && g_pc.pause && self == g_pc.self) {
    if (!stock_dialog && tag >= kTagPcRow && tag < kTagPcRow + 0x100) {
      PcAccept(ctx, base, int(tag - kTagPcRow));
      return;
    }
    __imp__sub_82185528(ctx, base);
    return;
  }
  __imp__sub_82185528(ctx, base);
  if (!REXCVAR_GET(graw_pc_menu_rows) || stock_dialog) return;
  if (tag == kTagExitGame) {
    REXLOG_INFO("[graw] pause menu: Exit Game");
    ShowPopup(ctx, base, kDialogExitGame, g.exit_title, g.exit_message, 2);
  } else if (tag == kTagPcSettings) {
    REXLOG_INFO("[graw] pause menu: PC Settings");
    if (graw::SettingsOverlayForTests()) {
      graw::RequestPcSettings();  // test only: the SDK's overlay (graw_app.h)
      return;
    }
    EnterPcMenu(ctx, base, self, true);
  }
}
#endif

// --- Keyboard prompts on the button bar (NOTES 51) -----------------------------------------------------------
// The Red Storm menus' button bar (front end pages, the multiplayer lobby and Start Menu): FN_BAR_SLOT(bar,
// area, slot, text, ...) sets slot n's text widget (B_text, A_text, X_text, Y_text, ... in "A_navbar") and shows
// its picture (B_image, A_image, ...) when the text isn't empty. With keyboard prompts (the SDK's
// input_prompts: auto after a key or the mouse, or keyboard) the text gets the bound key in front ("[Enter]
// Accept", "[Backspace] Back") and the pad picture is hidden. The bar is set as a page opens, so a switch of
// device shows on the next page.
namespace {
std::string MenuKey(const char* cvar, std::initializer_list<const char*> prefer) {
  const std::string bind = rex::cvar::Query<std::string>(cvar);
  std::vector<std::string> tokens;
  for (size_t at = 0; at <= bind.size();) {
    const size_t comma = std::min(bind.find(',', at), bind.size());
    if (comma > at) tokens.push_back(bind.substr(at, comma - at));
    at = comma + 1;
  }
  for (const char* want : prefer)
    for (const auto& t : tokens)
      if (t == want) return rex::input::KeyLabel(t);
  return tokens.empty() ? std::string() : rex::input::KeyLabel(tokens.front());
}
}  // namespace

// Every button bar seen (its page area and "A_navbar" object): graw_probe_navbars logs their flags, to find a
// "menu shown" signal for multiplayer's menu mouse (NOTES 51).
namespace {
std::array<std::atomic<uint64_t>, 32> g_navbars{};
void RememberNavbar(uint32_t area, uint32_t navbar) {
  if (!area || !navbar) return;
  const uint64_t entry = uint64_t(area) << 32 | navbar;
  for (auto& slot : g_navbars) {
    uint64_t seen = slot.load();
    if (seen == entry) return;
    if (!seen && slot.compare_exchange_strong(seen, entry)) return;
  }
}
void ProbeNavbars(std::string_view) {
  auto* runtime = rex::Runtime::instance();
  if (!runtime) return;
  uint8_t* base = runtime->virtual_membase();
  for (auto& slot : g_navbars) {
    const uint64_t entry = slot.load();
    if (!entry) break;
    const uint32_t area = uint32_t(entry >> 32), navbar = uint32_t(entry);
    const uint32_t inner = REX_LOAD_U32(navbar + 8);
    REXLOG_INFO("[graw] navbar {:08X} in area {:08X}: area +24 {:02X}, navbar +24 {:02X}, inner {:08X} +24 {:02X}",
                navbar, area, REX_LOAD_U8(area + 24), REX_LOAD_U8(navbar + 24), inner,
                inner >= 0x40000000u && inner < 0xA0000000u ? REX_LOAD_U8(inner + 24) : 0);
  }
}
}  // namespace
REXCVAR_DEFINE_COMMAND_ARGS(graw_probe_navbars, ProbeNavbars, "GRAW/Debug",
                            "Log the visibility bytes of every button bar seen (menu mouse research)");

REX_HOOK_RAW(FN_BAR_SLOT) {
  const uint32_t area = ctx.r4.u32, slot = ctx.r5.u32, text = ctx.r6.u32;
  std::string key;
  if (rex::input::PromptFamily() == rex::input::InputFamily::kKeyboardMouse && slot <= 3 && text &&
      REX_LOAD_U16(text)) {
    static const char* const kBind[4] = {"keybind_b", "keybind_a", "keybind_x", "keybind_y"};
    key = slot == 0   ? MenuKey(kBind[0], {"Backspace", "Escape"})
          : slot == 1 ? MenuKey(kBind[1], {"Return", "Space"})
                      : MenuKey(kBind[slot], {});
  }
  static uint32_t buffers = 0;  // one 256-byte UTF-16 text per slot (the widget may keep the pointer)
  if (!buffers) buffers = rex::Runtime::instance()->memory()->SystemHeapAlloc(4 * 256 + 16);
  if (!key.empty()) {
    const uint32_t out = buffers + slot * 256;
    uint32_t p = out;
    for (char c : "[" + key + "] ") REX_STORE_U16(p, uint16_t(uint8_t(c))), p += 2;
    for (uint32_t q = text; REX_LOAD_U16(q) && p < out + 254; q += 2) REX_STORE_U16(p, REX_LOAD_U16(q)), p += 2;
    REX_STORE_U16(p, 0);
    ctx.r6.u64 = out;
  }
  IMP_BAR_SLOT(ctx, base);
  // The slot's pad picture: area > "A_navbar" > its +8 object's +48 container > "<button>_image".
  const uint32_t scratch = buffers + 4 * 256;
  auto find = [&](uint32_t container, uint32_t name) -> uint32_t {
    if (!container) return 0;
    const uint32_t id_at = CallGuest(ctx, base, FN_NAME_ID, {scratch, name});
    return CallGuest(ctx, base, FN_FIND_CHILD, {container, REX_LOAD_U32(id_at)});
  };
  const uint32_t navbar = find(area, kNavbarName);
  RememberNavbar(area, navbar);
  if (key.empty()) return;
  const uint32_t inner = navbar ? REX_LOAD_U32(navbar + 8) : 0;
  const uint32_t container = inner ? REX_LOAD_U32(inner + 48) : 0;
  const uint32_t image = find(container, REX_LOAD_U32(kBarImageNames + 4 * slot));
  if (image) REX_STORE_U8(image + 24, REX_LOAD_U8(image + 24) & 0x7F);
  if (REXCVAR_GET(graw_log_menu_rows))
    REXLOG_INFO("[graw] button bar slot {}: key {}, picture {:08X} hidden", slot, key, image);
}
