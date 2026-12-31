#!/usr/bin/env python3
"""Settings > Buttons, checked in the simulator: presses keys and reads what the firmware logged.

    make sim BOARD=echo && make sim BOARD=8g && python3 sim/tests/test_buttons.py [--keep DIR] [case ...]

Each case gets its own copy of a small music image, all run at once (about half a minute). They run in real time, so on
a busy computer one can come too late: what failed runs once more, two at a time, and that counts. Needs what
sim/mkimage.sh needs, and ffmpeg.
"""
import os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SIM = os.path.join(os.environ.get("SIM_DIR", os.path.join(ROOT, "build", "sim")), "rechord_sim_")
ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy", MTOOLS_SKIP_CHECK="1")

# Home > Folders > the storage > the folder > the second song (moving down is VOL+ on the ECHO)
START = "wait 1300; press BACK; wait 200; press PLAY; wait 400; press PLAY; wait 500; press PLAY; wait 500; press {down}; wait 100; press PLAY; wait 1100"
PAUSED_SAVE = "wait 400; press PLAY; wait 6200"            # paused: the volume is saved after 5 s
# buttons= letters: a nothing, b louder, c quieter, d next, e previous, f play, g Now Playing / library,
# h options, i home, j back, k view, l favourite, m play mode, n theme, o screen off, p lock, z the list's own
GILB = "bbccfddeghkighiz"

B = r"ui: button: "
# name: (board, settings, keys after START, patterns in this order, patterns that must not be there, saved lines)
CASES = {
    "volume tap": ("echo", "", "press VOL+; wait 400; press VOL+;" + PAUSED_SAVE, [], [B], ["volume=-38"]),
    "volume hold is previous": ("echo", "", "hold VOL+ 700;" + PAUSED_SAVE, [B + "Previous track"], [B + "Next"], ["volume=-40"]),
    "volume hold is next": ("echo", "", "hold VOL- 700;" + PAUSED_SAVE, [B + "Next track", "audio: 03"], [B + "Prev"], ["volume=-40"]),
    "seek stays": ("echo", "", "press VOL+; hold VOL+ 1200;" + PAUSED_SAVE, ["ui: seek forward", "ui: seek to"], [B + "Prev"], ["volume=-40"]),
    "play twice and 3 times": ("echo", "", "press PLAY; press PLAY; wait 1200; press PLAY; press PLAY; press PLAY; wait 1200",
                               [B + "Next track", "audio: 03", B + "Previous track"], [], []),
    "play hold is view": ("echo", "", "hold PLAY 700; wait 500", [B + "Cover / lyrics"], [B + "Next"], []),
    "options change things": ("echo", "", "press MENU; wait 400; press UP; press PLAY; wait 300; press UP; press UP; press PLAY; "
                              "wait 300; press UP; press PLAY; wait 300; press DOWN; press DOWN; press DOWN; press DOWN; "
                              "press DOWN; wait 200; press PLAY; wait 400; press MENU; wait 400",
                              [B + "Options", B + "Play mode", "Shuffle", B + "Sleep timer", "Off in 15", B + "Next theme",
                               "Theme: ", B + "Lock keys", "Keys locked"], [], []),
    "menu opens and closes options": ("echo", "", "press MENU; wait 400; press MENU; wait 400; hold MENU 700; wait 500",
                                      [B + "Options", "ui: open options", B + "Back", B + "Favourite", "Added to Fav"], [], []),
    "return, then in the menus": ("echo", "", "press BACK; wait 400; hold BACK 700; wait 400; hold BACK 700; wait 400; press BACK; wait 300; press MENU; wait 400; press MENU; wait 400; hold BACK 700; wait 400",
                                  [B + "Back", B + "Now Playing", "ui: open player", B + "Home", B + "Options", B + "Back", B + "Now Playing", "ui: open player"], [], []),
    "volume can still ramp": ("echo", "buttons=" + GILB, "hold VOL+ 1500;" + PAUSED_SAVE, [], [B], [r"volume=-(2\d)$"]),
    "press next, hold louder": ("echo", "buttons=dbcc", "press VOL+; wait 1000; hold VOL+ 900;" + PAUSED_SAVE,
                                [B + "Next track"], [B + "Next track.*" + B + "Next track"], [r"volume=-3[2-7]$"]),
    "let go before a long hold": ("echo", "buttons=da\nhold=long", "hold VOL+ 560; wait 800", [B + "Next track"], [], []),
    "short hold": ("echo", "hold=short", "hold MENU 400; wait 400", [B + "Favourite"], [B + "Options"], []),
    "long hold": ("echo", "hold=long", "hold MENU 560; wait 400", [B + "Options"], [B + "Favourite"], []),
    "nothing assigned: return leaves": ("echo", "buttons=aaaaaaaaaaaaaaaa", "press VOL+; hold MENU 700; press BACK; wait 400; press MENU; wait 300; press BACK; wait 300",
                                        [B + "Nothing", B + "Back", B + "Nothing", "key BACK.tap on browser"], [B + "Options"], []),
    "play twice is favourite": ("echo", "buttons=bbccfdlk", "press PLAY; press PLAY; wait 1200", [B + "Favourite", "Added to Fav"], [], []),
    "screen off": ("echo", "", "press POWER; wait 500; hold VOL- 700; wait 900; press PLAY; press PLAY; wait 1200; hold PLAY 700; wait 300; press MENU; wait 400; press MENU; wait 400",
                   ["power: screen off", B + "Next track", B + "Next track", B + "Cover", "power: screen on", B + "Options"], ["ui: open lyrics"], []),
    "theme, mode, screen, lock": ("echo", "buttons=bbccfilknmpo", "press MENU; wait 300; hold MENU 700; wait 300; hold BACK 700; wait 500; press POWER; wait 500; press BACK; wait 300; press PLAY; wait 300; shot lock.bmp; wait 5500",
                                  [B + "Next theme", "Theme: Classic", B + "Play mode", "Play mode: Shuffle", B + "Screen off", B + "Lock keys", "Keys locked"], [], ["theme=Classic", "play=shuffle"]),
    "bad settings": ("echo", "buttons=!Z~zq{\nhold=x\nscroll=9", "press MENU; wait 400; press MENU; wait 400", [B + "Options", B + "Back"], [], []),
    "volume in the menus": ("echo", "buttons=bbccfkdehljigicc", "press BACK; wait 400; hold MENU 700; wait 400; press BACK; wait 400",
                            [B + "Back", B + "Home"], [], []),
    "swapped volume keys": ("echo", "volume_up=vol-", "press VOL-; wait 400; press VOL-;" + PAUSED_SAVE, [], [B], ["volume=-38"]),
    "Echo Mini as before": ("8g", "", "hold PLAY 700; wait 900; press BACK; wait 400; hold MENU 700; wait 400; press BACK; wait 400; press MENU; wait 400; press MENU; wait 400; hold BACK 700; wait 400",
                            [B + "Next track", "audio: 03", B + "Cover", B + "Options", B + "Now Playing", B + "Now Playing", B + "Home"], [], []),
    "Echo Mini volume": ("8g", "", "hold VOL+ 1500;" + PAUSED_SAVE, [], [B], [r"volume=-(2\d)$"]),
    # the settings pages themselves: Settings > Buttons > While playing > MENU hold: Favourite -> Play mode
    "changed on the player": ("echo", None, "wait 1300; press BACK; wait 200; press DN*5; press PLAY; wait 400; shot settings.bmp; press DN*2; press PLAY; wait 400; shot buttons.bmp; press PLAY; wait 400; shot playing.bmp; press DN*9; wait 200; shot row.bmp; press PLAY; wait 400; shot choice.bmp; press DN; press PLAY; wait 400; shot changed.bmp; wait 5500",
                              ["ui: row Buttons", "ui: row While playing", "ui: row MENU hold"], [], ["buttons=becdfkdehmjihigzbb$"]),
}


def run(cmd, **k):
    return subprocess.run(cmd, check=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=ENV, **k)


def script(text, down, up):
    out = []
    for s in text.replace("{down}", down).split(";"):
        s = s.strip()
        m = re.fullmatch(r"press (DN|UP1)(?:\*(\d+))?", s)
        if m:
            out += ["press " + (down if m[1] == "DN" else up), "wait 120"] * int(m[2] or 1)
        elif s:
            out.append(s)
    return "\n".join(out + ["quit", ""])


def case(name, work, base, again=""):
    board, cfg, keys, want, never, saved = CASES[name]
    d = os.path.join(work, re.sub(r"\W+", "_", name) + again)
    os.mkdir(d)
    img = os.path.join(d, "i.img")
    shutil.copy(base, img)
    down, up = ("VOL+", "VOL-") if board == "echo" else ("VOL-", "VOL+")
    if cfg:
        with open(os.path.join(d, "GILB.TXT"), "w") as f:
            f.write(cfg + "\n")
        run(["mcopy", "-i", img + "@@1M", os.path.join(d, "GILB.TXT"), "::/GILB.TXT"])
    with open(os.path.join(d, "keys"), "w") as f:
        f.write(script(keys if cfg is None else START + "; " + keys, down, up))
    bad = []
    r = subprocess.run([SIM + board, "--headless", "--script", "keys", "i.img"], cwd=d, env=ENV, timeout=60,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode:
        bad.append("the simulator ended with %d: %s" % (r.returncode, r.stdout.decode()[-300:]))
    files = {}
    for n in ("ECHOLOG.TXT", "GILB.TXT"):
        p = subprocess.run(["mtype", "-i", img + "@@1M", "::/" + n], env=ENV, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        files[n] = p.stdout.decode("utf-8", "replace")
        with open(os.path.join(d, n), "w") as f:
            f.write(files[n])
    log = files["ECHOLOG.TXT"]
    at = log.find("ui: open player")            # (what START did does not count)
    log = log[at + 1:] if cfg is not None else log
    if cfg is not None and at < 0:
        bad.append("Now Playing never opened")
    pos = 0
    for w in want:
        m = re.compile(w).search(log, pos)
        if not m:
            bad.append("missing (in this order): " + w)
            break
        pos = m.end()
    bad += ["should not be there: " + w for w in never if re.search(w, log, re.S)]
    bad += ["not saved: " + w for w in saved if not re.search("^" + w, files["GILB.TXT"], re.M)]
    return name, bad


def main():
    a = sys.argv[1:]
    keep = a[a.index("--keep") + 1] if "--keep" in a else None
    names = [n for n in a if n in CASES] or list(CASES)
    work = keep or tempfile.mkdtemp(prefix="buttons")
    os.makedirs(work, exist_ok=True)
    music = os.path.join(work, "music", "Tones")
    os.makedirs(music)
    for i in range(1, 5):
        run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "sine=%d:d=60" % (200 * i), "-metadata", "title=Tone %d" % i,
             "-metadata", "artist=Test", "-metadata", "album=Tones", "-metadata", "track=%d" % i,
             os.path.join(music, "%02d Tone.flac" % i)])
    base = os.path.join(work, "base.img")
    run(["sh", os.path.join(ROOT, "sim", "mkimage.sh"), os.path.join(work, "music"), base])
    fails = 0
    with ThreadPoolExecutor(23) as ex:
        done = list(ex.map(lambda n: case(n, work, base), names))
    late = [n for n, bad in done if bad]
    if late:
        print("once more: " + ", ".join(late))
        with ThreadPoolExecutor(2) as ex:
            done = [d for d in done if not d[1]] + list(ex.map(lambda n: case(n, work, base, "_2"), late))
    for name, bad in done:
        print("%-34s %s" % (name, "ok" if not bad else "FAIL"))
        for b in bad:
            print("    " + b)
        fails += bool(bad)
    print("test_buttons: %d cases, %d failures" % (len(names), fails))
    if not keep:
        shutil.rmtree(work)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
