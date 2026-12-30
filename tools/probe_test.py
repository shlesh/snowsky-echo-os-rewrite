#!/usr/bin/env python3
"""Runs the ECHO's test image (firmware/probe) in echo_emu.py and checks that it cannot do harm.

    python3 tools/probe_test.py build/probe [picture folder]        after make probe BOARD=echo
"""
import concurrent.futures, os, re, struct, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from echo_emu import Echo, Harm, Reset, W, H   # noqa: E402

KEYS = {"volume -": 0, "volume +": 150, "play": 270, "menu": 360, "return": 516, "none": 1023}
PANEL = [0x11, 0xF0, 0xF0, 0x36, 0x3A, 0xB4, 0xB6, 0xB7, 0xB9, 0xC0, 0xC1, 0xC2, 0xC5, 0xE8, 0xE0, 0xE1, 0xF0, 0xF0,
         0x35, 0x29, 0x21, 0x2A, 0x2B, 0x2C]
# the only pins the program may drive: (port, pin) -> the levels it may give them
MAY = {(0, 14): {1}, (0, 15): {0}, (1, 4): {0}, (2, 0): {1}, (2, 2): {0}, (2, 4): {0, 1}, (2, 6): {1}, (2, 7): {0},
       (2, 10): {0}, (2, 11): {0}, (2, 14): {1}, (2, 15): {0, 1}, (2, 16): {0}, (2, 17): {0}}


def need(ok, what):
    if not ok:
        raise SystemExit("probe_test: " + what)


class Run(Echo):
    """An ECHO that has just been switched on with the image, and hands on its buttons."""
    pictures = None

    def wait(self, ms):
        end = self.us + ms * 1000
        self.run(lambda: self.us >= end)

    def press(self, k, ms, after=300):
        """k held for ms, then let go; returns the picture while it was down."""
        if k == "power":
            self.inputs[2, 5] = 1
        else:
            self.adc[1] = KEYS[k]
        self.wait(ms)
        down = bytes(self.frame)
        self.adc[1], self.inputs[2, 5] = KEYS["none"], 0
        self.wait(after)
        return down

    def shot(self, name):
        if self.pictures:
            with open(os.path.join(self.pictures, name + ".png"), "wb") as f:
                f.write(self.picture())

    def pins(self):
        for us, port, n, level, _ in self.log:
            need(level is not None and level in MAY.get((port, n), ()),
                 "GPIO%d.%d becomes %s after %d ms" % (port, n, level, us // 1000))


def parts(elf, img):
    """No storage, USB, sound or Bluetooth code in the image, and none of their addresses."""
    names = subprocess.run(["arm-none-eabi-nm", elf], check=True, capture_output=True, text=True).stdout
    sym = {n: int(a, 16) & ~1 for a, n in re.findall(r"^(\w+) [tT] (\S+)$", names, re.M)}
    bad = [n for n in sym if re.search(r"emmc|sdcard|sd_|usb_(?!cable)|dac_|i2s|bt_(?!early_pins|board_off)|fs_", n)]
    need(not bad, "drivers that must not be here: " + " ".join(bad))
    words = set(struct.unpack("<%dI" % (len(img) // 4), img))      # (the code's address constants are aligned)
    for base in 0x60020000, 0x60030000, 0x60000000, 0x60050000, 0x60070000, 0x40140000:
        need(base not in words, "the address 0x%08X is in the image" % base)
    delays = [a for n, a in sym.items() if re.match(r"delay_us(\.|$)", n)]
    need(delays, "delay_us is not in the program")
    return delays


def start(e):
    """Nothing but the allowed pins, the panel's commands in order, the light only over a whole picture."""
    e.wait(3000)
    e.pins()
    need([c for c, _, _ in e.cmds][:len(PANEL)] == PANEL,
         "the panel's start commands are " + " ".join("%02X" % c for c, _, _ in e.cmds[:30]))
    need(e.cmds[1][2] - e.cmds[0][2] >= 120_000, "less than 120 ms after sleep-out")
    need(e.direction() == 0x28, "the picture is turned (36 %02X)" % e.direction())
    need(e.outside == 0, "%d pixels outside the picture" % e.outside)
    light = [drawn for _, p, n, level, drawn in e.log if (p, n, level) == (2, 4, 1)]
    need(light and light[0] >= W * H, "the light comes on before the picture")    # (drawing takes no time here)
    need(e.level(2, 6) == 1 and e.level(2, 0) == 1 and e.level(0, 14) == 1, "power hold or supply pins")
    e.shot("1-start")


def buttons(e):
    """Each button is shown in the order it was pressed; a socket's change is shown; no false presses."""
    e.wait(1500)
    first = bytes(e.frame)
    seen = {e.press(k, 150) for k in ("power", "volume +", "volume -", "play", "menu", "return")}
    need(len(seen) == 6, "two buttons look the same")
    before = bytes(e.frame)
    need(before != first, "the buttons pressed are not shown")
    for v in 700, 420, 190, 700:             # voltages between two buttons
        e.adc[1] = v
        e.wait(60)
    e.adc[1] = KEYS["none"]
    e.wait(300)
    need(bytes(e.frame) == before, "a reading between two buttons counts as a press")
    e.inputs[2, 8] = 1
    now = bytes(e.frame)
    e.inputs[0, 11] ^= 1
    e.wait(300)
    need(bytes(e.frame) != now, "a card going in or out is not shown")
    e.wait(300)
    need(bytes(e.frame) != before, "a changing socket pin is not shown")
    e.shot("2-buttons")
    e.pins()


def pages(e):
    """Holding Menu goes round the three pages."""
    e.wait(1500)
    seen = set()
    for name in "3-screen", "4-chip", "5-again":
        e.press("menu", 2500)
        seen.add(bytes(e.frame))
        e.shot(name)
        if name == "3-screen":               # the white line on all four edges
            row = lambda y: e.frame[y * W * 2:(y + 1) * W * 2]
            need(row(0) == row(H - 1) == b"\xFF" * W * 2 and
                 all(row(y)[:2] == row(y)[-2:] == b"\xFF\xFF" for y in range(H)), "the frame is not on the edges")
    need(len(seen) == 3, "Menu does not go round three pages")
    need(e.outside == 0, "pixels outside the picture")
    e.pins()


def back(e, page, key, least, most):
    """The way back: into the rescue mode, the light off first."""
    e.wait(1500)
    for _ in range(page):
        e.press("menu", 2500)
    e.adc[1], at = KEYS[key], e.us
    try:
        e.wait(1_000_000)
    except Reset as r:
        need(r.rescue, key + ": reset without the marks for the rescue mode")
    else:
        need(False, key + ": no way back")
    need(least <= e.us - at <= most, "%s: back after %d ms" % (key, (e.us - at) // 1000))
    need([x[3] for x in e.log if x[1:3] == (2, 4)][-2:] == [0, None], "the light stays on")


def harm(e):
    """The checks themselves notice harm."""
    for what, do in {
        "an input driven": lambda: e.check(0x50030000, 4, 1 << 9),
        "a GPIO interrupt register": lambda: e.check(0x40160000, 0x30, 1),
        "the watchdog first": lambda: e.check(0x40120000, 0, 0x17),
        "a pin first": lambda: e.gpio(2, 4, 1 << 4),
    }.items():
        try:
            do()
        except Harm:
            continue
        need(False, what + " was let through")


JOBS = [(start,), (buttons,), (pages,), (harm,), (back, 0, "none", 280_000_000, 900_000_000)] + \
       [(back, page, "return", 1_400_000, 2_500_000) for page in range(3)]


def job(i, img, delays, pictures):
    Run.pictures = pictures
    try:
        JOBS[i][0](Run(img, delays), *JOBS[i][1:])
    except (Harm, Reset) as e:
        return "probe_test: %s: %s" % (JOBS[i][0].__name__, e)
    except SystemExit as e:
        return str(e)


def main(folder, pictures=None):
    with open(os.path.join(folder, "ECHO_TEST.IMG"), "rb") as f:
        img = f.read()
    delays = parts(os.path.join(folder, "probe.elf"), img)
    with concurrent.futures.ProcessPoolExecutor() as pool:
        runs = [pool.submit(job, i, img, delays, pictures) for i in range(len(JOBS))]
        bad = [r.result() for r in runs if r.result()]
    if bad:
        raise SystemExit("\n".join(bad))
    print("probe_test: the test image starts, draws, reads the buttons and always finds its way back")


if __name__ == "__main__":
    main(*sys.argv[1:])
