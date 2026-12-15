"""The .A8V file (a8v.py): the header, the chunks, the XOR chain. Standard
library only: tests/run_tests.sh runs this file under WSL's python3 too."""
import os
import random
import struct
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import a8v  # noqa: E402


def chunks(path):
    """(pic_len, audio, stream) of each field, parsed by hand."""
    with open(path, "rb") as f:
        data = f.read()
    at, out = 64, []
    while at < len(data):
        (n,) = struct.unpack_from("<H", data, at)
        out.append((n, data[at + 2:at + 264], data[at + 264:at + 264 + n]))
        at += 264 + n
    return out


class TestA8V(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.path = os.path.join(self.tmp.name, "T.A8V")

    def tearDown(self):
        self.tmp.cleanup()

    def test_header_layout(self):
        h = a8v.pack_header(60, 25)
        self.assertEqual(h, b"A8V1" + bytes([1, 0, 1, 0]) + struct.pack("<II", 60, 25) + bytes(48))

    def test_header_reads_back(self):
        self.assertEqual(a8v.unpack_header(a8v.pack_header(70000, 3)), {"fields": 70000, "pictures": 3, "standard": 0})

    def test_header_rejects(self):
        good = a8v.pack_header(1, 1)
        for what, bad in (("magic", b"A8V2" + good[4:]), ("version", good[:4] + bytes([2]) + good[5:]),
                          ("standard", good[:5] + bytes([2]) + good[6:]), ("mode", good[:6] + bytes([0]) + good[7:]),
                          ("short", good[:40])):
            with self.subTest(what), self.assertRaises(ValueError):
                a8v.unpack_header(bad)

    def test_round_trip(self):
        p1, p2 = bytes(range(256)) * 30 + bytes(192), bytes(7872)
        a = [bytes([i]) * 262 for i in range(3)]
        info = a8v.write_a8v(self.path, [(a[0], p1), (a[1], None), (a[2], p2)])
        self.assertEqual((info["fields"], info["pictures"]), (3, 2))
        self.assertEqual(info["bytes"], os.path.getsize(self.path))
        hdr, fields = a8v.read_a8v(self.path)
        self.assertEqual(hdr, {"fields": 3, "pictures": 2, "standard": 0})
        self.assertEqual(fields, [(a[0], p1), (a[1], None), (a[2], p2)])

    def test_pal(self):
        """PAL: standard byte 1, 312 sound bytes a chunk."""
        self.assertEqual(a8v.pack_header(60, 25, 1)[5], 1)
        p1 = bytes(range(256)) * 30 + bytes(192)
        a = [bytes([i]) * 312 for i in range(2)]
        a8v.write_a8v(self.path, [(a[0], p1), (a[1], None)], 1)
        hdr, fields = a8v.read_a8v(self.path)
        self.assertEqual(hdr, {"fields": 2, "pictures": 1, "standard": 1})
        self.assertEqual(fields, [(a[0], p1), (a[1], None)])
        with self.assertRaises(ValueError):                  # NTSC's 262 in a PAL file
            a8v.write_a8v(self.path, [(bytes(262), p1)], 1)
        with self.assertRaises(ValueError):                  # and PAL's 312 in an NTSC one
            a8v.write_a8v(self.path, [(bytes(312), p1)], 0)

    def test_chunks_by_hand(self):
        # each chunk: u16 length, 262 sound bytes, raw deflate of the picture
        # XOR the one before (the first XOR zeros); 0 for "the same picture"
        rnd = random.Random(2)
        p1 = bytes(rnd.getrandbits(8) for _ in range(7872))
        p2 = bytes(b ^ (i % 3 == 0) for i, b in enumerate(p1))
        snd = [bytes(rnd.getrandbits(8) for _ in range(262)) for _ in range(3)]
        a8v.write_a8v(self.path, [(snd[0], p1), (snd[1], None), (snd[2], p2)])
        c = chunks(self.path)
        self.assertEqual([x[1] for x in c], snd)
        self.assertEqual(c[1][0], 0)
        self.assertEqual(zlib.decompress(c[0][2], -15), p1)
        self.assertEqual(zlib.decompress(c[2][2], -15), bytes(x ^ y for x, y in zip(p2, p1)))

    def test_first_field_needs_picture(self):
        with self.assertRaises(ValueError):
            a8v.write_a8v(self.path, [(bytes(262), None)])

    def test_lengths_checked(self):
        for fields in ([(bytes(261), bytes(7872))], [(bytes(263), bytes(7872))],
                       [(bytes(262), bytes(7871))], [(bytes(262), bytes(7872)), (bytes(262), bytes(7873))], []):
            with self.subTest(len(fields)), self.assertRaises(ValueError):
                a8v.write_a8v(self.path, fields)

    def test_noise_fits(self):
        # the worst picture there is still fits the player's 8,192 bytes
        rnd = random.Random(1)
        p = bytes(rnd.getrandbits(8) for _ in range(7872))
        a8v.write_a8v(self.path, [(bytes(262), p)])
        self.assertLessEqual(chunks(self.path)[0][0], 8192)


if __name__ == "__main__":
    unittest.main()
