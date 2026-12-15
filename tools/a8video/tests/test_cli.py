"""The command (a8video.py): the field cadence, the size warning, and whole
runs on a small made-up clip (an MJPG AVI and a WAV made here)."""
import contextlib
import io
import math
import os
import sys
import tempfile
import unittest
import wave

import cv2
import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import a8v  # noqa: E402
import a8video  # noqa: E402
from consts import FIELD_RATE, field_rate  # noqa: E402

FRAMES, FPS = 8, 25.0          # 0.32 s


class TestSchedule(unittest.TestCase):
    def test_25fps(self):
        s = a8video.schedule(25, 25.0, 1.0)
        self.assertEqual((len(s), s[0], s[-1]), (60, 0, 24))
        self.assertTrue(all(b - a in (0, 1) for a, b in zip(s, s[1:])))
        self.assertTrue(all(s.count(i) in (2, 3) for i in range(25)))

    def test_30fps(self):           # under the field rate: every picture shown, in order
        s = a8video.schedule(30, 30.0, 1.0)
        self.assertEqual(sorted(set(s)), list(range(30)))
        self.assertEqual(s, sorted(s))

    def test_29_97fps(self):
        s = a8video.schedule(300, 30000 / 1001, 300 * 1001 / 30000)
        self.assertEqual(sorted(set(s)), list(range(300)))

    def test_60fps(self):           # faster than the fields: in order, none twice
        s = a8video.schedule(60, 60.0, 1.0)
        self.assertTrue(all(b > a for a, b in zip(s, s[1:])))

    def test_never_early_never_late(self):
        # field f (at f / 59.923 s) shows the last picture whose time has come
        for fps in (12.0, 24.0, 25.0, 30000 / 1001, 30.0, 50.0, 60.0):
            n = int(fps * 3)
            for f, p in enumerate(a8video.schedule(n, fps, 3.0)):
                with self.subTest(fps=fps, field=f):
                    self.assertLessEqual(p / fps, f / FIELD_RATE + 1e-9)
                    self.assertTrue(p == n - 1 or (p + 1) / fps > f / FIELD_RATE)

    def test_pal(self):             # 49.86 fields a second
        s = a8video.schedule(25, 25.0, 1.0, 1)
        self.assertEqual(len(s), 50)
        self.assertTrue(all(s.count(i) in (1, 2, 3) for i in range(25)) and s == sorted(s))
        self.assertAlmostEqual(field_rate(1), 15556.5 / 312, places=2)

    def test_fields(self):          # fields = ceil(duration x 59.923)
        self.assertEqual(len(a8video.schedule(250, 30.0, 27.7)), math.ceil(27.7 * FIELD_RATE))
        self.assertEqual(len(a8video.schedule(1, 25.0, 0.001)), 1)

    def test_size_warning(self):
        self.assertIsNone(a8video.size_warning(600_000))
        w = a8video.size_warning(9_000_000)
        self.assertIn("MB", w)
        self.assertIn("--end", w)


class TestRun(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        d = cls.tmp.name
        cls.avi = os.path.join(d, "clip.avi")
        vw = cv2.VideoWriter(cls.avi, cv2.VideoWriter_fourcc(*"MJPG"), FPS, (160, 120))
        for i in range(FRAMES):                     # bars that move, black bars at the sides
            f = np.zeros((120, 160, 3), np.uint8)
            for b, col in enumerate(((40, 200, 90), (200, 60, 30), (30, 90, 220), (220, 220, 220))):
                x = 20 + (b * 30 + i * 6) % 120
                f[:, x:x + 30] = col
            f[:, :20] = f[:, 140:] = 0
            vw.write(f)
        vw.release()
        cls.wav = os.path.join(d, "sound.wav")
        t = np.arange(int(22050 * FRAMES / FPS)) / 22050
        with wave.open(cls.wav, "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(22050)
            w.writeframes((np.sin(2 * np.pi * 440 * t) * 20000).astype("<i2").tobytes())

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_main(self, *args):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            r = a8video.main([self.avi, *args])
        return r, out.getvalue()

    def out(self, name):
        return os.path.join(self.tmp.name, name)

    def test_end_to_end(self):
        o = self.out("E2E.A8V")
        r, text = self.run_main("--audio", self.wav, "-o", o, "--preview")
        self.assertEqual(r, 0)
        hdr, fields = a8v.read_a8v(o)
        n = math.ceil(FRAMES / FPS * FIELD_RATE)                    # 20
        self.assertEqual((hdr["fields"], hdr["pictures"]), (n, FRAMES))
        s = a8video.schedule(FRAMES, FPS, FRAMES / FPS)
        self.assertEqual([p is not None for _, p in fields], [i == 0 or s[i] != s[i - 1] for i in range(n)])
        snd = np.frombuffer(b"".join(a for a, _ in fields), np.uint8)
        self.assertEqual((snd[0], snd[-1]), (0, 0))                 # voices off at both ends
        self.assertGreater(int(snd[len(snd) // 2 - 500:len(snd) // 2 + 500].max())
                           - int(snd[len(snd) // 2 - 500:len(snd) // 2 + 500].min()), 100)
        self.assertIn(f"{n} fields, {FRAMES} pictures", text)
        stem = o[:-4]
        for ext in ("avi", "wav", "png"):
            self.assertTrue(os.path.exists(stem + "-preview." + ext), ext)
        cap = cv2.VideoCapture(stem + "-preview.avi")
        self.assertEqual((int(cap.get(cv2.CAP_PROP_FRAME_COUNT)), int(cap.get(cv2.CAP_PROP_FRAME_WIDTH)),
                          int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))), (n, 560, 384))
        cap.release()

    def test_pal_end_to_end(self):      # --standard pal: 312 sound bytes a field, the PAL header
        o = self.out("PAL.A8V")
        r, text = self.run_main("--audio", self.wav, "-o", o, "--standard", "pal", "--preview")
        self.assertEqual(r, 0)
        hdr, fields = a8v.read_a8v(o)
        n = math.ceil(FRAMES / FPS * field_rate(1))                  # 17
        self.assertEqual((hdr["fields"], hdr["pictures"], hdr["standard"]), (n, FRAMES, 1))
        self.assertTrue(all(len(a) == 312 for a, _ in fields))
        snd = np.frombuffer(b"".join(a for a, _ in fields), np.uint8)
        self.assertEqual((snd[0], snd[-1]), (0, 0))
        self.assertGreater(int(snd[len(snd) // 2 - 500:len(snd) // 2 + 500].max())
                           - int(snd[len(snd) // 2 - 500:len(snd) // 2 + 500].min()), 100)
        cap = cv2.VideoCapture(o[:-4] + "-preview.avi")
        self.assertEqual(int(cap.get(cv2.CAP_PROP_FRAME_COUNT)), n)
        cap.release()

    def test_no_sound_silent(self):     # no --audio and no ffmpeg: silent, with a word why
        o = self.out("SILENT.A8V")
        r, text = self.run_main("-o", o, "--ffmpeg", "")
        self.assertEqual(r, 0)
        self.assertFalse(any(any(a) for a, _ in a8v.read_a8v(o)[1]))
        self.assertIn("ffmpeg", text)
        self.assertIn("--audio", text)
        self.assertIn("silent", text)

    def test_end_trims(self):           # --end 0.16: the frames before 0.16 s (4), and the sound
        o = self.out("END.A8V")
        r, _ = self.run_main("--audio", self.wav, "-o", o, "--end", "0.16")
        self.assertEqual(r, 0)
        hdr, fields = a8v.read_a8v(o)
        self.assertEqual((hdr["fields"], hdr["pictures"]), (math.ceil(0.16 * FIELD_RATE), 4))

    def test_start(self):               # --start 0.16: the other 4
        o = self.out("START.A8V")
        r, _ = self.run_main("--audio", self.wav, "-o", o, "--start", "0.16")
        self.assertEqual(r, 0)
        hdr, _ = a8v.read_a8v(o)
        self.assertEqual((hdr["fields"], hdr["pictures"]), (math.ceil(0.16 * FIELD_RATE), 4))


if __name__ == "__main__":
    unittest.main()
