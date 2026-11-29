#!/usr/bin/env python3
"""Draws the original Future Racer pixel icon and writes assets/icon.ico and icon.icns."""
import pathlib
from PIL import Image, ImageDraw
# Draw the icon at 32x32, then scale and save it
im = Image.new("RGBA", (32, 32), (14, 8, 40, 255))
d = ImageDraw.Draw(im)
for y in range(0, 14, 2):
    w = int((49 - (y - 7) ** 2) ** .5) + 2
    d.line([(16 - w, y + 3), (16 + w, y + 3)], fill=(255, 60 + y * 10, 160, 255))
d.polygon([(13, 17), (18, 17), (31, 31), (0, 31)], fill=(52, 52, 76, 255))
d.line([(13, 17), (0, 31)], fill=(0, 240, 255, 255), width=2)
d.line([(18, 17), (31, 31)], fill=(0, 240, 255, 255), width=2)
d.polygon([(12, 21), (19, 21), (22, 26), (9, 26)], fill=(40, 190, 255, 255))
d.rectangle([7, 25, 24, 28], fill=(255, 40, 70, 255))
d.rectangle([9, 27, 12, 28], fill=(200, 255, 255, 255))
d.rectangle([19, 27, 22, 28], fill=(200, 255, 255, 255))
big = im.resize((1024, 1024), Image.NEAREST)
out = pathlib.Path(__file__).resolve().parent.parent / "assets"
big.resize((256, 256), Image.NEAREST).save(out / "icon.ico", sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
big.save(out / "icon.icns")
