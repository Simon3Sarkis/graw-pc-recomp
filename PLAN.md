# GRAW (Xbox 360) PC port: plan

## Resume here (2026-12-24 03:15: PAUSED on the owner's word; PC and Deck belong to Twisted Metal)

**Nothing of GRAW runs or waits.** `_shared/locks/quiet-owner-pause.lock` holds everything; only the coordinator takes it away. Then, in this order (first look at the end of `_shared/ORDER.md`):

1. **kerb** (6 min, PC, hidden): `PYTHONIOENCODING=utf-8 python work/runs/go.py run kerb`, then `python work/runs/kerb.py <run>`: is the strip along the kerb the stock drawing's own (NOTES 74)? Decides merged bands on or off by
   default; Forza 3 and GRAW 2 wait for it. No strip on the RTX 4090: the same run on the Deck with the new Linux build.
2. **"Exit game", No closes the game** (a fault players have now): `go.py run exitno exityes`. Passed: the small patch alone to main. It lies ready in `work/mainfix/src/graw_campaign_hooks.cpp` (made by `work/runs/mainfix.py`; compiles
   against main's SDK 7563ebd1); with it `tests/input/camp_exit_no.txt` and a line in NOTES / PARITY; submodule pointer unchanged, nothing of the SDK pushed. `git push --no-tags origin main`.
3. **Linux build v3 with skip1's code:** `bash work/runs/linux_build.sh graw-deck-linux-v3` (own folder in dist, the old package stays; waits in `build_turn.py`; WSL). Also the small Windows build of the query counter: `bash work/runs/build2.sh graw_zpd -` (never compiled yet).
4. **The first mission with the shader fix off and on** (Deck, about 50 min): `python tools/deck/turn.py take HH:MM`, `push graw-deck-linux-v3 graw-v3 graw-native`, `guard graw-v3`, `run graw-v3 mh_off1 mh_on1 mh_on2 mh_off2`, `free`. The worst thing players
   meet: without the fix 30 freezes, about 72 s, up to 13.6 s (NOTES 75). The same run counts occlusion queries only with merged bands on and `--debug_log_bands`: play_a with it.
5. **The dark block in the sky of the helicopter flight:** first the console's picture (footage), then `go.py run flight` (is it on the PC too?). Not from merging, nor from the four switches tried.
6. **27 to 41 s before the menu at every later start on the Deck** (70 to 73 s the first time): it grows with the stored shaders (522 to 768). Idea to check: build only what the next screen needs before the menu, the rest behind it.
7. The rest of `go.py list`: mission, fe, mmp, rows, pause, bcheck, kerb3, starts four times; coldoff, coldon, coldneed and bands only in an agreed quiet block.

**The Deck's figures of tonight, as corrected by an independent check (NOTES 75):** merged bands save about 5 W in open views (walking 14.9 -> 9.5 W, standing 14.6 -> 9.8 W), 1 to 2 W where the view is short, 60 FPS both ways; no fault in 54 pairs of pictures.
Training's walk at a first start: 11 and 12 freezes, 18 s of 104 s, up to 4.2 s. First mission: first visit 30 shader freezes, about 72 s, up to 13.6 s, most of them in the loading and the intro; second visit 17, about 28 s.

Pushed: main 501e49a, SDK `graw` 7563ebd1. **Everything since is only in the local branches `wip-pause` (this repo and the SDK) and in the working folder.** `work/bin/skip1` is the Windows build of it; no game of it has run yet. Nothing of the SDK is
pushed until the owner has answered the licence question.

**What is in it:** the hidden test switch (`--test_run_hidden=true`); the port's pause menu in the campaign (`graw_pause_menu`, off; NOTES 68); a
mission's material shaders built while it loads (`graw_prepare_material_shaders`; NOTES 69); the mouse on the campaign's rows
(`graw_campaign_mouse_rows`; NOTES 70); the help text that follows the pointer; passing over the buffers of band 3
(`vulkan_merge_bands_pass_over`, off); "Exit game", No no longer closes the game; the review's corrections (NOTES 71).

**PC runs, all through `python work/runs/go.py run KEY...`** (`list` says what each decides and when it has passed; it judges the log itself; then look at
the pictures). In this order; once through at most 68 minutes, three more series of starts 24:

| Run | Decides | Minutes at most |
|---|---|---|
| **kerb** | first: is the difference of merged bands along the kerb the stock drawing's own (NOTES 74)? Merging saves 4.4 W on the Deck. Also whether the build runs hidden and reaches the mission; if not, stop | 6 |
| exitno | "Exit game", No: a fault players have now, so it goes to main first | 3 |
| fe | rows of the front end, a click on Campaign, the hidden switch in the next program | 4 |
| mmp | rows of the menu in a match, help text | 4 |
| rows | `graw_campaign_mouse_rows` on by default | 4 |
| pause | `graw_pause_menu` on by default | 5 |
| bcheck | keep or drop passing over buffers; are they ever wrong | 4 |
| kerb3 | merged bands at 3x: the same picture? | 7 |
| coldoff, coldon, coldneed | the material hook, and `vulkan_offline_draw_needed_only`, on or off; alone | 6 + 6 + 6 |
| starts (four times) | "Unlocked" as the PC's default: 20 more starts without a hang | 8 each |
| bands | merged bands' frame times on the PC; alone | 5 |

**Steam Deck, later** (a new Linux build first: `-march=x86-64-v3` and the SDK's change of the Linux code model, NOTES 74; older figures can't be compared): `deck_bands_walk.txt`
twice (watts with merged bands off / on in turn inside one run), and coldon's sweep once for the length of the freezes. If the RTX 4090 shows no strip in kerb: kerb on the Deck first. With the SDK session's counting build: how many
occlusion queries does a mission make (PLAYBOOK G9)?

**Result, night of 2026-12-24, Steam Deck (NOTES 75, checked by a reviewer):** merged bands save about 5 W in open views (walking 14.9 -> 9.5 W, 60 FPS both ways), 1 to 2 W where the view is short; no fault seen, the kerb is still open.
The first real mission runs, reached by a script for the first time. **Worst thing found: on the first visit shaders built in play freeze it 30 times for about 72 s, up to 13.6 s, most of it in the intro;** the material hook (NOTES 69) is the
fix, not run yet. New: a dark block in the sky of the first flight, not from merging nor from the four switches tried; compare with the console first.
**Needs the new Linux build (v3, skip1):** kerb (if the RTX 4090 shows no strip); **first of all the material hook, off / on in the same package, each with an empty store: `deck_mission.txt` and `camp_sweep2.txt`;**
whether passing over buffers saves anything; the port's pause menu on the Deck; the gain of the v3 build itself, against tonight's figures.

**Dropped:** loads_a (its three lines are at the end of
bands); sk_a and cold_a / cold_b on the Deck (the PC answers them).

**Decided by these:** merged bands on by default only after kerb, kerb3, a fuller sweep (coldon's way with the switch on) and the two Deck runs; Forza 3 and
GRAW 2 wait for kerb. "No shader builds in play" holds only for what the recorded tours drew, until coldon is right.
**Then:** push what has run, the SDK first (its session merges it into the shared one); the HUD font (NOTES 72) and the campaign's HUD at the sides (NOTES 73), both
read through and ready to write.

## Update (2026-12-20 16:45, DeepSeek later session): cold-start zero shader builds in play (NOTES 54)

- **Cold proof, empty store + empty driver cache: 0 libraries made while playing in all four tours** - front end
  `unk8f_fe` (was 6), multiplayer `unk8f_mp` (was 19), Training `unk8c_train`, Missions `unk8c_miss` (was 18);
  prepared 1868 / 976 libs at boot; `[first use] 0`; 5-10 cold-driver background waits remain in the first menu
  frames (worst 0.3-3.5 s there with an empty driver cache).
- **Game (main 0b8cb8c):** `GiveCompiledShader` hands recipe-unknown compiled shaders raw to PrepareGuestShader;
  D3DXCompileShader results handed over (FE sub_822272F0, campaign body sub_8240A0A0); recipe regenerated with the
  campaign cold tours: 297 shaders (208 from the .sdf, 89 compiled), 299 pipelines.
- **SDK (`graw` 0de691be, `graw2` c7e6556e):** FlushPreparedShaders before draws; ProcessPreparedShaders prepares
  already-loaded shaders; fragment output libraries for stored render states at boot; LoadShader prepares any
  shader from any creation path off-thread.
- **Keycap check done (17:50-17:57, NOTES 55):** title and Difficulty selection show `[Bksp] Back  [Enter]
  Select` beside the pad pictures, even gaps, nothing touching; 21:9 = the 16:9 picture pillarboxed. Script
  `tests/input/camp_keycap_check.txt` (with `--input_prompts=keyboard --headless=true`).
- **Linux build + release (WSL /root/graw):** configure ok (Clang 20); host code ported: `graw_app.h`
  hand-over (`fork`/`execv`, `std::filesystem::path`), `graw_perf_overlay.cpp` (exe name from
  `rex::filesystem::GetExecutablePath`), `graw_hooks.cpp` (unused `windows.h` removed), `graw_debug_tools.cpp`
  (`VirtualQuery` -> `rex::memory::QueryProtect` via `ForEachGuestRegion`/`GuestReadable`, `__builtin_bswap*`
  for `_byteswap_*`, dbghelp stack dump guarded to Windows), `graw_launcher.cpp/h` + `graw_app.h` Linux
  writable folder (RECOMPLAUNCHER_DATA, else portable.txt, else ~/.local/share/graw) and logs there.
  `graw`, `graw_campaign`, `graw_mp` link (79.7 / 60.5 / 79.4 MB). `tools/make_release_linux.sh 0.1.0` made
  `dist/graw-v0.1.0-linux-x86_64.tar.gz` (43 MB) and `.AppImage` (40 MB) locally (manifest passes;
  `packaging/AppRun`, `graw.desktop`, `graw-port.png`, `README.txt`, `tools/appimage/runtime-x86_64` copied
  from Top Spin 3's local copy, git-ignored); `tools/make_deck_package_linux.sh` makes dist/graw-deck-linux.
  **First Deck run (NOTES 56, 18:13-18:18, ~/Projects/graw-native with the game in game/):** `graw` boots
  (first title after >18 s cold preparation), `to_menu.txt` 60.0 fps avg 16.67 ms worst 17.1 ms, and the Linux
  hand-over starts `graw_mp` from the front end (fe_to_mp + mp_watch; graw_mp log shows the script loaded).
  Still to check: `graw_campaign` on the Deck (mission, HUD), the campaign hand-over in play, the Launcher
  manifest on Linux.
- **Still open:** Linux runtime check on the Deck (Stage C), mouse aim, pad prompts, HUD font, cold-driver waits
  in the first menu frames.

## Paused 2026-12-19 (~19:45): where I am

> **Coordinator 2026-12-19 20:10:** don't turn on the SDK's three offline-shader switches on restart yet. KC's cold run made hitching worse (40 hitches against 17); the SDK session withdrew the advice (SDK-FIXES) and is finding the cause first (suspect: param_gen_variants).

> **Paused again 2026-12-19 ~23:40** (owner's focus is on Top Spin 3, Forza 3, Knights Contract). Nothing running or
> queued; main and the SDK `graw` branch (314021f8, offline-shaders merged, its new switches off) are pushed.
> - **Cold shader run (NOTES 53, cold6 / cold7):** campaign 18 libraries made while playing, front end 6, multiplayer
>   19-21 (169-302 ms each, worst frame 534 ms, was 1117 before the merge). The logging says "other libraries (0):
>   none" for each: the map's game-made pixel shaders (C9437C62, 29171ADD, 915F2527, 2447DB28, CCC7B478, BE0D67AF,
>   EDADD591, E4F08314) get no fragment library for the vertex shaders they meet (masks FFF0FFFF / 7FFC7FFF /
>   3FFC3FFF). Campaign: the 0x2400 variants of vs 3D778461 / 4174C674 / BBF18A9A / 7F2F85DF and ps 3445071A.
> - **Owner's target (ORDER 21:20): 0 builds in play on a cold first boot**, every mode. Plan: hand each run-time
>   shader to `PrepareGuestShader` at creation, and for the late ones a `RunGuestShaderSetupJob` that calls the
>   game's compiler on the known inputs at setup. The SDK session is paused too, so SDK changes go on our own
>   `graw` branch. Keep the three offline main-pass switches off (KC: 90 libraries in play against 7).
>   Proof: empty-cache tour of the front end, campaign mission 1 and a later one, MP on two maps.
> - **Glitch sweep (16:9, 21:9):** none found. The red puffs in MP are the game's bullet tracers (draw hidden,
>   texture dumped: NOTES 53). Not reached: later missions, cutscenes, water, smoke.
> - **Keycap check (coordinator, after Forza 3's Enter keycap):** not done. Snap the campaign's "[Bksp] Back
>   [Enter] Select" bar and other key prompts at 16:9 / 21:9: even gaps, nothing touching, no leftover pad pictures.
> - **Native Linux build (RECOMP_BRIEF Stage C):** after stutter and glitches, the FIFA Street 3 way (WSL build,
>   `tools/make_release_linux.sh`, Top Spin 3's scripts as template), all programs. Deck after TS3, KC, Forza 3.

The owner paused GRAW until after the weekly reset (Dec 25). Nothing is running or queued. Main is pushed
(see `git log`); the SDK's `graw` branch is unchanged since 7efeacb1. All details are in NOTES 51.
- **Hitches:** done for this round. Not tried yet: the SDK session's offline-shader switches (origin/offline-shaders
  d5c68680 / 6c81b150: `vulkan_offline_draw_needed_only`, `vulkan_offline_background_vertex_first`, the multiplayer
  pattern list "1,3,7,F", and the three main-pass switches `vulkan_offline_ps_inputs_from_vs`,
  `vulkan_offline_param_gen_variants`, `vulkan_offline_vertex_fetch_baked` (-13 to -14 % in its measurement)).
  Done 2026-12-19 23:00: merged into `graw` (SDK 314021f8, switches off), cold7 run, lines sent (NOTES 53).
  Waiting for the SDK session: prepare a game-made pixel shader's fragment libraries for the vertex shaders it
  meets (multiplayer play still builds 19, 169-302 ms each).
- **Mouse camera:** written for the campaign and multiplayer (2026-12-21, NOTES 58): an exact angle per mouse count
  in the camera's own turn. Proven in the campaign at 60, 120 and unlocked, slow stick too (NOTES 64, 65), and in multiplayer (NOTES 66).
- **Unlocked frame rate:** 237-273 FPS at 720p (the GPU command thread's limit), 143-149 at 4K (the GPU's), walking speed as at 60
  (NOTES 66). Left: 30 short starts. It becomes the PC default once those pass.
- **Steam Deck:** Training holds 60 standing and walking (38 and 42 at first; NOTES 66). Next: watts, then other missions.
- **Custom pause menu:** the stock menus are mapped (NOTES 61); the shared one is being built in the SDK
  (`_shared/PAUSE-MENU.md`).
- **Mouse in menus / keyboard prompts:** done for the campaign (title, before a mission, pause: ymenu1; "[Bksp] Back
  [Enter] Select" on the bar: axkp1, `graw_campaign_key_prompts`). The multiplayer in-match menu's
  signal and pointing at rows in Red Storm's menus are written, not run yet (NOTES 59). Open: the pad pictures beside
  the words.
- **Campaign Hor+:** works for the world (`graw_wide_aspect_test`, the aspect given to sub_8212B1B0 from
  sub_821820C8: cwide2, cwin2). The SDK's draw-time `wide_projection_vs` isn't needed for the campaign.
  Menus and HUD at their own shape (`graw_campaign_wide_hud`, 163102E6:s). Open: the HUD's corners to the sides
  (cwin2: they stay centred). Next: `tests/input/camp_wide_window.txt` with `--debug_log_ui_extents=40`:
  `powershell -File C:\Users\Simon\AppData\Local\Temp\claude\s\060525948159\scratchpad\day46.ps1`
  (edit the name and add the switch).
- **MP HUD at the edges:** done (wide_mp219h / i, `graw_mp_wide_hud`).
- **HUD font (IKE01b):** readable from Yeti.big (NOTES 72: grey pictures in zlib, not outlines); the port's reader isn't written yet.
- **RecompLauncher:** ready (NOTES 52), done during the pause at the owner's request: manifest, launcher variables,
  `tools\package.ps1`, `tools\launcher_test.ps1`. Left to the owner: a release, the catalog, `dumps`, a real launcher run.
- Owner: delete the stray empty file `F:\Xbox` when convenient.

Written 2026-12-17. Shared brief for the four parallel ports: `F:\Xbox 360 Recomps\RECOMP_BRIEF.md`; its rules
and the Forza 3 brief's rules and "learned the hard way" list apply here. Stages, in order, never mixed:

1. **Stage A: 1:1 on Windows.** Exactly what an Xbox 360 runs: 1280x720, same frame rate, game speed, audio,
   menus, saves, every mode. Only fixes that make the PC match the console, each with evidence and a switch.
   The owner signs Stage A off.
2. **Stage B: native PC port.** Every default reproduces the console; each feature is an option.
3. **Stage C: Steam Deck, locked 60** at 1280x800/720, after the Windows port is right.

Method: static recompilation of both of the disc's programs with the owner's ReXGlue SDK fork (branch `graw`,
from `fifastreet3`, submodule `third_party/rexglue-sdk`), linked against its Xbox 360 runtime. Templates:
FIFA Street 3 (layout, tools, test loop), Forza 3 (newer SDK work to cherry-pick), Super Odyssey (the bar for
a native-feeling port). GRAW 2 is ported at the same time in `..\GRAW2`; engine findings go to
`..\_shared\GRAW-ENGINE.md`, SDK fixes to `..\_shared\SDK-FIXES.md`.

---

## 1. What is different about GRAW (from [docs/ANALYSIS.md](docs/ANALYSIS.md))

- **Two programs, two engines.** `default.xex` (Red Storm: front end, multiplayer, co-op, Havok) and
  `Yeti_Final_Xenon.exe` (Ubisoft Paris YETI: the campaign, Novodex). The front end launches the campaign with
  `XamLoaderLaunchTitle`, the campaign returns with `DEFAULT.XEX -returnfromgame`. So: two host exes,
  `graw.exe` and `graw_campaign.exe`, one CMake project, one SDK build. The host starts the other exe with the
  launch data when the game switches (`src/graw_app.h`); the player sees one game with a short reload, as on
  the console. Stage B may smooth that (one window kept across the switch).
- **A third program for multiplayer.** default.xex launches `GR3Xenon_Release.exe` (a different build of the
  Red Storm code) for multiplayer: plain, `-instantaction`, `-acceptedinvite` (NOTES / ANALYSIS). It needs its
  own codegen and host exe (`graw_mp.exe`) before multiplayer/co-op can be tested; after the campaign works.
- **Every Stage B feature is needed twice**, once per engine: resolution, ultra-wide (FOV, HUD), PC SETTINGS,
  EXIT GAME, shader preparation. The front end's menus are where PC SETTINGS and EXIT GAME live.
- **Shaders:** the campaign's are compiled offline into `NewYetiShadersX360.sdf` (enumerable from the file);
  the front end compiles HLSL at run time with the XDK's D3DX compiler inside the XEX (shader prep there =
  run its own compiler on its own sources, or record).
- 2006 title, Nov 2005 XDK: early-era D3D, likely heavier per frame than its look suggests (HDR, shadow maps).

## 2. What I need from the owner

Nothing to start. Later:
1. **Title update:** none is on the disc. If one exists and the owner has it (a TU file or `default.xexp`), it
   decides the 1:1 target ("what a patched console runs").
2. Real console footage or a capture for the 1:1 reference, if the owner has any (otherwise public 360 footage
   and Xenia Canary set for accuracy, copied into `work/xenia`).
3. Play tests when menus and missions work (the owner plays, I measure).

## 3. Stage A phases

| Phase | Done when | State |
|---|---|---|
| 0. Setup | `rexglue` builds; project from FIFA Street 3's layout; SDK branch `graw` | **done** 2026-12-17 |
| 1. Know the game | `docs/ANALYSIS.md`, `config/supported-discs.json` | **done** 2026-12-17 |
| 2. Clean codegen | 0 unresolved calls, 0 fatal stubs, both exes link; every switch checked against its table | **done** 2026-12-17 (`tools/check_switches.py`: 466 + 388 + 466 switches, 0 wrong; multiplayer exe added; `tools/scan_far_ptrs.py` for the campaign's script natives) |
| 3. Boot | Front end: logos, attract movie, title, main menu. Campaign started from the menu. Numbered boot log in NOTES.md, scripted test loop | **done** 2026-12-17: title, main menu, hand-over to the campaign, campaign menu, first mission (via Missions) at 60 fps |
| 4. Everything works | Menus; a campaign mission start to finish; co-op and multiplayer offline (system link / split screen if the game has it); audio; all movies; controller and rumble; profile and saves; Xbox Live menus fail as on a console without Live | in progress: New game, saves, Load game, campaign <-> front end, multiplayer menus + Local Play co-op match, 10-min soak, audio output all work (NOTES 14-24). Not done: a whole mission played through (needs a person), audio listened to, Deck (SSH to it is off) |
| 5. Prove 1:1 | Same-spot pictures vs the reference, timing, audio, input latency, 2 h without a crash | |
| 6. Package | Portable folder, both exes, no game files, RecompLauncher manifest | |

Order inside phase 4: the campaign first (it is the game), then the front end's other modes.

## 4. Stage B (after the owner signs Stage A)

Same recipe as FIFA Street 3 / Super Odyssey: a setting (default = console), a row in the in-game PC SETTINGS
page, the same row in the launcher and in `packaging/recomplauncher.json`, a 1:1 off-test, a release-notes line.

- Status 2026-12-18 night: render scale 2x-4x matches 1x (NOTES 35-37), 120/144 Hz at real speed (NOTES 36),
  shaders prepared before play, 0 compiles while playing on a fresh install (NOTES 38). Campaign pause rows done
  (NOTES 40). Installer done, old launcher removed (NOTES 41). Settings and input layers in,
  keyboard and mouse with GRAW PC keys (NOTES 42). PC SETTINGS drawn by the game's own pages in the
  campaign, front end and multiplayer pause, overlay only behind a test switch (NOTES 43); changes wait for Apply with the game's Yes / No questions, Restore defaults (NOTES 44); keys changeable on the pages, B Back on the front end's bar (NOTES 45). 2026-12-19: SDK offline-shaders merged (NOTES 46); performance overlay in GRAW's style with the HUD map (NOTES 47); multiplayer's first match load on a cold driver fixed (17.5 s -> 365 ms; centre masks "1" + the SDK's stored masks, NOTES 48); wide windows keep the 16:9 picture with bars (NOTES 50); campaign camera found as the sound listener's copy (NOTES 49); both engines' projections measured; multiplayer's cameras (fixed horizontal FOV) found in the heap (NOTES 50). Next: the mouse into the camera (yaw / pitch scan, tools/yawscan.py), mouse in the menus, key names in the prompts, the HUD font for the overlay (IKE01b in magma.glb / Yeti.big, NOTES 47), ultra-wide.
- Resolution / render scale up to 4K and 8K (draw fewer lines at a larger draw scale where the game has no
  memory for more pixels).
- Ultra-wide 16:10 / 21:9 / 32:9: FOV, HUD at the edges, menus and movies placed sensibly, world filled. Both
  engines.
- Shaders prepared before play: campaign from the .sdf; front end from its HLSL sources and recorded states;
  pipeline seed + merge, scripted tours of every mission and menu; measured as pipeline builds during play on
  a cold driver cache.
- PC SETTINGS inside the game's own menus (front end), built from its own files at run time; EXIT GAME in the
  main and pause menus with the game's Yes/No popup; icon from the player's files.
- Frame rate above 60 at real game speed (option), SDL controllers with the right button pictures, keyboard and
  mouse, in-app updater, RecompLauncher.

## 5. Stage C: Steam Deck

Measure early (as soon as a mission runs): FIFA Street 3's Deck A/B method, `_shared\locks\deck.lock`. If the
console runs the campaign at 30, say so and ask the owner before making 60 the Deck default.

## 6. Risks

- **The handover between the two programs**: launch data format and timing unknown until it runs.
- **Codegen bugs that give no warning** (like the 64 KB-boundary jump table found on day one): every new
  crash is first checked against the generated code, and `tools/check_switches.py` runs after every codegen.
- **Run-time shader compilation in the front end** may stall on first use (Stage B: prepare).
- **Deck performance** of a 2006 HDR engine under emulated EDRAM: unknown until measured.
