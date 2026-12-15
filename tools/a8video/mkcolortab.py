#!/usr/bin/env python3
"""The video player's colour tables: a file of one TV standard on a machine
of the other (firmware: colortab.h, used by video.c).

  python mkcolortab.py NTSC.act PAL.act [-o colortab.h]

The two palettes are 768 bytes each (entry hue * 16 + luminance, R G B:
palette.load_pal); the firmware's were made from the MiSTer Atari800 core's
ntsc.act and pal_vbxe126.act (pal_vbxe127.act is its other PAL palette).

The criterion: source hue h (1-15) becomes the target hue t (1-15) whose 16
luminances are nearest to h's: the least sum over luminance 0-15 of the Lab
distance (Euclidean) between source[h][l] and target[t][l]; of equal sums
the lowest t. Hue 0 is grey on both and stays 0, and a colour never turns
grey. One hue map a direction serves the hue lines' pixels and the
luminance lines' tint: both name a hue of the same palette.

A direction's 512 bytes, as the firmware indexes them (vid_colortab[the
file's standard]): [0-255] a hue line's screen byte (two hue nibbles) ->
the machine's, [256-511] a luminance line's COLBK (hue in the high nibble,
the low nibble kept) -> the machine's.
"""
import argparse
import os
import zlib

import numpy as np

from palette import load_pal, to_lab

HEADER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                      "source", "Pico VSCode Project", "a8_pico_cart", "colortab.h")


def hue_map(src, dst):
    """src, dst: [hue][lum] sRGB 0-1 -> (the 16 target hues, their summed distances)."""
    d = np.linalg.norm(to_lab(src)[:, None] - to_lab(dst)[None, :], axis=3).sum(axis=2)    # [h][t]
    t = np.r_[0, 1 + d[1:, 1:].argmin(axis=1)]
    return [int(x) for x in t], [float(d[h, t[h]]) for h in range(16)]


def table(hues):
    """The 512 bytes of a direction from its hue map."""
    return bytes(hues[b >> 4] << 4 | hues[b & 15] for b in range(256)) + \
        bytes(hues[b >> 4] << 4 | b & 15 for b in range(256))


def header(tabs, names, crcs):
    out = ["// The video player's colour tables (video.h, vid_colortab): made by",
           "// tools/a8video/mkcolortab.py (the criterion is there). Don't edit.",
           "// Palettes: NTSC %s (CRC32 %08X), PAL %s (CRC32 %08X)." % (names[0], crcs[0], names[1], crcs[1]),
           "// [the file's standard: 0 NTSC, 1 PAL][0-255]: a hue line's screen byte",
           "// (two hue nibbles) as the other standard's machine must get it;",
           "// [256-511]: a luminance line's COLBK (the tint's hue in the high nibble,",
           "// the low nibble kept). Hue by hue:"]
    for i, what in enumerate(("NTSC -> PAL", "PAL -> NTSC")):
        out.append("//   %s: %s" % (what, " ".join("%X>%X" % (h, tabs[i][h] & 15) for h in range(16))))
    out += ["#ifndef COLORTAB_H", "#define COLORTAB_H", "const uint8_t vid_colortab[2][512] = {"]
    for t in tabs:
        out.append("\t{")
        out += ["\t\t" + ",".join("0x%02X" % b for b in t[i:i + 16]) + "," for i in range(0, 512, 16)]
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
    tabs = []
    for i, what in enumerate(("NTSC -> PAL", "PAL -> NTSC")):
        hues, dist = hue_map(pals[i], pals[1 - i])
        tabs.append(table(hues))
        print(what + " (hue > hue: the mean Lab distance a luminance)")
        print("  " + "  ".join("%X>%X:%.0f" % (h, hues[h], dist[h] / 16) for h in range(16)))
    with open(a.o, "w", newline="\n") as fp:
        fp.write(header(tabs, [os.path.basename(a.ntsc), os.path.basename(a.pal)], crcs))
    print("wrote", os.path.relpath(a.o))


if __name__ == "__main__":
    main()
