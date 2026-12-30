Viceroy for AmigaOS 3.x and MorphOS
===================================

Unofficial port of Viceroy (https://github.com/maximecarey/Viceroy), GPL-3.0.
Source code of this build: https://github.com/grzegorzmurdzek/Viceroy
(branch amiga-morphos, directory ports/amiga).

EXPERIMENTAL: tried in emulators only, not on real hardware.

No game data is included. You need the DOS version of Sid Meier's
Colonization (for example from GOG).

Needs
  AmigaOS 3.x: 68040/68060 with FPU, RTG graphics card, 32 MB Fast RAM
               or more, Paula or AHI.
  MorphOS:     SDL_2.32.11 Libraries from MorphOS-Storage
               https://www.morphos-storage.net/?id=2468135

Install
  1. Copy this Viceroy drawer where you like.
  2. Put the COLONIZE drawer of the game into it, named Colonize.
  3. Double-click ViceroyConfig, then "Save and play".

From a Shell: stack 1000000 first.

Optional: the music modules and Background.pik of the Amiga version of
Colonization; choose their drawers in ViceroyConfig. Keep the module
names: Col7 is "Love Forever" and Col30 the Dutch anthem. With Col30 the
game also builds the English, French and Spanish anthems.

Known problem on MorphOS under QEMU 10.0 (UTM): the "own screen" layout
draws broken title bars. Use the windows on Ambient there.
