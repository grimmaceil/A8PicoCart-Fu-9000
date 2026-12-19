#!/usr/bin/env python3
"""The video player's colour tables: a file of one TV standard on a machine
of the other (firmware: colortab.h, used by video.c).

  python mkcolortab.py NTSC.act PAL.act [-o colortab.h]

The two palettes are 768 bytes each (entry hue * 16 + luminance, R G B:
palette.load_pal), measured ones: the firmware's were made from a MiSTer
Atari800 core release's ntsc.act and pal_vbxe126.act (CRC32 in colortab.h).

What is converted is the colour a row shows, not hue numbers. A row is a
luminance line (GTIA mode 9: the pixel's nibble l the luminance, the hue the
row's tint t, COLBK's high nibble) and a hue line (mode 11: the pixel's
nibble h the hue, the luminance the row's brightness, COLBK = 2 * ci, ci
0-7), and the eye sees their average in linear light: the mix of (t, ci, l,
h), 32,768 of them a palette (mixes: the converter's model, apac.py's. Hue
0 on a hue line is black whatever the brightness: GTIA takes the luminance
away when the pixel's nibble is 0, the MiSTer core's gtia.vhdl, mode "11";
so a grey is tint 0 with hue 0, and its hue line is black).

The criterion, a direction (source palette -> target palette):
- a pixel: for a source row (t, ci) shown as the target row (t', ci'), the
  pixel (l, h) becomes the (l', h') whose target mix is nearest in Lab
  (Euclidean, CIE76) to the source mix; of equal ones its own (l, h), else
  the lowest l' * 16 + h';
- a row: (t, ci) becomes the (t', ci') with the least mean of those 256
  distances (every (l, h) weighed alike: the table knows no picture); of
  equal ones its own, else the lowest. Measured on the sample video the
  mean of the squares picks rows no better (5.15 against 5.10 mean Lab
  distance a pixel NTSC -> PAL, the same PAL -> NTSC);
- greys stay grey: tint 0 stays tint 0, and in a tint 0 row hue 0 stays hue
  0 (the grey's luminance and the row's brightness still go to the nearest).
  That rule costs nothing on the sample video (5.10 with and without).

A direction's 32,896 bytes, as the firmware indexes them (vid_colortab[the
file's standard]): [t * 8 + ci] the row's (t' << 4 | ci' << 1): & 0xF0 its
luminance line's COLBK, & 0x0E its hue line's; then a slice of 256 a source
row, [128 + (t * 8 + ci) * 256 + l * 16 + h] = l' << 4 | h', so a row's
lookups stay in its 256 bytes of flash.
"""
import argparse
import os
import zlib

import numpy as np

from palette import linear_to_srgb, load_pal, srgb_to_linear, to_lab

HEADER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                      "source", "Pico VSCode Project", "a8_pico_cart", "colortab.h")
BRIGHTS = np.arange(0, 16, 2)       # a hue line's COLBK (GTIA has no bit 0 of a luminance)
ROWS, SIZE = 128, 128 + 128 * 256   # the (t, ci) there are; a direction's bytes
TIE = 1e-9                          # distances (squared, float64) this close are equal


def mixes(pal):
    """pal: [hue][lum] sRGB 0-1 -> Lab [t * 8 + ci][l * 16 + h] of what each row's pixel shows."""
    lin = srgb_to_linear(pal).astype(np.float64)
    hue = lin[:, BRIGHTS].transpose(1, 0, 2).copy()                 # [ci][h]
    hue[:, 0] = lin[0, 0]                                           # mode 11's hue 0: black
    mix = (lin[:, None, :, None] + hue[None, :, None, :]) / 2       # t, ci, l, h, 3
    return to_lab(linear_to_srgb(mix)).astype(np.float64).reshape(ROWS, 256, 3)


def tables(src, dst):
    """(a direction's SIZE bytes, the mean Lab distance over its 32,768 mixes)."""
    s, d = mixes(src), mixes(dst)
    dn, flat = (d ** 2).sum(2), d.reshape(-1, 3)
    grey = np.arange(256) % 16 == 0                                 # hue 0
    own = np.arange(256)
    out, err = bytearray(SIZE), 0.0
    for c in range(ROWS):
        d2 = (s[c] ** 2).sum(1)[:, None, None] - 2 * (s[c] @ flat.T).reshape(256, ROWS, 256) + dn[None]
        if c < 8:                                                   # tint 0: a grey stays one
            d2[np.ix_(grey, own[:ROWS], ~grey)] = np.inf
        k = d2.argmin(2)                                            # [pixel][target row]: the lowest of the nearest
        m = d2.min(2)
        k = np.where(d2[own, :, own] <= m + TIE, own[:, None], k)   # its own, if as near
        cost = np.sqrt(np.maximum(m, 0)).mean(0)                    # [target row]
        if c < 8:
            cost[8:] = np.inf
        b = c if cost[c] <= cost.min() + TIE else int(cost.argmin())
        out[c] = (b >> 3) << 4 | (b & 7) << 1
        out[128 + c * 256:384 + c * 256] = bytes(int(x) >> 4 << 4 | int(x) & 15 for x in k[:, b])
        err += cost[b] / ROWS
    return bytes(out), float(err)


def header(tabs, names, crcs, errs):
    out = ["// The video player's colour tables (video.h, vid_colortab): made by",
           "// tools/a8video/mkcolortab.py (the criterion is there). Don't edit.",
           "// Palettes: NTSC %s (CRC32 %08X), PAL %s (CRC32 %08X)." % (names[0], crcs[0], names[1], crcs[1]),
           "// [the file's standard: 0 NTSC, 1 PAL], for the other standard's GTIA:",
           "// [t * 8 + ci] a row (tint t, brightness 2 * ci) -> t' << 4 | ci' << 1 (its",
           "// two COLBKs: & 0xF0, & 0x0E); [128 + (t * 8 + ci) * 256 + l * 16 + h] a",
           "// pixel of that row (luminance l, hue h) -> l' << 4 | h'. The nearest",
           "// shown colour in Lab; the mean distance left over all 32,768 mixes:",
           "// NTSC -> PAL %.2f, PAL -> NTSC %.2f." % tuple(errs),
           "#ifndef COLORTAB_H", "#define COLORTAB_H", "const uint8_t vid_colortab[2][%d] = {" % SIZE]
    for t in tabs:
        out.append("\t{")
        out += ["\t\t" + ",".join("0x%02X" % b for b in t[i:i + 32]) + "," for i in range(0, SIZE, 32)]
        out.append("\t},")
    out += ["};", "#endif", ""]
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser(description="The video player's NTSC <-> PAL colour tables")
    ap.add_argument("ntsc", help="the NTSC palette (768 bytes)")
    ap.add_argument("pal", help="the PAL palette")
    ap.add_argument("-o", default=HEADER, help="the header to write")
    a = ap.parse_args()
    pals = [load_pal(a.ntsc), load_pal(a.pal)]
    crcs = []
    for f in (a.ntsc, a.pal):
        with open(f, "rb") as fp:
            crcs.append(zlib.crc32(fp.read()))
    tabs, errs = zip(*(tables(pals[i], pals[1 - i]) for i in (0, 1)))
    for i, what in enumerate(("NTSC -> PAL", "PAL -> NTSC")):
        print("%s: mean Lab distance %.2f; rows (tint brightness > tint brightness):" % (what, errs[i]))
        for t in range(16):
            print("  " + " ".join("%X%X>%02X" % (t, 2 * ci, tabs[i][t * 8 + ci]) for ci in range(8)))
    with open(a.o, "w", newline="\n") as fp:
        fp.write(header(tabs, [os.path.basename(a.ntsc), os.path.basename(a.pal)], crcs, errs))
    print("wrote", os.path.relpath(a.o))


if __name__ == "__main__":
    main()
