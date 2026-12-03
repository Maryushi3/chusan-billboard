#!/usr/bin/env python3
"""Cuts border.png and intro.png for the sgb viewer out of the Super Game Boy sprite sheet
"Border #02 & #03, and Intro (NTSC)" (830 x 2328 pixels). The pictures are Nintendo's, so
they are not in this repo: look for that sheet yourself and run

    python3 sgb/make_assets.py SHEET.png out/ [--parody]

border.png  the "Super GAME BOY" border, 256 x 224
intro.png   the boot animation for sgb.h's built-in timing, 59 pictures of 256 x 224
            stacked top to bottom: black; the border without "Super" around each of the
            52 boot frames; the 6 border frames where "Super" fades in

--parody uses sgb/border_chuni.png (SEGA CHUNITHM X-Verse-X) instead, the border built into
billboard.exe: border.png is a copy of it (not needed next to billboard.exe), and intro.png gets its
logo strip, without X-Verse-X during the boot and fading it
in at the end, at the same levels as the original "Super".

Needs Pillow (and numpy for --parody)."""
import os
import sys

from PIL import Image

BG = (200, 184, 200)
# "Super" fading into the border (intro.png pictures 53..58), measured from the original
# frames: (fill, shadow) per step; the last one is X-Verse-X's colours in border_chuni.png
FADE = [((208, 160, 168), (184, 168, 200)), ((216, 136, 136), (168, 144, 200)), ((232, 91, 78), (152, 120, 208)),
        ((240, 55, 36), (136, 91, 208)), ((248, 28, 10), (105, 55, 208)), ((255, 10, 0), (78, 36, 208))]


def border_cell(sheet, x, y):
    """A 256 x 223 border cell (its top row is cut off in the sheet) as 256 x 224."""
    cell = sheet.crop((x, y, x + 256, y + 223))
    out = Image.new('RGB', (256, 224))
    out.paste(cell, (0, 1))
    out.paste(cell.crop((0, 0, 256, 1)), (0, 0))
    return out


def parody(pics, border_path):
    """The boot pictures with border_chuni.png's logo strip (frame bottom and logo, rows
    184..223): X-Verse-X hidden during the boot, then fading in."""
    import numpy as np
    strip = np.array(Image.open(border_path).convert('RGB'))[184:224]
    fill = np.all(strip == FADE[-1][0], axis=2)
    shadow = np.all(strip == FADE[-1][1], axis=2)
    out = [pics[0]]
    for k in range(1, len(pics)):
        step = k - (len(pics) - len(FADE))
        s = strip.copy()
        s[fill] = FADE[step][0] if step >= 0 else BG
        s[shadow] = FADE[step][1] if step >= 0 else BG
        a = np.array(pics[k])
        a[184:224] = s
        out.append(Image.fromarray(a))
    return out


def main():
    args = [a for a in sys.argv[1:] if a != '--parody']
    chuni = len(args) != len(sys.argv) - 1
    if len(args) != 2:
        sys.exit(__doc__)
    sheet = Image.open(args[0]).convert('RGB')
    if sheet.size != (830, 2328):
        sys.exit('expected the 830 x 2328 sheet, got %d x %d' % sheet.size)
    out = args[1]
    os.makedirs(out, exist_ok=True)

    chuni_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'border_chuni.png')
    if chuni:
        Image.open(chuni_path).convert('RGB').save(os.path.join(out, 'border.png'))
    else:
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
    if chuni:
        pics = parody(pics, chuni_path)
    strip = Image.new('RGB', (256, 224 * len(pics)))
    for i, p in enumerate(pics):
        strip.paste(p, (0, 224 * i))
    strip.save(os.path.join(out, 'intro.png'))
    print('wrote border.png and intro.png (%d pictures) to %s' % (len(pics), out))


if __name__ == '__main__':
    main()
