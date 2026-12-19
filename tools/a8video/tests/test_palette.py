"""The palettes (palette.py): the built-in measured ones, a file's, sRGB."""
import os
import sys
import tempfile
import unittest
import zlib

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import palette  # noqa: E402


class TestPalette(unittest.TestCase):
    def test_builtin_files(self):   # the two measured palettes, byte for byte: 768 bytes, the CRC32 on record
        for std, crc in ((0, 0xEDE5DCFA), (1, 0x6006E6E6)):
            name, want = palette.BUILTIN[std]
            with open(os.path.join(os.path.dirname(palette.__file__), name), "rb") as f:
                raw = f.read()
            self.assertEqual((len(raw), zlib.crc32(raw), want), (768, crc, crc), name)
            p = palette.builtin(std)
            self.assertEqual((p.shape, p.dtype), ((16, 16, 3), np.float32))
            self.assertTrue(np.array_equal(np.rint(p * 255).astype(np.uint8).tobytes(), raw))   # entry hue*16+lum
        self.assertFalse(np.array_equal(palette.builtin(0), palette.builtin(1)))

    def test_hue0_is_grey(self):
        # hue 0 is the greys, black to white: next to no colour (NTSC's measured
        # greys are a little purple: a* b* up to 5.5), and every other hue has some
        for std in (0, 1):
            lab = palette.to_lab(palette.builtin(std))
            self.assertLess(float(np.abs(lab[0, :, 1:]).max()), 6, std)
            self.assertGreater(float(np.linalg.norm(lab[1:, 8, 1:], axis=1).min()), 20, std)
            self.assertLess(float(lab[0, 0, 0]), 1)
            self.assertGreater(float(lab[0, 15, 0]), 98)

    def test_luminance_rises(self):
        for std in (0, 1):
            y = palette.to_lab(palette.builtin(std))[..., 0]
            self.assertTrue((np.diff(y, axis=1) >= 0).all(), std)      # every hue, lum 0..15 (the top ones clip)
            self.assertGreater(float((y[:, 15] - y[:, 0]).min()), 50, std)

    def test_hues_go_round(self):
        # hues 1-15 go round the colour wheel (PAL's 1 and 15 are the same colour): no gap of 90 degrees
        for std in (0, 1):
            ab = palette.to_lab(palette.builtin(std))[1:, 8, 1:]
            ang = np.sort(np.degrees(np.arctan2(ab[:, 1], ab[:, 0])) % 360)
            self.assertLess(np.diff(np.r_[ang, ang[0] + 360]).max(), 90, std)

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
