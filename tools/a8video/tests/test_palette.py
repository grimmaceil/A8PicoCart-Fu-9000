"""The NTSC palette (palette.py): the model, Altirra's export, sRGB."""
import os
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import palette  # noqa: E402


class TestPalette(unittest.TestCase):
    def test_shape(self):
        p = palette.ntsc_model()
        self.assertEqual(p.shape, (16, 16, 3))
        self.assertTrue(((p >= 0) & (p <= 1)).all())

    def test_hue0_is_grey(self):
        p = palette.ntsc_model()
        self.assertTrue(np.allclose(p[0, :, 0], p[0, :, 1]) and np.allclose(p[0, :, 1], p[0, :, 2]))

    def test_luminance_rises(self):
        y = palette.to_lab(palette.ntsc_model())[..., 0]
        self.assertTrue((np.diff(y, axis=1) > 0).all())          # every hue, lum 0..15

    def test_hues_differ(self):
        # hues 1-15 go round the colour wheel: no two the same colour
        ab = palette.to_lab(palette.ntsc_model())[1:, 8, 1:]
        d = np.linalg.norm(ab[:, None] - ab[None, :], axis=2)
        self.assertGreater(d[~np.eye(15, dtype=bool)].min(), 5)

    def test_pal_model(self):       # PAL's stand-in: greys on hue 0, the hues spread round the circle
        p = palette.pal_model()
        self.assertTrue(np.allclose(p[0, :, 0], p[0, :, 1]) and np.allclose(p[0, :, 1], p[0, :, 2]))
        ab = palette.to_lab(p)[1:, 8, 1:]
        ang = np.sort(np.degrees(np.arctan2(ab[:, 1], ab[:, 0])) % 360)
        self.assertLess(np.diff(np.r_[ang, ang[0] + 360]).max(), 90)
        self.assertTrue(np.array_equal(palette.model(1), palette.pal_model()))
        self.assertTrue(np.array_equal(palette.model(0), palette.ntsc_model()))

    def test_load_pal(self):
        raw = bytes((i * 3 + c) % 256 for i in range(256) for c in range(3))
        with tempfile.TemporaryDirectory() as d:
            f = os.path.join(d, "a.pal")
            with open(f, "wb") as fp:
                fp.write(raw)
            p = palette.load_pal(f)
            with open(f, "wb") as fp:
                fp.write(raw[:700])
            with self.assertRaises(ValueError):
                palette.load_pal(f)
        self.assertEqual(p.shape, (16, 16, 3))
        self.assertAlmostEqual(float(p[1, 2, 0]), ((18 * 3) % 256) / 255, places=6)   # entry hue*16+lum
        self.assertAlmostEqual(float(p[1, 2, 2]), ((18 * 3 + 2) % 256) / 255, places=6)

    def test_srgb(self):
        self.assertAlmostEqual(float(palette.srgb_to_linear(0.5)), 0.214, places=3)
        self.assertAlmostEqual(float(palette.linear_to_srgb(0.214)), 0.5, places=3)
        x = np.linspace(0, 1, 101)
        self.assertTrue(np.allclose(palette.linear_to_srgb(palette.srgb_to_linear(x)), x, atol=1e-5))

    def test_to_lab(self):
        lab = palette.to_lab(np.array([[1, 1, 1], [0, 0, 0], [1, 0, 0]], np.float32))
        self.assertTrue(np.allclose(lab[0], [100, 0, 0], atol=0.5))
        self.assertTrue(np.allclose(lab[1], [0, 0, 0], atol=0.5))
        self.assertTrue(np.allclose(lab[2], [53.2, 80.1, 67.2], atol=1))


if __name__ == "__main__":
    unittest.main()
