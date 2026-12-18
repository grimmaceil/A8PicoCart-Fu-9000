"""The sound (audio.py): levels, the ramps, the filters, WAV files, ffmpeg."""
import os
import subprocess
import sys
import tempfile
import unittest
import wave

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import audio  # noqa: E402
import consts  # noqa: E402


def write_wav(path, x, sr, ch=1, width=2):
    """x: (n,) or (n, ch) in -1..1."""
    x = np.asarray(x, np.float64).reshape(len(x), -1)
    if width == 2:
        pcm = (x * 32767).round().astype("<i2").tobytes()
    else:
        pcm = (x * 127 + 128).round().astype(np.uint8).tobytes()
    with wave.open(path, "wb") as w:
        w.setnchannels(ch)
        w.setsampwidth(width)
        w.setframerate(sr)
        w.writeframes(pcm)


class TestAudio(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.tmp.cleanup()

    def path(self, name):
        return os.path.join(self.tmp.name, name)

    def test_levels(self):          # what the cart plays: round(s x 60 / 255)
        self.assertEqual(audio.levels(np.array([0, 1, 2, 4, 5, 128, 254, 255], np.uint8)).tolist(),
                         [0, 0, 0, 1, 1, 30, 60, 60])

    def test_ramps(self):           # from 0 (voices off) to the middle in 5 ms, and back
        s = audio.to_8bit(np.zeros(20000))
        n = round(0.005 * consts.LINE_RATE)                      # 78
        self.assertEqual((s[0], s[-1], s[n + 5], s[len(s) // 2]), (0, 0, 128, 128))
        self.assertTrue((np.diff(s[:n].astype(int)) >= 0).all())
        self.assertTrue((np.diff(s[-n:].astype(int)) <= 0).all())

    def test_sound_never_0_inside(self):   # 0 is "voices off": only the ends have it
        x = 0.3 * np.sin(np.arange(20000) / 7)
        x[10000] = -2                       # the loudest moment, downwards
        s = audio.to_8bit(x)
        n = round(0.005 * consts.LINE_RATE)
        self.assertEqual(int(s[n:-n].min()), 1)
        self.assertEqual(int(s[10000]), 1)

    def test_sine_range(self):      # 1 kHz, 1 s at 44.1 kHz: one sample a scan line, full range
        t = np.arange(44100) / 44100
        s = audio.to_8bit(audio.to_line_rate(audio.clean(np.sin(2 * np.pi * 1000 * t), 44100), 44100))
        self.assertAlmostEqual(len(s), consts.LINE_RATE, delta=3)
        self.assertGreater(int(s.max()) - int(s.min()), 200)

    def test_lowpass(self):         # 10 kHz is over 0.45 x 15.7 kHz: gone; 1 kHz stays
        t = np.arange(44100) / 44100
        hi = audio.to_line_rate(np.sin(2 * np.pi * 10000 * t), 44100)
        lo = audio.to_line_rate(np.sin(2 * np.pi * 1000 * t), 44100)
        self.assertLess(np.abs(hi[200:-200]).max(), .05)
        self.assertGreater(np.abs(lo[200:-200]).max(), .9)

    def test_up_from_a_low_rate(self):
        # an 8 or 11.025 kHz sound (a phone clip's, now that ffmpeg gives the clip's own rate) comes up
        # to the line rate as it is: 500 Hz and 3 kHz at full level (the low-pass meant for coming down
        # made 8 kHz's 3 kHz twice as loud)
        for sr in (8000, 11025):
            for f in (500, 3000):
                with self.subTest(sr=sr, f=f):
                    y = audio.to_line_rate(np.sin(2 * np.pi * f * np.arange(sr) / sr), sr)
                    self.assertAlmostEqual(len(y), consts.LINE_RATE, delta=1)
                    self.assertAlmostEqual(float(np.abs(y[500:-500]).max()), 1.0, delta=0.02)

    def test_ffmpeg_native_rate(self):
        # through ffmpeg: the clip's own rate, resampled once by the converter (it was 44.1 kHz first),
        # from start to end as asked
        ff = audio.find_ffmpeg()
        if not ff:
            print("\nSKIPPED: test_ffmpeg_native_rate: ffmpeg not found (PATH, $A8V_FFMPEG, winget's)", file=sys.stderr)
            self.skipTest("ffmpeg not found")
        for sr in (48000, 8000):
            p = self.path(f"s{sr}.flac")
            subprocess.run([ff, "-v", "error", "-y", "-f", "lavfi", "-i", f"sine=frequency=440:sample_rate={sr}:duration=1",
                            p], check=True)
            with self.subTest(sr=sr):
                x, got = audio.load_sound(p, ff)
                self.assertEqual((got, len(x)), (sr, sr))
                self.assertAlmostEqual(float(np.abs(x).max()), 0.125, delta=0.01)    # (lavfi's sine: 1/8 of full)
                x, _ = audio.load_sound(p, ff, 0.25, 0.75)
                self.assertEqual(len(x), sr // 2)

    def test_wav_16bit_stereo(self):
        p = self.path("s.wav")
        write_wav(p, np.tile([0.5, 0.25], (22050, 1)), 22050, ch=2)
        x, sr = audio.load_sound(p, None)
        self.assertEqual((sr, x.ndim, len(x)), (22050, 1, 22050))
        self.assertAlmostEqual(float(x.mean()), 0.375, places=3)   # the channels mixed

    def test_wav_8bit_and_trim(self):
        p = self.path("m.wav")
        write_wav(p, np.linspace(-1, 1, 8000), 8000, width=1)
        x, sr = audio.load_sound(p, None, start=0.25, end=0.5)
        self.assertEqual((sr, len(x)), (8000, 2000))
        self.assertAlmostEqual(float(x[0]), -0.5, delta=0.02)

    def test_needs_ffmpeg(self):
        with self.assertRaisesRegex(RuntimeError, "ffmpeg"):
            audio.load_sound("clip.mp4", None)

    def test_find_ffmpeg_explicit(self):
        p = self.path("ffmpeg.exe")
        open(p, "wb").close()
        self.assertEqual(audio.find_ffmpeg(p), p)
        self.assertIsNone(audio.find_ffmpeg(""))               # '' = none
        self.assertIsNone(audio.find_ffmpeg(self.path("missing.exe")))

    def test_preview_wav(self):     # the levels, held for a scan line each, at 44.1 kHz
        s8 = np.array([0] * 100 + [255] * 100, np.uint8)
        p = self.path("p.wav")
        audio.preview_wav(s8, p)
        with wave.open(p, "rb") as w:
            self.assertEqual((w.getframerate(), w.getsampwidth(), w.getnchannels()), (44100, 2, 1))
            v = np.frombuffer(w.readframes(w.getnframes()), "<i2")
        self.assertAlmostEqual(len(v), 200 * 44100 / consts.LINE_RATE, delta=2)
        self.assertLess(v[:200].max(), -20000)
        self.assertGreater(v[-200:].min(), 20000)


if __name__ == "__main__":
    unittest.main()
