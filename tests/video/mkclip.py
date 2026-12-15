#!/usr/bin/env python3
"""A small made-up video for the video player's tests (no clip of anyone's
in git): tests/test_video.c reads it with video.c, tests/video/vsim.c plays
it on a simulated Atari.

  python3 tests/video/mkclip.py STEM [pal]

STEM.A8V is written by the converter's own tools/a8video/a8v.py: 47 fields
(an odd number, so the second time round each field has the other line
order) with a new picture at 25 fps's cadence (two fields, then three), one
of them the same as the one before. Apart from that one, every picture
differs from the others on every line, and every line from its
neighbours: a line's first byte is its number (0-191), its second the
picture's; its COLBK depends on both. The sound changes from line to line
and from field to field.

STEM.expect is what the Atari must get, made here and not read back from
the .A8V: for each field, u8 1 if it starts a new picture, its 262 sound
bytes (262 NTSC, 312 PAL: `pal` makes the PAL clip), then its picture
(7,872 bytes: 192 lines of 40 bytes, 192 COLBKs).
Standard library only (WSL's python3).
"""
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "a8video"))
import a8v                                          # noqa: E402
from consts import FIELD_LINES, PAYLOAD, SCREEN_BYTES, SCREEN_LINES  # noqa: E402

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
    std = int(len(sys.argv) > 2 and sys.argv[2] == "pal")
    lines = FIELD_LINES[std]
    fields, expect = [], bytearray()
    p, shown = -1, None
    for f in range(FIELDS):
        new = f == 0 or f % 5 in (0, 2)
        if new:
            p += 1
            shown = picture(p - 1 if p == 4 else p)     # picture 4: 3 again
        audio = bytes((f * 53 + k * 3 + 17) & 0xFF for k in range(lines))
        fields.append((audio, shown if new else None))
        expect += bytes([new]) + audio + shown
    a8v.write_a8v(stem + ".A8V", fields, std)
    with open(stem + ".expect", "wb") as fp:
        fp.write(expect)


if __name__ == "__main__":
    main()
