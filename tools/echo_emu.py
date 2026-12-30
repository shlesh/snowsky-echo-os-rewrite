"""A SNOWSKY ECHO in software, as far as starting an image needs one: the boot ROM's copying, the memory, the pins, the
screen, the buttons and the watchdog. It runs the finished image file, so the packing is tested with the code.

Every register write passes check(): one that a real ECHO must never see stops the run (Harm). Waiting is skipped:
a call of delay_us() only moves the clock on. Needs unicorn (pip install unicorn).
"""
import struct, zlib

from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB, Uc, UcError
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_MSP, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP

RAM, RAM_SIZE = 0x03000000, 0xA0000
GPIO = {0x40160000: 0, 0x40170000: 1, 0x50030000: 2}
CRU, WDT, ADC, PWM, GRF, PMU, SCS = 0x40180000, 0x40120000, 0x400D0000, 0x400F0000, 0x50010000, 0x50020000, 0xE000E000
W, H, TOP = 480, 222, 49                     # the picture and its first row on the panel
# what no program may drive: inputs on the ECHO, where another chip can hold the line
INPUTS = {(0, 11), (0, 12), (0, 13), (1, 11), (2, 3), (2, 5), (2, 8), (2, 9)}


class Harm(Exception):
    pass


class Reset(Exception):
    """The chip was reset; rescue: the ROM's marks for the USB rescue mode were set."""

    def __init__(self, rescue):
        super().__init__("reset")
        self.rescue = rescue


def pack_png(rows, w, h):
    raw = b"".join(b"\0" + r for r in rows)
    part = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return (b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
            part(b"IDAT", zlib.compress(raw)) + part(b"IEND", b""))


class Echo:
    usb = True                               # on battery (False) the player goes off when its power pin is let go

    def __init__(self, image, delay_us):
        self.us, self.stop, self.error, self.fed, self.log = 0, None, None, None, []
        self.regs = {p: {} for p in (CRU, WDT, ADC, PWM, GRF, PMU, SCS)}
        self.out, self.dir = [0, 0, 0], [0, 0, 0]
        self.inputs = {(0, 11): 1, (0, 13): 0, (2, 3): 0, (2, 5): 0, (2, 8): 0}
        self.adc = {0: 800, 1: 1023, 2: 1023, 3: 1023}
        self.cmds, self.args, self.frame = [], [], bytearray(W * H * 2)
        self.win, self.at, self.half = [0, W - 1, TOP, TOP + H - 1], None, None
        self.outside = self.drawn = 0        # pixels off the picture, pixels in it
        self.uc = uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        self.memory(uc)
        uc.mem_write(RAM, b"\xA5" * RAM_SIZE)   # (leftovers, never zeros: a forgotten start value shows)
        for page in sorted(list(GPIO) + list(self.regs)):
            uc.mmio_map(page, 0x1000, self.read, page, self.write, page)
        for a in delay_us:
            uc.hook_add(UC_HOOK_CODE, self.waited, begin=a, end=a)
        self.start(image)

    def memory(self, uc):
        uc.mem_map(RAM, RAM_SIZE)

    # ---- the boot ROM: row 0 the code, row 1 the initialised data, then the entry in the data's first words
    def start(self, d):
        if d[0x1F8:0x200] != b"RKnanoFW" or struct.unpack_from("<I", d, 0x0C)[0] != 0x76543210:
            raise Harm("no firmware header")
        size = struct.unpack_from("<I", d, 0x1F4)[0]
        if d[size:size + 0x200] != d[:0x200]:
            raise Harm("the header's copy is not where the header says")
        src, dst, n, data = struct.unpack_from("<4I", d, 0x208)
        dst1, n1, zero, nz = struct.unpack_from("<4I", d, 0x218)
        at = lambda ram: ram - 0x03050000 + 0x200
        if at(data) + n1 > size:
            raise Harm("the data is outside the image")
        self.uc.mem_write(dst, d[at(src):at(src) + n])
        self.uc.mem_write(dst1, d[at(data):at(data) + n1])
        self.uc.mem_write(zero, bytes(nz))
        sp, self.pc = struct.unpack("<II", self.uc.mem_read(0x03004000, 8))
        self.uc.reg_write(UC_ARM_REG_MSP, sp)
        self.uc.reg_write(UC_ARM_REG_SP, sp)

    def run(self, until, limit=3_000_000_000):
        """Runs until until() says so (asked at every wait)."""
        self.until, self.error, self.stop = until, None, None
        try:
            self.uc.emu_start(self.pc | 1, 0, 0, limit)
        except UcError as e:
            if not self.error:
                pc = self.uc.reg_read(UC_ARM_REG_PC)
                self.error = Harm("%s at 0x%08X" % (e, pc))
        self.pc = self.uc.reg_read(UC_ARM_REG_PC)
        if self.error:
            raise self.error
        if not self.stop:
            raise Harm("it never got there")

    def safe(self):
        """The way back is set: the ROM's mark for the rescue mode, and the watchdog."""
        return self.fed is not None and self.regs[PMU].get(0x4C) == 0x18AF

    def fail(self, e):
        self.error = self.error or e
        self.uc.emu_stop()

    def waited(self, uc, at, size, _):
        if uc.reg_read(UC_ARM_REG_SP) < RAM + 0x400:
            return self.fail(Harm("the stack is nearly full"))
        self.us += uc.reg_read(UC_ARM_REG_R0)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))
        if self.fed is not None and self.us - self.fed > 4_000_000:
            self.fail(Harm("the watchdog was not fed for 4 s"))
        if self.until():
            self.stop = True
            uc.emu_stop()

    # ---- registers
    def read(self, uc, o, size, page):
        if page in GPIO:
            port = GPIO[page]
            if o == 0x00:
                return self.out[port]
            if o == 0x04:
                return self.dir[port]
            if o == 0x50:
                v = self.out[port] & self.dir[port]
                for (p, n), level in self.inputs.items():
                    if (p, n) == (0, 11) and self.regs[GRF].get(0x14, 0) & 8:
                        level = 0                # (the card's line without its pull, as on a real ECHO)
                    if p == port and not self.dir[port] >> n & 1:
                        v |= level << n
                return v
        if page == ADC:
            return {0: self.adc[self.regs[ADC].get(8, 0) & 3], 4: 0}.get(o, self.regs[ADC].get(o, 0))
        return self.regs[page].get(o, 0)

    def write(self, uc, o, size, v, page):
        try:
            if page == 0x40160000 and o == 0:
                return self.gpio(0, 0, v)
            self.check(page, o, v)
            if page in GPIO:
                self.gpio(GPIO[page], o, v)
            elif page in (CRU, GRF, PMU):    # the upper half says which bits of the lower one change
                old, mask = self.regs[page].get(o, 0), v >> 16
                self.regs[page][o] = old & ~mask | v & mask
            else:
                self.regs[page][o] = v
            if page == WDT and (o, v) == (0x0C, 0x76):
                self.fed = self.us
            elif page == WDT and o == 0 and not v & 1:
                self.fed = None
            elif page == SCS and o == 0xD0C and v & 4:
                tag = bytes(uc.mem_read(RAM + RAM_SIZE - 16, 16))
                raise Reset(self.regs[PMU].get(0x4C) == 0x18AF and tag == b"NanoCRebootFlag\0")
        except (Harm, Reset) as e:
            self.fail(e)

    def check(self, page, o, v):
        if page in GPIO and o == 0x04:
            port = GPIO[page]
            for p, n in INPUTS:
                if p == port and v >> n & 1:
                    raise Harm("GPIO%d.%d is driven, it is an input on the ECHO" % (p, n))
        elif page in GPIO and o != 0x00:
            raise Harm("write to GPIO register +0x%02X" % o)
        elif page == WDT and o == 0 and v & 1 and self.regs[PMU].get(0x4C) != 0x18AF:
            raise Harm("the watchdog runs before the way back is set")

    def power_gone(self):
        return Harm("the power pin is let go")

    def level(self, port, n):
        """What the program drives the pin to; None: an input."""
        return self.out[port] >> n & 1 if self.dir[port] >> n & 1 else None

    def gpio(self, port, o, v):
        if port == 0 and o == 0:             # the panel's bus: a byte at each rise of its clock line
            was = self.out[0]
            if v & ~was & self.dir[0] & 1 << 24:
                self.byte(v >> 16 & 0xFF, v >> 25 & 1)
            if not (v ^ was) & 0xFC00FFFF:   # (only bus lines changed)
                self.out[0] = v
                return
        old = [(n, self.level(port, n)) for n in range(32)]
        if o == 0x04:
            self.dir[port] = v
        else:
            self.out[port] = v
        for n, was in old:
            now = self.level(port, n)
            if now != was and not (port == 0 and 16 <= n <= 25):
                if now is not None and not self.safe():
                    raise Harm("GPIO%d.%d is driven before the way back is set" % (port, n))
                self.log.append((self.us, port, n, now, self.drawn))
                if (port, n) == (2, 15) and was == 1 and now == 0:
                    self.cmds.clear()        # the panel forgets everything at its reset
        if self.regs[PMU].get(0x4C) != 0x18AF and self.level(2, 6) == 0:
            raise self.power_gone()

    # ---- the panel
    def byte(self, b, data):
        if self.out[0] >> 15 & 1 or not self.dir[0] >> 15 & 1:
            raise Harm("the screen is written to while it is not selected")
        if not data:
            self.args = []
            self.cmds.append((b, self.args, self.us))
            if b == 0x2C:
                self.at, self.half = [self.win[0], self.win[2]], None
            return
        if self.cmds and self.cmds[-1][0] == 0x2C:
            if self.half is None:
                self.half = b
                return
            x, y = self.at[0], self.at[1] - TOP
            if 0 <= x < W and 0 <= y < H:
                self.frame[(y * W + x) * 2:(y * W + x) * 2 + 2] = bytes((self.half, b))
                self.drawn += 1
            else:
                self.outside += 1
            self.half = None
            self.at[0] += 1
            if self.at[0] > self.win[1]:
                self.at = [self.win[0], self.at[1] + 1]
            return
        self.args.append(b)
        cmd = self.cmds[-1][0] if self.cmds else 0
        if cmd in (0x2A, 0x2B) and len(self.args) == 4:
            i = 0 if cmd == 0x2A else 2
            self.win[i:i + 2] = struct.unpack(">HH", bytes(self.args))

    def direction(self):
        """The panel's last MADCTL (36). With bit 6 the rows run from the bottom up, seen on a real ECHO."""
        return ([a for c, a, _ in self.cmds if c == 0x36 and a] or [[0]])[-1][0]

    def picture(self):
        rows = []
        for y in range(H):
            row = bytearray()
            for (p,) in struct.iter_unpack(">H", self.frame[y * W * 2:(y + 1) * W * 2]):
                row += bytes(((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31))
            rows.append(bytes(row))
        return pack_png(rows[::-1] if self.direction() & 0x40 else rows, W, H)
