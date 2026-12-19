# GRAW (Xbox 360) PC port: plan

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
