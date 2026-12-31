"""start_pins.py OUT.json: FiiO's start-up pin code, run for real; what every pin is afterwards"""
import sys, json
from callers import mods, b
from unicorn import *; from unicorn.arm_const import *
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
uc.mem_map(0x03000000, 0xA0000); uc.mem_map(0x20000000, 0x1000); uc.mem_write(0x20000000, b"\xfe\xe7" * 2)
for k, off, run, sz in mods[:1]: uc.mem_write(run, b[off:off + sz])
R = {}
MASKED = (0x50010000, 0x40180000, 0x50020000)
def rd(uc, o, size, page): return R.get(page + o, 0)
def wr(uc, o, size, v, page):
    a = page + o
    if page in MASKED: m = v >> 16; R[a] = R.get(a, 0) & ~m | v & m
    else: R[a] = v
for p in (0x40160000, 0x40170000, 0x50030000, 0x50010000, 0x40180000, 0x50020000): uc.mmio_map(p, 0x1000, rd, p, wr, p)
def call(f, stop):
    uc.reg_write(UC_ARM_REG_SP, 0x0300F000); uc.reg_write(UC_ARM_REG_LR, 0x20000001)
    uc.emu_start(f | 1, stop, count=2_000_000); assert uc.reg_read(UC_ARM_REG_PC) & ~1 == stop, hex(uc.reg_read(UC_ARM_REG_PC))
def boot(): 
    call(0x3053234, 0x20000000); call(0x306257a, 0x3062670)
if __name__ == "__main__":
    boot(); json.dump({hex(k): v for k, v in R.items()}, open(sys.argv[1], "w"))
