// graw_campaign.exe (Yeti_Final_Xenon.exe): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

#include "campaign/generated/default/grawsp_init.h"
#include "graw_shader_prep.h"

REXCVAR_DEFINE_BOOL(graw_log_save_flow, false, "GRAW/Debug",
                    "Campaign: log the save-name keyboard native and what it returns to the script");

namespace {
std::string GuestWide(uint8_t* base, uint32_t addr, size_t max = 64) {
  if (!addr) return "(null)";
  std::string s;
  for (size_t i = 0; i < max; ++i) {
    uint16_t c = REX_LOAD_U16(addr + uint32_t(i * 2));
    if (!c) break;
    s.push_back(c < 0x80 ? char(c) : '?');
  }
  return s;
}

// graw_dump_physical <hex physical address>,<hex length>: writes guest physical memory to
// dump_<address>.bin in the working folder (test only; input script: set graw_dump_physical 1E463000,4000).
// To compare texture data in memory with the disc.
void DumpPhysical(std::string_view args) {
  const size_t comma = args.find(',');
  auto* runtime = rex::Runtime::instance();
  if (comma == std::string_view::npos || !runtime || !runtime->memory()) {
    REXLOG_INFO("graw_dump_physical: usage: <hex address>,<hex length>");
    return;
  }
  const uint32_t address = uint32_t(std::stoul(std::string(args.substr(0, comma)), nullptr, 16));
  const uint32_t length = uint32_t(std::stoul(std::string(args.substr(comma + 1)), nullptr, 16));
  const uint8_t* p = runtime->memory()->TranslatePhysical(address);
  char path[64];
  std::snprintf(path, sizeof(path), "dump_%08X.bin", address);
  FILE* f = std::fopen(path, "wb");
  if (!f) {
    REXLOG_INFO("graw_dump_physical: cannot write {}", path);
    return;
  }
  std::fwrite(p, 1, length, f);
  std::fclose(f);
  REXLOG_INFO("graw_dump_physical: {:08X}+{:X} -> {}", address, length, path);
}
}  // namespace

REXCVAR_DEFINE_COMMAND_ARGS(graw_dump_physical, DumpPhysical, "GRAW/Debug",
                            "Write guest physical memory to dump_<address>.bin: <hex address>,<hex length>");

// sub_8210F950: script native "keyboard" (from the native table at 0x8209D898). Args as passed on to
// XShowKeyboardUI: r3 user, r4 default text, r5 title, r6 description, r7 flags, r8 length. Returns
// the (wide) result buffer to the script VM. Boot log 11: New game ends after it. Logging only.
REX_HOOK_RAW(sub_8210F950) {
  const uint32_t lr = uint32_t(ctx.lr), user = ctx.r3.u32, def = ctx.r4.u32, title = ctx.r5.u32,
                 desc = ctx.r6.u32, flags = ctx.r7.u32, len = ctx.r8.u32;
  __imp__sub_8210F950(ctx, base);
  if (REXCVAR_GET(graw_log_save_flow)) {
    REXLOG_INFO("[graw] keyboard native from {:08X}: user {} flags {:X} len {} default '{}' title '{}' "
                "desc '{}' -> {:08X} '{}'",
                lr, user, flags, len, GuestWide(base, def), GuestWide(base, title), GuestWide(base, desc),
                ctx.r3.u32, GuestWide(base, ctx.r3.u32));
  }
}

// sub_8240A208: the XDK's shader constant table reader (the same code as the front end's sub_82227178),
// r3 = a shader container. The campaign compiles a few shaders from HLSL while running (the HUD sprite
// shader among them, NOTES boot 28); every container goes to the shader prep (each distinct one once).
REX_HOOK_RAW(sub_8240A208) {
  const uint32_t container = ctx.r3.u32;
  __imp__sub_8240A208(ctx, base);
  graw::GiveCompiledShader(base, container);
}


REXCVAR_DEFINE_BOOL(graw_log_texts, false, "GRAW/Debug",
                    "Campaign: log every language-file text the game asks for (key, text, callers)");

// sub_821037B0(key): a text of the language file as a new big-endian UTF-16 copy (the same code as GRAW 2's
// sub_822F3F40); reached through a pointer. Research log for the pause menu's rows.
REX_HOOK_RAW(sub_821037B0) {
  const uint32_t key = ctx.r3.u32, lr = uint32_t(ctx.lr), sp = ctx.r1.u32;
  __imp__sub_821037B0(ctx, base);
  if (REXCVAR_GET(graw_log_texts)) {
    std::string key_text;
    if (key >= 0x40000000u && key < 0xA0000000u) {
      for (uint32_t i = 0; i < 48; ++i) {
        const uint8_t c = REX_LOAD_U8(key + i);
        if (!c) break;
        key_text.push_back(c >= 32 && c < 127 ? char(c) : '.');
      }
    }
    REXLOG_INFO("[graw] text {:08X} '{}' -> '{}' lr {:08X} up {:08X}", key, key_text,
                GuestWide(base, ctx.r3.u32, 48), lr, REX_LOAD_U32(REX_LOAD_U32(sp) - 8));
  }
}
