"""The picture (apac.py): the box and the fit, the search and its table, the bytes."""
import glob
import os
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import apac  # noqa: E402
import palette  # noqa: E402

PAL = palette.builtin(0)


def shown(pic):
    """What the eye gets for each pixel: the row's two lines averaged in
    linear light (75 columns), Lab."""
    r = palette.srgb_to_linear(apac.render(pic, PAL))
    return palette.to_lab(palette.linear_to_srgb((r[0::2] + r[1::2]) / 2)[:, 2:77])


def mixes():
    """Every colour a pixel can have, in Lab, [tint t * 8 + brightness c / 2]
    [luminance l * 16 + hue h]: the lines pal[t][l] and pal[h][c] (hue 0:
    black, pal[0][0], at any brightness: GTIA's rule) mixed in linear light.
    Made here on its own, not from apac's."""
    lin = palette.srgb_to_linear(PAL)
    out = []
    for t in range(16):
        for c in range(0, 16, 2):
            hl = lin[:, c].copy()
            hl[0] = lin[0, 0]
            out.append(((lin[t, :, None, :] + hl[None, :, :]) / 2).reshape(-1, 3))     # l, h, 3
    return palette.to_lab(palette.linear_to_srgb(np.array(out)))


def best_possible(colours):
    """For each colour (n, 3), the smallest Lab distance any pixel can have."""
    lab = mixes().reshape(-1, 3)
    want = palette.to_lab(np.asarray(colours, np.float32))
    return np.array([np.linalg.norm(lab - w, axis=1).min() for w in want])


def exact(img):
    """The search without the table: each row's least sum, over a (tint,
    brightness), of its pixels' squared distances to the nearest mix of it
    (all 128 x 256 for every pixel: what Apac did before the table, with
    smooth 0), and the mean distance the pixels then have."""
    m = mixes()
    best = []
    for row in palette.to_lab(img).astype(np.float64):
        d = ((row[:, None, None, :] - m[None]) ** 2).sum(3).min(2)          # pixel, combo
        best.append(np.sqrt(d[:, d.sum(0).argmin()]))
    return float(np.mean(best))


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
        self.assertLess(best[0], 2)             # grey nearly as it is (two hues that cancel: a hue line has no grey,
        self.assertLess(best[4], 9)             # its hue 0 is black); white 8.5 off: a hue line's lightest is a colour at 14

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

    def test_hue_0_on_a_hue_line_is_black(self):
        # GTIA mode 11: a pixel of hue 0 has luminance 0 whatever COLBK's (the MiSTer core's gtia.vhdl;
        # GRAPHICS 11's colour 0): a row of hue 0 at brightness 14 shows black hue lines; the control, hue 1, the colour
        z = np.zeros((96, 80), np.uint8)
        b14 = np.full(96, 14, np.uint8)
        r = apac.render(apac.Pic(z, z, np.zeros(96, np.uint8), b14), PAL)
        self.assertTrue(np.array_equal(r[1::2, 2:77], np.broadcast_to(PAL[0, 0], (96, 75, 3))))
        r = apac.render(apac.Pic(z, z + 1, np.zeros(96, np.uint8), b14), PAL)
        self.assertTrue(np.array_equal(r[1::2, 2:77], np.broadcast_to(PAL[1, 14], (96, 75, 3))))
        # and the search's mixes say the same (apac.mix against this file's own)
        a = apac.Apac(PAL)
        m = a.mix.reshape(16, 8, 16, 16, 3)
        self.assertLess(float(np.abs(m[:, :, :, 0] - m[:, :1, :, 0]).max()), 1e-4)      # hue 0: the brightness changes nothing
        self.assertGreater(float(np.abs(m[:, 7, :, 1] - m[:, 0, :, 1]).max()), 20)      # hue 1: it does
        self.assertLess(float(np.abs(a.mix - mixes()).max()), 1e-3)

    def test_hysteresis_keeps(self):
        # a picture 1% brighter: rows keep their colours (within 5% of the
        # best), more of them than with nothing kept; each row alone, and smoothed
        for sm in (0.0, 1.0):
            kept = []
            for a in (apac.Apac(PAL, smooth=sm), apac.Apac(PAL, keep=0.0, smooth=sm)):
                p1 = a.convert(smooth())
                p2 = a.convert(np.clip(smooth() * 1.01, 0, 1))
                kept.append(((p1.tint == p2.tint) & (p1.bright == p2.bright)).mean())
            self.assertGreaterEqual(kept[0], .95, sm)
            self.assertGreater(kept[0], kept[1], sm)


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
        self.assertFalse(pic.bright.any())
        self.assertLess(float(np.abs(shown(pic)[..., 1:]).max()), 6.0)     # a*, b* as near 0 as the palette's greys

    def test_grey_is_the_luminance_lines_at_half_the_light(self):
        # the hue lines are black (hue 0), so a row shows half its luminance line's light: white
        # gets the top luminance (not a clipped upper half), a mid grey a middle one, and the
        # mean error against the source at half its light is under a luminance step
        a = apac.Apac(PAL, grey=True)
        self.assertTrue((a.convert(flat((1, 1, 1))).lum[:, 2:77] == 15).all())
        self.assertTrue((a.convert(flat((0, 0, 0))).lum == 0).all())
        mid = a.convert(flat((.5, .5, .5))).lum[:, 2:77]
        self.assertTrue((mid == mid[0, 0]).all() and 6 <= mid[0, 0] <= 9, mid[0, 0])
        ramp = np.tile(np.linspace(0, 1, 75, dtype=np.float32)[None, :, None], (96, 1, 3))
        half = palette.linear_to_srgb(palette.srgb_to_linear(ramp) / 2)
        d = np.linalg.norm(shown(apac.Apac(PAL, grey=True).convert(ramp)) - palette.to_lab(half), axis=-1)
        self.assertLess(float(d.mean()), 4.0)
        self.assertGreaterEqual(len(set(a.convert(ramp).lum[0, 2:77])), 15)    # (of 16: 75 steps miss one)

    def test_grey_ramp_gets_lighter(self):
        ramp = np.tile(np.linspace(0.05, 0.95, 75, dtype=np.float32)[None, :, None], (96, 1, 3))
        L = shown(apac.Apac(PAL, grey=True).convert(ramp))[48, :, 0]
        self.assertGreater(L[-1] - L[0], 50)


class TestTable(unittest.TestCase):
    """The table against the exact search, and its file."""
    def test_cells_get_the_nearest_mix(self):
        # the grid's own colours: the table's mix is the nearest of each (tint, brightness)
        # (a tie may fall either way: the distances are compared, to 0.01)
        a, m = apac.Apac(PAL), mixes().astype(np.float64)
        rnd = np.random.default_rng(7)
        q = np.r_[rnd.integers(0, apac.GRID, (300, 3)), [[0, 0, 0], [apac.GRID - 1] * 3]]
        lab = palette.to_lab((q / (apac.GRID - 1)).astype(np.float32)).astype(np.float64)
        d = np.linalg.norm(lab[:, None, None] - m[None], axis=3)            # colour, combo, mix
        got = np.take_along_axis(d, a.tab[(q[:, 0] * apac.GRID + q[:, 1]) * apac.GRID + q[:, 2]][..., None].astype(int), 2)[..., 0]
        self.assertLess(float(np.abs(got - d.min(2)).max()), 0.01)

    def test_any_colour_is_near_the_nearest(self):
        # colours between the grid's: the cell's mix is at most 5 Lab further than the
        # nearest of the (tint, brightness), 0.05 in the mean (measured on 960: 4.1 and 0.024;
        # hence the rows' 16 likeliest searched exactly: the flat colours of TestConvert)
        a, m = apac.Apac(PAL), mixes().astype(np.float64)
        rgb = np.random.default_rng(8).random((300, 3), np.float32)
        q = np.rint(rgb * (apac.GRID - 1)).astype(int)
        d = np.linalg.norm(palette.to_lab(rgb).astype(np.float64)[:, None, None] - m[None], axis=3)
        got = np.take_along_axis(d, a.tab[(q[:, 0] * apac.GRID + q[:, 1]) * apac.GRID + q[:, 2]][..., None].astype(int), 2)[..., 0]
        over = got - d.min(2)
        self.assertLess(float(over.max()), 5)
        self.assertLess(float(over.mean()), 0.05)
        self.assertGreaterEqual(float(over.min()), 0)

    def test_flat_colours_get_the_best_combo(self):
        # 480 flat colours, a row each: a row's pixels share a cell, so the table alone would
        # give 3% of them a (tint, brightness) over 0.05 Lab worse than the best, up to 3.4;
        # with the 16 likeliest searched exactly: 0.2 at most (measured on 960: 0.11)
        cols = np.random.default_rng(3).random((480, 3), np.float32)
        a, over = apac.Apac(PAL, keep=0.0), []
        for i in range(0, 480, 96):
            img = np.repeat(cols[i:i + 96, None], 75, axis=1)
            over += list(np.linalg.norm(shown(a.convert(img)) - palette.to_lab(img), axis=-1).mean(1) - best_possible(cols[i:i + 96]))
        self.assertLess(max(over), 0.2)
        self.assertLess(float(np.mean(over)), 0.005)

    def test_pictures_as_good_as_the_exact_search(self):
        # whole pictures, each row choosing alone (smooth 0): the mean Lab distance to the
        # source is within 0.02 of the exact search's (all 128 x 256 mixes for every pixel)
        rnd = np.random.default_rng(9)
        for name, img in (("smooth", smooth()), ("noise", rnd.random((96, 75, 3), np.float32))):
            with self.subTest(name):
                got = np.linalg.norm(shown(apac.Apac(PAL, smooth=0.0).convert(img)) - palette.to_lab(img), axis=-1).mean()
                self.assertLess(abs(float(got) - exact(img)), 0.02)

    def test_cache(self):
        # the table is a file in CACHE named by the palette (and grey, and the grid): made
        # once, read after (a marked file comes back as it is), another palette another file
        old = apac.CACHE
        with tempfile.TemporaryDirectory() as d:
            apac.CACHE = d
            try:
                a = apac.Apac(PAL, grey=True)
                files = glob.glob(os.path.join(d, "a8video-*.npy"))
                self.assertEqual((len(files), os.listdir(d)), (1, [os.path.basename(files[0])]))    # (no .tmp left)
                self.assertEqual((a.tab.shape, a.tab.dtype), ((apac.GRID ** 3, 1), np.uint8))
                g = np.arange(0, apac.GRID ** 3, 997)                       # as made here (not a file of an earlier run):
                rgb = np.stack([g // apac.GRID ** 2, g // apac.GRID % apac.GRID, g % apac.GRID], 1) / (apac.GRID - 1)
                dist = np.linalg.norm(palette.to_lab(rgb.astype(np.float32))[:, None] - a.mix[0][None], axis=2)
                self.assertLess(float(np.abs(dist[np.arange(len(g)), a.tab[g, 0]] - dist.min(1)).max()), 0.01)   # the nearest grey mix
                self.assertTrue(np.array_equal(apac.Apac(PAL, grey=True).tab, a.tab))
                np.save(files[0], a.tab ^ 1)
                self.assertTrue(np.array_equal(apac.Apac(PAL, grey=True).tab, a.tab ^ 1))            # read, not made again
                other = PAL.copy()
                other[0, 8, 1] += 1 / 255                                   # one channel of one colour
                b = apac.Apac(other, grey=True)
                self.assertEqual(len(os.listdir(d)), 2)
                self.assertFalse(np.array_equal(b.tab, a.tab ^ 1))
                apac.Apac(palette.builtin(1), grey=True)
                self.assertEqual(len(os.listdir(d)), 3)
            finally:
                apac.CACHE = old


class TestBytes(unittest.TestCase):
    def pic(self):
        z = np.zeros((96, 80), np.uint8)
        lum, hue = z.copy(), z.copy()
        lum[0, 0], lum[0, 1], hue[0, 0], hue[0, 1], lum[95, 79], hue[0, 3] = 1, 2, 3, 4, 9, 7
        tint, bright = np.zeros(96, np.uint8), np.zeros(96, np.uint8)
        tint[0], bright[0], tint[95], bright[95] = 5, 6, 15, 14
        return apac.Pic(lum, hue, tint, bright)

    def test_payload_layout(self):
        b = apac.payload(self.pic())
        self.assertEqual(len(b), 7872)
        self.assertEqual((b[0], b[40], b[41], b[7680], b[7681]), (0x12, 0x34, 0x07, 0x50, 0x06))
        self.assertEqual((b[190 * 40 + 39], b[7680 + 190], b[7680 + 191]), (0x09, 0xF0, 14))

    def test_render(self):
        r = apac.render(self.pic(), PAL)
        self.assertEqual(r.shape, (192, 80, 3))
        # luminance line: hue = the row's tint; hue line: luminance = its brightness (hue 0: black)
        self.assertTrue(np.allclose(r[0, 2], PAL[5, 0]) and np.allclose(r[1, 3], PAL[7, 6]) and np.allclose(r[1, 2], PAL[0, 0]))
        self.assertTrue(np.allclose(r[190, 76], PAL[15, 0]) and np.allclose(r[191, 76], PAL[0, 0]))
        self.assertFalse(r[:, [0, 1, 77, 78, 79]].any())      # under the black players


if __name__ == "__main__":
    unittest.main()
