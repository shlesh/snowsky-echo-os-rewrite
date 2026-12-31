#!/usr/bin/env python3
"""Runs the finished ECHO firmware file on the player in software (tools/echo_full.py): it starts, plays music that is
compared with the files sample by sample, and what goes wrong on purpose ends in the USB rescue mode.

    python3 tools/echo_os_test.py [IMG] [--elf ELF] [--only NAME,...] [--pictures FOLDER]

Needs make cfw-img BOARD=echo first, unicorn (pip), ffmpeg, dosfstools, exfatprogs and mtools. Every run checks as well, all the
time: no pin is driven that is an input on the ECHO, nothing is driven before the way back to the rescue mode is set,
nothing is written to the storage below the music (but copy 1 of the firmware by an update), the watchdog is fed, no fault, the stack does not run over, and no
sound block is written to while it is played. It says nothing about speed: arithmetic takes no time here.
"""
import argparse, os, re, struct, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
KEYS = {"up": 0, "dn": 121, "play": 242, "menu": 365, "back": 488}      # as read from a real ECHO
PART, SONGS = 64, (("01 one.flac", 44100, "s16", 5), ("02 two.flac", 96000, "s32", 2), ("03 three.wav", 48000, "s16", 2))
BIG = 238 * 2**21                            # a card of 256 GB
FAST = ("04 four.flac", 192000, "s32", 2),   # needs the chip's fast clock


def check(ok, what):
    if not ok:
        raise AssertionError(what)


def run(*a):
    subprocess.run([str(x) for x in a], check=True, stdout=subprocess.DEVNULL)


def disk(path, sectors, start, folder, files):
    """A storage with one FAT32 partition at sector start (0: no partition table)."""
    with open(path, "wb") as f:
        f.truncate(sectors * 512)
        if start:
            f.seek(446)
            f.write(bytes.fromhex("000101000bfeffff") + struct.pack("<II", start, sectors - start))
            f.seek(510)
            f.write(b"\x55\xAA")
    run("mkfs.fat", "-F", "32", "-s", "8", "-h", start, "--offset", start, path, (sectors - start) // 2)
    at = "%s@@%d" % (path, start * 512)
    run("mmd", "-i", at, "::/" + folder)
    run("mcopy", "-i", at, *files, "::/%s/" % folder)


def exfat(path, sectors, folder, files):
    """A card as big ones come: exFAT, clusters of 128 KB, no partition table, with one folder of files."""
    with open(path, "wb") as f:
        f.truncate(sectors * 512)
    run("mkfs.exfat", "-c", "128K", path)

    def entries(name, attr, first, size):
        up, u = name.upper().encode("utf-16le"), name.encode("utf-16le")
        h = 0
        for c in up:
            h = ((h & 1) << 15 | h >> 1) + c & 0xFFFF
        parts = [u[i:i + 30].ljust(30, b"\0") for i in range(0, len(u), 30)]
        e = bytearray(struct.pack("<BBHH2xIII12x", 0x85, 1 + len(parts), 0, attr, 0x5A210000, 0x5A210000, 0x5A210000))
        e += struct.pack("<BBxBH2xQ4xIQ", 0xC0, 3, len(name), h, size, first, size)
        for q in parts:
            e += b"\xC1\0" + q
        h = 0
        for i, c in enumerate(e):
            if i not in (2, 3):
                h = ((h & 1) << 15 | h >> 1) + c & 0xFFFF
        e[2:4] = struct.pack("<H", h)
        return bytes(e)

    with open(path, "r+b") as f:
        b = f.read(512)
        heap, _, root = struct.unpack_from("<III", b, 88)
        clus, at = 512 << b[109], lambda c: heap * 512 + (c - 2) * (512 << b[109])
        f.seek(at(root))
        d = f.read(4096)
        here = next(i for i in range(0, 4096, 32) if not d[i])
        bitmap = next(struct.unpack_from("<I", d, i + 20)[0] for i in range(0, here, 32) if d[i] == 0x81)
        c, listing = root + 1, b""
        for n in files:
            with open(n, "rb") as g:
                data = g.read()
            f.seek(at(c + 1))                # (the folder itself comes first)
            f.write(data)
            listing += entries(os.path.basename(n), 0x20, c + 1, len(data))
            c += -(-len(data) // clus)
        f.seek(at(root + 1))
        f.write(listing)
        f.seek(at(root) + here)
        f.write(entries(folder, 0x10, root + 1, clus))
        f.seek(at(bitmap))
        f.write(((1 << c - 1) - 1).to_bytes(c // 8 + 1, "little"))
    run("fsck.exfat", "-n", path)


def looks(folder):
    folder = os.path.join(os.path.dirname(HERE), folder)
    return [os.path.join(folder, n) for n in sorted(os.listdir(folder)) if n.endswith(".txt")]


NOISE = bytes((i * i * 31 + i * 7 + (i >> 5)) & 255 for i in range(9000))
FONTS = ["Tech", "Round", "Clear", "Serif", "Code", "Slim"]
BAD = (("A noise.txt", NOISE), ("A empty.txt", b""), ("A huge.txt", b"text=#000000\n" * 6000),
       ("A same.txt", b"background=#000000\ntext=#000000\nsel_bg=#101010\nsel_text=#101010\n[np]\n[list]\n[header]\n"),
       ("A numbers.txt", b"text=#1\n[np]\n" + b"text -99999 99999999999 -1 field=title font=t17 wrap=2 seg=99x99x99\n" * 40 +
        b"cover 470 210 900\nbar 1 1 9999 9999 kind=spectrum\n[list]\nrow 99\nlabel 9 9 9 font=\n"))


# four squares: a cover's corners, clockwise from the top left
RED, GREEN, BLUE, WHITE = "0xE01020", "0x10C030", "0x2030E0", "0xF0F0F0"
ART = {"own": (RED, GREEN, WHITE, BLUE), "folder": (WHITE, BLUE, RED, GREEN)}


def art(d, songs):
    """Songs with a cover inside (01), with none (02, 03: the folder has one) and with one that is damaged (04)."""
    for name, c in ART.items():
        w = 700
        run("ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "color=%s:s=%dx%d,%s" % (c[0], w, w, ",".join(
            "drawbox=%d:%d:%d:%d:%s:fill" % (x * w // 2, y * w // 2, w // 2, w // 2, c[n])
            for n, x, y in ((1, 1, 0), (2, 1, 1), (3, 0, 1)))), "-frames:v", 1, "-q:v", 3, os.path.join(d, name + ".jpg"))
    with open(os.path.join(d, "own.jpg"), "rb") as f:
        b = bytearray(f.read())
    b[len(b) // 3:len(b) // 3 + 3000] = bytes((i * i * 7 + i * 3) & 255 for i in range(3000))
    with open(os.path.join(d, "bad.jpg"), "wb") as f:
        f.write(b)
    out = os.path.join(d, "art")
    os.mkdir(out)
    for n, (pic, album) in enumerate((("own", "First"), (None, "Second"), (None, None), ("bad", "Fourth"))):
        src = songs[min(n, 2) if n < 3 else 0]
        to = os.path.join(out, "%02d%s" % (n + 1, os.path.splitext(src)[1]))
        run("ffmpeg", "-loglevel", "error", "-y", "-i", src, *(("-i", os.path.join(d, pic + ".jpg"), "-map", "0:a", "-map", "1:v",
            "-disposition:v", "attached_pic") if pic else ()), "-c", "copy", *(("-metadata", "album=" + album) if album else ()), to)
    run("cp", os.path.join(d, "folder.jpg"), os.path.join(out, "Folder.jpg"))
    return [os.path.join(out, n) for n in sorted(os.listdir(out)) if not n.startswith("04")], [os.path.join(out, "04.flac")]


LONG = "Several words more than fit in one row of this screen, however small the letters are made"


def prepare(d):
    from echo_full import MUSIC, SECTORS
    songs = []
    for name, rate, fmt, secs in SONGS + FAST:
        songs.append(os.path.join(d, name))
        run("ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
            "anoisesrc=r=%d:d=%d:a=0.3:seed=7,aformat=channel_layouts=stereo,aecho=0.8:0.7:31:0.5" % (rate, secs),
            "-ac", 2, "-sample_fmt", fmt, "-metadata", "title=Song " + name[:2], songs[-1])
        run("ffmpeg", "-loglevel", "error", "-y", "-i", songs[-1], "-f", "s32le", os.path.join(d, name[:2] + ".raw"))
    disk(os.path.join(d, "fast.img"), SECTORS - MUSIC, PART, "Music", songs[3:])
    run("mmd", "-i", "%s@@%d" % (os.path.join(d, "fast.img"), PART * 512), "::/" + LONG)
    del songs[3:]
    disk(os.path.join(d, "music.img"), SECTORS - MUSIC, PART, "Music", songs)
    with_art, damaged = art(d, songs)
    disk(os.path.join(d, "art.img"), SECTORS - MUSIC, PART, "Music", with_art)
    at = "%s@@%d" % (os.path.join(d, "art.img"), PART * 512)
    run("mmd", "-i", at, "::/Odd")
    run("mcopy", "-i", at, *damaged, "::/Odd/")
    card = os.path.join(d, "card.img")
    disk(card, 16 * 2**21, 0, "Rock", songs[:1])
    run("cp", "--sparse=always", card, os.path.join(d, "looks.img"))
    exfat(os.path.join(d, "card_art.img"), BIG, "Rock", with_art)
    run("cp", "--sparse=always", os.path.join(d, "music.img"), os.path.join(d, "looks_in.img"))
    with open(os.path.join(d, "GILB.TXT"), "w") as f:
        f.write("theme=A numbers\nlayout=A numbers\n")
    run("mcopy", "-i", "%s@@%d" % (os.path.join(d, "looks_in.img"), PART * 512), os.path.join(d, "GILB.TXT"), "::/")
    run("cp", "--sparse=always", os.path.join(d, "music.img"), os.path.join(d, "set.img"))
    with open(os.path.join(d, "GILB.TXT"), "w") as f:
        # Home short, the spectrum first, 3 dB a press, at most -20 dB, no filter, high gain
        f.write("volume=-24\nshow=abbbbbdccaaeb\n")
    run("mcopy", "-i", "%s@@%d" % (os.path.join(d, "set.img"), PART * 512), os.path.join(d, "GILB.TXT"), "::/")
    run("cp", "--sparse=always", os.path.join(d, "music.img"), os.path.join(d, "bt.img"))
    with open(os.path.join(d, "GILB.TXT"), "w") as f:
        f.write("play=repeat_all\nvolume=-40\nshow=abbabb\n")      # (Home: Folders, Bluetooth, Settings)
    run("mcopy", "-i", "%s@@%d" % (os.path.join(d, "bt.img"), PART * 512), os.path.join(d, "GILB.TXT"), "::/")
    def put(at, b, name):
        with open(os.path.join(d, "bad"), "wb") as f:
            f.write(b)
        run("mcopy", "-i", at, os.path.join(d, "bad"), "::/GILB/" + name)

    run("cp", "--sparse=always", os.path.join(d, "music.img"), os.path.join(d, "fonts.img"))
    with open(os.path.join(os.path.dirname(HERE), "firmware/drivers/fonts/echo/Serif.fnt"), "rb") as f:
        serif = f.read()
    run("mmd", "-i", "%s@@%d" % (os.path.join(d, "fonts.img"), PART * 512), "::/GILB")
    for at in os.path.join(d, "looks.img"), "%s@@%d" % (os.path.join(d, "looks_in.img"), PART * 512), "%s@@%d" % (os.path.join(d, "fonts.img"), PART * 512):
        if "fonts.img" not in at:            # every look we give away, and files that are none
            run("mmd", "-i", at, "::/GILB", "::/GILB/THEMES", "::/GILB/LAYOUTS", "::/GILB/APPS")
            run("mcopy", "-i", at, *looks("themes"), "::/GILB/THEMES/")
            run("mcopy", "-i", at, *looks("themes/layouts"), "::/GILB/LAYOUTS/")
            for name, b in BAD:
                put(at, b, "THEMES/" + name)
                put(at, b, "LAYOUTS/" + name)
        run("mmd", "-i", at, "::/GILB/FONTS")
        for name, b in ("Mine", serif), ("Zero", b""), ("Half", serif[:40000]), ("Noise", serif[:3000] + NOISE + serif[12000:]):
            put(at, b, "FONTS/%s.fnt" % name)


class Test:
    def __init__(self, a):
        import echo_full
        self.a, self.f, self.d, self.lines, self.shots = a, echo_full, a.work, {}, 0
        with open(a.img, "rb") as f:
            self.image = f.read()
        self.new, self.music_img, self.near, self.locks, self.cable_in = {}, "music.img", None, True, False
        self.open, self.lost, self.card_img = range(0), {}, "card.img"

    def player(self, storage=True, card=False):
        f = self.f
        m = f.Medium(f.SECTORS, os.path.join(self.d, self.music_img), f.MUSIC, f.MUSIC) if storage else None
        if m:
            m.put(f.FW1, self.image)
            m.new.update(self.new)
            m.open, m.lost = self.open, self.lost
        self.p = p = f.Player(self.image, self.a.elf, m, self.card() if card else None)
        p.locks, p.cable = self.locks, self.cable_in
        if self.near is not None:
            p.bt = f.Bluetooth(p, self.near)
        self.lines = {}
        return p

    def card(self, name=None, sectors=16 * 2**21):
        return self.f.Medium(sectors, os.path.join(self.d, name or self.card_img))

    def wait(self, ms, until=lambda: False):
        end = self.p.us + ms * 1000
        try:
            self.p.run(lambda: self.p.us >= end or until())
        finally:
            for l in self.p.text().split("\n"):
                self.lines[l] = None

    def press(self, keys, gap=400):
        """Short presses with gap ms after each; -key: held for 0.3 s, +key: for 1.15 s."""
        for k in keys.split():
            ms, k = ({"+": 1150, "-": 300}[k[0]], k[1:]) if k[0] in "+-" else (90, k)
            if k == "power":
                self.p.inputs[2, 5] = 1
            else:
                self.p.adc[1] = KEYS[k]
            self.wait(ms)
            self.p.inputs[2, 5], self.p.adc[1] = 0, 1023
            self.wait(gap)
            self.shot(k)

    def shot(self, what):
        if self.a.pictures:
            os.makedirs(self.a.pictures, exist_ok=True)
            with open(os.path.join(self.a.pictures, "%s-%02d-%s.png" % (self.a.one, self.shots, what)), "wb") as f:
                f.write(self.p.picture())
            self.shots += 1

    def log(self):
        return "\n".join(self.lines)

    def said(self, *words):
        for w in words:
            check(w in self.log(), "the log does not say: " + w)

    def start(self, **k):
        """Power held until the first screen, then the library's first look at the storage."""
        self.player(**k)
        self.p.inputs[2, 5] = 1
        self.wait(1800)
        self.p.inputs[2, 5] = 0
        self.wait(2700)
        self.shot("start")
        self.said("ui: first frame", "ui: open home")

    def lit(self):
        return sum(1 for i in range(0, len(self.p.frame), 2) if self.p.frame[i] | self.p.frame[i + 1])

    def ends(self, how, ms, rescue=None):
        try:
            self.wait(ms)
        except how as e:
            check(rescue is None or e.rescue == rescue, "the reset does not lead to the rescue mode")
            return
        raise AssertionError("no %s within %d ms" % (how.__name__, ms))

    def same(self, n, got):
        with open(os.path.join(self.d, "%02d.raw" % (n + 1)), "rb") as f:
            want = f.read()
        rate, got = got[0], bytes(got[1])
        check(rate == (SONGS + FAST)[n][1], "song %d plays at %d Hz" % (n + 1, rate))
        k = min(len(got), len(want))
        for i in range(0, k, 4096):
            check(got[i:i + 4096] == want[i:i + 4096], "song %d differs at sample %d" % (n + 1, i // 8))
        return len(got) // 8, len(want) // 8

    def no_gap(self):
        gaps = [l for l in self.lines if "underrun" in l and not l.endswith(" 0 underruns")]
        check(not gaps, "the sound ran dry: %s" % gaps)

    def after(self):
        """The music storage as the player leaves it: its partition as a file, its file system without a fault."""
        path = os.path.join(self.d, self.a.one + ".part")
        with open(os.path.join(self.d, self.music_img), "rb") as f, open(path, "wb") as g:
            f.seek(PART * 512)
            n, zero = 0, bytes(1 << 20)
            while b := f.read(1 << 20):
                if b != zero:
                    g.seek(n)
                    g.write(b)
                n += len(b)
            g.truncate(n)
            for lba, b in self.p.emmc.m.new.items():
                if lba >= self.f.MUSIC + PART:
                    g.seek((lba - self.f.MUSIC - PART) * 512)
                    g.write(b)
        r = subprocess.run(["fsck.fat", "-n", path], capture_output=True, text=True)
        check(r.returncode == 0, "fsck.fat: " + r.stdout[-300:])
        return path

    # ---- the tests
    def music(self):
        """Three songs in a row, 44.1 kHz 16 bit, 96 kHz 24 bit and 48 kHz: every sample as in the file, no gap."""
        self.start()
        check(self.lit() > 2000, "the first screen is empty")
        self.press("dn play play play play")
        self.said("ui: open player")
        self.wait(1500)
        low = self.p.emmc.m.low
        self.wait(1500)                      # (the live spectrum and the times are drawn meanwhile)
        check(self.p.emmc.m.low == low, "%d sectors of code loaded while a song plays" % (self.p.emmc.m.low - low))
        self.wait(13000, lambda: len(self.p.sound) == 3 and self.p.block is None)
        check([r for r, _ in self.p.sound] == [s[1] for s in SONGS], "played: %s" % [r for r, _ in self.p.sound])
        for i in range(3):
            got, want = self.same(i, self.p.sound[i])
            check(got == want, "song %d: %d samples of %d" % (i + 1, got, want))
        self.no_gap()

    def volume(self):
        """The volume while a song plays: heard by both sound chips, no code loaded for the bar or the line of a held
        button, one look at the layout when the bar goes; a hold that skips a song leaves the volume as it was."""
        self.start()
        self.press("dn play play play play")
        self.wait(1500)
        chips = lambda: [self.p.i2c[self.f.I2C0].chips[c][r] for c in (0x60, 0x66) for r in (0x090001, 0x090002)]
        was, low, looks = chips(), self.p.emmc.m.low, self.log().count("ovl: ov_lay ")
        self.press("-up")
        check(chips() == [was[0] - 2] * 4, "one step up: %s after %s" % (chips(), was))
        self.press("-dn")
        check(chips() == was, "one step up and down: %s after %s" % (chips(), was))
        check(self.p.emmc.m.low == low, "%d sectors of code loaded for the volume" % (self.p.emmc.m.low - low))
        self.wait(2000)
        looks = self.log().count("ovl: ov_lay ") - looks
        check(looks <= 1, "the layout was loaded %d times" % looks)
        self.press("+dn")
        self.wait(500)
        self.said("ui: button: Next track")
        check(chips() == was and self.plays(), "after a hold: %s, before %s" % (chips(), was))
        self.no_gap()

    def fast_clock(self):
        """24 bit at 192 kHz: the chip's fast clock after its self-test, the record of it in the music storage's sector
        63, the slow clock for good after a start that ended in the middle of a switch, and that sector left alone
        when it is not free."""
        self.music_img, at, table = "fast.img", self.f.MUSIC + PART - 1, self.f.MUSIC

        def go(*said, all=True):
            self.start()
            self.press("dn play play play play")
            if all:
                self.wait(9000, lambda: self.p.sound and self.p.block is None)
                self.wait(1500)
                got, want = self.same(3, self.p.sound[0])
                check(got == want and ", 0 underruns" in self.log(), "%d samples of %d" % (got, want))
            self.said(*said)
            return struct.unpack("<5I", self.p.emmc.m.read(at)[:20])

        rec = go("FLAC point armed", "cpuclk: self-test passed", "cpuclk: switch UI -> FLAC", "cpuclk: switch FLAC -> UI")
        check(rec[:2] == (0x474C4245, 0x50484352) and rec[3:] == (0xC1000101, 0), "the record: %s" % (rec,))
        self.new = {at: self.p.emmc.m.read(at)}
        go("1 boots tried, 1 passed", "cpuclk: switch UI -> FLAC", all=False)
        self.new = {at: struct.pack("<5I", *rec[:4], 0xA1000001).ljust(512, b"\0")}
        died = go("off for this build")
        check("cpuclk: switch" not in self.log() and died[3:] == (0xC1100101, 0), "after a start that died: %s" % (died,))
        first = self.p.emmc.m.read(table)
        for new in {at: b"not ours".ljust(512, b"\0")}, {table: first[:0x1D6] + struct.pack("<II", 40, 9) + first[0x1DE:]}:
            self.new = new
            go("FLAC point not armed: no boot trail", all=False)
            check(self.p.emmc.m.read(at) == new.get(at, bytes(512)) and self.plays(), "sector 63 is not free")
        self.new, self.locks = {}, False
        check(go("(did not lock: back)", "B at 96 MHz")[3:] == (0xC1030001, 0), "the record of a clock that does not lock")

    def card_change(self):
        """A card is put in, plays, and is pulled out in the middle of the song; the player goes on, and takes it back."""
        self.start()
        self.p.card.m, self.p.inputs[0, 11] = self.card(), 0
        self.wait(1500)
        self.said("sd: card in")
        self.press("dn play dn play play play")
        self.wait(500)
        check(self.p.sound and self.same(0, self.p.sound[0])[0] > 5000, "no sound from the card")
        self.p.card.m, self.p.inputs[0, 11] = None, 1
        self.wait(1500)
        self.said("sd: card removed: playback stopped")
        self.press("back back menu")
        self.said("ui: open options")
        self.p.card.m, self.p.inputs[0, 11] = self.card(), 0
        self.wait(1500)
        check(self.log().count("sd: card in") == 2, "the card is not taken back")

    def card_covers(self):
        """Covers go onto the card the songs are on, and it is not taken for pulled out after that; nothing stands still
        and nothing is made twice."""
        self.start()
        self.p.card.m, self.p.inputs[0, 11] = self.card("card_art.img", BIG), 0
        self.wait(1500)
        self.press("dn play dn play play play")
        self.wait(4000, lambda: "cover: " in self.p.text())
        self.press("play")
        self.wait(9000)
        log = self.log()
        check("sd: card removed" not in log and "slow pass" not in log, "the card is lost, or the player stood still")
        for k in range(2):                       # the disk, and no computer: back to the song and its cover
            self.p.cable = True
            self.wait(1500)
            self.press("dn dn play", gap=250)
            self.wait(6000, lambda: self.p.text().count("disk session ended") == 1 + k)
            self.p.cable = False
            self.wait(5000)
        log = self.log()
        self.shot("after")
        check(log.count("cover: ") == 1 and self.corners(14, 38, 132) == ART["own"], "the cover is made again, or not shown")

    def keys_at_start(self):
        """VOL- held at power-on: the rescue mode. VOL+: the recovery menu. Power let go at once: off again."""
        self.player()
        self.p.inputs[2, 5], self.p.adc[1] = 1, KEYS["dn"]
        self.wait(4000)
        self.p.inputs[2, 5], self.p.adc[1] = 0, 1023
        self.wait(6500)
        self.shot("rescue")
        check(self.lit() > 500, "nothing on the screen")
        self.p.cable = True
        self.ends(self.f.Reset, 4000, rescue=True)
        self.player()
        self.p.inputs[2, 5], self.p.adc[1] = 1, KEYS["up"]
        self.wait(2500)
        self.p.inputs[2, 5], self.p.adc[1] = 0, 1023
        self.wait(500)
        self.shot("recovery")
        check(self.lit() > 500 and "ui: open home" not in self.log(), "no recovery menu")
        self.press("back")
        self.wait(1500)
        self.said("recovery: start normally", "ui: open home")
        self.player()
        self.ends(self.f.Off, 3000)
        check(self.p.level(0, 14) == 0 and self.p.level(2, 0) == 0, "off without the supply switched off")

    def broken(self, code):
        self.player()
        self.p.faults = True
        self.p.inputs[2, 5] = 1
        self.p.uc.mem_write(self.p.sym["ap_config_load"], code)
        self.ends(self.f.Reset, 12000, rescue=True)

    def hang(self):
        """A start that hangs: the watchdog, then the rescue mode."""
        self.broken(b"\xFE\xE7")

    def crash(self):
        """A start that faults: the rescue mode."""
        self.broken(b"\x00\xDE")

    def dead_storage(self):
        """No answer from the storage: the screen says so, and with a cable in the rescue mode comes by itself."""
        self.player(storage=False)
        self.p.inputs[2, 5] = 1
        self.wait(5000)
        self.p.inputs[2, 5] = 0
        self.wait(5000)
        self.shot("dead")
        self.said("emmc: init failed")
        check(self.lit() > 500, "nothing on the screen")
        self.p.cable = True
        self.ends(self.f.Reset, 4000, rescue=True)

    def off_and_on(self):
        """After a minute the way into the rescue mode is taken back; a setting is kept; the storage stays in order."""
        self.start()
        self.press("dn menu play back")
        self.said("play mode shuffle")
        self.wait(62000)
        check(self.p.regs[self.f.PMU].get(0x4C) != 0x18AF, "the rescue mark is still set after a minute")
        self.p.inputs[2, 5] = 1
        self.wait(3500)
        self.p.inputs[2, 5] = 0
        self.ends(self.f.Off, 3000)
        self.said("ui: power off")
        check(self.p.level(0, 14) == 0 and self.p.level(2, 0) == 0, "off without the supply switched off")
        self.new = self.p.emmc.m.new
        text = subprocess.run(["mtype", "-i", self.after(), "::/GILB.TXT"], capture_output=True).stdout
        check(b"shuffle" in text, "the setting is not in GILB.TXT")
        self.start()
        self.said("cfg: play shuffle")
        check("Internal indexed" not in self.log() or ", 3 reused" in self.log(), "the library is read again")

    def games(self):
        """The three built-in games start, take a button and end."""
        self.start()
        self.press("dn dn dn play")
        for i in range(3):
            self.press("play play dn back")
            check(self.log().count(" ended (0)") == i + 1, "game %d does not end" % (i + 1))
            if i < 2:
                self.press("up")
        self.said("+ADDER start", "+ROWFALL start", "+WALLOP start")

    def new_looks(self):
        """Themes and layouts from a card, broken ones among them, are copied while music plays, and shown."""
        self.start()
        self.p.card.m, self.p.inputs[0, 11] = self.card("looks.img"), 0
        self.wait(1500)
        self.press("dn play play play play")
        self.press("back back back back", gap=160)
        self.press("up up up up up up up play up play up up up up play", gap=120)
        self.wait(1500)
        self.shot("copied")
        self.said("New: ", "A noise.txt: 1", "A empty.txt: -1", "A huge.txt: -1")
        self.wait(6000, lambda: len(self.p.sound) == 3 and self.p.block is None)
        for i in range(3):
            got, want = self.same(i, self.p.sound[i])
            check(got == want, "song %d: %d samples of %d" % (i + 1, got, want))
        self.wait(1500)                      # (GILB.TXT is saved when the music ends: not in the middle of it)
        part = self.after()
        r = subprocess.run(["mdir", "-b", "-i", part, "::/GILB/FONTS"], capture_output=True, text=True).stdout
        check("Mine.fnt" in r and "Zero" not in r, "the fonts copied: " + r)
        for folder in "THEMES", "LAYOUTS":
            for p in looks("themes" if folder == "THEMES" else "themes/layouts"):
                r = subprocess.run(["mtype", "-i", part, "::/GILB/%s/%s" % (folder, os.path.basename(p))], capture_output=True)
                with open(p, "rb") as f:
                    check(r.stdout == f.read(), "not copied: " + p)
        r = subprocess.run(["mdir", "-b", "-i", part, "::/GILB/THEMES"], capture_output=True, text=True).stdout
        check("huge" not in r and "NEW.TMP" not in r, "copied, but should not be: " + r)

    def every_look(self):
        """Every theme file, the broken ones too, on a player that starts with a broken one: no fault, always readable."""
        self.music_img = "looks_in.img"
        self.start()
        for keys in ("dn", "play play play", "play"):       # Home, the songs, Now Playing
            self.press(keys)
            self.readable(keys)
        self.press("back back back back", gap=160)
        self.press("up up up up up up up play up play up play", gap=120)
        self.press("dn dn dn")               # (Theme's list shows each theme as the cursor comes to it)
        for i in range(len(looks("themes")) + len(BAD)):
            self.readable("look %d" % i)
            self.press("up", gap=250)
        self.press("play back")
        self.readable("Display")
        self.wait(500)
        self.after()

    def fonts(self):
        """Every font in Settings' list while music plays without a gap: each shows its own letters, a broken file the
        standard ones, and the one that is chosen is there after a restart."""
        self.music_img = "fonts.img"
        size = lambda *n: os.path.getsize(os.path.join(os.path.dirname(HERE), "firmware/drivers/fonts", *n))
        now = lambda: int(re.findall(r"text: 5 fonts, (\d+) B", self.log())[-1])
        self.start()
        self.press("dn play play play play")
        self.press("back back back back", gap=160)
        self.press("up up up up up up up play up play up up up play", gap=160)
        std, mine = size("rechord_fonts.bin"), size("echo", "Serif.fnt")
        # the image's, then the files by name: half a file, a good one, one with noise in it (taken or not), an empty one
        want, seen = [std] + [size("echo", n + ".fnt") for n in FONTS] + [std, mine, None, std], set()
        for i, n in enumerate(want):
            self.readable("font %d" % i)
            check(n is None or now() == n, "font %d: %d B in, not %s" % (i, now(), n))
            seen.add(bytes(self.p.frame[2 * 480 * 4:2 * 480 * 22]))
            self.press("up", gap=250)
        check(len(seen) >= 1 + len(FONTS), "%d different headers" % len(seen))
        self.press("dn dn dn play", gap=250)          # (round again to the first; back to Mine)
        check(now() == mine, "the chosen font: %d B" % now())
        self.wait(9000, lambda: len(self.p.sound) == 3 and self.p.block is None)
        for i in range(3):
            got, right = self.same(i, self.p.sound[i])
            check(got == right, "song %d: %d samples of %d" % (i + 1, got, right))
        self.no_gap()
        self.wait(5500)                      # (settings are saved 5 s after the last change)
        text = subprocess.run(["mtype", "-i", self.after(), "::/GILB.TXT"], capture_output=True, text=True).stdout
        check("\nfont=Mine\n" in text, "GILB.TXT: " + text)
        self.new = {k: v for k, v in self.p.emmc.m.new.items() if k >= self.f.MUSIC}
        self.start()
        check(now() == mine, "after a restart: %d B" % now())
        self.readable("Home, after a restart")

    def readable(self, what):
        """Below the header something stands out from the background."""
        px = struct.unpack("<%dH" % (len(self.p.frame) // 2), self.p.frame)[480 * 30:]
        light = [(c >> 11) * 5 + (c >> 5 & 63) * 5 + (c & 31) * 2 for c in px[::3]]
        back = max(set(light), key=light.count)
        n = sum(1 for v in light if abs(v - back) >= 80)
        check(n >= 100, "%s: nothing to read on the screen (%d)" % (what, n))

    def settings(self):
        """Home's rows, the first view, the volume's step and limit, and the sleep timer, which switches off."""
        self.music_img = "set.img"
        self.start()
        self.press("dn up play")
        self.said("ui: open settings")
        self.press("back dn play play play play")
        check(self.p.get("s_npv") == 3, "Now Playing does not start with the spectrum")
        chips = lambda: [self.p.i2c[self.f.I2C0].chips[c].get(r) for c in (0x60, 0x66) for r in (0x090000, 0x080000)]
        check(chips() == [0x22, 0x31] * 2, "the sound chips' filter and gain: %s" % chips())
        for want in -21, -20, -20:
            self.press("up", gap=150)
            check(self.p.get("s_vol_db") == want, "volume %d, not %d" % (self.p.get("s_vol_db"), want))
        self.press("dn")
        check(self.p.get("s_vol_db") == -23, "volume down: %d" % self.p.get("s_vol_db"))
        self.press("+back dn play play up up up up up play up play")
        check(chips() == [0x02, 0x10] * 2 and self.p.block, "filter and gain, changed while it plays: %s" % chips())
        self.press("+power up up up play play")
        self.said("ui: sleep timer 15 min", "ui: sleep timer 30 min")
        self.wait(500)
        self.p.put("s_sleep_ms", self.p.get("s_sleep_ms") - 29 * 60000 - 58000)      # (nearly half an hour ago)
        self.ends(self.f.Off, 6000)
        self.said("ui: sleep timer: power off")
        check(self.p.level(0, 14) == 0 and self.p.level(2, 0) == 0, "off without the supply switched off")

    def moving(self):
        """A name too long for its row runs to its end and starts again, the row left behind glows out, and nothing moves
        with the screen off, in a list that stands still, or with Animations off."""
        self.music_img = "fast.img"
        self.start()
        self.press("dn play play")

        def state():
            b = self.p.uc.mem_read(self.p.sym["s_anim"], self.p.size["s_anim"])
            return struct.unpack_from("<hh", b, 4) + (max(b[9:]),)     # pixels too long, run so far, glow

        def row(n):                              # its left half: the name
            px = struct.unpack("<%dH" % (len(self.p.frame) // 2), self.p.frame)
            return [px[480 * y + x] for y in range(28 + 32 * n, 56 + 32 * n) for x in range(8, 240)]

        def flat(n):                             # the colour most of the row has
            r = row(n)
            return max(set(r), key=r.count)

        still = flat(1)
        check(state() == (0, 0, 0), "it moves already: %s" % (state(),))
        sel = flat(0)
        self.p.adc[1], glow = KEYS["up"], [sel]
        for i in range(17):                      # (from the press on: this key acts at once)
            self.wait(20)
            self.p.adc[1] = KEYS["up"] if i < 4 else 1023
            glow += [flat(0)] if flat(0) != glow[-1] else []
        glow = glow[1:]
        check(len(glow) == 5 and glow[-1] == still, "the row does not glow out: %x, then %s" % (sel, glow))
        check(flat(1) == sel, "the cursor's row looks different")
        first = row(1)
        over = state()[0]
        check(40 < over < 900, "the name is %d pixels too long" % over)
        self.wait(500)
        check(state()[1] == 0 and row(1) == first, "it runs too early")
        self.wait(1000)
        a = state()[1]
        self.wait(400)
        b = state()[1]
        check(a > 0 and 14 <= b - a <= 26 and row(1) != first, "it does not run at 50 pixels a second: %d, %d" % (a, b))
        self.shot("running")
        self.wait(20 * (over - b) + 200)
        check(state()[1] == over, "%d of %d: not at its end" % (state()[1], over))
        self.shot("end")
        self.wait(1000)
        check(state()[1] < over, "it does not start again")
        self.wait(1500)
        self.press("power", gap=600)             # the screen off
        a = state()[1]
        self.wait(1300)
        check(state()[1] == a, "it runs with the screen off")
        self.press("power dn")
        self.wait(500)
        check(state() == (0, 0, 0) and flat(0) == sel and flat(1) == still, "it goes on: %s" % (state(),))
        self.press("back back", gap=200)         # Home: quickly down all rows and around, a tail behind the cursor
        self.press("up " * 5, gap=40)
        self.shot("tail")
        check(flat(5) == sel and flat(4) not in (sel, still), "no tail")
        self.press("up", gap=400)
        check([flat(n) for n in range(6)] == [sel] + [still] * 5, "a row still glows")
        self.press("+power up up", gap=400)      # and a question's rows (the power menu)
        check(state()[2] == 0, "a row of the power menu still glows")
        self.shot("question")
        self.press("back", gap=200)
        self.press("dn play up play", gap=200)   # Settings, Display
        self.press("up " * 10, gap=150)
        self.shot("animations")
        cfg = lambda: self.p.uc.mem_read(self.p.sym["g_cfg"], self.p.size["g_cfg"])
        was = cfg()
        for want in 1, 2, 3:                     # titles only, the cursor only, off
            self.press("play")
            new = [b for a, b in zip(was, cfg()) if a != b]
            check(new == [want], "Animations: %s instead of %d" % (new, want))
        self.press("back back up", gap=200)      # Home, from Settings around to Folders
        self.press("play dn", gap=500)           # (the folder and the row of last time)
        check(flat(0) == sel and flat(1) == still, "not in the folder")
        self.press("up", gap=0)
        for i in range(100):
            self.wait(20)
            check(state() == (0, 0, 0) and flat(0) in (sel, still), "Animations are off, and it moves: %s" % (state(),))
        check(flat(1) == sel and row(1) == first, "not on the long name")
        self.wait(5000)
        text = subprocess.run(["mtype", "-i", self.after(), "::/GILB.TXT"], capture_output=True, text=True).stdout
        check("show=" + "a" * 13 + "da" in text.split("\n"), "GILB.TXT: " + text)

    def corners(self, x, y, side):
        """The colours in the middle of a cover's four quarters, as names in ART's order; None: no colour of these."""
        px = struct.unpack(">%dH" % (len(self.p.frame) // 2), self.p.frame)
        out = []
        for a, b in (1, 1), (3, 1), (3, 3), (1, 3):
            c = px[480 * (y + b * side // 4) + x + a * side // 4]
            rgb = (c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31
            near = [k for k in (RED, GREEN, BLUE, WHITE)
                    if max(abs(int(k[2 + 2 * i:4 + 2 * i], 16) - rgb[i]) for i in range(3)) <= 14]
            out.append(near[0] if near else None)
        return tuple(out)

    def covers(self):
        """The cover inside a song, the folder's for songs without, none from a damaged one: made while the music plays
        without a gap, shown in Now Playing and in the album grid, and kept for the next start."""
        self.music_img = "art.img"
        self.start()
        self.press("dn play play play play")
        self.wait(4000, lambda: "cover: " in self.p.text())
        self.wait(200)
        self.shot("own")
        check(self.corners(14, 38, 132) == ART["own"], "the song's own cover: %s" % (self.corners(14, 38, 132),))
        self.said("132 from the song")
        self.wait(5000, lambda: len(self.p.sound) == 2)
        self.wait(1900, lambda: "from the folder" in self.p.text())
        self.wait(200)
        self.shot("folder")
        check(self.corners(14, 38, 132) == ART["folder"], "the folder's cover: %s" % (self.corners(14, 38, 132),))
        self.said("132 from the folder")
        self.wait(9000, lambda: len(self.p.sound) == 3 and self.p.block is None)
        for i in range(3):
            got, want = self.same(i, self.p.sound[i])
            check(got == want, "song %d: %d samples of %d" % (i + 1, got, want))
        self.no_gap()
        at = self.after()
        files = subprocess.run(["mdir", "-/", "-b", "-i", at, "::/GILB/COVERS"], capture_output=True, text=True).stdout.split()
        check(sum(f.endswith(".132") for f in files) == 3, "kept: %s" % files)
        self.new = {k: v for k, v in self.p.emmc.m.new.items() if k >= self.f.MUSIC}
        self.start()                             # again: they are there at once
        self.press("dn play play play play")
        check(self.corners(14, 38, 132) == ART["own"], "the cover that was kept: %s" % (self.corners(14, 38, 132),))
        check("cover:" not in self.log(), "made again")
        self.press("back back back back", gap=250)
        self.press("up up play up play", gap=300)     # Library, Albums
        self.wait(6000, lambda: self.p.text().count(".84 ") == 4)
        self.wait(300)
        self.shot("grid")
        grid = [self.corners(x + 8, y + 32, 84) for y in (0, 97) for x in (0, 240)]
        check(grid.count(ART["own"]) == 1 and grid.count(ART["folder"]) == 2 and (None,) * 4 in grid, "the grid: %s" % grid)
        self.said("84 none in the folder")       # (the damaged one)
        self.after()

    def cable(self):
        """A cable in and out: the question, no jump to 100 %, and music goes on."""
        self.start()
        self.press("dn play play play play")
        self.p.cable = True
        self.wait(1500)
        self.shot("cable")
        self.said("usb: cable in (ask)", "on the cable, shows 6")
        self.press("play")
        self.p.cable = False
        self.wait(1200)
        self.said("bat: cable out")
        got = self.same(0, self.p.sound[0])[0]
        check(got > 80000, "the music stopped: %d samples" % got)

    def changed(self, was, now):
        """The sectors that differ between two files, as (first, bytes) in runs of up to 200."""
        runs, at = [], 0
        with open(was, "rb") as f, open(now, "rb") as g:
            end = os.fstat(g.fileno()).st_size
            while at < end:
                try:
                    at = os.lseek(g.fileno(), at, os.SEEK_DATA) // 512 * 512
                except OSError:
                    break
                f.seek(at), g.seek(at)
                a, b = f.read(512), g.read(512)
                if a != b:
                    if runs and (runs[-1][0] * 512 + len(runs[-1][1]) == at) and len(runs[-1][1]) < 200 * 512:
                        runs[-1][1].extend(b)
                    else:
                        runs.append((at // 512, bytearray(b)))
                at += 512
        return runs

    def usb_disk(self):
        """A computer on the cable finds the player as a disk after a start without a cable, and after one with it; it
        reads and changes the music storage, never anything outside of it, and the player takes over what it changed.
        Nobody at the other end: the player says so and goes on."""
        size, card = self.f.SECTORS - self.f.MUSIC, 16 * 2**21
        seen = []

        def work(pc):
            seen.append((yield from pc.find()))
            check(pc.who[8:12] == b"\x1B\x07\x03\x32", "who it is: " + pc.who.hex())
            ok, b = yield from pc.disk(0, bytes((0x12, 0, 0, 0, 36, 0)), 36)
            check(ok and b[16:32] == b"SNOWSKY ECHO    ", "its name: %s" % b)
            sizes = []
            for i in range(seen[-1]):
                sizes.append((yield from pc.size(i)))
            check(sizes == [size, card][:len(sizes)], "sizes: %s" % sizes)
            for lun, m, base in ((0, self.p.emmc.m, self.f.MUSIC), (1, self.p.card.m, 0))[:len(sizes)]:
                for at, n in ((0, 1), (PART, 150), (sizes[lun] - 3, 3)):
                    ok, b = yield from pc.load(lun, at, n)
                    check(ok and b == b"".join(m.read(base + at + i) for i in range(n)), "disk %d, sector %d" % (lun, at))
                before = len(m.new)
                for at, n in ((sizes[lun], 1), (sizes[lun] - 1, 2), (0xFFFFFFFF, 2), (0xFFFFFFF0, 64)):
                    ok, _ = yield from pc.load(lun, at, n)
                    check(not ok, "disk %d: %d sectors from %d are read" % (lun, n, at))
                    check(not (yield from pc.store(lun, at, b"\xEE" * 512 * n)), "disk %d is written at %d" % (lun, at))
                check(len(m.new) == before, "something was written")
            if len(seen) == 1:                   # as a person would: a changed setting and a new song
                was = self.after()
                now = was + ".pc"
                run("cp", "--sparse=always", was, now)
                text = subprocess.run(["mtype", "-i", now, "::/GILB.TXT"], capture_output=True, text=True).stdout
                with open(os.path.join(self.d, "pc.txt"), "w") as f:
                    f.write(re.sub("volume=.*", "volume=-33", text, count=1) if "volume=" in text else "volume=-33\n" + text)
                run("mcopy", "-o", "-i", now, os.path.join(self.d, "pc.txt"), "::/GILB.TXT")
                run("mcopy", "-i", now, os.path.join(self.d, SONGS[2][0]), "::/Music/05 from the computer.wav")
                runs = self.changed(was, now)
                check(sum(len(b) for _, b in runs) > 300_000, "nothing to write")
                for at, b in runs:
                    check((yield from pc.store(0, PART + at, bytes(b))), "a write at %d fails" % at)
                ok, b = yield from pc.load(0, PART + runs[-1][0], len(runs[-1][1]) // 512)
                check(ok and b == runs[-1][1], "it reads back something else")
            for i in range(seen[-1]):
                check((yield from pc.eject(i)), "eject")

        def disk():
            self.wait(1500)
            self.said("usb: cable in (ask)")
            self.press("dn dn play", gap=250)
            self.shot("disk")

        self.start(card=True)
        self.said("usb: comparators woken")
        check(not self.p.usb.host(), "the player is a host after its start: no computer will ever see it")
        self.p.usb.work, self.p.cable = work, True
        disk()
        self.wait(60000, lambda: "usb: disk session ended" in self.p.text())
        self.said("usb: disk session ended: exit 1")
        check(self.p.usb.done and seen == [2], "the computer found the player %d times: %s" % (self.p.usb.found, seen))
        self.wait(15000, lambda: "2 folders" in self.p.text().split("disk session ended")[-1])     # (the library is up to date)
        self.wait(500)
        self.said("cfg: changed on the PC, read again", "volume -33")
        self.shot("changed")
        listed = subprocess.run(["mdir", "-b", "-i", self.after(), "::/Music"], capture_output=True, text=True).stdout
        check("05 from the computer.wav" in listed, "the new song is not there: " + listed)

        self.p.cable, self.p.usb.work = False, None      # a charger that says nothing
        self.wait(5000)
        self.p.cable = True
        disk()
        self.wait(6000, lambda: "exit 4" in self.p.text())
        self.said("usb: disk session ended: exit 4")
        self.wait(300)
        self.shot("nobody")
        self.press("play play play play")
        check(self.plays(), "no music afterwards")

        self.cable_in = True                             # a start on the cable; and whatever ran before: still a device
        self.start()
        self.p.regs[0x50010000][0xB4] = self.p.regs[0x50010000].get(0xB4, 0) | 0x200
        self.p.usb.r[0x0C] = self.p.usb.r.get(0x0C, 0) | 1 << 29
        self.p.usb.work = work
        disk()
        self.wait(20000, lambda: "usb: disk session ended" in self.p.text())
        self.said("usb: disk session ended: exit 1")
        check(self.p.usb.done and seen == [2, 1], "the second start: %s" % seen)

    # ---- a new version from a file (services/echo_update.c)
    def signed(self, b):
        """b as a firmware file: the header's copy and the checksum made anew."""
        import make_fw1
        end = struct.unpack_from("<I", b, 0x1F4)[0]
        if end + 512 < len(b):
            b[end:end + 512] = b[:512]
        b[-4:] = struct.pack("<I", make_fw1.rknano_crc32(bytes(b[:-4])))
        return bytes(b)

    def newer(self):
        """The same firmware as another version: another build in its header, other bytes where nothing is."""
        b = bytearray(self.image)
        check(not any(b[0xE0000:0xF0000]), "there is something at 0xE0000")
        b[0x30:0x38], b[0xE0000:0xF0000] = b"another\0", (NOISE * 8)[:0x10000]
        return self.signed(b)

    def official(self):
        """Something in copy 2 with the marks of a firmware."""
        h = bytearray(512)
        h[0x10:0x18], h[0x1F4:0x200] = b"Rockchip", struct.pack("<I8s", 0x40000, b"RKnanoFW")
        for i in range(0x201):
            self.new[self.f.FW2 + i] = bytes(h) if i in (0, 0x200) else bytes([i & 255]) * 512

    def with_file(self, data, card=False):
        """The firmware file on the music storage or on the card."""
        src, name = "card.img" if card else "music.img", self.a.one + (".card.img" if card else ".music.img")
        run("cp", "--sparse=always", os.path.join(self.d, src), os.path.join(self.d, name))
        with open(os.path.join(self.d, self.a.one + ".file"), "wb") as f:
            f.write(data)
        at = os.path.join(self.d, name) + ("" if card else "@@%d" % (PART * 512))
        run("mcopy", "-i", at, os.path.join(self.d, self.a.one + ".file"), "::/ECHO_OS.IMG")
        if card:
            self.card_img = name
        else:
            self.music_img = name

    def power(self, **k):
        self.player(**k)
        self.p.inputs[2, 5] = 1
        self.wait(1800)
        self.p.inputs[2, 5] = 0

    def installed(self, new):
        """Copy 1 is the new version, copy 2 as it was, and after no single write is there a damaged copy 1 with a start."""
        m, f = self.p.emmc.m, self.f
        n = struct.unpack_from("<I", new, 0x1F4)[0] // 512 + 1
        old = [self.image[i * 512:i * 512 + 512] for i in range(n)]
        want = [new[i * 512:i * 512 + 512] for i in range(n)]
        now, not_old, not_new = list(old), set(), {i for i in range(n) if old[i] != want[i]}
        for lba, data in m.log:
            i = lba - f.FW1
            check(0 <= i < 0x14000, "sector 0x%X is written" % lba)
            if i < n:
                now[i] = data
                for s, v in (not_old, old), (not_new, want):
                    (s.discard if v[i] == data else s.add)(i)
                check(now[0][0x1F8:0x200] != b"RKnanoFW" or not not_old or not not_new,
                      "the power failing after sector 0x%X leaves a damaged copy that starts" % lba)
        check(not not_new and all(m.read(f.FW1 + i) == want[i] for i in range(n)), "copy 1 is not the new version")
        for lba, data in self.new.items():
            if lba >= f.FW2 and lba < f.MUSIC:
                check(m.read(lba) == data, "copy 2 is changed at 0x%X" % lba)

    def update(self):
        """A new version copied onto the player is installed at the next start, into copy 1 only, and the player switches
        off. Switched on again it is the new version, which deletes the file, says so and plays."""
        new = self.newer()
        self.with_file(new)
        self.official()
        self.open = range(self.f.FW1, self.f.FW1 + 0x14000)
        self.power()
        self.wait(20000, lambda: self.p.emmc.m.log)
        self.shot("installing")
        self.ends(self.f.Off, 20000)
        self.shot("installed")
        self.said("update: /Internal/ECHO_OS.IMG: to install", "update: copied 0")
        self.installed(new)
        self.image, self.new, self.open = new, self.p.emmc.m.new, range(0)
        self.power()
        self.wait(20000, lambda: "file is removed" in self.p.text())
        self.wait(500)
        self.shot("new")
        self.said("update: /Internal/ECHO_OS.IMG: it is this version", "update: the file is removed: 0")
        self.wait(20000, lambda: "ui: first frame" in self.p.text())
        self.press("play play play play play")
        check(self.plays(), "no music with the new version")
        self.wait(1500)
        self.no_gap()
        listed = subprocess.run(["mdir", "-b", "-i", self.after(), "::/"], capture_output=True, text=True).stdout
        check("ECHO_OS.IMG" not in listed, "the file is still there")

    def update_card(self):
        """The same from the card and on the cable, where the player restarts by itself; some writes get lost."""
        new = self.newer()
        self.with_file(new, card=True)
        self.official()
        f = self.f
        self.open, self.cable_in = range(f.FW1, f.FW1 + 0x14000), True
        self.lost = {f.FW1: 1, f.FW1 + 0x710: 2, f.FW1 + 0xA000 + 7: 1, f.FW1 + 0x2280: 1}
        self.power(card=True)
        self.ends(f.Reset, 30000, rescue=False)
        check(not any(self.lost.values()), "not every write was tried: %s" % self.lost)
        self.installed(new)
        self.image, self.new, self.open = new, self.p.emmc.m.new, range(0)
        card = self.p.card.m
        self.card = lambda: card
        self.player(card=True)                           # (nobody holds POWER)
        self.wait(20000, lambda: "ui: first frame" in self.p.text())
        self.wait(1500)
        self.shot("new")
        self.said("update: /SD/ECHO_OS.IMG: it is this version", "update: the file is removed: 0")

    def refused(self, first, last):
        new, f = self.newer(), self.f
        self.open = range(f.FW1, f.FW1 + 0x14000)

        def with_(at, b, sign=True):
            d = bytearray(new)
            d[at:at + len(b)] = b
            return self.signed(d) if sign else bytes(d)

        copy = bytearray(new)
        end = struct.unpack_from("<I", copy, 0x1F4)[0]
        copy[end + 20] ^= 1
        import make_fw1
        copy[-4:] = struct.pack("<I", make_fw1.rknano_crc32(bytes(copy[:-4])))
        cases = (("a byte changed", with_(0x234567, b"\x5A\xA5\x5A", False), "damaged"),
                 ("the checksum changed", new[:-1] + bytes([new[-1] ^ 1]), "damaged"),
                 ("the header's copy changed", bytes(copy), "damaged"),
                 ("cut off", new[:3 << 20], "not this player's"), ("one byte short", new[:-1], "not this player's"),
                 ("empty", b"", "cannot be read"), ("text", b"hello\n" * 5000, "not this player's"),
                 ("another player's", with_(0x10, b"Rockchip\0OS\0\0\0\0\0"), "not this player's"),
                 ("too long", with_(0x1F4, struct.pack("<I", 0x4000000)), "not this player's"),
                 ("no way back", new, "no way back"), ("battery", new, "Charge"), ("card out", new, "copied 4"),
                 ("storage", new, "copied 7"))
        for what, data, why in cases[first:last]:
            card = what == "card out"
            self.music_img, self.new, self.lost = "music.img", {}, {}
            self.with_file(data, card)
            if what != "no way back":
                self.official()
            if what == "storage":
                self.lost = {f.FW1 + 0xA000 + 0x1000: 99}
            self.player(card=card)
            if what == "battery":
                self.p.adc[0] = 3500 * 1024 // 5000
            self.p.inputs[2, 5] = 1
            self.wait(1800)
            self.p.inputs[2, 5] = 0
            m = self.p.emmc.m
            if card:
                self.wait(20000, lambda: len(m.log) > 3000)
                self.p.inputs[0, 11] = 1
            self.wait(20000, lambda: why in self.p.text())
            self.wait(200)
            check(why in self.p.text(), "%s: the player does not say %r" % (what, why))
            self.shot(what.replace(" ", "-"))
            check(all(lba >= f.FW1 + 0xA000 for lba, _ in m.log), "%s: copy 1 is written" % what)
            check(what in ("card out", "storage") or not m.log, "%s: something is written" % what)
        self.press("back")                               # the last one: the page goes, the player as always
        self.wait(20000, lambda: "ui: first frame" in self.p.text())
        self.press("play play play play play")
        check(self.plays(), "no music afterwards")

    def update_damaged(self):
        """Files that are damaged, cut off or empty: nothing is written, the player says why and goes on."""
        self.refused(0, 6)

    def update_refused(self):
        """Another player's file, no official firmware to go back to, an empty battery, a card pulled out, a storage that
        takes nothing: copy 1 stays as it is, the player says why and goes on."""
        self.refused(6, 13)

    def update_stuck(self):
        """The storage does not take the new copy 1: no start is left in it, the player says so, and PLAY tries again."""
        new, f = self.newer(), self.f
        self.with_file(new)
        self.official()
        self.open, self.lost = range(f.FW1, f.FW1 + 0x14000), {f.FW1 + 0x710: 9}
        self.power()
        self.wait(40000, lambda: not self.lost[f.FW1 + 0x710])
        self.wait(300)
        self.shot("stuck")
        check(self.p.emmc.m.read(f.FW1)[0x1F8:0x200] != b"RKnanoFW", "a damaged copy 1 with a start")
        self.p.adc[1] = KEYS["play"]
        self.wait(90)
        self.p.adc[1] = 1023
        self.ends(f.Off, 20000)
        self.installed(new)

    def update_usb(self):
        """Settings > System > Firmware update says so when there is no file. One that comes over the cable is installed as
        soon as the computer lets go of the player."""
        new, f = self.newer(), self.f
        self.official()
        self.start()
        self.press("dn dn play dn play play")
        self.said("update: none")
        self.shot("none")
        self.press("back +back")

        def work(pc):
            yield from pc.find()
            ok, b = yield from pc.load(0, PART, 1)
            check(ok and (yield from pc.store(0, PART, b)), "the disk does not work")
            for at, d in runs:                           # (by hand: 5 MB take too long here)
                for i in range(0, len(d), 512):
                    self.p.emmc.m.new[f.MUSIC + PART + at + i // 512] = bytes(d[i:i + 512])
            check((yield from pc.eject(0)), "eject")

        was = self.after()
        now = was + ".pc"
        run("cp", "--sparse=always", was, now)
        with open(os.path.join(self.d, "usb.file"), "wb") as g:
            g.write(new)
        run("mcopy", "-i", now, os.path.join(self.d, "usb.file"), "::/ECHO_OS.IMG")
        runs = self.changed(was, now)
        self.p.emmc.m.open = range(f.FW1, f.FW1 + 0x14000)
        self.p.usb.work, self.p.cable = work, True
        self.wait(1500)
        self.press("dn dn play", gap=250)
        self.ends(f.Reset, 60000, rescue=False)
        self.said("usb: disk session ended: exit 1", "update: /Internal/ECHO_OS.IMG: to install")
        self.installed(new)

    def bluetooth(self):
        """Bluetooth on and off with a module that never answers, while music plays."""
        self.start()
        self.press("dn play play play play back back back back up up up up play play")
        self.said("bt: power on")
        self.wait(2500)
        self.press("play")
        self.said("bt: power off")
        check(len(self.p.sound) > 0 and self.same(0, self.p.sound[0])[0] > 80000, "the music stopped")


    def plays(self):
        """Is there sound now?"""
        n = self.p.played
        self.wait(300)
        return self.p.played > n

    def connect_then_play(self):
        """Headphones connected first and a song started after that: it is heard in them. So is it after a pause, and every
        command is given to the module on its own."""
        self.near, self.music_img = {b"\x10\x20\x30\x40\x50\x60": "Alpha"}, "bt.img"
        self.start()
        self.press("up up play play")
        self.wait(6000, lambda: "CSEN" in self.p.text())
        self.press("dn play")
        self.wait(6000, lambda: "bt: connected to 'Alpha'" in self.p.text())
        self.wait(1000)
        bt = self.p.bt
        check(not bt.loud and self.p.block is None, "something plays already")
        self.press("back dn play play play play")
        began = self.p.us
        self.wait(2500)                          # as FiiO's firmware starts a song: unmuted again once it sounds,
        said = [f for f in bt.sent if f[1:2] != b"Q"]           # and nothing resumed that was not paused
        check(b"C\x86" not in [f[:2] for f in said], "the first song is announced as resumed")
        late = [t for t, f in zip(bt.at, bt.sent) if f == b"CY0\x1e\0" and t > began]
        check(len(late) == 3, "unmuted %d times after the sound began" % len(late))
        for k in range(3):
            self.wait(1000)
            check(bt.loud and self.plays(), "round %d: the headphones are silent; not understood: %s" % (k, bt.lost))
            check((self.p.level(2, 1), self.p.level(2, 14)) == (1, 0), "the sound goes elsewhere")
            self.press("play")
            self.wait(1500)
            check(not bt.loud, "the module still thinks it plays")
            self.press("play")
        for _ in range(12):                      # as fast as a finger can; the last press is what counts
            self.press("play", gap=150)
        self.wait(3000)
        check(bt.loud == (self.p.block is not None and self.plays()), "after quick presses: loud %s" % bt.loud)
        if not bt.loud:
            self.press("play")
            self.wait(1500)
        check(bt.loud and self.plays(), "silent after quick presses")
        check(not bt.lost, "not understood: %s" % bt.lost)

    def sound_test(self):
        """Settings > Bluetooth > Sound test: every step does what it says while the song plays on; PLAY ends it at the
        step that is heard, and with none the sound goes where it went before."""
        self.near, self.music_img = {b"\x10\x20\x30\x40\x50\x60": "Alpha"}, "bt.img"
        self.start()
        self.press("dn play play play play +back dn dn play play")
        self.wait(6000, lambda: "CSEN" in self.p.text())
        self.press("dn play")
        self.wait(6000, lambda: "bt: connected to 'Alpha'" in self.p.text())
        self.wait(3000)
        bt, pins = self.p.bt, lambda: (self.p.level(2, 1), self.p.level(2, 14))
        want = [([], (1, 0)), ([b"C\x87", b"C\x86"], (1, 0)), ([b"CH"], (1, 0)), ([b"CL"], (1, 0)), ([], (0, 0)),
                ([], (0, 1)), ([], (1, 0))]
        got = lambda: [f for f in bt.sent[n:] if f[1:2] != b"Q"]
        for end in "none", "heard":
            n = len(bt.sent)
            self.press("dn dn dn dn dn play" if end == "none" else "play")
            for k, (first, there) in enumerate(want):
                self.said("bt: sound test: step %d of 7" % (k + 1))
                self.wait(6000, lambda: bt.link and got() and got()[-1] == b"CY0\x1e\0" and pins() == there)
                self.wait(300)
                check([f[:2] for f in got() if f[1:2] != b"Y"] == first and got()[-1] == b"CY0\x1e\0",
                      "step %d: %s" % (k + 1, got()))
                check(pins() == there and bt.loud and self.plays(), "step %d: pins %s" % (k + 1, pins()))
                n = len(bt.sent)
                if end == "heard" and k == 1:
                    self.press("play")
                    break
                self.press("up" if k & 1 else "dn")
            self.said("bt: sound test: " + ("Heard at step 2" if end == "heard" else "Not heard, 7 steps tried"))
            check(pins() == (1, 0) and bt.loud and self.plays(), "afterwards the sound is gone")
            self.press("play")
            self.wait(300)
        check(not bt.lost, "not understood: %s" % bt.lost)

    def headphones(self):
        """Two headphones: connected, changed over, gone and back, their buttons, each one's volume, and all of it
        kept over a switch-off."""
        a, b = b"\x10\x20\x30\x40\x50\x60", b"\x11\x21\x31\x41\x51\x61"
        self.near, self.music_img = {a: "Alpha", b: "Beta\nvolume=0"}, "bt.img"
        out = lambda: (self.p.level(2, 1), self.p.level(2, 14)) if self.p.bt.loud else None
        self.start()
        self.press("dn play play play play +back dn dn play play")
        self.wait(6000, lambda: "CSEN" in self.p.text())
        self.press("dn play")
        self.wait(6000, lambda: "bt: connected to 'Alpha'" in self.p.text())
        self.said("bt: module up (CV15), version 5", "bt: connected to 'Alpha'", "ui: toast Connected: Alpha")
        self.wait(600, lambda: out() == (1, 0))
        check(out() == (1, 0) and self.plays(), "no sound for the module")
        self.press("+play dn dn back dn play")           # Alpha's volume 2 dB down; then Beta
        self.wait(8000, lambda: "bt: connected to 'Beta volume=0'" in self.p.text())
        self.said("ui: toast Disconnected: Alpha", "ui: toast Connected: Beta volume=0")
        self.wait(600, lambda: out() == (1, 0))
        check(out() == (1, 0) and self.plays(), "no sound after the change")
        check(self.p.get("s_vol_db") == -20, "Beta starts with another's volume: %d" % self.p.get("s_vol_db"))
        self.press("+play up up up back dn play")        # Beta's 3 dB up; then Alpha again
        self.wait(8000, lambda: self.p.bt.link == a and out() == (1, 0))
        self.wait(100)
        check(self.p.get("s_vol_db") == -22, "Alpha's volume is not kept: %d" % self.p.get("s_vol_db"))

        d = self.p.bt.gone()
        self.wait(500)
        check(out() != (1, 0) and not self.plays(), "it plays on although the headphones are gone")
        check(self.p.get("s_vol_db") == -40, "the socket's volume is %d" % self.p.get("s_vol_db"))
        self.wait(7000)
        self.near.update(d)
        self.wait(25000, lambda: out() == (1, 0))
        check(self.p.bt.link == a and self.plays(), "it does not play on when they are back")
        for key, on in (b"CP", False), (b"CC", True):
            self.p.bt.say(0, key)
            self.wait(400)
            check(self.plays() == on, "the headphones' button %s" % key)
        song = self.p.sound[-1][0]
        self.p.bt.say(0, b"CB")
        self.wait(500)
        check(self.p.sound[-1][0] != song, "the headphones' button for the next song")

        self.p.inputs[2, 5] = 1
        self.wait(3500)
        self.p.inputs[2, 5] = 0
        self.ends(self.f.Off, 3000)
        self.new = self.p.emmc.m.new
        text = subprocess.run(["mtype", "-i", self.after(), "::/GILB.TXT"], capture_output=True, text=True).stdout
        for l in ("volume=-40", "bt=on", "bt_volume=-22", "bt_mac=10:20:30:40:50:60", "bt_name=Alpha",
                  "bt_more=11:21:31:41:51:61 -17 Beta volume=0"):
            check(l in text.split("\n"), "GILB.TXT does not say %s but %s" % (l, text))
        self.start()
        self.wait(8000, lambda: out() == (1, 0))
        self.wait(100)
        check(self.p.bt.link == a and self.p.get("s_vol_db") == -22, "not connected again after the start")


TESTS = ["off_and_on", "music", "volume", "fast_clock", "keys_at_start", "card_change", "card_covers", "bluetooth", "connect_then_play", "sound_test", "headphones", "games", "new_looks", "every_look", "fonts", "settings", "moving", "covers", "cable", "usb_disk", "update", "update_card",
         "update_damaged", "update_refused", "update_stuck", "update_usb", "hang", "crash", "dead_storage"]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("img", nargs="?", default="build/ECHO_OS.IMG")
    ap.add_argument("--elf", default="build/cfw/rechord_ap.elf")
    ap.add_argument("--only", default=",".join(TESTS))
    ap.add_argument("--pictures", help="save the screen after every button into this folder")
    ap.add_argument("--one", help=argparse.SUPPRESS)
    ap.add_argument("--work", help=argparse.SUPPRESS)
    a = ap.parse_args()
    if a.one:                                # one test, in a process of its own
        t = Test(a)
        try:
            getattr(t, a.one)()
        except BaseException as e:
            t.shot("end")
            print("%s: %s" % (type(e).__name__, e))
            print("\n".join(t.log().split("\n")[-25:]))
            return 1
        return 0
    names = a.only.split(",")
    with tempfile.TemporaryDirectory() as d:
        prepare(d)

        def one(n):
            t = time.time()
            cmd = [sys.executable, os.path.abspath(__file__), a.img, "--elf", a.elf, "--one", n, "--work", d]
            r = subprocess.run(cmd + (["--pictures", a.pictures] if a.pictures else []), capture_output=True, text=True)
            print("%-14s %s  %.0f s" % (n, "ok" if r.returncode == 0 else "FAILED", time.time() - t), flush=True)
            return "" if r.returncode == 0 else "\n%s: %s%s" % (n, r.stdout, r.stderr)

        with ThreadPoolExecutor(os.cpu_count() or 2) as pool:
            bad = [b for b in pool.map(one, names) if b]
    print("".join(bad) if bad else "echo_os_test: all %d ok" % len(names))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
