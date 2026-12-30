#!/usr/bin/env python3
"""Reads a player's memory over USB in rescue mode: does its loader know that command, and what is in there?

    python tools/rescue_memory.py [report.txt [rom.bin ram.bin]]   Windows, like rescue_read.py (see there)
    python tools/rescue_memory.py --test                           no player: a made-up one

The chip's loader has two commands in here: test and "read memory" (0x17). Nothing is written, neither to the storage
nor to the memory. Only addresses that are memory on this chip are asked for: the 16 KB boot ROM and the 640 KB RAM.
What it saves is the chip maker's ROM and leftovers of the player's software: for studying, not for publishing.
"""
import hashlib, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rescue_read import TEST, Loader, through_buffers, windows   # noqa: E402

READ_MEMORY, STEP = 0x17, 4096
AREAS = ("boot ROM", 0x00000000, 0x4000), ("RAM", 0x03000000, 0xA0000)


class Memory(Loader):
    def memory(self, at, n):
        assert 0 < n <= STEP and any(a <= at and at + n <= a + size for _, a, size in AREAS)
        self.tag += 1
        self.send(struct.pack("<4sIIBBB", b"USBC", self.tag, n, 0x80, 0, 10) +
                  struct.pack(">BBIBH7x", READ_MEMORY, 0, at, 0, n))
        data = b""
        while len(data) < n:
            part = self.receive(n - len(data))
            if not part or (not data and self.answers(part)):
                raise OSError("0x%08X: no data, reply %s" % (at, part.hex() or "(empty)"))
            data += part
        reply = self.receive(13)
        if not self.answers(reply) or reply[12]:
            raise OSError("0x%08X: unexpected reply %s" % (at, reply.hex() or "(empty)"))
        return data

    def area(self, at, size):
        return b"".join(self.memory(a, STEP) for a in range(at, at + size, STEP))


def look(ld, out, names=()):
    ld.command(TEST, 0)
    first = ld.memory(0, 512)
    out("the loader reads memory; the ROM starts with %s" % " ".join("%08X" % w for w in struct.unpack_from("<4I", first)))
    for i, (what, at, size) in enumerate(AREAS):
        data = ld.area(at, size)
        out("%s: 0x%08X, %d bytes, sha256 %s" % (what, at, size, hashlib.sha256(data).hexdigest()))
        if names:
            with open(names[i], "xb") as f:
                f.write(data)
        if at == 0 and data[:512] != first:
            raise OSError("the ROM reads differently the second time")
    # which parts of the RAM the loader itself changes while it answers: a program must stay out of them
    again, busy = ld.area(at, size), []
    for a in range(0, size, 1024):
        if data[a:a + 1024] != again[a:a + 1024]:
            if busy and busy[-1][1] == a:
                busy[-1][1] = a + 1024
            else:
                busy.append([a, a + 1024])
    out("RAM the loader is using: " + (", ".join("0x%08X-0x%08X" % (at + a, at + b) for a, b in busy) or "none seen"))


class Fake:
    """A loader with memory; known=False: one that does not know the command."""

    def __init__(self, known=True):
        self.known, self.queue, self.count = known, [], 0
        self.ram = {a: os.urandom(size) for _, a, size in AREAS}

    def give(self, buf, count):
        d = bytes(buf[:count])
        tag, n, op = d[4:8], struct.unpack_from("<I", d, 8)[0], d[15]
        assert len(d) == 31 and d[:4] == b"USBC"
        if op == TEST:
            self.queue.append(b"USBS" + tag + bytes(5))
        else:
            assert op == READ_MEMORY
            at, size = struct.unpack_from(">I", d, 17)[0], struct.unpack_from(">H", d, 22)[0]
            assert size == n
            if self.known:
                base = max(a for a in self.ram if a <= at)
                data = bytearray(self.ram[base][at - base:at - base + n])
                self.count += 1
                if at == 0x03004000:
                    data[5] = self.count & 0xFF
                self.queue += [bytes(data), b"USBS" + tag + bytes(5)]
            else:
                self.queue.append(b"USBS" + tag + bytes(4) + b"\1")
        return count

    def take(self, buf, count):
        if not self.queue:
            raise OSError("timeout")
        d = self.queue.pop(0)
        if len(d) > count:
            self.queue.insert(0, d[count:])
            d = d[:count]
        buf[:len(d)] = d
        return len(d)


def test():
    f, lines = Fake(), []
    look(Memory(*through_buffers(f.give, f.take)), lines.append)
    assert lines[-1].endswith("0x03004000-0x03004400"), lines[-1]
    f = Fake(known=False)
    try:
        look(Memory(*through_buffers(f.give, f.take)), lines.append)
    except OSError as e:
        assert "no data" in str(e)
    else:
        raise SystemExit("a loader without the command was not noticed")
    ld = Memory(*through_buffers(f.give, f.take))
    for at, n in (0x4000, 512), (0x02FFFF00, 512), (0x0309FF00, 512), (0x40000000, 4), (0, STEP + 1):
        try:
            ld.memory(at, n)
        except AssertionError:
            continue
        raise SystemExit("a read outside the memory was let through")
    print("rescue_memory: the made-up player is read as it should be")


def main():
    names = sys.argv[1:]
    if names == ["--test"]:
        return test()
    if len(names) not in (0, 1, 3) or any(n.startswith("-") for n in names):
        sys.exit(__doc__)
    for n in names:
        if os.path.exists(n):
            sys.exit(n + " exists already; choose another name.")
    lines = []

    def out(s):
        print(s, flush=True)
        lines.append(s)

    ok = True
    try:
        look(Memory(*windows()), out, names[1:])
    except OSError as e:
        out("stopped: %s" % e)
        ok = False
    if names:
        with open(names[0], "x") as f:
            f.write("\n".join(lines) + "\n")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
