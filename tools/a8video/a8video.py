#!/usr/bin/env python3
"""Make an .A8V video for the A8PicoCart Fu 9000 from any clip.

  python tools/a8video/a8video.py CLIP [-o OUT.A8V] [--preview]
         [--audio SOUND.wav] [--start S] [--end S] [--palette ALTIRRA.pal]
         [--ffmpeg PATH] [--smooth N] [--grey]

The picture is APAC with a palette per line (75 x 96 colour pixels), the
sound 8 bits a scan line; see a8v.py for the file and the design in
docs/superpowers/specs/2026-11-29-video-player-design.md. The picture is
read with OpenCV; the sound needs ffmpeg (found on PATH, in $A8V_FFMPEG or
winget's install), or a WAV file given with --audio. Without either the
video is silent.

--preview also writes OUT-preview.avi (what the Atari shows, 59.92 fps),
OUT-preview.wav (what it plays) and OUT-preview.png (three pictures, the
source beside the Atari's).
"""
import argparse
import math
import os
import sys
import time

import cv2
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a8v                                        # noqa: E402
import apac                                       # noqa: E402
import audio                                      # noqa: E402
import palette                                    # noqa: E402
from consts import PIC_W, ROWS, field_rate, line_rate, lines  # noqa: E402

WARN_BYTES = 8 * 1024 * 1024


def schedule(n_pictures, fps, duration, std=0):
    """The picture each field shows."""
    fr = field_rate(std)
    fields = max(1, math.ceil(duration * fr - 1e-9))
    return [min(int(f * fps / fr), n_pictures - 1) for f in range(fields)]


def size_warning(nbytes):
    if nbytes > WARN_BYTES:
        return (f"{nbytes / 1048576:.1f} MB: the cart's flash (about 15 MB) is "
                f"shared with your games; --end trims the clip")
    return None


def open_clip(path):
    cap = cv2.VideoCapture(path)
    if not cap.isOpened():
        raise SystemExit(f"{path}: can't open it")
    return cap, cap.get(cv2.CAP_PROP_FPS) or 25.0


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
                    help="the TV standard the file is for (default ntsc); a player shows either, but the colours are right only on this one")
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
    LINES, FIELD_RATE = lines(std), field_rate(std)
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
    sched = schedule(n, fps, n / fps, std)
    wanted = set(sched)
    conv = apac.Apac(pal, smooth=a.smooth, grey=a.grey)
    pics, payloads, fitted = {}, {}, {}
    for i, f in frames_of(a.clip, a.start, a.end):
        if i in wanted:
            img = apac.fit(to_rgb(f), box)
            pics[i] = conv.convert(img)
            payloads[i] = apac.payload(pics[i])
            fitted[i] = img
    sched = [min(p, max(pics)) for p in sched]      # (if a frame went missing)
    print(f"picture: {box[2] - box[0]}x{box[3] - box[1]} at ({box[0]},{box[1]}) "
          f"-> {PIC_W}x{ROWS}, {len(pics)} pictures ({time.time() - t0:.0f} s)")

    # the sound
    total = len(sched) * LINES
    snd = None
    try:
        src = a.audio or a.clip
        got = audio.load_sound(src, audio.find_ffmpeg(a.ffmpeg), a.start, a.end)
        if got is None:
            print("sound: the clip has none: silent")
        else:
            x, sr = got
            snd = audio.to_8bit(audio.to_line_rate(audio.clean(x, sr), sr, line_rate(std)), line_rate(std))
    except RuntimeError as e:
        print(f"sound: {e}: silent")
    if snd is None:
        snd = np.zeros(total, np.uint8)
    snd = np.concatenate([snd[:total], np.zeros(max(0, total - len(snd)), np.uint8)])

    fields = []
    for f, p in enumerate(sched):
        new = f == 0 or p != sched[f - 1]
        fields.append((snd[f * LINES:(f + 1) * LINES].tobytes(), payloads[p] if new else None))
    info = a8v.write_a8v(out, fields, std)
    secs = len(sched) / FIELD_RATE
    print(f"{out}: {info['fields']} fields, {info['pictures']} pictures, "
          f"{info['bytes'] // 1024} KB ({info['bytes'] / 1024 / secs:.0f} KB/s), "
          f"{secs:.2f} s ({time.time() - t0:.0f} s)")
    warn = size_warning(info["bytes"])
    if warn:
        print("warning: " + warn)

    if a.preview:
        shown = {p: screen_image(apac.render(pics[p], pal)) for p in pics}
        vw = cv2.VideoWriter(stem + "-preview.avi", cv2.VideoWriter_fourcc(*"MJPG"), FIELD_RATE, (560, 384))
        for p in sched:
            vw.write(shown[p])
        vw.release()
        audio.preview_wav(snd, stem + "-preview.wav", line_rate(std))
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
