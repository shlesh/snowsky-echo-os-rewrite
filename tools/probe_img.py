#!/usr/bin/env python3
"""Packs the ECHO's test program (firmware/probe) into an image the boot ROM starts.

    python3 tools/probe_img.py build/probe/probe.elf build/probe/ECHO_TEST.IMG

Only for writing to firmware copy 1 in rescue mode (tools/rescue_write.py try). Never give it an update file's name:
the player's updater writes both copies, and then the official firmware is gone. The container is that of
tools/echo_img.py.
"""
import hashlib, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_fw1   # noqa: E402
from echo_img import container   # noqa: E402

SIZE, NAME = 0x20000, b"ECHO TEST"
# The boot ROM starts the copy with the newer date. Not the day of the build: the same source gives the same file,
# and this day is the newest of its year however the ROM compares the header's year, day and month.
DATE = 2026, 12, 31


def pack(elf):
    out, _ = container(elf, SIZE + 0x200, SIZE, NAME, DATE)
    out[0x30:0x40] = bytes(16)                                    # (no commit in it: the same file every time)
    out[SIZE:SIZE + 0x200] = out[:0x200]
    struct.pack_into("<I", out, SIZE - 4, make_fw1.rknano_crc32(bytes(out[:SIZE - 4])))   # for rescue_write.py
    return bytes(out)


if __name__ == "__main__":
    img = pack(open(sys.argv[1], "rb").read())
    open(sys.argv[2], "wb").write(img)
    print("%s: %d bytes, sha256 %s" % (sys.argv[2], len(img), hashlib.sha256(img).hexdigest()))
