"""The Atari's NTSC (or PAL) colours, as [hue][luminance] (16 x 16) sRGB 0-1.

The default is a model (YIQ, atari800-style: hue 1 at 303 degrees, 26.8
degrees a step); Altirra's own palette can be exported from its colour
settings (768 bytes, entry hue * 16 + luminance) and loaded instead.
"""
import math

import cv2
import numpy as np


def ntsc_model():
    p = np.zeros((16, 16, 3), np.float32)
    for hue in range(16):
        for lum in range(16):
            y = 0.05 + 0.95 * lum / 15
            if hue == 0:
                i = q = 0.0
            else:
                a = math.radians(303 + (hue - 1) * 26.8)
                i, q = 0.19 * math.cos(a), 0.19 * math.sin(a)
            p[hue, lum] = (y + .956 * i + .621 * q,
                           y - .272 * i - .647 * q,
                           y - 1.106 * i + 1.703 * q)
    return np.clip(p, 0, 1)


def pal_model():
    """PAL's: a stand-in (YUV, the 15 hues 24 degrees apart from an orange
    hue 1); Altirra's PAL export (--palette) is the truth."""
    p = np.zeros((16, 16, 3), np.float32)
    for hue in range(16):
        for lum in range(16):
            y = 0.05 + 0.95 * lum / 15
            u = v = 0.0
            if hue:
                a = math.radians(110 + (hue - 1) * 24)
                u, v = 0.2 * math.cos(a), 0.2 * math.sin(a)
            p[hue, lum] = (y + 1.140 * v, y - 0.395 * u - 0.581 * v, y + 2.032 * u)
    return np.clip(p, 0, 1)


def model(std):
    return pal_model() if std else ntsc_model()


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
