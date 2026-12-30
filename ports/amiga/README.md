# Viceroy for AmigaOS 3.x and MorphOS

An unofficial port of [Viceroy](https://github.com/maximecarey/Viceroy) by Maxime Carey
to classic Amigas (m68k) and MorphOS (PowerPC). GPL-3.0, like Viceroy itself.
Based on Viceroy 0.9.7.

**Status: experimental.** Both builds have been run in emulators only, never on
real hardware. Reports from real machines are very welcome.

## You need the original game data

This port, like Viceroy, contains **no game data**. You need the DOS version of
Sid Meier's Colonization (for example from GOG). Copy its unpacked `COLONIZE`
drawer next to the game, or point the settings program at it.

Optional, from the Amiga version of Colonization: the music modules
(`Cornwall.MOD` and the others) and `Background.pik` with `AGA.pal`.
The Dutch anthem is `Col30.mod` and "Love Forever" is `Col7.mod`; keep those names.
The Amiga game has no English, French or Spanish anthem: with `Col30.mod` in the
folder, the game builds them from the PC notes and the instrument of that module.

## Requirements

| | AmigaOS | MorphOS |
|---|---|---|
| System | AmigaOS 3.x | MorphOS 3.x (tried with 3.22) |
| Processor | 68040 or 68060 **with FPU** | PowerPC |
| Graphics | RTG card (no AGA) | any |
| Memory | 32 MB Fast RAM or more (estimate) | |
| Libraries | SDL is built in | [SDL_2.32.11 Libraries](https://www.morphos-storage.net/?id=2468135) (sdl2.library 53.23 or newer) |
| Sound | Paula or AHI | AHI |

## Install

1. Unpack the archive for your system. It holds one drawer, `Viceroy`.
2. Put the `COLONIZE` drawer into it, named `Colonize`.
3. Double-click `ViceroyConfig`, check the choices and use *Save and play*.

From a Shell, set `stack 1000000` before starting `viceroy` or `ViceroyConfig`.

The settings program speaks English, Polish, German, French, Italian and Spanish.

## What the port adds

- Big-endian support. Save files and the hall of fame stay DOS compatible.
- A native settings program (game data, screen, picture size, sound, music).
- Amiga soundtrack modules, or the PC soundtrack rendered to WAV files
  (`music-render/`, a macOS tool; put the result into a `MUSIC` drawer).
- A larger map area with zoom at higher resolutions, and smooth fonts.
- An Amiga-style layout: map, small map, information and arrows in system
  windows of their own, with system menus, on Workbench/Ambient or an own screen.
- Speed: only changed map tiles are redrawn, and nothing while nothing moves.

## Known problems

- Larger map areas are noticeably slower on 68k.
- MorphOS under QEMU 10.0 (for example UTM): the *own screen* layout shows
  broken title bars and stray graphics. This appears to be a fault in the
  emulated ATI Rage 128 card; use *windows on Ambient* there.
- AmigaOS and MorphOS builds differ in how their windows are made: AmigaOS
  uses a patched SDL2 (`sdl2-changes.patch`), MorphOS does it in the game
  (`src/viceroy/src/platform/Morphos*.cpp`).

## Building

Needs Docker, git, Python 3 with Pillow, and a POSIX shell.

    sh ports/amiga/release.sh

builds SDL2 for m68k (once; sources from
[bdgscotland/libSDL2-amigaos3](https://github.com/bdgscotland/libSDL2-amigaos3)),
both games, both settings programs and the two `.lha` archives in
`ports/amiga/out/`.

## Licences

Viceroy and this port: GPL-3.0. SDL2 and SDL2_mixer (linked into the AmigaOS
build): zlib licence. The smooth fonts are made from DejaVu Sans Bold, see
`fonts/LICENSE-DejaVu.txt`.

This project is not affiliated with MicroProse or the owners of Colonization.
