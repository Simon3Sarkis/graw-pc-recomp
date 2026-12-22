# GRAW: parity with the console (Stage A)

Every difference from the console, found or suspected, and every switch that changes stock behaviour.
"Checked against" says what the comparison was made with (console footage, Xenia Canary, the game's own code).

## Switches that change stock behaviour

| Switch (where) | Value | Stock | Why | Checked against |
|---|---|---|---|---|
| `guest_swap_limit_hz` (config/graw.runtime.toml) | 60 | 0 (no cap) | Front end presents with D3DPRESENT_INTERVAL_IMMEDIATE (NOTES boot 6); unheld it swaps ~2,600 times a second | Game code (0x82383E68), Xenia's `framerate_limit` rule. Console footage: 360 runs unlocked ~28 fps with tearing, One X 60 (see below) |
| `vsync`, `vblank_from_display` | true | - | Real 60 Hz guest vblank (the SDK's vsync off fires vblank at 1000 Hz) | FIFA Street 3 / Skate 1 findings |
| `async_shader_compilation` (config/graw.runtime.toml) | false | true | Async placeholder draws left the MP world black ~55 s on a cold cache; sync draws it right at once, same hitches | Runs mp8-mp10 (NOTES boot 23) |
| `graw_pc_menu_rows` (src/graw_pc_menu.cpp) | on | off | Owner's item 3: PC Settings and Exit Game in the game's own main menu (rows 4 and 5, with descriptions) and the multiplayer pause menu (last rows); Exit Game asks with the game's own ACCEPT/CANCEL popup and closes the game; PC Settings turns the menu's list into the PC SETTINGS pages (NOTES 43) | pcrow1, mppause2 snaps; Multiplayer row unchanged (pcrow_mp1) |
| `graw_pause_rows` (src/graw_campaign_hooks.cpp) | on | off | Owner's item 4: PC settings (after Options) and Exit game (after Quit game) in the campaign pause menu; rows moved up to fit 8; Exit game asks with the game's own Quit popup, Yes closes the game; PC settings opens the game's own Options page as PC SETTINGS | Runs prow1-5, prowr1 (NOTES 40), nat7 (NOTES 43) |
| `graw_setup`, `graw_gpu_check` (src/graw_install.cpp) | on | - | Owner's round 2: the setup window on a first start (disc check, install, shaders, shortcuts) and a shader update after a graphics driver change; nothing the game sees | Run inst1 (NOTES 41) |
| `achievement_overlays` (SDK, perf-overlay 5848bb4e) | false | console shows achievement pop-ups | Shared plan for all ports (ORDER.md: achievement pop-ups out); unlocks are still recorded | NOTES 47 |
| `show_fps_counter` / `show_fps_counter_detail` (SDK overlay, GRAW theme src/graw_perf_overlay.cpp) | off / Basic | - (PC only) | Performance overlay Off / Basic / Advanced on PC SETTINGS > Display, kept off the HUD | po_c169, po_fe169 (NOTES 47) |
| `fullscreen` (config) | true (borderless) | - | Owner: first start at the display's own size and refresh rate (was windowed); tests windowed | inst1: 2560x1440, no caption |
| `mnk_mode`, `mnk_mouse`, `keybind_*` (config) | on, GRAW PC keys | console has no keyboard | Owner's round 3: keyboard and mouse as the pad (docs/CONTROLS.md); nothing the game sees but pad presses | keys2 (NOTES 42); keys changeable on PC SETTINGS > Controls (NOTES 45, key3 / ckey1 / mkey3) |
| PC SETTINGS on the game's own pages (src/graw_settings.*, NOTES 43-44) | on | - | Owner: no overlay; the campaign's Options page, the front end's main menu list and the multiplayer Start Menu list show the settings; changes wait for Apply (X, or the Apply changes row), leaving with changes asks Yes / No (No puts the old settings back), Restore defaults asks too; rows read only at the start are named in the question. Red Storm asks with the game's own ACCEPT / CANCEL popup, the campaign with a question page of its Options page | nat7, fen6, mpn8 (NOTES 43); cask3, fap5, map4 (NOTES 44) |
| `graw_mouse_aim` (src/graw_campaign_aim.cpp, src/graw_mp_hooks.cpp) | on (mouse only) | no mouse | The mouse turns the camera by an exact angle per count instead of playing the right stick; a pad is unchanged; off = the stick path | Campaign: maim_60_b, maim_u_a, the same angle per count at 60 and unlocked, hip and aimed (NOTES 64). Multiplayer: dmmp (Deck), right, left, down and aimed turn the right way by the same angle (NOTES 66) |
| `graw_mouse_aim_assist` (src/graw_cvars.cpp) | off | the stick's pull | Campaign: the game's pull towards targets while the mouse aims; the stick keeps it | not run yet; NOTES 58 |
| `mnk_click_aim` (SDK) | on (mouse only) | - | The frame a click is played in gets only the movement up to the click | not run yet; NOTES 58 |
| `frame_rate_unlocked` (SDK) | off | 60 | "Unlocked" on Frame rate: no swap cap, the vblank comes when it is waited for (`vblank_on_demand`), real frames only | Campaign, RTX 4090: 237-273 FPS at 720p, 143-149 at 4K; the soldier walks the same distance as at 60 to the pixel (NOTES 66). Thirty starts being checked |
| `gpu_command_thread_cpu`, `vulkan_submit_thread` (SDK) | 0 and on in the Linux packages; -1, off on Windows | - | Steam Deck: the SDK's GPU command thread stays on core 0, and submitting has its own thread; the same commands in the same order | Deck runs, pictures of the same spot (NOTES 64) |
| `vulkan_storage_image_texture_loads` (SDK) | on | off | Above 1x: textures the game has just drawn are untiled straight into the image, no copy | Campaign at 4K: with the game paused, on and off differ no more than two stock pictures do (film grain; px4k_a, NOTES 65). Multiplayer at 4K: right by eye (mx4k_a) |
| `vulkan_storage_image_texture_loads_unscaled` (SDK) | on in the Linux packages, off on Windows | off | The row above at 1x | px720_a: no more difference than two stock pictures; 3.5 FPS on the Deck (NOTES 65) |
| `rt_skip_overwritten_transfers` (SDK) | on | the console has one video memory, nothing to copy | Contents a draw covers completely are not copied in from the target that owned the memory first | Paused picture on / off at 720p and 4K: no more difference than between two alike; Deck +2 FPS (NOTES 66) |
| `vulkan_direct_resolve_msaa4x`, `vulkan_direct_resolve_fast32` (SDK) | on (work at 1x only) | the console resolves in one step | Render target to guest memory in one compute pass instead of two. Four of forty 4x depth columns are read from the right row (the stock shader reads one row too low) | Shaders compared bit by bit on the CPU, paused pictures, Deck 58-60 -> 60 FPS (NOTES 66) |
| `vulkan_merge_bands` (SDK) | off | the console draws the 4x MSAA scene once per band of the picture (three times) | The scene is drawn once, into targets of the whole height; each band's resolve reads its own lines | Deck, one run: 60 FPS both ways, 14.7 -> 10.3 W; the exact picture comparison on the PC is still to come (NOTES 67) |
| `vblank_waits_for_late_frames` (SDK) | off; on in the Linux packages | the vblank on a fixed grid | At a fixed rate the vblank waits for a late frame (at most one period) and the next ones make up for it: a frame 1 ms late costs 1 ms, not 16.7 | Deck: frames over 25 ms 8.2 -> 0.1 % (NOTES 66) |
| `present_thread` (SDK) | off | off | The present on a thread of its own | no gain on the Deck (NOTES 65) |
| `graw_fence_spin_pauses` (src/graw_fence_wait.h) | 0 = off | the game spins | N PAUSE instructions per turn of the game's GPU wait, no sleep | no gain on the Deck (NOTES 65) |
| `graw_pause_own`, `graw_pause_pick` (src/graw_campaign_hooks.cpp) | off | the game's pause list | Campaign: the list isn't drawn and takes its picks from the shared pause menu to come | NOTES 65 |
| `graw_fence_pause_us` (src/graw_fence_wait.h) | 0 = off | the game spins | A sleep in the game's GPU waits. Deck, with the late-frame tick: 1.1-1.8 W less, same frame rate (NOTES 66); without the tick it cost frames (NOTES 64) | pf_100, pf_30, lp_100, lp_100b, lp_30 |
| `graw_high_fps_slow_turns` (src/graw_campaign_aim.cpp) | on (above 60 FPS only) | turns under 0.001 rad a frame are dropped | Campaign: the limit shrinks with the frame time, so a slow stick still turns the camera at high frame rates | mstick_60_a, mstick_u_a: the same turn at 60 and unlocked (NOTES 65) |
| `graw_campaign_fov` (src/graw_campaign_hooks.cpp) | 70 = as the console | 70 degrees across at 16:9 | Campaign: a wider view for the player's own camera; scopes and cutscenes as they were | fov70_a, fov90_a: wider from the hip and aimed, the scope as it was (NOTES 65); cutscenes not looked at |
| `menu_cursor`, `menu_cursor_scale` (src/graw_menu_mouse.cpp) | on, 1.0 | no mouse | A cursor in the game's style in its menus, after the mouse moves; hidden in play and with a pad | not run yet; NOTES 62 |
| Pointer on the rows of Red Storm's menus (src/graw_rs_menu.h, with `graw_menu_mouse`) | on | pad only | Front end and multiplayer: the pointer chooses the row it is on | Multiplayer: dmmp, main menu and lobby (NOTES 66). Not run: the front end, the in-match menu |
| `graw_settings_overlay` (src/graw_settings.cpp) | off | - | Test only: PC settings opens the SDK's overlay instead of the game's pages; never for players | - |
| First-start internal resolution (src/graw_launcher.cpp `ApplyDisplayDefaults`) | display height / 720, rounded up (1440p 2x, 4K 3x) | 1x | Owner: internal resolution matches the display until chosen in PC SETTINGS; 2x-4x match 1x (NOTES 35-37) | inst1_start2 (NOTES 41) |
| `guest_swap_limit_follows_refresh` (config) | true | - | The 60 cap rises to the frame rate the player picks (120 / 144); 60 stays the default | Runs hz120a-d / hz144a-d: same place at the same times as 60 (NOTES 36) |
| `draw_resolution_scaled_pixel_position_center`, `draw_resolution_guest_center_ps` (config) | on / 4 exposure shaders | off / empty | Above 1x only: no tile-end seams; exposure computed at the console's pixel centres (was 15% darker) | 1x runs, same spots: 2x/3x/4x 1.001 (NOTES 35-36) |
| `graw_mp_host_half_pixel_offset` (src/graw_cvars.cpp) | off | SDK on | Above 1x, multiplayer only: half a guest pixel (console) instead of half a host pixel; the latter gave coloured noise at the bottom/right edges | 1x runs (NOTES 37) |
| `game_has_1080p_mode` (config) | false | true | Launcher hides 1920 x 1080: the game draws 1280x720 in its 1080p mode too | Frontbuffer size in all three programs (NOTES 37) |
| `vulkan_offline_pipelines`, `vulkan_offline_centroid_patterns` (config) | true / '1F,7F,FF,F,7,3,1' | false | Shader libraries made at start, no compile while playing | Fresh-install proof, brightness 1.000 of stock runs (NOTES 38) |
| `video_mode_follows_window` (SDK 215a7f06, config) | false | true (SDK's) | A 21:9 / 16:10 / 32:9 window kept the 1280x720 picture stretched; false keeps the 720p mode, so the picture keeps its 16:9 shape with bars. A wider view (Hor+) is not done yet | uw_c219 / uw_mp219 (stretched), po_fe329 (bars); NOTES 50 |
| `graw_wide_aspect_test` (src/graw_mp_hooks.cpp, src/graw_campaign_hooks.cpp, test only) | 0 (off) | - | Hor+ trial: multiplayer's cameras' FOV widened for the frustum call; the campaign's screen views (16:9 viewports) given the picture's shape as the aspect of their projection (sub_8212B1B0 from sub_821820C8); a wider render target; multiplayer's HUD placed by `graw_mp_wide_hud`, the campaign's not yet; menus not yet | wide_mp219 / wide_mp329 guest frames, cwide2; NOTES 50, 51 |
| `graw_mp_wide_hud` (src/graw_app.h) | on (only with a wide picture) | HUD at 16:9 | Multiplayer at a wide shape: the match HUD's own shader (C2BAA63F, screen pixels) drawn at 16:9 width (SDK `ui_squeeze_vs` mode r about the frame's centre), its corner pieces to the picture's sides (`ui_wide_hud`); off = stretched | wide_mp219e-h present captures (2520x1080); NOTES 51 |
| `graw_campaign_wide_hud` (src/graw_app.h) | on (only with a wide picture) | HUD at 16:9 | Campaign at a wide shape: meant to place the HUD as `graw_mp_wide_hud` does; the multiplayer HUD's shaders are not the campaign's (chud1), so for now it changes nothing | chud1; NOTES 51 |
| `graw_mp_centroid_patterns` (src/graw_cvars.cpp, multiplayer) | "1" | the config's 7 masks | First match load on a cold driver held 17.5 s; with "1" plus the SDK's stored masks its longest frame is 365 ms and nothing is built in play. Shaders only: the picture is the same | cold4_mp; NOTES 48 |
| `graw_menu_mouse` (src/graw_menu_mouse.cpp) | on | pad only in menus | Keyboard / mouse: in the front end's menus and the campaign's menus (title, before a mission, pause) the cursor is free, left click = A, right click = B, the wheel = up / down; in play the mouse is as before | pmouse1, pwatch1, ymenu1; NOTES 51 |
| `graw_campaign_key_prompts` (src/graw_campaign_hooks.cpp) | on (only with keyboard prompts) | pad words | Campaign menus with the SDK's keyboard prompts: the button bar's words get the bound key in front ("[Bksp] Back", "[Enter] Select"; Accept / Continue / Cancel too); the pad pictures stay | axkp1; NOTES 51 |
| RecompLauncher (`RECOMPLAUNCHER`, `RECOMPLAUNCHER_DATA`, `_MODE`, `_PAD`; src/graw_launcher.cpp) | only when the launcher starts the game | nothing changes | Saves, cache and the hand-over file go to `RECOMPLAUNCHER_DATA`. The setup window installs in place. `bigpicture` starts full screen. The pad sets the first button pictures. The first graw.exe waits, without a window, for the whole chain of programs | launcher_test.ps1 (rltest) |
| Keyboard prompts on the button bar (graw_pc_menu.cpp; the SDK's `input_prompts`, auto) | the bound key as text, no pad picture, after a key or the mouse | the pad pictures | Front end and multiplayer menus: "[Backspace] Back  [Enter] Accept"; set as a page opens | pmouse1; NOTES 51 |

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
| First play of a scene with a cold shader cache | fixed (switches above) | world was black ~55 s with async placeholder draws (sync now); offline shaders: 0 compiles while playing on a fresh install; the first multiplayer match load freezes its loading screen ~18 s once (NOTES 38) |
| Cold shader run at defaults (2026-12-19, cold6 / cold7, empty store and driver cache) | open: multiplayer play | campaign and front end: 6-18 libraries made while playing (8-83 ms each), worst frames at screen changes (62-315 ms). Multiplayer: 19-21 made in play, worst 534 ms (1117 before the SDK merge), 184-317 ms frames in the match itself: the fragment libraries of the map's game-made shaders (NOTES 53). SDK fix pending |
| Glitch sweep at defaults, 16:9 and 21:9 (2026-12-19) | no glitches found | front end, Training, Old Town (16:9), Wharf at night (21:9). The red puffs in matches are the game's bullet tracers passing the camera (NOTES 53); not reached: later missions, cutscenes, water, smoke |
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
