"""Writes a version 1 .A8V (release v0.3's format), for tests only: the
converter writes version 2 and nothing else makes these any more, but the
cart must go on playing the ones there are (tools/a8video/a8v.py describes
both). Standard library only.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "a8video"))
import a8v                                          # noqa: E402
from consts import FIELD_LINES, HEADER, MAGIC, MODE_APAC, PAYLOAD  # noqa: E402


def write_v1(path, fields, std=0):
    """fields: (sound, picture or None) for each TV field of the standard
    (262 or 312 sound bytes); None: the picture before it stays."""
    prev = bytes(PAYLOAD)
    chunks, pictures = [], 0
    for i, (sound, payload) in enumerate(fields):
        if len(sound) != FIELD_LINES[std] or (payload is None and i == 0):
            raise ValueError(f"field {i}")
        z = b""
        if payload is not None:
            z = a8v.deflate(bytes(a ^ b for a, b in zip(payload, prev)))
            prev = bytes(payload)
            pictures += 1
        chunks.append(struct.pack("<H", len(z)) + bytes(sound) + z)
    with open(path, "wb") as f:
        f.write(MAGIC + bytes([1, std, MODE_APAC, 0]) + struct.pack("<II", len(chunks), pictures)
                + bytes(HEADER - 16) + b"".join(chunks))
