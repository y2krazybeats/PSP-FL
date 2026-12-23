#!/usr/bin/env python3
"""Double-edge check: a light line a few pixels above the hint bar reads as two stacked bars.
Windows and full-screen panels should end on the hint bar (one edge). Prints 'double edges: N'."""
import sys, glob
from PIL import Image

def check(path):
    p = Image.open(path).convert('RGB').load()
    def light(y, x0=40, x1=440):
        n = t = 0
        for x in range(x0, x1, 4):
            v, a, b = sum(p[x, y]), sum(p[x, y - 1]), sum(p[x, y + 1])
            t += 1
            n += v > a + 20 and v > b + 20
        return n / t
    return [y for y in range(244, 255) if light(y) > 0.6]

bad = 0
for f in sorted(glob.glob(sys.argv[1] + '/*.png')):
    hits = check(f)
    if hits:
        bad += 1
        print('  DOUBLE EDGE %s: light line at y=%s just above the hint bar' % (f.split('/')[-1][:-4], hits))
print('double edges: %d' % bad)
