"""The colour tables' generator (mkcolortab.py): the hue map and its 512 bytes."""
import os
import re
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import mkcolortab  # noqa: E402
import palette  # noqa: E402


def made(hues):
    """A palette by hand: hue 0 grey, hue h the colour hues[h - 1] (RGB 0-1), each from dark to light."""
    p = np.zeros((16, 16, 3), np.float32)
    lum = np.linspace(0.1, 1, 16)[:, None]
    p[0] = lum
    for h in range(1, 16):
        p[h] = lum * np.asarray(hues[h - 1], np.float32)
    return p


WHEEL = [(1, 0, 0), (1, .5, 0), (1, 1, 0), (.5, 1, 0), (0, 1, 0), (0, 1, .5), (0, 1, 1), (0, .5, 1),
         (0, 0, 1), (.5, 0, 1), (1, 0, 1), (1, 0, .5), (1, .6, .6), (.6, 1, .6), (.6, .6, 1)]


class TestColortab(unittest.TestCase):
    def test_identity(self):        # the same palette both sides: nothing moves
        for p in (palette.ntsc_model(), palette.pal_model(), made(WHEEL)):
            hues, dist = mkcolortab.hue_map(p, p)
            self.assertEqual(hues, list(range(16)))
            self.assertEqual(max(dist), 0)
            t = mkcolortab.table(hues)
            self.assertEqual(t, bytes(range(256)) * 2)

    def test_nearest(self):         # the target's hues shifted round by 4: each source hue finds its colour
        dst = made(WHEEL[-4:] + WHEEL[:-4])
        hues, dist = mkcolortab.hue_map(made(WHEEL), dst)
        self.assertEqual(hues, [0] + [(h - 1 + 4) % 15 + 1 for h in range(1, 16)])
        self.assertLess(max(dist), 1e-3)
        back, _ = mkcolortab.hue_map(dst, made(WHEEL))
        self.assertEqual([back[hues[h]] for h in range(16)], list(range(16)))

    def test_nearest_of_others(self):   # no exact match: the nearest in Lab over the 16 luminances, worked out here
        src = made(WHEEL)
        dst = made([(.9, .1, .1), (.1, .9, .1), (.1, .1, .9)] + [(.5, .5, .45)] * 12)
        hues, _ = mkcolortab.hue_map(src, dst)
        ls, ld = palette.to_lab(src).astype(np.float64), palette.to_lab(dst).astype(np.float64)
        for h in range(1, 16):
            sums = [sum(np.linalg.norm(ls[h, l] - ld[t, l]) for l in range(16)) for t in range(1, 16)]
            self.assertEqual(hues[h], 1 + int(np.argmin(sums)), h)
        self.assertEqual((hues[1], hues[5], hues[9]), (1, 2, 3))    # red, green, blue

    def test_hue0(self):            # grey stays grey, and no colour turns grey, even when grey is nearest
        dst = made([(1, 0, 0)] * 15)
        src = made([(.5, .5, .5)] * 15)
        hues, _ = mkcolortab.hue_map(src, dst)
        self.assertEqual(hues[0], 0)
        self.assertTrue(all(h != 0 for h in hues[1:]))
        hues, _ = mkcolortab.hue_map(dst, made([(.5, .5, .5)] * 15))
        self.assertEqual(hues, [0] + [1] * 15)                       # equal sums: the lowest hue

    def test_table(self):
        hues = [0, 14, 1, 3, 3, 4, 5, 6, 7, 8, 9, 9, 10, 11, 12, 13]
        t = mkcolortab.table(hues)
        self.assertEqual(len(t), 512)
        self.assertEqual((t[0x00], t[0x12], t[0xF0], t[0x5A]), (0x00, 0xE1, 0xD0, 0x49))
        self.assertEqual((t[256 + 0x00], t[256 + 0x1F], t[256 + 0xF6], t[256 + 0x0E]), (0x00, 0xEF, 0xD6, 0x0E))

    def test_header(self):          # the header's bytes are the tables'; the same input, the same text
        tabs = [mkcolortab.table(list(range(16))), mkcolortab.table([0] + list(range(15, 0, -1)))]
        h = mkcolortab.header(tabs, ["a.act", "b.act"], [1, 0xDEADBEEF])
        body = h.split("{", 1)[1]
        self.assertEqual(bytes(int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", body)), tabs[0] + tabs[1])
        self.assertIn("NTSC a.act (CRC32 00000001), PAL b.act (CRC32 DEADBEEF)", h)
        self.assertEqual(h, mkcolortab.header(tabs, ["a.act", "b.act"], [1, 0xDEADBEEF]))
        self.assertNotIn("\r", h)

    def test_firmware_header(self):  # colortab.h as committed: two hue maps' tables, hue 0 kept
        with open(mkcolortab.HEADER) as fp:
            body = fp.read().split("{", 1)[1]
        b = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", body))
        self.assertEqual(len(b), 1024)
        for d in (b[:512], b[512:]):
            hues = [d[h] for h in range(16)]
            self.assertEqual(hues[0], 0)
            self.assertTrue(all(1 <= h <= 15 for h in hues[1:]))
            self.assertEqual(d, mkcolortab.table(hues))


if __name__ == "__main__":
    unittest.main()
