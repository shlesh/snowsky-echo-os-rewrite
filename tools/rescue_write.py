#!/usr/bin/env python3
"""Puts a firmware file on a SNOWSKY ECHO over USB in rescue mode. Only for the ECHO, not the Echo Mini.

    python tools/rescue_write.py check ECHOV300.IMG [report.txt]     proves that writing works
    python tools/rescue_write.py restore ECHOV300.IMG [report.txt]   the way back when the player does not start
    python tools/rescue_write.py try ECHO_OS.IMG [report.txt]        puts our firmware into copy 1 (or ECHO_TEST.IMG)
    python tools/rescue_write.py back [report.txt]                   puts the player's own firmware back into copy 1
    python tools/rescue_write.py --test                              no player: a made-up one

Windows, with the WinUSB driver on USB 2207:262D; how to enter the rescue mode: rescue_read.py, next to this file.
First save a backup with rescue_read.py.

check    needs a player that has this very file installed. It writes a pattern to an unused place and puts back
         what was there, then writes copy 2 of the firmware over itself: the same bytes. Copy 1 is not touched.
restore  writes the file to copy 1, reads it back, then to copy 2 and reads it back. It asks first.
try      takes only our firmware (make cfw-img BOARD=echo) or the test program (make probe BOARD=echo), and only while
         the player's own firmware is whole in copy 2. It changes the first 8,833 sectors of copy 1 (257 for the test
         program) and nothing else, so copy 2 keeps the player's firmware.
back     copies those 8,833 sectors from copy 2 and compares the two copies from end to end.
Both write copy 1's header last: stopped half way, copy 1 has none and the player starts from copy 2.

Nothing outside the firmware area (docs/ECHO.md, Storage layout) can be written: not the boot ROM's blocks, not the
settings, not the music.
"""
import contextlib, hashlib, io, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rescue_read import MAX, READ, TEST, Loader, kind, through_buffers, windows   # noqa: E402

WRITE = 0x15
HALF, AREA, VOLUME = 0x14000, 0x28000, 0x8C000   # copy 2, the area's end (SAVE), the music: loader sectors
SPARE = 0x13F00                              # in copy 1's half, past any firmware of up to 39.9 MB
# our two files: the name in the header, the sectors that go on the player (the header's copy is the last), the file's size
TRIAL, FULL = (b"ECHO TEST", 257, 257 * 512), (b"SNOWSKY ECHO OS", 8833, 0x500004)
OURS = FULL[1]                               # the most of copy 1 that a trial can have changed


class Stop(Exception):
    pass


class Writer(Loader):
    allowed = (0, 0)                         # the only sectors write() takes: set just before writing

    def write(self, sector, data):
        n = len(data) // 512
        assert len(data) == n * 512 and 0 < n <= MAX
        assert 0 <= self.allowed[0] <= sector and sector + n <= self.allowed[1] <= AREA
        self.tag += 1
        self.send(struct.pack("<4sIIBBB", b"USBC", self.tag, len(data), 0, 0, 10) +
                  struct.pack(">BBIBH7x", WRITE, 0, sector, 0, n))
        if self.send(data) != len(data):
            raise OSError("sector 0x%06X: the player did not take all bytes" % sector)
        reply = self.receive(13)
        if not self.answers(reply) or reply[12]:
            raise OSError("sector 0x%06X: writing was refused, reply %s" % (sector, reply.hex() or "(empty)"))

    def differs(self, sector, data):
        """The first sector that is not as in data, or None."""
        for i, part in enumerate(self.each(sector, len(data) // 512)):
            want = data[i * MAX * 512:(i + 1) * MAX * 512]
            if part != want:
                return sector + i * MAX + next(k for k in range(MAX) if part[k * 512:][:512] != want[k * 512:][:512])
        return None

    def put(self, sector, data, name):
        """data to sector..., read back and compared."""
        self.allowed = sector, sector + len(data) // 512
        for at in range(0, len(data), MAX * 512):
            self.write(sector + at // 512, data[at:at + MAX * 512])
            if at and at % (len(data) // 5 // (MAX * 512) * (MAX * 512) or len(data)) == 0:
                print("%s: %d %%" % (name, 100 * at // len(data)), flush=True)
        self.allowed = 0, 0
        bad = self.differs(sector, data)
        if bad is not None:
            raise Stop("%s: sector 0x%06X reads back different" % (name, bad))


def crc(data):
    """Rockchip's CRC-32 (polynomial 0x04C10DB7) of the file, as at its end."""
    t = []
    for i in range(256):
        c = i << 24
        for _ in range(8):
            c = (c << 1 ^ (0x04C10DB7 if c >> 31 else 0)) & 0xFFFFFFFF
        t.append(c)
    c = 0
    for b in data:
        c = (c << 8 & 0xFFFFFFFF) ^ t[c >> 24 ^ b]
    return c


def firmware(d):
    """Checks a firmware file. (its sectors, how many of them the player compares: up to the header's copy)"""
    if d[0x1F8:0x200] != b"RKnanoFW":
        raise Stop("this is not a firmware file")
    n = struct.unpack_from("<I", d, 0x1F4)[0]
    if n % 512 or not 512 <= n <= len(d) - 516 or d[n:n + 512] != d[:512]:
        raise Stop("this firmware file is damaged: the header's copy is not where it should be")
    if crc(d[:-4]) != struct.unpack("<I", d[-4:])[0]:
        raise Stop("this firmware file is damaged: its checksum is wrong")
    if b"ECHOV100IMG" not in d:
        raise Stop("this firmware is not for the ECHO")
    d += bytes(-len(d) % 512)
    if len(d) // 512 > SPARE:
        raise Stop("this firmware file is too big")
    return d, n // 512 + 1


def known_player(ld):
    ld.command(TEST, 0)
    if not (kind(ld.read(VOLUME)) or "").startswith("partition table") or ld.read(AREA)[:4] != b"SAVE":
        raise Stop("this player's storage is not laid out like an ECHO's")


def check(ld, d, n, out):
    known_player(ld)
    same = d[:n * 512]
    for name, at in ("copy 1", 0), ("copy 2", HALF):
        bad = ld.differs(at, same)
        if bad is not None:
            raise Stop("%s is not this firmware file (sector 0x%06X)" % (name, bad))
        out(name + ": the same as the file")
    guard = [(at, ld.read(at, MAX)) for at in (SPARE - MAX, SPARE + MAX, HALF - MAX, HALF + n, AREA, VOLUME)]
    before = ld.read(SPARE, MAX)
    pattern = b"".join(hashlib.sha512(b"%d" % i).digest() for i in range(MAX * 8))
    try:
        ld.put(SPARE, pattern[:512], "one sector")
        if ld.read(SPARE + 1, MAX - 1) != before[512:]:
            raise Stop("writing one sector changed the next ones")
        ld.put(SPARE, pattern[::-1], "a block")
    finally:
        ld.put(SPARE, before, "what was there")
    out("unused place 0x%06X: 1 and %d sectors written and read back, then put back as it was" % (SPARE, MAX))
    ld.put(HALF, same, "copy 2")
    out("copy 2: %d sectors written, read back the same" % n)
    for at, was in guard:
        if ld.read(at, MAX) != was:
            raise Stop("sector 0x%06X changed and should not have" % at)
    bad = ld.differs(0, same)
    if bad is not None:
        raise Stop("copy 1 changed at sector 0x%06X" % bad)
    out("copy 1, the settings and the places around: unchanged")
    out("result: writing through the rescue mode works")


def restore(ld, d, out):
    known_player(ld)
    for name, at in ("copy 1", 0), ("copy 2", HALF):
        ld.put(at, d, name)
        out("%s: %d sectors written, read back the same" % (name, len(d) // 512))
    out("result: restored. Unplug the player and press reset.")


def ours(d):
    """Checks a file of ours (tools/echo_img.py, tools/probe_img.py). What goes on the player."""
    kind_ = next((k for k in (TRIAL, FULL) if d[0x10:0x20] == k[0].ljust(16, b"\0")), None)
    if not kind_ or len(d) != kind_[2] or d[0x1F8:0x200] != b"RKnanoFW":
        raise Stop("this is neither our firmware nor the test program")
    end = (kind_[1] - 1) * 512
    last = end if kind_ is TRIAL else len(d)
    if (struct.unpack_from("<I", d, 0x1F4)[0] != end or d[end:end + 512] != d[:512] or
            crc(d[:last - 4]) != struct.unpack_from("<I", d, last - 4)[0]):
        raise Stop("this file is damaged")
    return d[:end + 512]


def newer(a, b):
    """The boot ROM starts the copy with the newer date. How it compares year, day and month is not known: both ways."""
    (y, d, m), (y2, d2, m2) = (struct.unpack_from("<HBB", h) for h in (a, b))
    return (y, m, d) > (y2, m2, d2) and (m, d, y) > (m2, d2, y2)


def copies(ld, skip=0):
    """The firmware's size with its header's copy, from copy 2, after comparing copy 1 with it from sector skip on."""
    head = ld.read(HALF)
    n = struct.unpack_from("<I", head, 0x1F4)[0] // 512 + 1
    if not (kind(head) or "").startswith("firmware") or not OURS < n <= SPARE or head[0x10:0x18] != b"Rockchip":
        raise Stop("copy 2 is not a firmware of the official kind")
    if ld.read(HALF + n - 1) != head:
        raise Stop("copy 2 is damaged: its header's copy is missing")
    print("comparing the two copies", flush=True)
    for i, (a, b) in enumerate(zip(ld.each(skip, n - skip), ld.each(HALF + skip, n - skip))):
        if a != b:
            raise Stop("the two copies differ after sector 0x%06X" % (skip + i * MAX))
    return n


def first_part(ld, data, name):
    """The first sectors of copy 1: its header gone first, back last."""
    ld.put(0, bytes(512), "no header")
    ld.put(1, data[512:], name)
    ld.put(0, data[:512], "header")
    if ld.differs(0, data) is not None:
        raise Stop(name + ": copy 1 reads back different")


def attempt(ld, d, out):
    known_player(ld)
    size, name = len(d) // 512, "the test program" if d[0x10:0x20].startswith(TRIAL[0]) else "our firmware"
    again = any(ld.read(0)[0x10:0x20] == k[0].ljust(16, b"\0") for k in (TRIAL, FULL))
    n = copies(ld, OURS if again else 0)
    out("copy 2: the player's firmware, %d sectors%s" % (n, "" if again else "; copy 1 is the same"))
    if not newer(d, ld.read(HALF)):
        raise Stop(name + " is not newer than the player's: the player would not start it")
    first_part(ld, d, name)
    if copies(ld, OURS) != n:
        raise Stop("copy 2 changed")
    out("copy 1: %s, %d sectors, read back the same; copy 2 and the rest are unchanged" % (name, size))
    out("result: ready. Unplug the player and press reset.")


def back(ld, out):
    known_player(ld)
    n = copies(ld, OURS)                     # (only the first part of copy 1 can differ)
    first_part(ld, b"".join(ld.each(HALF, OURS)), "player's firmware")
    copies(ld)
    out("copy 1: the player's firmware again, %d sectors, the same as copy 2" % n)
    out("result: put back. Unplug the player and press reset.")


class Player:
    """A made-up ECHO: sectors in a dict. lose: a sector whose writes get lost; flip: one that takes a wrong bit;
    die: how many writes until it stops answering."""

    def __init__(self, d, lose=None, flip=None, die=None):
        self.disk, self.wrote, self.queue, self.todo = {}, set(), [], None
        self.lose, self.flip, self.die = lose, flip, die
        for at in (0, HALF):
            for i in range(len(d) // 512):
                self.disk[at + i] = d[i * 512:i * 512 + 512]
        mbr = bytearray(512)
        mbr[0x1C2], mbr[0x1C6:0x1CE], mbr[0x1FE:] = 11, struct.pack("<II", 64, 14688192), b"\x55\xAA"
        self.disk[AREA], self.disk[VOLUME], self.disk[SPARE + 3] = b"SAVE" + bytes(508), bytes(mbr), b"old " * 128
        self.io = through_buffers(self.take, self.give)

    def take(self, buf, count):
        b = buf.raw[:count]
        if self.die == 0:                    # (it hangs: nothing works until a reset)
            raise OSError("timeout")
        if self.todo:
            tag, at, n = self.todo
            assert len(b) == n * 512
            if self.die is not None:
                self.die -= 1
            for i in range(n):
                s = b[i * 512:][:512]
                self.wrote.add(at + i)
                if at + i != self.lose:
                    self.disk[at + i] = bytes([s[0] ^ 1]) + s[1:] if at + i == self.flip else s
            self.todo = None
        else:
            assert len(b) == 31 and b[:4] == b"USBC"
            tag, size = struct.unpack_from("<II", b, 4)
            op, at, n = b[15], struct.unpack_from(">I", b, 17)[0], struct.unpack_from(">H", b, 22)[0]
            assert (op, b[12], b[14]) in ((TEST, 0x80, 6), (READ, 0x80, 10), (WRITE, 0, 10))
            assert op == TEST or (size == n * 512 and 0 < n <= MAX)
            if op == WRITE:
                self.todo = tag, at, n
                return count
            if op == READ:
                self.queue.append(b"".join(bytes(self.disk.get(at + i, bytes(512))) for i in range(n)))
        if self.die != 0:
            self.queue.append(b"USBS" + struct.pack("<IIB", tag, 0, 0))
        return count

    def give(self, buf, count):
        if not self.queue:
            raise OSError("timeout")
        part, self.queue[0] = self.queue[0][:count], self.queue[0][count:]
        if not self.queue[0]:
            self.queue.pop(0)
        buf[:len(part)] = part
        return len(part)


def test():
    with contextlib.redirect_stdout(io.StringIO()):      # (their progress)
        write_test()
        trial_test()
    print("rescue_write: ok")


def write_test():
    size = 300
    head = bytearray(512)
    head[0x1F4:0x200] = struct.pack("<I8s", size * 512, b"RKnanoFW")
    body = b"".join(hashlib.sha512(b"body%d" % i).digest() for i in range((size - 1) * 8))
    d = bytes(head) + b"ECHOV100IMG" + body[11:] + bytes(head) + bytes(41 * 512)
    d += struct.pack("<I", crc(d))
    img, n = firmware(d)
    assert n == size + 1 and len(img) == (size + 43) * 512 and crc(b"123456789") == 0x889A9615

    def fails(what, fn, *a):
        try:
            fn(*a)
        except (Stop, OSError) as e:
            return str(e)
        raise SystemExit("not noticed: " + what)

    def quiet(s):
        pass

    bad = bytearray(d)
    bad[5000] ^= 1
    fails("a damaged file", firmware, bytes(bad))
    fails("a cut file", firmware, d[:-1000])
    fails("another file", firmware, bytes(9999))
    mini = d[:-4].replace(b"ECHOV100IMG", b"MINIV100IMG")
    assert "not for the ECHO" in fails("another player's file", firmware, mini + struct.pack("<I", crc(mini)))

    copy1, copy2, spare = set(range(0, n)), set(range(HALF, HALF + n)), set(range(SPARE, SPARE + MAX))
    p = Player(img)
    was = dict(p.disk)
    check(Writer(*p.io), img, n, quiet)
    assert p.wrote == copy2 | spare
    assert {k: v for k, v in p.disk.items() if any(v)} == {k: v for k, v in was.items() if any(v)}

    for place in 100, HALF + 100:                                # another firmware on the player: nothing is written
        p = Player(img)
        p.disk[place] = b"x" * 512
        fails("another firmware", check, Writer(*p.io), img, n, quiet)
        assert not p.wrote
    for place in AREA, VOLUME:                                   # another player: nothing is written
        for fn in (lambda w: check(w, img, n, quiet)), (lambda w: restore(w, img, quiet)):
            p = Player(img)
            del p.disk[place]
            fails("another player", fn, Writer(*p.io))
            assert not p.wrote
    for fault in {"lose": SPARE}, {"flip": SPARE + 9}, {"flip": HALF + 77}, {"die": 1}, {"die": 6}:
        p = Player(img, **fault)
        fails(str(fault), check, Writer(*p.io), img, n, quiet)
        assert not p.wrote & copy1
        if SPARE in fault.values() or SPARE + 9 in fault.values():
            assert not p.wrote & copy2                           # it stops before the firmware
    w = Writer(*Player(img).io)
    for span, at in ((0, 0), 0), ((HALF, HALF + n), HALF - 1), ((0, AREA + 9), AREA), ((HALF, HALF + n), HALF + n):
        w.allowed = span
        try:
            w.write(at, bytes(512))
            raise SystemExit("a write outside was let through")
        except AssertionError:
            pass

    p = Player(img)                                              # a player that does not start any more
    for i in range(0, 200):
        p.disk[i] = p.disk[HALF + i] = b"\xEE" * 512
    restore(Writer(*p.io), img, quiet)
    whole = len(img) // 512
    assert p.wrote == set(range(whole)) | set(range(HALF, HALF + whole))
    assert all(p.disk[at + i] == img[i * 512:][:512] for at in (0, HALF) for i in range(whole))
    p = Player(img, flip=HALF + 5)
    fails("a wrong bit in a restore", restore, Writer(*p.io), img, quiet)


def trial_test():
    """try and back on made-up players: healthy ones, wrong ones, and ones that fail at every single write."""
    global FULL, OURS
    real = FULL, OURS
    FULL = FULL[0], 500, 520 * 512 + 4                               # (smaller, to be quick)
    OURS = 500

    def image(size, name, date, file=0):
        h = bytearray(512)
        struct.pack_into("<HBB", h, 0, *date)
        h[0x10:0x10 + len(name)] = name
        h[0x1F4:0x200] = struct.pack("<I8s", (size - 1) * 512, b"RKnanoFW")
        body = b"".join(hashlib.sha512(name + b"%d" % i).digest() for i in range((size - 2) * 8))
        d = bytes(h) + body
        if file:
            d += bytes(h) + bytes(file - 4 - (size * 512))
            return d + struct.pack("<I", crc(d))
        return d[:-4] + struct.pack("<I", crc(d[:-4])) + bytes(h)

    def quiet(s):
        pass

    def stops(fn, *a):
        try:
            fn(*a)
        except (Stop, OSError) as e:
            return str(e)
        return None

    old, new_date = image(700, b"Rockchip", (0x2026, 0x02, 0x12)), (0x2026, 0x31, 0x12)
    files = image(TRIAL[1], TRIAL[0], new_date), image(FULL[1], FULL[0], new_date, FULL[2])
    trial, full = map(ours, files)
    assert trial == files[0] and full == files[1][:500 * 512]
    for f in files:
        assert stops(ours, f[:9000] + b"!" + f[9001:]) and stops(ours, f[:-512]) and stops(ours, f + bytes(512))
    assert stops(ours, old)
    assert newer(trial, old) and not newer(old, old) and not newer(old, trial)
    january = struct.pack("<HBB", 0x2027, 0x01, 0x01)                # newer as a date, older as a number
    assert not newer(january, old)

    filled = lambda p: {k: v for k, v in p.disk.items() if any(v)}
    sectors = lambda d: {i: d[i * 512:][:512] for i in range(len(d) // 512)}
    p = Player(old)
    was = filled(p)
    for d in trial, trial, full, full, trial:                        # over itself, too, and one over the other
        p.wrote.clear()
        attempt(Writer(*p.io), d, quiet)
        mine = sectors(d)
        assert p.wrote == set(mine) and all(p.disk[i] == b for i, b in mine.items())
        assert {k: v for k, v in filled(p).items() if k >= OURS} == {k: v for k, v in was.items() if k >= OURS}
    p.wrote.clear()
    back(Writer(*p.io), quiet)
    assert p.wrote == set(range(OURS)) and filled(p) == was

    def broken(p, at):
        p.disk[at] = b"x" * 512
        return p
    for d in trial, full:
        for at in 5, 600, 699, HALF, HALF + 5, HALF + 699:           # the copies differ, or copy 2 is not whole
            p = broken(Player(old), at)
            assert stops(attempt, Writer(*p.io), d, quiet) and not p.wrote, at
    for at in 600, HALF, HALF + 600, HALF + 699:
        p = broken(Player(old), at)
        assert stops(back, Writer(*p.io), quiet) and not p.wrote, at
    late = image(700, b"Rockchip", (0x2027, 0x02, 0x01))
    p = Player(late)
    assert "newer" in stops(attempt, Writer(*p.io), trial, quiet) and not p.wrote
    p = Player(image(700, b"GILB", (0x2026, 0x02, 0x12)))
    assert "official kind" in stops(attempt, Writer(*p.io), trial, quiet) and not p.wrote

    # Whatever goes wrong at whichever write: copy 2 whole, and copy 1 whole or without a header.
    jobs = [(lambda w, d=d: attempt(w, d, quiet), d, None) for d in (trial, full)]
    jobs += [(lambda w: back(w, quiet), old[:OURS * 512], d) for d in (trial, full)]
    for fn, new, there in jobs:
        n = len(new) // 512
        writes = 2 + (n - 1 + MAX - 1) // MAX
        for fault in [{"die": i} for i in range(1, writes + 1)] + [{"flip": i} for i in (0, 1, 100, n - 1)] + \
                     [{"lose": i} for i in (0, 1, 100, n - 1)]:
            p = Player(old, **fault)
            for i, b in sectors(there or b"").items():
                p.disk[i] = b
            before = b"".join(p.disk[i] for i in range(n))
            said = stops(fn, Writer(*p.io))
            now = b"".join(p.disk[i] for i in range(n))
            assert said or now == new, fault
            whole = now in (new, before)
            assert whole or now[0x1F8:0x200] != b"RKnanoFW" or fault in ({"flip": 0}, {"lose": 0}), fault
            assert all(p.disk[HALF + i] == old[i * 512:][:512] for i in range(700)) and p.wrote <= set(range(n))
            p.lose = p.flip = p.die = None                           # then once more: it must come right
            p.queue.clear()
            p.todo = None
            if not there and now[:512] not in (old[:512], new[:512]):
                back(Writer(*p.io), quiet)
            fn(Writer(*p.io))
            assert b"".join(p.disk[i] for i in range(n)) == new, fault
    FULL, OURS = real


COMMANDS = {"check": 1, "restore": 1, "try": 1, "back": 0}      # and how many files each needs


def main():
    args = sys.argv[1:]
    if args == ["--test"]:
        return test()
    files = COMMANDS.get(args[0] if args else None)
    if files is None or len(args) - 1 - files not in (0, 1):
        sys.exit(__doc__)
    report = args[1 + files] if len(args) > 1 + files else None
    if report and os.path.exists(report):
        sys.exit(report + " exists already; choose another name.")
    lines = []

    def out(s):
        print(s, flush=True)
        lines.append(s)

    def sure(what, word):
        if input("%s Type %s to go on: " % (what, word)).strip() != word:
            raise Stop("not started")

    try:
        if files:
            with open(args[1], "rb") as f:
                raw = f.read()
            out("file: %d bytes, sha256 %s" % (len(raw), hashlib.sha256(raw).hexdigest()))
        if args[0] == "try":
            d = ours(raw)
            sure("This puts %s into the player's firmware copy 1." % d[0x10:0x20].rstrip(b"\0").decode(), "TRY")
            attempt(Writer(*windows()), d, out)
        elif args[0] == "back":
            back(Writer(*windows()), out)
        else:
            d, n = firmware(raw)
            if args[0] == "restore":
                sure("This replaces the firmware on the player.", "RESTORE")
                restore(Writer(*windows()), d, out)
            else:
                check(Writer(*windows()), d, n, out)
    except (Stop, OSError, AssertionError) as e:
        out("STOPPED: %s" % (e or "a write outside its place was refused"))
        if isinstance(e, OSError):
            out("Unplug the player, press reset, enter the rescue mode again and run this once more.")
        sys.exit(1)
    finally:
        if report and lines:
            with open(report, "x") as f:
                f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
