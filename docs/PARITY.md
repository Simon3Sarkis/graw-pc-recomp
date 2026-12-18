# GRAW: parity with the console (Stage A)

Every difference from the console, found or suspected, and every switch that changes stock behaviour.
"Checked against" says what the comparison was made with (console footage, Xenia Canary, the game's own code).

## Switches that change stock behaviour

| Switch (where) | Value | Stock | Why | Checked against |
|---|---|---|---|---|
| `guest_swap_limit_hz` (config/graw.runtime.toml) | 60 | 0 (no cap) | Front end presents with D3DPRESENT_INTERVAL_IMMEDIATE (NOTES boot 6); unheld it swaps ~2,600 times a second | Game code (0x82383E68), Xenia's `framerate_limit` rule. Console footage: 360 runs unlocked ~28 fps with tearing, One X 60 (see below) |
| `vsync`, `vblank_from_display` | true | - | Real 60 Hz guest vblank (the SDK's vsync off fires vblank at 1000 Hz) | FIFA Street 3 / Skate 1 findings |
| `async_shader_compilation` (config/graw.runtime.toml) | false | true | Async placeholder draws left the MP world black ~55 s on a cold cache; sync draws it right at once, same hitches | Runs mp8-mp10 (NOTES boot 23) |
| `graw_pc_menu_rows` (src/graw_pc_menu.cpp) | on | off | Owner's item 3: PC Settings and Exit Game in the game's own main menu (rows 4 and 5, with descriptions) and the multiplayer pause menu (last rows); Exit Game asks with the game's own ACCEPT/CANCEL popup and closes the game | pcrow1, mppause2 snaps; Multiplayer row unchanged (pcrow_mp1) |

## Known or suspected differences

| What | Status | Notes |
|---|---|---|
| Title screen image sits inside a teal-bordered frame (boot 11 snaps) | same on console | ZetaMage 360 capture 0:20 |
| Frame rate in play | **differs, owner chose 60 (2026-12-17)** | 360: unlocked, mean 28 fps, 57% of frames torn (VG Tech). One X back-compat: ~54-60, no tearing. Ours: 60.0 capped, no tearing (= One X). Owner: keep 60 |
| Campaign exe (Yeti) | runs: menu, first mission at 60 fps | NOTES boot 10-12 |
| Vulkan shadows drawn as green dither | fixed (SDK forza3 80c45906) | D3D12 had them right; compare with Xenia still |
| D3D12: HUD border frame and minimap garbage | open (we use Vulkan) | run mis_d3d |
| Save-name keyboard | pad works (SDK f48ea0d3) | console's is a full-screen pad keyboard (0:51); ours is a host dialog with a key grid: same buttons (A, X backspace, Y space, START done, B back), different look |
| New game returns to the Campaign menu after the name | fixed (SDK 324d6bd2, headless keyboard byte swap) | now reaches Difficulty selection like the console 0:54 (NOTES boot 14) |
| Multiplayer exe (GR3Xenon_Release) | runs: menus, Local Play co-op match at 60 fps | System Link: "Network Connection Unplugged", as a console without a cable (NOTES boot 21) |
| First play of a scene with a cold shader cache | fixed (switch above) | world was black ~55 s with async placeholder draws; first-use build hitches (130-420 ms) remain until Stage B builds all shaders first |
| Plugging in a controller mid-game | 1.6 s stall | SDL device add on the game's input thread (soak2); not seen on console |
| Audio | produced at real speed, 6 channels, no dropouts (NOTES boot 22) | not listened to by a person |
| Saves | New game writes GRAW.sav, "Saving content" box, mission starts by itself (console 1:09); Load game works | save dates were UTC: fixed (SDK 4b7bd063) |
| ESRB notice "Game experience may change during online play" | match | ESRB.bik plays after the Ubisoft logo (NOTES boot 16) |
| Main menu, Campaign menu, Difficulty selection, Training start | match | ZetaMage 360 capture 0:22, 0:34, 0:54, 1:32 |
| "Retrieving data from storage device" box after New game | not seen in our snaps | console 0:43; ours enumerates 0 saves at once |
| Loading picture with a tip before a mission | game shows it only on long loads | ours loads in ~1.5 s, so it's skipped; at DVD speed it shows as on the console (NOTES boot 18). Not changed |
| Campaign -> front end | works: leave-campaign prompt, straight to MAIN MENU | NOTES boot 19 |
| Instant Action | works: straight to Identity Setup / lobby | NOTES boot 25 |
| HUD frame in Training (thin frame, stance icon) | match on Vulkan | was cyan block noise in ~1 run in 4 (a late menu resolve over the HUD textures); fixed by SDK switch `gpu_resolve_yields_to_newer_cpu_writes` (on; off = old behaviour). ZetaMage 1:40-1:54. D3D12 still garbled (NOTES 26c) |

## Console references

- ZetaMage, Xbox 360 720p60 (youtube.com/watch?v=lRjZvAeEV4Y): boot, menus, New game flow, Training.
- VG Tech Xbox 360 vs One stats (youtube.com/watch?v=nVc1WAtlPYE and its stats sheet): frame rate and tearing.
- Digital Foundry back-compat (youtube.com/watch?v=xYvM5ddSWMM).
- Mahalo Training (dKTJryJXl18) and Mission 1 (JYEGj3Ah-W0), Ermacgerd 360 longplay (C7ar8YbzFOI).
