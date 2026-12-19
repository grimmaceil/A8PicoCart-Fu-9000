"""The Atari's colours, as [hue][luminance] (16 x 16) sRGB 0-1.

The built-in palettes are measured ones, the files beside this (768 bytes,
entry hue * 16 + luminance, R G B): ntsc.act (CRC32 EDE5DCFA) and
pal_vbxe126.act (CRC32 6006E6E6), copied from a release of grimmaceil's
MiSTer Atari800 core (mister-atari800-faults, releases/). The cart's colour
tables (colortab.h, mkcolortab.py) are made from the same two, so a file's
colours and the cart's hue map agree. --palette loads another of the same
layout (Altirra's export from its colour settings).
"""
import os

import cv2
import numpy as np

BUILTIN = (("ntsc.act", 0xEDE5DCFA), ("pal_vbxe126.act", 0x6006E6E6))  # [standard]: file, its CRC32


def builtin(std):
    return load_pal(os.path.join(os.path.dirname(os.path.abspath(__file__)), BUILTIN[std][0]))


def load_pal(path):
    with open(path, "rb") as f:
        raw = np.frombuffer(f.read(), np.uint8)
    if raw.size != 768:
        raise ValueError(f"{path}: {raw.size} bytes, a palette is 768")
    return (raw.reshape(16, 16, 3) / 255.0).astype(np.float32)


def srgb_to_linear(x):
    x = np.asarray(x, np.float32)
    return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(x):
    x = np.clip(np.asarray(x, np.float32), 0, 1)
    return np.where(x <= 0.0031308, x * 12.92, 1.055 * x ** (1 / 2.4) - 0.055)


def to_lab(rgb):
    """sRGB 0-1 (any shape ending in 3) -> CIE Lab, same shape."""
    a = np.ascontiguousarray(rgb, np.float32)
    flat = a.reshape(-1, 1, 3)
    return cv2.cvtColor(flat, cv2.COLOR_RGB2LAB).reshape(a.shape)
