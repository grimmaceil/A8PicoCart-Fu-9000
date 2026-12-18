"""The .A8V file (a8v.py): the header, the records, the XOR chain; version 2
written and read, version 1 (release v0.3) read. Standard library only:
tests/run_tests.sh runs this file under WSL's python3 too."""
import os
import random
import struct
import sys
import tempfile
import unittest
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "tests", "video"))
import a8v  # noqa: E402
import a8v1  # noqa: E402  (the tests' version 1 writer)

NTSC, PAL = 15699759, 15556557      # mHz: the CPU clocks / 114


def records(path):
    """(pic_len, samples, stream, sound) of each record of a version 2 file, parsed by hand."""
    with open(path, "rb") as f:
        data = f.read()
    at, out = 64, []
    while at < len(data):
        n, ns = struct.unpack_from("<HI", data, at)
        out.append((n, ns, data[at + 6:at + 6 + n], data[at + 6 + n:at + 6 + n + ns]))
        at += 6 + n + ns
    assert at == len(data)
    return out


class TestA8V(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.path = os.path.join(self.tmp.name, "T.A8V")

    def tearDown(self):
        self.tmp.cleanup()

    def test_header_layout(self):
        self.assertEqual(a8v.pack_header(60), b"A8V1" + bytes([2, 0, 1, 0]) + struct.pack("<II", 60, NTSC) + bytes(48))
        self.assertEqual(a8v.pack_header(60, 1), b"A8V1" + bytes([2, 1, 1, 0]) + struct.pack("<II", 60, PAL) + bytes(48))
        self.assertEqual(a8v.pack_header(7, 0, 15625000)[12:16], struct.pack("<I", 15625000))

    def test_rates(self):
        # a sample a scan line of the standard: the CPU clock / 114, in mHz
        self.assertEqual((NTSC, PAL), (round(1789772.5 / 114 * 1000), round(1773447.5 / 114 * 1000)))

    def test_header_reads_back(self):
        self.assertEqual(a8v.unpack_header(a8v.pack_header(70000, 1)),
                         {"version": 2, "standard": 1, "frames": 70000, "rate": PAL})

    def test_header_rejects(self):
        # what the cart's vid_parse_header refuses, no more: no records, a rate (version 1: pictures)
        # of 0, a version 2 rate of 2^25 mHz (33.5 kHz) or more
        good = a8v.pack_header(1)
        v1 = good[:4] + bytes([1]) + good[5:]
        for what, bad in (("magic", b"A8V2" + good[4:]), ("version", good[:4] + bytes([3]) + good[5:]),
                          ("version 0", good[:4] + bytes([0]) + good[5:]),
                          ("standard", good[:5] + bytes([2]) + good[6:]), ("mode", good[:6] + bytes([0]) + good[7:]),
                          ("short", good[:40]), ("no records", a8v.pack_header(0)),
                          ("rate 0", good[:12] + bytes(4) + good[16:]),
                          ("rate 2^25", a8v.pack_header(1, 0, 1 << 25)),
                          ("version 1, no records", v1[:8] + bytes(4) + v1[12:]),
                          ("version 1, no pictures", v1[:12] + bytes(4) + v1[16:])):
            with self.subTest(what), self.assertRaises(ValueError):
                a8v.unpack_header(bad)
        self.assertEqual(a8v.unpack_header(a8v.pack_header(1, 1, (1 << 25) - 1))["rate"], (1 << 25) - 1)
        self.assertEqual(a8v.unpack_header(v1[:12] + struct.pack("<I", 1 << 31) + v1[16:])["rate"], NTSC)

    def test_records_rejected(self):
        # what the cart's stream reader refuses: a file that ends in a record (cut at any byte), a
        # record with no picture or no sound, a stream over 8,192 bytes or not deflate, a picture of
        # the wrong size; version 1: a first field with no picture. Bytes after the last: left alone
        p = bytes(range(256)) * 30 + bytes(192)
        z = a8v.deflate(p)
        hdr = a8v.pack_header(2)

        def rec(z, sound):
            return struct.pack("<HI", len(z), len(sound)) + z + sound
        good = hdr + rec(z, bytes(300)) + rec(a8v.deflate(bytes(7872)), bytes([7]) * 3)
        v1 = b"A8V1" + bytes([1, 0, 1, 0]) + struct.pack("<II", 2, 1) + bytes(48)     # 2 fields, 1 picture
        cases = [("cut at %d" % n, good[:n]) for n in range(64, len(good))]
        cases += [("no picture", hdr + rec(z, bytes(300)) + rec(b"", bytes(3))),
                  ("no sound", hdr + rec(z, b"") + rec(z, bytes(3))),
                  ("stream over 8,192", hdr + rec(bytes(8193), bytes(3)) + rec(z, bytes(3))),
                  ("not deflate", hdr + rec(b"\xff" * 40, bytes(3)) + rec(z, bytes(3))),
                  ("7,871 bytes", hdr + rec(a8v.deflate(p[:-1]), bytes(3)) + rec(z, bytes(3))),
                  ("7,873 bytes", hdr + rec(a8v.deflate(p + b"x"), bytes(3)) + rec(z, bytes(3))),
                  ("version 1, first field no picture", v1 + struct.pack("<H", 0) + bytes(262)
                   + struct.pack("<H", len(z)) + bytes(262) + z)]
        for what, data in cases:
            with open(self.path, "wb") as f:
                f.write(data)
            with self.subTest(what), self.assertRaises(ValueError):
                a8v.read_a8v(self.path)
        with open(self.path, "wb") as f:
            f.write(good + b"more")
        self.assertEqual([len(s) for s, _ in a8v.read_a8v(self.path)[1]], [300, 3])

    def test_round_trip(self):
        # a record a frame: its picture and as much sound as it shows for
        p1, p2 = bytes(range(256)) * 30 + bytes(192), bytes(7872)
        frames = [(bytes([1]) * 625, p1), (bytes([2]) * 1047, p2), (bytes([3]) * 3, p1), (bytes([4]) * 70000, p1)]
        info = a8v.write_a8v(self.path, frames, 1)
        self.assertEqual(info, {"frames": 4, "samples": 71675, "bytes": os.path.getsize(self.path)})
        hdr, got = a8v.read_a8v(self.path)
        self.assertEqual(hdr, {"version": 2, "standard": 1, "frames": 4, "rate": PAL})
        self.assertEqual(got, frames)

    def test_records_by_hand(self):
        # each record: u16 pic_len, u32 samples, the picture (raw deflate of
        # it XOR the one before, the first XOR zeros), then the sound
        rnd = random.Random(2)
        p1 = bytes(rnd.getrandbits(8) for _ in range(7872))
        p2 = bytes(b ^ (i % 3 == 0) for i, b in enumerate(p1))
        snd = [bytes(rnd.getrandbits(8) for _ in range(n)) for n in (523, 524, 1)]
        a8v.write_a8v(self.path, [(snd[0], p1), (snd[1], p2), (snd[2], p2)])
        r = records(self.path)
        self.assertEqual([x[3] for x in r], snd)
        self.assertEqual([x[1] for x in r], [523, 524, 1])
        self.assertEqual(zlib.decompress(r[0][2], -15), p1)
        self.assertEqual(zlib.decompress(r[1][2], -15), bytes(x ^ y for x, y in zip(p2, p1)))
        self.assertEqual(zlib.decompress(r[2][2], -15), bytes(7872))    # the same picture again: still a picture

    def test_every_record_has_a_picture(self):
        # no "the picture stays" record: one can't be written...
        p = bytes(7872)
        for frames in ([(bytes(500), None)], [(bytes(500), p), (bytes(500), None)]):
            with self.subTest(len(frames)), self.assertRaises(ValueError):
                a8v.write_a8v(self.path, frames)
        # ...and a clip that stands still has a (small) picture in every record
        a8v.write_a8v(self.path, [(bytes(500), p)] * 5)
        self.assertTrue(all(0 < n < 64 for n, _, _, _ in records(self.path)))

    def test_lengths_checked(self):
        for frames in ([(b"", bytes(7872))], [(bytes(262), bytes(7871))],
                       [(bytes(262), bytes(7872)), (bytes(262), bytes(7873))], []):
            with self.subTest(len(frames)), self.assertRaises(ValueError):
                a8v.write_a8v(self.path, frames)

    def test_noise_fits(self):
        # the worst picture there is still fits the player's 8,192 bytes
        rnd = random.Random(1)
        p = bytes(rnd.getrandbits(8) for _ in range(7872))
        a8v.write_a8v(self.path, [(bytes(262), p)])
        self.assertLessEqual(records(self.path)[0][0], 8192)

    def test_reads_version_1(self):
        # release v0.3's file: a chunk a field (262 or 312 sound bytes), a picture or none
        p1, p2 = bytes(range(256)) * 30 + bytes(192), bytes(7872)
        for std, lines, rate in ((0, 262, NTSC), (1, 312, PAL)):
            with self.subTest(std):
                fields = [(bytes([i + 1]) * lines, p) for i, p in enumerate((p1, None, p2, None, None))]
                a8v1.write_v1(self.path, fields, std)
                with open(self.path, "rb") as f:
                    self.assertEqual(f.read(16), b"A8V1" + bytes([1, std, 1, 0]) + struct.pack("<II", 5, 2))
                hdr, got = a8v.read_a8v(self.path)
                self.assertEqual(hdr, {"version": 1, "standard": std, "frames": 5, "rate": rate})
                self.assertEqual(got, fields)


if __name__ == "__main__":
    unittest.main()
