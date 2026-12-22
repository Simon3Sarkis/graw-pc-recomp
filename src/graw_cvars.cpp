// GRAW host settings shared by graw.exe and graw_campaign.exe.
#include <rex/cvar.h>

REXCVAR_DEFINE_STRING(graw_launch_data, "", "GRAW",
                      "Launch data file handed over by the other GRAW program (set by it, not by hand)");
REXCVAR_DEFINE_INT32(graw_launch_flags, 0, "GRAW", "XamLoaderLaunchTitle flags handed over by the other program");
REXCVAR_DEFINE_STRING(graw_launched_input_script, "", "GRAW",
                      "Tests: input script for the program this one launches (the own script is not passed on)");
REXCVAR_DEFINE_BOOL(graw_relaunch, true, "GRAW",
                    "Start the other GRAW program when the game switches to it (front end <-> campaign)");
REXCVAR_DEFINE_STRING(graw_mp_centroid_patterns, "1", "GRAW",
                      "The multiplayer program's own vulkan_offline_centroid_patterns (the centre masks prepared "
                      "for each pixel shader; the stored pipelines' own masks are added by the SDK's "
                      "vulkan_offline_stored_centroid_masks). \"1\" (default): the first match load on a cold "
                      "driver holds at most 365 ms (was 17.5 s), nothing built in play (cold4_mp, NOTES 48). "
                      "Empty = the config's list, as the campaign")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_BOOL(graw_mp_host_half_pixel_offset, false, "GRAW",
                    "Multiplayer program above 1x: keep the SDK's half-HOST-pixel offset "
                    "(draw_resolution_scaled_half_pixel_offset). Off (default): half a guest pixel with the "
                    "SDK's edge fill, as at 1x; the host-pixel offset left the last host row and column of the "
                    "bloom pass unwritten and its blur spread old memory into coloured noise along the bottom "
                    "and right edges (NOTES 37). The campaign keeps the SDK default (no seams at its tile edges).");

REXCVAR_DEFINE_DOUBLE(graw_wide_aspect_test, 0.0, "GRAW/Debug",
                      "Multiplayer test: draw the world for this picture shape (e.g. 2.3704 for 21:9) with more "
                      "at the sides (Hor+); 0 = off. The match HUD follows with graw_mp_wide_hud; menus and "
                      "the front end are not placed yet (stretched)");
REXCVAR_DEFINE_BOOL(graw_mp_wide_hud, true, "GRAW",
                    "Multiplayer on a wide picture (graw_wide_aspect_test): the match HUD at its own shape, its "
                    "corners at the picture's sides (off = stretched with the picture)");
REXCVAR_DEFINE_BOOL(graw_campaign_wide_hud, true, "GRAW",
                    "Campaign on a wide picture (graw_wide_aspect_test): the HUD and menus at their own shape, "
                    "the HUD's corners at the picture's sides, as in multiplayer (off = stretched with the picture)");

REXCVAR_DEFINE_INT32(graw_fence_pause_us, 0, "GRAW",
                     "Sleep this many microseconds each time Direct3D's wait for the GPU asks whether to go on waiting, "
                     "instead of spinning (0 = spins, as the console). 100 saved Forza 3 2.4 W on the Steam Deck");
REXCVAR_DEFINE_INT32(graw_fence_spin_pauses, 0, "GRAW",
                     "PAUSE instructions for each turn of Direct3D's wait for the GPU: it still spins, but does less work "
                     "(0 = as the console)");
REXCVAR_DEFINE_BOOL(graw_log_fence_waits, false, "GRAW/Debug",
                    "Every 2 s, log how long the game waited for the GPU (fence, room in the command ring)");
REXCVAR_DEFINE_DOUBLE(graw_campaign_fov, 70.0, "GRAW",
                      "Campaign: how wide the player's own view is, in degrees across a 16:9 picture (70 = the console's, "
                      "up to 110). Aiming keeps part of it, a scope's zoom and the cutscenes stay as they are");
REXCVAR_DEFINE_BOOL(graw_mouse_aim, true, "GRAW",
                    "The mouse turns the camera itself, by the same angle for every count (graw_mouse_degrees times "
                    "mnk_sensitivity): no imitated stick, no smoothing, no pull. Off = the mouse moves the right "
                    "stick, as before (NOTES 58)");
REXCVAR_DEFINE_DOUBLE(graw_mouse_degrees, 0.022, "GRAW",
                      "Direct mouse aim: degrees the camera turns for one mouse count at sensitivity 1")
    .range(0.001, 1.0);
REXCVAR_DEFINE_DOUBLE(graw_mouse_aim_ratio, 1.0, "GRAW",
                      "Direct mouse aim: the sensitivity while aiming (left trigger, scopes), as a share of the "
                      "normal one; 1 = the same angle per count at every zoom")
    .range(0.05, 5.0);
REXCVAR_DEFINE_BOOL(graw_mouse_aim_assist, false, "GRAW",
                    "Direct mouse aim: keep the game's aim assist pulling the camera to a target (made for a stick)");
REXCVAR_DEFINE_BOOL(graw_high_fps_slow_turns, true, "GRAW",
                    "Campaign above 60 FPS: the stick's slow turns still turn the camera. The game drops turns under "
                    "0.001 rad a frame, which at high frame rates is much of the stick (off = as the game does)");
REXCVAR_DEFINE_BOOL(graw_log_mouse_aim, false, "GRAW/Debug",
                    "Log every turn the direct mouse aim makes: angles, frame time, aiming or not");
