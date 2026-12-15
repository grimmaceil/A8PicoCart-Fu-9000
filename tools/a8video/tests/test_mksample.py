"""mksample.py: the demo clip's frames and sound, and a one-second run."""
import os
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import a8v  # noqa: E402
import mksample  # noqa: E402


class TestSample(unittest.TestCase):
    def test_frames_differ_and_fade(self):
        a, b = mksample.frame(1.0), mksample.frame(5.0)
        self.assertEqual(a.shape, (480, 640, 3))
        self.assertGreater(float(np.abs(a.astype(int) - b.astype(int)).mean()), 10)
        self.assertLess(mksample.frame(0.0).mean(), 1)                 # starts black
        self.assertLess(mksample.frame(9.99).mean(), mksample.frame(9.0).mean() / 4)

    def test_audio_clean(self):
        pcm = mksample.make_audio()
        self.assertEqual(len(pcm), int(mksample.SECONDS * mksample.SR))
        self.assertGreater(int(np.abs(pcm).max()), 20000)
        self.assertLess(int(abs(pcm[0])), 400)                          # no click at the start
        self.assertLess(int(abs(int(pcm[-1]))), 400)                    # nor the end
        self.assertTrue((mksample.make_audio() == pcm).all())           # the same every time

    def test_short_run(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "S.A8V")
            self.assertEqual(mksample.main(["-o", out, "--seconds", "0.4"]), 0)
            hdr, fields = a8v.read_a8v(out)
            self.assertEqual((hdr["frames"], sum(p is not None for _, p in fields)), (10, 10))


if __name__ == "__main__":
    unittest.main()
