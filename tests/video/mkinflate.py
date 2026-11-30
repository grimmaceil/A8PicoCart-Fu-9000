#!/usr/bin/env python3
"""Raw deflate streams made by zlib, for tests/test_inflate.c (the video
player's decoder, inflate.c): every block type zlib makes (stored, fixed and
dynamic Huffman), its levels and strategies, many blocks (memLevel 1), the
farthest distance zlib uses (32,506) and the longest length (258), empty
and one-byte inputs, and a picture-sized one like the converter's.

  python3 tests/video/mkinflate.py OUT.bin

OUT.bin: u32 count, then for each case: u8 name length, the name, u32 raw
length, the raw bytes, u32 stream length, the stream (little-endian).
Standard library only (WSL's python3).
"""
import random
import struct
import sys
import zlib


def words(rnd, n):
    w = ["the", "cart", "field", "line", "picture", "sound", "Atari", "deflate",
         "of", "a", "and", "scan", "block", "window", "player", "colour"]
    out = bytearray()
    while len(out) < n:
        out += rnd.choice(w).encode() + rnd.choice([b" ", b" ", b", ", b".\n"])
    return bytes(out[:n])


def inputs():
    rnd = random.Random(8)
    noise = bytes(rnd.getrandbits(8) for _ in range(40000))
    far = noise[:32600] + noise[:300] + noise[5:900]       # matches ~32K back
    long_runs = bytes(3000) + b"\x55" * 700 + bytes(range(256)) * 3
    pic = bytearray(7872)                                  # an XORed picture:
    for i in range(0, 7680, 40):                           # mostly zeros, some
        if rnd.random() < 0.3:                             # lines changed
            pic[i:i + 40] = bytes(rnd.getrandbits(4) * 17 for _ in range(40))
    for i in range(7680, 7872):
        pic[i] = rnd.choice([0, 0, 0, 0x30, 0x06])
    return [
        ("empty", b""),
        ("one", b"A"),
        ("text", words(rnd, 20000)),
        ("noise", noise[:5000]),
        ("big noise", noise + noise[:30000]),              # stored blocks of 64K+
        ("far", far),
        ("runs", long_runs),
        ("picture", bytes(pic)),
    ]


def streams():
    S = zlib
    kinds = [("l9", 9, 8, S.Z_DEFAULT_STRATEGY), ("l1", 1, 8, S.Z_DEFAULT_STRATEGY),
             ("l0", 0, 8, S.Z_DEFAULT_STRATEGY), ("m1", 9, 1, S.Z_DEFAULT_STRATEGY),
             ("filtered", 6, 8, S.Z_FILTERED), ("huffman", 6, 8, S.Z_HUFFMAN_ONLY),
             ("rle", 6, 8, S.Z_RLE), ("fixed", 9, 8, S.Z_FIXED)]
    for name, raw in inputs():
        for kname, level, mem, strategy in kinds:
            c = zlib.compressobj(level, zlib.DEFLATED, -15, mem, strategy)
            yield f"{name} {kname}", raw, c.compress(raw) + c.flush()
    # one stream of many blocks of all three types (zlib picks: stored for
    # noise, fixed for a few bytes, dynamic for text), flushed between them
    rnd = random.Random(3)
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    raw, z = b"", b""
    for i in range(12):
        part = (bytes(rnd.getrandbits(8) for _ in range(300)), words(rnd, 12), words(rnd, 900))[i % 3]
        z += c.compress(part) + c.flush(zlib.Z_FULL_FLUSH)
        raw += part
    yield "mixed blocks", raw, z + c.flush()


def main():
    cases = list(streams())
    with open(sys.argv[1], "wb") as f:
        f.write(struct.pack("<I", len(cases)))
        for name, raw, z in cases:
            assert zlib.decompress(z, -15) == raw
            f.write(bytes([len(name)]) + name.encode())
            f.write(struct.pack("<I", len(raw)) + raw + struct.pack("<I", len(z)) + z)


if __name__ == "__main__":
    main()
