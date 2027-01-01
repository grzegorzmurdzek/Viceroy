#!/bin/sh
# Builds the release archives for AmigaOS 3.x and MorphOS into ports/amiga/out/.
# Needs Docker, git and Python 3 with Pillow. No game data is packed.
#   RELEASE=0.9.8  version of Viceroy the port is based on
#   SDL2_68K=dir   an already built SDL2 tree (holds build/ and inc/)
#   AMIGA_BUILD=5  number of the AmigaOS build of that version
#   MOS_BUILD=5    number of the MorphOS build of that version
#   ONLY=mos       build just the MorphOS archive; ONLY=amiga just the AmigaOS one
set -e
cd "$(dirname "$0")/../.."
P=$PWD/ports/amiga
OUT=$P/out
SDL=${SDL2_68K:-$OUT/sdl2-68k}
REL=${RELEASE:-0.9.8}
AMIREL=$REL-amiga${AMIGA_BUILD:-5}
MOSREL=$REL-mos${MOS_BUILD:-5}
M68=amigadev/crosstools:m68k-amigaos
MOS=sacredbanana/amiga-compiler:ppc-morphos
mkdir -p "$OUT/m68k" "$OUT/mos" "$SDL"

if [ "$ONLY" != mos ] && [ ! -f "$SDL/build/libSDL2.a" ]; then
    git clone https://github.com/bdgscotland/libSDL2-amigaos3.git "$SDL/build"
    git -C "$SDL/build" checkout 1eefa8f3
    git -C "$SDL/build" apply "$P/sdl2-changes.patch"
    docker run --rm --network none -v "$SDL/build:/work" -v "$P/sdl2-build.sh:/build.sh:ro" $M68 sh /build.sh
    mkdir -p "$SDL/inc"
    cp -R "$SDL/build/include" "$SDL/inc/SDL2"
    cp "$SDL/build/lib/SDL2_mixer/include/SDL_mixer.h" "$SDL/inc/SDL2/"
fi

# the games
[ "$ONLY" = mos ] || docker run --rm --network none -e VERSION="$AMIREL" -v "$PWD/src:/src:ro" -v "$SDL:/sdl:ro" \
    -v "$OUT/m68k:/out" -v "$P:/port:ro" $M68 sh /port/game-m68k.sh
[ "$ONLY" = amiga ] || docker run --rm --network none -e VERSION="$MOSREL" -v "$PWD/src:/src:ro" \
    -v "$OUT/mos:/out" -v "$P:/port:ro" $MOS sh -c 'sh /port/game-morphos.sh && /opt/ppc-morphos/bin/ppc-morphos-strip /out/viceroy'

# the settings programs and their catalogs
python3 "$P/config/mkcatalogs.py" >/dev/null
[ "$ONLY" = mos ] || docker run --rm --network none -v "$P/config:/c:ro" -v "$OUT/m68k:/out" $M68 \
    m68k-amigaos-gcc -O2 -m68040 -noixemul -Wall /c/ViceroyConfig.c -o /out/ViceroyConfig -lamiga
[ "$ONLY" = amiga ] || docker run --rm --network none -v "$P/config:/c:ro" -v "$OUT/mos:/out" $MOS sh -c \
    '/opt/ppc-morphos/bin/ppc-morphos-gcc -O2 -noixemul -Wall -Wno-pointer-sign /c/ViceroyConfig.c -o /out/ViceroyConfig && /opt/ppc-morphos/bin/ppc-morphos-strip /out/ViceroyConfig'

pack() { # <binaries> <archive name>
    S=$OUT/stage/$2
    rm -rf "$S" "$OUT/$2.lha"
    mkdir -p "$S/Viceroy"
    cp "$1/viceroy" "$1/ViceroyConfig" "$S/Viceroy/"
    cp -R "$P/config/Catalogs" extensions "$S/Viceroy/"
    cp "$P/ReadMe.txt" "$S/Viceroy/ReadMe.txt"
    cp LICENSE "$S/Viceroy/LICENSE"
    cp "$P/fonts/LICENSE-DejaVu.txt" "$S/Viceroy/"
    python3 "$P/icons/mkicons.py" "$S/Viceroy" >/dev/null
    mv "$S/Viceroy/Viceroy.drawer.info" "$S/Viceroy.info"
    rm "$S/Viceroy/preview.png"
    find "$S" -type f -exec chmod 644 {} +
    chmod 755 "$S/Viceroy/viceroy" "$S/Viceroy/ViceroyConfig"
    # level 1 headers so that older Amiga unpackers read it; Latin-1 names
    docker run --rm --network none -v "$S:/s:ro" -v "$OUT:/o" $MOS sh -c \
        "cd /s && lha aq1 --system-kanji-code=utf8 --archive-kanji-code=latin1 /o/$2.lha Viceroy Viceroy.info"
}
AMIGA=Viceroy-$AMIREL-AmigaOS3
[ "$ONLY" = mos ] && AMIGA= || pack "$OUT/m68k" "$AMIGA"
MORPHOS=Viceroy-$MOSREL-MorphOS
[ "$ONLY" = amiga ] && MORPHOS= || pack "$OUT/mos" "$MORPHOS"
# only the archives just built
(cd "$OUT" && shasum -a 256 ${AMIGA:+"$AMIGA.lha"} ${MORPHOS:+"$MORPHOS.lha"} > SHA256SUMS.txt && cat SHA256SUMS.txt)
