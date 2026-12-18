# Ghost Recon Advanced Warfighter (Xbox 360) for PC: static recompilation

**Work in progress.** This is a research project, not a finished port. Nothing here is promised to work.

- It turns the game's Xbox 360 code into a Windows program with the ReXGlue SDK
  (`third_party/rexglue-sdk`, branch `graw` of the fork).
- **Bring your own disc.** This repository holds no game files, no game data and no code generated from
  the game. To build it you need your own copy of the game, read from your own disc image.
- There are no releases and no downloads.

## What is here

| Folder | What |
|---|---|
| `src/` | The host program: hand-overs between the game's three programs, hooks, settings |
| `config/` | Function lists for the recompiler, runtime settings, the disc versions it is built from (hashes only) |
| `tools/` | Scripts to read the disc image, run tests and check results |
| `tests/input/` | Input scripts that drive the game in tests |
| `docs/`, `NOTES.md`, `PLAN.md` | What is known about the game, what works and what doesn't, compared with the console |

## Status

See `PLAN.md` (phases) and `docs/PARITY.md` (each difference from the console, with how it was checked).
