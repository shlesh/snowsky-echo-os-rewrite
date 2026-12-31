"""pins_compare.py FIIO.json OURS.json: the pins that differ"""
import json, sys
a, c = ({int(k, 16): v for k, v in json.load(open(f)).items()} for f in sys.argv[1:3])
G = (0x40160000, 0x40170000, 0x50030000)
def pin(r, p, n):
    mux = r.get(0x50010000 + 0x20 * p + (n >> 3) * 4, 0) >> (n & 7) * 2 & 3
    pull = r.get(0x50010010 + 0x20 * p + (n >> 3) * 4, 0) >> (n & 7) & 1
    out = r.get(G[p] + 4, 0) >> n & 1
    return ("function %d" % mux if mux else "output %d" % (r.get(G[p], 0) >> n & 1) if out else "input"), pull
for p, last in (0, 26), (1, 12), (2, 18):
    for n in range(last):
        s, o = pin(a, p, n), pin(c, p, n)
        if s != o: print("GPIO%d.%-2d  FiiO: %-11s pull bit %d   ours: %-11s pull bit %d" % (p, n, s[0], s[1], o[0], o[1]))
