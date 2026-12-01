"""The picture: APAC with a palette per line.

Each of the 96 rows is two scan lines: a luminance line (GTIA mode 9: each
pixel a luminance 0-15, the hue from COLBK, the row's "tint") and a hue line
(GTIA mode 11: each pixel a hue 0-15, the luminance from COLBK, the row's
"brightness", even 0-14). The eye mixes the two. For each row the converter
picks the tint and brightness, and for each pixel the luminance and hue,
whose two lines averaged in linear light are closest to the source in Lab.
A row keeps its last (tint, brightness) while that is within `keep` of the
best, so a still scene's colours don't flicker.

`smooth` (0 = off) stops rows picking tints and brightnesses far from their
neighbours' where it hardly pays: the best sequence of 96 choices is found
(Viterbi), its cost each row's error plus smooth x a penalty for the tint
and brightness steps from the row above (bands where the colour jumps from
one row to the next come from each row choosing alone). `grey` makes every
hue line neutral (tint 0, hue 0): the picture is pure luminance, 16 levels
a pixel, with each row's brightness choosing the pair's mix.
"""
from collections import namedtuple

import cv2
import numpy as np

from consts import PAYLOAD, PIC_W, PIC_X, ROWS, SCREEN_BYTES, SCREEN_W
from palette import linear_to_srgb, srgb_to_linear, to_lab

Pic = namedtuple("Pic", "lum hue tint bright")

BRIGHTS = np.arange(0, 16, 2)           # COLBK luminances (bit 0 unused)
# the picture area on the screen in square pixels: a GTIA pixel is 2 colour
# clocks of ~1.70 square pixels, a row 2 scan lines of 1
AREA_W, AREA_H = PIC_W * 2 * 1.70, ROWS * 2


def _luma(rgb):
    return rgb[..., 0] * .299 + rgb[..., 1] * .587 + rgb[..., 2] * .114


def find_box(frames, thresh=0.04):
    """(x0, y0, x1, y1): where the frames' mean is brighter than thresh."""
    m = np.mean([_luma(f) for f in frames], axis=0)
    h, w = m.shape
    cols = np.where(m.mean(axis=0) > thresh)[0]
    rows = np.where(m.mean(axis=1) > thresh)[0]
    if not len(cols) or not len(rows):
        return 0, 0, w, h
    return int(cols[0]), int(rows[0]), int(cols[-1]) + 1, int(rows[-1]) + 1


def fit(frame, box):
    """The box of a frame (float RGB 0-1) in the 75 x 96 picture, its aspect
    kept, centred on black."""
    x0, y0, x1, y1 = box
    crop = frame[y0:y1, x0:x1]
    h, w = crop.shape[:2]
    s = min(AREA_W / w, AREA_H / h)
    pw = max(1, min(PIC_W, round(w * s / 3.4)))
    ph = max(1, min(ROWS, round(h * s / 2)))
    interp = cv2.INTER_AREA if pw < w and ph < h else cv2.INTER_CUBIC
    small = cv2.resize(np.ascontiguousarray(crop, np.float32), (pw, ph), interpolation=interp)
    out = np.zeros((ROWS, PIC_W, 3), np.float32)
    ox, oy = (PIC_W - pw) // 2, (ROWS - ph) // 2
    out[oy:oy + ph, ox:ox + pw] = np.clip(small, 0, 1)
    return out


class Apac:
    def __init__(self, pal, keep=0.05, batch=8, smooth=0.0, grey=False):
        self.pal = pal
        self.keep = keep
        self.batch = batch
        self.smooth = smooth
        self.grey = grey
        lin = srgb_to_linear(pal)                                   # [hue][lum]
        # MIX[t, ci, l*16+h]: the luminance line (hue t, lum l) and the hue
        # line (hue h, lum BRIGHTS[ci]) averaged in linear light, in Lab
        a = lin[:, None, :, None, :]                                # t, -, l, -, 3
        b = lin[:, BRIGHTS].transpose(1, 0, 2)[None, :, None, :, :]  # -, ci, -, h, 3
        mix = linear_to_srgb((a + b) / 2)                           # t, ci, l, h, 3
        self.tints = np.array([0]) if grey else np.arange(16)
        self.pix = np.arange(16) * 16 if grey else np.arange(256)    # l*16+h of a pixel
        mix = mix[self.tints][:, :, :, :1 if grey else 16]           # t, ci, l, h, 3
        self.npix = 16 if grey else 256
        self.mixlab = to_lab(mix).reshape(len(self.tints) * len(BRIGHTS) * self.npix, 3).astype(np.float32)
        self.mixn = (self.mixlab ** 2).sum(1)
        self.ncombo = len(self.tints) * len(BRIGHTS)
        # the penalty of a step from combo i to combo j (tint's circle of 16, brightness steps)
        t, c = np.divmod(np.arange(self.ncombo), len(BRIGHTS))
        dt = np.abs(self.tints[t][:, None] - self.tints[t][None, :])
        dt = np.minimum(dt, 16 - dt) / 8.0                          # 0..1
        dc = np.abs(c[:, None] - c[None, :]) / (len(BRIGHTS) - 1.0)  # 0..1
        self.step = dt + dc
        self.prev = None                                            # combo per row

    def convert(self, img):
        """img: (96, 75, 3) float sRGB -> Pic."""
        if self.grey:
            img = np.repeat(_luma(img)[..., None], 3, axis=2)
        lab = to_lab(img).reshape(ROWS, PIC_W, 3)
        err = np.empty((ROWS, self.ncombo), np.float64)
        arg = np.empty((ROWS, PIC_W, self.ncombo), np.uint8)
        for r0 in range(0, ROWS, self.batch):
            x = lab[r0:r0 + self.batch].reshape(-1, 3)              # n, 3
            d = (x ** 2).sum(1)[:, None] - 2 * x @ self.mixlab.T + self.mixn[None, :]
            d = d.reshape(len(x), self.ncombo, self.npix)
            k = d.argmin(axis=2)                                    # n, combo
            m = np.take_along_axis(d, k[..., None], axis=2)[..., 0]
            nr = len(x) // PIC_W
            err[r0:r0 + nr] = m.reshape(nr, PIC_W, self.ncombo).sum(1)
            arg[r0:r0 + nr] = k.reshape(nr, PIC_W, self.ncombo)
        rows = np.arange(ROWS)
        if self.smooth > 0:
            cost = err.copy()
            if self.prev is not None:                               # (the same pull to last picture's)
                cost[rows, self.prev] /= 1 + self.keep
            scale = max(float(err.min(axis=1).mean()), 50.0)
            pen = self.smooth * scale * self.step
            acc = cost[0].copy()
            back = np.zeros((ROWS, self.ncombo), np.int32)
            for r in range(1, ROWS):
                tot = acc[:, None] + pen                            # from i to j
                back[r] = tot.argmin(axis=0)
                acc = tot[back[r], np.arange(self.ncombo)] + cost[r]
            best = np.empty(ROWS, np.int64)
            best[-1] = acc.argmin()
            for r in range(ROWS - 1, 0, -1):
                best[r - 1] = back[r, best[r]]
        else:
            best = err.argmin(axis=1)
            if self.prev is not None:
                ok = err[rows, self.prev] <= err[rows, best] * (1 + self.keep)
                best = np.where(ok, self.prev, best)
        self.prev = best
        k = self.pix[arg[rows, :, best]]                            # 96, 75: l*16+h
        lum = np.zeros((ROWS, SCREEN_W), np.uint8)
        hue = np.zeros((ROWS, SCREEN_W), np.uint8)
        lum[:, PIC_X:PIC_X + PIC_W] = k // 16
        hue[:, PIC_X:PIC_X + PIC_W] = k % 16
        tint = self.tints[best // len(BRIGHTS)].astype(np.uint8)
        bright = BRIGHTS[best % len(BRIGHTS)].astype(np.uint8)
        return Pic(lum, hue, tint, bright)


def payload(pic):
    """The 7,872 bytes the cart serves: 192 lines x 40 bytes (two pixels a
    byte, high nibble first; even lines luminance, odd lines hue), then a
    COLBK a line (luminance lines: tint << 4; hue lines: brightness)."""
    lines = np.empty((ROWS * 2, SCREEN_W), np.uint8)
    lines[0::2] = pic.lum
    lines[1::2] = pic.hue
    screen = (lines[:, 0::2] << 4) | lines[:, 1::2]
    colbk = np.empty(ROWS * 2, np.uint8)
    colbk[0::2] = pic.tint << 4
    colbk[1::2] = pic.bright
    out = screen.tobytes() + colbk.tobytes()
    assert len(out) == PAYLOAD and screen.size == SCREEN_BYTES
    return out


def render(pic, pal):
    """What the Atari shows: (192, 80, 3) sRGB, one row a scan line."""
    out = np.empty((ROWS * 2, SCREEN_W, 3), np.float32)
    out[0::2] = pal[pic.tint[:, None], pic.lum]
    out[1::2] = pal[pic.hue, pic.bright[:, None]]
    out[:, :PIC_X] = 0                      # the margins: under black players
    out[:, PIC_X + PIC_W:] = 0
    return out
