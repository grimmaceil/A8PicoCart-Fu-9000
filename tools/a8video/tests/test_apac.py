"""The picture (apac.py): the box and the fit, the search, the bytes."""
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import apac  # noqa: E402
import palette  # noqa: E402

PAL = palette.ntsc_model()


def shown(pic):
    """What the eye gets for each pixel: the row's two lines averaged in
    linear light (75 columns), Lab."""
    r = palette.srgb_to_linear(apac.render(pic, PAL))
    return palette.to_lab(palette.linear_to_srgb((r[0::2] + r[1::2]) / 2)[:, 2:77])


def best_possible(colours):
    """For each colour (n, 3), the smallest Lab distance any pixel can have:
    every tint t and brightness c (even) a row can have, every luminance l
    and hue h a pixel can have; the lines pal[t][l] and pal[h][c] mixed."""
    lin = palette.srgb_to_linear(PAL)
    mixes = []
    for t in range(16):
        for c in range(0, 16, 2):
            m = (lin[t, :, None, :] + lin[None, :, c, :]) / 2       # l, h, 3
            mixes.append(m.reshape(-1, 3))
    lab = palette.to_lab(palette.linear_to_srgb(np.concatenate(mixes)))
    want = palette.to_lab(np.asarray(colours, np.float32))
    return np.array([np.linalg.norm(lab - w, axis=1).min() for w in want])


def flat(rgb):
    return np.tile(np.asarray(rgb, np.float32), (96, 75, 1))


def smooth():
    yy, xx = np.mgrid[0:96, 0:75] / 75.0
    return np.stack([0.5 + 0.4 * np.sin(3 * xx + yy), 0.5 + 0.4 * np.sin(2 * yy + 1),
                     0.5 + 0.4 * np.cos(4 * xx * yy)], -1).astype(np.float32)


class TestBox(unittest.TestCase):
    def test_find_box_pillarbox(self):          # 854 x 480, black 84 px each side
        f = np.zeros((480, 854, 3), np.float32)
        f[:, 84:770] = .5
        b = apac.find_box([f])
        self.assertTrue(abs(b[0] - 84) <= 2 and abs(b[2] - 770) <= 2, b)

    def test_find_box_letterbox(self):          # 640 x 480, black 60 rows top and bottom
        f = np.zeros((480, 640, 3), np.float32)
        f[60:420] = .5
        b = apac.find_box([f])
        self.assertTrue(abs(b[1] - 60) <= 2 and abs(b[3] - 420) <= 2, b)

    def test_find_box_mean_of_frames(self):     # a dark scene in one frame isn't a bar
        a = np.zeros((120, 160, 3), np.float32)
        a[:, 20:140] = .6
        b = apac.find_box([a, np.zeros_like(a), a])
        self.assertEqual((b[0], b[2]), (20, 140))

    def test_find_box_none(self):
        self.assertEqual(apac.find_box([np.full((120, 160, 3), .5, np.float32)]), (0, 0, 160, 120))

    def test_fit_portrait(self):                # 480 wide x 854 tall: a narrow strip, centred
        o = apac.fit(np.ones((854, 480, 3), np.float32), (0, 0, 480, 854))
        self.assertEqual(o.shape, (96, 75, 3))
        self.assertLess(o[:, :10].max(), .01)
        self.assertLess(o[:, -10:].max(), .01)
        self.assertGreater(o[:, 30:45].min(), .9)
        cols = np.where(o[48, :, 0] > .5)[0]
        self.assertLessEqual(abs(int(cols[0]) - (74 - int(cols[-1]))), 1)       # centred
        # its shape kept: a GTIA pixel is 3.4 square pixels wide, a row 2 high
        self.assertAlmostEqual(len(cols) * 3.4 / (96 * 2), 480 / 854, delta=0.03)

    def test_fit_wide(self):                    # 16:9: letterboxed, its shape kept
        o = apac.fit(np.ones((480, 854, 3), np.float32), (0, 0, 854, 480))
        lit = np.where(o[:, 37, 0] > .5)[0]
        cols = np.where(o[48, :, 0] > .5)[0]
        top, bottom = lit[0], 95 - lit[-1]
        self.assertLessEqual(abs(int(top) - int(bottom)), 1)
        self.assertEqual(len(cols), 75)
        # a GTIA pixel is 2 colour clocks (1.70 square pixels each) wide, a row 2 lines
        aspect = len(cols) * 3.4 / (len(lit) * 2)
        self.assertAlmostEqual(aspect, 854 / 480, delta=0.05)

    def test_fit_4_3_fills(self):
        o = apac.fit(np.ones((480, 640, 3), np.float32), (0, 0, 640, 480))
        self.assertGreater(o.min(), .9)

    def test_fit_crops_to_box(self):
        f = np.zeros((480, 640, 3), np.float32)
        f[100:200, 300:400] = 1                 # the box itself is white
        o = apac.fit(f, (300, 100, 400, 200))
        self.assertGreater(o[48, 37].min(), .9)


class TestConvert(unittest.TestCase):
    def test_flat_colours_are_the_best_possible(self):
        cols = [(.5, .5, .5), (.8, .1, .1), (.1, .2, .6), (.85, .65, .5), (1, 1, 1), (0, 0, 0)]
        best = best_possible(cols)
        for rgb, b in zip(cols, best):
            with self.subTest(rgb):
                p = apac.Apac(PAL).convert(flat(rgb))
                d = np.linalg.norm(shown(p) - palette.to_lab(flat(rgb)), axis=-1)
                self.assertAlmostEqual(float(d.mean()), float(b), delta=0.05)
        self.assertLess(best[0], 1)             # grey can be shown as it is; white nearly
        self.assertLess(best[4], 4)             # (the hue line's brightness stops at 14)

    def test_a_colour_a_row(self):              # each row gets its own tint and brightness
        import colorsys
        rows = np.array([colorsys.hsv_to_rgb(r / 96, .7, .8) for r in range(96)], np.float32)
        img = np.repeat(rows[:, None, :], 75, axis=1)
        p = apac.Apac(PAL).convert(img)
        d = np.linalg.norm(shown(p) - palette.to_lab(img), axis=-1).mean(axis=1)
        self.assertTrue(np.allclose(d, best_possible(rows), atol=0.05))
        self.assertGreater(len(set(p.tint)), 10)

    def test_ranges_and_margins(self):
        rnd = np.random.default_rng(4)
        p = apac.Apac(PAL).convert(rnd.random((96, 75, 3), np.float32))
        self.assertEqual((p.lum.shape, p.hue.shape, p.tint.shape, p.bright.shape), ((96, 80), (96, 80), (96,), (96,)))
        self.assertTrue(p.lum.max() <= 15 and p.hue.max() <= 15 and p.tint.max() <= 15)
        self.assertTrue((p.bright % 2 == 0).all() and p.bright.max() <= 14)
        for a in (p.lum, p.hue):
            self.assertFalse(a[:, [0, 1, 77, 78, 79]].any())

    def test_hysteresis_keeps(self):
        # a picture 1% brighter: rows keep their colours (within 5% of the
        # best), more of them than with nothing kept
        kept = []
        for a in (apac.Apac(PAL), apac.Apac(PAL, keep=0.0)):
            p1 = a.convert(smooth())
            p2 = a.convert(np.clip(smooth() * 1.01, 0, 1))
            kept.append(((p1.tint == p2.tint) & (p1.bright == p2.bright)).mean())
        self.assertGreaterEqual(kept[0], .95)
        self.assertGreater(kept[0], kept[1])


class TestSmoothGrey(unittest.TestCase):
    def banded(self):
        """Rows alternating between two nearly-the-same colours: alone each
        row may pick its own tint; with smooth the choices stay together."""
        img = np.zeros((96, 75, 3), np.float32)
        img[0::2] = (.60, .50, .50)
        img[1::2] = (.50, .55, .50)
        return img

    def steps(self, pic):
        return int((np.diff(pic.tint.astype(int)) != 0).sum() + np.abs(np.diff(pic.bright.astype(int))).sum())

    def test_smooth_makes_no_more_jumps(self):
        img = self.banded()
        alone = self.steps(apac.Apac(PAL).convert(img))
        smoothed = self.steps(apac.Apac(PAL, smooth=3.0).convert(img))
        self.assertLessEqual(smoothed, alone)

    def test_smooth_zero_is_the_old_choice(self):
        img = smooth()
        a, b = apac.Apac(PAL).convert(img), apac.Apac(PAL, smooth=0.0).convert(img)
        self.assertTrue((a.tint == b.tint).all() and (a.lum == b.lum).all())

    def test_smooth_costs_little_on_a_flat_colour(self):
        c = (0.7, 0.3, 0.2)
        want = palette.to_lab(np.asarray(c, np.float32))
        d = np.linalg.norm(shown(apac.Apac(PAL, smooth=1.0).convert(flat(c))) - want, axis=-1).mean()
        self.assertLess(d, best_possible([c])[0] + 0.5)

    def test_grey_is_neutral(self):
        pic = apac.Apac(PAL, grey=True).convert(smooth())
        self.assertFalse(pic.tint.any())
        self.assertFalse(pic.hue.any())
        self.assertLess(float(np.abs(shown(pic)[..., 1:]).max()), 3.0)     # a*, b* near 0

    def test_grey_ramp_gets_lighter(self):
        ramp = np.tile(np.linspace(0.05, 0.95, 75, dtype=np.float32)[None, :, None], (96, 1, 3))
        L = shown(apac.Apac(PAL, grey=True).convert(ramp))[48, :, 0]
        self.assertGreater(L[-1] - L[0], 50)


class TestBytes(unittest.TestCase):
    def pic(self):
        z = np.zeros((96, 80), np.uint8)
        lum, hue = z.copy(), z.copy()
        lum[0, 0], lum[0, 1], hue[0, 0], hue[0, 1], lum[95, 79] = 1, 2, 3, 4, 9
        tint, bright = np.zeros(96, np.uint8), np.zeros(96, np.uint8)
        tint[0], bright[0], tint[95], bright[95] = 5, 6, 15, 14
        return apac.Pic(lum, hue, tint, bright)

    def test_payload_layout(self):
        b = apac.payload(self.pic())
        self.assertEqual(len(b), 7872)
        self.assertEqual((b[0], b[40], b[7680], b[7681]), (0x12, 0x34, 0x50, 0x06))
        self.assertEqual((b[190 * 40 + 39], b[7680 + 190], b[7680 + 191]), (0x09, 0xF0, 14))

    def test_render(self):
        r = apac.render(self.pic(), PAL)
        self.assertEqual(r.shape, (192, 80, 3))
        # luminance line: hue = the row's tint; hue line: luminance = its brightness
        self.assertTrue(np.allclose(r[0, 2], PAL[5, 0]) and np.allclose(r[1, 2], PAL[0, 6]))
        self.assertTrue(np.allclose(r[190, 76], PAL[15, 0]) and np.allclose(r[191, 76], PAL[0, 14]))
        self.assertFalse(r[:, [0, 1, 77, 78, 79]].any())      # under the black players


if __name__ == "__main__":
    unittest.main()
