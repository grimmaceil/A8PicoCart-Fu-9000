# Video converter (PC side) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `tools/a8video/`: turn a video clip into an `.A8V` file for the A8PicoCart Fu 9000 video player (APAC with a palette per line, 8-bit sound a scan line), with previews of what the Atari will show and play.

**Architecture:** Plain Python modules beside each other (as atari-diag-cassettes' `tools/mkwords.py` imports `mkhello.py`): `consts.py` (the numbers), `a8v.py` (the file format; standard library only, so the firmware's host tests can use it from WSL), `palette.py`, `apac.py` (picture), `audio.py` (sound), and the command `a8video.py`. Tests are `unittest` files in `tools/a8video/tests/`.

**Tech Stack:** Python 3.12 (Windows), numpy, opencv-python (`cv2`), standard library (`zlib`, `wave`, `struct`, `subprocess`, `unittest`); ffmpeg (an executable) only to read sound from clip files.

**Spec:** `docs/superpowers/specs/2026-11-29-video-player-design.md`

## Global Constraints

- Python 3.12 on Windows (`python`); numpy and cv2 are installed; **no pytest**: tests are `unittest`, run with `python -m unittest discover -s tools/a8video/tests -v` from the repo root.
- `a8v.py` and `consts.py` import only the standard library (WSL's `python3` runs them for the firmware's tests).
- No ffmpeg on this PC: never install anything without asking the user. Tests must not need ffmpeg (sound comes from WAV files there).
- NTSC numbers: 262 lines a field; line rate 1789772.5 / 114 = 15,699.76 Hz; field rate = line rate / 262 = 59.923 Hz.
- Picture: 96 rows x 80 pixels, the picture in columns 2-76 (75 wide), columns 0-1 and 77-79 zero. Screen line 2r = row r's luminance line (GTIA mode 9: pixel = luminance 0-15), 2r+1 = its hue line (mode 11: pixel = hue 0-15). 40 bytes a line, two pixels a byte, high nibble first. 192 lines = 7,680 bytes.
- COLBK per screen line: luminance line = tint << 4 (luminance 0); hue line = brightness, **even 0-14**, hue 0.
- Picture payload: 7,680 screen bytes + 192 COLBK bytes = 7,872 bytes.
- File: header 64 bytes: `b"A8V1"`, u8 version 1, u8 standard 0 (NTSC), u8 mode 1, u8 flags 0, u32 fields, u32 pictures, zeros; little-endian. Then a chunk a field: u16 `pic_len`; 262 sound bytes; `pic_len` bytes of raw deflate (`zlib.compressobj(9, zlib.DEFLATED, -15)`) of (payload XOR previous payload; the first XOR zeros). `pic_len` 0 = picture unchanged. Field 0 has a picture. `pic_len` <= 8,192.
- Sound: 8-bit unsigned, one sample a scan line; 0 = all voices off; the clip's sound starts at 0, ramps to 128 in 5 ms, and ends ramping from 128 to 0 in 5 ms. The Atari plays level L = round(s x 60 / 255) (0-60) on four voices.
- Cadence: field f shows picture floor(f x fps / 59.923); fields = ceil(duration x 59.923).
- The sound chain is atari-diag-cassettes' `tools/mkhello.py` (MIT, grimmaceil, this project's author): copy `lowpass`, `resample`, `envelope` with a credit line; drop its word trimming and gate.
- Clips and their outputs stay out of git (`.gitignore` has `*.mp4`, `/previews/`; add `*.A8V` and `*-preview.*`).
- Commit messages end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

- A clip with **no sound stream**, or no ffmpeg: a silent file (all sound bytes 0) and exit 0 with a warning, not a crash. (Task 5: `test_no_sound_silent`.)
- Clips **without bars, letterboxed, or portrait**: the picture is found and fitted into the 4:3 area, centred, never stretched. (Task 3: `test_find_box_*`, `test_fit_portrait`.)
- **Frame rates other than 25** (30, 29.97, 60): every source picture in the range is shown at least once when the rate is under the field rate, in order. (Task 5: `test_schedule_30fps`, `test_schedule_60fps`.)
- **Long clips**: the size is printed and a warning given above 8 MB (the cart's flash is shared with games); `--end` trims. (Task 5: `test_size_warning`, `test_end_trims`.)
- **Colour flicker** between pictures of a still scene: a row keeps its tint and brightness while they are within 5% of the best. (Task 3: `test_hysteresis_keeps`.)

---

### Task 1: The numbers and the file format

**Files:**
- Create: `tools/a8video/consts.py`, `tools/a8video/a8v.py`, `tools/a8video/tests/test_a8v.py`
- Modify: `.gitignore` (add `*.A8V`, `*-preview.*`)

**Interfaces:**
- Produces (`consts.py`): `LINES = 262`, `LINE_RATE = 1789772.5 / 114`, `FIELD_RATE = LINE_RATE / LINES`, `ROWS = 96`, `SCREEN_W = 80`, `PIC_W = 75`, `PIC_X = 2`, `SCREEN_LINES = 192`, `LINE_BYTES = 40`, `SCREEN_BYTES = 7680`, `PAYLOAD = 7872`, `PIC_MAX = 8192`, `HEADER = 64`, `MAGIC = b"A8V1"`, `VERSION = 1`, `STANDARD_NTSC = 0`, `MODE_APAC = 1`.
- Produces (`a8v.py`): `pack_header(fields: int, pictures: int) -> bytes`; `unpack_header(b: bytes) -> dict` (keys `fields`, `pictures`; raises `ValueError` on bad magic, version, standard or mode); `write_a8v(path, fields) -> dict` where `fields` is an iterable of `(audio: bytes, payload: bytes | None)` and the result has `fields`, `pictures`, `bytes`; `read_a8v(path) -> tuple[dict, list[tuple[bytes, bytes | None]]]` (payloads plain, XOR undone).

- [ ] **Step 1: Write the failing tests** (`tools/a8video/tests/test_a8v.py`; put `sys.path.insert(0, <tools/a8video>)` at the top, as every test file will)

```python
def test_header_layout(self):
    h = a8v.pack_header(60, 25)
    self.assertEqual(h, b"A8V1" + bytes([1, 0, 1, 0]) + struct.pack("<II", 60, 25) + bytes(48))

def test_header_rejects(self):
    for bad in (b"A8V2" + bytes(60), b"A8V1" + bytes([2]) + bytes(59)):
        with self.assertRaises(ValueError): a8v.unpack_header(bad)

def test_round_trip(self):
    p1, p2 = bytes(range(256)) * 30 + bytes(192), bytes(7872)   # 7,872 each
    a = [bytes([i]) * 262 for i in range(3)]
    info = a8v.write_a8v(path, [(a[0], p1), (a[1], None), (a[2], p2)])
    self.assertEqual((info["fields"], info["pictures"]), (3, 2))
    hdr, fields = a8v.read_a8v(path)
    self.assertEqual(fields, [(a[0], p1), (a[1], None), (a[2], p2)])

def test_xor_chain(self):           # chunk 3's stream inflates to p2 XOR p1
    # parse the file by hand: skip 64, then u16 len, 262, len bytes...
    self.assertEqual(zlib.decompress(z3, -15), bytes(x ^ y for x, y in zip(p2, p1)))

def test_first_field_needs_picture(self):
    with self.assertRaises(ValueError): a8v.write_a8v(path, [(bytes(262), None)])

def test_audio_length_checked(self):
    with self.assertRaises(ValueError): a8v.write_a8v(path, [(bytes(261), bytes(7872))])

def test_pic_len_limit(self):       # incompressible payloads still fit
    rnd = random.Random(1); p = bytes(rnd.getrandbits(8) for _ in range(7872))
    a8v.write_a8v(path, [(bytes(262), p)]); self.assertLessEqual(<pic_len of chunk 0>, 8192)
```

- [ ] **Step 2: Run them to see them fail**

Run: `python -m unittest discover -s tools/a8video/tests -v`
Expected: errors, `No module named 'a8v'`.

- [ ] **Step 3: Implement `consts.py` and `a8v.py`** to the format in Global Constraints. `write_a8v` also raises `ValueError` for a payload that isn't 7,872 bytes and for a stream over `PIC_MAX`.

- [ ] **Step 4: Run the tests to see them pass**

Run: `python -m unittest discover -s tools/a8video/tests -v`
Expected: 7 tests OK.

- [ ] **Step 5: Commit**

```bash
git add .gitignore tools/a8video/consts.py tools/a8video/a8v.py tools/a8video/tests/test_a8v.py
git commit -m "Video converter: the .A8V file format"
```

### Task 2: The palette

**Files:**
- Create: `tools/a8video/palette.py`, `tools/a8video/tests/test_palette.py`

**Interfaces:**
- Produces: `ntsc_model() -> np.ndarray` (shape (16, 16, 3), float32 sRGB 0-1, indexed `[hue][lum]`); `load_pal(path) -> np.ndarray` (same shape; Altirra's 768-byte export, entry `hue * 16 + lum`, divided by 255); `srgb_to_linear(x)`, `linear_to_srgb(x)` (element-wise, arrays); `to_lab(rgb) -> np.ndarray` (sRGB float in, CIE Lab out, last axis 3, via `cv2.cvtColor(..., cv2.COLOR_RGB2LAB)` on float32).

- [ ] **Step 1: Write the failing tests**

```python
def test_hue0_is_grey(self):
    p = palette.ntsc_model(); self.assertTrue(np.allclose(p[0, :, 0], p[0, :, 1]) and np.allclose(p[0, :, 1], p[0, :, 2]))
def test_luminance_rises(self):
    y = palette.to_lab(palette.ntsc_model())[..., 0]
    self.assertTrue((np.diff(y, axis=1) > 0).all())          # every hue, lum 0..15
def test_load_pal(self):
    raw = bytes((i * 3 + c) % 256 for i in range(256) for c in range(3)); write raw to f
    p = palette.load_pal(f); self.assertAlmostEqual(p[1, 2, 0], ((18 * 3) % 256) / 255, places=6)
def test_linear_round_trip(self):
    x = np.linspace(0, 1, 101); self.assertTrue(np.allclose(palette.linear_to_srgb(palette.srgb_to_linear(x)), x, atol=1e-5))
```

- [ ] **Step 2: Run to see them fail** — Run: `python -m unittest discover -s tools/a8video/tests -v` — Expected: `No module named 'palette'`.

- [ ] **Step 3: Implement `palette.py`.** The model (the previews' one): luma `y = 0.05 + 0.95 * lum / 15`; hue 0 grey; hue h >= 1 at angle `303 + (h - 1) * 26.8` degrees, chroma 0.19 as I and Q; YIQ to RGB with `r = y + .956i + .621q`, `g = y - .272i - .647q`, `b = y - 1.106i + 1.703q`, clipped to 0-1. Standard sRGB transfer functions.

- [ ] **Step 4: Run to see them pass** — Expected: the 4 new tests OK, 11 in all.

- [ ] **Step 5: Commit** — `git add tools/a8video/palette.py tools/a8video/tests/test_palette.py` / `git commit -m "Video converter: the NTSC palette (model or Altirra's export)"`

### Task 3: The picture (APAC with a palette per line)

**Files:**
- Create: `tools/a8video/apac.py`, `tools/a8video/tests/test_apac.py`

**Interfaces:**
- Consumes: `consts.*`; `palette.srgb_to_linear`, `palette.linear_to_srgb`, `palette.to_lab`.
- Produces: `find_box(frames: list[np.ndarray], thresh: float = 0.04) -> tuple[int, int, int, int]` (x0, y0, x1, y1 of the area brighter than `thresh` in the mean of the frames' luma, float RGB 0-1 frames; the whole frame if nothing is darker); `fit(frame: np.ndarray, box) -> np.ndarray` ((96, 75, 3) float RGB: the box scaled to fit a 4:3 area of 75 pixels by 96 rows, centred, black around it; `cv2.INTER_AREA` when shrinking, `cv2.INTER_CUBIC` when enlarging); `Pic = namedtuple("Pic", "lum hue tint bright")` (lum, hue: (96, 80) uint8; tint, bright: (96,) uint8); `class Apac: __init__(self, pal, keep=0.05)`, `convert(self, img96x75) -> Pic` (remembers each row's last (tint, bright)); `payload(pic: Pic) -> bytes` (7,872); `render(pic: Pic, pal) -> np.ndarray` ((192, 80, 3) sRGB: line 2r = `pal[tint[r], lum[r, x]]`, line 2r+1 = `pal[hue[r, x], bright[r]]`).

- [ ] **Step 1: Write the failing tests**

```python
def test_find_box_pillarbox(self):   # 854x480, black 84 px each side
    self.assertEqual(apac.find_box([f])[0::2], (84, 770))      # within +-2
def test_find_box_letterbox(self):   # 640x480, black 60 rows top and bottom
    self.assertEqual(apac.find_box([f])[1::2], (60, 420))      # within +-2
def test_find_box_none(self):
    self.assertEqual(apac.find_box([np.full((120, 160, 3), .5, np.float32)]), (0, 0, 160, 120))
def test_fit_portrait(self):         # 480 wide x 854 tall, all white
    o = apac.fit(f, (0, 0, 480, 854)); self.assertEqual(o.shape, (96, 75, 3))
    self.assertLess(o[:, :10].max(), .01); self.assertGreater(o[:, 35:40].min(), .9)
def test_payload_layout(self):
    p = <Pic with lum[0,0]=1, lum[0,1]=2, hue[0,0]=3, hue[0,1]=4, tint[0]=5, bright[0]=6>
    b = apac.payload(p)
    self.assertEqual((len(b), b[0], b[40], b[7680], b[7681]), (7872, 0x12, 0x34, 0x50, 0x06))
def test_margins_zero(self):
    p = apac.Apac(pal).convert(noise_img)
    for a in (p.lum, p.hue): self.assertFalse(a[:, [0, 1, 77, 78, 79]].any())
def test_bright_even(self):
    p = apac.Apac(pal).convert(noise_img); self.assertTrue((p.bright % 2 == 0).all() and p.bright.max() <= 14)
def test_grey_flat(self):            # flat 0.5 grey: what the Atari shows is close
    r = apac.render(apac.Apac(pal).convert(grey), pal)
    self.assertLess(mean_delta_e(r[:, 2:77] pairs averaged in linear light, grey), 6)
def test_red_flat(self):
    p = apac.Apac(pal).convert(red)  # (0.8, 0.1, 0.1)
    self.assertEqual(len(set(zip(p.tint, p.bright))), 1); self.assertEqual(len(set(p.hue[:, 2:77].ravel())), 1)
def test_hysteresis_keeps(self):
    a = apac.Apac(pal); p1 = a.convert(img); p2 = a.convert(np.clip(img * 1.01, 0, 1))
    self.assertGreaterEqual((p1.tint == p2.tint).mean() * (p1.bright == p2.bright).mean(), .9)
```

- [ ] **Step 2: Run to see them fail** — Expected: `No module named 'apac'`.

- [ ] **Step 3: Implement `apac.py`.** The search, per row: precompute once `MIX[t][ci][l * 16 + h]` = Lab of `linear_to_srgb((lin(pal[t, l]) + lin(pal[h, c])) / 2)` for t, l, h in 0-15 and c in 0, 2, ..., 14; the row's error for (t, c) is the sum over its 75 pixels of the smallest squared Lab distance to that (t, c)'s 256 mixes; take the best (t, c), but keep the row's previous (t, c) if its error <= best x (1 + keep); then each pixel's (l, h) is its argmin. A full 16 x 8 search is ~4 s a picture in numpy: prune (for example, a coarse pass over c in {2, 6, 10, 14} and the four tints nearest the row's mean chroma, then refine) so the whole clip converts in under 10 minutes (checked in Task 6).

- [ ] **Step 4: Run to see them pass** — Expected: 10 new tests OK.

- [ ] **Step 5: Commit** — `git commit -m "Video converter: the picture, APAC with a tint and a brightness per row"`

### Task 4: The sound

**Files:**
- Create: `tools/a8video/audio.py`, `tools/a8video/tests/test_audio.py`

**Interfaces:**
- Consumes: `consts.LINE_RATE`.
- Produces: `find_ffmpeg(explicit: str | None = None) -> str | None` (`explicit` if it is a file; else env `A8V_FFMPEG`; else `shutil.which("ffmpeg")`; `explicit == ""` means none); `load_sound(path, ffmpeg: str | None) -> tuple[np.ndarray, int] | None` (mono float64 -1..1 and its rate; `.wav` through `wave` (8- and 16-bit PCM, any channels); other files through `ffmpeg -v error -i path -vn -ac 1 -ar 44100 -f f32le -`; None if the file has no sound stream (ffmpeg's output empty); raises `RuntimeError("... ffmpeg ...")` when a non-WAV file needs ffmpeg and it is None); `clean(x, sr) -> np.ndarray`; `to_line_rate(x, sr) -> np.ndarray`; `to_8bit(y) -> np.ndarray` (uint8); `levels(s8) -> np.ndarray` (round(s x 60 / 255)); `preview_wav(s8, path)` (the levels as 16-bit 44.1 kHz, sample and hold at the line rate, as mkhello's `play`).

- [ ] **Step 1: Write the failing tests**

```python
def test_levels(self):
    self.assertEqual(audio.levels(np.array([0, 128, 255], np.uint8)).tolist(), [0, 30, 60])
def test_ramps(self):
    s = audio.to_8bit(np.zeros(20000))
    n = round(0.005 * consts.LINE_RATE)                          # 78
    self.assertEqual((s[0], s[-1], s[n + 5], s[len(s) // 2]), (0, 0, 128, 128))
    self.assertTrue((np.diff(s[:n].astype(int)) >= 0).all())
def test_sine_range(self):          # 1 kHz, 1 s at 44.1 kHz
    s = audio.to_8bit(audio.to_line_rate(audio.clean(sine, 44100), 44100))
    self.assertAlmostEqual(len(s), consts.LINE_RATE, delta=3); self.assertGreater(int(s.max()) - int(s.min()), 200)
def test_lowpass(self):             # 10 kHz is above 0.45 x 15.7 kHz: gone
    y = audio.to_line_rate(sine_10k, 44100); self.assertLess(np.abs(y[200:-200]).max(), .05)
def test_wav_load(self):            # 16-bit stereo 22050 Hz
    x, sr = audio.load_sound(wav, None); self.assertEqual((sr, x.ndim), (22050, 1))
def test_needs_ffmpeg(self):
    with self.assertRaisesRegex(RuntimeError, "ffmpeg"): audio.load_sound("clip.mp4", None)
```

- [ ] **Step 2: Run to see them fail** — Expected: `No module named 'audio'`.

- [ ] **Step 3: Implement `audio.py`.** Copy `lowpass`, `resample` and `envelope` from the atari-diag-cassettes repository's `tools/mkhello.py` with a line crediting it (MIT, grimmaceil). `clean`: mkhello's steps 1 (100 Hz high-pass), 3 (presence: `y + 0.8 * (y - lowpass(y, 1500, sr))`) and 4 without its gate (2:1 on a 10 ms envelope, at most 12 dB, i.e. gain `min(e ** -0.5, 4)` smoothed over 5 ms). `to_line_rate`: `resample(lowpass(x, 0.45 * LINE_RATE, sr), sr, LINE_RATE)`. `to_8bit`: peak-normalize, `tanh(1.3 y) / tanh(1.3)`, map -1..1 to 1..255 (`round(128 + 127 y)`), then the ramps of Global Constraints (first and last 78 samples).

- [ ] **Step 4: Run to see them pass** — Expected: 6 new tests OK.

- [ ] **Step 5: Commit** — `git commit -m "Video converter: the sound, 8 bits a scan line (mkhello's clean-up)"`

### Task 5: The command

**Files:**
- Create: `tools/a8video/a8video.py`, `tools/a8video/tests/test_cli.py`, `tools/a8video/README.md`

**Interfaces:**
- Consumes: everything above.
- Produces: `schedule(n_pictures: int, fps: float, duration: float) -> list[int]` (the picture index of each field); `size_warning(nbytes: int) -> str | None` (a message above 8 MB); `main(argv: list[str] | None = None) -> int`. Command line: `python tools/a8video/a8video.py INPUT [-o OUT] [--audio WAV] [--start S] [--end S] [--palette PAL] [--preview] [--ffmpeg PATH]`; default OUT is INPUT's stem in capitals + `.A8V` beside it. `--preview` writes `<OUT stem>-preview.avi` (MJPG, 59.923 fps, 544 x 384: each pixel 7 x 2), `-preview.wav`, `-preview.png` (three pictures: source and Atari side by side). It prints `OUT: F fields, P pictures, N KB (R KB/s)`, and `size_warning`'s message if any.

- [ ] **Step 1: Write the failing tests** (synthetic inputs made in `setUp` with `cv2.VideoWriter` (MJPG AVI, 160 x 120, moving colour bars) and `wave`)

```python
def test_schedule_25fps(self):
    s = a8video.schedule(25, 25.0, 1.0)
    self.assertEqual((len(s), s[0], s[-1]), (60, 0, 24))
    self.assertTrue(all(b - a in (0, 1) for a, b in zip(s, s[1:])))
    self.assertTrue(all(s.count(i) in (2, 3) for i in range(25)))
def test_schedule_30fps(self):
    s = a8video.schedule(30, 30.0, 1.0); self.assertEqual(sorted(set(s)), list(range(30)))
def test_schedule_60fps(self):      # faster than the fields: in order, none repeated
    s = a8video.schedule(60, 60.0, 1.0); self.assertTrue(all(b > a for a, b in zip(s, s[1:])))
def test_size_warning(self):
    self.assertIsNone(a8video.size_warning(600_000)); self.assertIn("MB", a8video.size_warning(9_000_000))
def test_end_to_end(self):          # 1 s at 25 fps, 1 s 440 Hz WAV
    self.assertEqual(a8video.main([avi, "--audio", wav, "-o", out, "--preview"]), 0)
    hdr, fields = a8v.read_a8v(out)
    self.assertEqual((hdr["fields"], hdr["pictures"]), (60, 25))
    s = a8video.schedule(25, 25.0, 1.0)
    self.assertEqual([p is not None for _, p in fields], [i == 0 or s[i] != s[i - 1] for i in range(60)])
    self.assertEqual(fields[0][0][0], 0)
    for ext in ("avi", "wav", "png"): self.assertTrue(os.path.exists(stem + "-preview." + ext))
def test_no_sound_silent(self):     # no --audio, no ffmpeg
    self.assertEqual(a8video.main([avi, "-o", out, "--ffmpeg", ""]), 0)
    self.assertFalse(any(any(a) for a, _ in a8v.read_a8v(out)[1]))
def test_end_trims(self):
    a8video.main([avi, "--audio", wav, "-o", out, "--end", "0.5"])
    self.assertEqual(a8v.read_a8v(out)[0]["fields"], 30)
```

- [ ] **Step 2: Run to see them fail** — Expected: `No module named 'a8video'`.

- [ ] **Step 3: Implement `a8video.py`.** Read frames with cv2 from `--start` to `--end` (`CAP_PROP_POS_MSEC`; fps from `CAP_PROP_FPS`, 25 if 0); `find_box` on every 10th frame; `fit` + `Apac.convert` + `payload` for each picture the schedule shows; sound from `--audio`, else the input through `load_sound` (no ffmpeg or no stream: silent, with a warning naming ffmpeg and `--audio`), trimmed to the same range, `clean` -> `to_line_rate` -> `to_8bit`, padded with 0 to fields x 262; chunk it per field; `write_a8v`. README: what it makes, the command, ffmpeg (`winget install Gyan.FFmpeg` or `--audio`), the previews, the palette option.

- [ ] **Step 4: Run all converter tests** — Run: `python -m unittest discover -s tools/a8video/tests -v` — Expected: all (34) OK.

- [ ] **Step 5: Commit** — `git commit -m "Video converter: the command, its previews and README"`

### Task 6: The clip

**Files:** none committed (the `.A8V` and previews are ignored).

- [ ] **Step 1: Ask the user** to install ffmpeg (`winget install Gyan.FFmpeg`) or to say where it is; optionally to export Altirra's NTSC palette to `tools/a8video/altirra-ntsc.pal`. Wait for the answer.

- [ ] **Step 2: Convert, timed**

Run: `Measure-Command { python tools/a8video/a8video.py vlipsy-rick-astley-rick-rolled-hElgqOJl.mp4 -o RICKROLL.A8V --preview }` (add `--palette tools/a8video/altirra-ntsc.pal` if it exists)
Expected: under 10 minutes; about 505 fields, 210 pictures, roughly 600 KB.

- [ ] **Step 3: Hand the previews to the user** (`RICKROLL-preview.avi`, `.wav`, `.png`, full paths) and ask how it looks and sounds before the firmware work uses the file.
