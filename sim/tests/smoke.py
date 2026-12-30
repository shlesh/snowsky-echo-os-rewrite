#!/usr/bin/env python3
"""Starts a packaged simulator without a window, plays two demo songs, uses a button, and reads the log
the firmware wrote into the disk image. Works on Windows and Linux; ffmpeg must be found by the simulator.

    python3 sim/tests/smoke.py echo-sim.exe demo.img [VERSION]
"""
import os, re, shutil, struct, subprocess, sys, tempfile

exe, img = os.path.abspath(sys.argv[1]), sys.argv[2]
version = sys.argv[3] if len(sys.argv) > 3 else None
KEYS = """wait 2500
press BACK
wait 300
press PLAY
wait 500
press PLAY
wait 600
press PLAY
wait 600
press PLAY
wait 3000
shot playing.bmp
press PLAY
press PLAY
wait 2500
hold MENU 700
wait 800
press POWER
wait 6500
quit
"""
WANT = [r"ui: open player", r"audio: 0\d ", r"ui: button: Next track", r"audio: 0\d ", r"ui: button: Favourite", r"power: screen off"]



def read_file(d, name):
    """A file in the root of the image's FAT32 volume (mkimage.sh: one partition), by its 8.3 name."""
    vol = struct.unpack_from("<I", d, 0x1C6)[0] * 512
    spc, rsvd, nfat, fatsz, root = d[vol + 13], *struct.unpack_from("<H", d, vol + 14), d[vol + 16], \
        *struct.unpack_from("<I", d, vol + 36), *struct.unpack_from("<I", d, vol + 44)

    def chain(c):
        out = b""
        while 2 <= c < 0x0FFFFFF8:
            at = vol + (rsvd + nfat * fatsz + (c - 2) * spc) * 512
            out += d[at:at + spc * 512]
            c = struct.unpack_from("<I", d, vol + rsvd * 512 + c * 4)[0] & 0x0FFFFFFF
        return out

    entries = chain(root)
    for i in range(0, len(entries), 32):
        e = entries[i:i + 32]
        if e[:11] == name and e[11] != 0x0F:
            hi, lo, size = struct.unpack_from("<H", e, 20)[0], struct.unpack_from("<H", e, 26)[0], struct.unpack_from("<I", e, 28)[0]
            return chain(hi << 16 | lo)[:size]
    return b""


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    copy = os.path.join(d, "i.img")
    shutil.copy(img, copy)
    with open(os.path.join(d, "keys"), "w") as f:
        f.write(KEYS)
    r = subprocess.run([exe, "--headless", "--script", "keys", "i.img"], cwd=d, timeout=90, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, env=dict(os.environ, SDL_AUDIODRIVER="dummy"))
    data = open(copy, "rb").read()
    shot = os.path.exists(os.path.join(d, "playing.bmp"))
    log = read_file(data, b"ECHOLOG TXT").decode("utf-8", "replace")
print(r.stdout.decode("utf-8", "replace")[-1500:])
print(log[-5000:])
bad = [] if r.returncode == 0 else ["it ended with %d" % r.returncode]
bad += [] if shot else ["no screenshot"]
pos = 0
for w in WANT:
    m = re.compile(w).search(log, pos)
    if not m:
        bad.append("missing in the log (in this order): " + w)
        break
    pos = m.end()
if version and version.encode() not in open(exe, "rb").read():
    bad.append("the version %s is not in the program" % version)
print("smoke: " + ("ok" if not bad else "FAILED: " + "; ".join(bad)))
sys.exit(bool(bad))
