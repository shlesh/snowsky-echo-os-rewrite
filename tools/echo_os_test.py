#!/usr/bin/env python3
"""Runs the finished ECHO firmware file on the player in software (tools/echo_full.py): it starts, plays music that is
compared with the files sample by sample, and what goes wrong on purpose ends in the USB rescue mode.

    python3 tools/echo_os_test.py [IMG] [--elf ELF] [--only NAME,...] [--pictures FOLDER]

Needs make cfw-img BOARD=echo first, unicorn (pip), ffmpeg, dosfstools and mtools. Every run checks as well, all the
time: no pin is driven that is an input on the ECHO, nothing is driven before the way back to the rescue mode is set,
nothing is written to the storage below the music, the watchdog is fed, no fault, the stack does not run over, and no
sound block is written to while it is played. It says nothing about speed: arithmetic takes no time here.
"""
import argparse, os, struct, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
KEYS = {"up": 0, "dn": 121, "play": 242, "menu": 365, "back": 488}      # as read from a real ECHO
PART, SONGS = 64, (("01 one.flac", 44100, "s16", 5), ("02 two.flac", 96000, "s32", 2), ("03 three.wav", 48000, "s16", 2))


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


def prepare(d):
    from echo_full import MUSIC, SECTORS
    songs = []
    for name, rate, fmt, secs in SONGS:
        songs.append(os.path.join(d, name))
        run("ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
            "anoisesrc=r=%d:d=%d:a=0.3:seed=7,aformat=channel_layouts=stereo,aecho=0.8:0.7:31:0.5" % (rate, secs),
            "-ac", 2, "-sample_fmt", fmt, "-metadata", "title=Song " + name[:2], songs[-1])
        run("ffmpeg", "-loglevel", "error", "-y", "-i", songs[-1], "-f", "s32le", os.path.join(d, name[:2] + ".raw"))
    disk(os.path.join(d, "music.img"), SECTORS - MUSIC, PART, "Music", songs)
    disk(os.path.join(d, "card.img"), 16 * 2**21, 0, "Rock", songs[:1])


class Test:
    def __init__(self, a):
        import echo_full
        self.a, self.f, self.d, self.lines, self.shots = a, echo_full, a.work, {}, 0
        with open(a.img, "rb") as f:
            self.image = f.read()
        self.new = {}

    def player(self, storage=True, card=False):
        f = self.f
        m = f.Medium(f.SECTORS, os.path.join(self.d, "music.img"), f.MUSIC, f.MUSIC) if storage else None
        if m:
            m.put(f.FW1, self.image)
            m.new.update(self.new)
        self.p = p = f.Player(self.image, self.a.elf, m, self.card() if card else None)
        self.lines = {}
        return p

    def card(self):
        return self.f.Medium(16 * 2**21, os.path.join(self.d, "card.img"))

    def wait(self, ms, until=lambda: False):
        end = self.p.us + ms * 1000
        try:
            self.p.run(lambda: self.p.us >= end or until())
        finally:
            for l in self.p.text().split("\n"):
                self.lines[l] = None

    def press(self, keys):
        """Short presses; +key: held for 1.15 s."""
        for k in keys.split():
            ms, k = (1150, k[1:]) if k[0] == "+" else (90, k)
            if k == "power":
                self.p.inputs[2, 5] = 1
            else:
                self.p.adc[1] = KEYS[k]
            self.wait(ms)
            self.p.inputs[2, 5], self.p.adc[1] = 0, 1023
            self.wait(400)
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
        check(rate == SONGS[n][1], "song %d plays at %d Hz" % (n + 1, rate))
        k = min(len(got), len(want))
        for i in range(0, k, 4096):
            check(got[i:i + 4096] == want[i:i + 4096], "song %d differs at sample %d" % (n + 1, i // 8))
        return len(got) // 8, len(want) // 8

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
        check("underrun" not in self.log(), "an underrun")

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
        self.press("dn menu dn play back")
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
        path = os.path.join(self.d, "after.img")
        run("cp", "--sparse=always", os.path.join(self.d, "music.img"), path)
        with open(path, "r+b") as f:
            for lba, b in self.new.items():
                if lba >= self.f.MUSIC:
                    f.seek((lba - self.f.MUSIC) * 512)
                    f.write(b)
        text = subprocess.run(["mtype", "-i", "%s@@%d" % (path, PART * 512), "::/GILB.TXT"], capture_output=True).stdout
        check(b"shuffle" in text, "the setting is not in GILB.TXT")
        part = os.path.join(self.d, "after.part")
        with open(path, "rb") as f, open(part, "wb") as g:
            f.seek(PART * 512)
            n, zero = 0, bytes(1 << 20)
            while b := f.read(1 << 20):
                if b != zero:
                    g.seek(n)
                    g.write(b)
                n += len(b)
            g.truncate(n)
        r = subprocess.run(["fsck.fat", "-n", part], capture_output=True, text=True)
        check(r.returncode == 0, "fsck.fat: " + r.stdout[-300:])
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

    def bluetooth(self):
        """Bluetooth on and off with a module that never answers, while music plays."""
        self.start()
        self.press("dn play play play play back back back back up up up up play play")
        self.said("bt: power on")
        self.wait(2500)
        self.press("play")
        self.said("bt: power off")
        check(len(self.p.sound) > 0 and self.same(0, self.p.sound[0])[0] > 80000, "the music stopped")


TESTS = ["off_and_on", "music", "keys_at_start", "card_change", "bluetooth", "games", "cable", "hang", "crash",
         "dead_storage"]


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
