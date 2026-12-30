#!/usr/bin/env python3
"""Where a player's firmware areas are, read over USB in rescue mode. It can only read.

    python tools/rescue_read.py [report.txt]      Windows, with the WinUSB driver on USB 2207:262D (Zadig)
    python tools/rescue_read.py --test            no player: a made-up one

Rescue mode: player off, card out, hold every button but Power while plugging in USB, for about 5 seconds.
The screen stays black. Afterwards unplug it and switch it on as usual (or press reset).

Three commands of the chip's loader are in here: test, chip name, read. There is no write or erase command.
Nothing of the music or the firmware is saved: the report has sector numbers and what kind of sector was found.
Sector 0 of the loader is sector 0x2000 of the storage (docs/ECHO.md).
"""
import struct, sys

VID_PID = "VID_2207&PID_262D"
TEST, READ, CHIP = 0x00, 0x14, 0x1B          # the only commands this file knows
MAX = 32                                     # sectors a read; more makes the loader hang
SCAN_END, STEP = 0x100000, 0x800             # 512 MiB in 1 MiB steps, where the stock firmware looks too


class Loader:
    """The chip's loader through two pipes: send(bytes), receive(count) -> bytes."""

    def __init__(self, send, receive):
        self.send, self.receive, self.tag = send, receive, 0

    def command(self, op, count, address=0, sectors=0):
        assert op in (TEST, READ, CHIP)
        self.tag += 1
        self.send(struct.pack("<4sIIBBB", b"USBC", self.tag, count, 0x80, 0, 10 if op == READ else 6) +
                  struct.pack(">BBIBH7x", op, 0, address, 0, sectors))
        data = b""
        while len(data) < count:
            part = self.receive(count - len(data))
            if not part:
                raise OSError("the player sent %d of %d bytes" % (len(data), count))
            data += part
        sig, tag, _, status = struct.unpack("<4sIIB", self.receive(13))
        if sig != b"USBS" or tag != self.tag or status:
            raise OSError("command 0x%02X was refused (status %d)" % (op, status))
        return data

    def read(self, sector, n=1):
        assert 0 < n <= MAX
        return self.command(READ, n * 512, sector, n)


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
    out("chip: " + repr(ld.command(CHIP, 16)))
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
    trailer = ld.read(size) == heads[0]
    half = next((a for a in sorted(heads) if a > size and heads[a] == heads[0]), None)
    out("copy 1: %d sectors, its header copy %s" % (size, "matches" if trailer else "DOES NOT MATCH"))
    out("copy 2: " + ("the same header at 0x%06X" % half if half else "not found"))
    out("result: firmware area %s, music storage %s" % ("0x%06X sectors" % (2 * half) if half else "unknown",
                                                        "at 0x%06X" % volume if volume is not None else "not found"))
    return half, volume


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

    def receive(n):
        buf = c.create_string_buffer(n)
        return buf.raw[:move(usb.WinUsb_ReadPipe, pipes[1], buf, n)]

    return lambda b: move(usb.WinUsb_WritePipe, pipes[0], c.create_string_buffer(b, len(b)), len(b)), receive


def fake(half, volume):
    """A made-up player: two firmware copies, a SAVE block, a partition table; answers in small pieces."""
    head = bytearray(b"\x11" * 512)
    head[0x1F4:0x200] = struct.pack("<I8s", 75775 * 512, b"RKnanoFW")
    mbr = bytearray(512)
    mbr[0x1C2], mbr[0x1C6:0x1CE], mbr[0x1FE:] = 11, struct.pack("<II", 64, 14688192), b"\x55\xAA"
    disk = {0: head, 75775: head, half: head, half + 75775: head, 2 * half: b"SAVE" + bytes(508), volume: mbr}
    queue = []

    def send(b):
        assert len(b) == 31 and b[:4] == b"USBC" and b[12] == 0x80
        tag, count = struct.unpack_from("<II", b, 4)
        op, at, n = b[15], struct.unpack_from(">I", b, 17)[0], struct.unpack_from(">H", b, 22)[0]
        assert op in (TEST, READ, CHIP) and (op != READ or count == n * 512)
        data = {TEST: b"", CHIP: b"ONAN" + bytes(12)}.get(op)
        if data is None:
            data = b"".join(bytes(disk.get(at + i, bytes(512))) for i in range(n))
        queue.append(data)
        queue.append(b"USBS" + struct.pack("<IIB", tag, 0, 0))

    def receive(n):
        while not queue[0]:
            queue.pop(0)
        part, queue[0] = queue[0][:min(n, 200)], queue[0][min(n, 200):]
        return part

    return send, receive


def main():
    if "--test" in sys.argv:
        for half, volume in ((0x14000, 0x8C000), (0x12800, 0x25000)):
            assert survey(Loader(*fake(half, volume)), lambda s: None) == (half, volume)
        assert kind(bytes(512)) is None and kind(b"\xFF" * 512) is None
        print("rescue_read: ok")
        return
    lines = []

    def out(s):
        print(s, flush=True)
        lines.append(s)

    survey(Loader(*windows()), out)
    if len(sys.argv) > 1:
        with open(sys.argv[1], "w") as f:
            f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
