#!/usr/bin/env python3
"""Checks theme and layout files for the SNOWSKY ECHO (docs/MAKE_A_LOOK.md).

    python tools/theme_check.py FILE.txt [more files]     every problem with its line; exit code 1 when there is one
    python tools/theme_check.py --test                    the tool's own test

The player skips a line it does not understand, without a word. This says which lines those are, and also what is outside the
screen, what is hard to read, and why a live spectrum would stay dark. It needs nothing but Python 3.
"""
import os
import re
import sys

W, H, BAND = 480, 222, 190                    # the screen; the rows from BAND on: the volume's while it shows
KINDS = {"text": 3, "cover": 3, "box": 4, "frame": 4, "bar": 4, "badge": 2, "mark": 2, "label": 3, "value": 3, "chev": 2,
         "select": 4, "scroll": 1, "part": 0, "title": 0, "icon": 2}      # and how many numbers each needs
NP = {"title", "artist", "album", "year", "queue", "elapsed", "remaining", "total", "kbps", "facts", "next", "codec", "format"}
SECTIONS = {                                  # [name]: (most elements, its fields)
    "np": (32, NP), "list": (12, set()), "header": (12, set()),
    "question": (16, {"line1", "line2"}), "slider": (16, {"label", "value", "min", "max", "note", "restore"}),
    "info": (16, {"label", "value"}), "lyrics": (16, {"song", "lyric", "nolyrics"}),
    "next": (16, {"title", "artist", "album", "audio", "mode", "upnext", "upnum", "endqueue"}),
    "spectrum": (16, {"title", "artist", "album"}), "eq": (16, {"band"}), "rename": (16, {"entry", "letter", "hint"}),
    "idle": (16, {"clock", "date", "battery", "song", "title", "artist"})}
BARS = {"np": {"progress", "volume", "spectrum"}, "slider": {"level"}, "idle": {"level"}, "spectrum": {"spectrum"}, "eq": {"eq"}}
FONTS = {"s8": (8, 2), "b13": (12, 4), "m13": (12, 4), "t17": (15, 5), "d28": (22, 1), "px": (12, 4)}   # ink above, below
ROLES = ("text text_dim text_off accent on_accent background surface divider sel_bg sel_text bar_fill bar_track badge_bg "
         "badge_text hires danger success warn value scroll panel tone").split()
ICONS = "note letter queue spectrum clock bt speaker headphones pause play usb moon library home".split()
PARTS = "battery percent clock volume output lock play".split()
COLOURS = ("background surface text text_dim accent danger success header_bg divider text_off on_accent sel_bg sel_text value "
           "keybar_bg key_text key_hold key_press bar_track bar_fill badge_bg badge_text hires warn scroll background2 header_bg2 "
           "sel_bg2 sel_line glass ink highlight bg ok").split()
OTHER = {"sel_style": ("flat", "gradient", "outline")}
IGNORED = {"name", "spacing", "radius", "font_id"}
BUILT_IN = ("Cyberpunk,Classic,Paper,Night,Contrast,Pink,Synthwave,Outrun,Nebula,Ghost Wire,Matrix,Terminal,Ocean,Fjord,Forest,"
            "Ember,Crimson,Gold,Espresso,Graphite,Black,Lavender,Mint,Sakura,Sky,Sand").split(",")
BUILT_IN_RETRO = "LCD,Amber,Green LCD,Mono".split(",")
ROLE, FONT, INT = ROLES, list(FONTS), None
OPTIONS = {                                   # what each option takes: a list, or a number
    "field": None, "kind": None, "text": "words", "font": FONT, "align": ["l", "c", "r"], "color": ROLE, "track": ROLE,
    "on": ROLE, "off": ROLE, "back": ROLE, "wrap": ["2"], "up": INT, "grow": INT, "pitch": INT, "labels": INT, "at": INT,
    "wide": ["alt"], "stretch": ["1"], "caps": ["1"], "flow": ["1"], "tint": ["1"], "pause": ["1"], "noart": ["hue", "solid"],
    "alt": FONT, "style": ["outline", "text", "dots", "steps", "line", "fill"], "np": ["volume"], "x": INT, "y": INT, "ix": INT,
    "iy": INT, "count": INT, "toast": INT, "seg": r"\d+x\d+x\d+", "name": ICONS, "ticks": ["1"], "gap": INT, "numx": INT,
    "numw": INT, "numy": INT, "bold": FONT, "numfont": FONT, "icons": ["0"], "take": INT, "after": INT, "max": INT,
    "hires": ["1"]}
USED = {                                      # the options that do something, by kind
    "text": "field text font align color wrap up grow pitch at wide stretch caps flow alt seg track", "cover": "tint noart pause color",
    "box": "color style field at stretch", "frame": "color", "bar": "kind style color track tint off back ticks labels font field",
    "badge": "field style hires color flow", "mark": "color on numx numw numy numfont icons", "label": "font bold after color on",
    "value": "font gap max color on", "chev": "take style color font on", "select": "color style", "scroll": "style",
    "part": "gap font y color alt", "title": "font y alt on np x ix iy count toast color", "icon": "name color"}


class Element:
    def __init__(self, line, kind, nums, opts):
        self.line, self.kind, self.n, self.o = line, kind, nums, opts

    def box(self, grow=0):
        """What it may cover: left, top, right, bottom."""
        x, y, n = max(self.n[0], 0), self.n[1], self.n
        if self.kind == "text":
            up, down = FONTS[self.o.get("font", "b13")]
            if "seg" in self.o:
                up, down = int(self.o["seg"].split("x")[1]), 0
            more = 20 if "wrap" in self.o else grow if "flow" in self.o else 0
            return x, y - up, x + n[2], y + down + more
        if self.kind == "badge":
            return (x, y, W if self.n[0] < 0 else x + 60, y + 11 + (grow if "flow" in self.o else 0))
        if self.kind == "icon":
            return x, y, x + 14, y + 14
        if self.kind == "cover":
            return x, y, x + n[2], y + n[2]
        return x, y, x + n[2], y + n[3]


def meet(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def colour(v):
    v = v.strip()
    if re.fullmatch(r"#[0-9a-fA-F]{6}", v):
        return tuple(int(v[i:i + 2], 16) for i in (1, 3, 5))
    if re.fullmatch(r"0[xX][0-9a-fA-F]+|\d+", v) and int(v, 0) < 65536:
        n = int(v, 0)
        return (n >> 11) * 255 // 31, (n >> 5 & 63) * 255 // 63, (n & 31) * 255 // 31
    return None


def contrast(a, b):
    def light(c):
        r, g, b = (x / 255 / 12.92 if x <= 10 else ((x / 255 + 0.055) / 1.055) ** 2.4 for x in c)
        return 0.2126 * r + 0.7152 * g + 0.0722 * b
    a, b = sorted((light(a), light(b)), reverse=True)
    return (a + 0.05) / (b + 0.05)


def check_theme(keys, say, name):
    c = {}
    for line, k, v in keys:
        k = {"bg": "background", "ok": "success"}.get(k, k)
        if k in IGNORED:
            say(line, "%s= changes nothing%s" % (k, ": the file's own name is the theme's" if k == "name" else ""))
        elif k in OTHER:
            if v not in OTHER[k]:
                say(line, "%s= can be %s" % (k, ", ".join(OTHER[k])))
        elif k not in COLOURS:
            say(line, "unknown colour name: %s" % k)
        elif colour(v) is None:
            say(line, "%s= is not a colour: write #RRGGBB, and no comment after it" % k)
        else:
            c[k] = colour(v)
    if not keys:
        return
    retro = "glass" in c or "ink" in c
    pairs = [("ink", "glass", 4.5)] if retro else [
        ("text", "background", 4.5), ("text", "surface", 4.5), ("text_dim", "background", 3), ("accent", "background", 3),
        ("on_accent", "accent", 3), ("sel_text", "sel_bg", 3), ("value", "background", 3), ("text", "background2", 4.5),
        ("text", "header_bg", 4.5), ("badge_text", "badge_bg", 3)]
    for a, b, least in pairs:
        if a in c and b in c and contrast(c[a], c[b]) < least:
            say(0, "%s on %s is hard to read: contrast %.1f, at least %.1f is good" % (a, b, contrast(c[a], c[b]), least))
    if not retro:
        for k in "background surface text text_dim accent on_accent sel_bg sel_text value divider".split():
            if k not in c:
                say(0, "%s= is missing: it stays as in the theme Classic, which may not match" % k)
    if name.lower() in [n.lower() for n in (BUILT_IN_RETRO if retro else BUILT_IN)]:
        say(0, "the player has a theme named %s already and shows that one: give the file another name" % name)
    if len(name) > 23:
        say(0, "the file's name is too long: at most 23 letters before .txt")


def parse(text, say):
    keys, sections, sec = [], {}, None
    for i, line in enumerate(text.splitlines(), 1):
        if len(line) > 158:
            say(i, "longer than 158 letters: the rest is lost")
        s = line.strip()
        if not s or s[0] in "#;":
            continue
        if line[0] == "[":
            m = re.match(r"\[(\w+)\]", line)
            sec = m and m.group(1)
            if sec not in SECTIONS:
                say(i, "unknown screen: %s (there are %s)" % (s, " ".join("[%s]" % k for k in SECTIONS)))
                sec = "?"
            elif sec in sections:
                say(i, "[%s] is there twice: only the last one counts" % sec)
            sections[sec] = []
            continue
        if sec is None:
            k, eq, v = s.partition("=")
            if not eq:
                say(i, "not name=colour, and no [screen] before it")
            else:
                keys.append((i, k.strip().lower(), v.strip()))
            continue
        if sec == "?":
            continue
        s = re.sub(r'\s#(?=[^"]*$).*', "", line).strip() if not re.search(r'"[^"]*#', line) else s
        word = s.split()[0]
        if word in ("row", "height"):
            n = re.fullmatch(r"\w+\s+(\d+)", s)
            lo, hi = {"row": (25, 42) if sec == "list" else (10, 60), "height": (20, 32)}[word]
            if (sec, word) not in (("list", "row"), ("info", "row"), ("header", "height")):
                say(i, "%s has no meaning in [%s]" % (word, sec))
            elif not n or not lo <= int(n.group(1)) <= hi:
                say(i, "%s is a number from %d to %d" % (word, lo, hi))
            else:
                sections[sec].append(Element(i, word, [int(n.group(1))], {}))
            continue
        e = element(i, sec, s, say)
        if e:
            sections[sec].append(e)
    return keys, sections


def element(i, sec, s, say):
    kind = s.split()[0]
    fits = {"list": "mark label value chev select scroll box frame", "header": "part title box frame",
            "np": "text cover box frame bar badge icon"}.get(sec, "text box frame bar icon").split()
    if kind not in KINDS:
        say(i, "unknown element: %s" % kind)
        return None
    if kind not in fits:
        say(i, "%s has no meaning in [%s]: it takes %s" % (kind, sec, ", ".join(fits)))
        return None
    rest, nums, opts = s[len(kind):], [], {}
    for m in re.finditer(r'(\w+)=("[^"]*"?|\S*)|(\S+)', rest):
        k, v, word = m.groups()
        if word is not None:
            if re.fullmatch(r"-?\d+", word) and len(nums) < KINDS[kind]:
                nums.append(int(word))
            elif kind == "part" and not opts and "part" not in opts and word in PARTS:
                opts["part"] = word
            else:
                say(i, "not understood: %s" % word)
            continue
        takes = OPTIONS.get(k, "?")
        if takes == "?" or k not in USED[kind].split():
            say(i, "%s= does nothing for %s" % (k, kind))
            continue
        ok = True
        if k in ("field", "kind"):
            names = BARS.get(sec, set()) if kind == "bar" else {"codec", "format"} if kind == "badge" else SECTIONS[sec][1]
            if ok := v in names:
                pass
            else:
                say(i, "%s=%s is not in [%s]: it has %s" % (k, v, sec, ", ".join(sorted(names)) or "none"))
        elif takes == "words":
            v = v.strip('"')
        elif takes is INT:
            ok = re.fullmatch(r"-?\d+", v) or (k == "toast" and v == "dialog")
        elif isinstance(takes, str):
            ok = re.fullmatch(takes, v)
        else:
            ok = v in takes
        if not ok and k not in ("field", "kind"):
            say(i, "%s=%s: it takes %s" % (k, v, "a number" if takes is INT else takes if isinstance(takes, str) else " ".join(takes)))
        if ok:
            opts[k] = v
    if len(nums) < KINDS[kind]:
        say(i, "%s needs %d numbers and has %d: the line is skipped" % (kind, KINDS[kind], len(nums)))
        return None
    if kind == "part" and "part" not in opts:
        say(i, "part needs one of %s" % " ".join(PARTS))
        return None
    if kind in ("text", "badge") and "field" not in opts and "text" not in opts:
        say(i, "%s needs field=%s" % (kind, "" if kind == "badge" else ' or text="..."'))
    if "seg" in opts and any(a > b for a, b in zip(map(int, opts["seg"].split("x")), (63, 63, 15))):
        say(i, "seg= is at most 63x63x15")
    return Element(i, kind, nums, opts)


def check_layout(sections, say):
    for sec, els in sections.items():
        most = SECTIONS.get(sec, (99,))[0]
        real = [e for e in els if e.kind not in ("row", "height")]
        for e in real[most:]:
            say(e.line, "[%s] has room for %d elements: this one is left out" % (sec, most))
        row = next((e.n[0] for e in els if e.kind == "row"), 21)
        for e in real:
            if e.kind in ("part", "title", "scroll", "mark", "chev"):
                continue
            x, y, r, b = (e.n[0], e.n[1] - 8, e.n[0] + e.n[2], e.n[1] + 2) if e.kind in ("label", "value") else e.box()
            high = row if sec == "list" else H
            if e.n[0] < -1 or r > W or b > high + (4 if e.kind == "text" else 0) or y < 0:
                if not (e.kind == "badge" and e.n[0] < 0):
                    say(e.line, "outside %s: it covers %d..%d across and %d..%d down" %
                        ("its row of %d" % row if sec == "list" else "the screen of 480 x 222", x, r - 1, y, b - 1))
        if sec == "np":
            check_live(els, say)
            if not any(e.o.get("field") == "title" and e.kind == "text" and e.n[2] >= 80 and 10 <= e.n[1] <= H for e in real):
                say(0, "[np] does not show the title, 80 wide or more: the player uses its own Now Playing instead")
        if sec == "list" and not any(e.kind == "label" and e.n[2] >= 120 and 10 <= e.n[1] <= row for e in real):
            say(0, "[list] has no label, 120 wide or more: the player uses its own rows instead")
        if sec == "header" and not any(e.kind == "title" for e in real):
            say(0, "[header] has no title")
        for e in real:
            if sec in ("lyrics", "next", "spectrum") and e.kind == "text" and e.box()[3] > BAND:
                say(e.line, "is not shown: words in [%s] have to end above row %d" % (sec, BAND))


def check_live(els, say):
    live = [e for e in els if e.kind == "bar" and e.o.get("kind") == "spectrum"]
    if not live:
        return
    live = live[-1]
    if live.n[1] + live.n[3] > BAND:
        say(live.line, "the live spectrum has to end above row %d" % BAND)
    if live.n[2] < 72 or live.n[3] < 9:
        say(live.line, "the live spectrum needs 72 x 9 pixels or more")
    grow = max([int(e.o.get("grow", 0)) for e in els if "wrap" in e.o] or [0])
    moving = [live] + [e for e in els if (e.kind == "bar" and e.o.get("kind", "progress") == "progress") or
                       (e.kind == "text" and e.o.get("field") in ("elapsed", "remaining"))]
    for m in moving[1:]:
        if m.kind == "text" and ("flow" in m.o or "seg" in m.o):
            say(m.line, "the live spectrum stays dark: the times next to it cannot have flow= or seg=")
    for m in moving:
        l, t, r, b = m.box()
        if m.kind == "bar" and m is not live:
            l, t, r, b = l - 1, t - 2, r + 1, b + 2
        for e in els:
            if e in moving or e.kind in ("box", "frame", "row"):
                continue
            if meet((l, t, r, b), e.box(grow)):
                say(e.line, "the live spectrum stays dark: this reaches into the place of line %d" % m.line)


def check(path):
    """The file's problems: [(line or 0, words)]"""
    out = []

    def say(line, words):
        if (line, words) not in out:
            out.append((line, words))
    name, ext = os.path.splitext(os.path.basename(path))
    with open(path, "rb") as f:
        raw = f.read()
    if ext.lower() != ".txt":
        say(0, "the file's name has to end in .txt")
    if raw[:3] == b"\xef\xbb\xbf" or raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
        say(1, "save the file as plain UTF-8 without a byte order mark")
        raw = raw.lstrip(b"\xef\xbb\xbf")
    text = raw.decode("utf-8", "replace")
    keys, sections = parse(text, say)
    if not keys and not sections:
        say(0, "neither colours nor a [screen] in it")
    last = max([0] + [k[0] for k in keys])
    if keys and len("\n".join(text.splitlines()[:last]).encode()) > 1000:
        say(last, "the colours have to be in the file's first 1000 bytes: shorten the comments before them")
    if len(raw) > 65536:
        say(0, "the file is bigger than 64 KB")
    check_theme(keys, say, name)
    check_layout(sections, say)
    return sorted(out)


def test():
    import tempfile
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

    def words(text, name="T.txt"):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, name)
            with open(p, "w", encoding="utf-8") as f:
                f.write(text)
            return check(p)
    good = "[np]\ntext 14 60 200 field=title\nbar 240 60 200 60 kind=spectrum\ntext 14 208 80 field=elapsed\nbar 14 181 452 5 kind=progress\n"
    assert words(good) == [], words(good)
    for text, line, part in (
            (good + "text 250 100 80 field=artist\n", 6, "stays dark"), (good + "badge 14 205 field=codec\n", 6, "stays dark"),
            (good + "text 1 2 field=album\n", 6, "needs 3 numbers"), (good + "text 1 90 10 field=albun\n", 6, "not in [np]"),
            (good + "text 1 90 10 field=album colour=text\n", 6, "does nothing"), (good + "bar 400 90 90 5\n", 6, "outside"),
            (good + "label 1 2 3\n", 6, "no meaning"), (good + "blob 1 2 3\n", 6, "unknown element"),
            (good + "[lisst]\n", 6, "unknown screen"), (good + "[list]\nrow 32\nvalue 1 20 40\n", 0, "no label"),
            ("backgroud=#000000\n", 1, "unknown colour"), ("background=#00000\n", 1, "not a colour"),
            ("text=#101010\nbackground=#000000\n", 0, "hard to read"), ("", 0, "neither")):
        got = words(text)
        assert any(l == line and part in w for l, w in got), (text, got)
    assert any("another name" in w for _, w in words("text=#FFFFFF\n", "matrix.txt"))
    # the firmware's own names, so that this file cannot fall behind it
    src = os.path.join(here, "firmware/ui/layout.c")
    if os.path.exists(src):
        with open(src, encoding="utf-8") as f:
            c = f.read()

        def names(var):
            at = c.index(var)
            return [n for n in re.findall(r'"([^"]*)"', c[at:c.index("};", at)]) if n]
        assert names("k_kinds[]") == list(KINDS), "k_kinds"
        assert set(names("k_fields[]")) == set().union(*(s[1] for s in SECTIONS.values()), *BARS.values()), "k_fields"
        assert names("k_fonts[]") == list(FONTS) and names("k_icon_names[]") == ICONS and names("k_parts[]") == PARTS
        assert names("k_roles[]") == ROLES, "k_roles"
        for n, need in zip(KINDS, re.findall(r"\d+", c[c.index("k_need[] = {") + 12:].split("}")[0])[1:]):
            assert KINDS[n] == int(need), n
        options = set(re.findall(r'KEY\("(\w+)"\)', c))
        assert options == set(OPTIONS), options ^ set(OPTIONS)
    src = os.path.join(here, "firmware/theme/themes_builtin.c")
    if os.path.exists(src):
        with open(src, encoding="utf-8") as f:
            have = re.findall(r'^\s+(?:\.name = |\{ )"([^"]+)",', f.read(), re.M)
        assert have == BUILT_IN + BUILT_IN_RETRO, have
    looks = os.path.join(here, "themes")
    for d, _, files in os.walk(looks):               # every file we give away is without a fault
        for f in files:
            if f.endswith(".txt"):
                assert check(os.path.join(d, f)) == [], (f, check(os.path.join(d, f)))
    print("theme_check: ok")


def main():
    if len(sys.argv) < 2 or sys.argv[1].startswith("-h"):
        sys.exit(__doc__)
    if sys.argv[1] == "--test":
        return test()
    bad = 0
    for p in sys.argv[1:]:
        found = check(p)
        bad += len(found)
        for line, words in found:
            print("%s%s: %s" % (p, ":%d" % line if line else "", words))
        if not found:
            print("%s: good" % p)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
