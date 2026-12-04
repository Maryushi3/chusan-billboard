#!/usr/bin/env python3
"""Cuts the pictures for the xp viewer (a Windows XP desktop) out of your own Windows XP
files. They are Microsoft's, so they are not in this repo: run

    python3 xp/make_assets.py SOURCE out/

SOURCE is a Windows XP CD image (.iso) or a folder with these files, either from the CD's
I386 folder (compressed: LUNA.MS_, ...) or from an installed Windows XP:

    luna.msstyles  explorer.exe  shell32.dll  notepad.exe  mspaint.exe  stobject.dll
    ntoskrnl.exe  logonui.exe  winlogon.exe
    tahoma.ttf  tahomabd.ttf  trebucbd.ttf  framdit.ttf  lucon.ttf  arial.ttf  arialbi.ttf
    and the user account pictures (chess.bmp, ...; optional)

and writes xp.png to put next to billboard.exe: every piece of the desktop packed into one
picture, its top rows holding the text that says where each piece is (plus the layout
numbers), 3 bytes per pixel. The wallpaper is bliss.jpg next to it (any picture; --bliss
also writes the CD's own 800 x 600 one).
The texts (titles, menus, "Start", the clock format) come from the files, so a Polish XP
gives a Polish desktop, an English one an English desktop.

Everything is drawn the way XP draws it: the Luna theme's bitmaps with the sizing rules from
its NormalBlue.ini, XP's fonts without smoothing, laid out and checked pixel by pixel against
native XP screenshots (guidebookgallery.org). Paint's own layout comes from mspaint.exe.

Compressed files are expanded with `tar` (bsdtar: macOS, Windows 10 and later) or Windows'
`expand`. Needs Pillow and numpy."""
import os
import re
import shutil
import struct
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

NEEDED = {  # file -> names to look for (installed name, CD name)
    "luna": ("luna.msstyles", "luna.ms_"),
    "explorer": ("explorer.exe", "explorer.ex_"),
    "shell32": ("shell32.dll", "shell32.dl_"),
    "notepad": ("notepad.exe", "notepad.ex_"),
    "mspaint": ("mspaint.exe", "mspaint.ex_"),
    "stobject": ("stobject.dll", "stobject.dl_"),
    "tahoma": ("tahoma.ttf", "tahoma.tt_"),
    "trebucbd": ("trebucbd.ttf", "trebucbd.tt_"),
    "framdit": ("framdit.ttf", "framdit.tt_"),
    "lucon": ("lucon.ttf", "lucon.tt_"),
    "ntoskrnl": ("ntoskrnl.exe", "ntoskrnl.ex_"),
    "logonui": ("logonui.exe", "logonui.ex_"),
    "winlogon": ("winlogon.exe", "winlogon.ex_"),
    "tahomabd": ("tahomabd.ttf", "tahomabd.tt_"),
    "arial": ("arial.ttf", "arial.tt_"),
    "arialbi": ("arialbi.ttf", "arialbi.tt_"),
}
# the user account pictures, in the viewer's order: name -> (installed name, CD name)
PICTURES = {
    "airplane": ("airplane.bmp", "airplane.bm_"), "astronaut": ("astronaut.bmp", "astro.bm_"),
    "beach": ("beach.bmp", "beach.bm_"), "butterfly": ("butterfly.bmp", "butterfl.bm_"),
    "car": ("car.bmp", "car.bm_"), "cat": ("cat.bmp", "cat.bm_"), "chess": ("chess.bmp", "chess.bm_"),
    "dirtbike": ("dirt bike.bmp", "dirtbike.bm_"), "dog": ("dog.bmp", "dog.bm_"), "drip": ("drip.bmp", "drip.bm_"),
    "duck": ("duck.bmp", "duck.bm_"), "fish": ("fish.bmp", "fish.bm_"), "frog": ("frog.bmp", "frog.bm_"),
    "guitar": ("guitar.bmp", "guitar.bm_"), "horses": ("horses.bmp", "horses.bm_"), "kick": ("kick.bmp", "kick.bm_"),
    "liftoff": ("lift-off.bmp", "liftoff.bm_"), "palmtree": ("palm tree.bmp", "palmtree.bm_"),
    "pinkflower": ("pink flower.bmp", "pnkflowr.bm_"), "redflower": ("red flower.bmp", "redflowr.bm_"),
    "skater": ("skater.bmp", "skater.bm_"), "snowflake": ("snowflake.bmp", "snwflake.bm_"),
    "soccer": ("soccer.bmp", "soccer.bm_"), "guest": ("guest.bmp", "guest.bm_"),
}
OPTIONAL = dict({"bliss": ("bliss.jpg", "bliss.jp_")}, **{"pic_" + k: v for k, v in PICTURES.items()})

# ---------------------------------------------------------------- source files


def iso_files(path):
    """{UPPER PATH: (lba, size)} of an ISO 9660 image (Joliet names if it has them)"""
    f = open(path, "rb")
    root = None
    joliet = False
    for s in range(16, 64):
        f.seek(s * 2048)
        vd = f.read(2048)
        if vd[0] == 255:
            break
        if vd[0] == 1 and root is None:
            root = vd[156:190]
        if vd[0] == 2 and vd[88:91] in (b"%/@", b"%/C", b"%/E"):
            root, joliet = vd[156:190], True
    out = {}

    def walk(rec, prefix):
        lba, size = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0]
        f.seek(lba * 2048)
        data = f.read(size)
        o = 0
        while o < len(data):
            n = data[o]
            if n == 0:
                o = (o // 2048 + 1) * 2048
                continue
            r = data[o:o + n]
            o += n
            name = r[33:33 + r[32]]
            if name in (b"\0", b"\1"):
                continue
            name = (name.decode("utf-16be") if joliet else name.decode("latin1")).split(";")[0]
            if r[25] & 2:
                walk(r, prefix + name + "/")
            else:
                out[(prefix + name).upper()] = (struct.unpack_from("<I", r, 2)[0], struct.unpack_from("<I", r, 10)[0])

    walk(root, "")
    return f, out


def expand(src, tmp):
    """a CD file (LUNA.MS_) -> the expanded file's path"""
    src, tmp = os.path.abspath(src), os.path.abspath(tmp)
    before = set(os.listdir(tmp))
    for cmd in (["tar", "-xf", src], ["expand", src, "-F:*", tmp]):
        try:
            subprocess.run(cmd, cwd=tmp, check=True, capture_output=True)
        except (OSError, subprocess.CalledProcessError):
            continue
        new = set(os.listdir(tmp)) - before
        if new:
            return os.path.join(tmp, new.pop())
    sys.exit(f"can't expand {src}: needs tar (bsdtar) or Windows' expand")


def gather(source, tmp):
    """{key: path of the usable file}"""
    want = dict(NEEDED, **OPTIONAL)
    found = {}
    if os.path.isfile(source):
        f, files = iso_files(source)
        for key, names in want.items():
            for p, (lba, size) in files.items():
                if os.path.basename(p).lower() in names and p.startswith("I386/"):
                    f.seek(lba * 2048)
                    raw = os.path.join(tmp, "raw_" + os.path.basename(p))
                    open(raw, "wb").write(f.read(size))
                    found[key] = raw
                    break
    else:
        for dirpath, _, names in os.walk(source):
            for n in names:
                for key, wanted in want.items():
                    if n.lower() in wanted and key not in found:
                        found[key] = os.path.join(dirpath, n)
    for key, p in list(found.items()):
        if p.lower().endswith("_"):
            found[key] = expand(p, tmp)
    missing = [NEEDED[k][0] for k in NEEDED if k not in found]
    if missing:
        sys.exit("not found in " + source + ": " + ", ".join(missing))
    return found


# ---------------------------------------------------------------- PE resources


def pe_resources(path):
    """[(type, name, lang, data)]"""
    d = open(path, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    optsz = struct.unpack_from("<H", d, pe + 20)[0]
    opt = pe + 24
    dd = opt + (96 if struct.unpack_from("<H", d, opt)[0] == 0x10B else 112)
    rsrc_rva = struct.unpack_from("<I", d, dd + 16)[0]
    secs = [struct.unpack_from("<8sIIII", d, opt + optsz + i * 40)[1:] for i in range(nsec)]

    def off(rva):
        for vsz, va, rsz, rptr in secs:
            if va <= rva < va + max(vsz, rsz):
                return rva - va + rptr
        raise ValueError(hex(rva))

    base = off(rsrc_rva)

    def name_of(e):
        if e & 0x80000000:
            o = base + (e & 0x7FFFFFFF)
            return d[o + 2:o + 2 + 2 * struct.unpack_from("<H", d, o)[0]].decode("utf-16le")
        return e

    out = []

    def walk(o, path):
        nn, ni = struct.unpack_from("<HH", d, base + o + 12)
        for i in range(nn + ni):
            e, t = struct.unpack_from("<II", d, base + o + 16 + i * 8)
            if t & 0x80000000:
                walk(t & 0x7FFFFFFF, path + [name_of(e)])
            else:
                rva, sz = struct.unpack_from("<II", d, base + t)
                out.append((*path, name_of(e), d[off(rva):off(rva) + sz]))

    walk(0, [])
    return out


class PE:
    def __init__(self, path):
        self.res = {}
        self.lang = None
        for t, name, lang, data in pe_resources(path):
            self.res.setdefault(t, {}).setdefault(name, data)
            if t == 16:
                self.lang = lang

    def get(self, t, name):
        return self.res[t][name]

    def names(self, t):
        return list(self.res.get(t, {}))

    def bitmap(self, name):
        return dib(self.get(2, name))

    def strings(self):
        out = {}
        for blk, d in self.res.get(6, {}).items():
            o = 0
            for i in range(16):
                n = struct.unpack_from("<H", d, o)[0]
                o += 2
                if n:
                    out[(blk - 1) * 16 + i] = d[o:o + 2 * n].decode("utf-16le")
                o += 2 * n
        return out

    def icon(self, name, size):
        """the group icon's size x size entry with the most colours, RGBA"""
        g = self.get(14, name)
        best = None
        for i in range(struct.unpack_from("<H", g, 4)[0]):
            w, h, _, _, _, bpp, _, iid = struct.unpack_from("<BBBBHHIH", g, 6 + i * 14)
            if (w or 256) == size and (best is None or bpp > best[0]):
                best = (bpp, iid)
        return dib(self.get(3, best[1]), icon=True)

    def menu(self, name):
        """top-level texts of a MENU resource"""
        d = self.get(4, name)

        def text(o):
            e = o
            while d[e:e + 2] != b"\0\0":
                e += 2
            return d[o:e].decode("utf-16le"), e + 2

        def items(o):
            out = []
            while True:
                fl = struct.unpack_from("<H", d, o)[0]
                o += 2
                if fl & 0x10:  # MF_POPUP: no id, then its own items
                    t, o = text(o)
                    o = items(o)[1]
                else:
                    t, o = text(o + 2)
                out.append(t)
                if fl & 0x80:  # MF_END
                    return out, o

        return items(4)[0]


def rle(d, o, w, h, bpp):
    idx = np.zeros((h, w), np.uint8)
    x = y = 0
    while o + 1 < len(d) and y < h:
        n, v = d[o], d[o + 1]
        o += 2
        if n:
            for k in range(n):
                if x < w:
                    idx[y, x] = v if bpp == 8 else (v >> 4 if k % 2 == 0 else v & 15)
                x += 1
        elif v == 0:
            x, y = 0, y + 1
        elif v == 1:
            break
        elif v == 2:
            x, y, o = x + d[o], y + d[o + 1], o + 2
        else:
            nb = v if bpp == 8 else (v + 1) // 2
            for k in range(v):
                b = d[o + (k if bpp == 8 else k // 2)]
                if x < w:
                    idx[y, x] = b if bpp == 8 else (b >> 4 if k % 2 == 0 else b & 15)
                x += 1
            o += nb + (nb & 1)
    return idx


def dib(d, icon=False):
    """a BITMAP / ICON resource -> RGBA (top row first)"""
    hsz, w, h, _, bpp, comp = struct.unpack_from("<IiiHHI", d, 0)
    clr = struct.unpack_from("<I", d, 32)[0]
    if icon:
        h //= 2
    flip = h > 0
    h = abs(h)
    o = hsz + (12 if comp == 3 and hsz == 40 else 0)
    ncol = clr or (1 << bpp if bpp <= 8 else 0)
    pal = np.frombuffer(d, np.uint8, ncol * 4, o).reshape(-1, 4) if ncol else None
    o += ncol * 4
    stride = ((w * bpp + 31) // 32) * 4
    if bpp <= 8:
        if comp in (1, 2):
            idx = rle(d, o, w, h, bpp)
        else:
            raw = np.frombuffer(d, np.uint8, stride * h, o).reshape(h, stride)
            o += stride * h
            bits = np.unpackbits(raw, axis=1)[:, :w * bpp].reshape(h, w, bpp)
            idx = (bits * (1 << np.arange(bpp - 1, -1, -1))).sum(-1)
        pal = np.concatenate([pal, np.zeros((max(0, (1 << bpp) - len(pal)), 4), np.uint8)])
        c = pal[idx]
        rgba = np.stack([c[..., 2], c[..., 1], c[..., 0], np.full((h, w), 255, np.uint8)], -1)
    else:
        raw = np.frombuffer(d, np.uint8, stride * h, o).reshape(h, stride)
        o += stride * h
        if bpp == 32:
            p = raw[:, :w * 4].reshape(h, w, 4)
            rgba = np.stack([p[..., 2], p[..., 1], p[..., 0], p[..., 3]], -1)
            if not icon and not rgba[..., 3].any():
                rgba[..., 3] = 255
        elif bpp == 24:
            p = raw[:, :w * 3].reshape(h, w, 3)
            rgba = np.concatenate([p[..., ::-1], np.full((h, w, 1), 255, np.uint8)], -1)
        else:
            raise ValueError(f"{bpp}-bit bitmap")
    rgba = rgba.astype(np.uint8)
    if icon and not (bpp == 32 and rgba[..., 3].any()):
        ms = ((w + 31) // 32) * 4
        m = np.unpackbits(np.frombuffer(d, np.uint8, ms * h, o).reshape(h, ms), axis=1)[:, :w]
        rgba[..., 3] = np.where(m, 0, 255)
    return np.ascontiguousarray(rgba[::-1] if flip else rgba)


# ---------------------------------------------------------------- the theme


def keyed(img, key=(255, 0, 255)):
    out = img.copy()
    m = (img[..., 0] == key[0]) & (img[..., 1] == key[1]) & (img[..., 2] == key[2])
    out[..., 3] = np.where(m, 0, out[..., 3])
    return out


def frame(img, i, n, horizontal=False):
    if horizontal:
        w = img.shape[1] // n
        return img[:, i * w:(i + 1) * w]
    h = img.shape[0] // n
    return img[i * h:(i + 1) * h]


def stretch(src, w, h):
    sh, sw = src.shape[:2]
    return src[np.arange(h) * sh // h][:, np.arange(w) * sw // w]


def tile(src, w, h):
    sh, sw = src.shape[:2]
    return src[np.arange(h) % sh][:, np.arange(w) % sw]


def nine(src, w, h, m, mode="stretch"):
    """XP's sizing: m = left, right, top, bottom margins (SizingMargins)"""
    l, r, t, b = m
    sh, sw = src.shape[:2]
    if l + r > w:
        l = w * l // max(l + r, 1)
        r = w - l
    if t + b > h:
        t = h * t // max(t + b, 1)
        b = h - t
    f = stretch if mode == "stretch" else tile
    out = np.zeros((h, w, 4), np.uint8)
    for y0, y1, sy0, sy1 in ((0, t, 0, t), (t, h - b, t, sh - b), (h - b, h, sh - b, sh)):
        for x0, x1, sx0, sx1 in ((0, l, 0, l), (l, w - r, l, sw - r), (w - r, w, sw - r, sw)):
            if y1 > y0 and x1 > x0 and sy1 > sy0 and sx1 > sx0:
                piece = src[sy0:sy1, sx0:sx1]
                same = piece.shape[:2] == (y1 - y0, x1 - x0)
                out[y0:y1, x0:x1] = piece if same else f(piece, x1 - x0, y1 - y0)
    return out


def ints(s):
    return [int(x) for x in re.split(r"[ ,]+", s.strip()) if x]


class Theme:
    def __init__(self, pe):
        self.bmp = {}
        for n in pe.names(2):
            if isinstance(n, str) and n.endswith("_BMP"):  # BLUE_FRAMECAPTION_BMP
                self.bmp[n[:-4].replace("_", "\\", 1) + ".BMP"] = pe.bitmap(n)
        self.ini = {}
        cur = None
        for line in pe.get("TEXTFILE", "NORMALBLUE_INI").decode("utf-16le").splitlines():
            line = line.split(";")[0].strip()
            if line.startswith("["):
                cur = self.ini.setdefault(line.strip("[]").strip().lower(), {})
            elif "=" in line and cur is not None:
                k, v = line.split("=", 1)
                cur[k.strip().lower()] = v.strip()

    def image(self, path, transparent=False, tcolor=None):
        img = self.bmp[path.upper()]
        if transparent and not (img[..., 3] < 255).any():
            img = keyed(img, tcolor or (255, 0, 255))
        return img

    def part(self, sec):
        s = self.ini[sec.lower()]
        tc = tuple(ints(s["transparentcolor"])) if "transparentcolor" in s else None
        return self.image(s["imagefile"], s.get("transparent", "false").lower() == "true", tc)

    def render(self, sec, w, h, state=0):
        s = self.ini[sec.lower()]
        img = frame(self.part(sec), state, int(s.get("imagecount", "1")),
                    s.get("imagelayout", "horizontal").lower() != "vertical")
        mode = s.get("sizingtype", "stretch").lower()
        if mode == "truesize":
            return img
        return nine(img, w, h, ints(s.get("sizingmargins", "0,0,0,0")), "tile" if mode == "tile" else "stretch")

    def glyph(self, name, state):
        g = frame(self.bmp["BLUE\\" + name + ".BMP"], state, 8)
        return g if (g[..., 3] < 255).any() else keyed(g)


# ---------------------------------------------------------------- drawing


class Canvas:
    """premultiplied RGBA, float"""

    def __init__(self, w, h, rgb=None):
        self.a = np.zeros((h, w, 4), np.float32)
        if rgb is not None:
            self.a[..., :3] = rgb
            self.a[..., 3] = 1

    @property
    def w(self):
        return self.a.shape[1]

    @property
    def h(self):
        return self.a.shape[0]

    def over(self, src, x, y, clip=None):
        """src: premultiplied float RGBA"""
        h, w = src.shape[:2]
        X1, Y1 = (clip if clip else (self.w, self.h))
        x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + w, X1), min(y + h, Y1)
        if x1 <= x0 or y1 <= y0:
            return
        s = src[y0 - y:y1 - y, x0 - x:x1 - x]
        d = self.a[y0:y1, x0:x1]
        self.a[y0:y1, x0:x1] = s + d * (1 - s[..., 3:4])

    def blit(self, img, x, y):
        f = img.astype(np.float32)
        a = f[..., 3:4] / 255
        self.over(np.concatenate([f[..., :3] * a, a], -1), x, y)

    def fill(self, x, y, w, h, rgb):
        x0, y0 = max(x, 0), max(y, 0)
        self.a[y0:y + h, x0:x + w, :3] = rgb
        self.a[y0:y + h, x0:x + w, 3] = 1

    def mask(self, m, x, y, rgb, clip=None):
        a = m[..., None].astype(np.float32)
        self.over(np.concatenate([a * np.array(rgb, np.float32), a], -1), x, y, clip)

    def rgba8(self):
        a = self.a[..., 3:4]
        rgb = np.where(a > 0, self.a[..., :3] / np.maximum(a, 1e-6), 0)
        return np.clip(np.concatenate([rgb, a * 255], -1) + 0.5, 0, 255).astype(np.uint8)


class Fonts:
    """XP's fonts as GDI draws them at 96 dpi: hinted, whole-pixel advances, no smoothing
    (only the Start button's text is smoothed)"""

    def __init__(self, files):
        self.files = files
        self.cache = {}

    def font(self, key, px):
        if (key, px) not in self.cache:
            self.cache[key, px] = ImageFont.truetype(self.files[key], px, layout_engine=ImageFont.Layout.BASIC)
        return self.cache[key, px]

    PAD = 4  # masks start PAD pixels left of and above the pen: some ink is there (Tahoma's W)

    def mask(self, s, key, px, aa=False):
        f = self.font(key, px)
        asc, desc = f.getmetrics()
        P = self.PAD
        im = Image.new("L", (int(f.getlength(s)) + px + 4 + P, asc + desc + 4 + P), 0)
        dr = ImageDraw.Draw(im)
        dr.fontmode = "L" if aa else "1"
        dr.text((P, P), s, fill=255, font=f)
        return np.asarray(im).astype(np.float32) / 255

    def width(self, s, key, px):
        return int(round(self.font(key, px).getlength(s)))

    def draw(self, cv, s, x, y, rgb, key="tahoma", px=11, aa=False, clip=None):
        cv.mask(self.mask(s, key, px, aa), x - self.PAD, y - self.PAD, rgb, clip)
        return self.width(s, key, px)


def box_blur(m, r):
    k = 2 * r + 1
    p = np.pad(m, r)
    c = np.pad(np.cumsum(np.cumsum(p, 0), 1), ((1, 0), (1, 0)))
    return (c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]) / (k * k)


# Luna's system colours (NormalBlue.ini [SysMetrics]) for the classic 3D parts
FACE, HI, LIGHT, SHADOW, DK = (236, 233, 216), (255, 255, 255), (241, 239, 226), (172, 168, 153), (113, 111, 100)
CAP_H, BORDER = 30, 4  # caption incl. the top border, the other borders (fitted on notepad)


class Painter:
    def __init__(self, th, fonts):
        self.th, self.ft = th, fonts

    def window(self, cv, w, h, title, icon):
        """an active window frame on the whole canvas; returns the client rect"""
        th, ft = self.th, self.ft
        cv.blit(th.render("Window.Caption", w, CAP_H, 0), 0, 0)
        cv.blit(th.render("Window.FrameLeft", BORDER, h - CAP_H - BORDER, 0), 0, CAP_H)
        cv.blit(th.render("Window.FrameRight", BORDER, h - CAP_H - BORDER, 0), w - BORDER, CAP_H)
        cv.blit(th.render("Window.FrameBottom", w, BORDER, 0), 0, h - BORDER)
        for off, bg, g in ((-27, "CLOSEBUTTON", "CLOSEGLYPH"), (-50, "CAPTIONBUTTON", "MAXIMIZEGLYPH"),
                           (-73, "CAPTIONBUTTON", "MINIMIZEGLYPH")):
            cv.blit(frame(th.bmp["BLUE\\" + bg + ".BMP"], 0, 8), w + off, 6)
            cv.blit(th.glyph(g, 0), w + off + 4, 10)
        cv.blit(icon, 6, 8)
        ft.draw(cv, title, 27, 10, (10, 24, 131), "trebucbd", 13)  # shadow
        ft.draw(cv, title, 26, 9, (255, 255, 255), "trebucbd", 13)
        return BORDER, CAP_H, w - 2 * BORDER, h - CAP_H - BORDER

    def menubar(self, cv, x, y, w, items):
        cv.fill(x, y, w, 19, FACE)
        px = x + 6
        for it in items:
            adv = self.ft.draw(cv, it.replace("&", ""), px, y + 2, (0, 0, 0))  # no underlines until Alt
            px += ((adv + 1) & ~1) + 10
        cv.fill(x, y + 19, w, 1, HI)
        return 20

    def arrow(self, cv, x, y, kind):
        """disabled scroll arrow; kind 0 up, 1 down, 2 left, 3 right"""
        cv.blit(frame(self.th.part("ScrollBar.ArrowBtn"), kind * 4 + 3, 16), x, y)
        cv.blit(frame(self.th.image("Blue\\ScrollArrowGlyphs.bmp", True), kind * 4 + 3, 16), x + 4, y + 4)

    def scrollbars(self, cv, x, y, w, h):
        """disabled vertical + horizontal scroll bars and the size box inside x, y, w, h"""
        th = self.th
        cv.blit(th.render("Scrollbar.UpperTrackVert", 17, h - 17, 0), x + w - 17, y)
        self.arrow(cv, x + w - 17, y, 0)
        self.arrow(cv, x + w - 17, y + h - 34, 1)
        cv.blit(th.render("Scrollbar.UpperTrackHorz", w - 17, 17, 0), x, y + h - 17)
        self.arrow(cv, x, y + h - 17, 2)
        self.arrow(cv, x + w - 34, y + h - 17, 3)
        cv.fill(x + w - 17, y + h - 17, 17, 17, FACE)
        cv.blit(frame(th.part("ScrollBar.SizeBox"), 0, 2, True), x + w - 17, y + h - 17)

    def edge(self, cv, x, y, w, h, tl, br, tl2=None, br2=None):
        cv.fill(x, y, w, 1, tl), cv.fill(x, y, 1, h, tl)
        cv.fill(x, y + h - 1, w, 1, br), cv.fill(x + w - 1, y, 1, h, br)
        if tl2:
            cv.fill(x + 1, y + 1, w - 2, 1, tl2), cv.fill(x + 1, y + 1, 1, h - 2, tl2)
            cv.fill(x + 1, y + h - 2, w - 2, 1, br2), cv.fill(x + w - 2, y + 1, 1, h - 2, br2)

    def raised(self, cv, x, y, w, h):
        self.edge(cv, x, y, w, h, HI, DK, LIGHT, SHADOW)

    def sunken(self, cv, x, y, w, h):
        self.edge(cv, x, y, w, h, SHADOW, HI, DK, LIGHT)

    def dither(self, cv, x, y, w, h):
        yy, xx = np.mgrid[0:h, 0:w]
        rgb = np.where(((xx + yy) % 2 == 0)[..., None], np.array(HI, np.float32), np.array(FACE, np.float32))
        cv.a[y:y + h, x:x + w, :3] = rgb
        cv.a[y:y + h, x:x + w, 3] = 1


# ---------------------------------------------------------------- the pieces

NP_ART = (2, 2, 1)  # Notepad: characters and lines per LED, spaces between LEDs
NP_CELL = (8, 13)   # Lucida Console 10 pt: advance, line height
TRAY = dict(icon_x=19, icon_w=16, gap=8, pad=13, icon_y=7, clock_y=8)  # fitted: native taskbar shots
RAMPS = " ░▒▓█" + " .:-=+*#%@"
CLOCK_CHARS = "0123456789: APM"
PAINT_W = 600
PAINT_CANVAS_H = 300


def build(files):
    luna = PE(files["luna"])
    th = Theme(luna)
    ft = Fonts(files)
    pt = Painter(th, ft)
    exp, sh, npx, mp, sto = (PE(files[k]) for k in ("explorer", "shell32", "notepad", "mspaint", "stobject"))
    lang = exp.lang or 1033
    es, ss, ns, ms = exp.strings(), sh.strings(), npx.strings(), mp.strings()
    np_title = ns[4] + ns[5]                                  # "Bez tytułu" + " - Notatnik"
    paint_title = ms[2].split("\n")[1] + " - " + ms[57344]    # MFC: "doc - app"
    start_text, bin_name, status = es[578], ss[8964], ms[57345]
    np_menu = npx.menu(npx.names(4)[0])
    paint_menu = mp.menu(2)
    np_icon, paint_icon = npx.icon(npx.names(14)[0], 16), mp.icon(mp.names(14)[0], 16)

    sprites, values = {}, {}

    def taskbar_bg(w):
        cv = Canvas(w, 30)
        cv.blit(th.render("TaskBar.BackgroundBottom", w, 30), 0, 0)
        return cv

    sprites["taskbar"] = taskbar_bg(50).rgba8()

    # Start: 32 tall from the taskbar's top (the last 2 rows fall off the screen), flag at
    # 10, 5, the text in Franklin Gothic Medium Italic 14 pt with a soft shadow (fitted)
    cv = taskbar_bg(99)
    cv.blit(th.render("Start::Button", 99, 32, 0), 0, 0)
    cv.blit(exp.bitmap(143), 10, 5)
    ft.draw(cv, start_text, 36, 5, (69, 76, 16), "framdit", 19, aa=True)
    ft.draw(cv, start_text, 34, 3, (255, 255, 255), "framdit", 19, aa=True)
    sprites["start"] = cv.rgba8()

    def task_button(title, icon, w=147):
        cv = taskbar_bg(w)
        cv.blit(th.render("TaskBand::Toolbar.Button", w, 30, 2), 0, 0)  # pressed: the active window
        cv.blit(icon, 11, 8)
        room = w - 31 - 8
        if ft.width(title, "tahoma", 11) > room:
            while title and ft.width(title + "...", "tahoma", 11) > room:
                title = title[:-1]
            title += "..."
        ft.draw(cv, title, 31, 9, (255, 255, 255))
        return cv.rgba8()

    sprites["task_notepad"] = task_button(np_title, np_icon)
    sprites["task_paint"] = task_button(paint_title, paint_icon)
    values["task_x"] = [106]

    # the tray's background at the taskbar's height; the viewer stretches it to the clock
    tsec = "TrayNotifyHoriz::TrayNotify.Background"
    src = th.part(tsec)
    sprites["tray_bg"] = th.render(tsec, src.shape[1], 30)
    values["tray_margins"] = ints(th.ini[tsec.lower()]["sizingmargins"])[:2]
    sprites["tray_icon"] = sto.icon(230, 16)  # the volume icon
    values["tray"] = [TRAY[k] for k in ("icon_x", "icon_w", "gap", "pad", "icon_y", "clock_y")]

    # Recycle Bin: icon at (W - 56, taskbar - 82), label centred 4 below, shadowed (fitted)
    icon = sh.icon(32, 32)
    lm = ft.mask(bin_name, "tahoma", 11)[Fonts.PAD - 1:, Fonts.PAD - 1:]  # 1 pixel of room left / above
    lw = ft.width(bin_name, "tahoma", 11)
    lx = 16 - lw // 2 - 1
    x0 = min(0, lx - 2)
    x1 = max(32, lx + lm.shape[1] + 2)
    cv = Canvas(x1 - x0, 36 + lm.shape[0] + 2)
    cv.blit(icon, -x0, 0)
    shadow = np.clip(box_blur(np.pad(lm, 1), 1), 0, 1)
    cv.mask(shadow, lx - x0 + 1 - 1, 36 - 1 + 1 - 1, (0, 0, 0))
    cv.mask(lm, lx - x0, 36 - 1, (255, 255, 255))
    sprites["bin"] = cv.rgba8()
    values["bin_at"] = [-56 + x0, -82]

    # Notepad with the ASCII art's room (one empty line, two spaces in), in Lucida Console
    # 10 pt and, for the big window, twice that
    def notepad(k):
        cw, lh = NP_CELL[0] * k, NP_CELL[1] * k
        chars_per_led, lines_per_led, gap = NP_ART
        art_w = (11 * chars_per_led + 10 * gap) * cw
        art_h = 10 * lines_per_led * lh
        w = BORDER + 2 + 1 + 2 * cw + art_w + 2 * cw + 17 + 2 + BORDER
        h = CAP_H + 20 + 2 + lh + art_h + lh + 17 + 2 + BORDER
        cv = Canvas(w, h)
        cx, cy, ccw, cch = pt.window(cv, w, h, np_title, np_icon)
        cy += pt.menubar(cv, cx, cy, ccw, np_menu)
        cv.fill(cx, cy, ccw, cch - 20, (127, 157, 185))           # themed client edge: border...
        cv.fill(cx + 1, cy + 1, ccw - 2, cch - 22, (255, 255, 255))  # ...and white
        ix, iy, iw, ih = cx + 2, cy + 2, ccw - 4, cch - 24
        pt.scrollbars(cv, ix, iy, iw, ih)
        sfx = "_big" if k > 1 else ""
        sprites["notepad" + sfx] = cv.rgba8()
        values["notepad_text" + sfx] = [ix + 1 + 2 * cw, iy + lh]
        values["notepad_art" + sfx] = list(NP_ART) + [cw, lh]

    notepad(1)
    notepad(2)

    # Paint (mspaint.exe 5.1's layout, measured under Wine; the classic 3D parts in Luna's
    # colours): toolbox 56 wide (2 x 8 buttons of 25), workspace, colour box 49, status bar.
    # The big window has twice the workspace (and the canvas twice as big).
    tb = mp.bitmap(859)
    tools = [keyed(tb[:, i * 16:(i + 1) * 16], (255, 0, 0)) for i in range(16)]
    d = open(files["mspaint"], "rb").read()
    i = d.find(struct.pack("<III", 0x000000, 0x808080, 0x000080))  # the 16-colour table...
    palette = [(c & 255, c >> 8 & 255, c >> 16 & 255) for c in struct.unpack_from("<28I", d, i + 64)]  # ...then the 28

    def paint(k):
        sb_h, cb_h = 22, 49
        chrome_w = 2 * BORDER + 56 + 4
        w = (PAINT_W - chrome_w) * k + chrome_w
        h = CAP_H + 20 + 4 + PAINT_CANVAS_H * k + 40 * k + cb_h + sb_h + BORDER
        cv = Canvas(w, h)
        cx, cy, ccw, cch = pt.window(cv, w, h, paint_title, paint_icon)
        mh = pt.menubar(cv, cx, cy, ccw, paint_menu)
        cy, cch = cy + mh, cch - mh
        cv.fill(cx, cy, ccw, cch, FACE)
        sb_y = cy + cch - sb_h
        cb_y = sb_y - cb_h
        for n in range(16):
            bx, by = cx + 3 + (n % 2) * 25, cy + 4 + (n // 2) * 25
            if n == 6:  # the pencil, Paint's tool at start: pressed, dithered
                pt.dither(cv, bx + 1, by + 1, 23, 23)
                pt.sunken(cv, bx, by, 25, 25)
                cv.blit(tools[n], bx + 5, by + 5)
            else:
                pt.raised(cv, bx, by, 25, 25)
                cv.blit(tools[n], bx + 4, by + 4)
        pt.sunken(cv, cx + 7, cy + 209, 42, 66)
        wx, wy, ww, wh = cx + 56, cy - 1, ccw - 56, cb_y - (cy - 1)
        pt.sunken(cv, wx, wy, ww, wh)
        cv.fill(wx + 2, wy + 2, ww - 4, wh - 4, (128, 128, 128))
        sfx = "_big" if k > 1 else ""
        # Paint's canvas: 3 px into the workspace (the size handles take 3 more on its right
        # and bottom); its size for the LED shapes at 24 x 30 per LED
        values["paint_canvas" + sfx] = [wx + 5, wy + 5, 11 * 24 * k, PAINT_CANVAS_H * k]
        values["paint_ws" + sfx] = [wx + 2, wy + 2, ww - 4, wh - 4]
        cv.fill(cx, cb_y, ccw, 1, SHADOW)
        cv.fill(cx, cb_y + 1, ccw, 1, HI)
        pt.sunken(cv, cx + 1, cb_y + 8, 30, 32)
        pt.dither(cv, cx + 3, cb_y + 10, 26, 28)
        cv.fill(cx + 12, cb_y + 21, 14, 14, (0, 0, 0))
        cv.fill(cx + 13, cb_y + 22, 12, 12, (255, 255, 255))
        cv.fill(cx + 5, cb_y + 13, 14, 14, (0, 0, 0))
        cv.fill(cx + 6, cb_y + 14, 12, 12, (0, 0, 0))
        for n, col in enumerate(palette):
            sx, sy = cx + 31 + (n % 14) * 16, cb_y + 8 + (n // 14) * 16
            pt.sunken(cv, sx, sy, 16, 16)
            cv.fill(sx + 2, sy + 2, 12, 12, col)
        cv.blit(th.render("Status", ccw, sb_h, 0), cx, sb_y)
        sep = th.part("Status.Pane")
        for px in (ccw - 230, ccw - 115):
            cv.blit(sep, cx + px, sb_y + sb_h - sep.shape[0])
        grip = frame(th.part("Status.Gripper"), 0, 2, True)
        cv.blit(grip, cx + ccw - grip.shape[1], sb_y + sb_h - grip.shape[0])
        ft.draw(cv, status, cx + 4, sb_y + (sb_h - 13) // 2 + 1, (0, 0, 0), clip=(cx + ccw - 232, cv.h))
        sprites["paint" + sfx] = cv.rgba8()

    paint(1)
    paint(2)

    # glyphs, each in a cell of its advance x the line height
    glyphs = []
    P = Fonts.PAD
    for ch in CLOCK_CHARS:
        m = ft.mask(ch, "tahoma", 11)
        a = ft.width(ch, "tahoma", 11)
        glyphs.append(("clock", ch, m[P:P + 13, P:P + max(a, 1)], (255, 255, 255)))
    for key, k in (("np", 1), ("np2", 2)):
        cw, lh = NP_CELL[0] * k, NP_CELL[1] * k
        for ch in dict.fromkeys(RAMPS):
            m = ft.mask(ch, "lucon", lh)
            glyphs.append((key, ch, m[P:P + lh + 1, P:P + cw], (0, 0, 0)))  # 10 pt blocks reach 1 row into the next line
    boot_pieces(files, ft, sprites, values, glyphs)
    clock_fmt = "HH:mm" if lang != 1033 else "h:mm tt"
    return sprites, values, glyphs, clock_fmt, lang


# ---------------------------------------------------------------- booting and shutting down

# the boot screen's 16 colours: the kernel's bitmaps carry none (bootvid sets them), fitted
# index by index on a native XP boot screen
BOOT_PALETTE = [(0, 0, 0), (0, 0, 0), (65, 65, 65), (40, 56, 199), (77, 93, 0), (170, 48, 4), (117, 117, 117),
                (130, 138, 0), (89, 121, 239), (235, 101, 28), (134, 158, 243), (134, 211, 0), (231, 178, 24),
                (178, 178, 178), (239, 239, 239), (255, 255, 255)]
USER_CHARS = "".join(chr(c) for c in range(32, 127)) + "ąćęłńóśźżĄĆĘŁŃÓŚŹŻ"
TEXT_PAD = 8


def gdi_line(path, px):
    """GDI's line height for a font at px pixels: its Windows ascent + descent, each rounded"""
    d = open(path, "rb").read()
    tables = {}
    for i in range(struct.unpack_from(">H", d, 4)[0]):
        tag, _, off, _ = struct.unpack_from(">4sIII", d, 12 + 16 * i)
        tables[tag] = off
    upm = struct.unpack_from(">H", d, tables[b"head"] + 18)[0]
    asc, desc = struct.unpack_from(">HH", d, tables[b"OS/2"] + 74)
    return int(asc * px / upm + 0.5) + int(desc * px / upm + 0.5)


def wrap(text, ft, key, px, width):
    """XP's word wrap: lines as long as fit, explicit line breaks kept"""
    out = []
    for para in text.replace("\r\n", "\n").split("\n"):
        line = ""
        for word in para.split(" "):
            t = (line + " " + word) if line else word
            if line and ft.width(t, key, px) > width:
                out.append(line)
                line = word
            else:
                line = t
        out.append(line)
    return out


def boot_pieces(files, ft, sprites, values, glyphs):
    """the boot screen (ntoskrnl.exe), the Welcome screen (logonui.exe) and the texts of
    logging on and off (logonui.exe, winlogon.exe). The places are fitted on native XP
    screenshots at 800 x 600 (the viewer has them)."""
    kern, lui, wl = PE(files["ntoskrnl"]), PE(files["logonui"]), PE(files["winlogon"])
    ls, ws = lui.strings(), wl.strings()
    pal = b"".join(bytes((b, g, r, 0)) for r, g, b in BOOT_PALETTE)

    def kbmp(n):
        d = bytearray(kern.get(2, n))
        d[40:40 + 64] = pal
        return dib(bytes(d))

    sprites["boot"] = kbmp(1)      # 640 x 480: the logo, the empty progress box, copyright
    sprites["boot_bar"] = kbmp(8)  # the three blue blocks running through the box
    for name, n in (("logon_glow", 100), ("logon_logo", 123), ("logon_top", 125), ("logon_bottom", 126),
                    ("logon_divider", 124), ("logon_frame", 113), ("logon_frame_sel", 119), ("logon_power", 107)):
        sprites[name] = lui.bitmap(n)
    sprites["logon_tile"] = nine(lui.bitmap(112), 351, 72, (9, 4, 0, 0))  # the selected account: width, margins fitted
    for k in PICTURES:
        if "pic_" + k in files:
            img = np.asarray(Image.open(files["pic_" + k]).convert("RGBA"))
            if img.shape[:2] == (48, 48):
                sprites["pic_" + k] = img

    def text(name, lines, key, px, rgb, right=False, shadow=None):
        """lines of text, left or right aligned; pen = where the first line's pen (or right
        edge) is in the picture, its width, the line height"""
        lh = gdi_line(files[key], px)
        wd = [ft.width(t, key, px) for t in lines]
        bw = max(wd)
        sx, sy = shadow[1] if shadow else (0, 0)
        cv = Canvas(bw + 2 * TEXT_PAD + sx, lh * len(lines) + 2 * TEXT_PAD + sy)
        for i, t in enumerate(lines):
            x = TEXT_PAD + (bw - wd[i] if right else 0)
            if shadow:
                ft.draw(cv, t, x + sx, TEXT_PAD + i * lh + sy, shadow[0], key, px)
            ft.draw(cv, t, x, TEXT_PAD + i * lh, rgb, key, px)
        sprites[name] = cv.rgba8()
        values["pen_" + name] = [TEXT_PAD + (bw if right else 0), TEXT_PAD, bw, lh]

    white, pale = (255, 255, 255), (239, 247, 255)
    # 14 pt Arial in the left panel, wrapped to its 384 less 40 on the right
    text("t_help", wrap(ls[22], ft, "arial", 19, 344), "arial", 19, pale, right=True)
    text("t_power", [ls[11]], "tahoma", 19, white)
    text("t_instruct", wrap(ls[25], ft, "tahoma", 12, 325), "tahoma", 12, white)
    text("t_loading", [ws[1682]], "tahomabd", 11, pale)  # the account's status: 8 pt bold
    text("t_hello", [ls[7]], "arialbi", 48, pale, right=True, shadow=((49, 81, 181), (2, 3)))  # 36 pt
    for name, n in (("t_logoff", 1691), ("t_saving", 1687), ("t_shutdown", 1684)):
        text(name, [ws[n]], "arial", 19, pale, right=True)
    # the user's name (any, so letter by letter): Tahoma 14 pt, one pixel of room each side
    P = Fonts.PAD
    for ch in USER_CHARS:
        m = ft.mask(ch, "tahoma", 19)
        a = ft.width(ch, "tahoma", 19)
        glyphs.append(("user", ch, m[P:P + gdi_line(files["tahoma"], 19), P - 1:P + a + 1], pale))


def pack(sprites, glyphs, width=2048):
    items = [(n, a) for n, a in sprites.items()]
    for key, ch, m, rgb in glyphs:
        a = np.zeros(m.shape + (4,), np.uint8)
        a[..., :3] = rgb
        a[..., 3] = np.clip(m * 255 + 0.5, 0, 255)
        items.append(((key, ch), a))
    order = sorted(range(len(items)), key=lambda i: -items[i][1].shape[0])
    x = y = rowh = 0
    pos = {}
    for i in order:
        h, w = items[i][1].shape[:2]
        if x + w > width:
            x, y, rowh = 0, y + rowh + 1, 0
        pos[i] = (x, y)
        x += w + 1
        rowh = max(rowh, h)
    atlas = np.zeros((y + rowh, width, 4), np.uint8)
    rects = {}
    for i, (name, a) in enumerate(items):
        px, py = pos[i]
        h, w = a.shape[:2]
        atlas[py:py + h, px:px + w] = a
        rects[name] = (px, py, w, h)
    return atlas, rects


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 2:
        sys.exit(__doc__)
    source, out = args
    os.makedirs(out, exist_ok=True)
    tmp = os.path.join(out, ".xp_tmp")
    os.makedirs(tmp, exist_ok=True)
    try:
        files = gather(source, tmp)
        sprites, values, glyphs, clock_fmt, lang = build(files)
        atlas, rects = pack(sprites, glyphs)
        lines = ["xp 1", f"lang {lang}", f"clock_fmt {clock_fmt}"]
        rows = 0
        for _ in range(2):  # the text's rows move the pieces down, which can lengthen it
            text = list(lines)
            for name, (x, y, w, h) in rects.items():
                if isinstance(name, str):
                    text.append(f"sprite {name} {x} {y + rows} {w} {h}")
                else:
                    text.append(f"glyph {name[0]} {ord(name[1])} {x} {y + rows} {w} {h}")
            text += [name + " " + " ".join(str(int(x)) for x in v) for name, v in values.items()]
            data = ("\n".join(text) + "\n").encode() + b"\0"
            need = -(-len(data) // (3 * atlas.shape[1]))
            if need == rows:
                break
            rows = need
        head = np.zeros((rows, atlas.shape[1], 4), np.uint8)
        flat = np.frombuffer(data.ljust(rows * atlas.shape[1] * 3, b"\0"), np.uint8).reshape(rows, -1, 3)
        head[..., :3], head[..., 3] = flat, 255  # opaque, so the bytes come back exactly
        atlas = np.concatenate([head, atlas])
        Image.fromarray(atlas).save(os.path.join(out, "xp.png"))
        if "--bliss" in sys.argv and "bliss" in files:
            shutil.copy(files["bliss"], os.path.join(out, "bliss.jpg"))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"wrote {out}/xp.png ({atlas.shape[1]} x {atlas.shape[0]})"
          + (f", {out}/bliss.jpg" if "--bliss" in sys.argv and "bliss" in files else ""))


if __name__ == "__main__":
    main()
