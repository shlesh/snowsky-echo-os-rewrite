#!/usr/bin/env python3
"""make_font.py -- your own letters for the SNOWSKY ECHO, from a TTF or OTF font. Made on the PC.

    python3 tools/make_font.py NAME REGULAR.ttf [BOLD.ttf] [--weights 400,600] [--picture OUT.png]

Writes NAME.fnt. Copy it to GILB/FONTS/ (on the card, then Settings > Display > Look for new themes, or straight to
the internal storage) and choose it under Settings > Display > Font. NAME: up to 15 letters, digits, spaces or dashes.

Without BOLD.ttf the headings use the regular letters, thickened; a variable font (one file for all weights) takes both
from --weights. Needs Pillow (pip install pillow).

The letters are drawn at the player's four sizes, as high as its own, so every screen keeps its places. What the font
does not have, and Hindi, stays as in the standard font. Digits all get the same width, so times do not jump.
Give a font to others only if its licence allows it.
"""
import argparse, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
BASE = os.path.join(HERE, "..", "firmware", "drivers", "fonts", "rechord_fonts.bin")
MAX = 96256                                  # the player's room for it (drivers/text_load.c)
BOLD = {"B13": 0, "M13": 1, "T17": 1, "D28": 1}


def read(b):
    """The fonts of an RCFONT2 file (firmware/drivers/text.c): [name, head, codes, glyphs, shaping tables]."""
    if b[:8] != b"RCFONT2\0" or struct.unpack_from("<I", b, 8)[0] != len(b):
        raise SystemExit("not a font file of the player")
    fonts = []
    for i in range(struct.unpack_from("<I", b, 12)[0]):
        o = struct.unpack_from("<I", b, 16 + 4 * i)[0]
        n, _ = struct.unpack_from("<HH", b, o + 12)
        oc, orr, ob, os_, om, bl = struct.unpack_from("<6I", b, o + 16)
        codes = struct.unpack_from("<%dH" % n, b, oc)
        glyphs = {}
        for k, c in enumerate(codes):
            at, w, h, left, top, adv, stem = struct.unpack_from("<HBBbbBB", b, orr + 8 * k)
            glyphs[c] = (w, h, left, top, adv, stem, b[ob + at:ob + at + h * ((w + 3) // 4)])
        fonts.append({"name": b[o:o + 4].rstrip(b"\0").decode(), "head": b[o:o + 16], "glyphs": glyphs, "shape": os_, "marks": om})
    return fonts


def tables(b, fonts):
    """The shaping tables' bytes, by their offsets: from one part of the file to the next."""
    ends = sorted({x for f in fonts for x in (f["shape"], f["marks"]) if x}
                  | {struct.unpack_from("<I", b, 16 + 4 * i)[0] for i in range(len(fonts))}
                  | {v for i in range(len(fonts)) for v in struct.unpack_from("<3I", b, struct.unpack_from("<I", b, 16 + 4 * i)[0] + 16)}
                  | {len(b)})
    return {x: b[x:next(e for e in ends if e > x)] for f in fonts for x in (f["shape"], f["marks"]) if x}


def write(fonts, tabs):
    out = bytearray(b"RCFONT2\0" + struct.pack("<II", 0, len(fonts)) + bytes(4 * len(fonts)))
    heads = len(out)
    out += bytes(40 * len(fonts))
    where, same = {}, {}

    def put(x):
        x = bytes(x)
        if x not in same:
            same[x] = add(x)
        return same[x]

    def add(x):
        while len(out) % 4:
            out.append(0)
        out.extend(x)
        return len(out) - len(x)

    for i, f in enumerate(fonts):
        codes, recs, bits = sorted(f["glyphs"]), b"", bytearray()
        for px in sorted({g[6] for g in f["glyphs"].values()}, key=lambda x: (-len(x), x)):
            if bits.find(px) < 0:            # (small ones are often inside a larger one)
                bits += px
        for c in codes:
            w, h, left, top, adv, stem, px = f["glyphs"][c]
            recs += struct.pack("<HBBbbBB", bits.find(px), w, h, left, top, adv, stem)
        for x in (f["shape"], f["marks"]):
            if x and x not in where:
                where[x] = put(tabs[x])
        at = [put(struct.pack("<%dH" % len(codes), *codes)), put(recs), put(bits),
              where.get(f["shape"], 0), where.get(f["marks"], 0), len(bits)]
        head = bytearray(f["head"])
        struct.pack_into("<HH", head, 12, len(codes), codes.index(f["box"]))
        struct.pack_into("<I", out, 16 + 4 * i, heads + 40 * i)
        out[heads + 40 * i:heads + 40 * i + 40] = head + struct.pack("<6I", *at)
    out += bytes(-len(out) % 4)
    struct.pack_into("<I", out, 8, len(out))
    return bytes(out)


class Face:
    def __init__(self, path, weight, thick):
        from PIL import ImageFont
        self.path, self.weight, self.thick, self.lib = path, weight, thick, ImageFont
        try:
            from fontTools.ttLib import TTFont
            self.has = set(TTFont(path, lazy=True).getBestCmap())
        except ImportError:
            self.has = None

    def at(self, px):
        f = self.lib.truetype(self.path, px, layout_engine=self.lib.Layout.BASIC)
        if self.weight:
            axes = f.get_variation_axes()
            names = [a.get("name", b"") for a in axes]
            f.set_variation_by_axes([self.weight if n in (b"Weight", "Weight") else a["default"] for n, a in zip(names, axes)])
        return f

    def size(self, height):
        """The size at which H is this many pixels high: the middle one of those that round to it."""
        good, near = [], (99, 0)
        for q in range(4 * height, 9 * height):
            h = -self.at(q / 4).getbbox("H", anchor="ls")[1]
            good += [q / 4] if h == height else []
            near = min(near, (abs(h - height), q / 4))
        return good[len(good) // 2] if good else near[1]

    def covers(self, f, ch):
        if self.has is not None:
            return ord(ch) in self.has
        return ch == " " or bytes(f.getmask(ch)) != bytes(f.getmask("\uFFFE"))


def draw(face, f, ch, up, down):
    """One glyph: (w, h, left, top, advance, 0, its rows: two bits a pixel)."""
    from PIL import Image, ImageDraw
    W, X = 64, 16
    im = Image.new("L", (W, up + down), 0)
    d = ImageDraw.Draw(im)
    d.text((X, up), ch, font=f, fill=255, anchor="ls")
    if face.thick:
        e = Image.new("L", im.size, 0)
        ImageDraw.Draw(e).text((X + 1, up), ch, font=f, fill=150, anchor="ls")
        px = [min(255, a + b) for a, b in zip(im.tobytes(), e.tobytes())]
    else:
        px = im.tobytes()
    px = [(v * 3 + 110) // 255 for v in px]
    adv = max(1, round(f.getlength(ch)) + face.thick)
    ys = [y for y in range(up + down) if any(px[y * W:y * W + W])]
    xs = [x for x in range(W) if any(px[x::W])]
    if not ys:
        return 0, 0, 0, 0, adv, 0, b""
    x0, x1, y0, y1 = xs[0], xs[-1] + 1, ys[0], ys[-1] + 1
    rows = bytearray()
    for y in range(y0, y1):
        r = px[y * W + x0:y * W + x1]
        r += [0] * (-len(r) % 4)
        rows += bytes(r[i] << 6 | r[i + 1] << 4 | r[i + 2] << 2 | r[i + 3] for i in range(0, len(r), 4))
    return x1 - x0, y1 - y0, x0 - X, y0 - up, adv, 0, bytes(rows)


def digits(g):
    """All ten as wide as most of them are, each in the middle of its place."""
    ds = [c for c in range(0x30, 0x3A) if c in g]
    advs = [g[c][4] for c in ds]
    adv = max(max(advs, key=lambda a: (advs.count(a), a)), max(g[c][0] for c in ds))
    for c in ds:
        w, h, left, top, a, stem, px = g[c]
        g[c] = (w, h, left + (adv - a) // 2, top, adv, stem, px)


def make(base, regular, bold, less=0):
    """less: the big title's letters this many pixels lower, for a font that would not fit."""
    fonts = read(base)
    tabs = tables(base, fonts)
    for f in fonts:
        n = struct.unpack_from("<H", f["head"], 14)[0]
        f["box"] = sorted(f["glyphs"])[n]
        if f["name"] not in BOLD:
            continue
        face = bold if BOLD[f["name"]] else regular
        g, up, down = f["glyphs"], f["head"][8], f["head"][9]
        t = face.at(face.size(g[ord("H")][1] - (less if f["name"] == "T17" else 0)))
        for c in list(g):
            if c != f["box"] and (c < 0x900 or 0x2000 <= c < 0x2190 or c == 0x2212) and face.covers(t, chr(c)):
                g[c] = draw(face, t, chr(c), up, down)
        digits(g)
    return write(fonts, tabs)


def text(fonts, name, s, im, x, y, colour):
    """Draws with the finished font, as the player does."""
    f = next(f for f in fonts if f["name"] == name)
    for ch in s:
        w, h, left, top, adv, _, px = f["glyphs"].get(ord(ch), f["glyphs"][0xFFFD] if 0xFFFD in f["glyphs"] else f["glyphs"][0x20])
        for r in range(h):
            for c in range(w):
                v = px[r * ((w + 3) // 4) + c // 4] >> (6 - 2 * (c % 4)) & 3
                if v and 0 <= x + left + c < im.width and 0 <= y + top + r < im.height:
                    old = im.getpixel((x + left + c, y + top + r))
                    im.putpixel((x + left + c, y + top + r), tuple((o * (3 - v) + n * v) // 3 for o, n in zip(old, colour)))
        x += adv
    return x


def picture(blob, name, path):
    from PIL import Image
    im, fonts = Image.new("RGB", (480, 100), (8, 10, 18)), read(blob)
    text(fonts, "M13", name, im, 8, 18, (150, 150, 170))
    text(fonts, "T17", "Paper Lanterns & Glass Harbour", im, 8, 42, (0, 240, 255))
    text(fonts, "D28", "-12 dB", im, 380, 42, (255, 60, 140))
    text(fonts, "B13", "The quick brown fox jumps over 0123456789 (Remastered)", im, 8, 64, (235, 235, 245))
    text(fonts, "B13", "\u00c9lan na\u00efve \u00c5ngstr\u00f6m \u0160koda \u0141\u00f3d\u017a \u201cquoted\u201d \u2013 it\u2019s 3:45 [24/96] \u2026", im, 8, 86, (235, 235, 245))
    im.resize((1440, 300), 0).save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name")
    ap.add_argument("regular")
    ap.add_argument("bold", nargs="?")
    ap.add_argument("--weights", help="of a variable font: regular,bold, as 400,600")
    ap.add_argument("--picture", help="also draw some words with it, as a PNG")
    ap.add_argument("--out", help="the file to write (NAME.fnt)")
    ap.add_argument("--base", default=BASE, help=argparse.SUPPRESS)
    a = ap.parse_args()
    if not 1 <= len(a.name) <= 15 or not all(c.isascii() and (c.isalnum() or c in " -") for c in a.name) or a.name.strip() != a.name:
        raise SystemExit("the name: up to 15 letters, digits, spaces or dashes")
    w = [int(x) for x in a.weights.split(",")] if a.weights else [0, 0]
    with open(a.base, "rb") as f:
        base = f.read()
    faces = Face(a.regular, w[0], 0), Face(a.bold or a.regular, w[-1], int(not a.bold and not a.weights))
    blob = make(base, *faces)
    if len(blob) > MAX:
        blob = make(base, *faces, less=1)
    if len(blob) > MAX:
        raise SystemExit("too big: %d bytes, the player has room for %d. A narrower or lighter font may fit" % (len(blob), MAX))
    out = a.out or a.name + ".fnt"
    with open(out, "wb") as f:
        f.write(blob)
    if a.picture:
        picture(blob, a.name, a.picture)
    print("%s: %d bytes" % (out, len(blob)))


if __name__ == "__main__":
    main()
