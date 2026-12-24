# GRAW (Xbox 360) PC port (ReXGlue recompilation): notes

Plan and rules: [PLAN.md](PLAN.md). Disc analysis: [docs/ANALYSIS.md](docs/ANALYSIS.md). Stage A (1:1) in progress.

## The disc

| | |
|---|---|
| Image | `..\Tom Clancy's Ghost Recon - Advanced Warfighter.iso` (7.83 GB), extracted to `game/` (1,038 files, 4.76 GiB) |
| Title ID / media ID | 555307D5 / 617C5216, version 0.0.0.1, region-free, no title update on the disc |
| Programs | `default.xex` -> `graw.exe` (front end, Red Storm); `Yeti_Final_Xenon.exe` -> `graw_campaign.exe` (campaign, YETI) |
| SHA-1 | ISO 7b5cd0d7..., default.xex 09619b69..., Yeti_Final_Xenon.exe 52434287... (all in `config/supported-discs.json`) |

Decrypted images: `rexgluerd dump-xex game\<xex> work\xexdump\<name>` -> `work/xexdump/<name>/<name>_82000000_<size>.bin`.
`python tools/xexinfo.py game/<xex> <bin>` prints IDs, imports and sections.

## SDK changes (local branch `graw` in third_party/rexglue-sdk, on fifastreet3 b529aec1; not pushed)

1. `e6f26fc4` codegen: jump tables at a 64 KB boundary (address low half 0) were read 4 bytes early (the
   "low half missing" test was "low 16 bits are zero"). Broke the D3DX HLSL compiler's parser (boot entry 3).
2. `8a466947` cherry-pick of forza3 `a3221785`: Vulkan texture exp_adjust from fetch constant word 3 (Knights
   Contract found every fifastreet3-based branch needs it).
3. `873e838e` ppc context: thread contexts start with masked FP control values
   (`FPSCRRegister::InitHostValues`, called by `ThreadState`). Host threads running guest callbacks (audio,
   GPU interrupts) had fpu_csr = vmx_csr = 0, so MXCSR got 0 = all FP exceptions unmasked (boot entry 4).
4. `c07c03bd` `guest_swap_limit_hz` (default 0 = off): holds the guest thread in VdSwap to at most N swaps a
   second, like Xenia's `framerate_limit` (boot entry 6). Set to 60 in `config/graw.runtime.toml`.
5. `821cbb32` cherry-pick of forza3 `80c45906`: Vulkan shaders sample signed/unsigned texture views without a
   branch (NVIDIA compiler workaround), gl_SampleMask initialised. Fixed the campaign's shadows (boot entry 12).
6. `324d6bd2` xam: headless keyboard copied the default text with a byte swap (the source is guest memory,
   already big-endian), so the game got a garbled name. Fixed New game (boot entry 14). The host dialog path
   was right.
7. `e9a18261` `trace_imports` (default off): logs every hooked import call (caller, r3-r6, result, the string
   given to RtlInitAnsiString), skipping the very frequent ones. Touches `rex/hook.h`, so it rebuilds all
   recompiled code once.
8. `f48ea0d3` xam: the keyboard dialog takes the pad (key grid: D-pad/stick move, A type, X backspace, Y space,
   LS shift, START done, B cancel; PC keyboard and mouse still work). `GetUiGamepadState` merges the input
   script's pad, so scripts can answer SDK dialogs (boot entry 17).
9. `140a68aa` `debug_file_read_mb_per_s` / `debug_file_read_latency_ms` (test only, off): slow NtReadFile to
   DVD speed (boot entry 18).
10. `4b7bd063` cherry-pick of topspin3 `bdc89a52`: time zone from the PC (save dates showed UTC).
11. `c2892008` cherry-pick of topspin3 `94d2b1cb`: `debug_audio_dump_raw` (game's audio frames to a file;
    `tools/raw2wav.py` from Top Spin 3 makes WAVs) and quieter failed-draw logging.

## Codegen

| | front end (`graw_manifest.toml`) | campaign (`campaign/grawsp_manifest.toml`) | multiplayer (`mp/grawmp_manifest.toml`) |
|---|---|---|---|
| Host exe | graw.exe | graw_campaign.exe | graw_mp.exe |
| Functions | 25,038 | 13,363 | 25,039 |
| Hand fixes | `config/graw_functions.toml`: 4 tail-branch leaves, setjmp/longjmp | `config/grawsp_functions.toml`: 5 leaves, setjmp/longjmp, 1 pinned switch | `config/grawmp_functions.toml`: the same 4 leaves as the front end, setjmp 0x826CB9C0 / longjmp 0x826CB8A0 |
| Pointer scan | `config/graw_scanned.toml` (186) | `config/grawsp_scanned.toml` (65) | `config/grawmp_scanned.toml` (186) |
| Switch check | 466 switches, 0 wrong | 388, 0 wrong | 466, 0 wrong |

After every codegen: `python tools/check_switches.py <bin> generated/default` (and `campaign/generated/default`):
recomputes every emitted switch from the guest instructions and compares it with the table in the image.

Missed-function scan: `tools/scan_data_ptrs.py` + `tools/scan_code_ptrs.py` + `tools/pick_missed.py` (from FIFA
Street 3, now reading the section layout from the image via `tools/img.py`, both code sections .text and BINK).
New rule in pick_missed: a lis/addi pointer followed by `add` is a byte-offset switch-table base, not a function.

## Boot log

1. **2026-12-17, first run of graw.exe**: 4 s, `Unregistered call to 0x00000000 (lr=0x8238415C)`: the front end
   compiles embedded HLSL at start (blit shaders at 0x8203AE30) with the XDK's D3DXCompileShader (0x822272F0)
   and calls `GetBufferPointer` on the result without checking it.
2. Hook `sub_822272F0` (logging only, `src/graw_hooks.cpp`): `hr 80004005`, error buffer
   `internal error: production failed!` - for a 1,001-byte valid vs_3_0 blit shader.
3. **Codegen bug.** Followed the message through the compiler's error functions (hooks on 0x8222D3A0,
   0x8229EE38, the "production failed" checks 0x82228240 / 0x8222EF80 / 0x82254848 / 0x8229EEC0): reported from
   0x822AC318, a parser action whose allocation succeeded. The parser switch at 0x822AC2B8 (300 cases, halfword
   table at 0x82030000) was **shifted by two entries** in the generated code (262/300 cases wrong): the
   analyzer combined an unrelated `addi -4` into the table address because its low half was 0. SDK fix 1.
   `tools/check_switches.py` written to check every switch (front end 466, campaign 388: 0 wrong after the
   fix; it also caught a 26-entry table in the campaign cut to 1 case, now pinned).
4. After fix 1 the shaders compile. Then a host crash 4 s in, no log line: Windows event log
   `0xC000008F STATUS_FLOAT_INEXACT_RESULT` in sub_8258FF48 (`vcvtsd2ss`, SSE) 0.6 s after the audio device
   opened. Cause: SDK fix 3 (host threads executing guest callbacks started with MXCSR = 0). GRAW 2's exe dies
   with the same code (Windows event log, 19:38-19:39).
5. **2026-12-17 19:51: boots to the title screen.** Ubisoft logo movie (Bink) plays, then the title
   ("Tom Clancy's Ghost Recon Advanced Warfighter", "Press START"), 60 s with no crash
   (`work/snaps/boot11_sheet.png`, presented frames every 5 s). Two things to follow:
   - `[frame stats]` reports **~2,600 guest swaps a second** at the title: the game is not held to vblank.
     Not 1:1 (the console presents at 60 or 30); to find how its Present waits.
   - The front end opens shader include files by bare name (`HDRToneMap.h`, `EffectsCommonConstants.h`, ...;
     118 failed opens), no device and no root directory. The files are in `game/data/`. To find what the
     console does with such a path before changing anything.
6. **Pacing: the front end presents "immediately".** D3DPRESENT_PARAMETERS are built at 0x82383E68;
   PresentationInterval (+0x34) = `__VSYNC__` byte 0x8284D2B8 ? ONE : IMMEDIATE (0x80000000). That byte is a
   bool console variable registered at 0x827924B8 (name `__VSYNC__`, zero in the image), set only by the dev
   console command `vsync` (handler 0x823845A8, which also resets the device). No data file mentions vsync.
   So the stock game never waits for vblank: on the console it is held only by its own GPU/CPU time and can
   tear. Xenia caps it at 60 (`framerate_limit` 0 + vsync = 60). The SDK had no guest-side cap: added
   `guest_swap_limit_hz` (SDK change 4), 60 here. A cap at the TV rate is the closest measurable stand-in for
   "as on the console": no more than 60 distinct frames can be shown. To check against console footage
   (tearing, drops below 60 in heavy scenes) when we have any.
7. The bare-name include opens (entry 5) are existence checks: no NtCreateFile failure is logged for them, and
   no D3DXCompileShader call fails (the hook logs every failure). The game then reads the copy in `data\`.
   Same VFS rule as Xenia (relative path, no device). Left alone.

8. **2026-12-17 20:29, run menu1 (`tests/input/to_menu.txt`): main menu, campaign launch, hand-over.**
   With `guest_swap_limit_hz = 60` the front end holds **60.0 fps** (avg 16.67 ms, worst 17-26 ms; was ~2,600).
   START at the title -> MAIN MENU (Campaign / Multiplayer / Instant Action, Xbox LIVE logo, "Launch the
   single-player campaign.") -> A -> the front end's loading screen (tip text, Humvee) -> the title asks to launch
   `\Device\Harddisk0\Partition1\Yeti_Final_Xenon.exe` (flags 0, no launch data) -> host started
   `graw_campaign.exe`. (`work/snaps/menu1_snaps.png`.) Run while 3-4 other games ran (waited 50 min for the
   machine to clear; no perf.lock was held).
9. Campaign, 3 s after start: `Unregistered call to 0x820FC6D0 (lr=0x820D96A0)`, from the script VM's native-call
   dispatcher. 0x820FC6D0 is a leaf (`lis r11; ...; b`) with no .pdata, reached only through a table built by a
   huge registration function that loads `lis r20,0x8210` once and uses `addi r20,r20,-0x3930` hundreds of
   instructions later: the pointer scanner looks only ~12 instructions ahead. New `tools/scan_far_ptrs.py` tracks
   lis values per register through every .pdata function: campaign 21 functions (`config/grawsp_far.toml`),
   front end 2, multiplayer 2. Switch checks still 0 wrong.

10. **Campaign program runs (run camp1, hand-over from the front end).** After the far-pointer functions: 120 s,
    no error, 60.0 fps, its own Campaign menu (Play game greyed, New game, Load game, Tips, Missions, Statistics,
    Credits) with the animated soldier background. Starting `graw_campaign.exe` directly is the same (the front
    end passes no launch data, flags 0).
11. **New game does not start yet.** A on New game -> XamShowDeviceSelectorUI -> XamContentCreateEnumerator (0
    saves) -> XamShowKeyboardUI ("Save name selection", default "GRAW"). Without `--headless` the SDK shows a
    host dialog that only takes the mouse (the console's keyboard takes the pad: parity item). With
    `--headless=true` (default name accepted) the game goes straight back to the Campaign menu, no further
    XAM call, no log line. The keyboard is a script native (0x8210F950, from a data table at 0x8209D898); it
    waits for the overlapped result and reads dwExtendedError. To find what the script checks next.
12. **First mission reached (run mis1): Missions -> A -> mission.** Load hitch 365 ms once, then 60.0 fps
    (worst ~19 ms, one 34 ms every ~20 s). The first mission's street, HUD, objective text. On Vulkan the
    shadowed areas (road, right wall) were a dithered bright-green layer; on D3D12 (run mis_d3d) the shadows
    were right but the HUD border frame and minimap were garbage. Cherry-pick of forza3 80c45906 (SDK change
    5): Vulkan now correct (`work/snaps/mis_vk2/m074.png`). Still to compare with Xenia / console footage.
    One `XamUserWriteProfileSettings: Unimplemented data type 62` error (profile setting type 0x3E?).
13. **Console footage (YouTube), 2026-12-17.** ZetaMage, Xbox 360 capture 720p60 (lRjZvAeEV4Y): Ubisoft logo
    0:08, Ghost Recon logo movie 0:15-0:18, title card "Press START" 0:20 (same teal-framed card as ours, so
    the frame is the game's art), ESRB online notice 0:12, main menu 0:22 and Campaign menu 0:34 identical to
    ours. New game: "Retrieving data from storage device" box 0:43, console keyboard "Game name selection"
    default GRAW 0:51, "Difficulty selection" (Normal / Hard) 0:54, loading 1:15, Training 1:32 matches ours
    (street, objective text, HUD layout, dark road shadows, hazy sky). Frame rate: VG Tech's stats sheet for
    the Xbox 360 gives mean 27.96 fps (median 29, 17-38), 4,923 of 8,615 frames torn, no vsync; Xbox One X
    back-compat mean 53.8, max 60, no tearing. Digital Foundry: "a 30fps Xbox 360 game running at 60fps on
    Xbox One X". So the console is unlocked and slow, not capped at 30; our 60 cap without tearing matches
    One X back-compat, not the 360 itself.
14. **New game fixed (run new9).** `--trace_imports` showed the game's last calls after the name: one file
    open, one sign-in check, then back to the menu. A logging hook on the keyboard native
    (`--graw_log_save_flow`, `src/graw_campaign_hooks.cpp`) showed the name came back as 4 garbage chars:
    the SDK's headless copy swapped the bytes (SDK change 6). Now: New game -> name GRAW -> "Difficulty
    selection", the same screen as the console at 0:54 (`work/snaps/new9/s16.png`).
15. **New game plays through (runs newplay1, newauto1).** Normal -> Campaign menu with "Saving content. Please
    don't turn off your Xbox 360 Console." -> the mission loads by itself, as on the console (1:09-1:13). Save
    `GRAW/GRAW.sav` (17 KB) + thumbnail written in the run's own user-data folder. Training at 60.0 fps, worst
    frame ~19 ms. Difference: the console shows a loading picture with a tip (1:13, ~19 s); ours fades to
    black with the spinning skull and is in the mission ~5 s later. Loading is faster here; whether the
    picture is skipped because of that or not drawn is still to find.
16. **ESRB notice is there (run boot12, 1-second captures).** Front end opens UbiLogo.bik, ESRB.bik,
    CortezIntro_US.bik (0x82172CDC: XGetLanguage 3-6 = German/French/Spanish/Italian picks CortezIntro_Euro and
    no ESRB). Order on screen matches the console: Ubisoft, ESRB notice (~14 s), Ghost Recon logo, title.
    The 5-second captures had missed it.
17. **Save-name keyboard by pad (run kbpad1, no --headless).** Script: X x4 (erase GRAW), LS, A, LS, RIGHT, A,
    RIGHT x6, A, START -> the game got 'Ab1' and went on to Difficulty selection (SDK change 8).
18. **Loading picture: shown only on long loads (runs loadsnap1, slowload1).** Snaps every 100 ms: our mission
    load is ~1.5 s (menu fade, black + skull icon, HUD), no picture. With reads held to 12 MB/s + 20 ms
    (SDK change 9) the load takes ~10 s and the loading picture shows, the same layout as the console (art,
    "Loading", tip). So the game skips it when loading is quick: faster than the DVD, not a bug.
19. **Campaign -> front end (runs back1-3).** Campaign menu B -> "Are you sure you want to leave campaign mode?"
    (No preselected) -> UP, A -> the campaign launches `DEFAULT.XEX` with 16 bytes of launch data, graw.exe
    starts and goes straight to MAIN MENU (no logos). Hand-over test scripts: the next program's script
    comes from `--graw_launched_input_script` (quote the path, it has spaces).
20. **Load game (run load1, -Save of newplay1).** Campaign menu -> Load game lists "GRAW" with its picture,
    date and briefing -> A -> Play game -> Training. The save date showed UTC (2:29 AM for 21:29): fixed by
    SDK change 10 (not yet re-checked on screen).
21. **Multiplayer program runs (runs mp1-mp6).** Front end -> Multiplayer -> hand-over to graw_mp.exe
    (loading picture, it's a long load) -> MULTIPLAYER menu: Xbox Live greyed, System Link, Local Play,
    Credits. System Link -> "Network Connection Unplugged" (as a console without a cable). Local Play ->
    Identity Setup -> A join, A ready -> Pregame Lobby (co-op Campaign, Old Town, 30 min) -> START ->
    countdown, loading picture with map -> equipment setup -> the match, 60 fps. First run (cold shader
    cache): the world stayed black ~50 s behind the HUD while shaders were built; second run: world at once.
    That is Stage B's "every shader prepared before play". `tests/input/fe_to_mp.txt` waits for the main
    menu by pixel (`pressuntil`), since the title's arrival time varies by a few seconds.
22. **Audio (run audio1).** `--debug_audio_dump_raw`: 44.8 s of 6-channel sound in a 53 s run, peak 0.32, all
    channels but LFE carry signal; menu music, 1.4 s silence during the mission load, mission sound; no
    dropouts; its timing matches the script's clock (real speed). Not listened to by a person yet.
    `XamUserWriteProfileSettings: Unimplemented data type 62` is the same in Xenia; the setting is dropped and
    the call reports success.
23. **Black world on a cold shader cache = async placeholder draws (runs mp8-mp10).** Same Local Play match, brightness
    of the top of the frame every 3 s: cold cache + async shaders (SDK default): black from 27 s to 81 s; warm
    cache: world at 27 s; cold cache + `async_shader_compilation=false`: world at 27 s. The pipeline builds
    themselves finish within seconds, so a frame drawn with placeholder pipelines leaves something the game
    keeps (a render target it reuses) black for ~a minute. Hitches the same both ways (frames >33 ms: 5 async,
    4 sync; worst 243 vs 319 ms). Now `async_shader_compilation = false` in `config/graw.runtime.toml`.
24. **10-minute soak in Training (run soak2: New game, then walking / turning every 30 s).** No crash, no error but
    the two profile-setting types (62, 130; harmless). Mean 59.4 fps; frames over 33 ms: 56 in 10 min, all
    first-use pipeline builds (130-420 ms) except one 1.6 s stall when an Xbox controller was connected
    (SDL `OnControllerDeviceAdded` on the game's input thread; someone else's session: the guest's
    XInputGetState drains SDL events in `SDLInputDriver::DrainAndLock` and opens the new pad itself with
    `SDL_OpenGamepad`; not fixed, it can't be measured here without plugging in a real pad). Shader builds are Stage
    B work (every shader prepared before play). Run with async shaders (before entry 23).
25. **Instant Action (run ia1).** Main menu -> Instant Action ("Launch a game with 1 to 4 players on your local
    Xbox 360 Console") -> the front end launches gr3xenon_release.exe with 15 bytes of launch data -> the
    multiplayer program opens straight at Identity Setup -> Pregame Lobby (same as Local Play, entry 21).
    Save dates now in local time (run load2: "12/17/2026 / 9:29 PM").
26. **HUD frame turns into cyan 4x4-block noise at the screen edges in some runs (fixed on Vulkan, 26c).** Console (ZetaMage
    1:40-1:54) shows only the thin frame. Vulkan: garbled in train1-3, mis_vk3, draws3, clr4, dmp4; clean in
    ~20 other runs (a clean streak of 12 when no other game ran). Once garbled, garbled all run. D3D12: always
    garbled. Ruled out: `gpu_3d_to_2d_texture` (train4 looked fixed, train5 clean without it: luck),
    `async_shader_compilation`, shader cache, the XamEnumerate rebuild, stale GPU cache (`debug_clear_gpu_caches`
    mid-run: stays), wrong data in memory (the frame textures' bytes are identical in a clean and a garbled run,
    `graw_dump_physical`), different draw state for PS 3E14D645 (same). Next guess: part of a texture (mip
    levels 1-4 of the frame's DXT5 128x64 / 64x64 textures?) is never uploaded, so it shows leftover VRAM,
    which depends on other programs. Next: log fetch dword_5 (mip address) and find the draw with
    `tests/input/train_skip.txt` in a garbled run. Uncommitted SDK test code: `[draw tex]` line and
    `debug_clear_gpu_caches` in src/graphics/vulkan/command_processor.cpp. run.ps1 has `-Cache` and `-Affinity`.
26b. **HUD garbage, narrowed (2026-12-18).** Garbled runs come far more often while other games run (11 clean
    in a row with none; 1 in 3 with GRAW 2 running). In garbled run skp11, skipping pixel shader
    3445071A7FACCDE5 (the HUD sprite shader, quad lists from a 1024x1024 DXT3 atlas and ten smaller DXT3
    textures) removes the garbage; skipping every post-process shader does not. Clean dmp11 vs garbled dmp16:
    the same 21 sprite draws per frame with the same constants and the same textures, and every one of those
    textures is byte-identical in guest memory. A texture cache clear doesn't help. Left: the GPU's own copy
    of guest memory. The SDK keeps pages the GPU wrote (resolves) valid across a cache clear; if a HUD texture
    lands in memory a resolve wrote earlier and the CPU's write is missed, the GPU keeps the old bytes. Test:
    `debug_invalidate_gpu_memory` (SDK, test only) in a garbled run (tests/input/train_inval.txt).
    Controller freeze (entry 24): the game thread (XInputGetState) was blocked 49.4-51.0 s and freed the
    moment SDL's "device added" was handled, so the time is in SDL_OpenGamepad. Needs a real pad plugged in
    to test a fix.
26c. **HUD garbage: the GPU's copy is stale, cause still open (2026-12-18).** Run inv2 (garbled):
    `debug_invalidate_gpu_memory` at 41 s (every page of the GPU's copy marked invalid) made the HUD clean
    (cyan score 85 -> 0) and like the console (thin frame, stance icon). So the GPU's copy of guest memory
    holds old bytes under the HUD textures. With `--debug_log_gpu_written_ranges=true` (SDK, test only): the
    menus resolve a 1280x720 picture every frame into one 0x398000-byte range (its address moves per run,
    1D622000-1DD63000); the game frees it about 20 s later when the mission loads, and 7 of the 11 HUD sprite
    textures then land inside it, always at the same offsets, in clean and garbled runs alike. No resolve or
    memexport writes there after the free, and the memexport "unknown destination" fallback never fires.
    Tried and wrong: "a late resolve lands after the CPU reused the memory" (switch
    `gpu_resolve_yields_to_newer_cpu_writes`, SDK): 16 alternating runs fx/fo1-16, garbled with it off in
    fo10/12/16 and on in fx15 (it caught one late resolve there and the run was still garbled).
    **Found (run pf4, `debug_page_flags` at 40 s, tests/input/train_pf.txt):** in the garbled run the game freed
    the menu picture's memory at 20,536 ms and the GPU thread executed one more menu resolve into it at
    20,538 ms; in clean pf3 the resolve came first (20,504) and the free after (20,509). The GPU thread runs
    behind, more so when the PC is busy. The HUD textures are loaded into that memory between the free and the
    late resolve, so the resolve overwrites them in the GPU's copy and marks the pages up to date. The first
    version of the switch only skipped marking the pages, but the resolve first loads its destination pages
    (RequestRange), so they were already marked up to date with the GPU's copy then overwritten. Fixed: pages
    the CPU changed after the resolve was submitted are marked out of date after the resolve, so they are
    loaded again from guest memory. **Verified (Vulkan):** runs fz1-16 with 1-4 other games running
    (GRAW 2, Knights Contract, Top Spin 3): all 16 clean; the switch caught a late resolve in fz1, fz4, fz5
    and fz16 (each of those would have been garbled). Before: 4 of 16 garbled (fx/fo runs), 1 in 3 with
    GRAW 2 running. SDK 7d416402, switch `gpu_resolve_yields_to_newer_cpu_writes` (on).
    **D3D12 is a different bug (open):** dz1-3 with the switch on and dzoff4 with it off are all garbled
    (cyan score 39-61; a thick cyan frame and the stance icon missing), every run, race or not. The port
    uses Vulkan.
27. **Shader prep, first count (2026-12-18, `tools/shader_scan.py game --cache work/cache`).** The campaign's
    `NewYetiShadersX360.sdf` holds 1,726 shader containers (1,702 distinct, 286 vertex) in the Nov 2005 XDK
    format: magic 0x102A0E0x, the microcode is the `psize` bytes right after the `vsize`-byte header (newer
    XDKs: 0x102A110x with an offset table; Forza 3's tool only knew that one). Of the 332 shaders our test runs
    cached (all modes so far): 167 are in the .sdf unchanged, 62 with a few rewritten words (vertex fetch, as
    in Forza 3), 103 nowhere in the files (37 vertex, 66 pixel). Those are most likely the Red Storm front end
    and multiplayer, which ship HLSL source (`data/*.h`, `data/ShaderFragmentsModel3/`) and compile it at run
    time with D3DX9 inside the program: they can't be read offline, only recorded from tours or compiled by the
    game's own code. To check which program each missing one comes from.
28. **Shader census per program, empty cache each (2026-12-18, runs sc_fe1, sc_mp2, sc_camp1; GRAW 2, Knights
    Contract and Top Spin 3 running).** Front end to the main menu and back: 7-8 shaders, none in the files.
    Multiplayer, front end -> Local Play -> co-op match (equipment screen): 93, none in the files. Campaign,
    Training to the street: 165, 101 unchanged in the .sdf (the rest: vertex shaders with rewritten fetch
    words, as in Forza 3 / Top Spin 3). So the front end and multiplayer draw only shaders they compile from
    HLSL while running; only the campaign uses the .sdf. Front end probe (`graw_probe_shader_magic`, run
    probe1): every compiled container passes through `sub_82227178` (r3 = container, 0x102A0E00 pixel /
    0x102A0E01 vertex) called from 0x825BEC00 right after compiling: 49 compiles by the main menu, 6 of them
    through D3DXCompileShader (0x822272F0), the rest Red Storm's fragment linker. The 312 other calls of
    `sub_82227178` (from 0x823C2E38, r5 = a name) look up constants in existing shaders. Plan (Top Spin 3's
    method, SDK cherry-picks 85c8b063 507b95c6 282083df 9fb54ccc): campaign shaders rebuilt from the player's
    .sdf before start; front end and multiplayer shaders handed to the SDK (PrepareGuestShader) as the game
    compiles them, with their pipelines recorded on tours and built before first draw.
29. **Shader prep, first version (2026-12-18).** `src/graw_shader_prep.cpp` in all three programs, after Top
    Spin 3's (SDK `PrepareGuestShader`, cherry-picked): at start the recipe's .sdf shaders the cache lacks are
    rebuilt from the player's own NewYetiShadersX360.sdf (hash-checked) and the recipe's pipelines added, so
    the SDK builds them at load; while running, a hook on the XDK's shader constant table reader (front end
    `sub_82227178`, multiplayer `sub_82210B18`, campaign `sub_8240A208`; r3 = container) hands each distinct
    container to `PrepareGuestShader`. Recipe: `tools/make_shader_prep.py game <cache>=<dump>...` from tours
    run with `--graw_shader_dump` (front end menus, multiplayer co-op match, Training): 242 shaders (155 from
    the .sdf, 87 compiled by the game), 299 pipelines. The recipe (`src/graw_shader_prep.inc`) stays out of
    git until the owner decides (hashes, .sdf offsets, render states, ~800 rewritten vertex fetch words); an
    empty one is the fallback. Switch `graw_prepare_shaders` (on).
    **Cold cache** (empty cache folder, `__GL_SHADER_DISK_CACHE=0`, `--log_first_use_pipelines`,
    `--log_hitch_ms=40`; GRAW 2, Knights Contract, Top Spin 3 running):

    | run | prep | pipelines built at first draw | when |
    |---|---|---|---|
    | camp_cold_off | off | 212 | throughout |
    | camp_cold_on | on | 18 | boot, menus, mission load (184 ms frame there); **0 while playing** |
    | mp_cold_off (+_1) | off | 12 + 102 | |
    | mp_cold_on (+_1) | on | 5 + 8 | front end: menu shaders compiled just before their draw (no long frame); multiplayer: 7 at match start (122 ms frame) + 1 at 50 s |

    What's left: (a) 9 shaders with no known source (7 campaign, the HUD sprite shaders among them, built at
    the mission load; 2 multiplayer): not in the .sdf, Yeti.big, the XEX images or the compile hook; their
    microcode sits in page-aligned D3D allocations. Their pipelines are left out of the recipe. (b) render
    states one tour didn't record (more tours: every map, mode, mission). Long frames while walking in
    Training (46-78 ms, "no commands") are the game's own CPU time, not shaders: to compare with the console.

54. **Cold-start shader builds in play: zero for front end, multiplayer and campaign (2026-12-20 16:05-16:42,
    DeepSeek session; empty store + empty driver cache, `tools/proof_cold.ps1`).** cold6/cold7 had 6 (front
    end), 19 (multiplayer) and 18 (campaign) libraries made while playing. Four separate causes were found and
    fixed:
    - **(1) Recipe-unknown compiled shaders were silently dropped.** `GiveCompiledShader` returned early when a
      compiled container was not in the recipe (`g_unknown`), so FE/MP shaders a tour never visited got no
      preparation. They now go raw to `PrepareGuestShader` (pixel shaders are unmodified; vertex shaders go
      through the SDK's fetch template).
    - **(2) The HDR/menu shaders compiled by `D3DXCompileShader` and used without a constant-table lookup never
      reached the constant-table hook.** The compiled container is in the returned ID3DXBuffer at +12; handed
      over now from the FE hook (sub_822272F0) and from the campaign's D3DX body sub_8240A0A0
      (`tools/match_funcs.py`: exact match of the FE thunk sub_822272F0 is the campaign thunk sub_8240A2F8,
      which calls sub_8240A0A0; the body hook covers both; it compiles 3 campaign shaders).
    - **(3) Shaders handed during loading were only processed at EndSubmission, after the first frame's draws.**
      Those draws had already loaded the shaders via `LoadShader`, so `ProcessPreparedShaders` skipped them
      (`shaders_.count(hash)`) and their libraries were built at the draw. SDK (`graw` 7b216e51):
      `FlushPreparedShaders()` at the start of IssueDraw, and ProcessPreparedShaders prepares a shader that is
      already loaded.
    - **(4) Fragment output libraries were only made at the first draw of each render state.** SDK (`graw`
      eeb4c97a): `PrepareOfflineLibraries` prepares a fragment output library for every stored pipeline render
      state at boot (works for recipes of game-compiled shaders too).
    - **(5) Campaign shaders from paths with no hook at all** (8 HDR/post-process shaders, hashes like 3445071A /
      3D778461 / 2E372EA2: not in the .sdf, not in the dump, not from D3DXCompileShader). SDK (`graw` d4915cd9,
      guard 0de691be): `VulkanCommandProcessor::LoadShader` calls `PrepareLoadedShaderInBackground` for any
      shader that is not prepared yet (a vertex shader whose fetch template is prepared is skipped).
    - **Recipe regenerated** with the campaign cold tours appended (`tools/make_shader_prep.py game work/tour_camp
      work/tour_fe=work/tour_fe.dump work/tour_mp=work/tour_mp.dump work/cold/unk5c_train
      work/cold/unk5c_miss`): 297 shaders (208 from the player's .sdf, 89 compiled; was 242 / 155 / 87), 299
      pipelines; 13 cached shaders have no .sdf/dump source (the HLSL-compiled campaign ones) and are covered
      by (5). The recipe stays out of git as before (`src/graw_shader_prep.inc`).
    - **Result (cold, empty driver cache too; RTX 4090):**

      | tour | prepared at boot | made while playing | waits | worst frame |
      |---|---|---|---|---|
      | front end (`unk8f_fe`) | 1868 libs / 154 shaders, 25.7 s | **0** | 5 | 300.7 ms |
      | multiplayer (`unk8f_mp`) | 976 libs / 154 shaders, 11.9 s | **0** | 10 | 3499.8 ms (first menu) |
      | Training (`unk8c_train`) | 1868 libs / 154 shaders, 25.6 s | **0** | 5 | 236.2 ms |
      | Missions (`unk8c_miss`) | 1868 libs / 154 shaders, 25.6 s | **0** | 5 | 633.2 ms |

    - The remaining long frames are cold-driver pipeline compiles behind the background preparation ("A draw
      needed shader ... on the GPU thread", e.g. 1.4-1.6 s each in the MP tour's first menu seconds); no
      libraries are made while playing ([first use] 0, 0 ms shader compiles). SDK changes pushed on `graw`
      (0de691be) and mirrored on `graw2` (c7e6556e); GRAW main 0b8cb8c.

## Test loop

- `& .\tools\run.ps1 -Exe graw|graw_campaign -Seconds N -Name <run> [-Script tests\input\x.txt] [-Save <folder>]
  [-GameArgs @(...)]`: stages DLLs + settings + `game` junction next to the exes, runs with its own user-data
  folder `work/userdata/<run>`, follows a hand-over to the other exe, stops only its own processes, copies the
  logs to `work/runs/<run>*.log`, converts snaps to PNG (`work/snaps/<run>/`).
- Every game run goes under the shared run lock: `.\tools\run_locked.ps1 -What "<what>" -Block { & .\tools\run.ps1 ... }`
  follows `_shared/locks/queue.txt` (a wait file `locks/wait/graw.txt` while waiting, the lock only when it is free and
  no older wait file exists, a fresh wait file each time so a released lock goes to whoever waited longest; at most
  ~15 min a hold).
- Presented frames without a script: `-GameArgs @('--present_capture_interval_ms=5000')`.
- Debug logs (off by default): `--graw_log_shader_compile=true`, `--graw_log_xmemalloc=true`,
  `--graw_log_save_flow=true` (campaign keyboard native), `--trace_imports=true` (every kernel/XAM call; logs
  grow ~80 MB a minute), `--filesystem_log_opens=true`.
- The game's own crash isn't always in the log (host exceptions): check the Windows Application event log
  (`Get-WinEvent ... 'graw'`) and `llvm-symbolizer --obj=graw.exe --relative-address <fault offset>`.
- Scripted campaign runs: `--headless=true` (XAM prompts take their defaults). `tests/input/camp_missions.txt`
  reaches the first mission; `camp_new_short.txt` reaches Difficulty selection, `camp_new_play.txt` goes on from there.
- The brief: no more than two games running at once for functional runs; perf runs take `_shared\locks\perf.lock`.
- **RTX 4090 only (owner's rule, 2026-12-19):** no game run, shader build, tour or measurement on the integrated
  Radeon 780M. Nothing in GRAW sets `vulkan_device` / `d3d12_adapter`; the SDK's auto choice (-1) picks device 0,
  the 4090. Checked: all 410 logs under `work/` name "Vulkan device 'NVIDIA GeForce RTX 4090'", none the Radeon.
  run.ps1 prints each log's Vulkan device line and a `WARNING: not the RTX 4090` line if it isn't the 4090.

## Steam Deck

- 2026-12-17: the Deck (192.168.1.82, `ssh steamdeck`, FIFA Street 3's setup) answers ping but TCP port 22 is
  closed: SSH is not running on it. Needs the owner (Desktop Mode: `sudo systemctl start sshd`, or enable it
  for good). Not measured yet.

## Tried and wrong

- Passing `--cache_root=...` in `-GameArgs` on top of run.ps1's own: the run lost its other settings (snaps
  went to the build folder). Use `-Cache work\<folder>`.
- `Select-Object -First N` on run.ps1's output stops the script early (no log copies, no PNGs).
- Expecting `REX_HOOK_RAW` hooks on the "production failed" checks to fire: they did not, because the message
  came from a fourth copy (0x8229EEC0) in the compiler's back end. Hook the error reporter first (0x8222D3A0),
  it names the caller.
- Uncapped HUD garbage: re-protecting GPU-written pages the CPU took back, at the next write-pointer hand-over
  (SDK WIP 971881d8): the pages are freed by then and a free page can't be protected, so the HUD texture
  writes after the re-allocation still went unseen (1 of 4 runs clean). The allocation invalidation fixed it.
- `draw_resolution_scaled_half_pixel_offset = false` for the 2x darkening: still 0.85 (it was the exposure).

30. **Setup window (2026-12-18).** graw.exe opens the SDK's launcher (after Top Spin 3's) before the game:
    pick the disc image (read in place) or a folder -> check against config/supported-discs.json (title
    555307D5 and the size + SHA-1 of all three programs: default.xex, Yeti_Final_Xenon.exe,
    GR3Xenon_Release.exe; any other disc is refused with the name of the file that differs) -> shaders
    prepared right away (graw.exe again with `--build_shaders`, progress under the game) -> LAUNCH. The game
    icon is the title image from the player's default.xex (XDBF 2/0x8000, 64x64 PNG), saved to user data
    as graw_icon.png/.ico. LAUNCH saves `launcher=false` and `game_data_root` to graw.user.toml next to the
    exe, which all three programs read; `--launcher=true` shows it again. Scripted runs skip it (run.ps1
    now passes `--launcher=false`). `portable.txt` beside the exe keeps saves and caches there.
    **Test** (`tools/setup_test.ps1 -Name setup1`: copy of the build, no game folder, the ISO through
    `--game_data_root`, empty user data and cache, driver cache off, `launcher_autoplay_ms=4000`; Forza 3,
    GRAW 2, Knights Contract, Top Spin 3 running): check passed; the build step added 155 shaders + 299
    pipeline descriptions from the ISO in 19 ms, built 190 pipelines in 2.0 s (109 wait for shaders the game
    compiles itself), saved the icon; LAUNCH started the game from the ISO, front end at 60 fps. 5 pipelines
    were still built at their first draw (menu shaders the game compiles from HLSL right before drawing
    them; worst frame 21 ms).
    Long frames in idle front-end runs (68-107 ms, all in vkQueueSubmit) come and go with the other games
    on the GPU: in idle_iso2 and idle_dir3, not in idle_dir2 or idle_iso3. Not the ISO.
31. **Main menu: PC Settings and Exit Game (2026-12-18, owner's item 3).** The front end's menus are MAGMA
    packages in data/magma_launcher.glb (.mgb, compressed; the same MAGMA code as GRAW 2's campaign: header
    check `sub_822D7348`, reader at loader+52, reads through the stream's method 4 `sub_822E5068`; opened by
    name by `sub_822D9288`; logger `graw_log_magma_page`). The main menu's rows are not in the package: the
    list L_MainMenu (page "P_Main Menu" of Menus_Global.mgb, kept at menu+44) is filled by code,
    `sub_82170C50`: per row `sub_822D2110(list, "", 0)` then `sub_822D1758(list, row, 0, text)` with strings
    954-956 (string ids 0x05700000 + n; the .res index is n - 3). Description: `sub_82172178`, string
    1219 + row into the info window (`sub_821718A0`). Accept: `sub_821722F0` (row 1 = Multiplayer, else
    `sub_82171DA0(menu, 0)`). Popups: dialog manager `sub_8218C4F8`, `sub_8218CE10` (string ids) /
    `sub_8218CD30` (string objects {1, characters}): style 2 ACCEPT/CANCEL, 3 OK, 5-9 own buttons; the
    answer calls listener->method[button](listener, dialog id).
    Added (`src/graw_pc_menu.cpp`, switch `graw_pc_menu_rows`, on): rows PC Settings and Exit Game after
    Instant Action, with descriptions. Exit Game: the game's popup "Exit Game?" with ACCEPT / CANCEL;
    ACCEPT closes the window (0.2 s, as the window's close). PC Settings: an OK popup saying the pages are
    not ready yet. Our popup's listener lives in guest memory; its ACCEPT method is `sub_822C8800` (a
    shared "return 0", hooked for this listener only). Accept on an added row runs the stock handler with
    the row set to Multiplayer and its action held back, so only the list's own accept counts.
    Checked (`tests/input/fe_pc_rows.txt`, run pcrow1): rows, focus, descriptions, both popups, CANCEL
    keeps the menu, ACCEPT closes; Multiplayer still hands over to graw_mp (pcrow_mp1). Texts are English.
    **Multiplayer program** (graw_mp, same file with `GRAW_PC_MENU_MP`; functions matched exactly by
    tools/match_funcs.py). Its first menu is MULTIPLAYER (B = "Leave Multiplayer?" back to the front end), so
    its main-menu hooks never run. In-match pause ("Start Menu"): `sub_821840B8` rebuilds the list
    (menu+52) after each action; rows carry an action tag (AddRow's third argument, row array list+116, 56
    bytes a row, tag at +28) and the accept `sub_82185528` runs tags 0-4 only. PC Settings and Exit Game
    are added last with tags 0x50/0x51 and handled after the stock accept. Checked in a Local Play co-op
    mission (`tests/input/mp_pause_rows.txt`, run mppause2): rows, both popups, CANCEL, ACCEPT closes.
    Still to do: the campaign's pause menu (YETI, an older MAGMA than GRAW 2's); the PC settings pages.
32. **Campaign pause menu: research so far (2026-12-18, not done).** Scripted campaign runs need
    `--headless=true` (else the save-name keyboard waits for the pad and New game looks stuck on black:
    runs cpause1/2, trainchk1, cmenuchk1-5 forgot it; not a regression). Pause menu in Training (cpause3):
    "Pause menu" with Statistics, Tips, Skip the training, Restart mission, Options, Quit game; Quit game ->
    WARNING "You are about to quit the game... QUIT THE GAME?" Yes / No (No first). The page is in the
    MAGMA package `MenuInGame` (Yeti.big offset 0x73A10D6, 302457 bytes, uncompressed, same "MAGMA\xcd" head
    as GRAW 2's packages). Not the same code as GRAW 2's campaign or our front end: tools/match_funcs.py
    finds no match for the stream read, header check or pool reserve. The language-text function
    sub_821037B0 (= GRAW 2's sub_822F3F40) is not called when the pause menu opens (run ctext1,
    `graw_log_texts`). In memory (ctext2, `graw_find_wide`, now in src/graw_debug_tools.cpp for all three
    programs and searching both byte orders) the row texts are heap strings (0x5E1ECxxx) pointed at from
    0x5E1DDxxx; heap addresses differ from run to run. Next: find the code that reads the package (file
    read of Yeti.big at 0x73A10D6, then its parser) and add the two rows there, as GRAW 2 does.
    Found since (runs creads2, cmagma1-2, cmg1): the copy the game reads is at Yeti.big 0x3CE28304 (file
    reads of 0x28000-byte chunks by sub_82125E54 through ReadFile sub_82406508; `graw_log_read_find`). The
    package header check is `sub_8235CFC0(loader)`: stream at loader+52, typed readers in its method
    table (+4 string, +28 u32 ...: sub_821CA1D0 u32, sub_821CA168 u16, sub_821CA0D8, sub_8236CF18,
    sub_8236CF60, sub_821CA228), all ending in `sub_8236CCB0(inner = stream+4, dst, n)` (`graw_log_magma`,
    `graw_log_magma_page=MenuInGame` logs the read map: 8914 reads). The layout is older than GRAW 2's
    (no 58 pool sizes first; a list of resources {u32 key, u32 8, 8-char hex name, 4 x u16} opens it), so
    GRAW 2's patcher can't be copied as is. In the package only the title "Pause Menu" is text (read 3788,
    position 12789, deserializer 8235DA54): the row labels come from a text table by id, through another
    function than sub_821037B0.
33. **Internal resolution x2 / x3 (2026-12-18, runs res1-res3, Training walk `train1.txt`; graw2_campaign,
    knightscontract and topspin3 running).** `draw_resolution_scale_x/y` 2 = 2560x1440, 3 = 3840x2160 (snaps
    come out at that size). Detail is real (wall grille, res_detail.png); no edge garbage or stray lines
    (column/row profiles of w040/w052/w060 match 1x). But the picture darkens with the scale: mean of the
    same snaps 100.1 / 86.5 / 84.4 (w036), 100.1 / 94.4 / 85.2 (w044), 87.3 / 81.7 / 73.4 (w060), the sky
    stays white, walls, road and soldier lose 5-15%: likely the HDR exposure or glow pass reads a scaled
    texture as if it were 1x. Frame rate: x2 60 fps (1 frame > 33 ms in 2 s twice), x3 50-60 fps with
    long frames. 1080p (x1.5) is not a scale the SDK has (whole numbers only). Not offered yet.
    Switches at x2 (runs res2_tofs/hpo/fill, res1b = second 1x run: 100.4/100.2/87.4, so runs repeat to
    0.3): `draw_resolution_scaled_texture_offsets=false` no change; `draw_resolution_scaled_half_pixel_offset`
    or `resolve_resolution_scale_fill_half_pixel_offset` off flips it to 15% too bright with local
    errors at the edges and bottom. With both on the error is even over the picture (x0.93 per region), so
    an exposure (eye adaptation) step reads the scaled picture differently. Open.
34. **Frame rate above 60 (2026-12-18; graw2_campaign, knightscontract, topspin3 running).** Training walk
    at `video_mode_refresh_rate=120 vblank_from_display=false`: the soldier is at the same place at the same
    times as at 60 (snaps w040/w046/w052 of fr120a vs res1): the game steps by real time, no speed change.
    It reached 62-75 fps here (CPU-bound with three other games). `guest_swap_limit_hz=120`: clean HUD
    (fr120cap1-2). `guest_swap_limit_hz=0` (no cap): HUD frame garbage again, at 120 Hz and at 60 Hz
    (fr120a-c, fr60u: cyan score 61-65, `tools/hud_garbage.py`); a GPU-memory wipe cleans it (fru_inv1),
    and in frupf1 the menu picture's pages are "valid, GPU-written" with the GPU write (20,416 ms) after
    the CPU's change (20,399 ms) and no late resolve caught. Cause: SDK 7d416402 dates each submission by
    the CPU-write count when the game hands the commands over (write pointer). Uncapped, the menu's last
    resolve is handed over after the game freed the picture, and the HUD texture loads that follow aren't
    counted (pages already out of date have no write watch), so the resolve looks newer and wins. With a
    cap the hand-over comes before the free and the fix holds. So: frame-rate caps 120/144/display are
    usable now; "unlimited" waits for a better dating of resolves.
    **Paused at ~06:00 (owner: one game at a time, `_shared/ORDER.md`).** Where it stopped: SDK WIP commit
    on `graw` re-watches GPU-written pages the CPU takes back, at the next write-pointer hand-over. Uncapped
    runs frw120a-c / frw60u: 1 of 4 clean. Run frupf2 (`[gpu write]`/`[rewatch]` debug lines) shows why:
    free and hand-over in the same ms (20,444), GPU runs the resolve at 20,460, and the HUD texture writes
    in between are never seen (free + re-allocation drops the protection). Next: at the hand-over take a
    fingerprint (hash) of each taken-back page; at the late resolve keep the CPU's data where the page
    content changed since. Then: campaign pause rows (NOTES 32), exposure darkening at x2/x3 (33), the
    4K/1440p/4x same-spot tours against 1x (owner, RECOMP_BRIEF item 4), 1080p.
    Research commands kept (test only): `graw_find_wide <text>`, `graw_peek <addr>,<len>`.
35. **Above 1x: exposure, HUD and seams fixed (2026-12-18 evening, nothing else running).** Training walk
    `train1.txt`, same-spot snaps against 1x (`tools/res_compare.py <1x run> <runs>`: brightness ratio and
    mean difference per snap, box-filtered to 1280x720; `tools/seam_rows.py <scale> <runs>`: rows at the
    predicated tile ends 256/512, from GRAW 2).
    - The 15% darkening at 2x/3x (33) is the exposure. Skipping its last pass (`debug_skip_draws_ps`) made 1x
      and 2x match (0.999). The chain (pixel shaders, `debug_log_draws_ps=*` + `dump_shaders`): BB9A5956
      sums 12 horizontal taps of the scene (7e3 resolved as 2_10_10_10, read as bits: a log average) into
      128x760; 789E024B / 0AA60F90 reduce it with constant offsets to one texel (0,0) of 128x80;
      9F5AD755 blends that texel into last frame's 64x80 exposure. With `readback_resolve=full` and
      `graw_dump` (new, src/graw_debug_tools.cpp) the scene and the 128x760 sums match between 1x and 2x,
      the final texel doesn't (156 vs 164, exposure 156 vs 181). Cause: the vertex shader passes the texture
      coordinate through; at 2x each host pixel interpolates it a quarter guest pixel off the console's
      centre, and in the last reductions one guest pixel covers ~13 texels, so the host pixels read
      blocks shifted by ~3 texels. Fix: SDK `draw_resolution_guest_center_ps` (these 4 shaders' interpolants
      evaluated at the guest pixel centre), set in config/graw.runtime.toml. Runs gc2 / gc3: brightness 1.001
      of 1x at 2x and 3x (was 0.84), detail kept elsewhere.
    - `draw_resolution_scaled_pixel_position_center = true` (GRAW 2's VPOS fix, cherry-picked as 0038b1fe):
      no seam at the tile ends at 2x/3x (0.99-1.01). The SDK's default half-pixel offset stays on: edges
      (last host row/column) 0.98-1.01 of their neighbours, as at 1x. Turning it off (GRAW 2's setting)
      didn't help here (rv2ch 0.85, before the exposure fix).
    - HUD frame missing at 2x and HUD garbage uncapped: the game frees the menu picture and allocates the
      HUD texture in the same memory; freed pages carry no write watch, so the SDK never saw those writes.
      SDK `invalidate_gpu_caches_on_alloc` (Top Spin 3's fix, alloc part) tells the GPU caches about each
      physical allocation. Runs fa120a-c (120 Hz, no swap cap) and fa60u (60 Hz, no cap): 4 of 4 clean
      (`tools/hud_garbage.py`, max 0.5), was 1 of 4; fa2c (2x): HUD frame back.
    - One 1x run (fa1) ended by itself at 23 s with no error in its log; its rerun fa1b was fine. Watch for it.
36. **4K tours, 120/144 Hz, a deadlock (2026-12-18 night, nothing else running).**
    - **Resolution tours against 1x** (all with the exposure / VPOS settings of 35 as config defaults):
      Training walk at 4x = 5120x2880 (gc4): brightness 1.001 of 1x over 17 snaps, tile ends 0.99-1.02, HUD
      clean, no edge artifacts on a 1:1 crop (more detail, nothing else). Only ~46 fps here at 4x (GPU).
      Multiplayer at 3x (mpt3 vs mpt1, front end > Local Play > lobby): front end and lobby pages identical,
      brightness 1.000 over 47 snaps. The script stayed in the lobby (no START), so no 3D match yet:
      `tests/input/mp_tour.txt` (based on mp_pause.txt) starts the match. Campaign missions at 3x (cmt3): 5
      snaps, then the run hung (below); 2x / 3x Training are gc2 / gc3 (35).
    - **120 / 144 Hz** (`video_mode_refresh_rate`, `vblank_from_display=false`, Training walk): the game
      steps by real time, so the soldier stands at the same place at the same times as at 60 (res_compare
      against the 60 Hz run fa1b: brightness 0.998-1.003, same-spot differences like two 60 Hz runs).
      HUD clean in 8 of 8 runs (hz120a-d, hz144b-d; max 0.5). Frame rate in play here 85-144 (144.0 held for
      seconds in hz144a, CPU-bound elsewhere). New SDK switch `guest_swap_limit_follows_refresh` (on in
      config): the guest swap cap (60, the console's limit, boot 11) rises to the chosen rate, so 120 / 144
      are not held at 60. No cap at all (`guest_swap_limit_hz=0`) is clean too now (35), but the launcher
      offers no "unlimited" row (fixed rates and display rate only); left so.
    - **Deadlock, 1 run in ~15** (sv6, cmt3, hz144a; fa1 of 35 likely too): the run stopped responding,
      log cut at an error line (only error lines flush the log; `--log_flush_interval=1` for tests). New
      test switch `graw_dump_stacks_at_s` (src/graw_debug_tools.cpp: every thread's call stack into the log
      at N s, dbghelp) caught it in hz144a: the main thread in `PhysicalHeap::AllocRange` (holding the heap
      lock) waited for the global lock inside the GPU invalidation callback that SDK a0602971 added; a game
      thread in `PhysicalHeap::Release` held the global lock and waited for the heap lock (`QuerySize`).
      Fixed in SDK f7d439f5 (allocations take the global lock first: 16 of 16 runs fine), then replaced by
      the merge below, whose `InvalidateCommittedRange` runs after both locks are released.
    - **SDK merge of `graw2` into `graw`** (633f37fc): GRAW 2's offline shaders, front-end and setup work, and
      forza3's debug tools. 17 files conflicted; resolved as listed in 01f05d29. `invalidate_gpu_caches_on_alloc`
      is gone: GRAW 2's `physical_invalidate_unwatched` (on by default) does the same at each commit.
37. **4K check done: multiplayer edge noise fixed, 1080p hidden (2026-12-18 night, nothing else running).**
    - Multiplayer match at 3x (`tests/input/mp_tour.txt`, graw_mp: Local Play > lobby > START > match): coloured
      vertical noise along the bottom (~150 host rows) and right edge; not at 1x, not in the campaign. A one-frame
      draw log (`tests/input/mp_draws.txt`, run mpd3) shows the multiplayer bloom: the picture (0C2F5000, 1280x720)
      into a 320x180 target (pixel shader 19B2F8E1), blurred (E15C64CE), added back (09586992). With the SDK's
      default half-HOST-pixel offset the last host row and column of that 320x180 pass are not covered, and the
      blur spreads what was left in that memory inward. `draw_resolution_scaled_half_pixel_offset=false` (half a
      guest pixel, the SDK's resolve edge fill) removes it (mph3); no seam at any row (row-to-row change against
      its neighbours, same spikes as the UI lines in both). The campaign keeps the SDK default (35: no seams at its
      predicated tile edges), so the switch is per program: `graw_mp_host_half_pixel_offset` (default off: the
      multiplayer program sets the SDK option off at start). mpv2 / mpv3: clean, edge colour like 1x
      (bottom / right saturation 22-34 / 28-40, 1x 30 / 39).
    - Campaign missions at 3x (cmt3b, `camp_missions.txt`, 78 snaps): brightness 0.998 of 1x, ran through.
    - **1080p**: the frontbuffer stays 1280x720 with `resolution=1080p` in all three programs (r1080 campaign,
      mp1080 multiplayer, fe1080 front end): the game's 1080p mode draws 720p and the console scaled it. Config
      `game_has_1080p_mode = false` hides 1920 x 1080 in the launcher (the render scale gives the pixels).
    - Summary against 1x: 2x / 3x / 4x Training 1.001, missions 3x 0.998, multiplayer 3x clean, HUD clean everywhere.
38. **Shaders: the SDK's offline mode, on by default (2026-12-18 night, owner's item 5, nothing else running).**
    SDK merge 633f37fc brought GRAW 2's offline pipeline mode: every stored shader gets its pipeline libraries at
    start on all cores, a draw only links them. Config: `vulkan_offline_pipelines = true`,
    `vulkan_offline_centroid_patterns = '1F,7F,FF,F,7,3,1'`. Scripted runs need
    `--input_script_clock_from_first_poll=true` in this mode (the start takes longer; off1 lost its menu timing).
    - **Centroid patterns.** GRAW sets centroid sampling per interpolator, as GRAW 2 does; without the patterns
      Training made 88 pixel shader libraries while playing (off2, 15 s of compiles, up to 407 ms each). Centre
      masks seen: 7F, 1F most, then FF, F, 7, 3 (campaign) and 1 (multiplayer). `tools/offline_check.py <runs>`
      sums up a run: libraries at start, libraries made while playing by type, their centre masks, waits.
    - **Warm** (work\cache): Training (off3) and the 4-minute mission tour (offm3): 0 shader libraries while
      playing (6 fragment-output libraries, no shader, ~0 ms), brightness 1.000 of the stock runs; front end
      (offfe1) 0; multiplayer (offmp1) 6 small ones with mask 1, now in the list. Start: 3,718 libraries for 329
      shaders in 0.3-1.7 s.
    - **Fresh install** (`tools/proof_cold.ps1 -Prefix cold1`: each run an empty shader store and an empty NVIDIA
      driver cache of its own): 0 shader compiles during play in all four tours (Training, missions, front end
      menus, multiplayer match). Each program first prepares the campaign's 154 .sdf shaders (1,868 libraries,
      22 s with a cold driver; the driver cache is shared between the programs on a real PC, so only the first
      start pays). What remains is at the title, menus and loading screens: the game's own small rectangle /
      clear shaders (7-9 libraries, 6-300 ms), and in multiplayer the 67 shaders it compiles from HLSL for the
      map: the match load held one loading frame for 18 s on the first start (cold driver, 18 libraries per
      pixel shader with the patterns). Second start on that store (cold1_mp2): 0 compiles, 0 waits, worst frame
      74 ms. To improve later (SDK shader session): fewer patterns for the multiplayer program, or a setup step
      that compiles them ahead (GRAW 2's CaptureFrontEndBootShaders).
    - **Repeated under the run lock** (`quiet1`, `proof` in `_shared/locks/run.lock`; no other game running for
      Training, front end and multiplayer; Top Spin 3's game ran during the missions tour): the same counts.
      Training 7 small shader libraries (93 ms) at the title, worst frame 157 ms; front end 5 (57 ms), worst
      327 ms; mission tour 7 (79 ms), worst 168 ms; multiplayer 9 (743 ms), worst 17.5 s (the match load).
39. **Campaign pause rows: where the labels come from (2026-12-18 night, owner's item 4, not done).**
    - Run ctexts3 (`camp_texts_all.txt`, `--graw_log_texts=true` from boot): the pause rows' labels are looked up
      by NUMBER at level load, not when the menu opens: 0xBC2 "Play game", 0xBC3 "Statistics", 0xBC4 "Tips",
      0xBCA "Skip the training", 0xBC6 "Restart mission", 0xBC9 "Options ", 0xBC8 "Quit game" (also 0x7E7/0x7E9,
      0x7D5/0x7D6 for other pages). All through sub_821037B0 from lr 820D9680, called from 820D6034.
    - 820D5FB0..820D6034 is a **bytecode interpreter**: it reads an opcode byte (`lbz r9,2(r4)`), and calls the
      handler from the table at 0x828F19A0 (16 bytes per opcode: handler, this-offset). So the page's labels and,
      very likely, what each row does are in YETI script bytecode in Yeti.big, not in native code. The numbers are
      not in the MAGMA page (`work/cmg1_map.txt`: no 0xBC3..0xBCA anywhere).
    - The page itself (MenuInGame, page key 1fc61893): header u32 0x0A (8235D114), u32 7 (8235D128), u32 8 =
      objects (8235D13C), then 8 objects: background, title, and the 6 class-2 rows of NOTES 32. Adding rows means
      cloning a class-2 row (new key, y +60, up/down links), object count 8 -> 10, and then, because the script
      knows nothing of the new keys: (a) give them a label (hook the native the script's "set text" op calls, for
      our keys), (b) catch A on them (hook the native that reports the focused / pressed row to the script, for
      our keys) and open the game's Quit popup with our message, as GRAW 2 does.
    - **Found since (runs qchain2-3, qnat1; debug switches `graw_log_texts` now logs each text's guest call
      chain and the next 600 natives the script calls, `graw_log_script_calls` each new native path into the
      script runner sub_820CA318):**
      - Natives: the interpreter's "call native" step is sub_820D80F0(vm, instruction): native =
        `*(vm + 4 * ((u16 at instruction & 0x1FFF) + 17))`, a switch on its signature (127 kinds), arguments
        below the script stack top `*(vm + 8)`.
      - **Set a row's text = native 0x940, sub_82104B40(handle, text)**: object = sub_821B7AD8(*(0x8264BA54),
        handle); if its component (object+8) is type 2 (vtable +12 returns 2: the page's class-2 rows),
        sub_8216E568(component, text); then sub_820CC288(*(0x828F1288), text) frees the script's copy. The
        pause rows' handles are `0x000N0706`: N = 1 Statistics, 2 Tips, 3 Skip the training, 4 Restart mission,
        5 Options, 6 Quit game (so very likely N = the row's place among the page's objects: new rows go at
        the END of the object list, or the script's handles shift).
      - Opening the pause menu and A on Quit game run NO script: the Quit popup opens from the page's data.
        A on Options does: native path 821D8D78 > 821D0788 > 821D1ACC > 821E6800 > 821E80E4 > 820CA82C >
        sub_820CA318 (r4 = script function 403396A4). So: Exit game = a copy of the Quit row (its popup comes
        with it); PC settings = a copy of Options, its A caught in sub_821E6800 / sub_821E80E4 for its handle.
    - **Plan:** (1) in the sub_8236CCB0 read hook, append two class-2 objects to page 1fc61893 (copies of the
      Options and Quit rows' reads with new keys, y 160 + 52 * slot for 8 rows, focus links Options > PC
      settings > Quit game > Exit game), object count 8 -> 10; (2) after the script sets Quit game's text
      (hook sub_82104B40, handle 0x00060706), call sub_8216E568 on the new rows' components with our UTF-16
      text in a guest buffer of ours (check first what format sub_8216E568 takes: the copy sub_821037B0 makes);
      (3) catch A on PC settings (handle 0x00070706 / 0x00080706 or by key) and open the SDK's PC SETTINGS
      over the paused game, as the front end does; (4) Exit game: the Quit popup with our message while armed
      (the popup's message is a class-8 text the script fills at load: find its setter as in (2)) and its Yes
      closes the app instead of quitting to the menu.
    - Note on the run lock (`_shared/ORDER.md` Round 2, since 19:05): runs 36-38 did not take `run.lock`; other
      sessions may have run games at the same time. Counts (builds during play, brightness, HUD scores) don't
      depend on that; times may. The cold proof was repeated under the lock: NOTES 38, `quiet1`.
40. **Campaign pause menu: PC settings and Exit game rows, done (2026-12-18 night, owner's item 4; runs prow1-5,
    prowr1, prowm1, fepc5-7, feex1-2, mppc1, mpex1; every run under `_shared/locks/run.lock`).**
    Switch `graw_pause_rows` (on), src/graw_campaign_hooks.cpp.
    - **How the menu works** (runs qpick1, qev1; debug switches `graw_log_natives = N` logs the next N natives
      the script calls with their results, settable from an input script; `graw_log_menu_events` logs the
      menu's events): the native side posts 16-byte events {kind, ?, id, parameter} to the script's list at
      0x8266B3DC through sub_821B8390. Kind 12 / 13 = pad button down / up (id 0x2F A, 0x30 B); kind 1 / 2 =
      row focus gained / lost and kind 0 = row picked, parameter = the row's key; kind 3 when a popup closes.
      The script reads them with natives 0x5BE (count), 0x5BF (kind), 0x93E (id), 0x5C1 (parameter) and acts on
      the keys it knows (it also opens the Quit popup itself).
    - **Rows:** in the read hook (sub_8236CCB0) the pause page 0x9318C61F gets 10 objects instead of 8; after
      its 8th object two class-2 rows are served from bytes of ours (copies of the Options and Quit game rows'
      reads with new keys 0x50435345 / 0x45584954, y and focus links); the six stock rows move up: y = 165 +
      53 * slot (was 175 + 60 * slot), so 8 rows end above the B Back / A Select bar. Focus: Options > PC
      settings > Quit game > Exit game. Appended at the end, the stock rows keep their object numbers, so the
      script's handles 0x000N0706 still name them.
    - **Labels:** after the script sets Quit game's text (native sub_82104B40, handle 0x00060706), the hook
      finds objects 8 and 9 (sub_821B7AD8(*(0x8264BA54), handle); checked by their key in the object) and sets
      "PC settings" / "Exit game" with the game's own sub_8216E568(component, text) (a copy of our big-endian
      UTF-16). The script sets them again at each level load (Restart mission: run prowr1, rows and texts
      there after the reload). English for now, in the game's sentence-case style ("Quit game").
    - **Picks:** PC settings: its pick event is not posted (the script knows no such row) and the app opens the
      SDK's PC SETTINGS pages in their in-game form over the paused game (`GrawApp::OpenPcSettings`, game input
      held back; B / BACK TO GAME closes them, QUIT GAME closes the game; run prow4 with the virtual pad: B
      closed the pages and did not reach the game, then UP moved the game's focus). Exit game: posted as a
      pick of Quit game, so the game shows its own WARNING popup ("You are about to quit the game. If you quit
      the game, you will lose your current progress. QUIT THE GAME?" Yes / No, No first); while it is up, Yes
      (key 0x34BDDAF6) closes the game instead of quitting to the menu (run prow2: closed 10 ms after Yes); No,
      B or any other pick disarms it. **Decision:** the popup's text is the game's own, unchanged (it is true
      for closing the game too); no text of ours in it.
    - **Front end and multiplayer pause** (graw_pc_menu.cpp): PC Settings now opens the same PC SETTINGS pages
      (was a "not ready yet" popup). Runs fepc7, mppc1: opened; feex1, feex2, mpex1: Exit Game > ACCEPT closes,
      CANCEL keeps the menu.
    - **Scripted input passes the pages' input hold** (it feeds the guest pad directly; only
      `--input_backend=sdl --hid_virtual_pad=xbox360` goes the way a real pad does, and that backend does not
      skip the front end's intro movie). Driving the front end's menu behind open PC SETTINGS and asking for
      the Exit Game popup crashed in the game's popup code once (fepc6, read past a heap page in sub_820D4730);
      a real pad or keyboard cannot do that (no game input while the pages are up), and Exit Game as the first
      popup or after B works (feex1, feex2). Tests stop after the pages open (fe_pc_rows.txt, mp_pause_pc.txt).
    - Checked: Training's pause in every run; the mission tour (prowm1: rows added once, brightness 1.000 of
      the stock run). Only Training can be reached on a fresh profile, but every mission uses the same
      package (MenuInGame, read once per program start).
41. **Installer: the setup window on the first start, old launcher removed (2026-12-18 night, owner's round 2;
    runs inst1, inst1_start2 under `_shared/locks/run.lock`; proof `tools/setup_proof.ps1`).**
    src/graw_install.cpp, after GRAW 2's graw2_install.cpp, on the SDK's native setup window (Forza 3's 31ea1399
    + 5d4a28e7 and GRAW 2's d61f7bf0, already on `graw` through the 633f37fc merge: no SDK change).
    - **Flow** (graw.exe only; the game starts the other two): no playable game, or a port update
      (`kSetupVersion`), shows the window: the GRAW disc image or an extracted folder (checked by its three
      programs' SHA-1s and default.xex's title ID; other games and versions refused before anything is copied,
      in the owner's words), the install folder (default `%LOCALAPPDATA%\Programs\<game>`), shortcuts. Steps:
      Checking the disc, Installing the game (the port's files, then the disc extracted into game\), Compiling
      shaders (each installed program with `--build_shaders`: campaign, multiplayer, menus), Creating
      shortcuts (graw.ico from the disc's XContentThumbnail.png, the same picture as default.xex's title image;
      Start menu and desktop). Then Play starts the installed graw.exe. setup.txt marks it done, portable.txt
      keeps saves, settings and shaders in the install folder, gpu.txt holds the graphics card and driver.
    - **Every later start** of an installed copy compares gpu.txt with the card and driver: on a change a small
      "Updating shaders for your new graphics driver" window runs the shader step again, then the game. No
      change: no window. A hand-over start (from the campaign or multiplayer) skips both.
    - **Removed:** the old launcher / configuration window (`launcher` switch, `OnFinalizePaths`, the LAUNCH
      flow, tools/setup_test.ps1). PC SETTINGS is the only place for settings (in the game's menus, NOTES 40).
    - **Window title** = "Tom Clancy's Ghost Recon Advanced Warfighter" (no version or build); the icon on all
      three programs' windows is the installed graw.ico (a build folder: the one saved from default.xex).
    - **First start:** borderless fullscreen at the display's own size and refresh rate (config `fullscreen =
      true`, was false; tests pass `--fullscreen=false`), internal resolution to match the display (1440p ->
      2x, 4K -> 3x, 800p -> 1x) until the player picks one in PC SETTINGS. Frame rate 60 as before.
      **Pitfall:** `draw_resolution_scale_x` is the GPU plugin's, registered after OnConfigurePaths, so
      `SetFlagByName` there was lost (inst1: "1x" on 2560x1440); `SetFlagFromCommandLine` keeps it for the
      plugin (inst1_start2: 2x). GRAW 2's ApplyDisplayDefaults has the same SetFlagByName.
    - **Proof inst1** (from a copy of the port's files only, as a release; GRAW 2's disc as the wrong one):
      GRAW 2's disc refused ("This isn't ... (title ID 555307F0 is another game). It can't be installed.",
      Install greyed, nothing made). Install from the ISO: 11 s (1038 files, 4.76 GB; shaders: 1,868 pipeline
      libraries per program in 0.4-1.0 s, driver cache warm on this PC), both shortcuts with the game's name
      and icon. A later start: no window first, title right, 2560x1440 with no caption. Faked driver line: the
      update window, then the front end's tour and the campaign's Training: 0 first-use pipelines, 0 waits; 13
      small libraries at the title (the game's rectangle / clear shaders, 6 ms in all, as NOTES 38).
      gpu.txt back to the real line afterwards. Setup pages: work/snaps/inst1/{setup,update,wrong}.
    - Not checked here: a really cold driver cache at install (the cold numbers are NOTES 38: ~22 s for the
      first program), a real driver update, the update after a port version change (kSetupVersion 2).
42. **Settings and input layers in, keyboard and mouse binds (2026-12-18 night, owner's round 3 B and C; runs
    keys2, apply1-8, ctl1 under `_shared/locks/run.lock`).**
    - **SDK `graw` (dfbfa344, pushed):** cherry-picks of GRAW 2's input layer 08eec254 (440a6b8b: automatic
      controller / keyboard-mouse switching, prompt sets, paddles, Controls tab bindings list), Forza 3's
      settings f7a63af5 (78938beb: changes wait for APPLY with a Yes / No question, No puts the old ones back,
      Restore defaults asks, render scale live), Top Spin 3's d1bf389d (d27206f3: the input script's `key`
      command; GRAW 2's wheel code kept, Top Spin 3's copy dropped), and two fixes: 70b45b74 (below) and dfbfa344 (`mnk_invert_y`: 08eec254's Invert mouse row had no
      setting behind it, so it did nothing; now a bool for the stick and native mouse aim; built and started,
      run invy1, not felt with a real mouse).
      Conflicts and how they were resolved: `_shared/SDK-FIXES.md`.
    - **GRAW side:** keyboard and mouse on by default (config `mnk_mode`, `mnk_mouse`), binds after GRAW PC's
      manual where an action matches (docs/CONTROLS.md: WASD, LMB fire, RMB aim, R reload, C stance, Tab map,
      Esc pause); the right stick's keys are empty, the mouse turns the camera. PC SETTINGS > CONTROLS lists the
      20 binds by the game's own action names (`key_bindings` in graw_app.h); `reset_gpu_context` makes the
      render scale live.
    - **The console's layout** (ctl1, pause > Options > Controller): configuration A as in docs/CONTROLS.md;
      B and C exist; Options rows Controller, Brightness, Camera view (over the shoulder / first person),
      Music, Change device.
    - **Proof keys2** (Training, script `key` lines, tests/input/camp_keys.txt): W held 2 s walks the soldier
      up to the container; C crouches (stance icon); Esc opens the pause menu; Down twice moves Statistics to
      Skip the training; Backspace closes it. R: no visible change (the magazine is full).
    - **Proof apply8** (tests/input/camp_pc_apply.txt, `--hid_virtual_pad=xbox360`): Screen mode changed and
      B: "Apply these settings? Some changes aren't applied yet. No puts the old settings back."; No closed
      the pages and Screen mode was Windowed again on reopening. FPS counter changed, X: "Apply these
      settings? The changed settings take effect now.", Yes: APPLY greyed, the counter on, and
      `show_fps_counter = true` saved in the run's own graw.user.toml (fullscreen stayed false). The save logs
      "unknown cvar 'smooth_frame_pacing'" (a Forza 3 row; it checks for the setting and stays hidden) and
      "'mnk_invert_y'" (fixed in dfbfa344).
    - **Tried and wrong (test method):** keys posted to the window (WM_KEYDOWN, GRAW 2's proof_input.ps1)
      do nothing in a test started from a script: the window never gets keyboard focus, the keyboard driver
      ignores keys without focus (keys1) and SDL drops them for the pages (apply4); SetForegroundWindow from
      the test is refused (apply5). The virtual pad had the same hole: SDL drops pad events while none of our
      windows has focus (SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS = 0), so apply1/apply2 sat in the campaign
      menu; prow4 (NOTES 40) passed only because its window was in front. **Fix:** SDK 70b45b74 sets that hint
      when `hid_virtual_pad` is set (tests only; real pads keep SDL's default, no input in the background),
      and keyboard tests use the script's `key` command. Plain scripted presses (no virtual pad) reach the
      game but not the PC SETTINGS pages (apply3: B unpaused the game behind the pages).
    - **Not done yet:** the mouse straight into the game's camera (`mnk_mouse_to_stick` off + TakeMouseLook
      needs the campaign's and multiplayer's camera yaw / pitch found; today the mouse plays as the right
      stick), the mouse in the game's own menus, key names in the game's prompts, and a check on a real
      controller of another family (PlayStation prompts).
43. **PC SETTINGS drawn by the game itself, the overlay only behind a test switch (2026-12-19 night, owner via
    the coordinator: "native, just like Forza Motorsport 3, just like Knights Contract"; runs nat1-7, tit1-3,
    fen1-6, mpn1-8 under `_shared/locks/run.lock`).**
    - **Shared part** (`src/graw_settings.*`): the categories Display, Graphics, Performance, Audio, Controls;
      rows "Label: Value" from the SDK's SettingsModel (no drawing; made in graw_app.h, used on the UI thread
      with a 2 s wait) plus the port's own rows in Controls (prompts, keyboard and mouse, mouse camera,
      sensitivity, invert, the four paddles, and the 20 key binds shown by the game's action names). A step
      to the next / previous value applies at once and saves (`graw.user.toml`). Rows that only take effect on
      the next start say "(next start)". The Apply / Yes-No / Restore defaults model can sit behind
      `StepSetting` later (one SDK commit) without touching the pages.
    - **Campaign** (YETI, `graw_campaign_hooks.cpp`): PC settings in the pause menu is posted to the script as
      a pick of Options (key 0x188FC220), so the game opens its own Options page (its panel, font, sounds,
      "B Back A Select" bar); its 5 rows (handles 0x000N0906, N = 1..5; the page's tag is learnt from the
      row holding Music's key) get our texts with `sub_8216E568(obj+8, text)`. The title is the page's
      object 0 (handle 0x00000906): the same call sets "PC settings" / the category's name; the component's
      own string (std::wstring at comp+40: 8 chars inline at +4 or a pointer, length +20, capacity +24) is
      empty for "Options" (the page data's title), so putting the empty string back shows "Options" again.
      The rows' own texts are recorded from the script's set-text calls (`sub_82104B40`) and put back on
      leaving. Events (`sub_821B8390`): picks (kind 0) and LEFT / RIGHT button downs (kind 12, ids 0x25 /
      0x27) are taken; B closes the page (kind 3), so a category's B posts a pick of Options again (the page
      reopens with its focus where it was). The list doesn't wrap and sends no focus event at its ends, so
      DOWN on the bottom row / UP on the top one scrolls our rows by one. Proof nat7 (tests/input/
      camp_pc_native.txt): pictures of the categories, Display, FPS counter Off -> FPS -> FPS + frame time
      (saved: `show_fps_counter = true`, `show_fps_counter_detail = 1`), Controls scrolled to Prompts, Invert
      mouse On / Off, the key rows ("Move forward: W"), back to the pause menu, then Options with its own
      texts and title.
    - **Front end** (Red Storm, `graw_pc_menu.cpp`): PC Settings turns the main menu's list into the pages:
      clear `sub_822D2278`, add / text as before, focus `sub_822CE4C0(list, row, 1, 1)` (the clear's own
      call with -1); the info window shows each row's help ("Left / right: change."). Title
      `sub_82184070(*(menu+0x20), {1, chars})`: PC SETTINGS / DISPLAY ...; MAIN MENU put back from text
      0x05700369 (`sub_8216ECE0(out, *(0x82819DC8), id)`, freed with `sub_820D48A0`). Keys: the input's
      listener stack (input+0x30..0x34) gets every key down through `sub_822D4760` (listener method +28) and
      up through `sub_822D46B8` (+24); codes 0x25-0x28 arrows, 0x2F A, 0x30 B (measured; GRAW 2's front end
      uses 0x200 / 0x201 for A / B). The top listener is the page (not the menu or its list), so the one on
      top at the A that opened PC SETTINGS is remembered and LEFT / RIGHT / B are taken only while it is
      still on top; the up of a taken key is swallowed too. Proof fen6 (tests/input/fe_pc_native.txt).
    - **Multiplayer** (`graw_mp`): its first menu is MULTIPLAYER (no main-menu rows, NOTES 31), so the pages
      are in the in-match pause ("Start Menu", list menu+52; rows tagged 0x60 + row, the stock accept runs
      tags 0-4 only). Same functions (matched exactly: clear `sub_822D3870`, focus `sub_822CFA18`, key down
      `sub_822D4948`, up `sub_822D48A0`, title `sub_821875F8` / text `sub_821721D0` table 0x8281A038 for the
      main menu). The pause list reports B as a cancel to the menu's listener method 1 (`sub_821861C8`, r3 =
      menu+4), which closes the Start Menu (`sub_82185FE0`): it is swallowed when a PC page took the B.
      Leaving rebuilds the pause rows (`sub_821840B8`) with PC Settings focused. The Start Menu's title and
      button bar stay the game's ("Start Menu", "B Back A Accept"). Proof mpn8 (tests/input/
      mp_pause_pc_native.txt).
    - **Overlay:** the SDK's in-game LauncherDialog opens only with the test switch `graw_settings_overlay`
      (off, GRAW/Debug); no player path leads to it. The setup window on a first start (NOTES 41) is a
      separate window, before the game.
    - **Tried and wrong:** the YETI page's object 6 with `sub_8216E4F8` (crash: an unregistered call); taking B
      at the page's kind-3 event (the page is already closed by then, nat1); a 5-row page jump at the bottom
      (the focus stays on the bottom row, so each DOWN skipped 5); the front end's menu key method
      `sub_82171048` alone (it gets both the down and the up, so a press stepped twice, fen1); the top
      listener compared with the menu or its list (it is the page, fen4 / mpn2); the top listener taken
      during the A's key down (the list accepts on the up, fen5).
    - **Not done yet:** the front end's button bar shows only "A Accept" (the game's own; a B Back entry needs
      its bar call, not found yet); key binds are shown, not changeable in the pages (a key capture needs a
      window key listener while the game's input is held); texts are English.

44. **PC SETTINGS part B: changes wait for Apply, Yes / No questions, Restore defaults (2026-12-19, coordinator:
    Forza 3's clean `settings-model` commits; runs ask1-3, cask1-3, fap1-5, map1-4 under `_shared/locks/run.lock`,
    RTX 4090).**
    - **SDK** (branch `graw`): 9f207ebd (frame rate live) cherry-picked clean (4bc39fad); 53a5ff90 (the settings
      model API: `HoldChanges`, `HasPendingChanges`, `ApplyChanges`, `RevertChanges`, `NeedsRestart`) taken with
      its conflicts against GRAW's hand-merged 78938beb resolved for the new API (98b2c384: the old vector
      snapshots and `ApplyChoices` gone; LauncherDialog uses the model's hold / apply / revert). 645f8180 skipped.
    - **Shared part** (`graw_settings.*`): `BeginSettings` on opening the pages holds every change (the model's
      rows with `HoldChanges(true)`, the port's own Controls rows in a pending list); a changed row shows " *";
      `ApplySettings` sets the pending cvars, applies the model and saves; `RevertSettings` puts the old values
      back; `EndSettings` (leaving any way) reverts what was not applied. `RestoreDefaultSettings`: the model's
      defaults plus the port's rows from the shipped `graw.toml` (so keyboard and mouse stays on, as shipped),
      key binds left as they are, then applied. Rows read only at the start ("(next start)") are listed in the
      question: "X takes effect at the next start: the game reads it only when it starts."
    - **Front end and multiplayer** (Red Storm, `graw_pc_menu.cpp`): the categories list ends with "Apply changes"
      and "Restore defaults". X (on any PC page) or A on Apply changes asks "Apply Settings?" with the game's own
      ACCEPT / CANCEL popup (style 2, its Yes / No, as "Leave Multiplayer?"); B on the categories with changes
      asks the same ("CANCEL puts the old settings back."); Restore defaults asks "Restore Defaults?". No
      changes: an OK note "No setting has changed." The answer comes to the listener's method 0 (ACCEPT) / 1
      (CANCEL). Proofs fap5 (tests/input/fe_pc_apply.txt), map4 (tests/input/mp_pause_pc_apply.txt).
    - **Campaign** (YETI, `graw_campaign_hooks.cpp`): the same rows on the game's own Options page; X is button
      0x31 (measured, ask1). The questions are a page of the Options page itself: the title "Apply these
      settings?" / "Restore the defaults?", the message on the top rows and Yes / No as the last two rows with
      No focused (as the game's own Quit question). No on the leaving question puts the settings back and
      closes the page as a B does: the menus' pad poll (`sub_8216E7B0`) is made to see B go down for user 0 on
      one frame and up on the next (`sub_8212BF20` / `sub_8212C010`, "went down / up"), so the page closes as
      with a real B (the close event's id is then 0, the script's own close). Proof cask3
      (tests/input/camp_pc_ask.txt).
    - **Choice kept as the console:** none of the stock menus change; the questions appear only in PC SETTINGS.
      The campaign uses a question page, not the game's popup (see below); the front end and multiplayer use
      the game's popup.
    - **Tried and wrong:** a posted pick of Quit from the Options page to borrow the game's Quit popup (nothing
      opens: the popup comes from the page data, ask1; its texts are set with native 0x933 `sub_82105108`, but
      the native that opens it was not found); handing a B straight to the page managers (`sub_8216E6A0` /
      `sub_8216E728`) outside the poll (the close notifiers ran, but the page stayed, cask1-2); opening the Red
      Storm questions on the key's up (X's up doesn't come to the key-up method; fap3). The popup crashes in
      fap3 / map1 were our own: `REX_STORE_U32(sp + 84 + 8 * i++, v)` names its address twice, so every second
      stack argument (buttons 3 and 5) was stack garbage; fixed in `CallGuest`.
    - **Not done yet:** the front end's button bar still shows only "A Accept" (no B Back or X Apply entry: its
      bar call isn't found yet); key binds are shown, not changeable (GRAW 2's SDK 19f5d606 `CaptureNextKey`
      can do the "press a key" step); texts are English.

45. **Key bindings changeable on the PC SETTINGS pages; B Back on the front end's button bar (2026-12-19,
    coordinator's night list item 2; runs key1-2, ckey1, mkey1-2 under the run lock, RTX 4090).**
    - **SDK** (branch `graw`): GRAW 2's 19f5d606 cherry-picked (2596a99b): `rex::input::CaptureNextKey(done)` hands
      the next key, mouse button or wheel notch on the game window to `done` as a bind name before the game sees
      it (Escape: empty, keep). 8ef49c52: scripted keys (`<t> key T 120`) reach a waiting capture too, and their
      release goes nowhere, so input scripts can test the pages.
    - **Shared part** (`graw_settings.*`): a key row (`SettingRow::key`) on A waits for a key ("Press a key (Esc:
      keep)"); the key becomes the action's first key, its other keys stay (as GRAW 2); held until Apply like
      every change (" *"); Restore defaults still leaves the keys. `SettingsGeneration()` counts finished captures:
      the pages draw again when it changes. A controller button while waiting ends the wait (the key stays).
    - **Front end and multiplayer** (`graw_pc_menu.cpp`): A on a key row starts the capture. The rows draw again
      after the input pump each frame (`sub_82132C90` front end / `sub_82136178` multiplayer: a loop over the
      frame's pad event records, 0x14 bytes each, down to `sub_8211E178`, the key down / up handler; found from
      the key-down call chains of runs key1 / mkey1).
      The up of a key whose down the listeners never got is not passed on.
    - **Campaign** (`graw_campaign_hooks.cpp`): a pick of a key row starts the capture; the menus' pad poll
      (`sub_8216E7B0`) draws the page again when the capture ends. Proof ckey1 (tests/input/camp_pc_keys.txt):
      "Fire: Press a key (Esc: keep)", key T: "Fire: T *", Yes: applied, Escape kept, B ends the wait.
    - **B Back:** the main menu's button bar is `sub_82170BC8(menu)` (bar *(0x8281A080), area *(menu+0x20): clear
      `sub_82175670` + `sub_82175658`, then `sub_82175720(bar, area, slot, text, primary, 1)`, slot 1 A "Accept"
      0x057001A3). On PC pages a hook adds slot 0 B "Back" (text 0x057001A5, as the game's own pages: 20 such
      calls in the front end); leaving runs the bar again without it. The game also runs it when the menu comes
      back on top (after a popup), so Back stays. The multiplayer Start Menu and the campaign show B Back already.
    - **Tried and wrong:** per-frame points that are not: the main menu's update `sub_82171238` (key1) and the
      key dispatch's caller `sub_822C9120` / `sub_822C9700` (key2, mkey2: called only for an event); the row kept
      "Press a key" until the next key.
    - Proofs (with the offline-shaders merge, NOTES 46): key3 (tests/input/fe_pc_keys.txt): "Move back: Press a
      key (Esc: keep)", key T: "Move back: T *" on the next frame, Yes: applied (`keybind_lstick_down -> T`), Escape
      kept, controller B ended the wait and stayed on Controls; bar "B Back / A Accept" on the PC pages, "A Accept"
      after. mkey3 (tests/input/mp_pause_pc_keys.txt, Start Menu in a match): the same. The input pump runs 60
      times a second (`graw_log_menu_rows`: a line every 600 calls).
46. **SDK offline-shaders merged into `graw` (2026-12-19, coordinator's night list item 3).** Merge 79fba1e5 of the
    fork's `offline-shaders` 8876a455 (4048f909 pixel shader branches, 432b1fac 64 vertex fetches, c5e722c1
    `vulkan_offline_lto_background` (off; AMD), 6306a9e6 29-bit fetch addresses; c98b69de / 354d0e23 were in already).
    One conflict, `spirv_translator.cpp` StartFragment: offline-shaders replaced the interpolator copy loop; GRAW's
    `draw_resolution_guest_center_ps` offset (value + ddx * offset_x + ddy * offset_y, NOTES 35) is now in the new
    loop, right after each interpolator's load, ahead of the new "inputs past the vertex shader's are zero" block.
    Proofs: key3 / ckey1 / mkey3 (NOTES 45) ran on it; cold shaders cold3_train (NOTES 48): Training as before.
47. **Performance overlay in GRAW's style (2026-12-19, night list item 5).** SDK `graw`: perf-overlay 5848bb4e
    (achievement pop-ups and list off, `achievement_overlays`) and a9128003 (the overlay: Off / Basic / Advanced,
    F2) cherry-picked clean (978ab518, 58387f0b). GRAW's part: `src/graw_perf_overlay.cpp`, in all three programs.
    - **Row:** PC SETTINGS > Display has "Performance overlay: Off / Basic / Advanced" (the SDK's row; po_fe169).
    - **Theme** (the HUD's ammunition / stance boxes, sampled from cold1_miss m110 and the front end's frame): box
      dark teal 101C1E at 75%, edge 5DB0AC 2 px, square corners; values cream F8F8D8, labels cyan 79FAF4; graph
      cyan; slow frames the menus' highlight orange F0A030. Text 26 / 20 px of 1080 lines.
    - **HUD map** (fractions of the game's picture, measured on 1280x720 snaps; the SDK maps them onto the output,
      letterbox / pillarbox included). Play, both engines: stance and health 0.065-0.175 x 0.795-0.895, ammunition
      0.815-0.935 x 0.795-0.895, Cross-Com icon 0.09-0.15 x 0.16-0.25, objective / tutorial text 0.27-0.72 x
      0.18-0.32, subtitles 0.10-0.90 x 0.87-0.96; multiplayer adds the drone view 0.12-0.30 x 0.12-0.37, the timer
      0.785-0.845 x 0.165-0.215, objective messages 0.68-0.925 x 0.42-0.50; the pause / Start Menu panels 0.24-0.77
      x 0.04-0.89 and the campaign pause frame's right edge (x 0.858). Menus (front end): the panel 0.135-0.865 x
      0.075-0.935 and its crosshair badge 0.08-0.20 x 0-0.23. Loading: 0.13-0.935 x 0.095-0.985. The thin frame
      round the play picture is decoration, not an area. Screen kind per program (front end: menus; campaign and
      multiplayer: play); `graw_overlay_screen` forces one for tests.
    - **Default corner: top right.** Free in play in both engines, beside the pause panels and in the menus.
      Pictures (`--present_capture_interval_ms`, `--perf_overlay_show_hud_areas=true`, RTX 4090): po_c169 (Training,
      1920x1080, Advanced): the column top right, clear of every area; the campaign pause frame's right edge
      touched it, so that edge (x 0.852-0.863) is an area now, the text a little smaller (26 / 20 px), margin 10 px, graph
      160 px. po_c219 (21:9) and po_c1610 (16:10) pictures were taken stretched (NOTES 50); at 16:10 the column went
      top left (clear of the HUD) before that narrowing. After it: po_mp169 (match, 1920x1080, Advanced): the column
      top right, clear of the timer and every area; po_csmall (960x540, Basic): "60 FPS" top right, in play and beside
      the pause frame; po_fe329 (2560x720, picture kept 16:9): the column in the right-hand bar. po_fe169 (main menu, Display page): no
      room for the column beside the panel, so the overlay's one-line layout runs along the top edge, clear of it.
    - **Font:** the game's is IKE01b (made from IKEc.ttf, not on the disc). Front end and multiplayer: data/magma.glb,
      "Magma Font" objects "IKE01b Regular 25 / 38 / 48" (at 0x4D982B, 0x4E81B6, 0x4F8851; 60-67 KB each, about 300
      bytes a glyph: bit-packed outlines quantised per size, not bitmaps). Campaign: Yeti.big (25 / 36 / 38 / 48,
      and UbisoftTitleTwo Bold 56). Not decoded yet: the loader is the front end's MAGMA font reader (find it from
      the "Magma Font" string's reader in default.xex: `sub_826629A0` returns that type name, in the method table at
      0x82074B5C next to `sub_82661698` / `sub_8265AD48`, the likely reader). Until then the overlay uses its plain font.
48. **First multiplayer match load on a cold driver (2026-12-19, night list item 6).** The load held one frame for
    18 s (cold1_mp): the 67 shaders the multiplayer program compiles from HLSL for the map each got 18 pipeline
    libraries (none, all and 7 centre masks, each with and without the early-depth hint). Its draws use none / all
    and mask 1 only, I read from offmp1 (NOTES 38). `graw_mp_centroid_patterns` (test switch, set before the
    shader prep in graw_app.h): the multiplayer program's own centre mask list.
    - **Tried and wrong: "1" for multiplayer** (cold3_mp, `tools/proof_cold.ps1 -Prefix cold3 -Only train,mp` on
      both run slots, frozen build work\bin\mpc1, RTX 4090): the start's prep 816 libraries in 8.9 s (was 1,868 in
      22 s), the match load's held frame 9.1 s (was 17.5 s), but 50 pixel shader libraries were then built while
      playing, centre masks 3 (18), F (23), 1F (5), 7, 1 (offmp1 only showed the one mask missing from the list then),
      with frames of 320, 136, 101 and 101 ms in the match (cold1_mp had none). A longer load once is better than
      stutters in a match, so the default stayed the config's list then. Dropping only 7F and FF (never
      seen in multiplayer) would save 2 of 9 masks, about 4 s; not tried.
    - **Fixed: "1" plus the SDK's stored centre masks** (offline-shaders 05aba247, `vulkan_offline_stored_centroid_
      masks`, default on: each pixel shader also gets a library for every mixed mask its stored pipelines had,
      and the shaders the game makes at the map load get them too). cold4_mp (`proof_cold.ps1 -Prefix cold4 -Only
      mp -Extra @('--graw_mp_centroid_patterns=1')`, both run slots, frozen build mpc1 with SDK 54f87b1e, RTX
      4090, 12:48): the start's prep 976 libraries / 154 shaders in 11.6 s; after START the match load's longest
      frame is 365 ms (was 17.5 s with all masks, 9.1 s with "1" before the stored masks); the last library is
      built at 12:49:29, still on the loading screen; in play nothing is built and the worst frame is ~31 ms.
      The few libraries built at the front end are as before (7 small fragment ones). So the switch's default is
      now "1" (empty = the old list). One run; the owner's own first match on a fresh driver is the real check.
    - Same run, Training (cold3_train, merge proof, NOTES 46): 7 small fragment shader libraries at the title
      (94 ms), 0 waits, worst frame 134 ms: as cold1 / quiet1.
49. **Input C, night list item 4 (2026-12-19): keys as GRIN, leads for the mouse camera.**
    - Keys (d80bc73): Action (Y) on X only, RB on G only; Q / E (GRIN's peek left / right) free until a peek exists
      (owner's choice for GRAW 2, the same here). docs/CONTROLS.md.
    - **Campaign pad path** (for the raw mouse camera; as GRAW 2's PLAN 7.3 in the other YETI build):
      `sub_824069B8` calls XamInputGetState; its caller `sub_8213E0D0` hands the state to `sub_8213E558(device,
      state)`, which turns it into control objects (the device's list at +12): buttons through `sub_8212C3A8`
      (byte +16 = down), triggers (state+6 / +7) through `sub_8212C588`, the four stick axes (state+8 / +10 / +12 /
      +14: LX, LY, RX, RY) scaled by the float at 0x8209ADF0 through `sub_8212C4C8(control, value)`.
    - `tools/yawscan.py` (GRAW 2's memory scan, read-only, plus yaw fitted as a wrapped angle or a cos / sin pair)
      and `tests/input/camp_yaw_scan.txt` (Training, GRAW 2's right-stick steps): run `yawscan1` (frozen build
      work\bin\mpc1, RTX 4090, one slot; output work\yawscan1.txt, track in work\yawscan1\track.npz).
    - **yawscan1 result.** The least-squares fit to unit steps finds nothing (best yaw error 0.23): the campaign's
      turn speeds up while the stick is held (full stick for 0.8 s turned about 80 degrees, half stick about 4), so
      the steps are not in proportion. Matching by pattern instead (changed only on the move steps, with their
      signs; unchanged on the still ones) gives a static block in the image's data:
      - **0x826514A8: camera pitch** in radians (0, -0.0286 after "look up", ..., -0.2266; negative = up), mirrored
        at 0x926514A8; 0x826514AC follows it (pitch with the turn's lag).
      - **0x826514A4: sin of the yaw** (-0.0008, -0.074 after half right, -0.994 after full right, back to -0.006
        after full left); its cos at 0x826514A0 moved under the scan's 0.005 threshold in the first steps, so it was
        not tracked. 0x826514B8 / BC / C0: the camera's position (-97.9, 10.4, -2.0), swinging with the turn.
      - Readers: `sub_823A8108` copies 12 words from 0x826514A0 and normalises the two 3-vectors at +0 and +12
        (`sub_8240EEB0`); `sub_823A8A78` reads +24..+44. The object is a singleton at 0x82651480 (getter
        `sub_8239F640`), in code that returns E_FAIL (0x80004005): most likely the **sound listener** (front,
        top, position, velocity), set from the camera each frame. So +8 is the front vector's height (close to
        the pitch angle while small) and +4 its side part. Useful as a camera mirror for checking a mouse turn;
        the writer of the listener leads back to the camera.
      - **cam1 (graw_log_camera, Training):** the listener is set once a frame by the sound update, chain
        `sub_823969A0` (slot +92 of the sound device whose table starts at 0x820047F0) <- `sub_82390838`
        <- `sub_82384200` <- `sub_821DBC48` <- the main loop `sub_822453E4`, from a matrix in the heap at
        0x7036F4B0: position (-97.9, 10.4, 2.0) at +0, front at +24 (1, 0, 0 facing ahead; 0.118, -0.993 after
        the full right turn), and a second axis at +36. So the sound engine keeps its own copy; the game hands
        it the camera earlier in the frame. Not followed further tonight.
      - Next: the writer of 0x826514A0..AC (a write watch or the stores near the 0x82650000 + 0x14A0 base), then the player's
        yaw / pitch it reads; `TakeMouseLook` deltas go there (mnk_mouse_to_stick=false). GRAW 2's scan found pitch
        the same way (step -2.0195, exact) and no linear yaw either: its yaw is probably also kept as a direction.
    - Not started: mouse in the game's menus, key names in the prompts.
50. **Ultra-wide, first step (2026-12-19, night list item 7): the 16:9 picture keeps its shape.**
    - **Measured** (uw_c219 Training, uw_mp219 match; a 2520x1080 window set with `window_width` / `window_height`,
      RTX 4090): the SDK gave the game a video mode of the window's size, but both engines draw 1280x720 whatever the
      mode says (frame stats "frontbuffer 1280x720"), and the presenter showed that frame at the mode's shape:
      stretched 1.31x across the window (the pause menu's round badge an ellipse, the soldier wide). The same with
      a 1920x1200 window (po_c1610: stretched taller, no bars). `video_mode_follows_window = false` in the config
      did nothing then: GRAW's SDK did not have that switch.
    - **Now:** SDK `graw` a2f2f5e3 = Top Spin 3's 215a7f06 (`video_mode_follows_window`, default true as before;
      false keeps the guest's mode at the resolution preset when a window size is set), and GRAW sets it false
      (config, comment there). The presenter then letterboxes / pillarboxes the 16:9 picture (its 16:9 mode against
      the window's shape); HUD, menus and movies stay in their 16:9 places. A borderless window at the display's
      size without `window_width` already kept the preset's mode. Proof: po_fe329 (2560x720 window, front end,
      a2f2f5e3): the menu 16:9 in the middle with bars at the sides, its round badge round.
    - **Filling the sides (Hor+): not done, but both engines are built for it** (research runs proj1 / proj2,
      cam1 / cam2, 2026-12-19, frozen build work\bin\cam1, one slot):
      - **The projection, measured** from the vertex constants of one frame in play (`debug_log_draws_constants_vs`
        switched on by the input script's `set` after the level loads; tests/input/camp_proj.txt, mp_proj.txt):
        - campaign (YETI), c4-c7 of every 3D draw: x scale 1.42902, y scale 2.54048. y = 1 / tan(0.375): a fixed
          **vertical** FOV of 0.75 rad (43 degrees), and x = y / (16/9).
        - multiplayer (Red Storm), the world-view-projection c0-c3: x rows' length 1.0408, y 1.8503 (vertical FOV
          56.8 degrees), again x = y / (16/9).
        - Which side is fixed can't be told from one aspect (x = y / aspect either way); see af2 below. What is
          missing is where the 16/9 comes from. Neither image has 16/9 as a float. In the campaign,
          the cameras' 4/3 default at 0x8209B07C is not it: overwriting it with 1.7778 (`graw_camera_aspect_test`,
          cam2) changed nothing in play (same picture as cam1). Its readers `sub_8216D118` (field +80 x 4/3) and
          `sub_8225F060` sit on the draw path. In multiplayer the camera's constructor `sub_82347568` puts FOV
          pi/2 at +56, aspect 4/3 at +60, near +72, far +88 and the viewport 1279 x 719 at +100; the 16/9 must be
          set later (likely from the video mode or the viewport).
        - Next: read the camera object in memory during play (find its 0.75 / 1.7778 pair; `graw_dump` of the heap
          came out empty in proj1, cause not checked) and the code writing that field. Then: aspect field = the
          picture's aspect, `draw_resolution_scale_x_factor` = aspect / (16/9), as Top Spin 3 (its NOTES 31).
      - **Where the cameras keep it (af1 / af2, `graw_find_floats` after the level loads, frozen build ff1):**
        - multiplayer: camera blocks in the heap, e.g. 0x4088FECC: FOV pi/2, aspect 1.7778, 1, frustum at the near
          plane -0.0961 / +0.0961 / +0.0540 / -0.0540, near 0.1, far 150; others 0x404BD91C / 0x40892E9C (FOV
          0.7854, +-0.0621 / +-0.0349) and 0x408AFA8C (0.7854, +-0.0414 = 0.1 x tan(0.3927) exactly, far 1000).
          The height is the width / aspect, and for 0x408AFA8C the width is exactly near x tan(FOV / 2): the
          **horizontal** FOV is the fixed one (Vert-). The match view's projection pair (1.0408, 1.8503) sits next
          to its camera at 0x4088FF3C. So Hor+ there = the half-width times aspect / (16/9) with the height kept
          (or the FOV widened to match), and the aspect field set to the picture's.
        - campaign: no camera block with 0.75 next to 1.7778 (0 hits); the projection pair (1.42902, 2.54048) shows
          only in GPU-side copies at 0xBF0E.... (per draw). The camera object is still to find (try the pair 1.7778
          with 0.375 or 2.54048 alone in the 0x40000000 heap).
        - Next: the writer of the multiplayer camera's frustum (its object holds FOV at +0 of these blocks; the
          constructor `sub_82347568` sets FOV at +56 and aspect at +60, so these blocks are camera + 56).
      - **Multiplayer Hor+ test switch `graw_wide_aspect_test`** (off; src/graw_mp_hooks.cpp). `sub_823464B8`
        builds each camera's frustum and its projection (into camera+172, `bl 0x82687b10` inside the same call)
        from FOV +56, aspect +60, near +84, far +88: right = near x tan(FOV x 0.5) at +72, left = -right, top =
        right / aspect at +76, bottom = -top; the orthographic branch (camera +4 != 0) uses FOV x 0.5 directly.
        The hook widens the FOV for that call so the right edge moves k = aspect / (16/9) further and sets the
        aspect x k, so the top stays; both go back afterwards. It also sets `draw_resolution_scale_x_factor` = k
        and `present_display_aspect` = the shape (graw_app.h, multiplayer only).
        - wide_mp219 (2520x1080 window, 2.3704) / wide_mp329 (2560x720, 3.5556), frozen build wide1: the cameras
          log FOV 0.7854 -> 1.0092 / 1.3837 with the aspect 2.3704 / 3.5556. The guest frames (snaps, 1280x720)
          show the wider view squeezed into 16:9: at the same moment as uw_mp219's m061 the soldier is narrower
          and the steps at the left come into view. 
        - **wide_mp219b (same, with `show_fps_counter`), present_060064 (2520x1080): Hor+ works for the world.**
          The match fills the 21:9 window at its true shape (the round 45 road sign is round, the soldier not
          wide), with more street at both sides at the same height. The present captures need the UI pass: with
          no overlay drawn they wrote no files (wide_mp219 / wide_mp329).
        - Still to do before players get it: the 2D layer is stretched 1.33x (Setup Equipment panel, HUD boxes,
          text): `ui_squeeze_vs` with the multiplayer 2D shaders below, the HUD to the edges (`ui_wide_hud`), and a
          check that full-frame copies (0A6D1DD7767FDF27) aren't squeezed; menus and the front end; the campaign
          (its camera object not found); then an `aspect_ratio` row in PC SETTINGS > Display.
        - **Tried and wrong (wide_mp219c / wide_mp219d):** `ui_squeeze_vs` = 27F00887E8F880CC, C7147337F6BD3D1B,
          2E357E8C521A10E3 (and 0A6D1DD7767FDF27 in d), `ui_squeeze_x` 0.75, depth-off only. The world turned to
          colour noise in both, and the HUD kept its stretched width. So one of the first three is a full-screen
          pass (post-processing drawn with depth off), not the HUD, and the HUD's own shaders weren't in the list.
          Next: `debug_log_ui_extents` / the draw log over a whole frame with the HUD on, picking the draws
          smaller than the frame.
      - **The SDK side is in** (graw f9b8802e: Top Spin 3's squeeze / wide fill / wide HUD / picture draws, off).
      - **2D layer candidates for `ui_squeeze_vs`** (depth-off draws in play and the pause menu): campaign
        0A6D1DD7767FDF27 (point / rect lists, most HUD draws), 6A0F6433B6863B29 (strips), 8A2C9301B699EEB3,
        05F85CB74EC88B34, 54BAEAB9C0C06F2E, 3D13803548922527, 19A849A4014DDF87; multiplayer 0A6D1DD7767FDF27,
        27F00887E8F880CC, C7147337F6BD3D1B, 2E357E8C521A10E3. Not tried. The HUD's 1280x720 frame and safe
        frames are at 0x8209B1C0 (campaign).
51. **Day list (2026-12-19 from 13:05, ORDER.md "Day 2026-12-19"): stutters, mouse in menus, prompts.**
    - **Stutters, cold runs** (`proof_cold.ps1 -Prefix day1 -Extra @('--log_hitch_ms=25')`, both run slots, frozen
      build day1, RTX 4090): every frame over 25 ms with the CP thread's waits.
      - Training / missions (day1_train, day1_miss): play is 60 FPS; the frames over 25 ms are at the title (shader
        libraries made at the first frames, 38-50 ms), the mission load (no commands: the game loading, 25-56 ms
        frames; and 2-3 libraries built on the GPU thread at the load's end: 82-153 ms, one 7F-mask library of
        273 ms in day1_miss on the load) and a few in play: 34, 33.5, 33.7, 49.6, 26, 29.5 ms over 38 s of
        walking. Those play frames are not waits (wait_reg_mem ~14 ms, as normal frames' 7), so the CP thread was
        busy: the SDK's [hitch] line now splits that time (draws with their texture and pipeline time, copies;
        SDK f5d88f89) for the next run.
      - Front end (day1_fe): the start's shader prep takes 25.7 s and the main menu comes at ~26 s, before it is
        done: "A draw needed shader 0068332D8812026A before the background reached it", a 201 ms frame as the menu
        comes in (and 340 ms at the first frame of the boot logos).
      - Multiplayer (day1_mp, masks "1" + stored): worse than cold4_mp: at the map's first frame 4 more libraries
        (B5932EFE1579C399, 60E4A9CEFC76DE1B, 1DA0E82A5033F289 x2: the map's game-made shaders, mask F) were built on
        the GPU thread, one frame of 1415 ms, and a 328 ms one at START + 17 s. cold4 had only the 0DB7ADE1 one
        (365 ms): the background reached the others first there. A race, not the list; sent to the SDK shader
        session (prepare first what a screen is about to use).
      - **"1,F" for multiplayer: tried and wrong** (day2f_mp, cold, both slots, frozen build day3): the start's prep
        1148 libraries in 15.2 s (976 / 11.6 s with "1"), and the match load still built them (worst 1088 ms). The
        map's game-made shaders were all prepared in the background before the first match frame; what the draws
        then build are the **fragment libraries of particular pairs** (vs 60E4A9CE / ps 29171ADD, vs 1DA0E82A with
        ps C9437C62 and 2447DB28, vs 0DB7ADE1 / ps 915F2527): a game-made pixel shader's libraries don't serve it
        with a game-made vertex shader of another output mask (vs key low byte 3F / FF / 0F). An SDK fix (prepare
        each new game-made shader's pairs); sent to the shader session. Default stays "1".
      - **Warm Training with the work split** (day2_warmtrain, both slots, frozen build day3): play is 60 FPS; 3
        frames over 25 ms in the walk (34.3, 34.1, 50.1 ms). Their CP time: draws 3.6-6.0 ms (2249-2801 draws,
        textures 0.1-0.3, pipelines 0.0), copies 0.2-0.6, and the rest waiting for the game: wait_reg_mem 15 ms
        (normal frames 7) or no commands 28.9 ms. So these are the game's own CPU work running past a 60 Hz frame
        (GRAW runs at 30 on the console), not shaders or GPU work.
    - **Mouse in the menus** (`src/graw_menu_mouse.cpp`, switch `graw_menu_mouse`, on; GRAW 2's design through the
      SDK's keyboard-driver hooks, picked from Top Spin 3: 3a523a1f HoldButtons / TakeKey / KeyDown, 476f03ca
      KeyboardLastUsed): while a menu is up the cursor is free, LMB = A, RMB = B, the wheel = D-pad up / down,
      and LMB / RMB / the wheel give none of their play buttons. Esc stays START. Per program `graw::MenuShown()`:
      the front end always; the campaign while paused; multiplayer none yet.
      - **Campaign pause flag:** byte +0x146 of the game object *(0x828F179C): the native sub_820FCDD0 sets it as it
        starts a pause, sub_820E52F8 / sub_820E5320 act only while it is set, the menus' tick sub_821D68D8 skips
        the play-only updates while it is. pwatch1 (peeks): 0 in play (word +0x144 = 000000AB), 1 in the pause
        menu (000100AB), 0 after B. In the menus before a mission (New game, difficulty) it is 0 (another object
        then, word 00000005): those menus get no mouse yet.
      - Multiplayer: the Start Menu and lobby are Red Storm menus; the list's key handler runs on presses only, the
        input pump `sub_82132C90` hands out pad events (not followed). No signal yet, so the mouse stays as in play.
    - **Keyboard prompts, front end and multiplayer** (graw_pc_menu.cpp, the SDK's `input_prompts`: auto after a
      key or the mouse, or keyboard): the button bar `sub_821754D0` (front end) / `sub_82177790` (multiplayer)
      sets slot n's text in "A_navbar" (B_text, A_text, X_text, Y_text, R_text, TL_text, TR_text) and shows its
      picture (B_image ...) when the text is not empty (bit 7 of the picture's byte +24). With keyboard prompts
      the text gets the bound key in front, "[Enter] Accept", "[Backspace] Back" (menu keys of keybind_a / _b,
      else the first; names by the SDK's KeyLabel), and the picture is hidden. The bar is set as a page opens, so
      a change of device shows from the next page. The campaign's bars come from its MAGMA pages (no named
      objects in the program): not done.
    - **Mouse camera:** `graw_arm_pitch_watch` (test command): floats in the heap equal to asin of the listener's
      height (the camera's pitch angle; GRAW 2's NOTES 33 way). pwatch1: 24 candidates after one look up, the
      first armed (4096194C) was not the angle (a vector array; -0.3333 there, the pitch's limit is about -1/3);
      no writes logged. Now `find` after a look up and `track` after a look down keep only the floats that
      followed (pwatch2). pwatch1's watch-file path had spaces and was cut at the first (a 10-byte file F:\Xbox
      was written; delete it); test paths without spaces now.
      - **Tried and wrong (pwatch2, pwatch3):** no heap float follows the pitch as an angle (radians or degrees,
        either sign): pwatch3 had 1326 candidates after the look up and none after the look down. So the camera
        keeps no pitch angle (as GRAW 2's aim vectors: the camera turns a matrix or a direction).
      - **The listener's source** (pwatch3, `graw_arm_camera_watch 20`, frozen build day4; host addresses by
        llvm-symbolizer on the same code): the listener matrix +20 is written each frame by sub_823F2680 (a copy)
        < sub_82371608 < sub_82378490 < sub_82384200 (the frame's scene update) < sub_821DBC48 < sub_821D6A80.
        sub_82371608 copies 12 bytes from +24 of the first entry of the list at 0x8264E568 (begin pointer at +4):
        that entry is the next lead for the camera (cwatch1: peeks and a watch on its +24, `graw_watch`, which takes
        `**P+O` like `graw_peek`).
      - **cwatch1** (frozen build day5): that entry (5D3E4EE0 in the run) is the scene's camera: position at +0,
        forward at +0x18 (a look up of 13 degrees: z 0.227; a turn right: x 0.905, y -0.360), right at +0x24, up at
        +0x30. The camera's update sub_82374178 asks its controller through four virtual calls for +0, +12, the
        forward (+24) and +36 and makes the right vector from them; the forward call is sub_822513C0, which copies
        +16 of the object at +16 of the first entry of the array at +0x1C of *(0x828F1804) (the player).
      - **vwatch1** (frozen build day6, path form `828F1804>1C>0>10>10` in graw_peek / graw_watch): that object
        (424F3F90) is a 3x4 matrix (right, forward at +0x10, up, position at +0x30). Its writer is sub_8222D818 <
        sub_8222ADF0 < sub_8222AD60 (recursive: parents first) < sub_822451D0: a scene node's world matrix, made
        from the parent's and a 64-byte entry of a pose array (index at node +20): the camera hangs on a bone of
        the soldier's skeleton, so the look is in the soldier's aim (animation) state, which needn't be an angle.
        Next (ascan1): `graw_affine_scan`, the heap floats that follow the pitch on a line through five looks
        (any scale and offset).
      - **The pitch, found** (ascan1, frozen build day9; again in aim1, day10): one float follows the camera's
        pitch exactly through five looks, **in radians, up positive, 0 at level** (1.0000 per radian): 424F486C in
        ascan1, 424F487C in aim1. 103 thousand floats changed after the first look, 65 / 48 stayed on the line
        after the second, 1 after the third. Its writer (write watch) is the YETI script interpreter
        sub_820D5FC8 (< the script runner sub_820CA318 < sub_820D7890): **the aim is game script**, which keeps
        the pitch in a script object's field. (pwatch3 missed it: its track step compared one frame's listener
        against the field while the look was still easing.)
      - Where it sits (aim1 peeks): the player's entity `828F1804>1C>0` (424F4590) > +0x24 > +4 > +0x28 = an aim
        block (424F47B0: 1.5, the aim's 3x4 matrix, 0.1, 2100, 250, ...) whose +0xCC is the pitch; just before it
        -1.46 and 0.21 twice (perhaps the pitch's limits) and 0.3454 / -0.2763. Path in the tools:
        `828F1804>1C>0>24>4>28>CC`.
      - aim1's write test and yaw search did nothing: input scripts cut a `set` value at its first space
        ("add 0.3" arrived as "add"); graw_affine_scan now takes `start:yaw`, `add:0.3`, `arm:1` (aim2).
      - **aim2** (frozen build day12): the path gives the aim block (425CED80) and the scan the same pitch at its
        +0xCC. **Tried and wrong: writing the pitch there** (+0.3, then -0.3): the view didn't move (snaps
        aim_pitch_before / added / later) and the field was back at 0.18 later: it is worked out each frame from
        the aim's real state. **No linear yaw** (`start:yaw`: 86 floats after two turns, none after the third):
        the yaw lives in a direction, not an angle; the block's matrix at +8 (right, forward at +0x18, up) turned
        with the view. Next (amat1): turn that matrix (`graw_rotate_z`) and watch who writes it.
      - The menu input lists *(0x8264BA54) + 0x1F0..0x210 (vectors) hold 4 entries at the title menu and 8 in
        play: no menu signal there either.
      - **amat1** (frozen build day14, the same exe): **tried and wrong: turning the aim block's matrix** by 0.5
        rad (`graw_rotate_z 828F1804>1C>0>24>4>28>8,3,10,0.5`): the view didn't move (am_before / am_turned /
        am_later the same) and the next peek had it back. Its write watch: every frame from the YETI
        interpreter sub_820D5FC8 < sub_820CA318 < sub_820D7890, the same as the pitch: the block is the
        script's output. The aim's own state is held somewhere the script reads (not found yet).
      - **amat1's title peeks: the player list *(0x828F1804) has no player at +0x1C at the title** (0; in play
        40A18900): `graw::MenuShown` now counts that as a menu (the title has a 3D scene, so the listener test
        alone missed it). **ymenu1 (frozen build day15): works** - at the title menu the wheel moved the
        highlight up three times to New game (snap ym_new_game), a left click opened Difficulty selection and a
        left click on Normal started Training (ym_difficulty, ym_play); the log goes "menu (cursor free)" at the
        title, then "play" in the mission.
      - graw_affine_scan now also reads doubles and looks in the program's own data (0x82...) and the physical
        heap (0xA0000000..), and takes a turn past +-pi or +-180 as going on; ymenu1 searches the yaw again.
      - **Campaign Hor+, projw1** (frozen build day16, the same exe; `graw_find_floats ...,64,n` arms the SDK's
        write watch with the value found, so only writes that leave 1.42902 there are logged): the projection
        reaches the GPU's ring from sub_824D8C38 (copies the D3D device's dirty shadow vertex constants: ring r3,
        mask r4, first register r5, shadow r6) < sub_824D9E98 < sub_824C4E38 (a draw) < the renderer's
        sub_821879B8 / sub_82189C70 < sub_82180A68 / sub_82189948 < sub_82181C08 / sub_821A5110 < sub_8217FF90 <
        sub_821F3680. Next (vsw1): `graw_find_vs_shadow` finds the projection in the shadow at a draw and watches
        who writes it there (the SetVertexShaderConstantF caller, from the game's camera code).
      - **vsw2** (frozen build day23): sub_824D8C38's shadows are 40024100 (vertex, first register 0x4000) and
        40025100 (pixel, 0x4400), whole-file masks first, then per draw (e.g. E000001C00000001: registers 0-11,
        108-119, 252-255); but in 34000 copies the projection pair was never in the vertex shadow, and from
        BF200000 up the pair shows only in more ring copies (each after a row ending 0 0 0 1: c4 follows a
        world-view row block). Next (vsw3): log what c0-c11 of the shadow hold at the copies.
      - **vsw3** (frozen build day26): the projection is in the vertex shadow: c4 = (1.429, 0, 0, 0), c5 =
        (0, 0, 2.54, 0), c6 = (0, 1, 0, -0.1), c7 = (0, 1, 0, 0) (the y scale on z: the game's z is up), after
        c0-c2 = the view's rows; the 2D pages use c4 = c5.z = 0.0035-0.094 (orthographic). vsw2 missed it by
        looking for the y scale at c5.y. Next (vsw4): the same finder at c5.z, and its writer.
      - **Campaign keyboard prompts, pfind1** (frozen build day19, title menu, `graw_find_wide`, which now logs
        the bytes around each hit): the prompt words are in a little-endian UTF-16 table in the heap ("...Back,
        Select, Accept, Ca(ncel)" at 4000EAF0; other tables hold "Select weapon", "Select teammate", "Back to
        menu"); the pages' widgets hold their own big-endian copy inline after a 16-byte header (5D428E30
        "Select", 5D4297C0, 5D429AF0; 5D4588D0 "Select Weapon"). Next (prw1): a read watch on the table's
        "Select" while Difficulty selection opens, for the code that copies a word into a page.
      - **prw1** (frozen build day22): only our own search read that table; opening Difficulty selection read
        nothing there. The pages' copies are at the same places at the title and on Difficulty selection (every
        page is loaded at once, its words from the page data), each pointed to by its widget (5D428DF4 ->
        5D428E30). Next (ppoke1): those copies overwritten in place by a word of the same length (`graw_poke_text`):
        which bar changes, and is the new text drawn?
      - **ppoke1** (frozen build day25): **the bar draws its text live**: "Select" at 5D428E30 overwritten with
        AAAAAA showed at once on the title's bar (A AAAAAA) and stayed on Difficulty selection (one bar for the
        pages). The text object at 5D428DE0: +0x14 the characters' address, +0x24 the length (6), +0x28 the room
        (15), the characters big-endian after a 16-byte header (00030008 02011000 40000180 40000180); the other two
        copies (5D4297C0, 5D429AF0) are little-endian and not this bar. "[Enter] Select" (14) fits the room. Next
        (pdraw1): a read watch on those characters, for the code that draws a widget's text (swap the words
        there, not in the game's objects).
      - **ymenu1's yaw search** (636 MB, turns of about 0.2 rad): after 5 looks 178 places; the ones that follow
        the yaw one for one are 6 floats at 5E37F76C.. (x -0.996, at level +0.046; pairs 0x30 apart) and one on a
        stack (7018ED60); others are big numbers (14000-71000, x 355-800: not angles) and GPU memory. Next
        (yaww1): bigger turns against the angle, its sine and cosine (a direction or quaternion), and a write of
        +0.4 rad to each one-for-one float (`graw_affine_scan addfit:0.4`).
      - **yaww2** (frozen build day18b, turns up to 0.56 rad; yaww1 lost its time to a 65 s cold pipeline prep):
        **no float follows the yaw as an angle** (addfit wrote 0); all that follow it are cosines and sines side by
        side (x = cos, y = sin, or their negatives: the rows of yaw matrices, e.g. 41DE78D8 / 41DE7904,
        424E8010, 424F44D0, 4023E0D0 / 4023E0E0), plus the 5E37F7xx-like ones of ymenu1 gone at bigger turns
        (sines). So the game keeps the turn as an orientation, not an angle. Next (yrot1): turn every such pair by
        0.4 rad (`rotfit:0.4`), then halves (`rotfit:0.4:0:8`): does the view follow and keep it? In parallel,
        scurve1 measures the right stick's turn rate at each deflection (`graw_log_look`), for a mouse camera
        made of exact per-frame stick values if no state can be written.
      - **scurve1** (frozen build day21, `graw_log_look`, 1.2 s holds): right on the stick turns the yaw down
        (atan2 of the listener's front). Up to 0.3 nothing (dead zone); 0.5: 0.10 rad/s; 0.7: 0.26; 0.85: 0.43;
        1.0 ramps up while held (0.3 rad/s at first, 3 rad/s after 1.2 s: 2.54 rad in all); stops within about
        0.1 s after release; a 100 ms tap at 1.0: 0.09 rad. Pitch: 0.5 for 0.6 s: 0.035 rad; 1.0 for 0.4 s: 0.334 rad
        either way (0.26 of it in the first 0.4 s, the rest coasting). **So the stick can't carry a mouse**: below full the
        fastest turn is under 0.5 rad/s, and full is a ramp, not a speed; the mouse camera has to write the
        orientation itself.
      - **Tried and wrong (yrot1, frozen build day24): turning every cos / sin pair** that follows the yaw (25
        pairs: the listener 826514A0, the scene camera 5D3E4E98.., the aim block 424F4520.., stacks) by 0.4 rad:
        the next frame had the yaw back where it was (-0.4643 against -0.4649 before). The turn is held
        elsewhere. Next (yrot2): the search with whole numbers too (32-bit, 16-bit binary angles), half-angle pairs
        (a quaternion's z, w) turned by `rotfit`, and `addfit` on whole-number angles.
      - **yrot2** (frozen build day27): after 4 looks 545 places, the first 80 logged: no 32-bit or 16-bit
        whole-number angle, no half-angle value; only the cos / sin rows again and single sines at x 1.0017
        (40126584.., 424E8940.., 424F0ED0..: perhaps the soldier's body, trailing the aim). Next: the code that
        reads the right stick (sread1), the way in to where the turn is added.
      - **sread1** (frozen build day28, `graw_affine_scan start:at:0.5` / `step:at:<v>` against the held
        deflection, then `armrw`): the pad layer keeps the right stick's x at 407E4D90 as (x - 0.07) / 0.93; the
        script's own copies at 424ED270 / 424ED27C / 424ED284 (+-) as (x - 0.35) / 0.64 (the dead zone seen in
        scurve1). Readers of the pad value: sub_8212C4C8 / sub_8212C110 (the pad layer, < sub_8213E558 <
        sub_8213E0D0 < sub_821D5C98) and **sub_820DC230 called as a script native** (< sub_820D80F0 <
        sub_820D7890): `GetInput(action r3)` returns the action's float in f1 (its source's +16). The script then
        applies the dead zone and the turn. Next (iscale1): `graw_log_inputs` (the action ids) and
        `graw_input_scale_test` (values past 1: a faster turn without the ramp?).
      - **iscale1** (frozen build day31): values past 1 do turn faster (0.46 -> 0.115 rad in 1.2 s, 1.39 -> 2.5,
        9.25 -> 3.6), but the rate always ramps from ~1 rad/s up to its top over ~1.2 s and eases out over
        ~0.15 s; a 100 ms tap at 9.25 turns 0.09 rad. A mouse fed in as the stick would feel slow and floaty.
        The action is r4 (r3 = the pad, 0). Next (tnat1): the natives called while turning, for the one given the
        frame's turn.
      - **pdraw1** (frozen build day29, read watch on the title bar's characters): every text is drawn through
        sub_82171228(text object r3, characters r4) (wcslen sub_823EC7B8, then sub_82171490), from
        sub_823574C0 < sub_821BA1A8 each frame. Hooked: `graw_campaign_key_prompts` puts "[Enter] Select",
        "[Backspace] Back" (Accept / Continue / Cancel too) in place of the whole word when the SDK's prompts are
        the keyboard's. Check: axkp1.
      - **vsw4** (frozen build day30): the projection reaches the shadow's c4 through SetVertexShaderConstantF
        sub_824C8788 from sub_82181730 (the view's upload: 4 registers from view+332, 4 from view+524 = a
        transposed copy of what sub_8212B3B0 builds from view+460 and view+12, 3 from the view's rows),
        < sub_82181C08 / sub_82180A68 < sub_8217FF90. Hooked for the Hor+ test: with `graw_wide_aspect_test` the
        x scale (y scale / (16/9)) at view+332 / view+460 is narrowed for the upload only. Check: cwide1.
      - **axkp1** (frozen build day32, `--input_prompts=keyboard`): the title's bar read "[Backspace] Back [Enter]
        Select", but the B words ran into the A picture (the pictures stay where they are): Backspace is now
        written "Bksp". Actions: 0x10 / 0x11 the left stick's x / y, 0x12 / 0x13 the right stick's.
      - **cwide1** (frozen build day32, 2.3333): the narrowing at the upload widens the world (the soldier 0.75 as
        wide in the 16:9 snap, as it should be), but the objective's square is placed by the game's own
        projection, which still had 16:9, and its culling too. **vproj1** (frozen build day34, write watch on
        view+332): sub_821820C8 builds the view's projection: aspect = viewport width / height (u16 at view+604 /
        +606, kept at +588), and for a perspective view (view+8 != 1) sub_8212B1B0(out, vertical FOV f1, aspect
        f2, near f3, far f4) at view+140; +332 is a copy. Hor+ now gives that call the picture's shape for
        16:9 viewports only (the upload hack removed). Check: cwide2.
      - **tnat1** (frozen build day32, the natives while turning): only stick shaping shows (0x7E atan2 of the
        stick, 0x7D / 0x154 its curve, 0x74), no native given the yaw or the turn. The cos / sin pairs may be
        kept as tagged script values, 8 or more bytes apart, which rotfit did not try: now it tries 4, 8, 12 and
        16 bytes apart (yrot3).
      - **cwide2** (frozen build day35, 2.3333, the aspect at sub_8212B1B0): the same wider world as cwide1, and
        the objective's square sits where it did there, so the markers are placed on the GPU with the uploaded
        projection; the game's culling now has the wide view too. Hor+ for the world: works.
      - **yrot3** (frozen build day35): 43 pairs turned (25 side by side, 2 at +8, 16 at +12): the yaw is back the
        next frame (-0.065 -> -0.465). Next (ylook1): points b + R (cos, sin) with R > 1.5 (a look-at target)
        turned about their centre (`lookfit`).
      - **chud1** (frozen build day36, 2.3333 with the multiplayer HUD's squeeze): the campaign HUD is unchanged,
        so it is not drawn by C2BAA63F. Its depth-off draws: 0A6D1DD7 (ps 0, 640x360: 180), 6A0F6433 (many
        pixel shaders, small viewports: the radar / panels' render targets), 8A2C9301, 54BAEAB9, 3D138035,
        19A849A4, 163102E6. Next (chud2): every draw of two frames, depth test on too.
      - **chud2 / chud3** (frozen builds day38 / day40, every draw): with constants the log covers only the
        frame's first 600 draws (the 3D scene); without them, a whole frame (2300 draws) ends with the HUD:
        163102E6668FF616 (ps 3445071A / 25BED702, quad lists, depth on: the panels and text) and 753D38728FABC2AE
        (ps B92B8AA0, quad lists), then 0A6D1DD7 point lists. 163102E6's c0-c3 turn pixels into clip space
        (c0 = (1/640, 0, 0, -1), c1 = (0, -1/360, 0, 1)): the SDK's mode t. Next (chud4, present captures in a
        2520x1080 window): those squeezed with the HUD to the sides.
      - **ylook1** (frozen build day37, `lookfit`): no point pair with R > 1.5 follows the yaw (0 turned).
      - **yrot4 / yrot5** (frozen builds day39 / day41): the pairs also looked for in the physical heap (none
        there) and in the 4 KB heaps (3 at 92xxxxxx): 43 pairs turned, the yaw back the next frame again. All
        these turns were written from the input thread in the middle of a frame; next (yrot6): the same from
        the game's thread at its listener call (`graw_affine_scan game:<command>`).
      - **yrot6** (frozen build day43, the turn written from the game's thread at its listener call): 44 pairs
        turned; the listener shows -0.11, -0.51, then -0.91 again: copies down a chain, each a frame later, and
        the source is none of the pairs. **Where the mouse camera stands:** the aim's state is in no form these
        scans reach: no float, double, 32-bit or 16-bit angle; no cos / sin pair 4 to 16 bytes apart; no
        half-angle pair; no look-at point (virtual heaps, the program's data, physical memory, the 4 KB heaps;
        written from either thread). The script reads the stick through native 0x52 (sub_820DC230, actions 0x12
        / 0x13) and turns at its own rate: below full deflection steady, at most ~0.6 rad/s (scurve1, iscale1);
        at full (and past it) a ramp from ~1.1 to ~3.8 rad/s over 1.2 s, then ~0.15 s of ease-out. A mouse
        driven through that (a controller on the measured yaw) could not flick, so it would add little over the
        SDK's mouse-to-stick, which stays. Native 0x74 (sub_820DCE38) gives the player's +408 -> +72 (1.5), a
        per-player constant, perhaps the look speed. Left: the YETI script's own variables (its interpreter
        sub_820D5FC8 writes the aim block, amat1), which need the script's layout.
      - **chud4** (windowed): stopped at the SDK's save-name keyboard (headless runs skip it), so no play;
        windowed campaign scripts press START after New game. **chud5** (frozen build day44, 2520x1080, present
        captures; still on Difficulty): `ui_squeeze_vs` = 163102E6:t draws the menu pages at their own shape in
        the middle, the background picture still across the window; with 753D3872 too the background is squeezed
        as well (black sides): 753D3872 is the full-screen background, left alone. So 163102E6 draws the menus
        and the HUD. `graw_campaign_wide_hud` now sets 163102E6:t, depth on too, and turns `ui_wide_hud` on
        only in play (graw::MenuShown false, checked every 50 ms), so the menus keep their layout. Check: cwin1.
      - **cwin1 / cwin2** (frozen builds day45 / day46, 2520x1080, `--graw_wide_aspect_test=2.3333` only, present
        captures): in play the world is Hor+ at its true shape (the round sign round), the objective's square on
        its crate, and the HUD's panels and text at their own shape, centred in a 16:9 width. **The corners
        don't go to the sides yet:** with mode t (cwin1) the extents were read wrong (163102E6 keeps its row in
        c0: clip x = dot(c0, pos), which is the SDK's mode s); with mode s (cwin2) `ui_wide_hud` is switched on
        in play ("[graw] wide HUD: corners at the picture's sides (play)" in the log), yet the stance and ammo
        boxes are where they were. Next: `--debug_log_ui_extents=40` in play, to see whether the SDK reads the
        extents of 163102E6's draws at all (ReadUiExtents returning false leaves a draw centred).
      - SDK 6658bdaf: input scripts' `look DX DY` (raw mouse motion for TakeMouseLook) for the mouse camera's
        tests.
    - **Multiplayer menu signal, tried and wrong** (nprobe1, `graw_probe_navbars`): the visibility bit (+24 bit 7)
      of the button bars' "A_navbar" objects. The lobby's bar stays set on the match's Setup Equipment panel, a
      Start Menu bar is set in play before START and stays set after B closes the menu. The page areas' +24
      doesn't change either. So no signal there; multiplayer's menus keep the play binds.
    - **Campaign menus before a mission, tried and wrong** (cmouse1, frozen build day8): "300 ms without a scene
      camera" never fires there: the campaign's title menu draws a 3D scene (the soldier behind the menu), so
      the listener gets a camera every frame; the wheel and clicks did nothing. The game object *(0x828F179C) is
      another object there (4029D280, word +0x148 = 5; in play 41D85000, 0x3F): a possible signal, not checked.
      The no-camera test stays (loading screens) but isn't the menus' signal.
    - **Campaign Hor+:** the projection isn't kept in the heap: the 40 places holding its x and y scales together
      (1.429 / 2.5405, graw_find_floats) are all in the GPU's command memory (BF0xxxxx), rewritten each frame by
      the draws' constant uploads (pwatch3's watch on the first: memcpy-like writers sub_8237EAE8 / sub_823F1CF0,
      then other draws' data in the same ring). The 16:9 value isn't a constant in the program (0.75 at 0x8209B548
      is read by sub_8239D4A8, an angle helper, not the camera; it reads the sound listener's object through
      0x82651414). Next: the camera object above, whose FOV and
      aspect feed the projection.
    - **Multiplayer HUD at the edges** (hudlog1, all depth-off draws of frames 2628-2635 in a match): per frame
      about 64; the full-screen ones are the post-processing chain (vs 27F00887E8F880CC with ps AA33A002 (viewport
      32), 375C4940 (2), F0A3A258 / C8EFA680 (0.5), 19B2F8E1 / E15C64CE (160x90), 09586992 (640)), which is why
      squeezing 27F00887 turned the world to noise (wide_mp219c). Others: 0A6D1DD7767FDF27 with ps 0 (24, 640x360)
      and with ps 2E372EA28CC404B7 (24, point lists), C2BAA63F38182E9F / E2E92E827728FCF0 (quad lists),
      2E357E8C521A10E3 / 9567C79307ACC6F5.
      - wide_mp219e (2520x1080, aspect 2.3333, frozen build day4): `ui_squeeze_vs` = those three, x 0.7619,
        depth-off only. The HUD kept its width (the guest frames show the same panel); the diamond markers over the
        team moved and the pistol picture got a red tint. The extents log (80 draws) shows the HUD's panels and
        text are C2BAA63F (quads; text rows of 36 / 48 vertices, 20 units tall, in a 640-wide space; c12.x 0.707,
        c13.x 75), so its own draws must have the depth test on (skipped by depth-off only), and the depth-off
        ones are the markers in the world, which are already right in the Hor+ frame. Next (wide_mp219f):
        C2BAA63F with depth on too; the extents log now names the pixel shader and the depth state.
      - wide_mp219f (C2BAA63F, depth on too, frozen build day5): the extents log shows the HUD's draws are all
        depth on (ps 9567C79307ACC6F5 58, E2E92E827728FCF0 10, 46E16128D157D50B 7, 891FE2310533D068 5). Squeezed,
        but around a point far to the right (the panel slid into the right half): these draws are in the frame's
        own pixels (no viewport transform), so the host viewport is the guard band and its centre isn't the frame's.
      - **SDK 05fd8d06: `ui_squeeze_vs` mode r** squeezes about the render target's centre (pitch x the x scale /
        2). **wide_mp219g** (C2BAA63F with those four pixel shaders, `:r`, depth on too, frozen build day7): **the
        HUD keeps its shape at 21:9** (the presented picture: letters and the round grenade icon as at 16:9, the
        panel centred) over the Hor+ world; the team's diamond markers stay on the soldiers. Left: the HUD's frame
        and corner boxes stay in the middle 16:9 (`ui_wide_hud` needs where each draw lands: the shader's own
        transform, from `dump_shaders` in nprobe1).
      - C2BAA63F's code (nprobe1's dump): `oPos = position` (x y z 1 from the vertex buffer), colour and one
        texture coordinate: the positions are the frame's pixels; the draws' VTE control is 0x400 (no viewport
        scale or offset). **SDK 74b09748**: mode r places a draw for `ui_wide_hud` / `ui_wide_fill` by its x
        through the viewport scale and offset when enabled, in frame units, and moves it by frame half-widths.
      - **wide_mp219h (frozen build day11, the same with `ui_wide_hud`): the HUD's frame reaches the picture's
        sides**, the Drone box and the stance icon sit in the left corners, the ammo box and the clock on the
        right, the Setup Equipment panel stays in the middle; all at their own shape (present captures at 45, 75,
        80 s). The name markers stay on their soldiers.
      - **Now the default with a wide picture:** `graw_mp_wide_hud` (on; graw_app.h) sets those four SDK
        settings when `graw_wide_aspect_test` is on (x = (16/9) / the shape). **wide_mp219i** (frozen build
        day13, mp_tour with only `--graw_wide_aspect_test=2.3333`): the same picture as wide_mp219h (present
        captures at 50 and 75 s: the frame at the sides, the boxes in the corners, the round sign round). Still stretched: the Start Menu and other menus over the match, the lobby and the front end.
    - Font: GRAW's disc has no TrueType file (GRAW 2's media\Ike.ttf has no match here); IKE01b exists only as
      the packed glyphs in magma.glb / Yeti.big (records "41 <char>" or "9E <char>", a few bytes each: a packed
      stream). Decoding needs the MAGMA font reader; not started.

52. **RecompLauncher ready (2026-12-19 evening, _shared/RECOMPLAUNCHER-TASK.md; audit 2.4).** GRAW is otherwise paused.
    - `packaging/recomplauncher.json` has:
      - one `game` input (an ISO or a folder), `check.ids` 555307D5;
      - `start.program` graw.exe with `--graw_setup=false`;
      - `config` `{install}/graw.user.toml` with `game_path` game_data_root;
      - `saves`: `{data}/B13E07DFF9AB6772` and `{data}/555307D5/profile`, as a test user data folder holds them;
      - logs in `{install}/logs`, actions (saves, logs, clear the shader cache), `exit_codes` 0 = ok;
      - 17 settings rows, the PC SETTINGS pages' cvars with the shipped defaults.
      - No `dumps` (no Redump values yet).
      - `tools/check_manifest.py` (no jsonschema) passes it, and the docs' three example files. It catches a
        broken one.
    - The code (src/graw_launcher.cpp, graw_app.h, graw_install.cpp) acts only under `RECOMPLAUNCHER=1`:
      - `RECOMPLAUNCHER_DATA` is the user data root (it wins over portable.txt), and `{data}/cache` the cache.
      - The setup window installs in place: no program copy, no shortcuts.
      - `bigpicture` sets fullscreen. `RECOMPLAUNCHER_PAD` is the prompts' first family while input_prompts is auto.
      - **The session across the hand-over:** the SDK kills the process 10 s after a window close (its forced-exit
        watchdog), so waiting at exit can't work. Instead the first graw.exe, at the start of OnConfigurePaths
        (before the window and the runtime), starts the same command line as a child in a job of its own. It
        sets GRAW_LAUNCHER_CHAIN=1, which the child and its hand-overs inherit. Then it only waits for the job
        to empty, and exits with the last program's exit code. It writes no log.
    - `tools/package.ps1` makes `dist/graw-v0.1.0-windows-x64.zip`: 11 files, 42 MB, recomplauncher.json at the
      top, no player or game files. It warns when the local shader recipe is compiled in (owner's decision).
    - **rltest** (`tools/launcher_test.ps1`, the zip unpacked into work/rltest/install, the launcher's five
      variables):
      - hand-over run: graw.exe 32500 -> its child 27408 -> graw_campaign.exe 27072 at 31.8 s; the first one ended
        only after the campaign quit, with code 0;
      - player run: the settings file as the launcher writes it, the window closed after 45 s: both ended, 0;
      - new files only in `{data}` (icon, 3 shader cache files), `{install}/logs` (3 logs, none from the waiting
        program) and `{install}/graw.user.toml`; nothing in Documents, AppData\Local or AppData\Roaming.
    - Not done (owner): a release, the catalog, `dumps`, a run in the real launcher (Developer tools).

53. **Glitch sweep at defaults (2026-12-19 from 20:50, ORDER.md "Focus 20:40").** Frozen build sw1 (= 2f7bc45),
    warm shader store, 2x (a 1080p / 1440p player's first-start default), windowed 1920x1080 (16:9) and
    2520x1080 (21:9), present captures with the FPS counter (the captures need an overlay drawn), guest snaps
    every 3-4 s. Scripts: `tests/input/sweep_fe.txt`, `sweep_camp.txt`, `sweep_mp.txt`, `sweep_mp2.txt`.
    - **Front end** (sw169_fc, sw219_fc): Ubisoft logo movie, ESRB notice, title, main menu as on the console
      (ZetaMage 0:08-0:22). At 21:9 the menus are 16:9, centred.
    - **Campaign** (sw169_c, sw219_c): Campaign menu, the saving box, Difficulty, the load (black with the skull),
      Training's start and its first streets, the Cross-Com video (pilot), cover. At 21:9 the picture is 16:9 with
      black sides, as at defaults it should be (Hor+ is the test switch only). Only Training can be picked on a
      fresh profile (Missions lists Training only), and no save unlocks more: a later mission can't be reached
      by a script yet. The walk ended in cover at a crate (the script's walking is blind).
    - **Multiplayer** (sw169_mp2 Old Town 16:9, sw219_mp3 Wharf 21:9; sw169_mp / sw219_mp stayed on Setup Equipment:
      the scripts didn't press A, fixed): the lobby, Map selection, Setup Equipment, the match with the
      helicopter, walking and turning. Wharf is a night forest map (dark, as its preview).
    - Looked at and **not glitches**:
      - a cyan box without text right of the equipment panel: the objective box ("New Objective Added") fading in;
      - a bright cyan square at Training's start: the Cross-Com window opening, with the pilot a frame later;
      - red soft puffs in single snaps (sky, a wall edge), depth-clipped: the game's blood mist when the player is
        hit (to confirm in footage);
      - a wall near black (mean 35 of 255) with its texture: deep shadow;
      - the pistol slot tinted red on Setup Equipment: the game's own highlight.
    - **Found: none.** The HUD's old cyan block noise (PARITY) didn't show in the 4 runs.
    - `tests/input/mp_tour.txt` now presses A on Setup Equipment at 38 s. Before, the cold tours' "turning" in the
      match only moved the equipment rows, so the match itself was never played in them.
    - **Cold shader run at defaults (cold6, `tools/proof_cold.ps1 -Prefix cold6`, frozen build sw1 = SDK graw 7efeacb1,
      empty store and empty driver cache, both slots):**

      | Tour | Prepared at boot | Made while playing | Waits | Worst frames (ms) |
      |---|---|---|---|---|
      | Training | 1868 libs, 24.5 s | 18 | 0 | 62 at the campaign menu, 193.5 at Training's first frame |
      | Missions | 1868 libs, 24.7 s | 18 | 0 | 62 at the menu, 160.7 at the first frame, 83 in play |
      | Front end | 1868 libs, 24.8 s | 6 (66 ms) | 3 | 315 at boot, 192 at the title |
      | Multiplayer | 976 libs, 11.4 s | 21 (2011 ms) | 7 | 502 and 523 before the lobby, 1117 on the match's loading screen, 184 + 310 as play starts, 317 in play |

      - Campaign: pre-rasterization libraries for vs 3D778461 / 4174C674 / BBF18A9A / 7F2F85DF (gs 0 and 3 variants,
        33-83 ms each) and fragment libraries for 3445071A / 25BED702 / B92B8AA0 / 2E372EA2 (8-24 ms).
      - Multiplayer in play: fragment libraries for the shaders the game compiles from HLSL at the map load, with
        centroid / interpolator masks FFF0FFFF, 7FFC7FFF, 3FFC3FFF (CCC7B478, 8FC74FB2, AC934997, BE0D67AF,
        EDADD591: 169-302 ms each).
      - The fix is the SDK's boot prediction (its offline-shaders branch, 6c81b150 logs what was prepared against
        what was needed). The two branches conflict in spirv_translator_fetch.cpp and command_processor.cpp: asked
        the SDK session for its graw merge.
    - **SDK: offline-shaders merged into graw** (SDK 314021f8, its f4bdde02: the new switches all off, plus the
      6c81b150 logging). cold7 (fe + mp, same conditions as cold6): multiplayer 19 made while playing (1634 ms),
      worst frame 534.5 ms (was 1117), 7 waits; front end the same as cold6. The logging shows **"other
      libraries (0): none"** for every shader made in play (C9437C62, 29171ADD, 915F2527, 2447DB28, CCC7B478,
      BE0D67AF, EDADD591, E4F08314): boot prepared nothing for them at all, which fits the shaders the game
      compiles itself at the map load (an empty store can't hold them). Sent to the SDK session.
    - **Red puffs in the multiplayer match: the game's bullet tracers, not a glitch.** Soft red puffs on walls, a
      tree, the ground and the sky in play (sw169_mp2 m072 / m087 / m090 / m114, cold7_mp m061 / m076). The puff at
      73.5 s repeats in every run.
      - puff3 (`tests/input/mp_puff_hide.txt`): hiding the draws of ps 4C87F4617A57B22C (vs 2F287DFE81561E09,
        alpha blend) at that moment removes the puff, and it comes back when they're shown again.
      - puff2 (`tests/input/mp_puff_draws.txt`, every draw logged): those draws sample one texture,
        170B0000 128x64 DXT5, with or without a puff on screen (600-1600 draws per log file).
      - puff5 (`tests/input/mp_puff_atlas.txt`, `graw_dump B70B0000,4000`): that texture decodes cleanly (tiled,
        no byte swap) to an orange tracer streak, a bright line with a soft glow and alpha only on the line.
      - So the puffs are enemy tracers seen nearly end-on as they pass the camera (the player is under fire);
        the far ones are tracers aimed elsewhere. Not yet compared with console footage.
      - Tried and wrong: decoding that dump with an 8-in-16 swap (the usual DXT endianness) gives a magenta
        checkerboard. The data in memory is already in host order.

55. **Campaign keyboard prompts (keycaps) at 16:9 (2026-12-20 17:50-17:57).** Runs kp169 / kp219
    (	ests/input/camp_axes_prompts.txt), kp2 / kp3 / kp4 (	ests/input/camp_keycap_check.txt, new),
    graw_campaign with `--input_prompts=keyboard` and (needed for scripted New game) `--headless=true`.
    - **Title (Campaign menu)**: `[Bksp] Back   [Enter] Select` beside the game's red B / green A pictures;
      even gap between the two prompts, Bksp not touching the B picture, Enter not touching the A picture
      (kp169/kp2/kp4 `kp_title.png`).
    - **Difficulty selection**: `[Bksp] Back   [Enter] Select` the same, no overlap (kp4
      `kp_difficulty2.png`).
    - **Training HUD** (kp4 `ax_play.png`): no key prompt in the first objective frame (the tutorial
      subtitle "Your objective is designated by a yellow square..."); the HUD icons are the game's own.
    - The 21:9 window (kp219, `--window_width=2520 --window_height=1080`): the presenter keeps the 16:9
      picture pillarboxed (`video_mode_follows_window = false`, NOTES 50), the guest frame and the prompt
      bar are the 16:9 ones. Nothing to fix.
    - Note: a scripted campaign run without `--headless=true` goes black after New game (the save-name
      keyboard waits for a pad); kp169/kp2/kp3 hit this.

56. **Native Linux build on the Steam Deck (2026-12-20 18:13-18:18, deck.lock, ~/Projects/graw-native).**
    Package `tools/make_deck_package_linux.sh` (graw, graw_campaign, graw_mp, librexruntimerd.so,
    librexgpu-xenosrd.so, the three .toml, portable.txt, tests) + the extracted game in game/ (4.8 GB, pushed
    from the Windows game folder). On the Deck with DISPLAY=:0 LD_LIBRARY_PATH=$PWD:
    - graw boots: shader preparation logs (prepared shaders at boot on a cold cache), Vulkan on the Deck GPU,
      audio endpoint, main menu rows read; the first `to_menu.txt` run took >18 s before the title (cold
      preparation: t18_title black, t50-t60 the title screen "Press START", NOTE: title in `work/snaps/lin1`).
    - `to_menu.txt`: 60.0 fps, avg 16.67 ms, worst 17.0-17.1 ms, >33 ms 0, frontbuffer 1280x720 (snaps 1280x720).
    - Hand-over Linux path (fork + execv, tests/input/fe_to_mp.txt with --graw_launched_input_script=mp_watch.txt):
      graw reached the main menu, pressed A on Multiplayer, started graw_mp (logs/graw_mp_001.log, input script
      loaded, 33 events) and exited 0. Campaign hand-over uses the same StartNext path.
    - `graw_campaign` directly on the Deck (camp_keycap_check.txt, --headless=true, --input_prompts=keyboard):
      60.0 fps, avg 16.67 ms, worst 19.0 ms, >33 ms 0, 0 error lines; snaps in snaps/lin3 (Missions page with
      the Training thumbnail and [Bksp] Back  [Enter] Select; the cursor starts on Missions when the campaign
      program is started on its own, so the three UPs landed there instead of New game).
    - Still to check: campaign mission play on the Deck (Training load and in-mission frame times), the campaign
      hand-over in play, and the RecompLauncher manifest on Linux.

57. **2026-12-21 - GPU command optimizations committed, old settings overlay removed (SDK `graw` 885085ad, pushed):**
    - SDK (same code as Top Spin 3 / Knights Contract): `gpu_batch_type0_writes` and `gpu_fast_state_register_writes` default on; `gpu_skip_unchanged_fetch_constant_writes` now always invalidates vertex buffer residency for the written fetch-constant range (in-place dynamic vertex updates); `texture/cache.cpp` reads the team-profile debug cvar with `REXCVAR_GET` instead of a registry lookup on every candidate binding.
    - Main: removed the old SDK ImGui `LauncherDialog` / settings overlay hooks from `graw_app.h`, `graw_launcher.cpp`, `graw_pc_menu.*`, `graw_settings.*`, `graw_campaign_hooks.cpp`.
    - Smoke check `graw_dec22_smoke` (`tests/input/to_menu.txt`, 65 s, PC RTX 4090, binaries + DLL built 04:40): boots to the title, START/A through prompts, 0 errors. Binaries in `out/build/win-amd64-relwithdebinfo` and SDK `out/win-amd64` match; cold shader proof and 4K cost measurement vs the performance bar still to redo on this exact build.

58. **2026-12-21 - Direct mouse aim, both programs (written and read from the code; not run yet).** The mouse no longer
    imitates a stick: the camera's own turn gets an exact angle per mouse count (`graw_mouse_degrees`, 0.022 at
    sensitivity 1), with no dead zone, response curve, smoothing or pull.
    - **The YETI script format is decoded** (this is where the campaign's camera lives, and why the scans of NOTES 51
      never found it). `tools/yeti/`: `natives.py` (native index -> function, from the registration code), `dec.py <key>`
      (one script), `mod.py` (every module into `work/yeti/mods/`). An instruction is a u32 {u16 arg, u8 op (low 6
      bits), u8 flags}, little endian in Yeti.big, big endian in memory; a resource starts with the keys that fill the
      zero placeholders of its code. Resource types: 0x0905 states, 0x1865 functions, 0x3485 modules, 0x5925 variables.
      VM: + 0x24 the state's code, + 0x28 the function's, + 0x2C locals, + 0x30 object, + 0x38 module slot.
    - **Campaign chain:** pad script C40079B9 (dead zone 0.3, 8-way angle snapping) -> camera script C4006F35, state 05
      -> its function 0D (key C40071DD, angle, length): function 12 = response curve, assist slowdown and smoothing,
      giving rad/s in locals 48 (yaw) and 52 (pitch); function 14 = while aiming the crosshair moves first and the
      camera follows by a spring (function 11); then rate * frame time + the assist's pull (m494 / m498), the limits,
      and native 0x88, which drops turns under 0.001 rad.
    - **Campaign hook** (`src/graw_campaign_aim.cpp`, from the native call sub_820D80F0): in function 0D the mouse's
      angle / frame time is added to locals 48 / 52, the pull is zeroed, the aiming branch is skipped for that call, so
      the camera turns exactly by the angle and the game's own limits still hold. A deflected stick gets the stock
      aiming back. Function 0D is recognised by its code words, so another build of the disc just keeps the stick.
    - **Multiplayer** (native code): sub_824C4DF0 updates the local player; sub_8244BDF8(player, yaw rate) and
      sub_82447AD0(player, pitch rate) turn it by rate * dt (dt = *(0x82950D38) + 0xB8). The hook adds angle / dt and
      lifts the acceleration limit (player + 0x510 / + 0x514) for the call. The assist only slows the stick's rate,
      so the mouse is free of it. Two local players: the mouse stays with the pad emulation.
    - **Improvements over a plain mouse aim:** the same angle per count at every zoom, with "Sensitivity while aiming"
      (`graw_mouse_aim_ratio`) for those who want it slower; `mnk_click_aim` (SDK): the frame a click is played in gets
      only the movement up to the click, so the shot goes where the pointer was when it was clicked.
    - The mouse is taken at the moment the camera turns, once per drawn frame, so what remains is that frame's own CPU
      time. A second turn just before drawing is not written.
    - Switches: `graw_mouse_aim` (off = the stick, as before), `graw_mouse_aim_assist` (campaign, off),
      `graw_mouse_aim_ratio`, `graw_log_mouse_aim`. Rows on PC SETTINGS > Controls. Found on the way: the rows
      "Keyboard and mouse" and "Mouse camera" were never saved to the settings file; they are now.
    - **Tests to run:** (a) `run.ps1 -Exe graw_campaign -Script tests/input/camp_mouse_aim.txt -GameArgs --headless=true`,
      then `tools/aim_check.py <log>`: each step within 0.05 degrees of the wanted angle, also while aiming, and the
      stick still turns; again with `--frame_rate_unlocked=true`: the same angles. (b) `tests/input/mp_mouse.txt`, the
      logged yaw / pitch against the turns, up / down the right way round. (c) By hand: does the shot of a flick go
      where the crosshair was at the click (is it fired before or after the camera's turn in a frame)?

59. **2026-12-21 - Red Storm's menus read: the pointer on the rows, and multiplayer's in-match menu (not run yet).**
    - The in-match menu is the page "P_Pause_Menu", a singleton at *0x8281A330: + 0x52 shown (set by
      sub_821863B8(menu, show, pad), from the START handler sub_82122078), + 0x2C its page, + 0x34 the main list, + 0x30
      the options list, + 0x4E options shown. This is the signal NOTES 51 was missing.
    - Pages sit on a stack ("push page" sub_822C9A18, front end sub_822C9798). A list widget keeps its rows'
      rectangle, first row shown and chosen row; "choose row" sub_822CFA18 (front end sub_822CE4C0) is what the D-pad
      calls. Layout in `src/graw_rs_menu.h`.
    - So in the front end and in multiplayer the pointer now chooses the row it is on (only when it moved), a click
      beside the rows does nothing, and `MenuShown` answers for multiplayer: the in-match menu, or a page with a focus
      while no local player is being updated.
    - **Test to run:** `tests/input/mp_mouse.txt`: `[graw] menu list` lines (is the rectangle in 1280x720 screen
      units?), the snaps' chosen row against the pointer, look moves in play with no menu detected.

60. **2026-12-21 - "Unlocked" frame rate (not run yet), and the deadlock of NOTES 36 checked in the code.**
    - `frame_rate_unlocked` (SDK): no swap cap; the guest vblank at 240 Hz, its highest. Row "Unlocked" at the end of
      Frame rate, in PC SETTINGS and the launcher manifest. The front end stays at 240: it presents without waiting and
      would draw its menus thousands of times a second (`guest_swap_limit_when_unlocked`).
    - Real frames only: this SDK branch has no frame interpolation, so there was no smoothed row to remove.
    - **Per-frame constants in the campaign's scripts** (searched in all 8,605): they step by FrameTime nearly
      everywhere. The one that matters: the camera drops turns under 0.001 rad **a frame**, so at 240 FPS a stick below
      0.24 rad/s (of ~0.6 at full stick) wouldn't turn at all. `graw_high_fps_slow_turns` (on) lowers the limit with the
      frame time; 60 FPS and below are as they were. Left alone: a screen fade of 1/16 a frame (FC00046D) and the end of
      the breathing sway (0.4 a frame, C4006F35 function 1D), both just quicker. Native code not searched yet.
    - **The deadlock** (allocation holds the heap lock and waits for the global one, a release the other way round):
      in today's `xmemory.cpp` Alloc, AllocFixed and AllocRange of PhysicalHeap all let go of the heap lock before
      `InvalidateCommittedRange` takes the global one; Release, Decommit and Protect take global, then heap. No path is
      left that waits for the global lock while holding a heap lock (only the debug `scribble_heap` could, by a fault).
    - **Tests to run:** Training walk with `--frame_rate_unlocked=true` against 60: the same place at the same times
      (`tools/res_compare.py`), clean HUD (`tools/hud_garbage.py`), the frame rate reached; a slow stick (0.35) turning as
      fast at 240 as at 60; then 30 short starts for the
      deadlock (1 in 15 before) with `graw_dump_stacks_at_s`. Only after that can it become the PC default.

61. **2026-12-21 - The stock pause menus, mapped for the shared custom one (`_shared/PAUSE-MENU.md`; read, not run).**
    - **Campaign**, script 8F0089ED ("InGameMenu"), state 02 = play, state 03 = the main page. The rows post their key,
      function 24 reads it, state 03 acts; pop-up answers are handled in state 0C by kind (mB0), answer 0 = yes:

      | Row (key) | What it does |
      |---|---|
      | Statistics (E384BEBF) | page 2, state 04 |
      | Tips (5BB40145) | page 3, state 05 (plays the tips videos) |
      | Skip the training / Load last save (DAA5963E) | pop-up kind 10 in Training: 32032EF6.fn13 + fn1D (next mission); kind 3 elsewhere: fn16 (reload the save) |
      | Restart mission (2F431AA0) | pop-up kind 2: 32032EF6.fn15 (m278 = 1, then native 0x2D with 0x15) |
      | Options (188FC220) | page 5, state 08: ACEECBDE page 4 (controller layout and invert), 7991FB5F switches a sound channel on / off, 3209050E page 7 (a list, the profile's value 2), 70800964 page 6 (a slider, value 1), E4195721 asks for the save device |
      | Quit game (8BCDF569) | pop-up kind 1: fade 0.7 s, wait 600 ms, fn3E, 32032EF6.fn2D(1), fn24 (back to the Campaign menu) |

      Rows go grey by 32032EF6.fn27 / fn33 (no reload or restart at some points) and by the sign-in state.
    - **Enter / leave:** 32032EF6.fn2D(pause, menu) counts pauses (m242); the first one takes the pad from the player
      (C40079B9.fn23(4), fn37), starts the pause (native 0x448, 0x44A) and fades the sound (0x2F0). The menu calls it
      through its function 0D(1 / 0); leaving from any page = functions 2B, 0D(0), state 02.
    - **To hide:** the MAGMA package MenuInGame (8F00B5BC, FC06AC0B, FC06ACA5): the page 9318C61F, its frame CBF87133
      and the pop-up 322D31F9; natives 0x5AF / 0x5C4 show them, 0x5C5 hides one.
    - **Multiplayer**, "P_Pause_Menu" (59): accept = sub_82185528 by the chosen row's id (list + 0x74, row + 0x1C):
      0 sub_82184488, 1 sub_82183F38, 2 sub_82183E88 (each opens or asks), 3 sub_821852A0(menu, 0) = options, 4 = the
      lock / unlock request (sound event 0x171); back = sub_82185FE0; sub_821840B8 fills the rows, which depend on host /
      client and the match. The game goes on behind it. Leaving = sub_821863B8(menu, 0, pad). To hide: the page's draw
      (menu + 0x2C); which of rows 0-2 is which needs one run with the row texts logged.

62. **2026-12-21 - The game-style cursor and the campaign's field of view (built, not run yet).**
    - **Cursor** (SDK `menu_cursor.h`, cherry-picked from branch menu-cursor; look in src/graw_cursor.h, all three
      programs): a hardware cursor. The menu mouse's thread (graw_menu_mouse.cpp, KeepCursor) owns when it shows: in a
      menu (`graw::MenuShown`) from the first mouse movement until 10 s without one; hidden in play and with a pad.
      It checks 5 times a second, because the SDK's keyboard driver also sets the cursor (mouse look, pad in use) and
      puts back what it found. Rows "Game cursor" and "Cursor size" on the Controls page. It is a hardware cursor, so
      snaps don't show it: **test by eye** - size at 1080p / 4K, orange while pressed, gone in play, back in the pause
      menu, gone when a pad is used.
    - **Field of view** (`graw_campaign_fov`, 70 = the console's, to 110; row "Campaign field of view" on Display): the
      projection hook of NOTES 51 (sub_8212B1B0) gets a taller angle. The console's 0.75 rad gets the full step, less
      below it and none at 0.35 rad, so a scope keeps its zoom. Only the player's own camera (its turn function ran
      within 250 ms and the control mode isn't the scripted 0x14), only 16:9 views at least 1024 wide (not the Cross-Com
      picture), not in menus. **Test:** `tests/input/camp_fov.txt` at 70 and 90: wider from the hip, the same scope,
      the soldier and HUD whole, nothing missing at the sides; the "field of view" log lines give the game's angles.

63. **2026-12-21 - Cost per frame and the Deck: what is written (no result yet).**
    - **GPU waits** (src/graw_fence_wait.h): the XDK's Direct3D spins for a fence (campaign sub_824D6A60, front end
      82216298, multiplayer 821FFC38) and for room in the command ring (824D6B10 / 82216348 / 821FFCE8). Each turn asks
      one function "keep waiting?" (824E0A00 / 8221FBA0 / 82209540; two more callers per program, one of them
      sub_824D7830, the wait for a resource the GPU still uses). `graw_fence_pause_us` sleeps after each "yes" (0 = off;
      Forza 3 saved 2.4 W with 100). `graw_log_fence_waits` logs the time waited.
    - SDK: `rt_skip_overwritten_transfers` picked from Top Spin 3 (off). Off here and on in Top Spin 3 / Knights
      Contract: `vulkan_deferred_resolve_clears`, `vulkan_scaled_resolve_write_barrier_overlap_only`,
      `vulkan_storage_image_texture_loads`; on here and off there: `vulkan_submit_on_primary_buffer_end`. To compare.
    - **cost720** (first uncapped start; the driver built 9,288 pipeline libraries for 84 s first): only 6 s of play
      were left, at 112-118 FPS with the SDK's command thread never out of commands; the menus sit at 240 (the guest
      vblank). Its thread profile was taken in the menus: not a result for play.
    - Tests: `tests/input/train_cost.txt` with `tools/sample_threads.py` (PC), `tests/input/deck_walk.txt` with
      `tools/deck/remote_run.sh` and `walk_stats.py` (Deck). `tools/wsl_build.sh` builds the Linux version.

64. **2026-12-21 - Mouse aim proven, the uncapped walk's first limit, and the Deck from 38 to 50 FPS (measured).**
    - **Mouse aim** (`tests/input/camp_mouse_aim.txt`, `tools/aim_check.py`; wanted 11.0 degrees for 500 counts):

      | | hip, right / left | aimed, right / left | 2000 counts | 300 up / down |
      |---|---|---|---|---|
      | 60 FPS | 11.107 / 11.137 | 10.988 / 11.013 | 43.997 | 6.60 |
      | Unlocked (120-210 FPS) | 10.990 / 10.937 | 10.949 / 10.990 | 43.957 | 6.60 |

      The shot hit where the crosshair was. Not run yet: 120 fixed, the slow stick at 60 against unlocked, multiplayer.
    - **Uncapped Training walk, 1280x720 internal, RTX 4090:** 112 FPS standing, 118 walking. That was not the CPU's
      limit: Direct3D waits for one vblank a frame (a WAIT_REG_MEM packet), and the guest vblank ran at 240 Hz, so the
      frame rate could only be 240 / n. New `vblank_on_demand` (SDK, on, only with `frame_rate_unlocked`): the vblank
      comes when the command thread waits for it (1000 a second at most, 240 Hz as the fallback). To be measured again.
    - **Log fault:** the time in WAIT_REG_MEM was added up in whole microseconds per poll, and a poll takes less than
      one: up to 2 ms of waiting a frame was missing from "[frame cpu]" in every earlier log. Fixed (it carries the ns).
    - **Steam Deck, Training, `deck_walk.txt`, native Linux, 1280x720, Deck settings untouched** (frames drawn; two runs
      a side, more for stock):

      | | stand FPS | walk FPS | command thread | frames over 18 ms (stand) | APU |
      |---|---|---|---|---|---|
      | stock | 34-39 | 40-44 | 17.7-18.7 ms | 47-57 % | 12.3-13.2 W |
      | command thread on core 0 (`gpu_command_thread_cpu=0`) | 38-41 | 46 | 17.3 ms | | 13.3-14.2 W |
      | + cheaper draws | 48.0, 48.2 | 52.3, 52.3 | 16.7 ms | 25 % | 14.7 W |
      | + `vulkan_submit_thread` | 49.8-50.6 | 53.2-53.4 | 14.5 ms | 19 % | 14.8-15.0 W |

      A frame a little over 16.7 ms misses its vblank and takes 33, so small savings count double. At 15 W the Deck is at its
      power limit: watts saved on the CPU now also buy frame rate.
    - **Cheaper draws** (SDK, no switch: the same result by a shorter way): the debug check in
      `UpdateBindings`' path returns before it touches a texture; the lowest set bit is found inline; runs of float
      constants are copied whole (same output on 200,000 random masks); memory export ranges are tested before the
      setting is looked up by name; draw timers only with `log_hitch_ms`. `UpdateBindings` went from 17 % of the
      command thread to 4 %.
    - Pictures of the same spot, before and after: they differ as much as two runs of the same build (0.6-4.8 % of the
      pixels by more than 8 of 255, all on edges and the soldier's sway).

    Tried and wrong:
    - A sleep in the GPU fence spin on the Deck (`graw_fence_pause_us`): 100 us and 30 us both give ~31 FPS standing
      instead of 50. The CPU clock drops (3.3 to 2.4 GHz), the command thread gets slower and every frame misses its
      vblank. It does use only 6.9 W, but that is a 30 FPS game. Forza 3's saving doesn't carry over while this game
      has no time to spare. Stays 0.
    - `vulkan_submit_on_primary_buffer_end` off, and the three render target switches (NOTES 63): within the noise.
    - Raising the guest vblank to 1000 Hz instead of `vblank_on_demand`: its timer would keep a core busy.

65. **2026-12-21 - Uncapped on the PC: 4K from 76 to 134 FPS with one switch, 720p limited by the command thread.**
    - **Training, RTX 4090, `frame_rate_unlocked` with `vblank_on_demand`, frames drawn, one run each:**

      | | stand | walk | what holds it |
      |---|---|---|---|
      | 720p, 4 cores / 8 threads | 186 FPS | 217 FPS | the SDK's GPU command thread (5.1 of 5.4 ms) |
      | 4K (3x) | 79 FPS | 84 FPS | the GPU (12.7 ms) |
      | 4K, `vulkan_storage_image_texture_loads` | 134 FPS | - | the GPU (7.3 ms) |
      | 4K, that and the submit and present threads | 138 FPS | 144 FPS | the GPU |
      | 60 cap, 720p | 60.0 FPS | 60.0 FPS | 10.0 and 4.6 ms a frame left over |

    - **Where 13 ms of GPU went at 4K** (`tests/input/train_gpu.txt`, `tools/gpu_trace.py`): 5.9 ms in 25 copies from a
      buffer into an image, for textures the game has just drawn; drawing 3.6, video memory dumps 1.1, transfers 0.8. With
      the switch the untiling shader writes the image itself. `..._unscaled` (from GRAW 2) does the same at 1x.
    - **The other switches** (`tests/input/train_ab.txt`, ab4k_a, one after the other in one run): stock 13.03 / 12.69 ms,
      `vulkan_deferred_resolve_clears` 12.86, `vulkan_scaled_resolve_write_barrier_overlap_only` 12.83,
      `vulkan_direct_resolve_fast32` 12.80: nothing beyond the noise. They stay off.
    - **At 720p** (ab720_a) all the switches are within the noise: the two stock parts alone gave 5.44 and 4.79 ms.
    - **Same picture:** with the game paused at 4K (`tests/input/pause_exact.txt`, px4k_a) on and off differ by more than 8
      of 255 in 5,967 and 6,307 pixels of 8.3 million, two stock pictures in 5,997: the film grain. **Now on by default**
      (config/graw.runtime.toml). At 1x with
      `..._unscaled` (px720_a) the same: 674 to 820 pixels either way, none by more than 12. Multiplayer at 4K, lobby and
      match (`tests/input/mp_px.txt`, mx4k_a): right by eye; its world moves, so there is no exact comparison.
    - **Measuring fault:** `longest_packets` read the clock twice for every GPU packet whenever `debug_log_frame_timing` was
      on, about a tenth of the command thread on the Deck. The Deck numbers of NOTES 64 are lower than a player's.
    - **Linux threw away every pipeline list prepared on Windows** ("kept 0 ... 308 corrupted"): the stored record was 58
      bytes there and 60 here. Fixed with GRAW 2's change (SDK bf804772); not run on the Deck yet.
    - **The Deck** (Training, 1280x720, 60 cap, two runs a side, 15 W in all of them, GPU at 99-100 %):

      | | stand | walk | frames over 18 ms, stand / walk |
      |---|---|---|---|
      | build of NOTES 64 (pin, submit thread) | 49.5-50.8 | 53.0-53.4 | 21 / 13 % |
      | quicker shader and texture lookups, no packet timing | 52.3, 52.5 | 54.2, 54.2 | 14.4 / 10.7 % |
      | + `present_thread` | 52.7, 52.7 | 54.2, 54.2 | 14.0 / 10.8 % |
      | + `vulkan_storage_image_texture_loads_unscaled` | 55.9, 56.1 | 57.4, 57.5 | 7.2 / 4.5 % |
      | + `graw_fence_spin_pauses` 32 | 55.9, 55.8 | 57.6, 57.5 | 7.4 / 4.2 % |

      The direct texture writes are worth 3.5 FPS. The present thread and the PAUSEs are worth nothing here: they stay off.
      The GPU is the limit now. `config/graw.linux.toml` (new, added to the .toml files by both Linux packages) turns on the
      core 0 pin, the submit thread and the direct writes at 1x.
    - **Hooks for the shared pause menu** (`graw_pause_own`, off; not run yet): the pause page isn't drawn (its draw is still
      being looked for), picks come from `graw_pause_pick`. Test: `tests/input/camp_pause_own.txt`.
      **Tried and wrong:** sub_8234FB00 and sub_823623D8 compared with the page the row handles name: neither draws that
      object, so the list stayed (pown_a, pown_b).
    - **Mouse aim at 120** (maim_120_a): the same angles as at 60: 500 counts 10.99 / 10.95 degrees from the hip, 10.93 / 10.99
      aimed, 2,000 counts 43.95, up and down 6.60.
    - **Slow stick** (mstick_60_a, mstick_u_a): two seconds at half tilt turn 11.54 degrees at 60 and 11.53 unlocked, at full
      tilt 317 and 316. Half tilt unlocked is under the game's 0.001 rad a frame, so `graw_high_fps_slow_turns` works.
      0.36 lies in the dead zone at any frame rate.
    - **Field of view** (fov70_a, fov90_a): 90 is wider from the hip and while aiming; the scope's picture keeps its size.
    - **Every slow frame on the Deck takes 33 to 35 ms, never 18:** Direct3D waits for a vblank, the vblanks sit on a 60 Hz
      grid, and a frame 1 ms late waits for the next one. New SDK switch `vblank_waits_for_late_frames` (off): the vblank
      waits for the late frame, at most one period, and the schedule stays, so quicker frames make up for it. Not run yet.
    - **GPU time per switch on the Deck** (`tests/input/deck_ab.txt`, dab1): stock 18.86 / 18.98 ms, direct texture writes 18.05,
      deferred clears 19.11, overlap barriers 19.04, direct resolves 18.75, all four 17.88. Only the first one counts.
      Timing every pass slows the run itself: 55.2 FPS with the direct writes here, 56 without the timing.

66. **2026-12-22 - The Deck holds 60 in Training; two GPU copies less per picture; unlocked runs at the right speed.**
    - **The Deck** (Training, `deck_walk.txt`, native Linux, 1280x720, 60 cap, Deck settings untouched, no vibration,
      frames drawn; each line one run):

      | | stand | walk | frames over 18 ms, stand / walk | watts |
      |---|---|---|---|---|
      | end of NOTES 65 (lt_off1) | 55.4 | 57.4 | 8.2 / 4.5 % over 25 ms, worst 35 ms | 15 |
      | + `vblank_waits_for_late_frames` (lt_on1, lt_on2) | 56.3, 56.2 | 57.6, 57.5 | ~19 / 7-9 %, over 25 ms 0-0.1 % | 15 |
      | + `rt_skip_overwritten_transfers` (sk_on1, sk_on2) | 58.3, 58.4 | 59.7, 59.7 | 3.7-4.0 / 0.7-1.4 % | 15 |
      | the same without it (sk_off1, sk_off2) | 56.2, 56.1 | 57.6, 57.5 | ~19 / 7-9 % | 15 |
      | + `vulkan_direct_resolve_msaa4x` and `_fast32` (dr_on1, dr_on2) | 60.0, 60.0 | 60.0, 60.0 | 0.5, 0.2 / 0.0 % | 15.0 / 14.8 |
      | the same without them (dr_off1, dr_off2) | 58.1, 58.1 | 59.7, 59.7 | 3.8, 5.4 / 1.2, 1.3 % | 15.0 |
      | direct resolves and `graw_fence_pause_us` 100 (cb_1, cb_2) | 60.0, 60.0 | 60.0, 60.0 | 0.2 / 0.1 % | 14.8, 15.0 / 13.8, 13.7 |
      | the same with 30 (cb_30) | 60.0 | 60.0 | 0.3 / 0.1 % | 15.2 / 13.6 |
      | without them, `graw_fence_pause_us` 100 (lp_100, lp_100b) | 58.5, 58.4 | 59.7, 59.7 | 2.3, 2.1 / 0.8, 1.1 % | 13.3, 13.1 |
      | the same with 30 (lp_30) | 58.1 | 59.7 | 3.6 / 1.0 % | 13.1 |

      With the shadow maps too (sh_1, sh_2, sh_60): 60.0 everywhere, frames over 18 ms 0.1-0.2 %, the same watts.
      The game's render thread sleeping while it waits for the GPU, instead of spinning, costs no frames. It saves 1.8 W
      without the direct resolves and 1.1 W walking with them. Standing, with them, it saves nothing, though every thread
      works as much or less.
      **Watts per switch in one run, standing** (`tests/input/deck_watts.txt`, watts_1, watts_2, 20 s each, the two runs agree
      within 0.2 W): everything on 60.0 FPS, 14.9-15.0 W; no direct resolves 58.1, 13.2-13.3; no `rt_skip` 59.8, 14.0; no sleep
      60.0, 14.9-15.0. CPU clocks are the same in all. So the GPU draws more when its work leaves no gaps, and less only when
      there is less work: the next watts have to come from the main pass, the texture writes (1.4 ms) and the resolves.
    - **`rt_skip_overwritten_transfers`:** when a draw covers a rectangle of a render target completely (an upright rectangle,
      no depth or stencil test, no blend, no kill, full mask; rounded inwards to 8 pixels), the old contents aren't copied in
      from the target that owned the memory. Pictures of the same paused frame, off / on / off / on: at 4K 6,073-6,835 pixels
      differ by more than 8 between off and on, 6,191 and 6,426 between two alike; 720p the same. On for everybody.
    - **`vulkan_direct_resolve_msaa4x`** (new) and **`vulkan_direct_resolve_fast32`** (older, was off): at 1x a resolve reads the
      render target and writes the guest's memory in one compute pass; before, a dump into the EDRAM buffer and a second pass.
      The three bands of the 4x MSAA scene (7e3 colour averaged, float24 depth) go through the new shader. On the Deck the
      dumps fell from 1.78 to 0.49 ms of a frame. The rest were the four shadow maps (float24 depth, one sample): the older
      shader turned them away; it now knows both depth formats, with the dump's own rounding.
      **Checked on the CPU:** both shaders run in a small SPIR-V interpreter against the stock ones. 4x: 3,000 cases, 14,284
      pixels; shadow depth: 3,100 cases, 24,800 pixels; no difference except the next point.
      In the game (dr720_a, dr720_b with the shadow maps, paused): 754 and 646 pixels over 8 between off and off, 534 and 942
      on and on, 554-806 off and on. 17-18 pixels differ
      every time (by 9-20): most likely the next point (not traced).
    - **A fault in the stock 4x depth resolve** (Xenia's too): in pixels 20-23 of every 40, the shader reads one sample row too
      low, because depth tiles have their halves swapped and the read straddles the seam. The new path reads the right row.
    - **Wall-clock shares:** AMD overlaps draws, so adding up timings counts time twice. `tools/gpu_trace.py` now gives each
      moment to the passes running in it; the shares add up to the frame.
    - **PC, RTX 4090, Training uncapped, all switches** (stand / walk, frames drawn): 720p 236.7 / 273.2 FPS, pinned to 4 cores and
      8 threads 211.5 / 248.6, both held by the "GPU Commands" thread; 4K 142.9 / 148.5, held by the GPU. Cap at 60: 60.0.
    - **Game speed unlocked** (`tests/input/camp_speed.txt`, sp60_a, spu_a): after walking 2 s forward and 3 s back the soldier
      stands at the same place at 60 and unlocked, to the pixel, and the target's distance reads 28.3 m in both.
      **Tried and wrong:** the cost walk ends at a wall at any speed, so it says nothing about speed.
    - **Pause hooks** (`graw_pause_own`; pown_c, pown_d): sub_82343A40 draws the page; without it the page is gone and the
      picks work. The crosshair and the small arrows of the HUD still show.
    - **Multiplayer mouse:** all soldiers, the AI's too, go through the turn functions, so "only one player turns" was never true
      and the mouse was never used. The game's own mark for a person is bit 2 of player + 0x690 (sub_82450570, vtable + 0x98).
      The rows of the in-match menu are placed inside their panel: the panel's corner is in the item's caption (+ 0x5C).
      Lobby: every row is an item of its own; sub_822CA018(page, item) moves the focus.
      **Run on the Deck** (`tests/input/mp_mouse.txt`, dmmp, native Linux): 500 counts right turn right by 0.192 rad (11.00 degrees), 500
      left bring the same picture back, 200 down look down; aiming (zoom 1.6) turns by the same angle. The pointer moves the
      row in the main menu (4) and the lobby (8 of 8), a click on Advanced Settings opens it, a click beside the in-match menu does
      nothing. **Not covered:** the rows of the in-match menu (the script pointed beside them).
    - **Vibration** is off in every test run on the Deck (`tools/deck/remote_run.sh`, `run_native.sh`); players keep it.

67. **2026-12-22 - The scene is drawn once instead of three times (`vulkan_merge_bands`, off).**
    - **What the game does:** the campaign's 4x MSAA scene (1280x720) doesn't fit the EDRAM, so the game draws it in three bands of
      256, 256 and 208 lines (predicated tiling): the same command buffers three times with another PA_SC_WINDOW_OFFSET. The
      GPU trace shows the three bands to be the same draw for draw (684 draws and 1.04 million vertices each; the first band has
      one more at its start, a clear). No culling per band. Each band ends with a depth and a colour resolve, which clear.
    - **What the switch does:** the scene goes into render targets 720 lines high (host targets of this pitch have 512), the draws
      of bands 2 and 3 are skipped, and each band's resolve reads its own lines. Same render pass, so no new pipelines.
      `BandMerge` (SDK, `band_merge.h`) decides: only if the scene before was a clean set of bands (the same draws in each,
      resolves only at the end, depth and colour cleared by them). Anything else ends the merge, the lines go back to the usual
      targets, and it tries again later, more rarely each time. Only at 1x, because it needs `vulkan_direct_resolve_msaa4x`.
    - **Deck, standing in Training, switched inside one run** (`tests/input/deck_bands.txt`, db_a, 20 s each): 60.0 FPS always;
      off 14.6 and 14.8 W, on 10.2 and 10.4 W; the command thread 13.4 and 13.5 ms a frame off, 11.5 and 11.4 on. 3,758 scenes
      merged, none failed.
    - **A small real difference in the picture** (`tests/input/deck_bands_avg.txt`, `tools/avgdiff.py`: 30 paused pictures a side averaged, so the
      film grain goes; db_avg, Deck): off against itself 0 pixels over 4 levels, on against itself 3, off against on **184, at most 26
      levels**. All but a couple lie in the third band, on a strip about 3 pixels wide along a kerb edge close to the camera: its seam sits
      less than a pixel elsewhere. Nothing is missing, nothing at the lines between the bands. Likely the clipping and
      rounding of a large, near triangle, which another viewport offset changes; **not proven**. The switch stays off until it is understood.
      **Tried and wrong:** comparing single pictures (db_a) didn't show it; the grain hid it.
    - **Campaign sweep** with it on (db_sweep, Deck, Training, 170 s): 9,747 scenes merged, 1 fell back (as the mission
      started), 5.87 million draws skipped; no wrong picture seen. A thin sweep: the soldier stood in cover from 84 s on.
    - **Found by the sweep, nothing to do with bands:** five shaders outside the recipe were built at their first draw in play, 18
      pipeline libraries each: single frames of 1.0, 1.0, 1.5 and 3.0 s on the Deck. So "no shader builds in play" holds only for what the
      recorded tours drew.
    - **Deck, walking and standing with it on** (w_on1, one run; the runs with it off to compare were stopped by the pause): standing
      60.0 FPS, 0.2 % of frames over 18 ms, worst 27 ms, command thread 10.2 ms, 10.90 W; walking 59.9 FPS, 0.2 %, worst 35 ms, 10.1 ms, 9.69 W
      (2 power samples only). No comparison yet.
    - **Multiplayer** (`tests/input/mp_bands.txt`, dbm, Deck): a match on Old Town, off / on / off / on while standing and then on while
      moving. With the switch and `debug_log_bands` on, **not one `[bands]` line**, so no banded 4x MSAA scene was seen there and nothing was
      merged: no gain and no change to expect on this map. The 12 pictures look right, about 60 FPS while moving. One map only.

68. **2026-12-22 - Written while the PC was taken: the port's pause menu and command buffers passed over (not built, not run).**
    - **Pause menu** (`graw_pause_menu`, off until it has run; SDK branch pause-menu to 0fb58da5 cherry-picked; look in
      src/graw_pause_style.h): the game's own menu goes on underneath and its list isn't drawn. **When the list is up:** its
      script (8F0089ED) sets the states of the rows with native 0x93B (sub_82104BC8) in every frame of state 03 and in no other
      state, so those calls open our menu, and their absence for 200 ms closes it. The same calls say which rows the game offers
      (1 = yes, 0 = no; 2 only gives a row the focus); the others are left out. Labels are the game's own texts, in its language.
      Reload, restart and quit are asked in our menu; the game then opens its pop-up (fn1B, which hands its Yes row to native
      0x936, sub_82104C10), which isn't drawn, and its Yes is chosen (native 0x938) and posted for it. If no pop-up comes, the game's menu shows again after 1.5 s.
      Statistics, tips and options open the game's own pages; ours comes back with the list.
      Test: `tests/input/camp_pause_menu.txt`. By hand: mouse, another language, quit to desktop, a mission after Training.
    - **Command buffers passed over** (SDK `vulkan_merge_bands_pass_over`, off; `band_buffers.h`): with merged bands the draws of bands
      2 and 3 are skipped, but their packets are still read. A buffer's run is kept: the last value of each register it wrote, its
      shaders, its bin mask, and what its predicated packets did. The same buffer in a later band then only writes those registers.
      Not for buffers with a resolve, memory writes, waits on memory or scratch registers.
      `debug_check_passed_over_buffers` executes them all the same and compares every register, the set of registers and the words.
      **Read in the code since (review of 2026-12-23): it can help little here.** While tiling, the game's D3D puts a predicated
      EVENT_WRITE_EXT (0x5A) after every draw, which runs in band 1 only, and rewrites the bin masks of those buffers between bands 1
      and 2 (sub_824DF650). So nothing of band 1 is ever kept, band 2 is always read, and in band 3 the buffers that set the scissor
      (one predicated group per band) don't match either. 0x5A must stay out of the plain packets. The first run
      (`tests/input/camp_bands_check.txt`) counts the draws left unread; under a quarter of the skipped ones, the feature goes.
    - `vulkan_merge_bands` is meant to work above 1x too: each band is copied back before its resolves.

69. **2026-12-22 - The shaders of a mission's materials, built while it loads (`graw_prepare_material_shaders`; not built, not run).**
    - **Why:** the sweep of NOTES 67. The recipe knows only shaders a recorded tour drew.
    - **What the game does** (read from the recompiled code): at its start it creates all shaders of NewYetiShadersX360.sdf
      (sub_82198DE0; CreatePixelShader = sub_824CA438, CreateVertexShader = sub_824CA528), so creation says nothing about need. Its shader
      table (0x828F1420) lists per material key the shader pairs that go with it, and each material has a load function
      (sub_8219ACE8, registered in sub_82141A60).
    - **The hook** keeps the microcode of each created shader and, after a material has loaded, hands its pairs to the SDK
      (`PrepareGuestShader`), which builds them on background threads. To measure: how many shaders that is per mission, whether they are
      ready before the first draw, and `vulkan_offline_draw_needed_only` for those that aren't (coldoff, coldon, coldneed).
    - **A material's key lists far more than a mission draws:** 128 keys, 2,879 pairs, median 9 and at most 42 pixel shaders a key; the 50 keys
      the tours touched have 605, of which the tours drew 101. So they are handed over as "may never be drawn": built after everything
      else that waits, moved ahead when a draw loads them, and stored for the next start only once drawn. (Every stored shader is
      built before a start goes on, 3.6 ms a library on the Deck; storing them all would have doubled that.) After a change of the
      render scale they wait for the next mission's load.
    - **Menu help text:** the pointer chose a row without telling the page, so the text under the main menu stayed. The list's input
      handler (sub_822D0DF8) calls the item's vtable + 12 after a step; the pointer does the same now (not built, not run).

70. **2026-12-22 - The mouse on the rows of the campaign's menus (`graw_campaign_mouse_rows`; not built, not run).**
    - GRAW 2's way (its NOTES 44, 46), whose MAGMA is a newer version of this one; the functions were matched by their
      instructions. A row's rectangle is the engine's own (object bounds sub_82364718 plus the place on the renderer's stack), noted
      while the page is drawn (sub_82343A40, all menus sub_8216E9F8). Where the game reads the pads (sub_8216E7B0), if the mouse moved,
      the row under it gets the focus with sub_8234D698(page, widget), the function behind the script's own "focus this row".
      It tells the old and the new row, as a D-pad step does, so the script shows the row's text.
    - Only rows that are shown and can have the focus, only on the page the keys go to. A click beside them does nothing, but only
      on a page whose focus is on such a row; elsewhere it stays the A it was.
    - **A question's Yes / No is one list** (object type 10, vtable 0x820007A8, chosen row at + 168): its rows are noted as they are drawn
      (sub_823469F0) and chosen as by the D-pad (sub_82345FC8(list, row, 0, 1), then the widget's "gained").
    - **A click settles the row under the pointer at once**, also when a menu opened under a resting mouse; the game picks when A is let
      go, 80 ms later, so until then the pointer moves nothing. The same in Red Storm's menus (`graw_rs_menu.h`).
    - Test: `tests/input/camp_rows.txt`.

71. **2026-12-23 - The unrun code read by independent reviewers (nothing of it has run).** Four parts, each read by one agent that knew only the
    claims, each finding then attacked by a second one: 27 findings, 22 real, 4 refuted, one that can't be told from reading, and 11 more from the second readers.
    The worst, all corrected in the code:
    - **"Exit game", then No, closed the game** (`graw_pause_rows`, on since NOTES 40, so on main too): the question's Yes and No send the
      same key (0x34BDDAF6, the list's); which one it was, only the list knows. Now the list's chosen row is read. Test:
      `tests/input/camp_exit_no.txt`. **Tried and wrong:** taking 0x34BDDAF6 for "the Yes row's key" (run prow1 only ever chose Yes).
    - The new pause menu: the same misreading would have answered every Restart, Load and Quit with No; Statistics would have been missing (state 2 of
      native 0x93B is "gets the focus"); it would have opened again after nearly every pick (the check came before the pick's action);
      one picture longer than 200 ms would have closed it. It didn't compile either (an include).
    - The material shaders: handed over pixel shader first, all stored for every later start (NOTES 69).
    - The rows: NOTES 70. The bands: an older scene's buffer could have been matched; the check could have passed without checking anything.
    - Tests that would have proven nothing: `camp_pause_menu.txt` used a command that doesn't exist (no picture of the menu), and without
      `--hid_virtual_pad=xbox360` its presses reach the game's hidden list as well.
    - **Still open, in the SDK** (its session has it): the pause menu's key page replaces an action's whole binding, so Reload on another key
      takes Enter and Space from the menus; a key held by a test stays down when a visible window has lost the focus.
    - A mouse button held as a menu opened (aiming, then Esc) counted as a press in it and closed it again, and the click that left a menu went on as
      a shot: old faults of `graw_menu_mouse`, corrected too.
    - **The corrections and the test runs then had a review of their own:** 14 findings, 13 real, one that can't be told from reading, and 3 more from the second readers.
      Nothing that crashes or hangs. A click or a move on a page without rows counted on the next page. And the runs: merged bands were never
      checked to be merged, `bands` would have logged 5 MB of title menu and lost the mission, `starts` passed without a mission, a freeze would
      have sent coldoff and coldon different ways. **To remember:** every check has to fail when the thing it tests didn't happen.
    - **Not a fault:** the rows' states set twice a frame in Training: the pads are read before the script runs, never in between.

72. **2026-12-23 - The HUD font can be read from the player's files (by reading; decoder in Python, nothing in the port yet).**
    - **NOTES 47 was wrong:** IKE01b isn't outlines. Each size is a glyph table and grey atlas pictures in zlib, in Yeti.big, which all three
      programs can read. magma.glb was looked at while still packed. sub_826629A0 and its neighbours have nothing to do with fonts; the readers are
      sub_82357FF8 (campaign) and sub_826CD5C8 (front end), the drawer sub_821BABA8.
    - Keys in Yeti.big (fonts type 34D4, pages type 50E1): size 25 8F00B680 + pages 81, 82; size 48 8F00B683 + 84, 85; size 38 8F00B686 + 87.
      Font record: "Magma Font", u16 version 141, u16 ABCD, name[64], u8 size, 8 bytes, u16 glyphs, 23 bytes each {u16 character, u8 w, h, s8 x offset,
      top above the baseline, u8 advance, f32 u0 v0 u1 v1 (whole part = page)}, 256 x {u8, u16[256]}, 2 floats (the underline), u8 pages, their sizes.
      Page: u16 w, h, 6 bytes, u32 w*h, zlib from byte 14. No kerning. 0x7F, 0xAF-B3 and 0xB8-BC are button pictures, 52 codes an empty box.
    - Proven by a second reader with its own copy: A, g, 0, %, whole sentences, accents; the same shapes as the pause menu's picture.
    - **To do it:** `src/graw_game_font.cpp` for size 48 (stb's zlib, as graw_icon.cpp), read from `OnPreLaunchModule`, three states (not ready is not
      failed); line size 54 and baseline 40, else the overlay's column doesn't fit beside the campaign's pause frame. In the SDK (its session):
      shrink bitmap fonts in `fps_overlay.cpp` as the pause menu does, don't hold the sampler's lock while reading the font, count every digit
      as the widest. Reference: work/hudread/runtime_font.py (not in the repository).

73. **2026-12-23 - The campaign's HUD at the sides of a wide picture (by reading; not written yet).**
    - **Why its corners stay in the middle:** the 2D shader 163102E6 has 16-bit whole-number positions, and the SDK's `ui_wide_hud` reads only
      float ones, so it can't tell where a draw is.
    - Letting it read them isn't enough: the game puts pictures with the same texture into one draw, so both halves of the HUD's frame may
      share one; and its masks use another shader (753D3872).
    - **Better, in the game's engine:** all HUD parts are children of one page (key 4A402355, page + 0x14; a widget's key is widget + 4).
      Squeeze the layer in its own matrix (the first sub_8212AE48 call in sub_8216E9F8: the four floats at out + 0, 16, 32, 48 times (16/9) /
      shape), then shift a widget's place by -E or +E (E = 640 / squeeze - 640: 200 at 21:9, 640 at 32:9) around sub_8234FB00.
      Left: 5F8BBDC5 (stance), FD945205 (Cross-Com), 964CCD6C (frame's left half). Right: 984B8593 (ammunition), A2683B91 (heavy weapon),
      420DF2B3 (frame's right half). Full-width fills (sub_821CECA0) stretched back over the whole picture. A switch of its own, off until seen.
      "Inside the HUD page" has to stay true in nested pages (the frame's halves are children of 3E95F1CD), and what has been moved
      must not be moved again by an inner page: both flags saved and restored around sub_82343A40.
    - **This also mends the menus:** on a wide picture each menu's frame shows twice today, once at its own shape and once stretched (cwin2 at 5
      to 25 s), because 753D3872 (lines, fills, masks) isn't squeezed. **NOTES 51 was wrong** in calling 753D3872 the menus' full-screen background:
      163102E6 draws that, with black sides already. The reference for the menus is chud5 at 50 s.
    - A risk: without the narrower viewport nothing cuts off pieces that the game parks beside the 16:9 picture; look at the side strips.
    - The keys come from the package's bytes: the first run has to log them. It passes when, at 1680x720, the stance box is at x 154 and the ammunition
      box at 1451, as in multiplayer, and the subtitles, the crosshair and the objective's square haven't moved. Next candidates, all right: 01AADF26, then the log (D504E761). NarCom's page has places on both sides, so by its children.

74. **2026-12-23 - Why merged bands differ along the kerb: an explanation from the code, and the test that decides it (nothing has run).**
    - **From the code:** the emulator only makes host viewports from row 0 on. The game's viewport is 720 rows high in every band and moves up by the
      window offset, so band 1 keeps 720 rows, band 2 is cut to 464, band 3 to 208, and each vertex is stretched by 720 / 464 and 720 / 208 (3.46) to make up
      for it (`draw_util::GetHostViewportInfo`). The graphics card then clips and rounds other numbers in each band. Merged bands use band 1's
      numbers for all rows. That fits a difference that lies in band 3 and at a large triangle near the camera. On the console the window
      offset is added after the viewport, the same for all bands, so the merged picture would be the one nearer to it.
    - **The test** (`tests/input/camp_bands_avg.txt`, judged by work/runs/kerb.py): a new switch `vulkan_bands_whole_viewport` (off) draws stock bands
      with the whole viewport. **Prediction:** uncut stock = merged, and uncut stock against stock = the same strip. Then merging is right.
      If uncut stock against merged still differs, merging draws something wrong and stays off. No strip at all on the RTX 4090: the same run on the Deck, where
      it was seen. The judge was tried on made-up pictures of all three cases (its first version called a real strip noise).
    - **Linux builds had no FMA** (`-march=x86-64-v2`; the PLAYBOOK's G1): every scalar multiply-add of the game's code was a library call on the Deck. The
      preset says v3 now, which covers the SDK too, as it is built in the same tree; `tools/wsl_build.sh` configures again (the build folder keeps
      old flags) and the packaging scripts refuse a v2 build. The package already asked for AVX2. Not built; older Deck figures can't be compared.

75. **2026-12-24 - The Deck, 1:12 to 2:20: merged bands in real play, the first real mission, freezes on a first start (package of 2026-12-22, SDK as in 7563ebd1).**
    - **How:** `tools/deck/turn.py` (own folder `~/Projects/graw-night`, the owner's settings files untouched; no vibration, no sound; stops when
      somebody starts a game from Steam, tried). 15 W limit as the Deck should have it (no log records it; single readings reach 17.2 W), on the charger, 1280x720, 60 cap. `tools/deck/walk_stats.py` now gives the
      slowest 1 % and the clock of core 0 (the SDK's command thread).
    - **Merged bands off / on inside one run, open street in Training** (play_a: off on on off, play_b: on off off on; 20 s standing, 30 s walking a side):

      | | FPS | slowest 1 % | APU | command thread | core 0 |
      |---|---|---|---|---|---|
      | standing, off (4) | 60.0 | 54.2-55.6 | 14.1-15.4 W | 11.2-12.7 ms | 2981-3132 MHz |
      | standing, on (4) | 60.0 | 54.5-55.6 | 9.0-10.9 W | 9.7-10.5 ms | 2320-2424 MHz |
      | walking, off (4) | 60.0 | 54.3-55.6 | 14.8-15.1 W | 11.0-12.4 ms | 3009-3159 MHz |
      | walking, on (4) | 60.0 | 55.2-55.6 | 9.4-9.8 W | 9.5-10.2 ms | 2337-2409 MHz |

    - **A walk of 104 s, one setting a run** (`camp_sweep2.txt`; w_off1, w_on2, w_on3, w_off2): much of it in cover against walls. Over the first 8 legs, where
      all four stand in the same places, 9.8 and 10.0 W off, 8.2 and 8.3 W on; without the first leg (the open street) about 9.1 against 8.0, against a wall often under 0.5 W. So: about 5 W in open
      views, 1 to 2 W where the view is short. From leg 8 on the runs with it on went another way than those with it off, and the two off runs part from each other at leg 17: a blind walk, later legs can't be compared.
    - **The tours** (tour_1, tour_2: aiming, scope, shots, night vision, tactical map, orders, crouching, prone, pause menu, 51 short walks): 13,694 and 15,602
      scenes merged in the whole runs (11,247 and 13,155 in the tours themselves), one fallback each, before play. Every banded scene of these views was merged. 54 usable pairs of pictures on / off, 1.1 s apart (with the mission's), looked at side by side: no
      fault seen. **Thinner than it sounds:** night vision stayed on by mistake for most of tour_1, so map, orders, crouching, prone and pause menu were seen only in dark green; about 29 pairs are in normal colours. Two pairs are none: `to_vision` (a freeze put
      both pictures 10 ms apart) and `to_scope` (in the middle of the zoom), so the steady 2x scope has no pair. Single pictures can't show a thin strip as along the kerb (NOTES 67); that is still open.
    - **The first mission after Training can be reached by a script** (`deck_mission.txt`: pause menu, Skip the training, Yes; NOTES 53 said it couldn't): the flight, the
      news video, the landing, Cross-Com pictures, walking, no crash (miss_1, miss_2, about 6 minutes each). 8,281 and 8,512 scenes merged (about 2,750 of each still in Training), 3 fallbacks each;
      12 pairs of pictures alike. During the flight nothing is merged: two 4x scenes a frame, one band each. Standing on the roof (miss_2, one phase a side, 5 power readings each, same view): 15.1 W off (59.5 FPS), 8.7 W on (60.0); the first phase
      with it on (50.4 FPS, 12.9 W) still lay in the intro, where almost nothing is merged. The flight holds 60 FPS at 12 W with the graphics card full, the low approach over the city about 59; with our four drawing
      switches off (run `flight`) 54 to 55.
    - **Freezes (frames over 0.1 s), the side before the fix of NOTES 69:**

      | Run | Frozen | Of these waiting for shaders | Longest | Shaders a draw waited for |
      |---|---|---|---|---|
      | Training's walk, first start (cold_d1, cold_d2) | 11 and 12 times, 18.2 and 18.6 s of 104 s | all | 4.2, 4.1 s | 21, 22 |
      | the same script with a filled store, bands merged (w_warm) | 8 times, 13.3 s | all | 5.0 s | 16 |
      | **the first mission, first visit (miss_1)** | 41 times, 74 s of 266 s | **30 times, about 72 s** | **13.6 s** | **118** |
      | the same, second visit (miss_2) | 31 times, 30 s | 17 times, about 28 s | 3.6 s | 28 |

      Of miss_1's 41, 24 lie in the loading, the flight and the news video, among them both long ones (13.6 s from the loading screen to the flight, 13.5 s still in the intro). Once the soldier is steered: 5, of 0.1 to 3.5 s.
      One mission was seen; that a player meets this in every new one is to be expected, not measured. **Not comparable:** w_warm went other ways than the cold runs from leg 2 on (a freeze swallows a step), so the
      difference says nothing about stored shaders; miss_1 had a filled store and the driver's cache, so it is no first start. The fix has to be judged by its own switch off / on in one package, both with an empty store.
      Before the menu a first start prepares shaders for 70 to 73 s; later starts still take 27 to 41 s, more with every shader stored (522 to 768 of them). The driver's own cache was off in cold_d1 / 2 only.
    - **A dark block stands in the sky during the flight** (miss_1 mi_l10, flight): large, with straight edges, the clouds darker inside it. It is not merging
      (nothing merged there), and it stays with `rt_skip_overwritten_transfers`, both direct resolves and the unscaled storage loads all off (fl_all_off1 / 2). After the cut to the
      city it is gone. Not known: whether the console shows it (compare first), whether the PC does (go.py `flight`).
    - **Occlusion queries and merged bands** (question of the SDK session; read, not counted): the campaign's Direct3D has them (packet C0005B00 only in sub_824D32B0; Issue =
      sub_824D3B48, used by the object pass sub_82180A68; GetData = sub_824D3CF0). It keeps one result slot per band (query + 24, count at + 144) and GetData adds
      them up, so a query stays right when band 1 counts the whole height and the others 0. In play there were most likely none: a query's end waits for the whole graphics card, and the longest
      such wait in a frame was 0.017 ms in Training and 0.28 ms in the first mission (`gpu_fence_us`; no proof: after an error host queries go off silently). The [bands]
      line now ends with "occlusion events N, draws skipped inside a query N" (not run yet).
