# a8video: clips for the A8PicoCart Fu 9000 video player

Turns a video clip into an `.A8V` file the cart plays (copy it to the cart
over USB, pick it in the menu). The picture is APAC with a palette per
line: 75 x 96 colour pixels, each row a luminance line (GTIA mode 9,
tinted) and a hue line (mode 11, with its own brightness). The sound is 8
bits a scan line (15.7 kHz NTSC, 15.56 kHz PAL), played on POKEY's four
voices. The files it writes (format version 2) need firmware v0.3.1; the
released v0.3 plays only its own (version 1, NTSC: `video/SAMPLE.A8V`) and
refuses these with `A8V: a newer version`.

**Frames.** The file has the clip's own frames, each once, with the sound
that plays while it shows; the converter never adds or repeats a frame. A
clip at or under the standard's frame rate keeps every frame: 15 a second
stays 15 (and the file is half the size of 30's), film's 24 stays 24, 25
and 29.97 stay. A faster clip is thinned to the standard's rate, evenly by
the clip's own time: NTSC 30000/1001 (29.97), PAL 25; frame i stays when
floor(i x cap / fps) goes up, so 59.94 and 60 lose every other frame on
NTSC, 50 every other on PAL, 30.000 on NTSC one in 1,001, 30 on PAL one in
six. The cart shows each picture for as long as its sound lasts on the
machine it is in: nothing in the file is tied to a TV's fields.

**`--standard ntsc|pal`** (default ntsc) picks the colours (PAL's: a
model, or Altirra's PAL export with `--palette`), the sound's rate (a
sample a scan line of that machine, so the cart plays it one for one there)
and the frame rate cap. The cart plays either file on either machine at
the right speed and pitch (it measures the machine's line rate and fits
the sound to it); a file's colours are true on the standard it was made
for and close on the other (the cart maps the hues: `mkcolortab.py` makes
the firmware's tables, `colortab.h`, from an NTSC and a PAL palette:
`python mkcolortab.py NTSC.act PAL.act`).

**Old files.** The cart still plays the first format's files (release
v0.3: a record a TV field). `python tools/a8video/a8vupgrade.py OLD.A8V
NEW.A8V` rewrites one in the current format: the same pictures and sound,
the "same picture again" records gone (standard library only).
Design: `docs/superpowers/specs/2026-11-29-video-player-design.md`; the
file: `a8v.py`.

## The easy way: convert.ps1 / convert.sh

Run from the repo root. The first run makes a Python environment in
`tools/a8video/.venv` and installs numpy and opencv-python into it (Python 3
is the only thing you install yourself); ffmpeg, for the clip's sound, is
optional and found by itself (without it the video is silent, and the script
says how to get it).

    Windows (PowerShell):  .\tools\a8video\convert.ps1 CLIP.mp4 [-Start 5] [-End 20] [-Out NAME.A8V] [-Preview] [-Grey] [-Smooth 1] [--standard pal]
    Linux / macOS:         tools/a8video/convert.sh CLIP.mp4 [--start 5] [--end 20] [--out NAME.A8V] [--preview] [--grey] [--smooth 1] [--standard pal]
    Windows, no typing:    drag the clip onto tools\a8video\convert.bat

The file is named after the clip (capitals, letters and digits, at most 27
characters, so the cart's menu shows it whole: `My Clip (v2).mp4` becomes
`MY CLIP V2.A8V`) and written to the folder you ran it in; copy it to the
cart's drive (A8-PICOCART) and eject the drive. Any other option goes to
a8video.py as it is (`--standard`, `--audio`, `--palette`, `--ffmpeg`).
Windows needs `winget install Gyan.FFmpeg` for sound; Linux `apt install
ffmpeg` (and `python3-venv`); macOS `brew install ffmpeg`.

Or run the converter itself (needs Python 3 with numpy and opencv-python):

    python tools/a8video/a8video.py CLIP.mp4 -o CLIP.A8V --preview

- `--preview`: `CLIP-preview.avi` (what an Atari of the file's standard
  shows, raw scan lines, a picture a field: 59.92 a second NTSC, 49.86
  PAL), `-preview.wav` (what it plays), `-preview.png` (three pictures, the
  source beside the Atari's).
- `--start S --end S`: a part of the clip (seconds).
- `--smooth N` (default 1): how hard a row is held to the tint and
  brightness of the rows around it. Each row picks its own, and where two
  close colours tie a row would pick one and its neighbour the other, which
  showed as thin horizontal streaks on flat colours (cartoons, skies). With
  smoothing the 96 choices are made together (a Viterbi search: each row's
  error plus N times the step in tint and brightness from the row above):
  about half the jumps at 1 for the same error. 3 is flatter still, with
  slightly washed colours; 0 is the old behaviour.
- `--grey`: black and white. Every hue line is neutral, so the picture is
  pure luminance (16 levels a pixel, finer than the colour modes' mix) and
  converts about 10 times faster. Best for dark or low-colour clips.
- `--audio SOUND.wav`: the sound from a WAV file instead of the clip.
- `--palette ALTIRRA.pal`: Altirra's palette of the file's standard
  (export it from its colour settings, 768 bytes) instead of the built-in
  model.
- `--ffmpeg PATH`: where ffmpeg is. It's needed for the clip's sound and
  found on PATH, in `$A8V_FFMPEG` or in winget's install
  (`winget install Gyan.FFmpeg`). Without it the video is silent.

Needs Python 3 with numpy and opencv-python. Conversion takes about 1-1.5
s a picture (about 20 minutes a minute of 30 fps video; a 15 fps clip half
that), less for sample.
An 8.4 s clip (25
fps) takes about 4 minutes and makes 747 KB (615 KB of picture, 132 KB of
sound); a 27.7 s clip at 30 fps (every frame a picture: 832) takes 20
minutes and makes 1,558 KB: 1-1.5 s a picture.
Black bars are cropped; the picture keeps its shape inside the 4:3 screen.

The sound clean-up comes from atari-diag-cassettes' `tools/mkhello.py`
(MIT, grimmaceil).

## The demo

`firmware/DEMO.A8V` is made by `mksample.py`, from nothing: it draws a
10 second clip (640 x 480, 25 fps: a title card with a colour sweep, a
bouncing ball, big text, a fade) with OpenCV and makes the sound (a rising
tone, a short tune, a blip at each bounce: sine waves with smooth
envelopes, no noise) with numpy, then runs a8video.py on both. It's original
work of this project; the generated demo is not bundled in the current release.

    python tools/a8video/mksample.py [-o firmware/DEMO.A8V] [--preview] [--keep DIR]

(about 6 minutes). The same OpenCV build gives the same bytes; another
build's JPEG coder may change a few picture bytes. The clip and the sound
stay in `--keep DIR` if you want them.

Tests (no clip or ffmpeg needed; about a minute):

    python -m unittest discover -s tools/a8video/tests -v

The file format (`test_a8v.py`: version 2 written and read, version 1
read, no record without a picture; and `test_a8vupgrade.py`: an old file
made new plays the same pictures and sound; both also run by
`tests/run_tests.sh`), the
palette, the colour tables (`mkcolortab.py`: the same palette both sides
moves nothing, made-up palettes get their nearest hues, grey stays grey;
the firmware's `colortab.h` is two hue maps' tables), the picture (smoothing and `--grey`, bars found, the fit keeping the shape, a flat colour
getting the best mix there is, a tint and brightness a row, colours kept
between pictures, the bytes), the sound (levels, ramps, filters, WAV
files), which frames a file gets (`test_cli.py`: every frame at or under
the standard's rate, none added at any rate, a faster clip thinned evenly,
29.97 against 30.000, 25 on PAL, each frame's sound starting at its own
time) and whole runs on small made-up clips (previews, `--start`, `--end`,
no sound, 15 to 59.94 frames a second on both standards), and a short run
of mksample.py.
