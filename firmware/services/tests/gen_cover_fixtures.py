#!/usr/bin/env python3
"""Pictures and songs with pictures for test_cover.c, written to the directory given.

ffmpeg draws the pictures, writes them as JPEG and reads them back: what it reads is what the player's
decoder has to show (NAME.rgb, with "width height" in front). covers/*.jpg are kept in the repository:
progressive ones, which ffmpeg cannot write. The songs are built here byte by byte, so the test knows
which picture each one must give (the part of its name before the first "-").
"""
import glob
import os
import struct
import subprocess
import sys

OUT = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))
os.makedirs(OUT, exist_ok=True)


def run(*cmd):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if r.returncode:
        sys.exit("%s failed:\n%s" % (cmd[0], r.stderr.decode(errors="replace")[-2000:]))
    return r.stdout


def write(name, data):
    with open(os.path.join(OUT, name), "wb") as f:
        f.write(data)


PICTURES = {  # name: size, pixel format, quality (2 best .. 31)
    "big": ("1000x1000", "yuvj420p", 3), "mid": ("640x480", "yuvj422p", 4), "full": ("500x500", "yuvj444p", 2),
    "small": ("150x150", "yuvj420p", 3), "tiny": ("24x40", "yuvj444p", 2), "grey": ("600x600", "gray", 3),
    "wide": ("2200x260", "yuvj420p", 4), "huge": ("3000x3000", "yuvj420p", 9),
}
size = {}
for n, (wh, pix, q) in PICTURES.items():
    run("ffmpeg", "-y", "-f", "lavfi", "-i", "testsrc2=s=%s:d=1:r=1,gblur=sigma=2" % wh, "-frames:v", "1", "-pix_fmt", pix,
        "-q:v", str(q), "-huffman", "optimal" if n == "mid" else "default", os.path.join(OUT, n + ".jpg"))
    size[n] = wh.split("x")
for f in glob.glob(os.path.join(HERE, "covers", "*.jpg")):
    write(os.path.basename(f), open(f, "rb").read())
for f in glob.glob(os.path.join(OUT, "*.jpg")):
    n = os.path.basename(f)[:-4]
    if n not in size:
        size[n] = run("ffprobe", "-v", "error", "-show_entries", "stream=width,height", "-of", "csv=p=0:s=x",
                      f).decode().strip().split("x")
    raw = run("ffmpeg", "-v", "error", "-i", f, "-f", "rawvideo", "-pix_fmt", "rgb24", "-sws_flags",
              "accurate_rnd+full_chroma_int+neighbor", "-")
    write(n + ".rgb", ("%s %s\n" % tuple(size[n])).encode() + raw)

JPG = {n: open(os.path.join(OUT, n + ".jpg"), "rb").read() for n in size}
PNG = b"\x89PNG\r\n\x1a\n" + bytes(3000)
AUDIO = b"\xff\xfb\x90\x00" + bytes(413)


def ss(n):
    return bytes([(n >> 21) & 127, (n >> 14) & 127, (n >> 7) & 127, n & 127])


def unsync(b):
    out = bytearray()
    for i, x in enumerate(b):
        out.append(x)
        if x == 0xFF and (i + 1 == len(b) or b[i + 1] == 0 or b[i + 1] >= 0xE0):
            out.append(0)
    return bytes(out)


def id3(ver, pic, mime=b"image/jpeg", un=False, pad=0, kind=3):
    title = b"\1\xff\xfe" + "A song".encode("utf-16-le")
    if ver == 2:
        fr = b"TT2" + len(title).to_bytes(3, "big") + title
        body = b"\0JPG" + bytes([kind]) + b"front\0" + pic
        fr += b"PIC" + len(body).to_bytes(3, "big") + body
    else:
        body = b"\0" + mime + b"\0" + bytes([kind]) + b"\0" + pic
        if ver == 4 and un:
            title, body = unsync(title), unsync(body)
        n = ss if ver == 4 else lambda k: struct.pack(">I", k)
        fr = b"TIT2" + n(len(title)) + b"\0\0" + title + b"APIC" + n(len(body)) + b"\0\0" + body
    if ver != 4 and un:
        fr = unsync(fr)
    fr += bytes(pad)
    return b"ID3" + bytes([ver, 0, 0x80 if un else 0]) + ss(len(fr)) + fr


def flac_pic(kind, pic, mime=b"image/jpeg"):
    return (struct.pack(">II", kind, len(mime)) + mime + struct.pack(">I", 4) + b"desc" + struct.pack(">IIII", 500, 500, 24, 0) +
            struct.pack(">I", len(pic)) + pic)


def flac(*blocks):
    b = [(0, bytes(34))] + list(blocks)
    return b"fLaC" + b"".join(bytes([t | (128 if i == len(b) - 1 else 0)]) + len(d).to_bytes(3, "big") + d
                              for i, (t, d) in enumerate(b)) + b"\xff\xf8" + bytes(5000)


def atom(name, *kids):
    d = b"".join(kids)
    return struct.pack(">I", len(d) + 8) + name + d


def mp4(pic, last):
    data = atom(b"data", struct.pack(">II", 13, 0), pic)
    moov = atom(b"moov", atom(b"mvhd", bytes(100)), atom(b"udta", atom(
        b"meta", bytes(4), atom(b"hdlr", bytes(25)), atom(b"ilst", atom(b"\xa9nam", atom(b"data", bytes(8), b"A song")),
                                                          atom(b"covr", data)))))
    mdat = atom(b"mdat", bytes(9000))
    return atom(b"ftyp", b"M4A \0\0\0\0") + (mdat + moov if last else moov + mdat)


def ape(pic):
    v = b"cover.jpg\0" + pic
    item = struct.pack("<II", len(v), 2) + b"Cover Art (Front)\0" + v
    foot = b"APETAGEX" + struct.pack("<IIII", 2000, len(item) + 32, 1, 0) + bytes(8)
    return item + foot


def riff(tag):
    return b"RIFF" + struct.pack("<I", 0) + b"WAVEfmt " + struct.pack("<I", 16) + bytes(16) + b"data" + struct.pack(
        "<I", 4001) + bytes(4002) + b"id3 " + struct.pack("<I", len(tag)) + tag


def aiff(tag):
    return b"FORM" + struct.pack(">I", 0) + b"AIFFCOMM" + struct.pack(">I", 18) + bytes(18) + b"ID3 " + struct.pack(
        ">I", len(tag)) + tag


write("big-a.mp3", id3(3, JPG["big"], pad=2000) + AUDIO * 20)
write("mid-b.mp3", id3(2, JPG["mid"]) + AUDIO * 20)
write("full-c.mp3", id3(4, JPG["full"], un=True) + AUDIO * 20)
write("small-d.mp3", id3(3, JPG["small"], un=True) + AUDIO * 20)
write("small-e.mp3", AUDIO * 20 + ape(JPG["small"]) + b"TAG" + bytes(125))
write("mid-f.ape", b"MAC " + bytes(9000) + ape(JPG["mid"]))
write("big-g.mp3", id3(3, PNG, b"image/png") + AUDIO * 20 + ape(JPG["big"]))
write("big-h.flac", flac((4, bytes(700)), (6, flac_pic(3, JPG["big"])), (1, bytes(8000))))
write("mid-i.flac", flac((6, flac_pic(4, JPG["tiny"])), (6, flac_pic(3, JPG["mid"]))))
write("steps_420-j.flac", id3(3, PNG, b"image/png") + flac((3, bytes(180)), (6, flac_pic(0, JPG["steps_420"]))))
write("full-k.m4a", mp4(JPG["full"], True))
write("grey-l.m4a", mp4(JPG["grey"], False))
write("small-m.wav", riff(id3(3, JPG["small"])))
write("steps_444-n.aiff", aiff(id3(4, JPG["steps_444"])))
write("mid-o.dsf", b"DSD " + struct.pack("<QQQ", 28, 0, 28 + 5000) + bytes(5000) + id3(3, JPG["mid"]))
wm = b"WM/Picture" + JPG["small"]
write("small-p.wma", bytes([0x30, 0x26, 0xB2, 0x75]) + bytes(12) + struct.pack("<Q", 30 + len(wm)) + bytes(6) + wm + bytes(4000))
write("none-q.mp3", AUDIO * 40)
write("none-r.flac", flac((4, bytes(300))))
write("none-s.flac", flac((6, flac_pic(3, PNG, b"image/png"))))
write("none-t.m4a", atom(b"ftyp", b"M4A \0\0\0\0") + atom(b"mdat", bytes(3000)))
write("none-u.flac", b"fLaC")
write("none-v.mp3", b"")
