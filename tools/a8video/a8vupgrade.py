#!/usr/bin/env python3
"""Rewrite a version 1 .A8V (release v0.3) as version 2, losing nothing.

  python tools/a8video/a8vupgrade.py OLD.A8V NEW.A8V

The cart plays both; this is for a file you want in the current format.
Each picture of the old file becomes a record with the sound of its field
and of the fields that showed it again (their "same picture" chunks go:
version 2 has none); the sound's bytes (8 bits a sample: not packed, as the
converter's own files are) and its rate (a sample a scan line of the file's
standard) stay, so does the standard. Standard library only.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a8v                                        # noqa: E402


def upgrade(old, new):
    hdr, fields = a8v.read_a8v(old)             # (ValueError for a file the cart refuses: a first field with no picture too)
    if hdr["version"] != 1:
        raise ValueError(f"version {hdr['version']} already")
    frames = []
    for sound, payload in fields:
        if payload is None:                         # the picture stays: its sound goes on
            frames[-1][0] += sound
        else:
            frames.append([bytearray(sound), payload])
    return a8v.write_a8v(new, frames, hdr["standard"], hdr["rate"])


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    try:
        info = upgrade(sys.argv[1], sys.argv[2])
    except ValueError as e:
        sys.exit(f"{sys.argv[1]}: {e}")
    print(f"{sys.argv[2]}: {info['frames']} frames, {info['samples']} samples, {info['bytes'] // 1024} KB")
