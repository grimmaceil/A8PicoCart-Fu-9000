"""The command (a8video.py): which frames a file gets (never one added, a
clip over the standard's frame rate thinned to it, by each frame's own
time), where their sound starts and how it ends, the size warning, and
whole runs on small made-up clips (MJPG AVIs and WAVs made here; variable-
and constant-rate mkv and mp4, MPEG-PS, AVI and raw MPEG-2 with B-frames
made by ffmpeg, if it's there)."""
import contextlib
import io
import math
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
import wave
from fractions import Fraction

import cv2
import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import a8v  # noqa: E402
import a8video  # noqa: E402
import audio  # noqa: E402
from consts import field_rate, line_rate  # noqa: E402

FRAMES, FPS = 8, 25.0          # 0.32 s
SL = a8video.SLACK             # 1 ms
NTSC_FPS = Fraction(30000, 1001)
RATES = [Fraction(12), Fraction(15), Fraction(24000, 1001), Fraction(24), Fraction(25), NTSC_FPS, Fraction(30),
         Fraction(48), Fraction(50), Fraction(60000, 1001), Fraction(60), Fraction(120)]


def times(n, fps, ms=False):
    """n frames' times at fps, in s (exact, as frames_of() gives them); ms:
    to the ms, half up, as ffmpeg writes Matroska and WebM"""
    return [Fraction(math.floor(i * 1000 / fps + Fraction(1, 2)), 1000) if ms else i / fps for i in range(n)]


def wav(path, secs, f=1000.0, at=0.0, sr=22050):
    """a sine of f Hz, 0.6 of full scale, from at s (silence before) to secs"""
    t = np.arange(int(sr * secs)) / sr
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes((np.sin(2 * np.pi * f * t) * (t >= at) * 20000).astype("<i2").tobytes())
    return path


class TestKeep(unittest.TestCase):
    def test_caps(self):            # the standards' frame rates, exactly
        self.assertEqual(a8video.CAP, {0: Fraction(30000, 1001), 1: Fraction(25)})

    def test_at_or_under_the_cap_every_frame(self):
        # exact times and Matroska's ms (29.97's frame 1 at 33 ms, under 1 / cap: still kept)
        for std, fps in [(0, f) for f in RATES if f <= NTSC_FPS] + [(1, f) for f in RATES if f <= 25]:
            for ms in (False, True):
                with self.subTest(std=std, fps=float(fps), ms=ms):
                    self.assertEqual(a8video.keep(times(500, fps, ms), std), list(range(500)))

    def test_never_a_frame_added(self):
        # at any rate, on either standard: frames of the clip, in order, none twice
        for std in (0, 1):
            for fps in RATES:
                for n in (1, 2, 7, 1001, 1234):
                    k = a8video.keep(times(n, fps), std)
                    with self.subTest(std=std, fps=float(fps), n=n):
                        self.assertEqual(k[0], 0)
                        self.assertTrue(all(b > a for a, b in zip(k, k[1:])))
                        self.assertTrue(set(k) <= set(range(n)))
                        self.assertLessEqual(len(k), n)

    def test_over_the_cap_thinned_to_it(self):
        for std in (0, 1):
            cap = a8video.CAP[std]
            for fps in (f for f in RATES if f > cap):
                for ms in (False, True):
                    n = int(fps * 20)                               # 20 s
                    ts = times(n, fps, ms)
                    k = a8video.keep(ts, std)
                    with self.subTest(std=std, fps=float(fps), ms=ms):
                        # the cap's pictures a second, no more and no fewer (the count in 20 s, to a picture;
                        # Matroska's ms times too: the plain floor(t x cap) rule lost 7 for 1 at 30.000's slip)
                        self.assertLessEqual(len(k), math.ceil(n / fps * cap))
                        self.assertGreaterEqual(len(k), math.floor(n / fps * cap))
                        # evenly: picture j at its slot's start j / cap, at most a frame late (1 ms early counts)
                        for j, i in enumerate(k):
                            self.assertTrue(j / cap - SL <= ts[i] < j / cap + 1 / fps + 2 * SL, (j, i))

    def test_the_usual_cases(self):
        def keep(n, fps, std):
            return a8video.keep(times(n, fps), std)
        self.assertEqual(keep(12, Fraction(60), 1)[:5], [0, 3, 5, 8, 10])              # 60 -> 25 on PAL
        self.assertEqual(keep(12, Fraction(50), 1), [0, 2, 4, 6, 8, 10])                # 50 -> 25: every other
        self.assertEqual(keep(12, Fraction(60000, 1001), 0), [0, 2, 4, 6, 8, 10])       # 59.94 -> 29.97: every other
        self.assertEqual(len(keep(60060, Fraction(60), 0)), 30000)                      # 60 -> 29.97: 500 of 1,001
        self.assertEqual(keep(12, Fraction(30), 1), [0, 2, 3, 4, 5, 6, 8, 9, 10, 11])   # 30 -> 25: five of six
        k = keep(3003, Fraction(30), 0)                                                 # 30.000 -> 29.97: one in 1,001 goes
        self.assertEqual(len(k), 3000)
        self.assertEqual(sorted(set(range(3003)) - set(k)), [31, 1032, 2033])           # (when the drift passes 1 ms)
        self.assertEqual(len(keep(3003, NTSC_FPS, 0)), 3003)                            # 29.97 itself: all
        self.assertEqual(len(keep(250, Fraction(25), 1)), 250)                          # 25 on PAL: all
        self.assertEqual(len(keep(240, Fraction(24), 0)), 240)                          # film: all, on both
        self.assertEqual(len(keep(240, Fraction(24), 1)), 240)

    def test_exact_times(self):
        # a frame 1 ms before a slot's start (1.000 s; slot 30 of NTSC starts at 1.001 s) after a picture
        # in each slot before: it takes slot 30 (in floats (1.0 + 0.001) x 30000/1001 is 29.99999...: it went)
        self.assertEqual(a8video.keep([k / a8video.CAP[0] for k in range(30)] + [Fraction(1)]), list(range(31)))

    def test_variable_rate(self):
        # frames 5 to 100 ms apart, at random (to the us): a frame goes only if a picture came under
        # 1 / cap before it, and never more than 30 pictures in 29 slots' time (2 ms for the slack)
        rng = np.random.default_rng(7)
        ts = [Fraction(int(us), 10 ** 6) for us in np.cumsum(np.r_[0, rng.integers(5000, 100000, 999)])]
        for std in (0, 1):
            cap = a8video.CAP[std]
            k = a8video.keep(ts, std)
            with self.subTest(std=std):
                self.assertTrue(len(k) < len(ts))
                for i in set(range(len(ts))) - set(k):
                    self.assertLess(ts[i] - ts[max(j for j in k if j < i)], 1 / cap, i)
                self.assertTrue(all(ts[b] - ts[a] > 29 / cap - 2 * SL for a, b in zip(k, k[30:])))

    def test_size_warning(self):
        self.assertIsNone(a8video.size_warning(600_000))
        w = a8video.size_warning(9_000_000)
        self.assertIn("MB", w)
        self.assertIn("--end", w)


def records(path):
    """(pic_len, samples) of each record, by hand (the converter's files: the sound packed, 3 bytes for 4 samples)."""
    with open(path, "rb") as f:
        data = f.read()
    at, out = 64, []
    while at < len(data):
        n, ns = struct.unpack_from("<HI", data, at)
        out.append((n, ns))
        at += 6 + n + (ns + 3) // 4 * 3
    assert at == len(data) and data[7] == 1
    return out


def run_main(*args):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        r = a8video.main(list(args))
    return r, out.getvalue()


class TestRun(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.avi = cls.clip("clip.avi", FPS, FRAMES)
        cls.wav = wav(os.path.join(cls.tmp.name, "sound.wav"), FRAMES / FPS, 440)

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
        return run_main(avi or self.avi, *args)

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
        self.assertEqual(hdr, {"version": 2, "standard": std, "mode": 1, "packed": True, "frames": FRAMES, "rate": round(rate * 1000)})
        self.assertTrue(all(p is not None for _, p in frames))
        self.assertEqual([len(s) for s, _ in frames],
                         [round((i + 1) / FPS * rate) - round(i / FPS * rate) for i in range(FRAMES)])
        self.assertTrue(all(n > 0 and ns > 0 for n, ns in records(o)))
        snd = np.frombuffer(b"".join(s for s, _ in frames), np.uint8)
        self.assertEqual((len(snd), snd[0], snd[-1]), (total, 30, 30))  # levels: the middle at both ends
        self.assertGreater(int(snd[len(snd) // 2 - 500:len(snd) // 2 + 500].max())
                           - int(snd[len(snd) // 2 - 500:len(snd) // 2 + 500].min()), 24)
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

    def sound(self, *args, avi=None):
        """the file's records and its sound, a level 0-60 a sample (NTSC), for this clip and these options"""
        o = self.out("SND.A8V")
        r, _ = self.run_main("-o", o, "--grey", *args, avi=avi)
        self.assertEqual(r, 0)
        recs = a8v.read_a8v(o)[1]
        return recs, np.frombuffer(b"".join(s for s, _ in recs), np.uint8)

    def test_sound_ends_at_the_middle(self):
        # a sound longer than the pictures (the usual case: 59 frames of 29.97 are 1.969 s of a 2 s clip;
        # here also a loader that gives all the sound after --start), as long, shorter, and a part of the
        # clip: the file starts and ends at the middle (level 30), the sound faded in over its first 5 ms
        # and out over its last (inside the fades' lines), so the end meets the start when the cart goes
        # round; a shorter sound fades at its own end and rests at the middle. No level 0 at either end
        # (until 2026-12-18 both ends were 0, voices off: a pop at every round)
        n = round(0.005 * line_rate(0))
        env = 30 * np.linspace(0, 1, n) + 1
        whole = audio.load_sound
        for more in (False, True):
            for secs, args, total in ((0.5, (), 0.32), (0.32, (), 0.32), (0.2, (), 0.32),
                                      (0.5, ("--start", "0.08", "--end", "0.24"), 0.16)):
                with self.subTest(more=more, secs=secs, args=args), \
                        unittest.mock.patch.object(audio, "load_sound", (lambda p, f, a, b: whole(p, f, a)) if more else whole):
                    _, s = self.sound("--audio", wav(self.out(f"S{secs}.wav"), secs, 440), *args)
                    s = s.astype(int)
                    self.assertEqual((len(s), s[0], s[-1]), (round(total * line_rate(0)), 30, 30))
                    e = round(min(secs, total) * line_rate(0))      # the sound's end: the middle from there on
                    self.assertAlmostEqual(len(np.trim_zeros(s - 30, "b")), e, delta=8)   # (the resampling cuts a sample; the fade's last few are 30)
                    self.assertTrue((np.abs(s[:n] - 30) <= env).all())
                    self.assertTrue((np.abs(s[e - n - 1:e - 1] - 30) <= env[::-1] + 1).all())
                    self.assertTrue((s[e:] == 30).all())
                    self.assertGreater(int(np.ptp(s[e - 3 * n:e - 2 * n])), 24)      # the sound before it, loud
                    self.assertGreater(int(np.ptp(s[n:3 * n])), 24)
                    self.assertGreater(int(np.r_[s[e - n // 2:], s[:n // 2]].min()), 14)  # the junction: nowhere near 0

    def test_start_between_frames(self):
        # --start 0.30 falls between the frames at 0.28 and 0.32: the file starts at 0.32, the picture and
        # the sound; a tone that starts at 0.40 s comes in 0.08 s into the file (from --start: 0.10)
        recs, s = self.sound("--audio", wav(self.out("ONSET.wav"), 0.8, 1000, at=0.4), "--start", "0.30",
                             avi=self.clip("LONG.avi", FPS, 20))
        self.assertEqual((len(recs), len(s)), (12, round(0.48 * line_rate(0))))
        n = round(0.005 * line_rate(0))
        on = n + int(np.argmax(np.abs(s[n:].astype(int) - 30) > 7))
        self.assertLess(abs(on - 0.08 * line_rate(0)), 16, on)          # to a ms

    def convert(self, name, fps, frames, std=0, every=1):
        """(the file's frames, its pictures' bytes) of a made-up clip, --grey (fast)"""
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
        # (30.000 on NTSC: the first of one in 1,001 goes at frame 31)
        self.assertEqual([len(f) for f in (f15, f30, f60, f30n, f30p, f24p, f50p)], [12, 24, 24, 24, 20, 19, 20])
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

    def test_grey(self):
        # --grey: a mode 2 file (hi-res grey), every picture 192 lines of luminances with no tint; the
        # previews show it (a white bar of the clip is white there, not a row in two)
        o = self.out("GREY.A8V")
        r, text = self.run_main("--audio", self.wav, "-o", o, "--grey", "--preview")
        self.assertEqual(r, 0)
        hdr, frames = a8v.read_a8v(o)
        self.assertEqual((hdr["mode"], hdr["packed"], hdr["frames"]), (2, True, FRAMES))
        self.assertIn("-> 75x192", text)
        for _, p in frames:
            self.assertFalse(any(p[7680:]))                     # COLBK 0 on every line
            px = np.frombuffer(p[:7680], np.uint8).reshape(192, 40)
            self.assertTrue((px[0::2] == px[1::2]).mean() > 0.9)    # (vertical bars: a line is as the one above)
            self.assertIn(int((px & 15).max()), (13, 14))        # the lightest bar (220 of 255): luminance 13 (14 on an edge the JPEG rings on)
        png = cv2.imdecode(np.fromfile(o[:-4] + "-preview.png", np.uint8), cv2.IMREAD_COLOR)
        self.assertEqual(png.shape, (3 * 384, 2 * 560 + 16, 3))
        shown = png[:384, 576:].astype(int)                     # the Atari's side of the first picture
        self.assertLess(int(np.abs(shown[..., 0] - shown[..., 2]).max()), 40)    # grey (NTSC's greys are a little blue; JPEG none: PNG)
        self.assertGreater(int(shown.max()), 200)
        self.assertTrue((shown[0::2] == shown[1::2]).mean() > 0.9)      # every scan line a picture line
        cap = cv2.VideoCapture(o[:-4] + "-preview.avi")
        self.assertEqual((int(cap.get(cv2.CAP_PROP_FRAME_WIDTH)), int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))), (560, 384))
        cap.release()
        # a clip of 192 lines, white and black in turn (the last white too, so the picture is all 192):
        # each is a picture line of its own, in the file and in the preview (APAC's rows of two would mix them)
        lines = self.out("LINES.avi")
        vw = cv2.VideoWriter(lines, cv2.VideoWriter_fourcc(*"MJPG"), FPS, (160, 192))
        f = np.zeros((192, 160, 3), np.uint8)
        f[0::2] = f[191] = 255
        for _ in range(FRAMES):
            vw.write(f)
        vw.release()
        o = self.out("LINES.A8V")
        r, _ = self.run_main("-o", o, "--ffmpeg", "", "--grey", "--preview", avi=lines)
        self.assertEqual(r, 0)
        px = np.frombuffer(a8v.read_a8v(o)[1][0][1][:7680], np.uint8).reshape(192, 40)[:, 10] >> 4      # a pixel of each line
        self.assertGreater(int(px[0:190:2].min()) - int(px[1:190:2].max()), 6, px)
        png = cv2.imdecode(np.fromfile(o[:-4] + "-preview.png", np.uint8), cv2.IMREAD_COLOR)[:384, 576:, 1].astype(int)
        self.assertGreater(int(png[0:380:4, 150].min()) - int(png[2:380:4, 150].max()), 100)    # (a scan line is 2 pixels high)

    def test_standards_differ(self):
        # the same clip for each standard: the same frames, each standard's own sound rate and hues
        n, _ = a8v.read_a8v(self.check_run(0))
        p, _ = a8v.read_a8v(self.check_run(1, "--standard", "pal"))
        self.assertEqual((n["frames"], p["frames"]), (FRAMES, FRAMES))
        self.assertEqual((n["rate"], p["rate"]), (15699759, 15556557))


class TestOwnTimes(unittest.TestCase):
    """Clips ffmpeg makes: variable-rate mkv and mp4 (a source's frames with
    some dropped, 40 to 80 or 20 to 40 ms apart; OpenCV reports 25 and 15 a
    second for the first), a 29.97 mkv (Matroska: its times to the ms), and
    MPEG-PS, AVI and raw clips with frames OpenCV gives no time."""
    @classmethod
    def setUpClass(cls):
        cls.ff = audio.find_ffmpeg()
        if not cls.ff:
            print("\nSKIPPED: TestOwnTimes: ffmpeg not found (PATH, $A8V_FFMPEG, winget's): no variable-rate "
                  "clip made, frame times untested on real files", file=sys.stderr)
            raise unittest.SkipTest("ffmpeg not found: no variable-rate clip")
        cls.tmp = tempfile.TemporaryDirectory()

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def check(self, name, rate, secs, sel=None):
        """testsrc at rate for secs, its frames n where sel(n) (all: None): (where each record of the
        file starts and where it ends, in samples; where they should) a record for each frame keep()
        takes of the clip's times, starting at the frame's own time, and the end the clip's: its last
        frame plus the step before it (secs, as the variable-rate ones are made)"""
        clip = os.path.join(self.tmp.name, name)
        vf = ["-vf", f"select='{sel[0]}'", "-fps_mode", "vfr"] if sel else []
        subprocess.run([self.ff, "-v", "error", "-y", "-f", "lavfi", "-i", f"testsrc=size=160x120:rate={rate}:duration={secs}",
                        *vf, "-c:v", "mjpeg" if name.endswith(".mkv") else "mpeg4", "-q:v", "3", clip], check=True)
        r, _ = run_main(clip, "-o", clip + ".A8V", "--grey", "--ffmpeg", "")
        self.assertEqual(r, 0)
        src = [n / Fraction(rate) for n in range(math.ceil(secs * Fraction(rate))) if not sel or sel[1](n)]
        # the reader: each frame's own time, exact (to the ms, half up, as ffmpeg writes these)
        self.assertEqual([t for t, _ in a8video.frames_of(clip)], [Fraction(math.floor(t * 1000 + Fraction(1, 2)), 1000) for t in src])
        want = [src[i] for i in a8video.keep(src)]          # (exact; keep() itself is tested above)
        at = np.cumsum([0] + [len(s) for s, _ in a8v.read_a8v(clip + ".A8V")[1]])
        return at, [round(t * line_rate(0)) for t in want + [2 * src[-1] - src[-2]]]

    def test_variable_rate_mkv_mp4(self):
        # 25 a second, every other frame and every fifth: 30 frames in 2 s (the old way: 1.2 s in the mkv, drifting in the mp4)
        for name in ("VFR.mkv", "VFR.mp4"):
            with self.subTest(name):
                at, want = self.check(name, 25, 2, ("not(mod(n,2))+not(mod(n,5))", lambda n: n % 2 == 0 or n % 5 == 0))
                self.assertEqual((len(at), at.tolist()), (31, want))

    def test_variable_rate_over_the_cap(self):
        # 50 a second, every other frame and every third: 33 a second, 20 and 40 ms apart, thinned by their times
        at, want = self.check("VFR50.mkv", 50, 2, ("not(mod(n,2))+not(mod(n,3))", lambda n: n % 2 == 0 or n % 3 == 0))
        self.assertEqual(at.tolist(), want)
        self.assertEqual(len(at), 57)                   # 56 pictures of the 67 frames (28 a second)

    def test_2997_mkv(self):
        # 33, 67, 100, 133 ms...: every frame stays (to the floor of 29.97 a second, 33 ms would be too early),
        # each at its time to the ms (half a ms off; the end, from two of them, 1.5)
        at, want = self.check("F2997.mkv", "30000/1001", 1)
        self.assertEqual(len(at), 31)
        self.assertTrue(np.abs(at - want)[:-1].max() <= 0.0005 * line_rate(0) + 1, at - want)
        self.assertLessEqual(abs(at[-1] - want[-1]), 0.0015 * line_rate(0) + 1)

    def test_frames_without_a_time(self):
        # OpenCV says 0 for a frame with no time of its own: the last out of a decoder with B-frames in
        # MPEG-PS and AVI (Xvid's), a raw stream's last (each crashed the run: the clip's end before its
        # start); it comes a nominal frame after the one before: 50 frames 40 ms apart, 2 s of file
        for name, codec in (("BF.mpg", "mpeg2video"), ("BF.avi", "mpeg4"), ("RAW.m2v", "mpeg2video")):
            with self.subTest(name):
                clip = os.path.join(self.tmp.name, name)
                subprocess.run([self.ff, "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc=size=160x120:rate=25:duration=2",
                                "-c:v", codec, "-bf", "2", clip], check=True)
                ts = [t for t, _ in a8video.frames_of(clip)]
                self.assertEqual([b - a for a, b in zip(ts, ts[1:])], [Fraction(1, 25)] * 49)
                r, _ = run_main(clip, "-o", clip + ".A8V", "--grey", "--ffmpeg", "")
                self.assertEqual(r, 0)
                self.assertEqual([len(s) for s, _ in a8v.read_a8v(clip + ".A8V")[1]],
                                 [round((n + 1) / 25 * line_rate(0)) - round(n / 25 * line_rate(0)) for n in range(50)])


if __name__ == "__main__":
    unittest.main()
