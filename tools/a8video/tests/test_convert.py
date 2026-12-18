"""convert.sh, convert.ps1 and convert.bat: what reaches a8video.py, in any
order (an option's value never taken for the clip: `--standard pal
CLIP.mp4` gave "pal: no such file"), and the .bat's clip in a folder below.
Each runs a copy beside a stand-in a8video.py, with
a Python environment that's there already; skipped, loudly, without bash
or PowerShell."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..")
FAKE_A8VIDEO = "import sys\nopen('args.txt', 'w').write('\\n'.join(sys.argv[1:]))\nopen(sys.argv[3], 'w').close()\n"


def skip(what, why):
    print(f"\nSKIPPED: {what}: {why}", file=sys.stderr)
    raise unittest.SkipTest(why)


class TestConvert(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.d = self.tmp.name
        open(os.path.join(self.d, "CLIP.mp4"), "w").close()

    def tearDown(self):
        self.tmp.cleanup()

    def args(self):
        with open(os.path.join(self.d, "args.txt")) as f:
            return f.read().split("\n")

    def test_sh(self):
        bash = shutil.which("bash")
        if not bash:
            skip("test_convert.test_sh", "no bash")
        shutil.copy(os.path.join(TOOL, "convert.sh"), self.d)
        os.makedirs(os.path.join(self.d, ".venv", "bin"))
        with open(os.path.join(self.d, ".venv", "bin", "python"), "w", newline="\n") as f:     # numpy and cv2 "there", no ffmpeg
            f.write('#!/bin/sh\ncase "$1" in -c) exit 0 ;; esac\nprintf "%s\\n" "$@" > args.txt\n')
        os.chmod(os.path.join(self.d, ".venv", "bin", "python"), 0o755)
        for argv, want in ((["--standard", "pal", "CLIP.mp4"], ["CLIP.A8V", "--standard", "pal"]),
                           (["--smooth", "2", "CLIP.mp4", "--preview"], ["CLIP.A8V", "--smooth", "2", "--preview"]),
                           (["-o", "X.A8V", "CLIP.mp4", "--grey"], ["X.A8V", "--grey"]),
                           (["CLIP.mp4", "--start", "1", "--standard", "pal", "--end", "2"],
                            ["CLIP.A8V", "--start", "1", "--standard", "pal", "--end", "2"])):
            with self.subTest(argv):
                r = subprocess.run([bash, "convert.sh", *argv], cwd=self.d, capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
                self.assertEqual(self.args()[1:-1], ["CLIP.mp4", "-o", *want])

    def test_ps1(self):
        ps = shutil.which("powershell")
        if not ps:
            skip("test_convert.test_ps1", "no Windows PowerShell")
        shutil.copy(os.path.join(TOOL, "convert.ps1"), self.d)
        with open(os.path.join(self.d, "a8video.py"), "w") as f:
            f.write(FAKE_A8VIDEO)
        with open(os.path.join(self.d, "audio.py"), "w") as f:                                # no ffmpeg
            f.write("def find_ffmpeg():\n    return ''\n")
        subprocess.run([sys.executable, "-m", "venv", "--without-pip", "--system-site-packages",
                        os.path.join(self.d, ".venv")], check=True)
        clip = os.path.join(self.d, "CLIP.mp4")
        for how, argv, want in (("-Command", "-Standard pal CLIP.mp4", ["CLIP.A8V", "--standard", "pal"]),
                                ("-Command", "CLIP.mp4 -Standard PAL -Grey", ["CLIP.A8V", "--grey", "--standard", "pal"]),
                                ("-Command", "CLIP.mp4 --standard pal", ["CLIP.A8V", "--standard", "pal"]),
                                ("-File", "--standard pal CLIP.mp4", ["CLIP.A8V", "--standard", "pal"])):    # (convert.bat's way)
            with self.subTest(how=how, argv=argv):
                cmd = ([ps, "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", "& .\\convert.ps1 " + argv] if how == "-Command"
                       else [ps, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "convert.ps1", *argv.split()])
                r = subprocess.run(cmd, cwd=self.d, capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
                self.assertEqual(self.args(), [clip, "-o", *want])
        # convert.bat goes to the clip's folder (the file next to it) and hands on the clip's name: a clip
        # typed in a folder below was "sub\CLIP.mp4 : no such file" there; dragged, it's the full path
        shutil.copy(os.path.join(TOOL, "convert.bat"), self.d)
        sub = os.path.join(self.d, "sub")
        os.makedirs(sub)
        os.replace(clip, os.path.join(sub, "CLIP.mp4"))
        for arg in ("sub\\CLIP.mp4", os.path.join(sub, "CLIP.mp4")):
            with self.subTest(bat=arg):
                if os.path.exists(os.path.join(sub, "args.txt")):
                    os.remove(os.path.join(sub, "args.txt"))
                r = subprocess.run(["cmd", "/c", ".\\convert.bat", arg, "-Grey"], cwd=self.d, stdin=subprocess.DEVNULL,
                                   capture_output=True, text=True)
                self.assertTrue(os.path.exists(os.path.join(sub, "args.txt")), r.stdout + r.stderr)
                with open(os.path.join(sub, "args.txt")) as f:
                    self.assertEqual(f.read().split("\n"), [os.path.join(sub, "CLIP.mp4"), "-o", "CLIP.A8V", "--grey"])


if __name__ == "__main__":
    unittest.main()
