// graw - Red Storm's menus (the front end and the multiplayer program): what is on screen, and the mouse on their
// rows. Included once by each program's hooks file, which names its own addresses (NOTES 58, 59).
//
// Read from GR3Xenon_Release (the front end has the same code elsewhere):
//   a page stack: + 4 first entry, + 8 end; an entry = {page, u8 modal, s8 priority}; pushed by "push page"
//   page        : + 0x14 / + 0x18 its items (pointers), + 0x28 the item with the focus
//   item        : + 8 its widget, + 0xC its caption; the caption's text element is at + 0x40, and that element's
//                 + 0x1C / + 0x1E are where the item starts on the screen, x and y (s16)
//   list widget : + 0x74 / + 0x78 rows (0x38 bytes each), + 0x10 rows it has room for (u8), + 0x12 gap (s8),
//                 + 0x98 the rows' rectangle {x0, x1, y0, y1} (s16), + 0xA8 rows shown (u8), + 0xAA first shown (s16),
//                 + 0xAC the chosen row (s16), + 0xB8 bit 1 = rows side by side
//                 + 0x90 the rectangle of the arrow before the rows, the same layout (empty without arrows)
//                 The rectangles are on the screen already in the menus before a match, and inside their panel in the
//                 match's menu; + 4 is a text element of its own (its start stays 0, 0 in the match: not usable).
//   button      : a widget of its own per row (the lobby): + 0x8C / + 0x8E its start on the screen, x and y; its picture is
//                 338 x 48 pixels, 88 right of and 8 below that (measured in the lobby, NOTES 66). The item's flags,
//                 item + 0x4C: 0x40 = can have the focus.
//   "set focus"(page, item) tells the old and the new item, then sets page + 0x28.
//   "choose row"(list, row, redraw, force) is what the D-pad's steps call; the list's input handler (sub_822D0DF8) then
//   calls the item's vtable + 12, which "set focus" calls too.
// The pointer chooses a row only when it moved, so a resting mouse never fights the pad. The call is made on the
// game's own thread, just before it reads the pads.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <utility>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/func.h>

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

struct Rect {
  int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
  bool Has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

// The item's list widget, 0 = it is something else.
inline uint32_t ItemList(uint8_t* base, uint32_t item) {
  const uint32_t vt = g_list_vt.load(std::memory_order_relaxed);
  if (!vt || !GuestPointer(item)) return 0;
  const uint32_t widget = U32(base, item + 8);
  return GuestPointer(widget) && U32(base, widget) == vt ? widget : 0;
}

// Where a list's rows are on the screen.
inline Rect ListRect(uint8_t* base, uint32_t item, uint32_t list) {
  Rect r{S16(base, list + 0x98), S16(base, list + 0x9A), S16(base, list + 0x9C), S16(base, list + 0x9E)};
  const uint32_t caption = U32(base, item + 0xC), text = U32(base, list + 4);
  if (GuestPointer(caption) && GuestPointer(text) && U32(base, caption + 0x40) == U32(base, text)) {
    const int dx = S16(base, caption + 0x5C) - std::min<int>(r.x0, S16(base, list + 0x90));
    const int dy = S16(base, caption + 0x5E) - std::min<int>(r.y0, S16(base, list + 0x94));
    if (dx >= 0 && dy >= 0 && r.x1 + dx <= 1280 && r.y1 + dy <= 720) {
      r.x0 += dx, r.x1 += dx;
      r.y0 += dy, r.y1 += dy;
    }
  }
  return r;
}

// The item under the pointer that can have the focus, 0 = none.
inline uint32_t ItemAt(uint8_t* base, uint32_t page, uint32_t button_vt, float x, float y) {
  const uint32_t first = U32(base, page + 0x14), end = U32(base, page + 0x18);
  if (!GuestPointer(first) || !GuestPointer(end) || end <= first || end - first > 4 * 256) return 0;
  for (uint32_t p = first; p < end; p += 4) {
    const uint32_t item = U32(base, p);
    if (!GuestPointer(item) || !GuestPointer(U32(base, item + 8))) continue;
    const uint32_t widget = U32(base, item + 8);
    if (U32(base, widget) == button_vt) {
      const int bx = S16(base, widget + 0x8C) + 88, by = S16(base, widget + 0x8E) + 8;
      if ((base[item + 0x4C] & 0x40) && Rect{bx, bx + 338, by, by + 48}.Has(x, y)) return item;
    } else if (const uint32_t list = ItemList(base, item)) {
      if ((base[item + 0x4C] & 0x40) && U32(base, list + 0x78) > U32(base, list + 0x74) &&
          ListRect(base, item, list).Has(x, y)) {
        return item;
      }
    }
  }
  return 0;
}

// Once per pad read, on the game's thread. set_focus / button_vt: null / 0 in a program without pages of buttons.
inline void PointAtRows(PPCContext& ctx, uint8_t* base, GuestCall choose_row, GuestCall set_focus, uint32_t button_vt) {
  static float last_x = -1.0f, last_y = -1.0f;
  float px = 0.0f, py = 0.0f;
  const bool in_menu = PointerInMenu(&px, &py);
  // A click settles the row under the pointer, also when a menu opened under a resting mouse; until its press of A is
  // over, the pointer moves nothing. Kept up to date on pages without rows too, or the next page would take what was
  // done there for a click or a move of its own.
  static uint32_t last_clicks = 0;
  const uint32_t clicks = MenuClicks();
  const bool clicked = std::exchange(last_clicks, clicks) != clicks, held = MenuClickPlaying() && !clicked;
  if (!in_menu) last_x = last_y = -1.0f;  // where the pointer is when the next menu opens is no move
  if (in_menu && last_x < 0.0f) last_x = px, last_y = py;
  const bool moved = clicked || (!held && (px != last_x || py != last_y));
  if (in_menu && !held) last_x = px, last_y = py;
  const uint32_t page = in_menu ? TopPage(base) : 0;
  uint32_t item = page ? U32(base, page + 0x28) : 0;
  if (!GuestPointer(item)) {
    SetPointerOnRow(PointerRow::kUnknown);
    return;
  }
  const float x = px * 1280.0f, y = py * 720.0f;
  if (set_focus) {
    const uint32_t at = ItemAt(base, page, button_vt, x, y);
    if (at && at != item && moved) {
      if (REXCVAR_GET(graw_log_menu_mouse)) REXLOG_INFO("[graw] menu mouse: item {:08X} -> {:08X}", item, at);
      PPCContext saved = ctx;
      ctx.r3.u64 = page;
      ctx.r4.u64 = at;
      set_focus(ctx, base);
      ctx = saved;
      item = at;
    }
    if (GuestPointer(U32(base, item + 8)) && U32(base, U32(base, item + 8)) == button_vt) {
      SetPointerOnRow(at == item ? PointerRow::kOnRow : PointerRow::kBesideRows);
      return;
    }
  }
  const uint32_t list = ItemList(base, item);
  if (!list) {
    SetPointerOnRow(PointerRow::kUnknown);
    return;
  }
  const int rows = int(U32(base, list + 0x78) - U32(base, list + 0x74)) / 0x38;
  const int room = base[list + 0x10], gap = int8_t(base[list + 0x12]), shown = base[list + 0xA8];
  const int first = S16(base, list + 0xAA), chosen = S16(base, list + 0xAC);
  const Rect r = ListRect(base, item, list);
  const int x0 = r.x0, x1 = r.x1, y0 = r.y0, y1 = r.y1;
  const bool across = (base[list + 0xB8] & 2) != 0;
  static uint32_t logged = 0;
  static int logged_rows = -1;
  if (REXCVAR_GET(graw_log_menu_mouse) && (logged != list || logged_rows != rows)) {
    logged = list;
    logged_rows = rows;
    REXLOG_INFO("[graw] menu list {:08X}: {} rows, room {}, gap {}, shown {} from {}, chosen {}, x {}..{} y {}..{}{}",
                list, rows, room, gap, shown, first, chosen, x0, x1, y0, y1, across ? ", side by side" : "");
  }
  const int length = across ? x1 - x0 : y1 - y0;
  if (rows <= 0 || room <= 0 || length <= 0 || x1 <= x0 || y1 <= y0) {
    SetPointerOnRow(PointerRow::kUnknown);
    return;
  }
  const float step = float(length + gap) / float(room);
  const float along = across ? x - x0 : y - y0;
  const int at = int(along / step);
  const bool inside = x >= x0 && x < x1 && y >= y0 && y < y1 && at < shown && first + at < rows;
  SetPointerOnRow(inside ? PointerRow::kOnRow : PointerRow::kBesideRows);
  if (!inside || !moved || first + at == chosen) return;
  if (REXCVAR_GET(graw_log_menu_mouse)) REXLOG_INFO("[graw] menu mouse: row {} -> {}", chosen, first + at);
  PPCContext saved = ctx;
  ctx.r3.u64 = list;
  ctx.r4.s64 = first + at;
  ctx.r5.u64 = 0;
  ctx.r6.u64 = 0;
  choose_row(ctx, base);
  // As the list's own input handler does after a step: the item's "changed" (its vtable + 12), which the page
  // answers by showing the row's help text.
  const uint32_t changed = GuestPointer(item) ? U32(base, U32(base, item) + 12) : 0;
  if (changed >= 0x82000000 && changed < 0x83000000) {
    ctx.r3.u64 = item;
    ctx.ctr.u64 = changed;
    if (PPCFunc* fn = rex::runtime::ResolveIndirectFunction(changed)) fn(ctx, base);
  }
  ctx = saved;
}

}  // namespace graw::rs

// The three hooks, at one program's addresses: choose row, push page, read the pads; then "set focus" (or nullptr) and
// the button widget's vtable.
#define GRAW_RS_MENU_HOOKS(CHOOSE_ROW, PUSH_PAGE, READ_PADS, SET_FOCUS, BUTTON_VT)  \
  REX_HOOK_RAW(CHOOSE_ROW) {                                                        \
    graw::rs::g_list_vt.store(graw::rs::U32(base, ctx.r3.u32), std::memory_order_relaxed); \
    __imp__##CHOOSE_ROW(ctx, base);                                                 \
  }                                                                                 \
  REX_HOOK_RAW(PUSH_PAGE) {                                                         \
    graw::rs::g_stack.store(ctx.r3.u32, std::memory_order_relaxed);                 \
    __imp__##PUSH_PAGE(ctx, base);                                                  \
  }                                                                                 \
  REX_HOOK_RAW(READ_PADS) {                                                         \
    graw::rs::PointAtRows(ctx, base, &__imp__##CHOOSE_ROW, SET_FOCUS, BUTTON_VT);    \
    __imp__##READ_PADS(ctx, base);                                                  \
  }
