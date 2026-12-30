#!/usr/bin/env python3
"""Checks a theme or layout file and makes a picture of the player with it (docs/MAKE_A_LOOK.md).

    python tools/look.py "FILE.txt" [more files] [--out FOLDER]

Writes FILE.png (here, or into FOLDER): the clock, Home, the songs, Now Playing, the volume, lyrics, up next, the
spectrum and the options. It uses the simulator of a release (this file is in its folder
tools) or a built one. Python 3 and nothing else; ffmpeg for the sound.
"""
import argparse
import glob
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(HERE)
sys.path.insert(0, HERE)
KEYS = """wait 3200
shot 01.bmp
press PLAY
wait 500
shot 02.bmp
press PLAY
wait 500
press PLAY
wait 500
press PLAY
wait 700
shot 03.bmp
press PLAY
wait 3000
shot 04.bmp
press UP
wait 200
shot 05.bmp
wait 1800
hold PLAY 700
wait 1300
shot 06.bmp
hold PLAY 700
wait 700
shot 07.bmp
hold PLAY 700
wait 1200
shot 08.bmp
hold PLAY 700
wait 500
press MENU
wait 600
shot 09.bmp
quit
"""


def find(names):
    for n in names:
        for p in glob.glob(os.path.join(TOP, n)):
            return p
    sys.exit("not found: %s\nTake a release's folder as it is, or build the simulator (sim/README.md)." % " or ".join(names))


def bmp(path):
    """Its size and its rows, top first, as RGB."""
    with open(path, "rb") as f:
        d = f.read()
    at, w, h, bits = *struct.unpack_from("<I", d, 10), *struct.unpack_from("<ii", d, 18), struct.unpack_from("<H", d, 28)[0]
    n, step, rows = bits // 8, (w * bits // 8 + 3) & ~3, []
    for y in range(abs(h)):
        r = d[at + y * step:at + y * step + w * n]
        px = bytearray(w * 3)
        px[0::3], px[1::3], px[2::3] = r[2::n], r[1::n], r[0::n]
        rows.append(bytes(px))
    return w, abs(h), rows if h < 0 else rows[::-1]


def png(path, w, rows):
    def part(kind, b):
        return struct.pack(">I", len(b)) + kind + b + struct.pack(">I", zlib.crc32(kind + b))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", w, len(rows), 8, 2, 0, 0, 0)) +
                part(b"IDAT", zlib.compress(b"".join(b"\0" + r for r in rows), 6)) + part(b"IEND", b""))


def sheet(shots, out, across=3, gap=6):
    w, h, _ = shots[0]
    grey, rows = b"\x50\x50\x50", []
    for i in range(0, len(shots), across):
        line = shots[i:i + across]
        for y in range(h):
            r = (grey * gap).join(s[2][y] for s in line)
            rows.append(r + grey * ((w + gap) * across - gap - len(r) // 3))
        rows += [grey * ((w + gap) * across - gap)] * gap
    png(out, (w + gap) * across - gap, rows[:-gap])


def picture(sim, image, look, out):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        shutil.copy(image, os.path.join(d, "i.img"))
        with open(os.path.join(d, "keys"), "w") as f:
            f.write(KEYS)
        r = subprocess.run([sim, "--headless", "--look", os.path.abspath(look), "--script", "keys", "i.img"], cwd=d, timeout=90,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=dict(os.environ, SDL_AUDIODRIVER="dummy"))
        shots = [bmp(p) for p in sorted(glob.glob(os.path.join(d, "*.bmp")))]
        if r.returncode or len(shots) != KEYS.count("shot"):
            sys.exit("the simulator stopped:\n" + r.stdout.decode("utf-8", "replace")[-1500:])
    sheet(shots, out)


def main():
    import theme_check
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--out", default=".")
    a = ap.parse_args()
    sim = find(["echo-sim.exe", "echo-sim", "build/sim/rechord_sim_echo.exe", "build/sim/rechord_sim_echo"])
    image, bad = find(["demo.img", "build/sim/demo.img", "build/sim/internal.img"]), 0
    os.makedirs(a.out, exist_ok=True)
    for p in a.files:
        for line, words in theme_check.check(p):
            bad = 1
            print("%s%s: %s" % (p, ":%d" % line if line else "", words))
        out = os.path.join(a.out, os.path.splitext(os.path.basename(p))[0] + ".png")
        picture(sim, image, p, out)
        print("%s: made" % out)
    sys.exit(bad)


if __name__ == "__main__":
    main()
