// graw - Red Storm's menus (the front end and the multiplayer program): what is on screen, and the mouse on their
// rows. Included once by each program's hooks file, which names its own addresses (NOTES 58, 59).
//
// Read from GR3Xenon_Release (the front end has the same code elsewhere):
//   a page stack: + 4 first entry, + 8 end; an entry = {page, u8 modal, s8 priority}; pushed by "push page"
//   page        : + 0x14 / + 0x18 its items (pointers), + 0x28 the item with the focus
//   item        : + 8 its widget
//   list widget : + 0x74 / + 0x78 rows (0x38 bytes each), + 0x10 rows it has room for (u8), + 0x12 gap (s8),
//                 + 0x98 the rows' rectangle {x0, x1, y0, y1} (s16), + 0xA8 rows shown (u8), + 0xAA first shown (s16),
//                 + 0xAC the chosen row (s16), + 0xB8 bit 1 = rows side by side
//   "choose row"(list, row, redraw, force) is what the D-pad's steps call.
// The pointer chooses a row only when it moved, so a resting mouse never fights the pad. The call is made on the
// game's own thread, just before it reads the pads.
#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>

#include "graw_menu_mouse.h"

REXCVAR_DECLARE(bool, graw_log_menu_mouse);

namespace graw::rs {

using GuestCall = void (*)(PPCContext&, uint8_t*);

inline std::atomic<uint32_t> g_stack{0};   // the page stack (learned from "push page")
inline std::atomic<uint32_t> g_list_vt{0};  // the list widget's vtable (learned from "choose row")

inline uint32_t U32(uint8_t* base, uint32_t a) { return rex::memory::load_and_swap<uint32_t>(base + a); }
inline int16_t S16(uint8_t* base, uint32_t a) { return int16_t(rex::memory::load_and_swap<uint16_t>(base + a)); }
inline bool GuestPointer(uint32_t a) { return a >= 0x40000000 && a < 0xC0000000 && !(a & 3); }

// The page on top, 0 = none.
inline uint32_t TopPage(uint8_t* base) {
  const uint32_t stack = g_stack.load(std::memory_order_relaxed);
  if (!stack) return 0;
  const uint32_t first = U32(base, stack + 4), end = U32(base, stack + 8);
  if (!GuestPointer(first) || !GuestPointer(end) || end <= first || end - first > 8 * 64) return 0;
  const uint32_t page = U32(base, end - 8);
  return GuestPointer(page) ? page : 0;
}

// The list with the focus on the page on top, 0 = none.
inline uint32_t FocusedList(uint8_t* base) {
  const uint32_t page = TopPage(base), vt = g_list_vt.load(std::memory_order_relaxed);
  if (!page || !vt) return 0;
  const uint32_t item = U32(base, page + 0x28);
  if (!GuestPointer(item)) return 0;
  const uint32_t widget = U32(base, item + 8);
  return GuestPointer(widget) && U32(base, widget) == vt ? widget : 0;
}

// Once per pad read, on the game's thread.
inline void PointAtRows(PPCContext& ctx, uint8_t* base, GuestCall choose_row) {
  float px = 0.0f, py = 0.0f;
  const uint32_t list = PointerInMenu(&px, &py) ? FocusedList(base) : 0;
  if (!list) {
    SetPointerOnRow(PointerRow::kUnknown);
    return;
  }
  const int rows = int(U32(base, list + 0x78) - U32(base, list + 0x74)) / 0x38;
  const int room = base[list + 0x10], gap = int8_t(base[list + 0x12]), shown = base[list + 0xA8];
  const int first = S16(base, list + 0xAA), chosen = S16(base, list + 0xAC);
  const int x0 = S16(base, list + 0x98), x1 = S16(base, list + 0x9A);
  const int y0 = S16(base, list + 0x9C), y1 = S16(base, list + 0x9E);
  const bool across = (base[list + 0xB8] & 2) != 0;
  static uint32_t logged = 0;
  if (REXCVAR_GET(graw_log_menu_mouse) && logged != list) {
    logged = list;
    REXLOG_INFO("[graw] menu list {:08X}: {} rows, room {}, gap {}, shown {} from {}, chosen {}, x {}..{} y {}..{}{}",
                list, rows, room, gap, shown, first, chosen, x0, x1, y0, y1, across ? ", side by side" : "");
  }
  const int length = across ? x1 - x0 : y1 - y0;
  if (rows <= 0 || room <= 0 || length <= 0 || x1 <= x0 || y1 <= y0) {
    SetPointerOnRow(PointerRow::kUnknown);
    return;
  }
  const float step = float(length + gap) / float(room);
  const float x = px * 1280.0f, y = py * 720.0f;
  const float along = across ? x - x0 : y - y0;
  const int at = int(along / step);
  const bool inside = x >= x0 && x < x1 && y >= y0 && y < y1 && at < shown && first + at < rows;
  SetPointerOnRow(inside ? PointerRow::kOnRow : PointerRow::kBesideRows);
  static float last_x = -1.0f, last_y = -1.0f;
  const bool moved = px != last_x || py != last_y;
  last_x = px;
  last_y = py;
  if (!inside || !moved || first + at == chosen) return;
  if (REXCVAR_GET(graw_log_menu_mouse)) REXLOG_INFO("[graw] menu mouse: row {} -> {}", chosen, first + at);
  PPCContext saved = ctx;
  ctx.r3.u64 = list;
  ctx.r4.s64 = first + at;
  ctx.r5.u64 = 0;
  ctx.r6.u64 = 0;
  choose_row(ctx, base);
  ctx = saved;
}

}  // namespace graw::rs

// The three hooks, at one program's addresses: choose row, push page, read the pads.
#define GRAW_RS_MENU_HOOKS(CHOOSE_ROW, PUSH_PAGE, READ_PADS)                        \
  REX_HOOK_RAW(CHOOSE_ROW) {                                                        \
    graw::rs::g_list_vt.store(graw::rs::U32(base, ctx.r3.u32), std::memory_order_relaxed); \
    __imp__##CHOOSE_ROW(ctx, base);                                                 \
  }                                                                                 \
  REX_HOOK_RAW(PUSH_PAGE) {                                                         \
    graw::rs::g_stack.store(ctx.r3.u32, std::memory_order_relaxed);                 \
    __imp__##PUSH_PAGE(ctx, base);                                                  \
  }                                                                                 \
  REX_HOOK_RAW(READ_PADS) {                                                         \
    graw::rs::PointAtRows(ctx, base, &__imp__##CHOOSE_ROW);                         \
    __imp__##READ_PADS(ctx, base);                                                  \
  }
