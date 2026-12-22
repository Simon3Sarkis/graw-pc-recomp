# Tom Clancy's Ghost Recon Advanced Warfighter: PC port

A static recompilation of the Xbox 360 version of Ghost Recon Advanced Warfighter (Red Storm / Ubisoft
Paris, 2006) into native Windows programs, built with a fork of the
[ReXGlue SDK](https://github.com/Simon3Sarkis/fifa-street-3-rexglue-sdk). It is made the same way as the
[FIFA Street 3](https://github.com/Simon3Sarkis/fifa-street-3-pc-recomp) and
[Forza Motorsport 3](https://github.com/Simon3Sarkis/forza-motorsport-3-pc-recomp) ports.

**Work in progress.** There are no releases or downloads yet.

## What it aims for

- **The Xbox 360 game, 1:1:** it plays and looks like it does on the console before anything is added.
- **A native PC install:** a small setup window checks your disc, installs the game, prepares the shaders
  and makes shortcuts. After that it starts like any PC game, under the game's own name and icon.
- **No shader stutter:** every shader is prepared at install, and again after a graphics driver update.
- **High resolutions:** the display's own resolution, up to 4K and beyond.
- **PC settings in the game's menus:** PC SETTINGS and EXIT GAME, applied without restarting.
- **Mouse, keyboard and controllers:** the PC version's keys (WASD, mouse aim, R to reload).
  Xbox, PlayStation, Switch and Steam controllers, with prompts that match the device in use.
- **60 FPS by default**, and higher frame rates at the right game speed.
- **A performance overlay** in the style of the game's HUD (Off / Basic / Advanced, F2), kept clear of the HUD.
- Later: a wider view on ultra-wide screens (today the picture keeps its 16:9 shape with bars) and the Steam Deck.

## Where it stands

- All three of the disc's programs run and hand over to each other as on the console: the front end and
  multiplayer (`graw.exe`, `graw_mp.exe`) and the campaign (`graw_campaign.exe`).
- Shaders are prepared before play: no shader builds while playing on a fresh install. The first multiplayer
  match load still takes long once.
- 2x, 3x and 4K internal resolution look like 1x, and 120 and 144 Hz keep the game's speed.
- PC SETTINGS and EXIT GAME are in the main menu and in the campaign and multiplayer pause menus. The
  settings pages are the game's own menu pages. Changes wait for Apply (X, or Apply changes), the game asks
  before leaving with changes (No puts the old settings back), and Restore defaults asks first. Settings that
  only take effect at the next start are named in the question. Keys are changed on the Controls page (A,
  then the new key; Escape keeps the old one).
- A first start installs the game from your disc, prepares shaders and makes shortcuts.
- Keyboard and mouse work, with keys after GRAW PC's ([docs/CONTROLS.md](docs/CONTROLS.md)), and the game
  switches between them and a controller by itself. The mouse turns the camera directly, and points at the rows of
  the multiplayer menus.

Details are in [PLAN.md](PLAN.md), [NOTES.md](NOTES.md) and [docs/PARITY.md](docs/PARITY.md).

## Bring your own game

**No game files are in this repository**, and nothing generated from them. You need your own copy of the
game. [config/supported-discs.json](config/supported-discs.json) lists the version the port is built
from.

## RecompLauncher

The port is ready for [RecompLauncher](https://recomplauncher.com), with no release yet.
[packaging/recomplauncher.json](packaging/recomplauncher.json) tells the launcher:
- what to ask for: your disc image or game folder, checked by its title ID 555307D5;
- how to start the game: `graw.exe`;
- where the settings are: `graw.user.toml`, the copy's path plus the PC SETTINGS rows;
- where the saves and logs are, and which exit code is a normal quit.

`tools\package.ps1` makes the portable zip, `dist\graw-v<version>-windows-x64.zip`, with that file at its top.
`tools\check_manifest.py` checks the file against the launcher's schema.
`tools\launcher_test.ps1` starts the zip the way the launcher does.

Under the launcher (`RECOMPLAUNCHER=1`):
- Saves, caches and the hand-over file go to its `RECOMPLAUNCHER_DATA` folder.
- The setup window installs in place only: no copy elsewhere, no shortcuts.
- `RECOMPLAUNCHER_MODE=bigpicture` starts full screen.
- `RECOMPLAUNCHER_PAD` picks the button pictures the game starts with.
- The first `graw.exe` stays open, without a window, while the game switches to the campaign or multiplayer
  program and back. So the launcher's session lasts until you quit. Its exit code is the last program's.

Without the launcher's variables, none of this changes anything.

## Building

```powershell
git clone --recurse-submodules https://github.com/Simon3Sarkis/graw-pc-recomp
# Extract your disc (once)
python tools\extract_iso.py "<your GRAW .iso>" game
# Configure, build the recompiler, generate the front end's code
.\devenv.bat cmake --preset win-amd64-relwithdebinfo
.\devenv.bat cmake --build out/build/win-amd64-relwithdebinfo --target rexglue
third_party\rexglue-sdk\out\win-amd64\rexgluerd.exe --force codegen graw_manifest.toml
# Reconfigure with the generated sources and build all three programs (the campaign's and multiplayer's code
# is generated by the build)
.\devenv.bat cmake --preset win-amd64-relwithdebinfo
.\devenv.bat cmake --build out/build/win-amd64-relwithdebinfo --target graw graw_campaign graw_mp
```

License: GPL-3.0 (see [LICENSE](LICENSE)). Ghost Recon Advanced Warfighter belongs to Ubisoft. This
project is not affiliated with Ubisoft.
