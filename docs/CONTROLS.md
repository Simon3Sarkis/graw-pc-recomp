# Controls

How GRAW is played on the console, what GRAW PC (2006) used, and what this port ships. Change keys in
PC SETTINGS > CONTROLS, or in `graw.user.toml` (`keybind_*`).

## Console: Controller configuration A (the default)

Read from the game's own Options > Controller page (run ctl1, NOTES 42). B and C are the game's other two
layouts; X on that page switches to an inverted Y axis.

| Button | Action |
| --- | --- |
| Left stick | Move; click: stance |
| Right stick | Look / aim; click: scope |
| LT | Aim |
| RT | Fire |
| LB | Engagement mode |
| RB | Switch camera side |
| A | Reload / fire mode |
| B | Select weapon |
| X | Vision |
| Y | Action |
| D-pad up / down | Give orders |
| D-pad left / right | Cycle speaker |
| Back | Tactical map |
| Start | Pause menu |

## GRAW PC (2006), its default keys

From the PC game's manual (UK, pages 4-8). It is a different game on the same story, so this is the
reference for the feel, not a list of the same actions.

| Key | Action |
| --- | --- |
| W / S | Forward / back |
| A / D | Sidestep |
| Shift | Run |
| C / V | Stance down / up |
| Ctrl | Prone |
| Q / E | Peek |
| X | Use |
| Left mouse | Fire |
| Right mouse | Mini-zoom |
| F + wheel | Weapon list |
| R | Reload |
| Tab | Tactical map |
| G | Cross-Com full screen |
| Middle mouse | Cross-Com menu |

## This port's keyboard and mouse

Each key presses the console button next to it, so every action, menu and prompt works as on the console.
The mouse turns the camera itself, by the same angle for every count (with "Direct mouse aim" off it plays as the
right stick). Several keys on one line all work.

| Console | Keys | Why these |
| --- | --- | --- |
| Left stick | W A S D | GRAW PC |
| Left stick click (stance) | C, Ctrl, V | GRAW PC's stance keys |
| Right stick | Mouse | |
| Right stick click (scope) | Middle mouse | |
| RT (fire) | Left mouse | GRAW PC |
| LT (aim) | Right mouse | GRAW PC's zoom |
| A (reload / fire mode) | R, Z, Enter, Space | GRAW PC's reload; Enter and Space confirm in menus |
| B (select weapon) | F, Backspace | GRAW PC's weapon list; Backspace goes back in menus |
| X (vision) | N | |
| Y (action) | X | GRAW PC's use (owner, 2026-12-19: X use, E peek right) |
| LB (engagement mode) | T | |
| RB (switch camera side) | G | |
| D-pad up / down (orders) | Up / Down, F5 / F6 | |
| D-pad left / right (speaker) | Left / Right, 1 / 2, wheel up / down | |
| Back (tactical map) | Tab | GRAW PC |
| Start (pause) | Esc | |

Q and E (GRAW PC's peek left / right) are left free for peek: they do nothing until the port has a peek.

In menus the pointer is free: left click confirms, right click goes back, the wheel moves up and down. In the front
end's and multiplayer's menus the pointer also chooses the row it is on.
