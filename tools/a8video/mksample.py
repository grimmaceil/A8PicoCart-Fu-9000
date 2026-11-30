#!/usr/bin/env python3
"""Make firmware/SAMPLE.A8V: an original demo clip for the video player.

  python tools/a8video/mksample.py [-o SAMPLE.A8V] [--preview] [--keep DIR]
                                   [--seconds S]

Everything is drawn and synthesized here, from nothing (OpenCV shapes and
text, numpy tones): a title card with a colour sweep, a bouncing ball, big
text and a fade; a rising tone, a short tune and a blip at each bounce (sine
waves with smooth envelopes: no noise, so it stays clean in the Atari's 4-bit
voices). The clip (640 x 480, 25 fps, 10 s) and its WAV go
through a8video.py, like any other clip. The shapes are big and the colours
strong because the Atari's picture is 75 x 96.

The same OpenCV build writes the same bytes (the clip is a quality-100 MJPG
.avi); another build's JPEG coder can differ in a few picture bytes.
"""
import argparse
import math
import os
import subprocess
import sys
import tempfile
import wave

import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
W, H, FPS, SECONDS = 640, 480, 25, 10.0
SR = 44100
T_TITLE, T_BALL, T_TEXT = 3.5, 7.0, 9.0       # where each part ends
FONT = cv2.FONT_HERSHEY_DUPLEX


def hsv(h, s=1.0, v=1.0):
    """BGR tuple from hue in turns (0..1)."""
    c = cv2.cvtColor(np.uint8([[[int(h % 1 * 179), int(s * 255), int(v * 255)]]]),
                     cv2.COLOR_HSV2BGR)[0, 0]
    return tuple(int(x) for x in c)


def text(img, s, cy, scale, thick, color, shadow=True):
    """s centred at height cy (its middle)."""
    (tw, th), base = cv2.getTextSize(s, FONT, scale, thick)
    x, y = (W - tw) // 2, cy + th // 2
    if shadow:
        cv2.putText(img, s, (x + 6, y + 6), FONT, scale, (40, 20, 10), thick + 2, cv2.LINE_AA)
    cv2.putText(img, s, (x, y), FONT, scale, color, thick, cv2.LINE_AA)


def bounce(t):
    """(x, y, squash) of the ball at t seconds: across the screen in a
    parabola a second, hitting the floor (y = 380) at each bounce."""
    period = 1.0
    ph = (t % period) / period
    height = 4 * ph * (1 - ph)                      # 0 at the floor, 1 at the top
    x = 90 + (W - 180) * (0.5 - 0.5 * math.cos(math.pi * t / 1.75))
    squash = max(0.0, 1 - ph * 12) + max(0.0, 1 - (1 - ph) * 12)
    return x, 380 - 250 * height, min(squash, 1.0)


def bounce_times():
    return [T_TITLE + 0.5 + k for k in range(4) if T_TITLE + 0.5 + k < T_TEXT]


def draw_ball(img, x, y, squash, r=62):
    ry = int(r * (1 - 0.3 * squash))
    rx = int(r * (1 + 0.3 * squash))
    cy = int(y + r - ry)                            # sits on the floor when squashed
    cv2.ellipse(img, (int(x) + 14, 396), (rx, 16), 0, 0, 360, (30, 70, 30), -1, cv2.LINE_AA)
    cv2.ellipse(img, (int(x), cy), (rx, ry), 0, 0, 360, (30, 30, 235), -1, cv2.LINE_AA)
    cv2.ellipse(img, (int(x) - rx // 3, cy - ry // 3), (rx // 3, ry // 3), 0, 0, 360,
                (150, 220, 255), -1, cv2.LINE_AA)


def title(t):
    img = np.full((H, W, 3), (90, 30, 20), np.uint8)               # dark blue
    # a band of colour sweeping across, hue cycling along it
    for i in range(8):
        x0 = int(((t * 0.45 + i / 8) % 1.0) * (W + 160)) - 160
        cv2.rectangle(img, (x0, 0), (x0 + 80, H), hsv(i / 8 + t * 0.3, 1, 0.8), -1)
    cv2.rectangle(img, (0, 120), (W, 360), (60, 20, 10), -1)
    sweep = 0.5 + 0.5 * math.sin(t * 2.4)
    text(img, "A8PicoCart", 195, 3.1, 9, hsv(0.12 + 0.08 * sweep, 0.9, 1.0))
    text(img, "Fu 9000", 300, 3.1, 9, (255, 255, 255))
    return img


def ball(t):
    img = np.zeros((H, W, 3), np.uint8)
    for y in range(H):                                              # sky: blue to cyan
        k = min(1.0, y / 400)
        img[y, :] = (int(200 + 50 * k), int(110 + 110 * k), int(40 + 20 * k))
    cv2.rectangle(img, (0, 400), (W, H), (60, 160, 50), -1)         # floor
    cv2.rectangle(img, (0, 392), (W, 410), (40, 110, 30), -1)
    x, y, sq = bounce(t - T_TITLE - 0.5)
    draw_ball(img, x, y, sq)
    return img


def words(t):
    img = np.full((H, W, 3), (110, 20, 90), np.uint8)               # purple
    for i in range(5):                                              # stripes drifting down
        y = int(((t * 0.3 + i / 5) % 1.0) * (H + 100)) - 100
        cv2.rectangle(img, (0, y), (W, y + 50), hsv(0.83 + 0.02 * i, 0.8, 0.7), -1)
    cv2.rectangle(img, (30, 110), (W - 30, 370), (50, 10, 40), -1)
    text(img, "Video on", 190, 2.9, 8, (255, 255, 255))
    text(img, "an Atari 8-bit", 290, 2.1, 6, (60, 220, 255))
    k = (t - T_BALL) / (T_TEXT - T_BALL)                            # a small ball hopping across
    draw_ball(img, 70 + (W - 140) * k, 455 - 50 * abs(math.sin(k * 6 * math.pi)), 0, r=30)
    return img


def end_card(t):
    img = np.full((H, W, 3), (90, 30, 20), np.uint8)
    text(img, "Fu 9000", 240, 3.1, 9, hsv(0.12, 0.9, 1.0))
    return img


def frame(t, seconds=SECONDS):
    if t < T_TITLE:
        img = title(t)
    elif t < T_BALL:
        img = ball(t)
    elif t < T_TEXT:
        img = words(t)
    else:
        img = end_card(t)
    fade = min(1.0, t / 0.4, (seconds - t) / 0.8)                   # in and out
    if fade < 1:
        img = (img * max(fade, 0.0)).astype(np.uint8)
    return img


def write_clip(path, seconds=SECONDS):
    vw = cv2.VideoWriter(path, cv2.VideoWriter_fourcc(*"MJPG"), FPS, (W, H))
    if not vw.isOpened():
        raise SystemExit("OpenCV can't write an MJPG .avi here")
    vw.set(cv2.VIDEOWRITER_PROP_QUALITY, 100)
    for i in range(int(round(seconds * FPS))):
        vw.write(frame(i / FPS, seconds))
    vw.release()


# --- the sound: sine waves, smooth envelopes, no noise ---
def midi(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def tone(freq, dur, amp=1.0, attack=0.01, release=0.08):
    n = int(dur * SR)
    t = np.arange(n) / SR
    ph = 2 * np.pi * freq * t
    y = np.sin(ph) + 0.25 * np.sin(2 * ph) + 0.1 * np.sin(3 * ph)   # a little body
    env = np.minimum(1, t / attack) * np.minimum(1, (dur - t) / release)
    return amp * y * env / 1.35


def mix(out, y, at):
    i = int(at * SR)
    out[i:i + len(y)] += y[:max(0, len(out) - i)]


def make_audio(seconds=SECONDS):
    full = max(seconds, SECONDS)           # (a short test clip is the start of the whole)
    out = np.zeros(int(full * SR) + SR)
    # 1. a rising sweep under the title (220 -> 880 Hz), in a swell
    n = int(T_TITLE * SR)
    t = np.arange(n) / SR
    f = 220 * 4 ** (t / T_TITLE)
    ph = 2 * np.pi * np.cumsum(f) / SR
    env = np.sin(np.pi * np.minimum(t / T_TITLE, 1)) ** 0.7
    out[:n] += 0.5 * np.sin(ph) * env
    # 2. a short tune over the ball and the words: C major, eighth notes
    tune = [72, 76, 79, 76, 72, 76, 79, 84, 83, 79, 76, 79, 83, 79, 76, 72,
            74, 77, 81, 77, 74, 77, 81, 86, 84, 79, 76, 72, 79, 76, 72, 72]
    step, t0 = 0.17, T_TITLE
    for k, nn in enumerate(tune):
        at = t0 + k * step
        if at + step > T_TEXT:
            break
        mix(out, tone(midi(nn), step * 0.95, 0.55), at)
        if k % 4 == 0:                                              # bass under every 4th
            mix(out, tone(midi(nn - 24), step * 3.6, 0.45, release=0.15), at)
    # 3. a low blip as the ball hits the floor
    for b in bounce_times():
        mix(out, tone(150, 0.12, 0.7, attack=0.004, release=0.06), b)
    # 4. a closing chord, fading with the picture
    for nn, a in ((60, 0.4), (64, 0.3), (67, 0.3)):
        mix(out, tone(midi(nn), full - T_TEXT - 0.05, a, 0.02, 0.7), T_TEXT)
    out = out[:int(seconds * SR)]
    if seconds < full:
        k = int(0.03 * SR)
        out[-k:] *= np.linspace(1, 0, k)
    out /= max(1e-9, np.abs(out).max())
    return (out * 0.85 * 32767).astype("<i2")


def write_wav(path, pcm):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-o", "--output", default=os.path.join(HERE, "..", "..", "firmware", "SAMPLE.A8V"))
    ap.add_argument("--preview", action="store_true", help="also write the converter's previews")
    ap.add_argument("--keep", metavar="DIR", help="keep the source clip and WAV in DIR")
    ap.add_argument("--seconds", type=float, default=SECONDS, help="a shorter clip (for tests)")
    a = ap.parse_args(argv)
    work = a.keep or tempfile.mkdtemp(prefix="a8sample-")
    os.makedirs(work, exist_ok=True)
    avi, wav = os.path.join(work, "sample.avi"), os.path.join(work, "sample.wav")
    write_clip(avi, a.seconds)
    write_wav(wav, make_audio(a.seconds))
    cmd = [sys.executable, os.path.join(HERE, "a8video.py"), avi, "--audio", wav,
           "-o", os.path.abspath(a.output)]
    if a.preview:
        cmd.append("--preview")
    r = subprocess.run(cmd)
    if not a.keep:
        for p in (avi, wav):
            if os.path.exists(p):
                os.remove(p)
        os.rmdir(work)
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
