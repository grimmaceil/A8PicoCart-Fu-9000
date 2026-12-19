"""The sound (audio.py): levels, its ends at the middle, the filters, WAV files, ffmpeg."""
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

    def test_levels(self):          # what the cart plays: round(s x 60 / 255), every s (video.c: (s x 60 + 127) / 255)
        self.assertEqual(audio.levels(np.array([0, 1, 2, 4, 5, 128, 254, 255], np.uint8)).tolist(),
                         [0, 0, 0, 1, 1, 30, 60, 60])
        self.assertEqual(audio.levels(np.arange(256)).tolist(), [int(s * 60 / 255 + 0.5) for s in range(256)])

    def test_ends_rest_at_the_middle(self):
        # the file's first and last samples are the middle (128, level 30), the sound faded in from it
        # and out to it over 5 ms: played round and round the end meets the start (the ends were 0,
        # voices off, with a ramp to the middle: a dip of half POKEY's range at every round, a pop)
        n = round(0.005 * consts.LINE_RATE)                      # 78
        self.assertTrue((audio.to_8bit(np.zeros(20000)) == 128).all())
        s = audio.to_8bit(np.sin(np.arange(20000) / 3)).astype(int)     # loud, 833 Hz
        self.assertEqual((s[0], s[-1]), (128, 128))
        env = 127 * np.linspace(0, 1, n) + 1
        self.assertTrue((np.abs(s[:n] - 128) <= env).all())
        self.assertTrue((np.abs(s[-n:] - 128) <= env[::-1]).all())
        self.assertGreater(int(np.ptp(s[n:2 * n])), 200)                # full range right after the fade
        self.assertGreater(int(np.ptp(s[-2 * n:-n])), 200)
        # no 0 anywhere near the ends: the junction, the last 10 ms and the first, stays within the fades
        j = np.r_[s[-n:], s[:n]]
        self.assertGreater(int(j.min()), 0)
        self.assertEqual(audio.levels(j[n - 3:n + 3]).tolist(), [29, 30, 30, 30, 30, 31])   # (what the cart plays across it)
        self.assertLessEqual(int(np.abs(np.diff(j[n - 8:n + 8])).max()), 12)
        for k in (2, 3, 10, 100, 156, 157):                             # a sound shorter than the two fades
            s = audio.to_8bit(np.ones(k))
            self.assertEqual((len(s), s[0], s[-1]), (k, 128, 128), k)

    def test_sound_never_0(self):          # 0 was "voices off": no sample has it, the loudest moment downwards is 1
        x = 0.3 * np.sin(np.arange(20000) / 7)
        x[10000] = -2
        s = audio.to_8bit(x)
        self.assertEqual((int(s.min()), int(s[10000])), (1, 1))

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
