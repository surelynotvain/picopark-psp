[![Downloads](https://img.shields.io/github/downloads/surelynotvain/picopark-psp/total)](https://github.com/surelynotvain/picopark-psp/releases/latest)
[![Version](https://img.shields.io/github/v/release/surelynotvain/picopark-psp)](https://github.com/surelynotvain/picopark-psp/releases/latest)

# PICO PARK PSP

![Level 12, the coin stage](screenshots/level12.png)

**PICO PARK PSP** is an unofficial fan-made demake of **PICO PARK: Classic Edition** by **TECOPARK** for the Sony PlayStation Portable, by surelynotvain. It is PSP homebrew written in plain C on my own engine, **Vain's C Portable Engine 3.0**, and it is played by two players sharing one PSP.

All 22 stages of the Classic Edition are in: the 20 levels, the battle stage and the endless puzzle.

> **Honest note:** this is **playtest 0.11**, a work in progress. Every level can be finished, and the level logic was checked against the original game's code, but it has **not been tested on a real PSP yet**, only in PPSSPP. Level 21 (the battle stage) has not been re-checked yet. Please [report](https://github.com/surelynotvain/picopark-psp/issues) anything that plays differently from the PC game.

> **Important:** this is an unofficial fan project. It is not affiliated with or endorsed by TECOPARK or Sony.

## Engine version

This port runs on **Vain's C Portable Engine 3.0** (VCPE 3.0), the same engine family as [Helltaker PSP](https://github.com/surelynotvain/helltaker-psp) and [Awaria PSP](https://github.com/surelynotvain/awaria-psp). It uses the 3.0 modules (system, data PAK, audio mixer, graphics, fonts and the test harness), not the newer 3.4+ releases, so it does not have the standard VCPE loading screen or PSP-1000 support yet. The engine source it builds with is in [`engine/vcpe`](engine/vcpe/).

## What's included

- All 22 stages of PICO PARK: Classic Edition, with the original two player layouts
- Boxes that need both cats to push, keys, doors, buttons, bridges, lifts, springs, fans, ghosts, the seesaw, the ball stages, breakout, stopwatches, the traffic light and more, ported from the original's code
- The falling block puzzles of levels 19 and 22, with the endless mode and its best score
- Level select with best times, saved automatically
- The original music, sound effects, graphics and font
- XMB entry with its own artwork, an animated icon (a level 2 run) and background music
- A performance overlay: hold SELECT to see the frame rate and the update and draw times

![Level 1](screenshots/level01.png)
![Level 8, the seesaw](screenshots/level08.png)
![Level 18](screenshots/level18.png)
![Level 19, the switch puzzle](screenshots/level19.png)
![Level 20, the traffic light](screenshots/level20.png)

## Requirements

- A PlayStation Portable that can run unsigned homebrew
- ARK-4, ARK-5 or another compatible custom firmware
- About 17 MB of free space on the memory stick
- Two players: player 1 uses the face buttons, player 2 uses the D-pad on the same PSP
- Or PPSSPP on a PC or phone

Official firmware without a homebrew environment cannot launch it.

## Download

Get the latest version from the [Releases page](https://github.com/surelynotvain/picopark-psp/releases/latest):

| File | What it is |
|---|---|
| `PICO-PARK-PSP.zip` | The game, playtest 0.11 (copy the `PSP` folder inside to your memory stick) |

## Installation

1. Unzip `PICO-PARK-PSP.zip`
2. Copy the `PSP` folder to the root of your memory stick. It adds this folder:

   ```text
   PSP/GAME/PICOPARK/
     EBOOT.PBP
     GAME.PAK
     MUSIC.PAK
   ```

3. Start **PICO PARK** from the XMB (Game > Memory Stick)

For PSP Go internal storage, copy the folder to `ef0:/PSP/GAME/PICOPARK/` instead. Your save (`SAVE.DAT`) is written to the same folder: keep it when you update.

## Controls

| Player | Button | Action |
|---|---|---|
| Player 1 (blue) | Square / Circle | Move left / right |
| Player 1 (blue) | Triangle | Jump, enter the door |
| Player 1 (blue) | Cross | Down |
| Player 2 (red) | D-pad left / right (or analog stick) | Move left / right |
| Player 2 (red) | D-pad up | Jump, enter the door |
| Player 2 (red) | D-pad down | Down |
| Both | Start | Pause (continue, retry, stage select) |
| Both | Select (hold) | Performance overlay |

## Compatibility

| Model | Status |
|---|---|
| PSP-2000 / 3000 / Street | Should work, not tested on real hardware yet |
| PSP Go | Should work, not tested yet |
| PSP-1000 | Not tested (VCPE 3.0 has no PSP-1000 support) |
| PPSSPP | Works: every level was played through in PPSSPP |

If you try it on a real PSP, please say how it went: your model, your custom firmware, and the numbers from the SELECT overlay on a busy level (breakout, the seesaw or the puzzles).

## Troubleshooting

**The game shows "PICO PARK could not start".** One of the game files is missing, was not copied completely, or comes from a different download. Delete `PSP/GAME/PICOPARK`, unzip `PICO-PARK-PSP.zip` again and copy the whole `PSP` folder over. `EBOOT.PBP`, `GAME.PAK` and `MUSIC.PAK` must come from the same download.

Still stuck? [Open an issue](https://github.com/surelynotvain/picopark-psp/issues) with a photo of the message.

## Source code

The source is in [`engine/`](engine/): the PICO PARK game code and the Vain's C Portable Engine 3.0 modules it builds with. See [`engine/README.md`](engine/README.md) for the layout. The source contains no game assets and no game data, and the converter that makes `GAME.PAK` and `MUSIC.PAK` from the PC game is not included.

## Reporting bugs

Please [open an issue](https://github.com/surelynotvain/picopark-psp/issues) with:

- your PSP model and custom firmware (or PPSSPP and its version)
- the level and what you were doing
- what happened (a photo or video helps)

## Credits

- **PICO PARK** was created by **TECOPARK**. PICO PARK: Classic Edition is free on [Steam](https://store.steampowered.com/app/461040/PICO_PARKClassic_Edition/), please support the original.
- PSP port by **surelynotvain**, built on Vain's C Portable Engine (shared with [Helltaker PSP](https://github.com/surelynotvain/helltaker-psp) and [Awaria PSP](https://github.com/surelynotvain/awaria-psp)).

## Disclaimer

This is an unofficial fan project, not affiliated with or endorsed by TECOPARK. All PICO PARK names, characters, artwork, music and related assets belong to their rights holders. The port is provided as is, without warranty.

## AI disclosure

AI coding assistants (Claude by Anthropic among them) were used heavily in making this port: the C game code, the checks against the original game's code and the test replays.
