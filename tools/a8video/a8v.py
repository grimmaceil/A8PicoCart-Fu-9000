"""The .A8V file: what the A8PicoCart Fu 9000 video player plays.

Version 2, what is written here: a timeline of the clip's own frames.
  header, 64 bytes (little-endian):
    "A8V1", u8 version (2), u8 standard (0: NTSC, 1: PAL: whose hues the
    pictures have), u8 mode (1: APAC with a palette per line; 2: hi-res
    grey), u8 flags (bit 0: the sound is packed; the others 0),
    u32 frames, u32 sound rate in mHz (samples in 1,000 s), zeros
  then one record a frame, in order:
    u16 pic_len, u32 samples
    pic_len bytes: the picture, a raw deflate stream (never 0: every record
    is a frame of the clip with its picture)
    the sound, `samples` samples: what plays while the picture shows.
    Not packed: a byte a sample, 8-bit unsigned; the cart plays level
    (s x 60 + 127) // 255, 0-60 (POKEY's four voices' volumes added: all
    it has, so 6 bits lose nothing). Packed: the sample is that level
    itself, four samples in three bytes: the three as a little-endian
    24-bit number, sample i of the four in its bits 6i to 6i + 5 (byte 0:
    sample 0 and the low 2 bits of sample 1; byte 1: sample 1's high 4 and
    sample 2's low 4; byte 2: sample 2's high 2 and sample 3). A record's
    sound is whole groups, 3 x ceil(samples / 4) bytes, the samples past
    its count 0 and never played: every record starts on a byte, and the
    cart reads it in pieces of 312 samples (78 groups, 234 bytes)
A frame starts when the sound before it has played: the sound is the clock,
and a file says nothing about fields or TV lines. The player shows each
picture for as long as its samples last on the machine it finds itself in.
The rate is in mHz because the rate the converter uses, a scan line of the
file's standard (the CPU clock / 114: 15,699.759 Hz NTSC, 15,556.557 PAL),
isn't a whole number of Hz; the sound comes after the picture so the player
can decode the picture and then read the sound a piece at a time as it
plays (a slow clip's record is long).

Version 1 (release v0.3; read here, written only by the tests' helper
tests/video/a8v1.py): u32 fields and u32 pictures in the header, then a
chunk a TV field of the file's standard: u16 pic_len, 262 (NTSC) or 312
(PAL) sound bytes, one a scan line, then pic_len bytes (0: the picture
stays). a8vupgrade.py rewrites one as version 2.

A picture is 7,872 bytes: 7,680 screen bytes (192 lines x 40, as ANTIC
shows them, two 4-bit pixels a byte) and a COLBK value for each of the 192
lines. It is stored XORed with the picture before it (the first with
zeros), then deflated; a stream is at most 8,192 bytes. Mode 1: line 2r is
row r's luminances (GTIA mode 9; its COLBK the row's tint, hue << 4), line
2r + 1 its hues (mode 11; its COLBK the row's brightness). Mode 2 (version
2 only): every line is 80 luminances in GTIA mode 9, its COLBK the line's
tint (hue << 4, the low nibble 0; the converter writes 0: grey).

The cart (video.c, vid_parse_header) refuses a mode or a flag bit it
doesn't know with "A8V: a newer version": version 1 has mode 1 and no
flags, version 2 modes 1 and 2 and flag bit 0.

Standard library only: the firmware's host tests use this from WSL.
"""
import struct
import zlib

from consts import (FIELD_LINES, FLAG_PACKED, HEADER, LEVELS, MAGIC, MODE_APAC,
                    PAYLOAD, PIC_MAX, RATE_MHZ, VERSION)


def pack_header(frames, std=0, rate=None, mode=MODE_APAC, packed=False):
    return (MAGIC + bytes([VERSION, std, mode, FLAG_PACKED * packed])
            + struct.pack("<II", frames, rate or RATE_MHZ[std]) + bytes(HEADER - 16))


def unpack_header(b):
    """{'version', 'standard', 'mode', 'packed', 'frames' (records), 'rate'
    (mHz)}; ValueError for what the cart's vid_parse_header (video.c)
    refuses: a mode or a flag bit its version hasn't (version 1: mode 1, no
    flags; 2: modes 1 and 2, flag bit 0), no records, a rate (version 1:
    pictures) of 0, a version 2 rate of 2^25 mHz or more"""
    if len(b) < HEADER or b[:4] != MAGIC:
        raise ValueError("not an A8V file")
    if b[4] not in (1, VERSION):
        raise ValueError(f"A8V version {b[4]}, this reads 1 and {VERSION}")
    if not 1 <= b[6] <= b[4] or b[7] >= b[4]:
        raise ValueError(f"A8V version {b[4]}, mode {b[6]}, flags {b[7]}: a newer file")
    if b[5] not in FIELD_LINES:
        raise ValueError(f"A8V standard {b[5]}: not supported")
    frames, rate = struct.unpack_from("<II", b, 8)
    if not frames or not rate or b[4] == VERSION and rate >> 25:
        raise ValueError(f"A8V {frames} records, rate {rate}: the cart refuses it")
    return {"version": b[4], "standard": b[5], "mode": b[6], "packed": bool(b[7]), "frames": frames,
            "rate": RATE_MHZ[b[5]] if b[4] == 1 else rate}


def pack_sound(levels):
    """Levels 0-60, four in three bytes (the module's text has the bits);
    whole groups, the last filled with 0."""
    v = bytes(levels) + bytes(-len(levels) % 4)
    return b"".join((v[i] | v[i + 1] << 6 | v[i + 2] << 12 | v[i + 3] << 18).to_bytes(3, "little")
                    for i in range(0, len(v), 4))


def unpack_sound(data, n):
    """The n levels of a record's packed sound."""
    w = [int.from_bytes(data[i:i + 3], "little") for i in range(0, len(data), 3)]
    return bytes(x >> s & 63 for x in w for s in (0, 6, 12, 18))[:n]


def deflate(data):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    return c.compress(data) + c.flush()


def write_a8v(path, frames, std=0, rate=None, mode=MODE_APAC, packed=False):
    """frames: (sound, picture) for each frame, in order: the picture's
    7,872 bytes and the sound that plays while it shows (bytes, at least
    one: 8-bit samples, or with packed the levels 0-60, written four in
    three bytes). std: 0 NTSC, 1 PAL; rate: the sound's, mHz (default: the
    standard's line rate); mode: the pictures' (1 APAC, 2 hi-res grey).
    Returns {'frames', 'samples', 'bytes'}."""
    prev = bytes(PAYLOAD)
    recs = []
    samples = 0
    for i, (sound, payload) in enumerate(frames):
        if payload is None or len(payload) != PAYLOAD:
            raise ValueError(f"frame {i}: no picture of {PAYLOAD} bytes")
        if not 0 < len(sound) < 1 << 32 or packed and max(sound) > LEVELS:
            raise ValueError(f"frame {i}: {len(sound)} sound samples, the highest {max(sound, default=0)}")
        z = deflate(bytes(a ^ b for a, b in zip(payload, prev)))
        if len(z) > PIC_MAX:
            raise ValueError(f"frame {i}: picture stream {len(z)} bytes, over {PIC_MAX}")
        prev = bytes(payload)
        samples += len(sound)
        recs.append(struct.pack("<HI", len(z), len(sound)) + z + (pack_sound(sound) if packed else bytes(sound)))
    if not recs:
        raise ValueError("no frames")
    data = pack_header(len(recs), std, rate, mode, packed) + b"".join(recs)
    with open(path, "wb") as f:
        f.write(data)
    return {"frames": len(recs), "samples": samples, "bytes": len(data)}


def read_a8v(path):
    """(header dict, [(sound, picture or None), ...]) with the pictures
    plain and the sound a byte a sample (a packed file's: its levels, 0-60;
    else 8 bits); None only in a version 1 file (a field that shows the
    picture before it again). ValueError for what the cart refuses (video.c:
    vid_parse_header, vid_stream_fill): a file that ends inside a record, a
    record with no sound or a picture stream over 8,192 bytes, a picture
    missing (version 2: any record; version 1: the first), a stream that
    isn't deflate or doesn't inflate to 7,872 bytes. Bytes after the last
    record are left alone, as the cart does."""
    with open(path, "rb") as f:
        data = f.read()
    hdr = unpack_header(data)
    v2 = hdr["version"] == VERSION
    at = HEADER
    prev = bytes(PAYLOAD)
    out = []
    for i in range(hdr["frames"]):
        # version 2: u16 pic_len, u32 samples, picture, sound; 1: u16 pic_len, a field's sound, picture
        n = int.from_bytes(data[at:at + 2], "little")
        ns = int.from_bytes(data[at + 2:at + 6], "little") if v2 else FIELD_LINES[hdr["standard"]]
        p = at + (6 if v2 else 2)
        at = p + n + ((ns + 3) // 4 * 3 if hdr["packed"] else ns)   # (a header cut short reads small, and still lands past the end)
        if at > len(data):
            raise ValueError(f"record {i}: the file ends in it")
        if not n and (v2 or not i) or n > PIC_MAX or not ns:
            raise ValueError(f"record {i}: a picture of {n} bytes, {ns} samples: the cart refuses it")
        z, sound = (data[p:p + n], data[p + n:at]) if v2 else (data[at - n:at], data[p:p + ns])
        if hdr["packed"]:
            sound = unpack_sound(sound, ns)
        payload = None
        if n:
            try:
                plain = zlib.decompress(z, -15)
            except zlib.error as e:
                raise ValueError(f"record {i}: {e}") from None
            if len(plain) != PAYLOAD:
                raise ValueError(f"record {i}: a picture of {len(plain)} bytes, not {PAYLOAD}")
            payload = prev = bytes(a ^ b for a, b in zip(plain, prev))
        out.append((sound, payload))
    return hdr, out
