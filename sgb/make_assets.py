#!/usr/bin/env python3
"""Cuts border.png and intro.png for sgb.exe out of the Super Game Boy sprite sheet
"Border #02 & #03, and Intro (NTSC)" (830 x 2328 pixels). The pictures are Nintendo's, so
they are not in this repo: look for that sheet yourself and run

    python3 sgb/make_assets.py SHEET.png out/

border.png  the "Super GAME BOY" border, 256 x 224
intro.png   the boot animation for sgb.h's built-in timing, 59 pictures of 256 x 224
            stacked top to bottom: black; the border without "Super" around each of the
            52 boot frames; the 6 border frames where "Super" fades in

Needs Pillow."""
import os
import sys

from PIL import Image


def border_cell(sheet, x, y):
    """A 256 x 223 border cell (its top row is cut off in the sheet) as 256 x 224."""
    cell = sheet.crop((x, y, x + 256, y + 223))
    out = Image.new('RGB', (256, 224))
    out.paste(cell, (0, 1))
    out.paste(cell.crop((0, 0, 256, 1)), (0, 0))
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sheet = Image.open(sys.argv[1]).convert('RGB')
    if sheet.size != (830, 2328):
        sys.exit('expected the 830 x 2328 sheet, got %d x %d' % sheet.size)
    out = sys.argv[2]
    os.makedirs(out, exist_ok=True)

    border_cell(sheet, 266, 5).save(os.path.join(out, 'border.png'))

    plain = border_cell(sheet, 5, 5)  # "Nintendo GAME BOY", no "Super"
    pics = [Image.new('RGB', (256, 224))]
    for r in range(11):  # 52 boot frames, 160 x 144, rows of 5
        for c in range(5 if r < 10 else 2):
            f = plain.copy()
            f.paste(sheet.crop((5 + 165 * c, 233 + 149 * r, 165 + 165 * c, 377 + 149 * r)), (48, 40))
            pics.append(f)
    for y in (1872, 2100):  # "Super" fading into the border
        for x in (5, 266, 527):
            pics.append(border_cell(sheet, x, y))
    strip = Image.new('RGB', (256, 224 * len(pics)))
    for i, p in enumerate(pics):
        strip.paste(p, (0, 224 * i))
    strip.save(os.path.join(out, 'intro.png'))
    print('wrote border.png and intro.png (%d pictures) to %s' % (len(pics), out))


if __name__ == '__main__':
    main()
