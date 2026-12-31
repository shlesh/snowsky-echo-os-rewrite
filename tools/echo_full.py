"""A SNOWSKY ECHO in software for the full firmware: tools/echo_emu.py's player with a timer interrupt, the storage chip,
an SD card slot, the I2C buses, the USB cable's sense line, the decoders' core and the sound output (what the DMA sends
to the sound chips is kept, to be compared with the music file).

Time is made up: a wait moves the clock on, so does each access to the storage and each look at the timer. The program's
own arithmetic takes no time, so nothing here says how fast it is on a player.
"""
import ctypes, re, struct, subprocess

from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB, UC_PROT_ALL, Uc, UcError
from unicorn.arm_const import (UC_ARM_REG_IPSR, UC_ARM_REG_LR, UC_ARM_REG_MSP, UC_ARM_REG_PC, UC_ARM_REG_PRIMASK,
                               UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R12,
                               UC_ARM_REG_SP, UC_ARM_REG_XPSR)

from echo_usb import Computer
from echo_emu import CRU, GPIO, GRF, PMU, RAM, RAM_SIZE, SCS, WDT, Echo, Harm, Reset

SECTORS, FW1, FW2, MUSIC = 15269888, 0x2000, 0x16000, 0x8E000     # docs/ECHO.md, Storage layout
TICK = 10_000                                # us between two timer interrupts
BACK = 0x20000000                            # where an interrupt handler returns to
FRAME = (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R12, UC_ARM_REG_LR)
R = [UC_ARM_REG_R0 + i for i in range(13)]
BRAM, BRAM_SIZE, BCODE = 0x01000000, 0x60000, 0x20000     # the decoders' core's memory; it sees the start at 0 too
MBOX, HIFI, DMA2, TIMER, I2S, CODEC = 0x40110000, 0x01060000, 0x01070000, 0x400E0000, 0x40030000, 0x40090000
# the clock the sound chips get, by the codec PLL's four settings (firmware/drivers/dac_cs43131.c)
MCLK = {(0, 0x30, 0x32, 8): 4096000, (3, 0x12, 0x19, 3): 5644800, (0, 0x18, 0x19, 10): 6144000, (0, 0x60, 0x32, 8): 8192000,
        (6, 0x24, 0x19, 3): 11288960, (0, 0x30, 0x19, 10): 12288000, (0, 0x30, 0x19, 9): 24576000,
        (4, 0x49, 0x19, 3): 22577664}
NEVER = float("inf")
UART1 = 0x400B0000
EMMC, SDMMC, I2C0, I2C1, USB, DMA, VOP = 0x60030000, 0x60020000, 0x40040000, 0x40050000, 0x60080000, 0x60000000, 0x60070000


class Off(Exception):
    """The player switched itself off."""


class Card:
    """A DW-MMC controller with a card behind it (None: an empty slot). Commands finish at once, a write keeps the card
    busy for a while. Its registers must not be used without its bus clock: a real ECHO's log fits every one of them
    reading as the last one used (2026-12-31: a card that was there was taken for pulled out)."""
    WORDS = 32

    def __init__(self, player, medium, sd):
        self.p, self.m, self.sd = player, medium, sd
        self.r = {0x4C: (self.WORDS - 1) << 16}
        self.ints, self.resp, self.fifo, self.want, self.at, self.busy = 0, [0] * 4, [], 0, 0, 0
        self.app = self.pattern = None
        self.got, self.words = bytearray(), 0
        self.reads = self.writes = 0

    def clocked(self, o):
        if self.p.regs[CRU].get(0x98, 0) >> (11 if self.sd else 12) & 1:
            raise Harm("the %s's register +0x%X is used while its clock is off" % ("card" if self.sd else "storage", o))

    def read(self, o):
        self.clocked(o)
        if o >= 0x200:
            if not self.words:
                raise Harm("the storage's buffer is read while it is empty")
            self.words -= 1
            v = self.fifo[-1 - self.words]
            return v
        if o == 0x44:
            return self.ints
        if o == 0x48:
            self.p.us += 1
            n = min(self.words, self.WORDS)
            return n << 17 | (n == 0) << 2 | (self.p.us < self.busy) << 9
        if 0x30 <= o < 0x40:
            return self.resp[(o - 0x30) // 4]
        if o == 0x2C:
            return self.r.get(o, 0) & 0x7FFFFFFF     # taken at once
        if o == 0x00:
            return self.r.get(o, 0) & ~7
        return self.r.get(o, 0)

    def write(self, o, v):
        self.clocked(o)
        if o >= 0x200:
            self.got += struct.pack("<I", v)
            if len(self.got) == self.want:
                self.store()
            elif len(self.got) > self.want:
                raise Harm("more is written to the storage than was announced")
        elif o == 0x44:
            self.ints &= ~v
        else:
            self.r[o] = v
            if o == 0x2C and v >> 31 and not v >> 21 & 1:
                self.command(v & 63, self.r.get(0x28, 0), v)

    def store(self):
        self.ints |= 8
        if self.pattern is None:
            self.pattern = bytes(self.got)
            return
        for i in range(0, self.want, 512):
            self.m.write(self.at + i // 512, bytes(self.got[i:i + 512]))
            self.writes += 1
        self.busy = self.p.us + 800

    def give(self, data):
        self.fifo = struct.unpack("<%dI" % (len(data) // 4), data)
        self.words = len(self.fifo)
        self.ints |= 8

    def command(self, n, arg, flags):
        app, self.app = self.app, None
        self.p.us += 20
        self.ints |= 4
        if self.m is None or (n == 8 and not flags & 0x200 and not self.sd) or (n == 55 and not self.sd):
            self.ints |= 0x100               # nobody answers
            return
        count = self.r.get(0x20, 0)
        if n in (17, 18, 24, 25) and arg + count // 512 > self.m.sectors:
            raise Harm("storage command %d outside the chip: sector %d" % (n, arg))
        self.resp = [0x900, 0, 0, 0]
        if n == 0:
            self.words = 0
        elif n == 8 and self.sd:
            self.resp = [arg, 0, 0, 0]
        elif n == 55:
            self.app = True
        elif n == 1 or (n == 41 and app):
            self.resp = [0xC0FF8000, 0, 0, 0]
        elif n == 3 and self.sd:
            self.resp = [0x12340000, 0, 0, 0]
        elif n == 9 and self.sd:             # CSD 2.0
            c = self.m.sectors // 1024 - 1
            self.resp = [0, (c & 0xFFFF) << 16, 0x5B590000 | c >> 16, 0x400E0032]
        elif n == 9:                         # an eMMC of version 4: its size is in the EXT_CSD
            self.resp = [0, 0xFFFF0000 & 0x3FF << 22, 0x0F5903FF, 0xD0000000 | 4 << 26]
        elif n == 8:
            self.give(bytes(212) + struct.pack("<I", self.m.sectors) + bytes(296))
        elif n == 19:
            self.got, self.want, self.pattern = bytearray(), count, None
        elif n == 14:
            self.give(bytes(b ^ 0xFF for b in self.pattern))
        elif n in (17, 18):
            if self.r.get(0x18, 0) and self.r[0x18] not in (0x10000, 1):
                raise Harm("storage bus width %X" % self.r[0x18])
            self.give(b"".join(self.m.read(arg + i) for i in range(count // 512)))
            self.reads += count // 512
            self.p.us += count // 512 * 25
        elif n in (24, 25):
            self.got, self.want, self.at = bytearray(), count, arg
            self.pattern = self.pattern or b"-"
            self.p.us += count // 512 * 25
        elif n not in (2, 3, 6, 7, 12, 13, 16, 42):
            raise Harm("storage command %d" % n)


class Medium:
    """Sectors: a file under it, and what has been written, which never reaches that file. floor: the first sector
    that may be written."""

    def __init__(self, sectors, path=None, start=0, floor=0):
        self.sectors, self.start, self.floor, self.new = sectors, start, floor, {}
        self.low = 0                          # sectors read below the floor: code and data of the firmware
        self.open, self.log, self.lost = range(0), [], {}    # sectors below the floor that may be written as well; what
                                              # was written there, in order; {sector: how many writes to it get lost}
        self.f = open(path, "rb") if path else None

    def put(self, lba, data):
        data += bytes(-len(data) % 512)
        for i in range(0, len(data), 512):
            self.new[lba + i // 512] = data[i:i + 512]

    def read(self, lba):
        self.low += lba < self.floor
        d = self.new.get(lba)
        if d is None:
            d = b""
            if self.f and lba >= self.start:
                self.f.seek((lba - self.start) * 512)
                d = self.f.read(512)
            d += bytes(512 - len(d))
        return d

    def write(self, lba, data):
        if lba < self.floor:
            if lba not in self.open:
                raise Harm("the firmware writes storage sector 0x%X, below the music storage" % lba)
            if self.lost.get(lba, 0):
                self.lost[lba] -= 1
                return
            self.log.append((lba, data))
        self.new[lba] = data


class I2C:
    """The RK30 I2C block; chips: {address: registers} (address as it is sent for a write)."""

    def __init__(self, chips, wide):
        self.r, self.ipd, self.chips, self.wide, self.sent = {}, 0, chips, wide, []

    def read(self, o):
        if o == 0x1C:
            return self.ipd
        if 0x200 <= o < 0x220:
            return self.rx[(o - 0x200) // 4]
        return self.r.get(o, 0)

    def write(self, o, v):
        if o == 0x1C:
            self.ipd &= ~v
            return
        self.r[o] = v
        if o == 0x00:
            self.ipd |= (v >> 3 & 1) << 4 | (v >> 4 & 1) << 5
        elif o == 0x10 and v:                # send v bytes
            b = b"".join(struct.pack("<I", self.r.get(0x100 + 4 * i, 0)) for i in range((v + 3) // 4))[:v]
            chip = self.chips.get(b[0])
            self.ipd |= 4 if chip is not None else 0x40
            if chip is not None:
                self.sent.append(b)
                if self.wide:                # three bytes of register address, a control byte, the values
                    self.map = int.from_bytes(b[1:4], "big")
                    for i, x in enumerate(b[5:]):
                        chip[self.map + i] = x
                else:
                    for i, x in enumerate(b[2:]):
                        chip[b[1] + i] = x
        elif o == 0x14 and v:                # address, register, read v bytes
            chip = self.chips.get(self.r.get(0x08, 0) & 0xFE)
            if chip is None:
                self.ipd |= 0x40
                return
            reg = self.map if self.wide else self.r.get(0x0C, 0) & 0xFF
            d = bytes(chip.get(reg + i, 0) for i in range(v))
            d += bytes(32 - len(d))
            self.rx = struct.unpack("<8I", d)
            self.ipd |= 8


class Bluetooth:
    """The Bluetooth module on its serial port, and headphones near it: {address: name}. It answers as real ones did
    by the notes in firmware/drivers/bt_jieli.c and firmware/services/bt_proto.h: silent on CQ while nothing is
    connected, CLOK to a disconnect, CTOK when the headphones go by themselves. As a real ECHO's log says (2026-12-31)
    it answers CKKK 110 ms after a command, and not at all to two at once, which it seems not to understand; and there is
    no sound (loud) until it is told that something plays."""

    def __init__(self, player, near):
        self.p, self.near = player, near
        self.on, self.link, self.line, self.loud, self.shut = False, None, 0, False, 0
        self.out, self.fifo, self.got = [], [], bytearray()      # to come: (when, byte); come; what is being taken in
        self.sent, self.lost = [], []                            # commands understood; not understood
        self.at = []                                             # and when they came, in us

    def due(self):
        return min(self.out[0][0] if self.out else NEVER, self.shut if self.got else NEVER)

    def step(self, us):
        if self.got and us >= self.shut:
            f, self.got = bytes(self.got), bytearray()
            if len(f) == (10 if f[1:2] in (b"L", b"H") and f[2:4] == b"06" else 5):
                self.sent.append(f)
                self.at.append(self.p.us)
                if f[1:2] != b"Q":
                    self.say(10, b"CKKK")
                self.frame(f[1:2], f[4:], f[3])
            else:
                self.lost.append(f)
        while self.out and self.out[0][0] <= us:
            self.fifo.append(self.out.pop(0)[1])

    def say(self, ms, data):
        t = max(self.p.us + ms * 1000, self.out[-1][0] + 30000 if self.out else 0)
        self.out += [(t + 87 * i, b) for i, b in enumerate(data)]

    def device(self, head, mac):
        name = self.near[mac].encode()
        return head + b"%02d" % (6 + len(name)) + mac + name

    def power(self, on):
        if on != self.on:
            self.on, self.link, self.out, self.fifo, self.got, self.loud = on, None, [], [], bytearray(), False
            if on:
                self.say(400, b"CV15")

    def read(self, o):
        if o == 0x7C:
            return 2 | bool(self.fifo) << 3
        if o == 0x0C:
            return self.line
        return self.fifo.pop(0) if o == 0 and self.fifo and not self.line & 0x80 else 0

    def write(self, o, v):
        if o == 0x0C:
            self.line = v
        elif o == 0 and not self.line & 0x80 and self.on:
            if not self.got:
                self.shut = self.p.us + 100_000
            self.got.append(v & 0xFF)
            if self.got[0] != 0x43:
                raise Harm("the Bluetooth module is sent %s" % self.got.hex())

    def frame(self, c, mac, v):
        if c == b"S":
            for m in self.near:
                self.say(300, self.device(b"CS", m))
            self.say(1500, b"CSEN")
        elif c == b"L" and mac in self.near:
            self.link = mac
            self.say(900, b"CLOK")
        elif c == b"L":
            self.say(1500, b"CLER")
        elif c == b"Q" and self.link:
            self.say(15, self.device(b"CQO", self.link))
        elif c == b"Y":
            self.loud = v > 0
        elif c == b"T":
            self.link = None
            self.say(60, b"CLOK")

    def gone(self):
        """The connected headphones are switched off; what it returns, given to near again, brings them back."""
        d = {self.link: self.near.pop(self.link)}
        self.link = None
        self.say(5, b"CTOK")
        return d


class Timer:
    """A core's own timer and interrupt switch (SysTick, PRIMASK): next, when it fires; pending, fired and not served."""

    def __init__(self):
        self.on, self.next, self.pending, self.free, self.start = False, NEVER, False, False, 0

    def control(self, v, us):
        """A write to its control register: on, and with an interrupt or (free) only counting."""
        self.on, self.pending, self.free, self.start = bool(v & 1), False, not v & 2, us
        self.next = us + TICK if v & 3 == 3 else NEVER


class Decoder:
    """The second core. It runs until it sleeps or only waits for the first one, then its time is over until its next
    timer interrupt: like the first core's, its arithmetic takes no time."""

    def __init__(self, player):
        self.p, self.t, self.regs, self.spins = player, Timer(), {}, False
        self.uc = uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        uc.mem_map_ptr(0, BCODE, UC_PROT_ALL, player.bram)
        uc.mem_map_ptr(BRAM, BRAM_SIZE, UC_PROT_ALL, player.bram)
        uc.mem_map_ptr(RAM, RAM_SIZE, UC_PROT_ALL, player.ram)
        for page in (SCS, MBOX, HIFI, DMA2, CRU, TIMER):     # (HIFI, the accelerator, and its DMA do nothing)
            uc.mmio_map(page, 0x10000 if page == HIFI else 0x1000, self.read, page, self.write, page)
        uc.mem_map(BACK, 0x1000)
        uc.mem_write(BACK, b"\xFE\xE7" * 2)
        uc.hook_add(UC_HOOK_CODE, self.returned, begin=BACK, end=BACK + 2)
        code = bytes(player.bram)[:BCODE]
        sp, self.pc = struct.unpack_from("<II", code)
        uc.reg_write(UC_ARM_REG_SP, sp)
        for op, hook in (b"\x30\xBF", self.halted), (b"\x62\xB6", self.unmask):
            at = code.find(op)
            while at >= 0:
                if not at & 1:
                    uc.hook_add(UC_HOOK_CODE, hook, begin=at, end=at)
                at = code.find(op, at + 1)
        self.why = self.error = None

    def stopnow(self, why):
        self.why = self.why or why
        self.uc.emu_stop()

    def halted(self, uc, at, size, _):
        uc.reg_write(UC_ARM_REG_PC, at + 2 | 1)
        self.stopnow("wfi")

    def unmask(self, uc, at, size, _):
        if self.t.pending:
            uc.reg_write(UC_ARM_REG_PRIMASK, 0)
            uc.reg_write(UC_ARM_REG_PC, at + 2 | 1)
            self.stopnow("irq")

    def returned(self, uc, at, size, _):
        self.stopnow("back")

    def read(self, uc, o, size, page):
        if page == CRU:
            return self.p.read(self.p.uc, o, size, CRU)
        if page == TIMER:
            return self.p.clock24(o)
        if page == SCS and o == 0x18:
            self.p.us += 0.05
            return self.p.count(self.t, self.regs.get((SCS, 0x14), 0), 12)
        if page == SCS and o == 0xD04:
            return self.t.pending << 26
        return self.regs.get((page, o), 0)

    def write(self, uc, o, size, v, page):
        if page == CRU:
            return self.p.write(self.p.uc, o, size, v, CRU)
        self.regs[page, o] = v
        if page == SCS and o == 0x10:
            self.t.control(v, self.p.us)
        elif page == MBOX:
            self.stopnow("spin")

    def go(self, pc):
        self.why = None
        try:
            self.uc.emu_start(pc | 1, 0xFFFFFFF0, count=400_000_000)
        except UcError as e:
            self.error = self.error or Harm("the decoders' core: %s at 0x%08X" % (e, self.uc.reg_read(UC_ARM_REG_PC)))
        if self.error:
            raise self.error
        if not self.why:
            raise Harm("the decoders' core hangs at 0x%08X" % self.uc.reg_read(UC_ARM_REG_PC))
        return self.why

    def run(self):
        """Up to its next sleep; when it wants to run again."""
        t = self.t
        while True:
            if self.p.us >= t.next:
                t.pending, t.next = True, max(t.next + TICK, self.p.us)
            if t.pending and not self.uc.reg_read(UC_ARM_REG_PRIMASK) & 1:
                t.pending = False
                interrupt(self.uc, struct.unpack("<I", self.uc.mem_read(15 * 4, 4))[0], self.go)
            why = self.go(self.pc)
            self.pc = self.uc.reg_read(UC_ARM_REG_PC)
            if why == "spin":                # (stopped in a store, which is done: on with the next instruction)
                self.pc += 4 if self.uc.mem_read(self.pc, 2)[1] >> 3 > 0x1C else 2
                return self.p.us + 20
            if why == "wfi" and not t.pending and self.p.us < t.next:
                return t.next


def interrupt(uc, at, go, n=15):
    """The timer's interrupt (or number n), from its entry to its return; go(pc) runs up to the next thing worth stopping for."""
    pc, sp = uc.reg_read(UC_ARM_REG_PC), uc.reg_read(UC_ARM_REG_SP)
    regs = [uc.reg_read(r) for r in R]
    lr, psr = uc.reg_read(UC_ARM_REG_LR), uc.reg_read(UC_ARM_REG_XPSR)
    frame = (sp - 32) & ~7
    uc.mem_write(frame, struct.pack("<8I", *regs[:4], regs[12], lr, pc & ~1, psr))
    uc.reg_write(UC_ARM_REG_SP, frame)
    uc.reg_write(UC_ARM_REG_LR, BACK | 1)
    uc.reg_write(UC_ARM_REG_XPSR, psr & ~0x0600FC00)         # (not in the middle of an IT block)
    uc.reg_write(UC_ARM_REG_IPSR, n)
    while go(at) != "back":
        at = uc.reg_read(UC_ARM_REG_PC)
    if [uc.reg_read(r) for r in R[4:12]] != regs[4:12] or uc.reg_read(UC_ARM_REG_SP) != frame:
        raise Harm("an interrupt does not give the registers back")
    for r, v in zip(R, regs):
        uc.reg_write(r, v)
    uc.reg_write(UC_ARM_REG_IPSR, 0)
    uc.reg_write(UC_ARM_REG_XPSR, psr)
    uc.reg_write(UC_ARM_REG_LR, lr)
    uc.reg_write(UC_ARM_REG_SP, sp)
    uc.reg_write(UC_ARM_REG_PC, pc | 1)


def bcd(v):
    return v // 10 << 4 | v % 10


class Player(Echo):
    cable = False
    faults = False                           # True: a fault goes to the firmware's handler, as on a player

    def __init__(self, image, elf, emmc, sd=None):
        names = subprocess.run(["arm-none-eabi-nm", "-S", elf], check=True, capture_output=True, text=True).stdout
        self.sym, self.size = {}, {}
        for a, size, kind, n in re.findall(r"^(\w+) (?:(\w+) )?(\w) (\S+)$", names, re.M):
            n = re.sub(r"\.(lto_priv|constprop|part|isra).*", "", n)
            if n not in self.sym:            # (a variable keeps its own address, code loses the Thumb bit)
                self.sym[n], self.size[n] = int(a, 16) & (~0 if kind in "bBdD" else ~1), int(size or "4", 16)
        code = subprocess.run(["arm-none-eabi-objdump", "-d", elf], check=True, capture_output=True, text=True).stdout
        irq_on = sorted({int(a, 16) for a in re.findall(r"^ *(\w+):.*\t(?:cpsie\ti|msr\tPRIMASK)", code, re.M)})
        wfi = sorted({int(a, 16) for a in re.findall(r"^ *(\w+):.*\twfi", code, re.M)})
        self.emmc, self.card = Card(self, emmc, False), Card(self, sd, True)
        clock = {0: 0, 2: bcd(5), 3: bcd(4), 4: bcd(21), 5: bcd(31), 6: 4, 7: bcd(12), 8: bcd(26)}
        self.locks = True                    # False: the PLL locks at 96 MHz only
        self.bt, self.irqs = None, 0         # a Bluetooth module (None: it never answers); interrupts let through
        self.i2c = {I2C0: I2C({0x60: {}, 0x66: {}}, True), I2C1: I2C({0xA2: clock}, False)}
        self.misc, self.usb = {}, Computer(self)             # (nobody there until it is given some work)
        self.t = Timer()
        self.b, self.b_next, self.block, self.block_end = None, NEVER, None, NEVER
        self.sound, self.played, self.rates = [], 0, []      # what the sound chips got: (rate, bytes); blocks; rates
        self.spin, self.sleep, self.why, self.once, self.stuck = 0, 0, None, False, 0
        self.low = RAM + 0x4000              # the deepest the stack has been
        super().__init__(image, [])
        uc = self.uc
        self.inputs[2, 3], self.inputs[2, 8], self.inputs[1, 11] = 1, 1, 1     # as read on a real ECHO
        self.inputs[0, 11] = int(sd is None)
        self.regs[PMU][0x4C] = 0x18DF        # what the boot ROM leaves
        for page, what in (EMMC, self.emmc), (SDMMC, self.card), *self.i2c.items():
            uc.mmio_map(page, 0x1000, self.dev_read, what, self.dev_write, what)
        uc.mmio_map(TIMER, 0x1000, self.timer_read, None, self.misc_write, TIMER)
        taken = {EMMC, SDMMC, TIMER, *self.i2c, *GPIO, *self.regs}
        for page in [0x40000000 + 0x10000 * i for i in range(16)] + [MBOX, 0x40140000, 0x60040000, 0x60050000, 0x60070000,
                                                                      0x60000000] + [USB + 0x1000 * i for i in range(17)]:
            if page not in taken:
                uc.mmio_map(page, 0x1000, self.misc_read, page, self.misc_write, page)
        uc.mem_map(BACK, 0x1000)
        uc.mem_write(BACK, b"\xFE\xE7" * 2)
        uc.hook_add(UC_HOOK_CODE, self.returned, begin=BACK, end=BACK + 2)
        a = self.sym["delay_us"]
        uc.hook_add(UC_HOOK_CODE, self.delayed, begin=a, end=a)
        for a in irq_on:
            uc.hook_add(UC_HOOK_CODE, self.unmask, begin=a, end=a)
        for a in wfi:
            uc.hook_add(UC_HOOK_CODE, self.halted, begin=a, end=a)

    def memory(self, uc):
        self.ram, self.bram = ctypes.create_string_buffer(RAM_SIZE), ctypes.create_string_buffer(b"\x5A" * BRAM_SIZE, BRAM_SIZE)
        uc.mem_map_ptr(RAM, RAM_SIZE, UC_PROT_ALL, self.ram)
        uc.mem_map_ptr(BRAM, BRAM_SIZE, UC_PROT_ALL, self.bram)

    # ---- running
    def stopnow(self, why):
        self.why = self.why or why
        self.uc.emu_stop()

    def fail(self, e):
        self.error = self.error or e
        self.uc.emu_stop()

    def due(self):
        """When something happens next that is not this core's own doing."""
        return min(self.t.next, self.b_next, self.block_end, self.bt.due() if self.bt else NEVER)

    def delayed(self, uc, at, size, _):
        us = uc.reg_read(UC_ARM_REG_R0)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))
        self.spin = 0
        if self.us + us >= self.due():
            self.sleep = self.us + us
            self.stopnow("sleep")
        else:
            self.us += us

    def halted(self, uc, at, size, _):
        if uc.mem_read(at, 2) != b"\x30\xBF":
            return
        uc.reg_write(UC_ARM_REG_PC, at + 2 | 1)
        if not self.t.pending:
            self.sleep = max(self.us, self.t.next)
        self.stopnow("wfi")

    def unmask(self, uc, at, size, _):
        op = struct.unpack("<HH", uc.mem_read(at, 4))
        if op[0] == 0xB662:
            to, on = at + 2, 0
        elif op[0] & 0xFFF0 == 0xF380 and op[1] == 0x8810:
            to, on = at + 4, uc.reg_read(R[op[0] & 15]) & 1
        else:
            return                           # (another overlay's code at this address)
        if self.t.pending and not on:
            uc.reg_write(UC_ARM_REG_PRIMASK, 0)
            uc.reg_write(UC_ARM_REG_PC, to | 1)
            self.stopnow("irq")

    def returned(self, uc, at, size, _):
        self.stopnow("back")

    def go(self, pc):
        """Runs until something needs this class, then lets the time pass that it waits for; the reason."""
        self.why = None
        try:
            self.uc.emu_start(pc | 1, 0xFFFFFFF0, count=1_000_000 >> min(self.stuck, 7))     # (few once nothing happens any more)
        except UcError as e:
            if self.faults and not self.error:
                self.faults = False
                return self.fault()
            self.error = self.error or Harm("%s at 0x%08X (lr 0x%08X)" % (e, self.uc.reg_read(UC_ARM_REG_PC),
                                                                          self.uc.reg_read(UC_ARM_REG_LR)))
        if self.error:
            raise self.error
        if self.why == "back":
            return "back"
        self.stuck = 0 if self.why else self.stuck + 1
        if self.why is None:                 # (arithmetic, a wait for the other core that looks at no register, a hang)
            self.sleep = self.due()
        self.pass_time()
        return self.why

    def fault(self):
        """The processor's own way into the fault handler, which does not come back."""
        uc = self.uc
        sp = (uc.reg_read(UC_ARM_REG_SP) - 32) & ~7
        uc.mem_write(sp, struct.pack("<8I", *[uc.reg_read(r) for r in FRAME], uc.reg_read(UC_ARM_REG_PC) & ~1, 1 << 24))
        uc.reg_write(UC_ARM_REG_SP, sp)
        uc.reg_write(UC_ARM_REG_LR, 0xFFFFFFF9)
        uc.reg_write(UC_ARM_REG_IPSR, 3)
        at = struct.unpack("<I", uc.mem_read(self.sym["ap_vectors"] + 3 * 4, 4))[0]
        while True:
            self.go(at)
            at = uc.reg_read(UC_ARM_REG_PC)

    def pass_time(self):
        """Up to self.sleep: the sound output, the other core, this core's timer (which ends the wait if it is let)."""
        uc = self.uc
        while True:
            now = max(self.us, min(self.sleep, self.due()))
            self.us = now
            if self.fed is not None and now - self.fed > 5_600_000:
                tag = bytes(uc.mem_read(RAM + RAM_SIZE - 16, 16)) == b"NanoCRebootFlag\0"
                raise Reset(tag and self.regs[PMU].get(0x4C) == 0x18AF)      # (the watchdog)
            if now >= self.block_end:
                self.block_done()
            if now >= self.b_next:
                self.b_next = self.b.run()
            if now >= self.t.next:
                self.t.pending = True        # (one missed with interrupts off is lost)
                self.t.next += TICK * max(1, int((now - self.t.next) // TICK) + 1)
            if self.t.pending and not uc.reg_read(UC_ARM_REG_IPSR) and not uc.reg_read(UC_ARM_REG_PRIMASK) & 1:
                rest, quiet, self.sleep, self.t.pending, self.spin = self.sleep, self.stuck, 0, False, 0
                self.depth(uc.reg_read(UC_ARM_REG_SP))
                interrupt(uc, struct.unpack("<I", uc.mem_read(self.sym["ap_vectors"] + 15 * 4, 4))[0], self.go)
                self.sleep, self.stuck = rest, quiet
            if self.bt:
                self.heard(uc)
            if self.us >= self.sleep:
                self.sleep = 0
                return

    def heard(self, uc):
        """What the Bluetooth module says, a byte at a time, and the interrupt for it."""
        bt = self.bt
        bt.step(self.us)
        if (bt.fifo and self.irqs >> 25 & 1 and self.misc.get((UART1, 4), 0) & 1 and not uc.reg_read(UC_ARM_REG_IPSR) and
                not uc.reg_read(UC_ARM_REG_PRIMASK) & 1):
            rest, quiet, self.sleep = self.sleep, self.stuck, 0
            interrupt(uc, struct.unpack("<I", uc.mem_read(self.sym["ap_vectors"] + 41 * 4, 4))[0], self.go, 41)
            self.sleep, self.stuck = rest, quiet

    def depth(self, sp):
        self.low = min(self.low, sp)
        if sp < RAM + 0x400:
            raise Harm("the stack is nearly full")

    def run(self, until):
        while not until():
            self.go(self.pc)
            self.pc = self.uc.reg_read(UC_ARM_REG_PC)

    # ---- the sound output: the DMA's chain of blocks into the I2S transmitter
    def words(self, at, n):
        return struct.unpack("<%dI" % n, self.uc.mem_read(at, 4 * n))

    def rate(self):
        mux = tuple(self.misc.get((CODEC, 0x204 + 4 * i), 0) for i in range(3)) + (self.misc.get((CODEC, 0x210), 0) >> 4 & 15,)
        if mux not in MCLK:
            raise Harm("the sound chips' clock is set to %s" % (mux,))
        return MCLK[mux] / (64 * ((self.misc.get((I2S, 8), 0) >> 16) + 1))

    def flow(self):
        """After a change of the DMA's or the I2S block's registers."""
        ch = next((c for c in range(6) if self.misc.get((DMA, 0x3A0), 0) >> c & 1 and
                   self.misc.get((DMA, 0x58 * c + 8), 0) == I2S + 0x24), None)
        runs = ch is not None and self.misc.get((I2S, 0x1C), 0) & 1 and self.misc.get((I2S, 0x10), 0) & 0x100
        if ch is None:
            self.block, self.block_end = None, NEVER
        elif not runs:
            if self.block_end != NEVER:      # paused: the rest of the block is played later
                self.block["rest"], self.block_end = self.block_end - self.us, NEVER
        elif self.block is None:
            self.fetch(self.misc.get((DMA, 0x58 * ch + 0x10), 0), ch)
        elif self.block_end == NEVER:
            self.block_end = self.us + self.block["rest"]

    def fetch(self, at, ch):
        src, dst, then, low, high = self.words(at, 5)
        n = high & 0xFFF
        if dst != I2S + 0x24 or not n or n & 1 or not RAM <= src < RAM + RAM_SIZE:
            raise Harm("a sound block %08X -> %08X of %d words" % (src, dst, n))
        rate = self.rate()
        self.block = {"at": at, "ch": ch, "data": bytes(self.uc.mem_read(src, 4 * n)), "src": src,
                      "then": then if low >> 27 & 3 else 0, "rate": rate}
        self.block_end = max(self.us, self.block_end if self.block_end != NEVER else 0) + n / 2 / rate * 1e6

    def block_done(self):
        b = self.block
        if bytes(self.uc.mem_read(b["src"], len(b["data"]))) != b["data"]:
            raise Harm("a sound block is written to while it is played")
        r = round(b["rate"] / 50) * 50
        if not self.sound or self.sound[-1][0] != r:
            self.sound.append((r, bytearray()))
        self.sound[-1][1].extend(b["data"])
        self.played += 1
        self.uc.mem_write(b["at"] + 16, struct.pack("<I", self.words(b["at"] + 16, 1)[0] | 1 << 12))
        if b["then"]:
            self.fetch(b["then"], b["ch"])
        else:
            self.misc[DMA, 0x3A0] &= ~(1 << b["ch"])
            self.block, self.block_end = None, NEVER

    def get(self, name):
        """A 32-bit variable of the firmware, by its name; a byte for a uint8_t."""
        n = self.size.get(name, 4)
        return int.from_bytes(self.uc.mem_read(self.sym[name], n), "little", signed=n == 4)

    def put(self, name, v):
        self.uc.mem_write(self.sym[name], struct.pack("<I", v & 0xFFFFFFFF))

    def text(self):
        """The firmware's log, as far as its memory still has it."""
        r = self.sym["log_ring"]
        head, n = struct.unpack("<II", self.uc.mem_read(self.sym["log_ring_head"], 4) +
                                self.uc.mem_read(self.sym["log_ring_len"], 4))
        b = bytes(self.uc.mem_read(r, 4096))
        return (b + b)[head:head + n].decode("latin-1")

    # ---- registers
    def safe(self):
        self.once = self.once or super().safe()
        return self.once

    def power_gone(self):
        return Off()

    def dev_read(self, uc, o, size, dev):
        try:
            return dev.read(o)
        except Harm as e:
            self.fail(e)
            return 0

    def dev_write(self, uc, o, size, v, dev):
        self.spin = self.stuck = 0
        try:
            dev.write(o, v)
        except Harm as e:
            self.fail(e)

    def misc_read(self, uc, o, size, page):
        if page == UART1 and self.bt:
            return self.bt.read(o)
        if USB <= page <= USB + 0x10000:
            try:
                return self.usb.read(page - USB + o)
            except Exception as e:
                self.fail(Harm("USB: %s" % e))
                return 0
            finally:
                if self.us >= self.due():
                    self.stopnow("time")
        return self.misc.get((page, o), 0)

    def misc_write(self, uc, o, size, v, page):
        self.spin = self.stuck = 0
        if USB <= page <= USB + 0x10000:
            try:
                return self.usb.write(page - USB + o, v)
            except Exception as e:
                return self.fail(Harm("USB: %s" % e))
        if page == DMA and o == 0x3A0:       # the upper half says which channels change
            v = self.misc.get((DMA, o), 0) & ~(v >> 8) & 63 | v & v >> 8 & 63
        elif page == I2S and o == 0x20:
            v = 0                            # (a buffer clear is done at once)
        self.misc[page, o] = v
        if page == MBOX and self.b:
            self.b_next = min(self.b_next, self.us)          # (a message wakes the decoders' core)
        if page == UART1 and self.bt:
            try:
                self.bt.write(o, v)
            except Harm as e:
                self.fail(e)
        if page in (DMA, I2S):
            try:
                self.flow()
            except Harm as e:
                self.fail(e)

    def timer_read(self, uc, o, size, _):
        if self.us >= self.due():
            self.stopnow("time")
        return self.clock24(o)

    def clock24(self, o):
        """Timer 0: 24 MHz, downwards."""
        if o in (8, 0xC):
            self.us += 0.25
            return 0xFFFFFFFF - int(self.us * 24) & 0xFFFFFFFF if o == 8 else 0xFFFFFFFF
        return self.misc.get((TIMER, o), 0)

    def mhz(self, core):
        """A core's clock, from the PLL and the divider at bit core (0 or 12) as they are set (docs/ECHO.md, Clocks)."""
        con0, con1, mode, sel = (self.regs[CRU].get(o, 0) for o in (0, 4, 0x10, 0x14))
        if not mode & 1:
            return 24
        return 24 * (con0 & 0xFFF) / max(1, (con1 & 63) * (con0 >> 12 & 7) * (con1 >> 6 & 7)) / ((sel >> core & 7) + 1)

    def count(self, t, reload, core):
        """A core's own timer, downwards at the core's clock."""
        if not t.on:
            return 0
        if t.free:
            return reload - int((self.us - t.start) * self.mhz(core)) % (reload + 1)
        return min(reload, int((t.next - self.us) % TICK * self.mhz(core)))

    def read(self, uc, o, size, page):
        if page == SCS:
            if o == 0x18:
                self.spin += 1
                self.us += 0.3 if self.spin < 300 else 20
                if self.us >= self.due():
                    self.stopnow("time")
                return self.count(self.t, self.regs[SCS].get(0x14, 0), 0)
            if o == 0xD04:
                return (self.t.pending or self.us >= self.t.next) << 26
        elif page == CRU and o == 0x04:                      # bit 10: the PLL is locked
            return self.regs[CRU].get(4, 0) & ~0x400 | (self.locks or self.regs[CRU].get(0) == 0x1078) << 10
        elif page == GRF and o == 0xE8:
            return self.cable << 1
        elif page == WDT and o == 0x08:
            return 0xFFFF
        return super().read(uc, o, size, page)

    def write(self, uc, o, size, v, page):
        self.spin = self.stuck = 0
        if page == SCS and o == 0x10:
            self.t.control(v, self.us)
        if page == SCS and o == 0x100:
            self.irqs |= v
        elif page == SCS and o == 0x180:
            self.irqs &= ~v
        try:
            super().write(uc, o, size, v, page)
            if self.bt and GPIO.get(page) == 2:
                self.bt.power(self.level(2, 7) == 1)
            if page == CRU and o == 0xC0 and v >> 16 & v & 7:   # the USB block is put into reset
                self.usb.reset()
            if page == CRU and o == 0xCC and v >> 16 & 4:       # the decoders' core: into reset, or let go
                self.b = None if v & 4 else Decoder(self)
                self.b_next = self.us if self.b else NEVER
        except Off as e:
            self.fail(e)

    def check(self, page, o, v):
        if page == WDT and o == 0 and v & 1 and not self.once and self.regs[PMU].get(0x4C) != 0x18AF:
            raise Harm("the watchdog runs before the way back is set")
        if not (page == WDT and o == 0):
            super().check(page, o, v)
