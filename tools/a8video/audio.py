"""The sound: a sample a scan line of the file's standard (15,699.76 Hz NTSC,
15,556.56 Hz PAL), which the cart plays on POKEY's four voices in
volume-only mode, added: level round(s x 60 / 255) of an 8-bit sample s,
0-60. The file has the levels themselves, four in three bytes (a8v.py).

The clean-up is atari-diag-cassettes' tools/mkhello.py (MIT,
grimmaceil): lowpass(), resample() and envelope() are copied from it; clean()
is its chain without the word trimming and the gate (this is music):
  1. a 100 Hz high-pass (low notes use up levels a TV speaker can't play)
  2. presence: 1.5 kHz and up lifted ~5 dB
  3. compression: quiet parts raised (2:1 on a 10 ms envelope, at most 12 dB)
  4. resampling, once, from the sound's own rate (ffmpeg's is the clip's)
     to the line rate, band-limited at 0.45 x the lower of the two; coming
     down, a windowed-sinc low-pass there first
  5. peak normalized, a little soft clipping; no dither (at these few
     levels it's a steady hiss, worse than the rounding)
The sound starts and ends at the middle (128, level 30), its first and last
5 ms faded in from it and out to it: the cart plays a file round and round,
and the end meets the start at the same level (ends at 0, as they were until
2026-12-18, made POKEY's output drop by half its range and come back within
15 ms at every round: a pop). The one start from silence and the one stop
are the cart's: it fades the first field up from 0 and the last down to 0.
"""
import glob
import os
import shutil
import struct
import subprocess
import wave

import numpy as np

from consts import LEVELS, LINE_RATE, MIDDLE

PREV_SR = 44100


# --- from atari-diag-cassettes tools/mkhello.py (MIT, grimmaceil) ---
def lowpass(x, fc, sr, zeros=16):
    """Windowed-sinc low-pass at fc Hz."""
    f = fc / sr
    n = np.arange(-int(zeros / (2 * f)), int(zeros / (2 * f)) + 1)
    h = 2 * f * np.sinc(2 * f * n) * np.blackman(len(n))
    return np.convolve(x, h / h.sum(), mode='same')


def resample(x, sr_in, sr_out, zeros=16):
    """Band-limited resampling: a windowed sinc at 0.45 x the new rate,
    evaluated at each new sample's position. (In blocks here, for long clips.)"""
    fc = 0.45 * min(sr_in, sr_out) / sr_in          # cycles per input sample
    half = int(zeros / (2 * fc)) + 1
    k = np.arange(-half, half + 1)
    win = np.blackman(2 * half + 1)[None, :]
    n_out = int(len(x) * sr_out / sr_in)
    out = np.empty(n_out)
    for s in range(0, n_out, 50000):
        t = np.arange(s, min(s + 50000, n_out)) * sr_in / sr_out
        idx = np.floor(t).astype(int)[:, None] + k[None, :]
        d = t[:, None] - idx
        w = 2 * fc * np.sinc(2 * fc * d) * win
        xi = np.where((idx >= 0) & (idx < len(x)), x[np.clip(idx, 0, len(x) - 1)], 0.0)
        out[s:s + len(t)] = (xi * w).sum(axis=1) / w.sum(axis=1)
    return out


def envelope(x, sr, ms):
    n = max(1, int(sr * ms / 1000))
    return np.sqrt(np.convolve(x * x, np.ones(n) / n, mode='same'))
# --- end of mkhello.py's ---


def find_ffmpeg(explicit=None):
    """explicit ('' = none), else $A8V_FFMPEG, PATH, or winget's install."""
    if explicit is not None:
        return explicit if explicit and os.path.isfile(explicit) else None
    env = os.environ.get("A8V_FFMPEG")
    if env and os.path.isfile(env):
        return env
    found = shutil.which("ffmpeg")
    if found:
        return found
    local = os.environ.get("LOCALAPPDATA", "")
    for pat in (r"Microsoft\WinGet\Links\ffmpeg.exe",
                r"Microsoft\WinGet\Packages\Gyan.FFmpeg*\*\bin\ffmpeg.exe"):
        hits = sorted(glob.glob(os.path.join(local, pat)))
        if hits:
            return hits[-1]
    return None


def _read_wav(path):
    with wave.open(path, "rb") as w:
        n, ch, width, sr = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
        raw = w.readframes(n)
    if width == 1:
        x = (np.frombuffer(raw, np.uint8).astype(np.float64) - 128) / 128
    elif width == 2:
        x = np.frombuffer(raw, "<i2").astype(np.float64) / 32768
    else:
        raise ValueError(f"{path}: {8 * width}-bit WAV, use 8 or 16")
    return x.reshape(-1, ch).mean(axis=1), sr


def load_sound(path, ffmpeg, start=0.0, end=None):
    """(mono -1..1, rate) from start to end seconds, or None if there's no
    sound. WAV files directly; anything else through ffmpeg."""
    if path.lower().endswith(".wav"):
        x, sr = _read_wav(path)
        a = int(start * sr)
        b = len(x) if end is None else int(end * sr)
        return x[a:b], sr
    if not ffmpeg:
        raise RuntimeError(f"{path}: reading its sound needs ffmpeg (or give --audio a WAV file)")
    cmd = [ffmpeg, "-v", "error", "-ss", f"{start:.6f}", "-i", path]
    if end is not None:
        cmd += ["-t", f"{end - start:.6f}"]
    # at the clip's own rate (no -ar: to_line_rate() is the one resampling),
    # as Sun .au, whose header says the rate: big-endian u32 magic, data
    # offset, size (~0 down a pipe), encoding (6: float), rate, channels
    cmd += ["-vn", "-ac", "1", "-c:a", "pcm_f32be", "-f", "au", "-"]
    r = subprocess.run(cmd, capture_output=True)
    if r.returncode != 0 and not r.stdout:
        raise RuntimeError(f"ffmpeg: {r.stderr.decode(errors='replace').strip()[-300:]}")
    off, _, _, sr = struct.unpack_from(">4I", r.stdout, 4)
    x = np.frombuffer(r.stdout, ">f4", offset=off).astype(np.float64)
    return (x, sr) if len(x) else None


def clean(x, sr):
    a = np.exp(-2 * np.pi * 100 / sr)                # 1. high-pass, 100 Hz
    y = np.zeros_like(x)
    for i in range(1, len(x)):
        y[i] = a * (y[i - 1] + x[i] - x[i - 1])
    y = y + 0.8 * (y - lowpass(y, 1500, sr))         # 2. presence
    env = envelope(y, sr, 10)                        # 3. compression
    if env.max() > 0:
        e = env / env.max()
        g = np.minimum(np.clip(e, 1e-4, 1) ** -0.5, 4.0)
        n = max(1, sr // 200)
        y = y * np.convolve(g, np.ones(n) / n, mode='same')
    return y


def to_line_rate(x, sr, rate=LINE_RATE):
    # 4. the low-pass only coming down: from a lower rate (an 8 kHz phone
    # clip's) there's nothing above 0.45 x rate, and its sinc past half the
    # rate aliases (3 kHz came out twice as loud); resample() band-limits both ways
    return resample(lowpass(x, 0.45 * rate, sr) if sr > rate else x, sr, rate)


def to_8bit(y, rate=LINE_RATE):
    """-> uint8 about the middle (128), which its first and last samples are:
    the first and last 5 ms fade in from it and out to it."""
    peak = np.abs(y).max()
    y = y / peak if peak > 0 else y                  # 5. normalize, soft clip
    y = np.tanh(1.3 * y) / np.tanh(1.3)
    n = min(round(0.005 * rate), len(y) // 2)        # (a sound under 10 ms: half each)
    f = np.linspace(0, 1, n)
    y[:n] *= f
    y[len(y) - n:] *= f[::-1]
    return np.clip(np.round(MIDDLE + 127 * y), 1, 255).astype(np.uint8)


def levels(s8):
    """What the cart plays: 0-60, video.c's (s x 60 + 127) / 255 (the same
    numbers as round(s x 60 / 255): no s is half way)."""
    return (np.asarray(s8, np.uint32) * LEVELS + 127) // 255


def preview_wav(s8, path, rate=LINE_RATE):
    """The four voices' sum as the Atari plays it (sample and hold), 44.1 kHz."""
    v = levels(s8) / LEVELS * 2 - 1
    t = (np.arange(int(len(v) * PREV_SR / rate)) * rate / PREV_SR).astype(int)
    out = v[np.clip(t, 0, len(v) - 1)] * 0.8
    pcm = (np.clip(out, -1, 1) * 32000).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(PREV_SR)
        w.writeframes(pcm.tobytes())
