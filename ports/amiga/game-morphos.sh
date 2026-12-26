#!/bin/sh
# Compiles the whole game for MorphOS (PowerPC) with the SDL2 from the SDK.
CXX=/opt/ppc-morphos/bin/ppc-morphos-g++; CC=/opt/ppc-morphos/bin/ppc-morphos-gcc
O=/out/obj; rm -rf $O /out/viceroy; mkdir -p $O   # only our own files: /out may hold other things
F="-O3 -fomit-frame-pointer -noixemul"
V=${VERSION:-0.9.7-mos2}
printf '#pragma once\nnamespace Viceroy { inline constexpr const char* VERSION="%s"; inline constexpr const char* VERSION_FULL="%s"; inline constexpr const char* BUILD_DATE=__DATE__; }\n' "$V" "$V" > /out/Version.h
INC="-I/out -I/opt/ppc-morphos/usr/include/SDL2 -I/src/colonize/include -I/src/sdlutil/include"; for d in include include/widgets include/rendering include/managers include/game include/game/ai include/game/mapgen include/models; do INC="$INC -I/src/viceroy/$d"; done
for f in $(find /src/colonize/src /src/sdlutil/src /src/viceroy/src -name '*.cpp' | sort); do
  echo "$f"
done | xargs -P8 -I{} sh -c 'o='$O'/$(echo {} | tr / _).o; '"$CXX"' -std=c++23 '"$F"' '"$INC"' -c {} -o $o 2>$o.log || echo "FAIL {}: $(grep -m2 error $o.log | cut -c1-200)"'
echo "objects: $(ls $O/*.o | wc -l)"
# the file picker spawns helper processes; there is no fork() here
cat > /out/stubs.c <<'C'
#include <proto/dos.h>
#include <stdlib.h>
int fork(void){return -1;} int pipe(int*f){return -1;} int execvp(const char*a,char*const*b){return -1;} int waitpid(int p,int*s,int o){return -1;}
/* libnix for MorphOS has no setenv(): use local shell variables, which getenv() reads */
int setenv(const char *n, const char *v, int overwrite){ if (!overwrite && getenv(n)) return 0; return SetVar((CONST_STRPTR)n, (CONST_STRPTR)v, -1, GVF_LOCAL_ONLY) ? 0 : -1; }
void unsetenv(const char *n){ DeleteVar((CONST_STRPTR)n, GVF_LOCAL_ONLY); }
C
$CC $F -c /out/stubs.c -o $O/stubs.o
$CXX $F $O/*.o -lSDL2_mixer -lSDL2 -lGL -ldebug -latomic -lm -o /out/viceroy 2>/out/link.log; echo "link rc=$?"
grep -oE "undefined reference to .*|multiple definition of [^;]*" /out/link.log | sort | uniq -c | sort -rn | head -30
grep -vE "undefined reference|multiple definition" /out/link.log | head -8 | cut -c1-200
ls -l /out/viceroy 2>/dev/null
