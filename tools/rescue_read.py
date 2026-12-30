#!/usr/bin/env python3
"""Where a player's firmware areas are, read over USB in rescue mode. It can only read.

    python tools/rescue_read.py [report.txt [backup.bin]]   Windows, with the WinUSB driver on USB 2207:262D (Zadig)
    python tools/rescue_read.py --file backup.bin           no player: the same report from a backup
    python tools/rescue_read.py --test                      no player: a made-up one

Rescue mode: press reset, card out, hold every button but Power while plugging in USB, for about 5 seconds.
The screen stays black. Afterwards unplug it and switch it on as usual (or press reset).

Two commands of the chip's loader are in here: test and read. There is no write or erase command.
The report has sector numbers, what kind of sector was found and a checksum of each firmware copy. The backup
is everything before the music: the maker's firmware and the player's settings. It is for restoring your own
player, so keep it and do not publish it. A file that exists already is never replaced.
Sector 0 of the loader is sector 0x2000 of the storage (docs/ECHO.md).
"""
import hashlib, os, struct, sys

VID_PID = "VID_2207&PID_262D"
TEST, READ = 0x00, 0x14                      # the only commands this file knows
MAX = 32                                     # sectors a read; more makes the loader hang
SCAN_END, STEP = 0x100000, 0x800             # 512 MiB in 1 MiB steps, where the stock firmware looks too


class Loader:
    """The chip's loader through two pipes: send(bytes), receive(count) -> bytes."""

    def __init__(self, send, receive):
        self.send, self.receive, self.tag = send, receive, int.from_bytes(os.urandom(3), "little")

    def command(self, op, count, address=0, sectors=0):
        assert op in (TEST, READ)
        self.tag += 1
        self.send(struct.pack("<4sIIBBB", b"USBC", self.tag, count, 0x80, 0, 10 if op == READ else 6) +
                  struct.pack(">BBIBH7x", op, 0, address, 0, sectors))
        data = b""
        while len(data) < count:
            part = self.receive(count - len(data))
            if not part:
                raise OSError("the player sent %d of %d bytes" % (len(data), count))
            data += part
        reply = self.receive(13)
        if op == TEST:                       # an older reply can still be waiting: read on up to this command's
            for _ in range(64):
                if self.answers(reply):
                    break
                try:
                    reply = self.receive(13)
                except OSError:              # (nothing more came)
                    break
        if not self.answers(reply) or reply[12]:
            raise OSError("command 0x%02X, tag %08X: unexpected reply %s" % (op, self.tag, reply.hex() or "(empty)"))
        return data

    def answers(self, reply):
        return len(reply) == 13 and reply[:8] == b"USBS" + struct.pack("<I", self.tag)

    def read(self, sector, n=1):
        assert 0 < n <= MAX
        return self.command(READ, n * 512, sector, n)

    def each(self, sector, n):
        for at in range(sector, sector + n, MAX):
            yield self.read(at, min(MAX, sector + n - at))


def kind(s):
    """What a sector is, in words; None for anything else."""
    if s[0x1F8:0x200] == b"RKnanoFW":
        return "firmware header, %d sectors to its copy" % (struct.unpack_from("<I", s, 0x1F4)[0] >> 9)
    if s[:4] == b"SAVE":
        return "SAVE block"
    if s[0x1FE:0x200] == b"\x55\xAA":
        if s[3:11] == b"EXFAT   ":
            return "exFAT volume"
        if s[0] in (0xE9, 0xEB) and s[11:13] == b"\0\2":
            return "FAT volume"
        start, count = struct.unpack_from("<II", s, 0x1C6)
        if s[0x1BE] & 0x7F == 0 and s[0x1C2] and start:
            return "partition table: first partition at sector %d, %d sectors" % (start, count)
    return None


def survey(ld, out):
    ld.command(TEST, 0)
    heads, volume = {}, None
    for at in range(0, SCAN_END, STEP):
        s = ld.read(at)
        k = kind(s)
        if k:
            out("0x%06X (storage 0x%06X): %s" % (at, at + 0x2000, k))
        if k and k.startswith("firmware"):
            heads[at] = s
        elif k and ("volume" in k or "partition" in k):
            volume = at
            break
    if 0 not in heads:
        out("result: no firmware header at the start")
        return None
    size = struct.unpack_from("<I", heads[0], 0x1F4)[0] >> 9
    if not 0 < size < SCAN_END:
        out("result: the first header gives an impossible size")
        return None
    # Copy 2 starts with the same header (one update writes both). Older firmware leaves other headers behind.
    half = next((a for a in sorted(heads) if a > size and heads[a] == heads[0]), None)
    for a in sorted(heads):
        if a not in (0, half):
            out("at 0x%06X: another header, left over from other firmware" % a)
    if half is None:
        half = next((a for a in sorted(heads) if a > size), None)
        out("no header like the first one: copy 2 is another version, or missing")
    for name, at in ("copy 1", 0), ("copy 2", half):
        if at is None:
            out(name + ": not found")
            continue
        n, sha = struct.unpack_from("<I", heads[at], 0x1F4)[0] >> 9, hashlib.sha256()
        if not 0 < n < SCAN_END:
            out("%s: at 0x%06X, impossible size" % (name, at))
            continue
        for part in ld.each(at, n + 1):
            sha.update(part)
        out("%s: at 0x%06X, %d sectors, its header copy %s, sha256 %s" %
            (name, at, n + 1, "matches" if part[-512:] == heads[at] else "DOES NOT MATCH", sha.hexdigest()))
    out("result: firmware area %s, music storage %s" % ("0x%06X sectors" % (2 * half) if half else "unknown",
                                                        "at 0x%06X" % volume if volume is not None else "not found"))
    return half, volume


def backup(ld, sectors, path, out):
    """The first sectors of the storage into a new file, then read once more and compared."""
    sums = []
    for again in (False, True):
        sha, done = hashlib.sha256(), 0
        f = None if again else open(path, "xb")
        for part in ld.each(0, sectors):
            sha.update(part)
            if f:
                f.write(part)
            done += len(part) // 512
            if done % 0x8000 == 0:
                print("%s: %d %%" % ("checking" if again else "saving", 100 * done // sectors), flush=True)
        if f:
            f.close()
        sums.append(sha.hexdigest())
    with open(path, "rb") as f:
        sums.append(hashlib.sha256(f.read()).hexdigest())
    same = len(set(sums)) == 1 and os.path.getsize(path) == sectors * 512
    out("backup: %d sectors, %s, sha256 %s" % (sectors, "read twice, the same" if same else "NOT GOOD: the readings differ", sums[0]))
    return same


class File(Loader):
    """A backup instead of a player."""

    def __init__(self, path):
        self.f = open(path, "rb")

    def command(self, op, count, address=0, sectors=0):
        self.f.seek(address * 512)
        return self.f.read(count).ljust(count, b"\0")   # (past its end: nothing)


def through_buffers(write, read):
    """(send, receive) from two system calls that take a buffer and its size and return the bytes moved."""
    from ctypes import create_string_buffer

    def receive(n):
        buf = create_string_buffer(n)
        got = read(buf, n)                   # (first the call, then the buffer's bytes)
        return buf.raw[:got]

    return lambda b: write(create_string_buffer(b, len(b)), len(b)), receive


def windows():
    """Opens the player through WinUSB: (send, receive)."""
    import ctypes as c, winreg
    from ctypes import wintypes as w
    path = None
    base = "SYSTEM\\CurrentControlSet\\Enum\\USB\\" + VID_PID
    k32, usb = c.WinDLL("kernel32", use_last_error=True), None
    k32.CreateFileW.restype = w.HANDLE
    k32.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, c.c_void_p, w.DWORD, w.DWORD, w.HANDLE]
    try:
        key = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, base)
    except OSError:
        sys.exit("This PC has never seen a player in rescue mode.")
    handle, had_driver = None, False
    for i in range(winreg.QueryInfoKey(key)[0]):
        inst = winreg.EnumKey(key, i)
        try:
            with winreg.OpenKey(key, inst + "\\Device Parameters") as p:
                guids = winreg.QueryValueEx(p, "DeviceInterfaceGUIDs")[0]
        except OSError:
            continue
        had_driver = True
        for g in [guids] if isinstance(guids, str) else guids:
            path = "\\\\?\\usb#%s#%s#%s" % (VID_PID.lower(), inst.lower(), g)
            h = k32.CreateFileW(path, 0xC0000000, 3, None, 3, 0x40000080, None)
            if h not in (None, w.HANDLE(-1).value):
                handle = h
                break
    if handle is None:
        sys.exit("The player is not in rescue mode." if had_driver else "The WinUSB driver is not installed for it yet (Zadig).")
    usb = c.WinDLL("winusb", use_last_error=True)
    face = c.c_void_p()
    usb.WinUsb_Initialize.argtypes = [w.HANDLE, c.POINTER(c.c_void_p)]
    if not usb.WinUsb_Initialize(handle, c.byref(face)):
        raise c.WinError(c.get_last_error())

    class Pipe(c.Structure):
        _fields_ = [("type", c.c_int), ("id", c.c_ubyte), ("size", c.c_ushort), ("interval", c.c_ubyte)]

    usb.WinUsb_QueryPipe.argtypes = [c.c_void_p, c.c_ubyte, c.c_ubyte, c.POINTER(Pipe)]
    usb.WinUsb_SetPipePolicy.argtypes = [c.c_void_p, c.c_ubyte, w.ULONG, w.ULONG, c.c_void_p]
    pipes = {}
    for i in range(8):
        p = Pipe()
        if usb.WinUsb_QueryPipe(face, 0, i, c.byref(p)) and p.type == 2:      # bulk
            pipes.setdefault(p.id >> 7, p.id)
            wait = w.ULONG(5000)
            usb.WinUsb_SetPipePolicy(face, p.id, 3, c.sizeof(wait), c.byref(wait))   # PIPE_TRANSFER_TIMEOUT
    if len(pipes) != 2:
        sys.exit("Its USB pipes are not the expected ones: %r" % pipes)

    def move(fn, pipe, buf, n):
        done = w.ULONG()
        fn.argtypes = [c.c_void_p, c.c_ubyte, c.c_void_p, w.ULONG, c.POINTER(w.ULONG), c.c_void_p]
        if not fn(face, pipe, buf, n, c.byref(done), None):
            raise c.WinError(c.get_last_error())
        return done.value

    return through_buffers(lambda buf, n: move(usb.WinUsb_WritePipe, pipes[0], buf, n),
                           lambda buf, n: move(usb.WinUsb_ReadPipe, pipes[1], buf, n))


def fake(half, volume, waiting=()):
    """A made-up player: two firmware copies, a SAVE block, a partition table; answers in small pieces."""
    head = bytearray(b"\x11" * 512)
    head[0x1F4:0x200] = struct.pack("<I8s", 75775 * 512, b"RKnanoFW")
    mbr = bytearray(512)
    mbr[0x1C2], mbr[0x1C6:0x1CE], mbr[0x1FE:] = 11, struct.pack("<II", 64, 14688192), b"\x55\xAA"
    older = head[:0x40] + b"older" + head[0x45:]
    disk = {0: head, 75775: head, 0x12800: older, half: head, half + 75775: head, 2 * half: b"SAVE" + bytes(508),
            volume: mbr}
    queue = list(waiting)

    def send(b):
        assert len(b) == 31 and b[:4] == b"USBC" and b[12] == 0x80
        tag, count = struct.unpack_from("<II", b, 4)
        op, at, n = b[15], struct.unpack_from(">I", b, 17)[0], struct.unpack_from(">H", b, 22)[0]
        assert op in (TEST, READ) and (op != READ or (count == n * 512 and 0 < n <= MAX))
        queue.append(b"".join(bytes(disk.get(at + i, bytes(512))) for i in range(n)) if op == READ else b"")
        queue.append(b"USBS" + struct.pack("<IIB", tag, 0, 0))

    def receive(n):
        while queue and not queue[0]:
            queue.pop(0)
        if not queue:
            raise OSError("timeout")
        n = min(n, 5000)
        part, queue[0] = queue[0][:n], queue[0][n:]
        return part

    def write(buf, n):                       # as the system's calls: through buffers
        send(buf.raw[:n])
        return n

    def read(buf, n):
        part = receive(n)
        buf[:len(part)] = part
        return len(part)

    return through_buffers(write, read)


def main():
    if "--test" in sys.argv:
        import tempfile
        for half, volume in ((0x14000, 0x8C000), (0x13000, 0x26800)):
            said = []
            ld = Loader(*fake(half, volume))
            assert survey(ld, said.append) == (half, volume)
            assert sum("header copy matches" in s for s in said) == 2 and "DOES NOT" not in "".join(said), said
        old = b"USBS" + bytes(9)
        Loader(*fake(half, volume, [old, old[:7], old])).command(TEST, 0)      # older replies are skipped
        send, receive = fake(half, volume)
        for sends, op, count in ((lambda b: None, TEST, 0), (lambda b: send(b[:4] + bytes(4) + b[8:]), READ, 512)):
            try:                                                                # no reply; another command's
                Loader(sends, receive).command(op, count, 0, 1)
                raise SystemExit("a wrong reply was taken")
            except OSError:
                pass
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "b.bin")
            assert backup(ld, volume + 1, path, said.append)
            again = []
            assert survey(File(path), again.append) == (half, volume) and again == said[-1 - len(again):-1]
            data = open(path, "rb").read()
            assert len(data) == (volume + 1) * 512 and data[half * 512 + 0x1F8:][:8] == b"RKnanoFW" and data[-2:] == b"\x55\xAA"
            try:
                backup(ld, 32, path, said.append)
                raise SystemExit("an existing file was replaced")
            except FileExistsError:
                pass
        assert kind(bytes(512)) is None and kind(b"\xFF" * 512) is None
        print("rescue_read: ok")
        return
    if sys.argv[1:2] == ["--file"]:
        survey(File(sys.argv[2]), print)
        return
    lines, names = [], sys.argv[1:]
    for name in names:
        if os.path.exists(name):
            sys.exit(name + " exists already; choose another name.")

    def out(s):
        print(s, flush=True)
        lines.append(s)

    try:
        ld = Loader(*windows())
        found = survey(ld, out)
        if found and len(names) > 1:
            half, volume = found
            if volume is None and half is None:
                out("backup: not made, the end of the firmware area is unknown")
            else:
                backup(ld, volume + 1 if volume is not None else 2 * half, names[1], out)
    except OSError as e:
        out("stopped: %s" % e)
        sys.exit(1)
    finally:
        if names and lines:
            with open(names[0], "x") as f:
                f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
