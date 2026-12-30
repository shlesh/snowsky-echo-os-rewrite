#!/usr/bin/env python3
"""Packs the ECHO's test program (firmware/probe) into an image the boot ROM starts.

    python3 tools/probe_img.py build/probe/probe.elf build/probe/ECHO_TEST.IMG

Only for writing to firmware copy 1 in rescue mode (tools/rescue_write.py try). Never give it an update file's name:
the player's updater writes both copies, and then the official firmware is gone. The container is that of
tools/make_fw1.py, without any byte of FiiO's.
"""
import hashlib, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_fw1, pack_fw1   # noqa: E402

SIZE, NAME = 0x20000, b"ECHO TEST"
# The boot ROM starts the copy with the newer date. Not the day of the build: the same source gives the same file,
# and this day is the newest of its year however the ROM compares the header's year, day and month.
DATE = 2026, 12, 31


def pack(elf):
    rows, payload = pack_fw1.build_scatter_table(pack_fw1.Elf32(elf))
    out = bytearray(SIZE + 0x200)
    make_fw1.write_outer_header(out)
    struct.pack_into("<HBB", out, 0, *(int(str(v), 16) for v in (DATE[0], DATE[2], DATE[1])))
    out[0x30:0x40] = bytes(16)                                    # (no commit in it: the same)
    out[0x10:0x20] = NAME.ljust(16, b"\0")
    struct.pack_into("<I", out, 0x1F4, SIZE)                      # where the header's copy is
    struct.pack_into("<8sII", out, 0x1F8, pack_fw1.MAGIC, 0x03050000, 91)
    for i, row in enumerate(rows):
        struct.pack_into("<4I", out, 0x208 + 16 * i, *row)
    end = 0x7B8 + len(payload)
    if end > SIZE - 4:
        raise SystemExit("the program is too big: %d bytes" % len(payload))
    out[0x7B8:end] = payload
    struct.pack_into("<II", out, 0x70, (end + 3) & ~3, 0)
    ram, init = struct.unpack_from("<II", out, 0x218)
    sp, reset = struct.unpack_from("<II", out, struct.unpack_from("<I", out, 0x214)[0] - 0x03050000 + 0x200)
    if ram != 0x03004000 or init < 8 or sp != 0x03004000 or not reset & 1:
        raise SystemExit("the entry is wrong: %X %X %X %X" % (ram, init, sp, reset))
    out[SIZE:SIZE + 0x200] = out[:0x200]
    struct.pack_into("<I", out, SIZE - 4, make_fw1.rknano_crc32(bytes(out[:SIZE - 4])))   # for rescue_write.py
    return bytes(out)


if __name__ == "__main__":
    img = pack(open(sys.argv[1], "rb").read())
    open(sys.argv[2], "wb").write(img)
    print("%s: %d bytes, sha256 %s" % (sys.argv[2], len(img), hashlib.sha256(img).hexdigest()))
