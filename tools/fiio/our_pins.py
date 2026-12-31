"""our_pins.py ECHO_OS.IMG rechord_ap.elf WORK OUT.json: every pin of our firmware while a song goes to headphones, on the player in software.
WORK is a folder that tools/echo_os_test.py has filled (--work)."""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import argparse, echo_os_test as T, echo_full as F
class D(T.Test):
    def bt(self):
        self.near, self.music_img = {b"\x10\x20\x30\x40\x50\x60": "Alpha"}, "bt.img"
        self.start(); self.press("up up play play"); self.wait(6000, lambda: "CSEN" in self.p.text())
        self.press("dn play"); self.wait(6000, lambda: "bt: connected to 'Alpha'" in self.p.text()); self.wait(1000)
        self.press("back dn play play play play"); self.wait(2000); T.check(self.plays(), "silent")
        p = self.p; r = {hex(0x50010000 + o): v for o, v in p.regs[F.GRF].items()}
        for page, n in F.GPIO.items(): r[hex(page)], r[hex(page + 4)] = p.out[n], p.dir[n]
        json.dump(r, open(sys.argv[4], "w"))
D(argparse.Namespace(img=sys.argv[1], elf=sys.argv[2], one=None, work=sys.argv[3], pictures=None)).bt()
