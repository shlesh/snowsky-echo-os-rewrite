"""A computer at the other end of the USB cable, for tools/echo_full.py: the registers of the player's USB block as its
driver uses them (firmware/drivers/usb_msc_rknanoc.c), and a computer that finds the disk, reads it and writes to it.

A computer only sees a player that is a device: not a host by the block's own setting (GUSBCFG bit 29), nor by the
chip's (UOC_CON1, bit 9 with bit 10 clear), the PHY awake and its pull-up on (DCTL bit 1 clear)."""
import struct

GRF, CRU = 0x50010000, 0x40180000
GUSBCFG, GINTSTS, GRXSTSP, DCTL = 0x0C, 0x14, 0x20, 0x804
RXFLVL, RESET, ENUM = 1 << 4, 1 << 12, 1 << 13
ENABLE, STALL = 1 << 31, 1 << 21
SEEN, SPEED = 100_000, 10_000                # us from the pull-up to the reset, and to the speed


class Computer:
    def __init__(self, player, work=None):
        """work(self): a generator, what the computer does once it has found the player; None: nobody is there."""
        self.p, self.work = player, work
        self.found, self.done = 0, False     # how often the player was found; the work came to its end
        self.reset()

    def reset(self):
        self.r, self.rx, self.words, self.sent = {}, [], [], {0: b"", 1: b""}
        self.job = self.op = self.at = None
        self.speed, self.tag = 512, 0

    def host(self):
        c = self.p.regs[GRF].get(0xB4, 0)
        return bool(self.r.get(GUSBCFG, 0) >> 29 & 1 or c >> 9 & 1 and not c >> 10 & 1)

    def linked(self):
        awake = not self.p.regs[GRF].get(0xB4, 0) & 1 and not self.p.regs[CRU].get(0xC0, 0) & 7
        return self.p.cable and awake and not self.host() and not self.r.get(DCTL, 2) >> 1 & 1

    # ---- the block's registers
    def read(self, o):
        self.p.us += 0.05
        self.turn()
        if 0x1000 <= o:                      # what has arrived, a word at a time
            if not self.words:
                raise ValueError("the USB driver reads more than has arrived")
            return self.words.pop(0)
        if o == GINTSTS:
            return self.r.get(o, 0) & ~RXFLVL | bool(self.rx) * RXFLVL
        if o == GRXSTSP and self.rx:
            st, data = self.rx.pop(0)
            data += bytes(-len(data) % 4)
            self.words += struct.unpack("<%dI" % (len(data) // 4), data)
            if st >> 17 in (3, 4):           # taking these out of the queue is what sets the endpoint's "done"
                o = 0xB08 + 32 * (st & 15)
                self.r[o] = self.r.get(o, 0) | (8 if st >> 17 == 4 else 1)
            return st
        if o == 0x10:
            return 0x80000000                # the bus is idle, no reset or flush under way
        return {0x2C: 0x00080200, 0x4C: 0x024001E8, 0x50: 1 << 25, 0x918: 0x200, 0x938: 0x200, 0x808: 0}.get(o, self.r.get(o, 0))

    def write(self, o, v):
        if 0x1000 <= o:
            self.sent[(o - 0x1000) >> 12] += struct.pack("<I", v)
        elif o == GINTSTS or o & 0xD1F == 0x908:          # a 1 clears
            self.r[o] = self.r.get(o, 0) & ~v
        else:
            if o in (0x900, 0x920) and v & ENABLE:
                self.sent[(o - 0x900) >> 5] = b""
            self.r[o] = v
        self.turn()

    # ---- the computer
    def turn(self):
        if not self.linked() or not self.work:
            if self.at is not None:          # pulled out, or the player let go of the bus
                self.job = self.op = self.at = None
            return
        if self.at is None:
            self.at, self.job, self.op = self.p.us + SEEN, None, "reset"
        while self.op and self.p.us >= self.at:
            if self.op == "reset":
                self.r[GINTSTS] = self.r.get(GINTSTS, 0) | RESET
                self.op, self.at = "speed", self.p.us + SPEED
            elif self.op == "speed":
                if self.r.get(GINTSTS, 0) & RESET:
                    return                   # (the player has not noticed the reset yet)
                self.r[GINTSTS] = self.r.get(GINTSTS, 0) | ENUM
                self.found += 1
                self.job, self.at = self.work(self), self.p.us + SPEED
                self.op = next(self.job)
            else:
                answer = self.try_op(*self.op)
                if answer is None:
                    return
                try:
                    self.op = self.job.send(answer)
                except StopIteration:
                    self.op, self.done = None, True

    def arrive(self, kind, ep, data=b""):
        self.rx.append((kind << 17 | len(data) << 4 | ep, data))

    def try_op(self, kind, ep, data):
        """One step on the bus: its answer, None while the player is not ready. An answer of False: the player refuses."""
        if kind == "setup":
            self.r[0x900] = self.r.get(0x900, 0) & ~STALL
            self.r[0xB00] = self.r.get(0xB00, 0) & ~STALL
            self.arrive(6, 0, data)
            self.arrive(4, 0)
            return True
        if kind == "wait":
            if ep != "until":
                self.op, self.at = ("wait", "until", 0), self.p.us + data * 1000
                return None
            return True
        ctl, size = (0x900, 0x910) if kind == "in" else (0xB00, 0xB10)
        ctl, size = ctl + 32 * ep, size + 32 * ep
        c, n = self.r.get(ctl, 0), self.r.get(size, 0) & 0x7FFFF
        if c & STALL:
            return False
        if not c & ENABLE:
            return None
        if kind == "in":
            if len(self.sent[ep]) < n:
                return None
            got = self.sent[ep][:n]
            self.r[ctl] = c & ~ENABLE
            self.r[ctl + 8] = self.r.get(ctl + 8, 0) | 1
            return got
        if ep and len(data) > n:
            raise ValueError("the player waits for %d bytes, %d come" % (n, len(data)))
        step = self.speed if ep else 64
        for i in range(0, max(len(data), 1), step):
            self.arrive(2, ep, data[i:i + step])
        self.arrive(3, ep)
        self.r[ctl] = c & ~ENABLE
        return True

    # ---- what a computer does, for work(): yield from these
    def control(self, kind, request, value, index=0, length=0):
        """A request to the player itself; its answer, False when it is refused."""
        yield "setup", 0, struct.pack("<BBHHH", kind, request, value, index, length)
        got = yield "in", 0, None
        if kind & 0x80 and got is not False:
            yield "out", 0, b""
        return got

    def find(self):
        """As every computer starts: who are you, an address, what can you do, go. How many disks there are."""
        who = yield from self.control(0x80, 6, 0x100, 0, 64)
        yield from self.control(0, 5, 9)
        yield "wait", 0, 5
        what = yield from self.control(0x80, 6, 0x200, 0, 255)
        self.who, self.what = bytes(who), bytes(what)
        yield from self.control(0, 9, 1)
        return (yield from self.control(0xA1, 0xFE, 0, 0, 1))[0] + 1

    def disk(self, lun, command, want=0, data=b""):
        """A SCSI command to one of the disks: (it went well, what came back)."""
        self.tag += 1
        yield "out", 1, struct.pack("<4sIIBBB", b"USBC", self.tag, want or len(data), 0x80 * bool(want), lun,
                                    len(command)) + command.ljust(16, b"\0")
        got = b""
        while len(got) < want:
            part = yield "in", 1, None
            if part is False:
                yield from self.control(2, 1, 0, 0x81)
                break
            got += part
        while data:
            while not self.r.get(0xB20, 0) & (ENABLE | STALL):
                yield "wait", 0, 0.01
            n = self.r.get(0xB30, 0) & 0x7FFFF
            if (yield "out", 1, data[:n]) is False:
                yield from self.control(2, 1, 0, 1)
                break
            data = data[n:]
        end = yield "in", 1, None
        if end is False or len(end) != 13 or end[:4] != b"USBS" or struct.unpack("<I", end[4:8])[0] != self.tag:
            raise ValueError("the disk's answer to %s is broken: %s" % (command.hex(), end))
        return end[12] == 0, bytes(got)

    def size(self, lun):
        ok, b = yield from self.disk(lun, b"\x25" + bytes(9), 8)
        last, each = struct.unpack(">II", b)
        return last + 1 if ok and each == 512 else None

    def load(self, lun, at, n):
        return (yield from self.disk(lun, struct.pack(">BBIBHB", 0x28, 0, at, 0, n, 0), n * 512))

    def store(self, lun, at, data):
        return (yield from self.disk(lun, struct.pack(">BBIBHB", 0x2A, 0, at, 0, len(data) // 512, 0), 0, data))[0]

    def eject(self, lun):
        return (yield from self.disk(lun, bytes((0x1B, 0, 0, 0, 2, 0))))[0]
