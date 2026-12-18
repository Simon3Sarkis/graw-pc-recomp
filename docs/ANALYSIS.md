# GRAW (Xbox 360): analysis of the disc

Written 2026-12-17 from the owner's disc image. Everything here comes from the files (headers, strings,
codegen); nothing has been confirmed by running the game yet unless it says so.

## The disc

| | |
|---|---|
| Image | `F:\Xbox 360 Recomps\Tom Clancy's Ghost Recon - Advanced Warfighter.iso`, 7,834,892,288 bytes, SHA-1 7b5cd0d7f6a0da0df8702890db65b440c17d6a3d |
| Extracted | `game/` (1,038 files, 4.76 GiB), XDVDFS game partition at 0xFD90000, `tools/extract_iso.py` |
| Title ID / media ID | 555307D5 / 617C5216 (Ubisoft "US" prefix), disc 1 of 1 |
| Version | 0.0.0.1 (base 0.0.0.1). No title update on the disc. `$SystemUpdate/su20076000_00000000` is a console system update, not a title update. |
| Region | FFFFFFFF (region-free), DVD media |
| XDK | Nov 2005 (`d:\xenon\nov05\...` asserts; xam / xboxkrnl import version 2.0.2417.0, minimum 2.0.1861.0) |
| Title update | **Unknown whether one was released.** None is on the disc. If the owner has one (a `default.xexp` or TU package), it would decide the 1:1 target. Not needed to start. |

Full list with hashes: [config/supported-discs.json](../config/supported-discs.json).

## Two programs, two engines

The game is two programs that hand over to each other as a title relaunch (`XamLoaderLaunchTitle`),
exactly as GRAW 2 (see `_shared/GRAW-ENGINE.md`):

| File | Size, image, entry | What it is |
|---|---|---|
| `default.xex` (PE `default.pe`) | 8.8 MB, 82000000 + 0x9C0000, entry 82200FE0 | **Front end, multiplayer, co-op.** Red Storm's engine: `CLIENT.Ph.RedStorm_GhostRecon3-Xenon`, Havok (`HavokMemory`, `HavokCharacterMemory`), `MultiplayerLobbyMgr.cpp`, game modes (`multiplayergamemode.gmf`, `MOD_COOP_CAMPAIGN`), runtime HLSL (`data/*.hlsl`, `data/ShaderFragmentsModel3`), `game:\shader_cache\`. What the console starts. |
| `Yeti_Final_Xenon.exe` (PE `Yeti_Final_Xenon.pe`) | 6.9 MB, 82000000 + 0x950000, entry 82402660 | **Single-player campaign.** Ubisoft Paris' YETI engine (`\Gr3\yti_sources\main\...`), Novodex 2.3b physics, `Yeti.big`. Returns to the front end with `DEFAULT.XEX` and `-returnfromgame`. |
| `GR3Xenon_Release.exe` (PE `GR3Xenon_Release.pe`, pdb `c:\Develop\cortez\contentconverted\`) | 8.8 MB, same layout, entry 821EB308 | **The multiplayer program**: a different build of the Red Storm code (data differs throughout; the 0xF8 figure was the .text size difference, not a byte diff). default.xex launches it from `sub_82170EE0` (0x82170FD4) for multiplayer, with launch data `-instantaction` or `-acceptedinvite` (game invites); the campaign by `Yeti_Final_Xenon.exe` (0x821711F8). Needs its own recompilation for multiplayer. |

Both recompiled programs share the image base 0x82000000, so each is its own host exe:
`graw.exe` (default.xex) and `graw_campaign.exe` (Yeti_Final_Xenon.exe). When the game asks for the other
program, the host (`src/graw_app.h`) starts the other exe with the same folders and the launch data
(`XamLoaderSetLaunchData`) in a file, then ends, as the console reboots into the other XEX. The SDK needed
no change for this: it already stores the launch path and data and ends the title.

## Sections

| Section | default.xex | Yeti_Final_Xenon.exe |
|---|---|---|
| .rdata | 82000400-82096284 | 82000400-8209BD8C |
| .pdata | 82096400-820BFA20 (21,348 entries) | 8209BE00-820B1738 (11,047 entries) |
| BINKBSS | 820BFC00-820C4508 | 820B1800-820B6108 |
| .text (code) | 820D0000-827BBAE4 (7.0 MB) | 820C0000-825B6614 (5.0 MB) |
| **BINK (code)** | 827BBC00-827CC05C | 825B6800-825C6ECC |
| .data | 827D0000-8295C24C | 825D0000-828F9228 |
| .tls | 8295C400-8295C425 | - |
| BINKDATA | 8295C600-82960308 | 828F9400-828FD10C |
| .idata | 82970000 | 82900000 |
| .XBLD, .reloc | 82980000, 82980200 | 82910000, 82910200 |

Bink's decoder is its own executable section in both. The codegen's code range covers it (REX_CODE_BASE 820D0000,
size 0x6FC05C in the front end); the pointer scanners (`tools/img.py`) take every executable section.

## Imports (checked against the SDK `graw` branch)

| | default.xex | Yeti_Final_Xenon.exe |
|---|---|---|
| Imported functions | 187 | 161 |
| Implemented | 178 | 159 |
| Stubs | 9: `NetDll_XNetCreateKey`, `XNetQosLookup`, `XNetRegisterKey`, `XNetUnregisterKey`, `XamShowGamerCardUIForXUID`, `XamShowPlayerReviewUI`, `XamUserCreateStatsEnumerator`, `XamVoiceSubmitPacket` (Xbox Live), `VdInitializeEDRAM` | 2: `VdInitializeEDRAM`, `XamShowAchievementsUI` |
| Missing | none (`DbgPrint`, `_vsnprintf`, `sprintf`, `vswprintf` are raw hooks in the SDK) | none |

The stubs are Xbox Live (servers gone; the menus must fail the way a console without Live does) and
`VdInitializeEDRAM` (the GPU emulation owns EDRAM).

Both use SEH (`__C_specific_handler`, `RtlUnwind`: `generate_exception_handlers = true`), `ExTerminateThread`,
`ExRegisterTitleTerminateNotification`, and the `XamLoader*` launch calls.

## Code generation (rexglue codegen, SDK graw = fifastreet3 b529aec1)

| | default.xex | Yeti_Final_Xenon.exe |
|---|---|---|
| Functions | 25,038 | 13,363 |
| First pass | 4 unresolved tail-branch targets | 4 (+1 after the pointer scan) |
| Fixed by | `config/graw_functions.toml` | `config/grawsp_functions.toml` |
| Pointer-only functions added | 186 (`config/graw_scanned.toml`) | 65 (`config/grawsp_scanned.toml`) |
| Now | **0 unresolved, 0 unsealed**; links | **0 unresolved, 0 unsealed**; links |

- The unresolved targets were all leaf functions without .pdata reached by `b` from this-adjust thunks
  (`addi r3,r3,-N ; b`), getters and vtable forwarders.
- setjmp / longjmp: the same CRT routines as FIFA Street 3 and PGR4 (setjmp: hook check, then
  `stfd f14..f31, 0(r3)`, no .pdata, 0xCC bytes; longjmp: .pdata, 0x114 bytes, `lfd f14..` from r7).
  Front end 82775E60 / 82775D40, campaign 825AFBE0 / 825AFAC0.
- Another f14-f31 restore without .pdata (front end 821FB4AC, campaign 82401EBC, `lfd f14,0x198(r4)`) is a
  CONTEXT restore (CONTEXT.Fpr14 is at 0x198): the CRT's exception-continuation path. Registered by codegen.
- The lis/addi pointer scanner also found **byte-offset switch-table bases** (`lis/addi r12` then
  `add r12,r12,r0` / `mtctr`); taking one as a function split a real function (0x82250238).
  `tools/pick_missed.py` now rejects them.
- Byte-offset jump tables with no bounds check in the function itself (FIFA Street 3's trap) have not been
  audited yet; a wrong one shows as a crash or wrong branch at run time.

## Data

| What | Where | Notes |
|---|---|---|
| Campaign archive | `Yeti.big` (1.29 GB) | YETI big file, header `PC-GR3PARIS-SOUM3` / `YETI_SOUM2` |
| Campaign shaders | `NewYetiShadersX360.sdf` (4.5 MB, magic `SDFX` v2), `.sat` (92 KB, `SATX` v3, index), `NewShaderlist.txt` (143 KB, feature keys) | Compiled Xenos shaders stored offline: **the campaign's shaders can be enumerated from the files** (Stage B shader prep). GRAW 2 has the same files at version 4. |
| Front-end shaders | `data/*.hlsl` (25), `data/ShaderFragmentsModel3` | HLSL compiled at run time by the XEX's own D3DX; the results are cached under `game:\shader_cache\` on the console. Shader prep there means compiling them the way the game does (or recording). |
| Maps | `data/*_map.glb` (+ `*_asynch.glb` streaming packs), 80 `.glb` | Red Storm map packs (multiplayer / co-op maps; the campaign's are in Yeti.big) |
| Textures | `data/*.xpr` (42) | Xbox packed resources |
| Audio | `Sound_Bin/*.SS4` / `*.SB4` (118 files, 1.3 GB, campaign), `data/*.xwb/.xsb/.xgs` (XACT, front end) | XMA through the SDK's decoder |
| Movies | `video/*.BIK` (223, 410 MB, campaign), `data/*.bik` (9: UbiLogo, ESRB, CortezIntro US/Euro, attract 16:9 and 4:3, menu backgrounds) | Bink, decoded by the game's own code (BINK section) |
| Text | `Language/*.str` (5 languages), `data/strings_*_x.txt` | |
| Mission scripts | `data/*.mis` (26), `.xml` definitions | |

## Saves

Not looked at yet. The front end handles the profile and both programs write saves through XAM content
(`XamContentCreate`); expected to land in the run's user-data folder.

## Open questions

1. ~~Is `GR3Xenon_Release.exe` ever launched?~~ Yes: multiplayer (static, 0x82170EE0). Which menu entries lead there: run-time log.
2. A title update for this game: did one exist, and does the owner have it?
3. How the launch data looks (what default.xex tells the campaign: mission, difficulty, profile).
4. How heavy the campaign is: 2006, YETI, HDR and shadow maps. Steam Deck 60 to be measured early.
