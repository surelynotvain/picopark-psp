# PICO PARK PSP engine: Vain's C Portable Engine 3.0

This folder contains the source code that runs PICO PARK PSP: plain C for the PlayStation Portable, written from scratch.

**Vain's C Portable Engine** (VCPE) is my PSP engine, shared with [Helltaker PSP](https://github.com/surelynotvain/helltaker-psp) and [Awaria PSP](https://github.com/surelynotvain/awaria-psp). PICO PARK PSP is built on **VCPE 3.0**. This folder holds the 3.0 base modules and the game code.

It contains **no game assets and no game data**. Graphics, sound, music, the font and the stage layouts all come from PICO PARK: Classic Edition and are converted into `GAME.PAK` and `MUSIC.PAK`; the converter is not part of this folder.

## Layout

| Folder | What it is |
|---|---|
| `vcpe/src` | The VCPE 3.0 base (the game links `vcpe_sys`, `vcpe_pak`, `vcpe_audio`, `vcpe_test`, `vcpe_gfx`, `vcpe_3d` and `vcpe_font`) |
| `vcpe/LICENSE` | The VCPE Contribute-Back License |
| `src` | PICO PARK itself: the stage logic ported from the original, the falling block puzzle, the renderer and the main loop |
| `Makefile` | The PSP build (pspdev toolchain) |

### VCPE base (`vcpe/src`)

| File | Purpose |
|---|---|
| `vcpe.h` | The one header games include |
| `vcpe_sys.c/.h` | HOME and sleep callbacks, CPU clock, files next to the EBOOT, the error screen |
| `vcpe_pak.c/.h` | Data PAK reader that survives sleep/resume and slow memory sticks |
| `vcpe_audio.c/.h` | Software mixer: ADPCM sound effect voices and streamed ADPCM music |
| `vcpe_gfx.c/.h` | GU setup, frames, texture bundles and pages from the data PAK, cached render state, quads, fills, strips, clipping |
| `vcpe_3d.c/.h` | Perspective rendering on the GU (linked, but PICO PARK only draws in 2D) |
| `vcpe_font.c/.h` | Bitmap fonts drawn as tinted quads |
| `vcpe_test.c/.h` | Scripted test input (`AUTOTEST.TXT`) and frame recording for repeatable runs |
| `vcpe_input.h` | Button edges sampled per frame and used once by the fixed updates, one state per controller |
| other files | Modules and headers of the 3.0 base that this game does not link |

### PICO PARK (`src`)

| File | Purpose |
|---|---|
| `main.c` | Startup, the two players' input, title, level select, pause, saves, the main loop at 60 updates a second, test commands |
| `world.c` | The stages: players, boxes, keys, doors, switches, lifts, springs, fans, enemies, balls, stopwatches, the traffic light and the rest, ported from the original game's code |
| `puzzle.c` | The two player falling block puzzle of levels 19 and 22 |
| `render.c` | Map, actors, HUD and the stage clear screens |
| `pp.h` | Shared types and the world state |
| `native_values.h` | Collision rectangles and constants taken from the original game |

`src` includes `ppdata.h`, which the converter writes together with `GAME.PAK`: the stage tables, sprite and sound lists. Without it the game does not build.

## Building

With the converter's output in `build/gen/` and the XMB files in `xmb/`, build inside the pspdev container:

```sh
podman run --rm -v "$PWD:/work" -w /work ghcr.io/pspdev/pspdev:latest make
```

This writes `EBOOT.PBP`. Always copy it together with the `GAME.PAK` and `MUSIC.PAK` from the same build: the stage and sprite tables in the EBOOT must match the PAKs.
