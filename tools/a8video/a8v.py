"""The .A8V file: what the A8PicoCart Fu 9000 video player plays.

  header, 64 bytes (little-endian):
    "A8V1", u8 version (1), u8 standard (0: NTSC, 1: PAL), u8 mode (1: APAC
    with a palette per line), u8 flags (0), u32 fields, u32 pictures, zeros
  then one chunk a field (1/59.923 s NTSC, 1/49.86 s PAL), in order:
    u16 pic_len
    262 (NTSC) or 312 (PAL) bytes of sound: 8-bit unsigned, one a scan
    line, line 0 first
    pic_len bytes: a raw deflate stream, or nothing (0: the picture stays)

A picture is 7,872 bytes: 7,680 screen bytes (192 lines x 40, as ANTIC
shows them) and a COLBK value for each of the 192 lines. It is stored XORed
with the picture before it (the first with zeros), then deflated. Field 0
has a picture; a stream is at most 8,192 bytes.

Standard library only: the firmware's host tests use this from WSL.
"""
import struct
import zlib

from consts import (FIELD_LINES, HEADER, MAGIC, MODE_APAC, PAYLOAD, PIC_MAX,
                    VERSION)


def pack_header(fields, pictures, std=0):
    return (MAGIC + bytes([VERSION, std, MODE_APAC, 0])
            + struct.pack("<II", fields, pictures) + bytes(HEADER - 16))


def unpack_header(b):
    if len(b) < HEADER or b[:4] != MAGIC:
        raise ValueError("not an A8V file")
    if b[4] != VERSION:
        raise ValueError(f"A8V version {b[4]}, this reads {VERSION}")
    if b[5] not in FIELD_LINES or b[6] != MODE_APAC:
        raise ValueError(f"A8V standard {b[5]} mode {b[6]}: not supported")
    fields, pictures = struct.unpack_from("<II", b, 8)
    return {"fields": fields, "pictures": pictures, "standard": b[5]}


def _deflate(data):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    return c.compress(data) + c.flush()


def write_a8v(path, fields, std=0):
    """fields: (audio, payload or None) for each field, in order; std: 0 NTSC,
    1 PAL. Returns
    {'fields', 'pictures', 'bytes'}."""
    prev = bytes(PAYLOAD)
    chunks = []
    pictures = 0
    for i, (audio, payload) in enumerate(fields):
        if len(audio) != FIELD_LINES[std]:
            raise ValueError(f"field {i}: {len(audio)} sound bytes, not {FIELD_LINES[std]}")
        if payload is None:
            if i == 0:
                raise ValueError("field 0 needs a picture")
            z = b""
        else:
            if len(payload) != PAYLOAD:
                raise ValueError(f"field {i}: a picture of {len(payload)} bytes, not {PAYLOAD}")
            z = _deflate(bytes(a ^ b for a, b in zip(payload, prev)))
            if len(z) > PIC_MAX:
                raise ValueError(f"field {i}: picture stream {len(z)} bytes, over {PIC_MAX}")
            prev = bytes(payload)
            pictures += 1
        chunks.append(struct.pack("<H", len(z)) + bytes(audio) + z)
    if not chunks:
        raise ValueError("no fields")
    data = pack_header(len(chunks), pictures, std) + b"".join(chunks)
    with open(path, "wb") as f:
        f.write(data)
    return {"fields": len(chunks), "pictures": pictures, "bytes": len(data)}


def read_a8v(path):
    """(header dict, [(audio, payload or None), ...]) with the pictures plain."""
    with open(path, "rb") as f:
        data = f.read()
    hdr = unpack_header(data)
    at = HEADER
    prev = bytes(PAYLOAD)
    out = []
    for i in range(hdr["fields"]):
        (n,) = struct.unpack_from("<H", data, at)
        audio = data[at + 2:at + 2 + FIELD_LINES[hdr["standard"]]]
        at += 2 + FIELD_LINES[hdr["standard"]]
        payload = None
        if n:
            d = zlib.decompress(data[at:at + n], -15)
            payload = bytes(a ^ b for a, b in zip(d, prev))
            prev = payload
            at += n
        out.append((audio, payload))
    return hdr, out
