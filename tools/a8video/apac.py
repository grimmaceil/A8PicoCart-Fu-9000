"""The picture: APAC with a palette per line (file mode 1), or hi-res grey
(mode 2: grey(), at the end).

Each of the 96 rows is two scan lines: a luminance line (GTIA mode 9: each
pixel a luminance 0-15, the hue from COLBK, the row's "tint") and a hue line
(GTIA mode 11: each pixel a hue 0-15, the luminance from COLBK, the row's
"brightness", even 0-14; a pixel of hue 0 is black whatever the brightness:
GTIA forces its luminance to 0). The eye mixes the two. For each row the
converter picks the tint and brightness, and for each pixel the luminance
and hue, whose two lines averaged in linear light are closest to the source
in Lab. A row keeps its last (tint, brightness) while that is within `keep`
of the best, so a still scene's colours don't flicker.

The search starts from a table, made once for a palette (15 to 40 s) and
kept in the temp folder (CACHE; 33.5 MB, a8video-<hash of the grid's size
and the mixes>.npy): for each colour of a 64 x 64 x 64 sRGB grid and each
of the 128 (tint, brightness), the nearest of its 256 mixes. A pixel reads
its grid cell's 128 answers; a row's error under a (tint, brightness) is
its pixels' own distances to those mixes; the 16 likeliest of each row are then
searched exactly (all 256 mixes a pixel), and once the rows have chosen,
each pixel gets the nearest mix of its row's choice exactly. Searching all
128 x 256 mixes for every pixel (the code before: 0.6 to 1.5 s a picture;
this is about 0.07) gave the same pictures, every pixel and row, on 27
pictures in both palettes, smooth 0 and 1. Without the 16 the mean Lab error
was 0.003 higher at most, but 3% of flat colours got a (tint, brightness)
over 0.05 worse, to 3.4; with a 32-level grid 0.4% still did, to 1.6.

`smooth` (0 = off) stops rows picking tints and brightnesses far from their
neighbours' where it hardly pays: the best sequence of 96 choices is found
(Viterbi), its cost each row's error plus smooth x a penalty for the tint
and brightness steps from the row above (bands where the colour jumps from
one row to the next come from each row choosing alone).

Hi-res grey is GTIA mode 9 on all 192 lines, COLBK 0: 75 x 192 pixels (the
same 4:3 picture area, a pixel a scan line high), each the nearest in Lab
of the palette's 16 hue-0 luminances to the source's luma. No dithering,
measured 2026-12-18 on video/SAMPLE.A8V's 210 pictures (each row's two
lines mixed, their luma, 192 lines): Floyd-Steinberg in linear light had a
mean Lab error of 5.01 a pixel against the nearest level's 4.64, and seen
blurred (sigma 0.5 pixels by 1.7 lines: a pixel is 3.4 lines wide) 4.32
against 4.44, 3% better; its pictures were 57% bigger in the file (809,022
bytes against 514,427) and 26% of the pixels where the source stood still
changed from one picture to the next (0.4%): noise that crawls. (APAC with
every hue line black, the --grey before: 96 rows at half the light, a black
line between the rows; 12.6 from the source as it is, 3.6 from it at half
the light.)
"""
import hashlib
import os
import tempfile
from collections import namedtuple

import cv2
import numpy as np

from consts import PAYLOAD, PIC_W, PIC_X, ROWS, SCREEN_BYTES, SCREEN_LINES, SCREEN_W
from palette import linear_to_srgb, srgb_to_linear, to_lab

Pic = namedtuple("Pic", "lum hue tint bright")

BRIGHTS = np.arange(0, 16, 2)           # COLBK luminances (bit 0 unused)
GRID = 64                               # the table's levels a sRGB channel
TOP = 16                                # the combos a row searches exactly
CACHE = tempfile.gettempdir()           # where the tables are kept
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


def fit(frame, box, rows=ROWS):
    """The box of a frame (float RGB 0-1) in the 75 x `rows` picture (96:
    APAC's; 192: hi-res grey's, the same area on the screen, each of APAC's
    rows two lines), its aspect kept, centred on black."""
    x0, y0, x1, y1 = box
    crop = frame[y0:y1, x0:x1]
    h, w = crop.shape[:2]
    s = min(AREA_W / w, AREA_H / h)
    pw = max(1, min(PIC_W, round(w * s / 3.4)))
    ph = max(1, min(ROWS, round(h * s / 2))) * (rows // ROWS)
    interp = cv2.INTER_AREA if pw < w and ph < h else cv2.INTER_CUBIC
    small = cv2.resize(np.ascontiguousarray(crop, np.float32), (pw, ph), interpolation=interp)
    out = np.zeros((rows, PIC_W, 3), np.float32)
    ox, oy = (PIC_W - pw) // 2, (rows - ph) // 2
    out[oy:oy + ph, ox:ox + pw] = np.clip(small, 0, 1)
    return out


class Apac:
    def __init__(self, pal, keep=0.05, smooth=0.0):
        self.pal = pal
        self.keep = keep
        self.smooth = smooth
        lin = srgb_to_linear(pal)                                   # [hue][lum]
        # mix[combo t*8+ci, l*16+h]: the luminance line (hue t, lum l) and the
        # hue line (hue h, lum BRIGHTS[ci]; hue 0: black) averaged in linear light, in Lab
        b = lin[:, BRIGHTS].transpose(1, 0, 2)                      # ci, h, 3
        b[:, 0] = lin[0, 0]
        mix = (lin[:, None, :, None, :] + b[None, :, None, :, :]) / 2   # t, ci, l, h, 3
        self.ncombo = 16 * len(BRIGHTS)
        self.mix = to_lab(linear_to_srgb(mix)).reshape(self.ncombo, 256, 3)
        self.mixn = (self.mix ** 2).sum(2)                          # combo, mix: |m|^2
        # the penalty of a step from combo i to combo j (tint's circle of 16, brightness steps)
        t, c = np.divmod(np.arange(self.ncombo), len(BRIGHTS))
        dt = np.abs(t[:, None] - t[None, :])
        dt = np.minimum(dt, 16 - dt) / 8.0                          # 0..1
        dc = np.abs(c[:, None] - c[None, :]) / (len(BRIGHTS) - 1.0)  # 0..1
        self.step = dt + dc
        self.prev = None                                            # combo per row
        # tab[(r*GRID+g)*GRID+b, combo]: the nearest mix of the combo to the
        # grid's colour (r, g, b)/(GRID-1); 262,144 x 128 bytes, 15 to 40 s to
        # make (8.6e9 distances, |m|^2 - 2 x.m, 512 colours at a time: 64 MB);
        # its file is named by what it was made from, the mixes
        f = os.path.join(CACHE, "a8video-%s.npy" % hashlib.sha1(b"%d " % GRID + self.mix.tobytes()).hexdigest()[:16])
        if os.path.exists(f):
            self.tab = np.load(f)
        else:
            g = np.arange(GRID, dtype=np.float32) / (GRID - 1)
            x = to_lab(np.stack(np.meshgrid(g, g, g, indexing="ij"), -1).reshape(-1, 3))
            n, m2 = self.mixn.ravel(), 2 * self.mix.reshape(-1, 3).T
            self.tab = np.empty((len(x), self.ncombo), np.uint8)
            for i in range(0, len(x), 512):
                self.tab[i:i + 512] = (n - x[i:i + 512] @ m2).reshape(-1, self.ncombo, 256).argmin(2)
            with open(f + ".tmp", "wb") as fp:                      # (whole or not there: a run stopped here)
                np.save(fp, self.tab)
            os.replace(f + ".tmp", f)

    def convert(self, img):
        """img: (96, 75, 3) float sRGB 0-1 -> Pic."""
        lab = to_lab(img).reshape(ROWS, PIC_W, 3)
        q = np.rint(img.reshape(-1, 3) * (GRID - 1)).astype(np.int32)
        arg = self.tab[(q[:, 0] * GRID + q[:, 1]) * GRID + q[:, 2]]  # pixel, combo: its cell's nearest mix
        d = self.mix[np.arange(self.ncombo), arg].reshape(ROWS, PIC_W, self.ncombo, 3) - lab[:, :, None]
        err = np.einsum("rpcj,rpcj->rc", d, d).astype(np.float64)   # row, combo: the pixels' own distances, summed
        rows = np.arange(ROWS)
        # a cell's mix isn't always its pixel's nearest (up to 4 Lab further), so a flat colour's rows
        # could all lean to the wrong combo: each row's TOP likeliest get their true error (x 256 mixes)
        top = np.argsort(err, axis=1)[:, :TOP]
        d = self.mixn[top][:, :, None] - 2 * lab[:, None] @ self.mix[top].transpose(0, 1, 3, 2)   # row, top, pixel, mix
        err[rows[:, None], top] = (d.min(3) + (lab ** 2).sum(2)[:, None]).sum(2)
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
        # each pixel's nearest mix of its row's combo, exactly (96 x 75 x 256 distances)
        k = (self.mixn[best][:, None] - 2 * lab @ self.mix[best].transpose(0, 2, 1)).argmin(2)   # 96, 75: l*16+h
        lum = np.zeros((ROWS, SCREEN_W), np.uint8)
        hue = np.zeros((ROWS, SCREEN_W), np.uint8)
        lum[:, PIC_X:PIC_X + PIC_W] = k // 16
        hue[:, PIC_X:PIC_X + PIC_W] = k % 16
        tint = (best // len(BRIGHTS)).astype(np.uint8)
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
    out[1::2] = pal[pic.hue, np.where(pic.hue, pic.bright[:, None], 0)]   # (hue 0: black, GTIA's rule)
    out[:, :PIC_X] = 0                      # the margins: under black players
    out[:, PIC_X + PIC_W:] = 0
    return out


def grey(img, pal):
    """Hi-res grey: img (192, 75, 3) float sRGB 0-1 -> (192, 80) uint8, each
    pixel the luminance 0-15 whose grey (the palette's hue 0) is nearest in
    Lab to the source's luma; the margins 0."""
    d = to_lab(np.repeat(_luma(img)[..., None], 3, axis=2))[:, :, None] - to_lab(pal[0])
    lum = np.zeros((SCREEN_LINES, SCREEN_W), np.uint8)
    lum[:, PIC_X:PIC_X + PIC_W] = (d * d).sum(3).argmin(2)      # (of equal ones the lowest: NTSC's 0 and 1 are both black)
    return lum


def grey_payload(lum):
    """Mode 2's 7,872 bytes: 192 lines x 40 bytes (two pixels a byte, high
    nibble first), then a COLBK a line: 0, no tint."""
    return ((lum[:, 0::2] << 4) | lum[:, 1::2]).tobytes() + bytes(SCREEN_LINES)


def render_grey(lum, pal):
    """What the Atari shows: (192, 80, 3) sRGB, the margins under black players."""
    out = pal[0][lum]
    out[:, :PIC_X] = 0
    out[:, PIC_X + PIC_W:] = 0
    return out
