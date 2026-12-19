"""The colour tables' generator (mkcolortab.py) and the firmware's tables
(colortab.h): the model, the criterion on palettes made by hand, the header,
and what the tables do to real pictures, measured without them.

The palettes: the two colortab.h was made from (its CRC32s), ntsc.act and
pal_vbxe126.act beside the converter, or the files A8V_NTSC_ACT and
A8V_PAL_ACT name.
"""
import os
import re
import sys
import unittest
import zlib

import cv2
import numpy as np

A8 = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, A8)
import a8v  # noqa: E402
import apac  # noqa: E402
import mkcolortab  # noqa: E402
import palette  # noqa: E402

ACT = [os.environ.get("A8V_NTSC_ACT", os.path.join(A8, "ntsc.act")),
       os.environ.get("A8V_PAL_ACT", os.path.join(A8, "pal_vbxe126.act"))]
SAMPLE = os.path.join(A8, "..", "..", "video", "SAMPLE.A8V")
# release v0.3.1's tables, a hue map a direction (hue lines' pixels and the tint; nothing else moved)
V031 = [[0, 14, 1, 3, 3, 4, 5, 6, 7, 8, 9, 9, 10, 11, 12, 13], [0, 2, 3, 3, 5, 6, 7, 8, 9, 10, 12, 13, 14, 15, 1, 2]]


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


def firmware():
    """colortab.h: (its two tables, its text)."""
    with open(mkcolortab.HEADER) as fp:
        text = fp.read()
    b = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", text.split("{", 1)[1]))
    return [b[:mkcolortab.SIZE], b[mkcolortab.SIZE:]], text


def nibbles(pay):
    """A picture's 7,872 bytes -> (pixels [192][80], COLBK [192])."""
    a = np.frombuffer(pay, np.uint8)
    scr = a[:7680].reshape(192, 40)
    px = np.empty((192, 80), np.uint8)
    px[:, 0::2], px[:, 1::2] = scr >> 4, scr & 15
    return px, a[7680:]


def payload(px, cb):
    return (px[:, 0::2] << 4 | px[:, 1::2]).astype(np.uint8).tobytes() + cb.astype(np.uint8).tobytes()


def cart(tab, pay):
    """The picture as the cart sends it to the other standard's GTIA (video.h's layout of a table)."""
    px, cb = nibbles(pay)
    row = (cb[0::2] >> 4).astype(int) * 8 + (cb[1::2] >> 1 & 7)
    t = np.frombuffer(tab, np.uint8)
    v = t[128 + row[:, None] * 256 + px[0::2].astype(int) * 16 + px[1::2]]
    px, cb = px.copy(), cb.copy()
    px[0::2], px[1::2] = v >> 4, v & 15
    cb[0::2], cb[1::2] = t[row] & 0xF0, t[row] & 0x0E
    return payload(px, cb)


def v031(hues, pay):
    """The same through release v0.3.1's hue map."""
    h = np.array(hues, np.uint8)
    px, cb = nibbles(pay)
    px, cb = px.copy(), cb.copy()
    px[1::2] = h[px[1::2]]
    cb[0::2] = h[cb[0::2] >> 4] << 4 | cb[0::2] & 15
    return payload(px, cb)


def shown(pal, pay):
    """What a TV and an eye make of a picture on a GTIA with this palette: Lab [96][75], each row's
    two lines averaged in linear light (a hue line's hue 0 is black). Written here, not mkcolortab's."""
    lin = palette.srgb_to_linear(pal)
    px, cb = nibbles(pay)
    hue = lin[px[1::2], (cb[1::2] & 14)[:, None]]
    hue[px[1::2] == 0] = lin[0, 0]
    return palette.to_lab(palette.linear_to_srgb((lin[(cb[0::2] >> 4)[:, None], px[0::2]] + hue) / 2))[:, 2:77]


def distance(src, dst, pics, conv):
    """The mean Lab distance a pixel between the pictures on their own standard and converted on the other."""
    return float(np.mean([np.linalg.norm(shown(src, p) - shown(dst, conv(p)), axis=2).mean() for p in pics]))


class TestModel(unittest.TestCase):
    def test_mixes(self):           # a mix by hand: the two lines' colours averaged in linear light
        p = made(WHEEL)
        m = mkcolortab.mixes(p)
        self.assertEqual(m.shape, (128, 256, 3))
        lin = palette.srgb_to_linear(p).astype(np.float64)
        for t, ci, l, h in ((3, 5, 9, 7), (0, 2, 15, 1), (15, 7, 0, 15), (6, 0, 4, 6)):
            want = palette.to_lab(palette.linear_to_srgb((lin[t, l] + lin[h, 2 * ci]) / 2))
            np.testing.assert_allclose(m[t * 8 + ci, l * 16 + h], want, atol=1e-3)
        for ci in range(8):         # hue 0 on a hue line: black at any brightness
            want = palette.to_lab(palette.linear_to_srgb((lin[4, 10] + lin[0, 0]) / 2))
            np.testing.assert_allclose(m[4 * 8 + ci, 10 * 16], want, atol=1e-3)


class TestTables(unittest.TestCase):
    def test_identity(self):        # the same palette both sides, hue 15 the same as hue 1 (rows and pixels with equals): nothing moves
        p = made(WHEEL[:14] + WHEEL[:1])
        t, err = mkcolortab.tables(p, p)
        self.assertEqual(t[:128], bytes((c >> 3) << 4 | (c & 7) << 1 for c in range(128)))
        self.assertEqual(t[128:], bytes(range(256)) * 128)
        self.assertLess(err, 1e-4)

    def test_rotated(self):         # the target's hues turned round by 4: tint and hue turn back, luminance and brightness stay
        src, dst = made(WHEEL), made(WHEEL[-4:] + WHEEL[:-4])
        rot = [0] + [(h - 1 + 4) % 15 + 1 for h in range(1, 16)]
        for s, d, r in ((src, dst, rot), (dst, src, [rot.index(h) for h in range(16)])):
            t, err = mkcolortab.tables(s, d)
            self.assertLess(err, 1e-4)
            self.assertEqual(t[:128], bytes(r[c >> 3] << 4 | (c & 7) << 1 for c in range(128)))
            # a pixel: the same colour exactly; its luminance kept and its hue turned back, but where
            # another (l', h') of the row is the same mix (this wheel has some: the lowest wins)
            ms, md = mkcolortab.mixes(s), mkcolortab.mixes(d)
            other = 0
            for c in range(128):
                got = np.frombuffer(t[128 + c * 256:384 + c * 256], np.uint8)
                self.assertLess(np.abs(md[r[c >> 3] * 8 + (c & 7), got] - ms[c]).max(), 1e-3, c)
                other += int((got != [k & 0xF0 | r[k & 15] for k in range(256)]).sum())
            self.assertLess(other, 32768 // 50)

    def test_greys(self):           # a grey stays grey where a colour is nearer: the target's hue 5 is the source's grey, its grey is lighter
        src = made(WHEEL)
        dst = made(WHEEL)
        dst[5] = src[0]
        dst[0] = src[0] ** 0.8
        t, _ = mkcolortab.tables(src, dst)
        for c in range(8):
            self.assertEqual(t[c] >> 4, 0, c)                                   # tint 0 -> 0
            self.assertTrue(all(t[128 + c * 256 + l * 16] & 15 == 0 for l in range(16)), c)     # hue 0 -> 0
        row = (t[0] >> 4) * 8 + (t[0] >> 1 & 7)
        near = np.linalg.norm(mkcolortab.mixes(dst)[row] - mkcolortab.mixes(src)[0, 8 * 16], axis=1)
        self.assertEqual(t[128 + 8 * 16] >> 4, int(near[0::16].argmin()))       # the nearest grey's luminance
        self.assertLess(near.min(), near[0::16].min())                          # (a colour was nearer)

    def test_header(self):          # the header's bytes are the tables'; the same input, the same text
        tabs = [bytes(i * 7 & 0xFF for i in range(mkcolortab.SIZE)), bytes(i * 11 + 3 & 0xFF for i in range(mkcolortab.SIZE))]
        h = mkcolortab.header(tabs, ["a.act", "b.act"], [1, 0xDEADBEEF], [1.5, 2.25])
        body = h.split("{", 1)[1]
        self.assertEqual(bytes(int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", body)), tabs[0] + tabs[1])
        self.assertIn("NTSC a.act (CRC32 00000001), PAL b.act (CRC32 DEADBEEF)", h)
        self.assertIn("NTSC -> PAL 1.50, PAL -> NTSC 2.25", h)
        self.assertIn("vid_colortab[2][32896]", h)
        self.assertEqual(h, mkcolortab.header(tabs, ["a.act", "b.act"], [1, 0xDEADBEEF], [1.5, 2.25]))
        self.assertNotIn("\r", h)


class TestFirmware(unittest.TestCase):
    """colortab.h as it is in the firmware."""
    @classmethod
    def setUpClass(cls):
        cls.tabs, cls.text = firmware()
        cls.pals = [palette.load_pal(f) for f in ACT]
        _, recs = a8v.read_a8v(SAMPLE)                              # an NTSC file
        cls.pics = [p for _, p in recs if p is not None]

    def test_made_from(self):       # its bytes are the generator's for the palettes it names
        for f, what in zip(ACT, ("NTSC", "PAL")):
            with open(f, "rb") as fp:
                self.assertIn("%s %s (CRC32 %08X)" % (what, os.path.basename(f), zlib.crc32(fp.read())), self.text)
        for d in (0, 1):
            t, err = mkcolortab.tables(self.pals[d], self.pals[1 - d])
            self.assertEqual(self.tabs[d], t, d)
            self.assertIn("%s %.2f" % (("NTSC -> PAL", "PAL -> NTSC")[d], err), self.text)

    def test_greys(self):           # tint 0 stays 0, and in its rows hue 0 stays 0
        for t in self.tabs:
            self.assertEqual(len(t), mkcolortab.SIZE)
            self.assertTrue(all(t[c] & 0x01 == 0 for c in range(128)))
            self.assertTrue(all(t[c] >> 4 == 0 for c in range(8)))
            self.assertTrue(all(t[128 + c * 256 + l * 16] & 15 == 0 for c in range(8) for l in range(16)))

    # The measure (shown, distance: no table and no code of mkcolortab's in it): a picture on its own
    # standard's palette against the converted picture on the other's, the mean Lab distance a pixel.
    # Measured 2026-12-18 (colortab.h's palettes):
    #   the sample video, NTSC, every 10th of its 210 pictures, on PAL:
    #     not converted 12.86, v0.3.1's hue maps 9.61, these tables 5.10
    #   7 of those pictures made PAL ones by the converter (Apac, the PAL palette), on NTSC:
    #     not converted 12.18, v0.3.1's 9.34, these tables 4.38
    #     (these three move a little with the converter: 12.20, 9.33, 4.41 later the same day)
    # The bounds: a tenth over the measured, and under 0.6 of v0.3.1's.
    def test_ntsc_on_pal(self):
        pics = self.pics[::10]
        n, p = self.pals
        none, old, new = (distance(n, p, pics, f) for f in (lambda x: x, lambda x: v031(V031[0], x), lambda x: cart(self.tabs[0], x)))
        print("NTSC on PAL: not converted %.2f, v0.3.1's %.2f, the tables %.2f" % (none, old, new))
        self.assertLess(new, 5.6)
        self.assertLess(new, 0.6 * old)
        self.assertLess(old, none)

    def test_pal_on_ntsc(self):
        n, p = self.pals
        conv = apac.Apac(p)
        pics = []
        for pay in self.pics[::30]:
            img = cv2.cvtColor(shown(n, pay).reshape(-1, 1, 3).astype(np.float32), cv2.COLOR_LAB2RGB).reshape(96, 75, 3)
            pics.append(apac.payload(conv.convert(np.clip(img, 0, 1))))
        none, old, new = (distance(p, n, pics, f) for f in (lambda x: x, lambda x: v031(V031[1], x), lambda x: cart(self.tabs[1], x)))
        print("PAL on NTSC: not converted %.2f, v0.3.1's %.2f, the tables %.2f" % (none, old, new))
        self.assertLess(new, 4.8)
        self.assertLess(new, 0.6 * old)
        self.assertLess(old, none)

    # a grey picture (tint 0, hue 0) converted: still tint 0 and hue 0, and as light as it was to 4.5 L (measured 4.0:
    # 16 greys a palette, PAL's lighter); 6.5 in Lab (6.11: the NTSC palette's greys are a little blue, a 4, b -4)
    def test_grey_picture(self):
        rnd = np.random.RandomState(1)
        px = np.zeros((192, 80), np.uint8)
        px[0::2] = rnd.randint(0, 16, (96, 80))
        cb = np.zeros(192, np.uint8)
        cb[1::2] = rnd.randint(0, 8, 96) * 2
        pay = payload(px, cb)
        for d in (0, 1):
            out, ocb = nibbles(cart(self.tabs[d], pay))
            self.assertFalse(out[1::2].any() or (ocb[0::2] >> 4).any())
            e = shown(self.pals[d], pay) - shown(self.pals[1 - d], payload(out, ocb))
            self.assertLess(np.linalg.norm(e, axis=2).max(), 6.5, d)
            self.assertLess(np.abs(e[..., 0]).max(), 4.5, d)


if __name__ == "__main__":
    unittest.main()
