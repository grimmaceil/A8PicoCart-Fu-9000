#!/usr/bin/env python3
"""A small made-up video for the video player's tests (no clip of anyone's
in git): tests/test_video.c reads it with video.c, tests/video/vsim.c and
tests/sim/video_sim.mjs play it on a simulated Atari.

  python3 tests/video/mkclip.py STEM [pal] [fps=N[/D]] [frames=N] [packed] [grey]

Without fps: a version 1 file (release v0.3's format, written by a8v1.py
here: the converter makes none any more, the cart still plays them): 47
fields (an odd number, so the second time round each field has the other
line order) with a new picture at 25 fps's cadence (two fields, then
three). With fps: a version 2 file, written by the converter's own
tools/a8video/a8v.py: `frames` pictures (default 23), each with the sound
until the next (frame i starts at sample round(i x rate / fps), the
converter's rule), at the standard's sound rate. `pal`: the PAL standard.
`packed` (version 2): the sound as the converter writes it, levels 0-60,
four in three bytes (header flags bit 0); `grey` (version 2): header mode 2,
hi-res grey (the same made-up pictures: there every line is luminances and
its COLBK the line's own).
In both, one picture is the same as the one before (it is still a frame);
apart from that one, every picture differs from the others on every line,
and every line from its neighbours: a line's first byte is its number
(0-191), its second the picture's; its COLBK depends on both. The sound
changes from sample to sample and from picture to picture.

STEM.expect is what the Atari must get, made here and not read back from
the .A8V: u32 the sound's rate (mHz), u32 records; then for each record of
the file u8 1 if a picture comes with it, u32 its sound samples, the
samples (a byte each: 8 bits, or of a packed file the levels), and the
picture that shows while they play (7,872 bytes: 192 lines of 40 bytes,
192 COLBKs).
Standard library only (WSL's python3).
"""
import os
import random
import struct
import sys
from fractions import Fraction

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "a8video"))
import a8v                                          # noqa: E402
import a8v1                                         # noqa: E402
from consts import FIELD_LINES, MODE_APAC, MODE_GREY, PAYLOAD, RATE_MHZ, SCREEN_BYTES, SCREEN_LINES  # noqa: E402

FIELDS = 47


def picture(p):
    rnd = random.Random(p)
    out = bytearray()
    for j in range(SCREEN_LINES):
        line = [j, p] + [rnd.choice((0x00, 0x11, 0x5A, 0xF7)) for _ in range(38)]
        out += bytes(line)
    out += bytes(1 + (p * 13 + j * 7) % 255 for j in range(SCREEN_LINES))
    assert len(out) == PAYLOAD and len(out) - SCREEN_BYTES == SCREEN_LINES
    return bytes(out)


def main():
    stem = sys.argv[1]
    opt = dict(a.split("=") for a in sys.argv[2:] if "=" in a)
    std, packed, grey = (int(w in sys.argv[2:]) for w in ("pal", "packed", "grey"))
    recs = []                                       # (new picture?, sound, the picture shown)
    if "fps" in opt:
        fps, n = Fraction(opt["fps"]), int(opt.get("frames", 23))
        at = [round(i * Fraction(RATE_MHZ[std], 1000) / fps) for i in range(n + 1)]
        for p in range(n):
            sound = bytes((g * 3 + p * 53 + 17) % (61 if packed else 256) for g in range(at[p], at[p + 1]))
            recs.append((1, sound, picture(p - 1 if p == 4 else p)))     # picture 4: 3 again
        a8v.write_a8v(stem + ".A8V", [(s, pic) for _, s, pic in recs], std, mode=MODE_GREY if grey else MODE_APAC, packed=packed)
    else:
        p, shown = -1, None
        for f in range(FIELDS):
            new = f == 0 or f % 5 in (0, 2)
            if new:
                p += 1
                shown = picture(p - 1 if p == 4 else p)
            recs.append((int(new), bytes((f * 53 + k * 3 + 17) & 0xFF for k in range(FIELD_LINES[std])), shown))
        a8v1.write_v1(stem + ".A8V", [(s, pic if new else None) for new, s, pic in recs], std)
    with open(stem + ".expect", "wb") as fp:
        fp.write(struct.pack("<II", RATE_MHZ[std], len(recs)))
        for new, sound, pic in recs:
            fp.write(struct.pack("<BI", new, len(sound)) + sound + pic)


if __name__ == "__main__":
    main()
