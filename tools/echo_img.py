#!/usr/bin/env python3
"""The SNOWSKY ECHO's firmware files, made from our own parts only: no file of FiiO's goes in or is needed.

    python3 tools/echo_img.py OUT.IMG FIRMWARE.elf --module NAME=FILE ...     the firmware (make cfw-img BOARD=echo)

The container is the one tools/make_fw1.py makes for the Echo Mini, whose stock files have the same form: the header,
the program's table at 0x208 and the program at 0x7B8, the modules at 0x100000, the header's copy where the header
says, and a checksum over all of it at the end. tools/probe_img.py packs the test program with the same function.
"""
import argparse, datetime, hashlib, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_fw1, pack_fw1   # noqa: E402

NAME = b"SNOWSKY ECHO OS"            # in the header, where stock has "Rockchip": rescue_write.py goes by it
FW_END, SIZE = 0x450000, 0x500004    # the header's copy; the file, by the updater's rule (0x450000 + 0x104000 cut to MiB)


def container(elf, size, end, name, date=None):
    """size bytes with the program in them; the header says its copy is at end. date: (year, month, day), else today."""
    rows, payload = pack_fw1.build_scatter_table(pack_fw1.Elf32(elf))
    out = bytearray(size)
    make_fw1.write_outer_header(out)
    if date:
        struct.pack_into("<HBB", out, 0, *(int(str(v), 16) for v in (date[0], date[2], date[1])))
    out[0x10:0x20] = name.ljust(16, b"\0")
    struct.pack_into("<I", out, 0x1F4, end)
    struct.pack_into("<8sII", out, 0x1F8, pack_fw1.MAGIC, 0x03050000, 91)
    for i, row in enumerate(rows):
        struct.pack_into("<4I", out, 0x208 + 16 * i, *row)
    last = 0x7B8 + len(payload)
    if last > min(end, make_fw1.MODULES_OFF) - 4:
        raise SystemExit("the program is too big: %d bytes" % len(payload))
    out[0x7B8:last] = payload
    struct.pack_into("<II", out, 0x70, (last + 3) & ~3, 0)
    # the boot ROM starts at the first two words of the data, whose place row 0 gives
    ram, init = struct.unpack_from("<II", out, 0x218)
    sp, reset = struct.unpack_from("<II", out, struct.unpack_from("<I", out, 0x214)[0] - 0x03050000 + 0x200)
    if ram != 0x03004000 or init < 8 or sp != 0x03004000 or not reset & 1:
        raise SystemExit("the entry is wrong: %X %X %X %X" % (ram, init, sp, reset))
    return out, last


def firmware(elf, modules):
    # The boot ROM starts the copy with the newer date, and how it compares two dates is not known: the last day of the
    # year is newer in every way than any other date up to then.
    out, last = container(elf, SIZE, FW_END, NAME, (datetime.date.today().year, 12, 31))
    make_fw1.add_modules(out, last, modules, FW_END)
    out[FW_END:FW_END + 0x200] = out[:0x200]
    struct.pack_into("<I", out, SIZE - 4, make_fw1.rknano_crc32(bytes(out[:-4])))
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("elf")
    ap.add_argument("--module", action="append", default=[], metavar="NAME=FILE")
    a = ap.parse_args()
    with open(a.elf, "rb") as f:
        img = firmware(f.read(), [m.split("=", 1) for m in a.module])
    with open(a.out, "wb") as f:
        f.write(img)
    print("%s: %d bytes, sha256 %s" % (a.out, len(img), hashlib.sha256(img).hexdigest()))


if __name__ == "__main__":
    main()
