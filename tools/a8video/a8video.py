#!/usr/bin/env python3
"""Make an .A8V video for the A8PicoCart Fu 9000 from any clip.

  python tools/a8video/a8video.py CLIP [-o OUT.A8V] [--preview]
         [--audio SOUND.wav] [--start S] [--end S] [--palette ALTIRRA.pal]
         [--ffmpeg PATH] [--smooth N] [--grey]

The picture is APAC with a palette per line (75 x 96 colour pixels), the
sound 8 bits a scan line of the file's standard; see a8v.py for the file and
the design in docs/superpowers/specs/2026-11-29-video-player-design.md.
The file is the clip's own frames, each once, with the sound that goes with
it: no frame is ever added or repeated. A clip faster than the standard's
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

import cv2
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a8v                                        # noqa: E402
import apac                                       # noqa: E402
import audio                                      # noqa: E402
import palette                                    # noqa: E402
from consts import PIC_W, ROWS, field_rate, line_rate, lines  # noqa: E402

WARN_BYTES = 8 * 1024 * 1024


# the most pictures a second a file has: its standard's frame rate
CAP = {0: Fraction(30000, 1001), 1: Fraction(25)}


def keep(n, fps, std=0):
    """Which of a clip's n frames (fps a second, a Fraction) the file gets.
    At or under the standard's frame rate: all of them. Over it: thinned
    evenly by the clip's own time, frame 0 and then each frame i where
    floor(i x cap / fps) goes up (60 fps on NTSC: every other; 30.000 on
    NTSC: one in 1,001 goes; 30 on PAL: five of six stay). Never one twice."""
    r = CAP[std] / fps
    if r >= 1:
        return list(range(n))
    return [i for i in range(n) if i == 0 or math.floor(i * r) > math.floor((i - 1) * r)]


def starts(kept, n, fps, rate):
    """The sound sample each kept frame starts at (frame i is at i / fps
    seconds, to the nearest sample), and the clip's end: len(kept) + 1."""
    return [round(i / fps * rate) for i in kept + [n]]


def size_warning(nbytes):
    if nbytes > WARN_BYTES:
        return (f"{nbytes / 1048576:.1f} MB: the cart's flash (about 15 MB) is "
                f"shared with your games; --end trims the clip")
    return None


def open_clip(path):
    """(the capture, its frames a second as a Fraction: 29.97 is 30000/1001)"""
    cap = cv2.VideoCapture(path)
    if not cap.isOpened():
        raise SystemExit(f"{path}: can't open it")
    return cap, Fraction(cap.get(cv2.CAP_PROP_FPS) or 25.0).limit_denominator(1001)


def frames_of(path, start, end):
    """(index, BGR frame) of the frames that start from start up to (not at)
    end seconds."""
    cap, _ = open_clip(path)
    if start:
        cap.set(cv2.CAP_PROP_POS_MSEC, start * 1000)
    i = 0
    while True:
        ok, f = cap.read()
        if not ok:
            break
        if end is not None and cap.get(cv2.CAP_PROP_POS_MSEC) / 1000 >= end - 1e-6:
            break
        yield i, f
        i += 1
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
    ap.add_argument("--palette", help="Altirra's exported palette (768 bytes), of the same standard")
    ap.add_argument("--smooth", type=float, default=1.0, metavar="N",
                    help="limit how far a row's tint and brightness may stray from its neighbours' (default 1; 0 = off, 3 = flatter)")
    ap.add_argument("--grey", "--gray", action="store_true", help="black and white: every hue line neutral")
    ap.add_argument("--preview", action="store_true")
    ap.add_argument("--ffmpeg")
    a = ap.parse_args(argv)
    t0 = time.time()
    out = a.output or os.path.splitext(os.path.basename(a.clip))[0].upper() + ".A8V"
    stem = os.path.splitext(out)[0]
    std = int(a.standard == "pal")
    LINES, FIELD_RATE, RATE = lines(std), field_rate(std), line_rate(std)
    pal = palette.load_pal(a.palette) if a.palette else palette.model(std)

    # the picture: where it is (bars cropped, from every 10th frame), then
    # each frame a field shows, fitted and converted in order
    _, fps = open_clip(a.clip)
    sample, n = [], 0
    for i, f in frames_of(a.clip, a.start, a.end):
        if i % 10 == 0:
            sample.append(to_rgb(f))
        n = i + 1
    if not n:
        raise SystemExit(f"{a.clip}: no frames")
    box = apac.find_box(sample)
    sample = None
    kept = keep(n, fps, std)
    wanted = set(kept)
    conv = apac.Apac(pal, smooth=a.smooth, grey=a.grey)
    pics, payloads, fitted = {}, {}, {}
    for i, f in frames_of(a.clip, a.start, a.end):
        if i in wanted:
            img = apac.fit(to_rgb(f), box)
            pics[i] = conv.convert(img)
            payloads[i] = apac.payload(pics[i])
            fitted[i] = img
    print(f"picture: {box[2] - box[0]}x{box[3] - box[1]} at ({box[0]},{box[1]}) "
          f"-> {PIC_W}x{ROWS}, {len(pics)} pictures of {n} frames at {float(fps):.2f} a second ({time.time() - t0:.0f} s)")

    # the sound: once, to the file's rate; each picture gets what plays until the next
    at = starts(kept, n, fps, RATE)
    total = at[-1]
    snd = None
    try:
        src = a.audio or a.clip
        got = audio.load_sound(src, audio.find_ffmpeg(a.ffmpeg), a.start, a.end)
        if got is None:
            print("sound: the clip has none: silent")
        else:
            x, sr = got
            snd = audio.to_8bit(audio.to_line_rate(audio.clean(x, sr), sr, RATE), RATE)
    except RuntimeError as e:
        print(f"sound: {e}: silent")
    if snd is None:
        snd = np.zeros(total, np.uint8)
    snd = np.concatenate([snd[:total], np.zeros(max(0, total - len(snd)), np.uint8)])

    info = a8v.write_a8v(out, [(snd[at[j]:at[j + 1]].tobytes(), payloads[i]) for j, i in enumerate(kept)], std)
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
        shown = {p: screen_image(apac.render(pics[p], pal)) for p in pics}
        vw = cv2.VideoWriter(stem + "-preview.avi", cv2.VideoWriter_fourcc(*"MJPG"), FIELD_RATE, (560, 384))
        for f in range(math.ceil(total / LINES)):
            last = min((f + 1) * LINES, total) - 1
            vw.write(shown[kept[int(np.searchsorted(at, last, "right")) - 1]])
        vw.release()
        audio.preview_wav(snd, stem + "-preview.wav", RATE)
        keys = sorted(pics)
        rows = []
        for p in (keys[len(keys) // 4], keys[len(keys) // 2], keys[3 * len(keys) // 4]):
            src = np.repeat(fitted[p], 2, axis=0)                     # 192 x 75
            src = np.pad(src, ((0, 0), (2, 3), (0, 0)))               # 192 x 80
            rows.append(np.hstack([screen_image(src), np.zeros((384, 16, 3), np.uint8), shown[p]]))
        write_image(stem + "-preview.png", np.vstack(rows))
        print(f"previews: {stem}-preview.avi, .wav, .png")
    return 0


if __name__ == "__main__":
    sys.exit(main())
