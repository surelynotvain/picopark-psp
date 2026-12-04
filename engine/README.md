# PICO PARK PSP engine: Vain's C Portable Engine 5.6

This folder contains the source code that runs PICO PARK PSP: plain C for the PlayStation Portable, written from scratch.

**Vain's C Portable Engine** (VCPE) is my PSP engine, shared with [Helltaker PSP](https://github.com/surelynotvain/helltaker-psp) and [Awaria PSP](https://github.com/surelynotvain/awaria-psp). PICO PARK PSP is built on **VCPE 5.6** (since 0.12; 0.11 used 3.0). This folder holds the 5.6 modules the game links, the headers they include, and the game code.

It contains **no game assets and no game data**. Graphics, sound, music, the font and the stage layouts all come from PICO PARK: Classic Edition and are converted into `GAME.PAK` and `MUSIC.PAK`; the converter is not part of this folder.

## Layout

| Folder | What it is |
|---|---|
| `vcpe/src` | The VCPE 5.6 modules the game links (see the table below) and the headers they include |
| `vcpe/LICENSE` | The VCPE Contribute-Back License |
| `src` | PICO PARK itself: the stage logic ported from the original, the falling block puzzle, the renderer and the main loop |
| `Makefile` | The PSP build (pspdev toolchain) |

### VCPE 5.6 (`vcpe/src`)

| File | Purpose |
|---|---|
| `vcpe.h` | The one header games include |
| `vcpe_sys.c/.h` | HOME and sleep callbacks, CPU clock, files next to the EBOOT, the error screen, start-up steps |
| `vcpe_pak.c/.h` | Data PAK reader that survives sleep/resume and slow memory sticks, and checks a PAK against the EBOOT's build |
| `vcpe_audio.c/.h` | Software mixer: ADPCM sound effect voices and streamed ADPCM music |
| `vcpe_gfx.c/.h` | GU setup, frames, texture bundles and pages from the data PAK, cached render state, batched quads and fills, pipelined frames |
| `vcpe_3d.c/.h`, `vcpe_cull.c/.h`, `vcpe_lod.c/.h` | 3D rendering, culling and level of detail (linked because `vcpe_font` can draw 3D text; PICO PARK only draws in 2D) |
| `vcpe_font.c/.h` | Bitmap fonts drawn as tinted quads |
| `vcpe_load.c/.h` | The standard VCPE loading screen (boot animation, step log, progress bar) |
| `vcpe_hud.c/.h` | The performance overlay (hold SELECT) and HUD text |
| `vcpe_mem.c/.h` | Memory model detection (32 MB PSP-1000 or 64 MB) and memory reports |
| `vcpe_log.c/.h` | The log file next to the EBOOT (`PICOPARK.LOG`) |
| `vcpe_math.c/.h` | Math helpers (sin table, floor and ceil) |
| `vcpe_test.c/.h` | Scripted test input (`AUTOTEST.TXT`) and frame recording for repeatable runs |
| `vcpe_input.h` | Button edges sampled per frame and used once by the fixed updates, one state per controller |
| other headers | Declarations `vcpe.h` and the linked modules include; their modules are not part of this game |

### PICO PARK (`src`)

| File | Purpose |
|---|---|
| `main.c` | Start-up checks and the boot load behind the loading screen, the two players' input, title, level select, pause, saves, the main loop at 60 updates a second, test commands |
| `world.c` | The stages: players, boxes, keys, doors, switches, lifts, springs, fans, enemies, balls, stopwatches, the traffic light and the rest, ported from the original game's code |
| `puzzle.c` | The two player falling block puzzle of levels 19 and 22 |
| `render.c` | Map, actors, HUD and the stage clear screens |
| `pp.h` | Shared types and the world state |
| `native_values.h` | Collision rectangles and constants taken from the original game |

`src` includes `ppdata.h`, which the converter writes together with `GAME.PAK`: the stage tables, sprite and sound lists, and the build stamp and sizes the EBOOT checks the PAKs against. Without it the game does not build.

## Building

With the converter's output in `build/gen/` and the XMB files in `xmb/`, build inside the pspdev container:

```sh
podman run --rm -v "$PWD:/work" -w /work ghcr.io/pspdev/pspdev:latest make
```

This writes `EBOOT.PBP`. Always copy it together with the `GAME.PAK` and `MUSIC.PAK` from the same build: the EBOOT checks both and shows an error screen for a PAK from another build.
