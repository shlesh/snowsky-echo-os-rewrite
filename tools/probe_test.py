#!/usr/bin/env python3
"""Runs the ECHO's test image (firmware/probe) in echo_emu.py and checks that it cannot do harm.

    python3 tools/probe_test.py build/probe [picture folder]        after make probe BOARD=echo
"""
import os, re, struct, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from echo_emu import Echo, Harm, Reset, W, H   # noqa: E402

KEYS = {"volume -": 0, "volume +": 150, "play": 270, "menu": 360, "return": 516, "none": 1023}
PANEL = [0x11, 0xF0, 0xF0, 0x36, 0x3A, 0xB4, 0xB6, 0xB7, 0xB9, 0xC0, 0xC1, 0xC2, 0xC5, 0xE8, 0xE0, 0xE1, 0xF0, 0xF0,
         0x35, 0x29, 0x21, 0x2A, 0x2B, 0x2C, 0x36]
# the only pins the program may drive: (port, pin) -> the levels it may give them
MAY = {(0, 14): {1}, (0, 15): {0}, (1, 4): {0}, (2, 0): {1}, (2, 2): {0}, (2, 4): {0, 1}, (2, 6): {1}, (2, 7): {0},
       (2, 10): {0}, (2, 11): {0}, (2, 14): {1}, (2, 15): {0, 1}, (2, 16): {0}, (2, 17): {0}}


def need(ok, what):
    if not ok:
        raise SystemExit("probe_test: " + what)


def main(folder, pictures=None):
    elf, img = os.path.join(folder, "probe.elf"), open(os.path.join(folder, "ECHO_TEST.IMG"), "rb").read()
    names = subprocess.run(["arm-none-eabi-nm", elf], check=True, capture_output=True, text=True).stdout
    sym = {n: int(a, 16) & ~1 for a, n in re.findall(r"^(\w+) [tT] (\S+)$", names, re.M)}
    # No storage, USB, sound or Bluetooth code in the image, and none of their addresses.
    bad = [n for n in sym if re.search(r"emmc|sdcard|sd_|usb_(?!cable)|dac_|i2s|bt_(?!early_pins|board_off)|fs_", n)]
    need(not bad, "drivers that must not be here: " + " ".join(bad))
    words = set(struct.unpack("<%dI" % (len(img) // 4), img))      # (the code's address constants are aligned)
    for base in 0x60020000, 0x60030000, 0x60000000, 0x60050000, 0x60070000, 0x40140000:
        need(base not in words, "the address 0x%08X is in the image" % base)
    delays = [a for n, a in sym.items() if re.match(r"delay_us(\.|$)", n)]
    need(delays, "delay_us is not in the program")

    def shot(e, name):
        if pictures:
            with open(os.path.join(pictures, name + ".png"), "wb") as f:
                f.write(e.picture())

    def wait(e, ms):
        end = e.us + ms * 1000
        e.run(lambda: e.us >= end)

    def pins(e):
        for us, port, n, level in e.log:
            need(level is not None and level in MAY.get((port, n), ()),
                 "GPIO%d.%d becomes %s after %d ms" % (port, n, level, us // 1000))

    # 1. The start: nothing but the allowed pins, the panel's commands in order, the light only over a picture.
    e = Echo(img, delays)
    wait(e, 3000)
    pins(e)
    need([c for c, _, _ in e.cmds][:len(PANEL)] == PANEL, "the panel's start commands are " + " ".join("%02X" % c for c, _, _ in e.cmds[:30]))
    need(e.cmds[1][2] - e.cmds[0][2] >= 120_000, "less than 120 ms after sleep-out")
    need(e.cmds[24][1] == [0x68] and e.outside == 0, "%d pixels outside the picture" % e.outside)
    light = [us for us, p, n, level in e.log if (p, n, level) == (2, 4, 1)]
    need(light and light[0] > e.cmds[25][2], "the light comes on before the picture")
    need(e.level(2, 6) == 1 and e.level(2, 0) == 1 and e.level(0, 14) == 1, "power hold or supply pins")
    shot(e, "1-pins")

    # 2. Each button is named, and Menu goes round the three pages.
    first = bytes(e.frame)
    seen = set()
    for k in "volume -", "volume +", "play", "none":
        e.adc[1] = KEYS[k]
        wait(e, 300)
        seen.add(bytes(e.frame))
    need(len(seen) == 4, "two buttons look the same")
    e.inputs[2, 8] = 1
    wait(e, 300)
    need(bytes(e.frame) != first, "a changing socket pin is not shown")
    shot(e, "2-socket")
    for name in "3-screen", "4-chip", "5-pins":
        e.adc[1] = KEYS["menu"]
        wait(e, 1500)
        e.adc[1] = KEYS["none"]
        wait(e, 1500)
        shot(e, name)
        if name == "3-screen":               # the white line on all four edges
            row = lambda y: e.frame[y * W * 2:(y + 1) * W * 2]
            need(row(0) == row(H - 1) == b"\xFF" * W * 2 and
                 all(row(y)[:2] == row(y)[-2:] == b"\xFF\xFF" for y in range(H)), "the frame is not on the edges")
    need(e.outside == 0, "pixels outside the picture")
    pins(e)

    # 3. The ways back: Return for three seconds; ten minutes without a button.
    for key, least, most in ("return", 3_000_000, 5_000_000), ("none", 600_000_000, 900_000_000):
        e = Echo(img, delays)
        wait(e, 3000)
        e.adc[1], at = KEYS[key], e.us
        try:
            wait(e, 1_000_000)
        except Reset as r:
            need(r.rescue, key + ": reset without the marks for the rescue mode")
        else:
            need(False, key + ": no way back")
        need(least <= e.us - at + 3_000_000 and e.us - at <= most, "%s: back after %d ms" % (key, (e.us - at) // 1000))
        need(e.level(2, 4) is None, "the light stays on")

    # 4. The marks and the watchdog come before the first pin moves, so a hang anywhere ends in the rescue mode.
    e = Echo(img, delays)
    e.run(lambda: e.fed is not None)
    need(e.regs[0x50020000].get(0x4C) == 0x18AF and not e.log, "pins move before the way back is set")

    # 5. The checks themselves notice harm.
    e = Echo(img, delays)
    for what, args in (("an input driven", (0x50030000, 4, 1 << 9)), ("a GPIO interrupt register", (0x40160000, 0x30, 1))):
        try:
            e.check(*args)
        except Harm:
            continue
        need(False, what + " was let through")
    print("probe_test: the test image starts, draws, reads the buttons and always finds its way back")


if __name__ == "__main__":
    main(*sys.argv[1:])
