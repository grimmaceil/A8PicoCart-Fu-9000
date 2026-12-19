"""a8vupgrade.py: a version 1 file (release v0.3) rewritten as version 2
plays the same pictures and the same sound, in order and at the same times.
Standard library only (tests/run_tests.sh runs it under WSL's python3)."""
import os
import random
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "tests", "video"))
import a8v  # noqa: E402
import a8v1  # noqa: E402
import a8vupgrade  # noqa: E402


def picture(seed):
    rnd = random.Random(seed)
    return bytes(rnd.choice((0, 0x11, 0x5A)) for _ in range(7872))


class TestUpgrade(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.old = os.path.join(self.tmp.name, "OLD.A8V")
        self.new = os.path.join(self.tmp.name, "NEW.A8V")

    def tearDown(self):
        self.tmp.cleanup()

    def make(self, std, n=40):
        """a made-up version 1 clip: a picture every 2 or 3 fields (25 fps's
        cadence), one of them the same as the one before, one held 300
        fields (longer than 65,535 samples)"""
        lines = (262, 312)[std]
        rnd = random.Random(std)
        fields, p = [], 0
        for f in range(n):
            new = f == 0 or f % 5 in (0, 2)
            p += new
            fields.append((bytes(rnd.getrandbits(8) for _ in range(lines)), picture(3 if p == 4 else p) if new else None))
        fields += [(bytes([f & 255]) * lines, picture(99) if f == 0 else None) for f in range(300)]
        a8v1.write_v1(self.old, fields, std)
        return fields

    def test_same_pictures_and_sound(self):
        for std in (0, 1):
            with self.subTest(std):
                fields = self.make(std)
                info = a8vupgrade.upgrade(self.old, self.new)
                h1, old = a8v.read_a8v(self.old)
                h2, new = a8v.read_a8v(self.new)
                self.assertEqual((h1["version"], h2["version"], h2["mode"], h2["packed"]), (1, 2, 1, False))    # (the sound's bytes as they are)
                self.assertEqual((h2["standard"], h2["rate"]), (h1["standard"], h1["rate"]))
                # the pictures, in order, each once; every record has one
                self.assertEqual([p for _, p in new], [p for _, p in old if p is not None])
                self.assertEqual(h2["frames"], sum(p is not None for _, p in fields))
                # the sound: the same bytes
                self.assertEqual(b"".join(s for s, _ in new), b"".join(s for s, _ in old))
                self.assertEqual(info["samples"], len(fields) * (262, 312)[std])
                # each picture starts at the sample its field started at
                at, starts = 0, []
                for s, _ in new:
                    starts.append(at)
                    at += len(s)
                self.assertEqual(starts, [f * (262, 312)[std] for f, (_, p) in enumerate(old) if p is not None])
                self.assertGreater(max(len(s) for s, _ in new), 65535)

    def test_no_empty_records(self):
        self.make(0)
        a8vupgrade.upgrade(self.old, self.new)
        with open(self.new, "rb") as f:
            data = f.read()
        at, n = 64, 0
        while at < len(data):
            z, ns = struct.unpack_from("<HI", data, at)
            self.assertGreater(z, 0)
            self.assertGreater(ns, 0)
            at += 6 + z + ns
            n += 1
        self.assertEqual((at, n), (len(data), struct.unpack_from("<I", data, 8)[0]))
        self.assertLess(len(data), os.path.getsize(self.old))      # (the 2-byte chunks are gone)

    def test_only_version_1(self):
        a8v.write_a8v(self.old, [(bytes(500), bytes(7872))])
        with self.assertRaises(ValueError):
            a8vupgrade.upgrade(self.old, self.new)

    def test_first_field_without_a_picture(self):
        # a file the cart refuses (video.c: a picture in version 1's first record): one line saying
        # so, not a traceback (it was an IndexError)
        z = a8v.deflate(picture(1))
        with open(self.old, "wb") as f:
            f.write(b"A8V1" + bytes([1, 0, 1, 0]) + struct.pack("<II", 2, 1) + bytes(48)
                    + struct.pack("<H", 0) + bytes(262) + struct.pack("<H", len(z)) + bytes(262) + z)
        with self.assertRaisesRegex(ValueError, "record 0"):
            a8vupgrade.upgrade(self.old, self.new)
        r = subprocess.run([sys.executable, os.path.join(HERE, "..", "a8vupgrade.py"), self.old, self.new],
                           capture_output=True, text=True)
        self.assertEqual((r.returncode, r.stdout), (1, ""))
        self.assertRegex(r.stderr, r"^.*OLD\.A8V: record 0: .*the cart refuses it\n$")
        self.assertFalse(os.path.exists(self.new))


if __name__ == "__main__":
    unittest.main()
