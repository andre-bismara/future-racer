#!/usr/bin/env python3
"""Generates assets.inc (graphics, tables, music, sound driver) for the SNES build."""
import pathlib, re
from PIL import Image, ImageDraw
here = pathlib.Path(__file__).resolve().parent
game = (here.parent / "src" / "game.c").read_text()
out = []
# data: writes a labelled block of bytes or words
def data(label, vals, word=False):
    out.append(f"{label}:")
    for i in range(0, len(vals), 16):
        out.append(("  .word " if word else "  .byte ") + ",".join(str(v & (0xFFFF if word else 0xFF)) for v in vals[i:i+16]))
# rgb: converts RGB to a SNES colour
def rgb(r, g, b): return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)

# ---- sprite sheet: 128 tiles, 16 per row, 4bpp
sheet = Image.new("L", (128, 64), 0); px = sheet.load()
chars = re.search(r'FONT_CHARS\[\] = "(.*?)";', game).group(1)
body = game[game.index("FONT[][7] = {") + 13: game.index("static int str_len")]
glyphs = [list(map(int, g.split(","))) for g in re.findall(r"\{([\d,]+)\}", body)]
for ch, g in zip(chars, glyphs):
    t = ord(ch) - 32; ox, oy = t % 16 * 8, t // 16 * 8
    for dx, dy, col in ((2, 1, 1), (1, 0, 6)):
        for y, bits in enumerate(g):
            for x in range(5):
                if bits & (16 >> x): px[ox + x + dx, oy + y + dy] = col
# car: draws the rear view of a car at a given size
def car(size):
    im = Image.new("L", (32, 32), 0); d = ImageDraw.Draw(im)
    d.ellipse([1, 24, 30, 31], fill=1)
    d.polygon([(9, 11), (22, 11), (25, 18), (6, 18)], fill=4)
    d.polygon([(11, 12), (20, 12), (21, 14), (10, 14)], fill=5)
    d.polygon([(5, 17), (26, 17), (30, 27), (1, 27)], fill=2)
    d.rectangle([2, 23, 29, 27], fill=3)
    d.rectangle([4, 23, 11, 26], fill=5); d.rectangle([20, 23, 27, 26], fill=5)
    d.rectangle([6, 10, 7, 18], fill=3); d.rectangle([24, 10, 25, 18], fill=3)
    d.rectangle([1, 7, 30, 10], fill=2); d.line([(1, 10), (30, 10)], fill=3)
    return im if size == 32 else im.resize((size, size), Image.NEAREST)
sheet.paste(car(32), (0, 32)); sheet.paste(car(16), (32, 32)); sheet.paste(car(8), (48, 32))
tiles = []
for t in range(128):
    ox, oy = t % 16 * 8, t // 16 * 8
    for planes in ((0, 1), (2, 3)):
        for y in range(8):
            for p in planes:
                tiles.append(sum(((px[ox + x, oy + y] >> p) & 1) << (7 - x) for x in range(8)))
data("obj_tiles", tiles)
objpal = []
# pal: appends one sprite palette
def pal(body, text):
    c = [(0,0,0), (6,4,12), body, tuple(v // 2 for v in body), (30,110,170), (170,250,255), text]
    objpal.extend(rgb(*v) for v in c + [(0,0,0)] * 9)
W = (255,255,255)
for body_, text in (((255,40,70), W), ((255,40,70), W), ((255,200,0), W), ((60,255,90), W), ((190,80,255), W),
                    (W, (255,220,60)), (W, (0,240,255)), (W, (255,60,170))):
    pal(body_, text)
data("obj_pal", objpal, True)

# ---- track colours (indices 1..8) and sky gradient per track
#        ground1      ground2      road1       road2       edge1        edge2        line         grid
themes = [
  [(14,10,36),(24,16,56),(44,44,66),(56,56,80),(0,240,255),(255,40,170),(0,240,255),(70,30,110)],
  [(120,52,24),(142,66,28),(56,44,48),(70,56,62),(255,210,40),(255,80,20),(255,230,120),(170,90,40)],
  [(30,70,104),(40,88,128),(40,52,70),(52,66,90),(255,255,255),(90,170,255),(190,255,250),(70,130,180)]]
skies = [((8,4,28),(110,24,120)), ((40,8,30),(230,100,30)), ((0,2,10),(20,60,110))]
for i, th in enumerate(themes):
    data(f"theme{i}", [rgb(*c) for c in th], True)
    a, b = skies[i]; tab = []
    for k in range(10):
        c = rgb(*(a[j] + (b[j] - a[j]) * k // 9 for j in range(3)))
        tab += [8, 0, 0, c & 255, c >> 8]
    g = rgb(*th[0]); tab += [1, 0, 0, g & 255, g >> 8, 0]
    data(f"sky{i}", tab)

# ---- perspective tables for the 144 lines below the horizon (n = 1..144)
data("scale_tab", [min(32000, 36864 // n) for n in range(1, 145)], True)
data("depth_tab", [min(4000, 9216 // n) for n in range(1, 145)], True)
data("bend_tab", [(144 - n) ** 2 * 127 // (143 ** 2) for n in range(0, 145)])
data("line_of_z", [max(1, min(144, 9216 // max(1, z * 8 + 4))) for z in range(256)])

# ---- tracks: 24 sections of curve strength per lap
curves = [[0,0,20,24,0,-16,-24,0,0,30,30,0,-20,0,16,0,-30,-24,0,0,22,0,0,0],
          [0,28,32,0,-32,-28,0,20,36,0,0,-36,-20,0,30,-30,0,24,24,0,-28,0,0,0],
          [0,40,40,-40,0,32,-44,-30,0,44,0,-36,40,0,-44,-44,0,36,-32,44,0,-24,0,0]]
for i, c in enumerate(curves): data(f"curves{i}", c)

# ---- music: same melody as the other versions, as DSP pitches (16-sample wave at 32 kHz)
for name in ("BASS", "LEAD"):
    nums = [int(v) for v in re.search(name + r"\[64\] = \{(.*?)\};", game, re.S).group(1).split(",")]
    data(name.lower() + "_tab", [round(n * 2.048) for n in nums], True)

# ---- SPC700 program: copy (register,value) pairs from the CPU ports into the DSP
prog = [0x8F,0x00,0x00,                     # mov $00,#0
        0xE4,0xF6, 0x64,0x00, 0xF0,0xFA,    # wait: mov a,$f6 / cmp a,$00 / beq wait
        0xC4,0x00, 0xE4,0xF4, 0xC4,0xF2, 0xE4,0xF5, 0xC4,0xF3,
        0xE4,0x00, 0xC4,0xF6, 0x2F,0xEA]    # echo counter / bra wait
img = prog + [0] * (0x100 - len(prog))
img += [0x10,0x03,0x10,0x03, 0x19,0x03,0x19,0x03]      # sample directory at $0300
img += [0] * (0x110 - len(img))
img += [0xB3] + [0x77]*4 + [0x99]*4                    # $0310 square, loop+end
img += [0xB3, 0x98,0xBA,0xDC,0xFE, 0x01,0x23,0x45,0x67]  # $0319 saw
data("spc_image", img)
out.append(f"SPC_LEN = {len(img)}")
(here / "assets.inc").write_text("\n".join(out) + "\n")

# ---- Mode 7 plane: low bytes = 128x128 tile map, high bytes = 8bpp tiles
solid = [1, 2, 3, 4, 5, 6, 7, 8]   # tile n is filled with colour solid[n]
tmap = []
for ty in range(128):
    band = (ty // 8) & 1
    for tx in range(128):
        d = tx - 64
        if -12 <= d < 12:
            if d in (-12, -11, 10, 11): t = 4 if band else 5
            elif d in (-1, 0) and band: t = 6
            else: t = 2 if band else 3
        else:
            t = 7 if (tx % 16 == 0 or ty % 16 == 0) else (0 if band else 1)
        tmap.append(t)
chars7 = []
for c in solid: chars7 += [c] * 64
chars7 += [0] * (16384 - len(chars7))
(here / "mode7.bin").write_bytes(bytes(v for pair in zip(tmap, chars7) for v in pair))
a = [min(32000, 36864 // n) for n in range(1, 145)]
(here / "m7a.bin").write_bytes(b"".join(v.to_bytes(2, "little") for v in a))
