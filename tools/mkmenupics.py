#!/usr/bin/env python3
"""The manual's menu pictures, from one release to the next: the version as the cart draws it (banner.c's rule, banner.h's glyphs), once the old
one is found in its place, and, if asked, the row of a file the firmware no longer writes, by its picture in menu-root.png (its first line there).
  python tools/mkmenupics.py v0.4 v0.4.1 [LINE]"""
import glob, os, re, sys
import numpy as np
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
h = open(os.path.join(ROOT, 'source/Pico VSCode Project/a8_pico_cart/banner.h')).read()
G, X, W = re.search(r'BANNER_GLYPHS\s+"(.*?)"', h).group(1), *(int(re.search(r'BANNER_VER_%s\s+(\d+)' % k, h).group(1)) for k in 'XW')
F = [[int(v, 0) for v in r.split(',') if v.strip()] for r in re.findall(r'\{([^{}]*)\}', h[h.index('banner_glyph['):])]

def bits(t):
    m, x = np.zeros((5, W), bool), 0
    for f in (F[G.index(c)] for c in t.upper()):
        for i in range(f[0]):
            if x + i < W: m[:, x + i] = [r >> (f[0] - 1 - i) & 1 for r in f[1:6]]
        x += f[0] + 1
    return m

old, new = bits(sys.argv[1]), bits(sys.argv[2])
native = lambda p: np.array(Image.open(p).convert('RGB'))[::2, ::2]
D = os.path.join(ROOT, 'images/manual/')
row = native(D + 'menu-root.png')[int(sys.argv[3]):, 40:130][:8].copy() if len(sys.argv) > 3 else None
for p in sorted(glob.glob(D + 'menu-*.png')):
    if p.endswith('menu-reader.png'): continue		# (no banner)
    n, at = native(p), []
    for y in range(40):
        for x in range(2 * X, 2 * X + 24):
            r = n[y:y + 5, x:x + 2 * W:2].sum(2) > 200		# (a capture's edges are dimmer: lit or not is what counts)
            if (r == old).all(): at.append((y, x))
    assert at and at[-1][0] == at[0][0] and at[-1][1] - at[0][1] < 2, (p, at)	# (a pixel is two wide: both its halves match)
    y, x = at[0]; v = n[y:y + 5, x:x + 2 * W]; c = v[np.repeat(old, 2, 1)].max(0)
    v[:] = 0; n[y - 1, x:x + 2 * W] = 0; v[np.repeat(new, 2, 1)] = c
    rows = [t for t in range(54, 185) if row is not None and (n[t:t + 8, 40:130] == row).all()]
    for t in rows: n[t:t + 8, 40:130] = 0
    Image.fromarray(np.repeat(np.repeat(n, 2, 0), 2, 1)).save(p, optimize=True); print(os.path.basename(p), (y, x), 'row', rows)
