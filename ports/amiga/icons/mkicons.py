#!/usr/bin/env python3
"""Draws the Amiga icons for Viceroy and writes them as .info files.

Each icon is an AmigaOS DiskObject with a four colour image for old systems and
an appended FORM ICON (colour icon) with a normal and a selected state.
The art is drawn here, nothing comes from the game data.

usage: mkicons.py <outdir> [drawer.info to take the window settings from]
       mkicons.py --start <file.info>   the icon of the start script on the CD
"""
import pathlib
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter

SIZE, BIG = 46, 8  # icon pixels, supersampling factor
STACK = 1000000    # the game and its configurator need a large stack
# a script started by its icon: what runs it, and the window for its messages
SCRIPT_TOOL = "C:IconX"
SCRIPT_TYPES = ["WINDOW=CON:0/30/640/160/Viceroy/AUTO"]


def canvas():
    im = Image.new("RGBA", (SIZE * BIG, SIZE * BIG), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def s(*points):
    return [(x * BIG, y * BIG) for x, y in points]


def box(x0, y0, x1, y1):
    return [x0 * BIG, y0 * BIG, x1 * BIG, y1 * BIG]


def ship(d, dx=0.0, dy=0.0, k=1.0):
    """A caravel under sail, 40 x 40 units before scaling."""
    def p(*pts):
        return s(*[(dx + x * k, dy + y * k) for x, y in pts])

    def w(v):
        return max(1, int(v * k * BIG))

    d.line(p((12, 5), (12, 29)), fill=(70, 40, 20), width=w(1.6))
    d.line(p((24, 1), (24, 29)), fill=(70, 40, 20), width=w(1.8))
    d.polygon(p((12, 3), (6, 4.5), (12, 6)), fill=(200, 40, 30))
    d.polygon(p((24, 0), (32, 1.5), (24, 3.5)), fill=(200, 40, 30))
    # sails, bellied towards the bow
    d.polygon(p((5, 9), (16, 7.5), (18, 14), (17, 21), (4, 22), (6.5, 15)), fill=(236, 226, 196))
    d.polygon(p((17, 5), (32, 6), (36, 13), (34, 23), (18, 24), (21, 14)), fill=(250, 242, 214))
    d.polygon(p((28, 6), (32, 6), (36, 13), (34, 23), (30, 23), (32, 13)), fill=(212, 198, 164))
    d.rectangle(p((25, 8), (28, 21)), fill=(196, 40, 32))
    d.rectangle(p((21, 12.5), (32, 16)), fill=(196, 40, 32))
    # hull with a raised stern
    d.polygon(p((1, 22), (9, 24), (11, 28), (30, 28), (39, 23), (36, 31), (31, 36), (9, 36), (4, 31)),
              fill=(132, 76, 34))
    d.line(p((4, 30), (37, 29)), fill=(196, 140, 60), width=w(1.6))
    d.line(p((7, 33.5), (33, 33.5)), fill=(86, 46, 22), width=w(1.2))


def sea(d, y):
    d.polygon(s((2, y + 2), (8, y), (14, y + 2), (20, y), (26, y + 2), (32, y), (38, y + 2), (44, y),
                (42, y + 6), (32, y + 8), (14, y + 8), (4, y + 6)), fill=(36, 94, 168))
    d.line(s((6, y + 3), (11, y + 2), (16, y + 3.5)), fill=(150, 200, 236), width=BIG)
    d.line(s((27, y + 4.5), (32, y + 3), (38, y + 4)), fill=(150, 200, 236), width=BIG)


def game_art():
    im, d = canvas()
    ship(d, 3, 2)
    sea(d, 35)
    return im


def config_art():
    """A ship's wheel: where the course is set."""
    im, d = canvas()
    wood, light, dark, brass = (140, 82, 36), (196, 134, 62), (80, 44, 20), (236, 190, 70)
    for x, y in ((23, 2), (23, 44), (2, 23), (44, 23), (8, 8), (38, 38), (8, 38), (38, 8)):
        d.line(s((23, 23), (x, y)), fill=dark, width=int(3.6 * BIG))
        d.ellipse(box(x - 2.2, y - 2.2, x + 2.2, y + 2.2), fill=light)
        d.line(s((23, 23), (x, y)), fill=wood, width=int(2.0 * BIG))
    d.ellipse(box(8, 8, 38, 38), outline=wood, width=int(4.6 * BIG))
    d.ellipse(box(9, 9, 37, 37), outline=light, width=int(1.4 * BIG))
    d.ellipse(box(16.5, 16.5, 29.5, 29.5), fill=brass, outline=dark, width=BIG)
    d.ellipse(box(20.5, 20.5, 25.5, 25.5), fill=dark)
    return im


def drawer_art():
    """A sea chest front with the ship on a brass plate."""
    im, d = canvas()
    d.polygon(s((3, 14), (10, 7), (43, 7), (36, 14)), fill=(196, 134, 62))
    d.polygon(s((36, 14), (43, 7), (43, 34), (36, 41)), fill=(92, 52, 24))
    d.rectangle(box(3, 14, 36, 41), fill=(146, 88, 40))
    for y in (20.5, 27.5, 34.5):
        d.line(s((3, y), (36, y)), fill=(110, 64, 28), width=BIG)
    for x in (6.5, 32.5):
        d.rectangle(box(x - 1.5, 14, x + 1.5, 41), fill=(214, 168, 62))
    d.rounded_rectangle(box(10, 17, 29, 37), radius=3 * BIG, fill=(70, 130, 196),
                        outline=(236, 196, 84), width=int(1.4 * BIG))
    ship(d, 11.6, 19.0, 0.40)
    return im


def shrink(art):
    small = art.resize((SIZE, SIZE), Image.LANCZOS)
    solid = small.getchannel("A").point(lambda a: 255 if a >= 110 else 0)
    small.putalpha(solid)
    return small


def ring(mask):
    """The one pixel border around mask."""
    grown = mask.filter(ImageFilter.MaxFilter(3))
    return Image.composite(Image.new("L", mask.size, 0), grown, mask)


def states(art):
    """(normal, selected): a dark outline, and a golden glow when selected."""
    base = shrink(art)
    mask = base.getchannel("A")
    edge = ring(mask)
    normal = base.copy()
    normal.paste((30, 18, 12, 255), mask=edge)
    selected = normal.copy()
    glow1 = ring(Image.composite(Image.new("L", mask.size, 255), mask, edge))
    selected.paste((255, 222, 60, 255), mask=glow1)
    both = Image.composite(Image.new("L", mask.size, 255), Image.composite(Image.new("L", mask.size, 255), mask, edge), glow1)
    selected.paste((255, 150, 20, 255), mask=ring(both))
    return normal, selected


def indexed(im):
    """(pixels, palette): colour 0 is transparent, at most 31 others."""
    rgb = im.convert("RGB").quantize(31, method=Image.MEDIANCUT, dither=Image.NONE)
    pal = rgb.getpalette()[:31 * 3]
    colours = len(pal) // 3
    alpha = im.getchannel("A").tobytes()
    pixels = bytes(i + 1 if a else 0 for i, a in zip(rgb.tobytes(), alpha))
    return pixels, bytes([0, 0, 0] + pal), colours + 1


def chunk(name, data):
    return name + struct.pack(">I", len(data)) + data + (b"\0" if len(data) & 1 else b"")


def colour_icon(normal, selected):
    images = [indexed(normal), indexed(selected)]
    maxpal = max(len(p) for _, p, _ in images)
    face = struct.pack(">BBBBH", SIZE - 1, SIZE - 1, 1, 0x11, maxpal - 1)
    body = b"ICON" + chunk(b"FACE", face)
    for pixels, palette, colours in images:
        head = struct.pack(">BBBBBBHH", 0, colours - 1, 3, 0, 0, 8, len(pixels) - 1, len(palette) - 1)
        body += chunk(b"IMAG", head + pixels + palette)
    return b"FORM" + struct.pack(">I", len(body)) + body


def planar(im):
    """Two bitplanes in the Workbench colours grey, black, white, blue."""
    wb = [(170, 170, 170), (0, 0, 0), (255, 255, 255), (102, 136, 187)]
    px = list(im.getdata())
    pens = [min(range(4), key=lambda i: sum((a - b) ** 2 for a, b in zip(wb[i], p[:3]))) if p[3] else 0
            for p in px]
    words = (SIZE + 15) // 16
    out = bytearray()
    for plane in range(2):
        for y in range(SIZE):
            bits = 0
            for x in range(SIZE):
                bits |= ((pens[y * SIZE + x] >> plane) & 1) << (words * 16 - 1 - x)
            out += bits.to_bytes(words * 2, "big")
    header = struct.pack(">hhhhhIBBI", 0, 0, SIZE, SIZE, 2, 1, 3, 0, 0)
    return header + bytes(out)


def string(text):
    data = text.encode("latin-1") + b"\0"
    return struct.pack(">I", len(data)) + data


def info(kind, art, drawer_from=None):
    """kind: 2 drawer, 3 tool, 4 script (a project run by IconX)."""
    normal, selected = states(art)
    drawer = kind == 2
    drawer_data = drawer_tail = b""
    if drawer:
        if drawer_from:
            old = pathlib.Path(drawer_from).read_bytes()
            assert old[:2] == b"\xe3\x10" and old[48] == 2, "not a drawer icon"
            drawer_data = old[78:78 + 56]
        else:
            # NewWindow and the scroll position
            drawer_data = struct.pack(">hhhhBBIIIIIIIhhHHHii", 40, 40, 480, 200, 255, 255, 0, 0x0240027F,
                                      0, 0, 0, 0, 0, 90, 40, 0xFFFF, 0xFFFF, 1, 0, 0)
        drawer_tail = struct.pack(">IH", 0, 0)  # show as the parent does
    gadget = struct.pack(">IhhhhHHHIIIiIHI", 0, 0, 0, SIZE, SIZE, 0x0004 | 0x0002,
                         0x0001 if drawer else 0x0003, 0x0001, 1, 1, 0, 0, 0, 0, 1)
    script = kind == 4
    strings = b""
    if script:
        strings = string(SCRIPT_TOOL) + struct.pack(">I", 4 * (len(SCRIPT_TYPES) + 1))
        strings += b"".join(string(t) for t in SCRIPT_TYPES)
    head = struct.pack(">HH", 0xE310, 1) + gadget + struct.pack(
        ">BBIIiiIIi", kind, 0, script, script, -0x80000000, -0x80000000, 1 if drawer else 0, 0,
        4096 if drawer else STACK)
    return (head + drawer_data + planar(normal) + planar(selected) + strings + drawer_tail
            + colour_icon(normal, selected))


def main():
    if sys.argv[1] == "--start":
        pathlib.Path(sys.argv[2]).write_bytes(info(4, game_art()))
        return
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    drawer_from = sys.argv[2] if len(sys.argv) > 2 else None
    icons = [("viceroy.info", 3, game_art()), ("ViceroyConfig.info", 3, config_art()),
             ("Viceroy.drawer.info", 2, drawer_art())]
    sheet = Image.new("RGBA", (SIZE * 3 * 2 + 40, SIZE * 2 + 16), (170, 170, 170, 255))
    for n, (name, kind, art) in enumerate(icons):
        (out / name).write_bytes(info(kind, art, drawer_from if kind == 2 else None))
        for row, state in enumerate(states(art)):
            sheet.alpha_composite(state, (8 + n * (SIZE * 2 + 12) // 1, 4 + row * (SIZE + 8)))
        print(out / name, (out / name).stat().st_size, "bytes")
    sheet.resize((sheet.width * 4, sheet.height * 4), Image.NEAREST).save(out / "preview.png")


if __name__ == "__main__":
    main()
