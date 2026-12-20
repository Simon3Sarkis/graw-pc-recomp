Tom Clancy's Ghost Recon Advanced Warfighter: PC port
====================================================

A static recompilation of the Xbox 360 version of Ghost Recon Advanced Warfighter (Red Storm / Ubisoft
Paris, 2006) into native Windows and Linux programs (Steam Deck included). It contains no game files:
you need your own copy of the game (Xbox 360, USA / Europe), as a disc image (.iso) or a folder with
its files (default.xex, Yeti_Final_Xenon.exe and GR3Xenon_Release.exe).

With RecompLauncher
-------------------
Add the game, give Easy Setup your disc image or folder, press Play. The launcher keeps the saves
(its data folder) and the settings (graw.user.toml) and shows the PC settings on the game's page.
The shader cache can be cleared there.

Without it
----------
Start graw.exe. A small setup window asks for your disc image, installs the game, prepares the shaders
and makes shortcuts. The campaign and multiplayer programs (graw_campaign.exe, graw_mp.exe) are started
by the front end as on the console. Saves, caches and settings stay next to the programs.

Linux and Steam Deck
--------------------
The tarball and the AppImage hold the same folder (graw, graw_campaign and graw_mp in usr/bin). Start
AppRun (or the AppImage) with your game:
  ./AppRun --game_data_root=/path/to/game-folder
(or put game_data_root = "/path/to/game-folder" in graw.user.toml in the data folder). Saves, settings
(graw.user.toml), shaders and logs go to ~/.local/share/graw, or to RecompLauncher's data folder when it
starts the game; a portable.txt next to AppRun keeps them beside it. Needs glibc 2.38 or newer, a CPU
with AVX2 and Vulkan 1.1.

Settings
--------
PC SETTINGS in the game's own menus. Your choices go to graw.user.toml; graw.toml, graw_campaign.toml
and graw_mp.toml hold the shipped defaults and are replaced by an update.

Logs are in "logs". The project and its source: https://github.com/Simon3Sarkis/graw-pc-recomp
