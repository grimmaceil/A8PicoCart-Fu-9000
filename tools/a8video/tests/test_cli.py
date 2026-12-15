"""The command (a8video.py): which frames a file gets (never one added, a
clip over the standard's frame rate thinned to it), where their sound
starts, the size warning, and whole runs on small made-up clips (MJPG AVIs
and a WAV made here)."""
import contextlib
import io
import math
import os
import struct
import sys
import tempfile
import unittest
import wave
from fractions import Fraction

import cv2
import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import a8v  # noqa: E402
import a8video  # noqa: E402
from consts import field_rate, line_rate  # noqa: E402

FRAMES, FPS = 8, 25.0          # 0.32 s
NTSC_FPS = Fraction(30000, 1001)
RATES = [Fraction(12), Fraction(15), Fraction(24000, 1001), Fraction(24), Fraction(25), NTSC_FPS, Fraction(30),
         Fraction(48), Fraction(50), Fraction(60000, 1001), Fraction(60), Fraction(120)]


class TestKeep(unittest.TestCase):
    def test_caps(self):            # the standards' frame rates, exactly
        self.assertEqual(a8video.CAP, {0: Fraction(30000, 1001), 1: Fraction(25)})

    def test_at_or_under_the_cap_every_frame(self):
        for std, fps in [(0, f) for f in RATES if f <= NTSC_FPS] + [(1, f) for f in RATES if f <= 25]:
            with self.subTest(std=std, fps=float(fps)):
                self.assertEqual(a8video.keep(500, fps, std), list(range(500)))

    def test_never_a_frame_added(self):
        # at any rate, on either standard: frames of the clip, in order, none twice
        for std in (0, 1):
            for fps in RATES:
                for n in (1, 2, 7, 1001, 1234):
                    k = a8video.keep(n, fps, std)
                    with self.subTest(std=std, fps=float(fps), n=n):
                        self.assertEqual(k[0], 0)
                        self.assertTrue(all(b > a for a, b in zip(k, k[1:])))
                        self.assertTrue(set(k) <= set(range(n)))
                        self.assertLessEqual(len(k), n)

    def test_over_the_cap_thinned_to_it(self):
        for std in (0, 1):
            cap = a8video.CAP[std]
            for fps in (f for f in RATES if f > cap):
                n = int(fps * 20)                               # 20 s
                k = a8video.keep(n, fps, std)
                with self.subTest(std=std, fps=float(fps)):
                    # the cap's pictures a second, no more (the count in 20 s, to a picture)
                    self.assertLessEqual(len(k), math.ceil(n / fps * cap))
                    self.assertGreaterEqual(len(k), math.floor(n / fps * cap))
                    # evenly: picture j is the clip's first frame at or after j / cap seconds
                    for j, i in enumerate(k):
                        self.assertTrue(Fraction(j) / cap <= i / fps < Fraction(j) / cap + 1 / fps, (j, i))

    def test_the_usual_cases(self):
        self.assertEqual(a8video.keep(12, Fraction(60), 1)[:5], [0, 3, 5, 8, 10])              # 60 -> 25 on PAL
        self.assertEqual(a8video.keep(12, Fraction(50), 1), [0, 2, 4, 6, 8, 10])                # 50 -> 25: every other
        self.assertEqual(a8video.keep(12, Fraction(60000, 1001), 0), [0, 2, 4, 6, 8, 10])       # 59.94 -> 29.97
        self.assertEqual(a8video.keep(12, Fraction(30), 1), [0, 2, 3, 4, 5, 6, 8, 9, 10, 11])   # 30 -> 25: five of six
        k = a8video.keep(3003, Fraction(30), 0)                                                 # 30.000 -> 29.97: one in 1,001 goes
        self.assertEqual(len(k), 3000)
        self.assertEqual(sorted(set(range(3003)) - set(k)), [1, 1002, 2003])
        self.assertEqual(len(a8video.keep(3003, NTSC_FPS, 0)), 3003)                            # 29.97 itself: all
        self.assertEqual(len(a8video.keep(250, Fraction(25), 1)), 250)                          # 25 on PAL: all
        self.assertEqual(len(a8video.keep(240, Fraction(24), 0)), 240)                          # film: all, on both
        self.assertEqual(len(a8video.keep(240, Fraction(24), 1)), 240)

    def test_starts(self):
        # a frame starts at its own time in the clip, to the nearest sample: no drift, and the end is the clip's
        for std in (0, 1):
            rate = line_rate(std)
            for fps in RATES:
                n = int(fps * 7)
                k = a8video.keep(n, fps, std)
                at = a8video.starts(k, n, fps, rate)
                with self.subTest(std=std, fps=float(fps)):
                    self.assertEqual(len(at), len(k) + 1)
                    self.assertEqual((at[0], at[-1]), (0, round(n / fps * rate)))
                    self.assertTrue(all(b > a for a, b in zip(at, at[1:])))
                    self.assertTrue(all(abs(a - float(i / fps) * rate) <= 0.5 for a, i in zip(at, k)))

    def test_size_warning(self):
        self.assertIsNone(a8video.size_warning(600_000))
        w = a8video.size_warning(9_000_000)
        self.assertIn("MB", w)
        self.assertIn("--end", w)


def records(path):
    """(pic_len, samples) of each record, by hand."""
    with open(path, "rb") as f:
        data = f.read()
    at, out = 64, []
    while at < len(data):
        n, ns = struct.unpack_from("<HI", data, at)
        out.append((n, ns))
        at += 6 + n + ns
    return out


class TestRun(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.avi = cls.clip("clip.avi", FPS, FRAMES)
        cls.wav = os.path.join(cls.tmp.name, "sound.wav")
        t = np.arange(int(22050 * FRAMES / FPS)) / 22050
        with wave.open(cls.wav, "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(22050)
            w.writeframes((np.sin(2 * np.pi * 440 * t) * 20000).astype("<i2").tobytes())

    @classmethod
    def clip(cls, name, fps, frames, every=1):
        """bars that move (6 pixels each `every` frames), black bars at the sides"""
        path = os.path.join(cls.tmp.name, name)
        vw = cv2.VideoWriter(path, cv2.VideoWriter_fourcc(*"MJPG"), fps, (160, 120))
        for i in range(frames):
            f = np.zeros((120, 160, 3), np.uint8)
            for b, col in enumerate(((40, 200, 90), (200, 60, 30), (30, 90, 220), (220, 220, 220))):
                x = 20 + (b * 30 + i // every * 6) % 120
                f[:, x:x + 30] = col
            f[:, :20] = f[:, 140:] = 0
            vw.write(f)
        vw.release()
        return path

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_main(self, *args, avi=None):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            r = a8video.main([avi or self.avi, *args])
        return r, out.getvalue()

    def out(self, name):
        return os.path.join(self.tmp.name, name)

    def check_run(self, std, *args):
        o = self.out(f"E2E{std}.A8V")
        r, text = self.run_main("--audio", self.wav, "-o", o, "--preview", *args)
        self.assertEqual(r, 0)
        hdr, frames = a8v.read_a8v(o)
        rate = line_rate(std)
        total = round(FRAMES / FPS * rate)                          # 5,024 NTSC, 4,978 PAL
        # the clip's 8 frames, each once with its picture, 0.04 s of sound each
        self.assertEqual(hdr, {"version": 2, "standard": std, "frames": FRAMES, "rate": round(rate * 1000)})
        self.assertTrue(all(p is not None for _, p in frames))
        self.assertEqual([len(s) for s, _ in frames],
                         [round((i + 1) / FPS * rate) - round(i / FPS * rate) for i in range(FRAMES)])
        self.assertTrue(all(n > 0 and ns > 0 for n, ns in records(o)))
        snd = np.frombuffer(b"".join(s for s, _ in frames), np.uint8)
        self.assertEqual((len(snd), snd[0], snd[-1]), (total, 0, 0))    # voices off at both ends
        self.assertGreater(int(snd[len(snd) // 2 - 500:len(snd) // 2 + 500].max())
                           - int(snd[len(snd) // 2 - 500:len(snd) // 2 + 500].min()), 100)
        self.assertIn(f"{FRAMES} pictures (25.00 a second)", text)
        stem = o[:-4]
        for ext in ("avi", "wav", "png"):
            self.assertTrue(os.path.exists(stem + "-preview." + ext), ext)
        # the preview: a picture a field of the standard's machine
        cap = cv2.VideoCapture(stem + "-preview.avi")
        self.assertEqual((int(cap.get(cv2.CAP_PROP_FRAME_COUNT)), int(cap.get(cv2.CAP_PROP_FRAME_WIDTH)),
                          int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))), (math.ceil(total / (262, 312)[std]), 560, 384))
        self.assertAlmostEqual(cap.get(cv2.CAP_PROP_FPS), field_rate(std), places=1)
        cap.release()
        return o

    def test_end_to_end(self):
        self.check_run(0)

    def test_pal_end_to_end(self):      # --standard pal: PAL's line rate for the sound, the PAL header
        self.check_run(1, "--standard", "pal")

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
        hdr, frames = a8v.read_a8v(o)
        self.assertEqual((hdr["frames"], sum(len(s) for s, _ in frames)), (4, round(0.16 * line_rate(0))))

    def test_start(self):               # --start 0.16: the other 4
        o = self.out("START.A8V")
        r, _ = self.run_main("--audio", self.wav, "-o", o, "--start", "0.16")
        self.assertEqual(r, 0)
        hdr, _ = a8v.read_a8v(o)
        self.assertEqual(hdr["frames"], 4)

    def convert(self, name, fps, frames, std=0, every=1):
        """(the file's frames, its bytes) of a made-up clip, --grey (fast)"""
        o = self.out(name + ".A8V")
        r, _ = self.run_main("-o", o, "--ffmpeg", "", "--grey", "--standard", ("ntsc", "pal")[std],
                             avi=self.clip(name + ".avi", fps, frames, every))
        self.assertEqual(r, 0)
        hdr, got = a8v.read_a8v(o)
        self.assertEqual(hdr["frames"], len(got))
        self.assertTrue(all(n > 0 and ns > 0 for n, ns in records(o)))
        return got, sum(n for n, _ in records(o))

    def test_frame_rates(self):
        # 0.8 s of the same motion at each rate: a slow clip is a small file,
        # a clip over the standard's rate is thinned to it; no frame is added
        f15, b15 = self.convert("F15", 15, 12, every=1)
        f30, b30 = self.convert("F2997", 30000 / 1001, 24, every=1)
        f60, b60 = self.convert("F5994", 60000 / 1001, 48, every=2)
        f30n, _ = self.convert("F30N", 30, 24)
        f30p, _ = self.convert("F30P", 30, 24, std=1)
        f24p, _ = self.convert("F24P", 24, 19, std=1)
        f50p, _ = self.convert("F50P", 50, 40, std=1)
        self.assertEqual([len(f) for f in (f15, f30, f60, f30n, f30p, f24p, f50p)], [12, 24, 24, 23, 20, 19, 20])
        self.assertTrue(0.35 < b15 / b30 < 0.65, (b15, b30))        # half the pictures, about half the bytes
        self.assertTrue(0.8 < b60 / b30 < 1.25, (b60, b30))         # 59.94 thinned: 29.97's file
        # each lasts as long as its clip: the sound is the clock
        for f, secs, std in ((f15, 12 / 15, 0), (f30, 24 * 1001 / 30000, 0), (f60, 48 * 1001 / 60000, 0), (f30n, 0.8, 0),
                             (f30p, 0.8, 1), (f24p, 19 / 24, 1), (f50p, 0.8, 1)):
            self.assertEqual(sum(len(s) for s, _ in f), round(secs * line_rate(std)))
        # 15 fps: a picture every 1/15 s, twice 30's
        self.assertTrue(all(abs(len(s) - line_rate(0) / 15) <= 1 for s, _ in f15))
        # 50 on PAL: every other frame, 25 a second exactly
        self.assertTrue(all(abs(len(s) - line_rate(1) / 25) <= 1 for s, _ in f50p))
        # 30 on PAL: five of six frames stay, so one picture in five lasts two frames' time
        self.assertEqual(sorted(set(round(len(s) / (line_rate(1) / 30)) for s, _ in f30p)), [1, 2])

    def test_standards_differ(self):
        # the same clip for each standard: the same frames, each standard's own sound rate and hues
        n, _ = a8v.read_a8v(self.check_run(0))
        p, _ = a8v.read_a8v(self.check_run(1, "--standard", "pal"))
        self.assertEqual((n["frames"], p["frames"]), (FRAMES, FRAMES))
        self.assertEqual((n["rate"], p["rate"]), (15699759, 15556557))


if __name__ == "__main__":
    unittest.main()
