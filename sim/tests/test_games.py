#!/usr/bin/env python3
"""The small games in the simulator, at both screen sizes: opened from Home > Games, played, left, and their best
score read back from the disk image.

    make sim BOARD=echo && make sim BOARD=8g && python3 sim/tests/test_games.py [--keep DIR]
"""
import os, re, shutil, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

from test_buttons import ENV, ROOT, SIM, run, script

OPEN = "wait 1300; press BACK; wait 200; press DN*4; press PLAY; wait 500; "
LEAVE = "; press BACK; wait 500; press BACK; wait 500"
# name: (keys after OPEN, log patterns in this order, the game whose score file is checked, its least best score)
CASES = {
    "adder": ("press PLAY; wait 500; shot card.bmp; press PLAY; wait 900; press VOL+; wait 400; press VOL-; wait 700; shot play.bmp",
              ["adder start", r"adder ended \(0\)"], None, 0),
    "rowfall": ("press DN; press PLAY; wait 500; press PLAY; wait 300; press MENU; wait 300; press VOL+; press PLAY; press MENU; wait 300; shot play.bmp",
                ["rowfall start", r"rowfall ended \(0\)"], "ROWFALL", 10),
    "wallop": ("press DN*2; press PLAY; wait 500; press PLAY; wait 300; press PLAY; wait 2500; shot play.bmp",
               ["wallop start", r"wallop ended \(0\)"], "WALLOP", 5),
    "game over, then again": ("press DN; press PLAY; wait 500; press PLAY; wait 300; " + "press MENU; " * 12 + "wait 900; shot over.bmp; press PLAY; wait 400; press MENU; wait 300",
                              ["rowfall start", r"rowfall ended \(0\)"], "ROWFALL", 20),
    "pause and other sides": ("press PLAY; wait 400; press MENU; wait 200; press PLAY; wait 400; press POWER; wait 400; shot pause.bmp",
                              ["adder start", r"adder ended \(0\)"], "ADDER", 0),
    "power held leaves": ("press PLAY; wait 400; press PLAY; wait 300; hold POWER 2300; wait 500; press DN; press PLAY; wait 600",
                          ["adder start", r"adder ended \(0\)", "rowfall start", r"rowfall ended \(0\)"], None, 0),
}


def score(data):
    """(best, sides swapped) from a score file, None when it is not a whole one (sdk/games/kit/kit.c)."""
    if len(data) != 16:
        return None
    magic, best, swap, check = struct.unpack("<4I", data)
    return (best, swap) if magic == 0x31434F53 and \
        check == ((magic ^ best * 0x9E3779B1 & 0xFFFFFFFF ^ swap << 7) + 0x5EED5EED & 0xFFFFFFFF) else None


def case(name, board, work, base, before):
    keys, want, file, least = CASES[name]
    d = os.path.join(work, board + "_" + re.sub(r"\W+", "_", name))
    os.mkdir(d)
    img = os.path.join(d, "i.img")
    shutil.copy(base, img)
    path = "::/GILB/APPS/%s.SCO" % file
    if file and before is not None:              # a damaged file must not stop a game
        with open(os.path.join(d, "old"), "wb") as f:
            f.write(before)
        run(["mmd", "-i", img + "@@1M", "::/GILB", "::/GILB/APPS"])
        run(["mcopy", "-i", img + "@@1M", os.path.join(d, "old"), path])
    down, up = ("VOL+", "VOL-") if board == "echo" else ("VOL-", "VOL+")
    with open(os.path.join(d, "keys"), "w") as f:
        f.write(script(OPEN + keys + LEAVE, down, up))
    r = subprocess.run([SIM + board, "--headless", "--script", "keys", "i.img"], cwd=d, env=ENV, timeout=60,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    bad = ["the simulator ended with %d: %s" % (r.returncode, r.stdout.decode()[-300:])] if r.returncode else []
    get = lambda p: subprocess.run(["mtype", "-i", img + "@@1M", p], env=ENV, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
    log, pos = get("::/ECHOLOG.TXT").decode("utf-8", "replace"), 0
    for w in want:
        m = re.compile("programs: " + w).search(log, pos)
        if not m:
            bad.append("missing (in this order): " + w)
            break
        pos = m.end()
    if file:
        got = score(get(path))
        if got is None or got[0] < least or got[0] > 100000 or got[1] != (name.startswith("pause")):
            bad.append("the score file says %s" % (got,))
    return "%s %s" % (board, name), bad


def main():
    a = sys.argv[1:]
    work = a[1] if a[:1] == ["--keep"] else tempfile.mkdtemp(prefix="games")
    os.makedirs(os.path.join(work, "files", "Empty"), exist_ok=True)
    with open(os.path.join(work, "files", "Empty", "a.txt"), "w") as f:
        f.write("no music\n")
    base = os.path.join(work, "base.img")
    run(["sh", os.path.join(ROOT, "sim", "mkimage.sh"), os.path.join(work, "files"), base])
    old = {"echo": None, "8g": b"\xFF" * 16}     # the first has no score file yet, the second a damaged one
    fails = 0
    with ThreadPoolExecutor(12) as ex:
        for name, bad in ex.map(lambda c: case(c[0], c[1], work, base, old[c[1]]), [(n, b) for b in old for n in CASES]):
            print("%-34s %s" % (name, "ok" if not bad else "FAIL"))
            for b in bad:
                print("    " + b)
            fails += bool(bad)
    if a[:1] != ["--keep"]:
        shutil.rmtree(work)
    if fails:
        sys.exit("%d games: FAILED" % fails)
    print("all %d ok" % (2 * len(CASES)))


if __name__ == "__main__":
    main()
