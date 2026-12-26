#!/bin/sh
# Builds libSDL2.a and libSDL2_mixer.a for the same CPU/FPU settings as the game.
export PATH=$PATH:/opt/m68k-amigaos/bin
F="-std=gnu99 -O3 -fomit-frame-pointer -m68060 -mhard-float -noixemul -include stdlib.h -fpermissive -D__AMIGAOS3__"
cd /work && LM=$(ls src/libm/*.c | sed "s/c$/o/") && make -j8 $LM CFLAGS="$(echo "$F" | sed "s/-include stdlib.h//") -I./include -I./src" > /work/libm.log 2>&1; echo "libm rc=$?"
make -k -j8 native-build CFLAGS="$F -I./include -I./src" > /work/build.log 2>&1; echo "SDL2 rc=$?"
cd /work/lib/SDL2_mixer && make -k -j8 native-build CFLAGS="$F -I../../include -I../../src -Iinclude -Isrc -Isrc/codecs -DMUSIC_WAV" > /work/mixer.log 2>&1; echo "mixer rc=$?"
