#!/usr/bin/env python3
"""Make an .A8V video for the A8PicoCart Fu 9000 from any clip.

  python tools/a8video/a8video.py CLIP [-o OUT.A8V] [--preview]
         [--standard ntsc|pal] [--audio SOUND.wav] [--start S] [--end S]
         [--palette FILE.act] [--ffmpeg PATH] [--smooth N] [--grey]

The picture is APAC with a palette per line (75 x 96 colour pixels), or
with --grey 16 greys at 75 x 192; the sound a level 0-60 a scan line of the
file's standard, four in three bytes; see a8v.py for the file and the design
in docs/superpowers/specs/2026-11-29-video-player-design.md.
The file is the clip's own frames, each once, with the sound that goes with
it: no frame is ever added or repeated. Each frame is placed by its own time
in the clip (a variable-rate clip's too); a clip faster than the standard's
frame rate (NTSC 30000/1001, PAL 25) is thinned to it, evenly (keep()); the
cart shows each picture for as long as its sound lasts, on any machine. The picture is
read with OpenCV; the sound needs ffmpeg (found on PATH, in $A8V_FFMPEG or
winget's install), or a WAV file given with --audio. Without either the
video is silent.

--preview also writes OUT-preview.avi (what the Atari of the file's standard
shows, a picture a field: 59.92 or 49.86 a second),
OUT-preview.wav (what it plays) and OUT-preview.png (three pictures, the
source beside the Atari's).
"""
import argparse
import math
import os
import sys
import time
from fractions import Fraction

if sys.argv[1:] == ["--check"]:	# the convert scripts' probe, as a file: exit 3 without numpy or OpenCV, else
    try:                        # ffmpeg's path ('' if none). Never `python -c`: COMODO's VirusScope takes PowerShell
        import cv2, numpy       # noqa: F401  starting Python with code on its command line for a trojan,
    except ImportError:         # and flags what that Python runs next too
        sys.exit(3)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import audio
    print(audio.find_ffmpeg() or "")
    sys.exit(0)

import cv2
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a8v                                        # noqa: E402
import apac                                       # noqa: E402
import audio                                      # noqa: E402
import palette                                    # noqa: E402
from consts import MIDDLE, MODE_APAC, MODE_GREY, PIC_W, ROWS, SCREEN_LINES, field_rate, line_rate, lines  # noqa: E402

WARN_BYTES = 8 * 1024 * 1024


# the most pictures a second a file has: its standard's frame rate
CAP = {0: Fraction(30000, 1001), 1: Fraction(25)}
# a frame's time is good to 1 ms (--start, --end, keep()): Matroska and
# WebM keep times to the ms (a 29.97 clip's frame 1 at 33 ms, not 33.37)
SLACK = Fraction(1, 1000)


def keep(ts, std=0):
    """Which frames the file gets, from their times ts (s from the first,
    rising, exact Fractions; each frame's own, so a variable-rate clip's
    too). The clip's time is in slots of 1 / cap, a picture at most in
    each; a frame gets the first slot not yet taken that its time, +-1 ms,
    touches, or goes. At or under the standard's frame rate that is every
    frame; over it the clip is thinned evenly by its own time: 59.94 on
    NTSC keeps every other frame, 60 500 of 1,001, 30.000 1,000 of 1,001;
    50 on PAL every other, 30 five of six. Never one twice. (The plain
    rule, keep a frame when floor(t x cap) goes up, loses a 29.97 mkv's
    frame 1, and on a 30.000 mkv the ms jitter by the slip dropped 7 frames
    for its 1: 3,571 of 3,600 in 2 minutes, not 3,596)"""
    out, last = [], -1
    for i, t in enumerate(ts):
        s = max(last + 1, math.floor((t - SLACK) * CAP[std]))
        if s <= math.floor((t + SLACK) * CAP[std]):
            out.append(i)
            last = s
    return out


def size_warning(nbytes):
    if nbytes > WARN_BYTES:
        return (f"{nbytes / 1048576:.1f} MB: the cart's flash (about 15 MB) is "
                f"shared with your games; --end trims the clip")
    return None


def frames_of(path):
    """(time in s, BGR frame) of each of the clip's frames, in order. The
    time is the frame's own: OpenCV's CAP_PROP_POS_MSEC after the read, its
    pts from the stream's start (exact on mkv, mp4 and webm, variable-rate
    ones too, measured), to the us as a Fraction: no float coin flip where
    a time + 1 ms is a slot's start (1.001 s = 30 / (30000/1001)). A time
    not after the one before is none (OpenCV says 0: the last frames out of
    a decoder with B-frames in AVI and MPEG-PS, a raw stream's last or every
    frame; measured, they crashed the run): the frame comes the stream's
    nominal frame (CAP_PROP_FPS) after the one before. Always
    from the first frame: OpenCV's time seek counts frames at the stream's
    nominal rate, and on a variable-rate mkv/webm landed 0.4-1.4 s late (3 s
    on webm: at 0)."""
    cap = cv2.VideoCapture(path)
    if not cap.isOpened():
        raise SystemExit(f"{path}: can't open it")
    step, t = 1 / Fraction(cap.get(cv2.CAP_PROP_FPS) or 25.0).limit_denominator(1001), None
    while True:
        ok, f = cap.read()
        if not ok:
            break
        u = Fraction(round(cap.get(cv2.CAP_PROP_POS_MSEC) * 1000), 1000000)
        t = u if t is None or u > t else t + step
        yield t, f
    cap.release()


def write_image(path, img):
    ok, buf = cv2.imencode(os.path.splitext(path)[1], img)
    if ok:
        buf.tofile(path)


def to_rgb(f):
    return cv2.cvtColor(f, cv2.COLOR_BGR2RGB).astype(np.float32) / 255


def screen_image(img192x80):
    """A rendered picture at 560 x 384 (a pixel 7 x 2), uint8 BGR."""
    big = cv2.resize(img192x80, (560, 384), interpolation=cv2.INTER_NEAREST)
    return cv2.cvtColor((np.clip(big, 0, 1) * 255).astype(np.uint8), cv2.COLOR_RGB2BGR)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("clip")
    ap.add_argument("-o", "--output")
    ap.add_argument("--audio", help="a WAV file for the sound, instead of the clip's")
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float)
    ap.add_argument("--standard", choices=("ntsc", "pal"), default="ntsc",
                    help="the TV standard the file is for (default ntsc): its colours, its sound rate (a sample a scan line) "
                         "and its most pictures a second (29.97 or 25). The cart plays either on either machine at the right "
                         "speed; the colours are true on this one")
    ap.add_argument("--palette", help="a palette of the same standard instead of the built-in measured one (768 bytes, entry hue * 16 + luminance: an .act, Altirra's export)")
    ap.add_argument("--smooth", type=float, default=1.0, metavar="N",
                    help="limit how far a row's tint and brightness may stray from its neighbours' (default 1; 0 = off, 3 = flatter)")
    ap.add_argument("--grey", "--gray", action="store_true", help="black and white at twice the rows: 16 greys, 75 x 192 (file mode 2)")
    ap.add_argument("--preview", action="store_true")
    ap.add_argument("--ffmpeg")
    a = ap.parse_args(argv)
    t0 = time.time()
    out = a.output or os.path.splitext(os.path.basename(a.clip))[0].upper() + ".A8V"
    stem = os.path.splitext(out)[0]
    std = int(a.standard == "pal")
    LINES, FIELD_RATE, RATE = lines(std), field_rate(std), line_rate(std)
    pal = palette.load_pal(a.palette) if a.palette else palette.builtin(std)

    # the timeline: the frames from --start up to (not at) --end by their
    # own times, and the clip's end: where the frame after the last starts
    # (the first at or after --end), or at the file's end the last frame's
    # time plus the step before it (the container's last duration isn't
    # read; on a steady clip the step is it). Where the picture is: bars
    # cropped, from every 10th frame
    ts, sample, t1, t2, fin = [], [], None, None, None
    for t, f in frames_of(a.clip):
        if a.end is not None and t >= a.end - SLACK:
            fin = t
            break
        t1, t2 = t2, t                          # the last two frames read (before --start too)
        if t >= a.start - SLACK:
            if len(ts) % 10 == 0:
                sample.append(to_rgb(f))
            ts.append(t)
    if not ts:
        raise SystemExit(f"{a.clip}: no frames")
    if fin is None:
        if t1 is None:
            raise SystemExit(f"{a.clip}: one frame, and nothing says how long it shows")
        fin = 2 * t2 - t1
    box = apac.find_box(sample)
    sample = None
    # the kept frames fitted and converted, in order; each starts at its own
    # time from the first frame, to the nearest sample of the file's rate
    kept = keep([t - ts[0] for t in ts], std)
    at = [round((t - ts[0]) * RATE) for t in [ts[i] for i in kept] + [fin]]
    total = at[-1]
    want = {ts[i]: i for i in kept}
    high = SCREEN_LINES if a.grey else ROWS     # hi-res grey: a pixel a scan line
    conv = None if a.grey else apac.Apac(pal, smooth=a.smooth)
    pics, payloads, fitted = {}, {}, {}
    for t, f in frames_of(a.clip):
        i = want.pop(t, None)                   # (the same decode: the same times)
        if i is not None:
            img = apac.fit(to_rgb(f), box, high)
            pics[i] = apac.grey(img, pal) if a.grey else conv.convert(img)
            payloads[i] = apac.grey_payload(pics[i]) if a.grey else apac.payload(pics[i])
            fitted[i] = img
        if not want:
            break
    print(f"picture: {box[2] - box[0]}x{box[3] - box[1]} at ({box[0]},{box[1]}) -> {PIC_W}x{high}, "
          f"{len(pics)} pictures of {len(ts)} frames ({len(ts) / float(fin - ts[0]):.2f} a second) ({time.time() - t0:.0f} s)")

    # the sound, from the first frame's own time (not --start's: that may
    # fall between frames) to the clip's end; resampled once, to the file's
    # rate, and cut to the pictures' time before the fade, so the file ends
    # faded to the middle, where it starts: the cart plays it round and round
    # (a sound shorter than the pictures fades at its own end and rests at
    # the middle; no sound: 0 all through, voices off); each picture gets
    # what plays until the next, as the levels the cart plays (a8v.py)
    snd = None
    try:
        got = audio.load_sound(a.audio or a.clip, audio.find_ffmpeg(a.ffmpeg), float(ts[0]), float(fin))
        if got is None:
            print("sound: the clip has none: silent")
        else:
            x, sr = got
            snd = audio.to_8bit(audio.to_line_rate(audio.clean(x, sr), sr, RATE)[:total], RATE)
    except RuntimeError as e:
        print(f"sound: {e}: silent")
    if snd is None:
        snd = np.zeros(total, np.uint8)
    snd = np.concatenate([snd, np.full(total - len(snd), MIDDLE, np.uint8)])
    lev = audio.levels(snd).astype(np.uint8)

    info = a8v.write_a8v(out, [(lev[at[j]:at[j + 1]].tobytes(), payloads[i]) for j, i in enumerate(kept)], std,
                         mode=MODE_GREY if a.grey else MODE_APAC, packed=True)
    secs = total / RATE
    print(f"{out}: {info['frames']} pictures ({info['frames'] / secs:.2f} a second), "
          f"{info['bytes'] // 1024} KB ({info['bytes'] / 1024 / secs:.0f} KB/s), "
          f"{secs:.2f} s ({time.time() - t0:.0f} s)")
    warn = size_warning(info["bytes"])
    if warn:
        print("warning: " + warn)

    if a.preview:
        # a machine of the file's standard: a sample a line, and each field the
        # picture its last line's sample belongs to (the cart's rule)
        shown = {p: screen_image(apac.render_grey(pics[p], pal) if a.grey else apac.render(pics[p], pal)) for p in pics}
        vw = cv2.VideoWriter(stem + "-preview.avi", cv2.VideoWriter_fourcc(*"MJPG"), FIELD_RATE, (560, 384))
        for f in range(math.ceil(total / LINES)):
            last = min((f + 1) * LINES, total) - 1
            vw.write(shown[kept[int(np.searchsorted(at, last, "right")) - 1]])
        vw.release()
        audio.preview_wav(snd, stem + "-preview.wav", RATE)
        keys = sorted(pics)
        rows = []
        for p in (keys[len(keys) // 4], keys[len(keys) // 2], keys[3 * len(keys) // 4]):
            src = np.repeat(fitted[p], SCREEN_LINES // high, axis=0)  # 192 x 75
            src = np.pad(src, ((0, 0), (2, 3), (0, 0)))               # 192 x 80
            rows.append(np.hstack([screen_image(src), np.zeros((384, 16, 3), np.uint8), shown[p]]))
        write_image(stem + "-preview.png", np.vstack(rows))
        print(f"previews: {stem}-preview.avi, .wav, .png")
    return 0


if __name__ == "__main__":
    sys.exit(main())
