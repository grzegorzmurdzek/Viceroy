#!/bin/sh
# Compiles the whole game for m68k and links it against the locally built SDL2.
CXX=/opt/m68k-amigaos/bin/m68k-amigaos-g++; CC=/opt/m68k-amigaos/bin/m68k-amigaos-gcc
O=/out/obj; rm -rf /out/*; mkdir -p $O
F="-O3 -fomit-frame-pointer -m68060 -mhard-float -noixemul"
V=${VERSION:-0.9.7-amiga2}
printf '#pragma once\nnamespace Viceroy { inline constexpr const char* VERSION="%s"; inline constexpr const char* VERSION_FULL="%s"; inline constexpr const char* BUILD_DATE=__DATE__; }\n' "$V" "$V" > /out/Version.h
INC="-I/out -I/sdl/inc -I/sdl/inc/SDL2 -I/src/colonize/include -I/src/sdlutil/include"; for d in include include/widgets include/rendering include/managers include/game include/game/ai include/game/mapgen include/models; do INC="$INC -I/src/viceroy/$d"; done
for f in $(find /src/colonize/src /src/sdlutil/src /src/viceroy/src -name '*.cpp' | sort); do
  echo "$f"
done | xargs -P8 -I{} sh -c 'o='$O'/$(echo {} | tr / _).o; '"$CXX"' -std=c++23 '"$F"' '"$INC"' -c {} -o $o 2>$o.log || echo "FAIL {}: $(grep -m2 error $o.log | cut -c1-200)"'
echo "objects: $(ls $O/*.o | wc -l)"
# the file picker spawns helper processes; there is no fork() here
echo 'int fork(void){return -1;} int pipe(int*f){return -1;} int execvp(const char*a,char*const*b){return -1;} int waitpid(int p,int*s,int o){return -1;}' > /out/stubs.c
$CC $F -c /out/stubs.c -o $O/stubs.o
$CXX $F $O/*.o -L/sdl/build -L/sdl/build/lib/SDL2_mixer -lSDL2_mixer -lSDL2 -ldebug -lamiga -lm -lstubs -Wl,--wrap=readdir -Wl,-u,___stkinit -o /out/viceroy 2>/out/link.log; echo "link rc=$?"
grep -oE "undefined reference to .*|multiple definition of [^;]*" /out/link.log | sort | uniq -c | sort -rn | head -30
grep -vE "undefined reference|multiple definition" /out/link.log | head -8 | cut -c1-200
ls -l /out/viceroy 2>/dev/null
