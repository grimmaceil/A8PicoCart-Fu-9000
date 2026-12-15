# a8video: clips for the A8PicoCart Fu 9000 video player

Turns a video clip into an `.A8V` file the cart plays (copy it to the cart
over USB, pick it in the menu). The picture is APAC with a palette per
line: 75 x 96 colour pixels, each row a luminance line (GTIA mode 9,
tinted) and a hue line (mode 11, with its own brightness). The sound is 8
bits a scan line (15.7 kHz NTSC, 15.56 kHz PAL), played on POKEY's four
voices. `--standard pal` makes a PAL file (312-line fields, 49.86 a
second, PAL colours: a model, or Altirra's PAL export with `--palette`);
the player plays either on either machine; a file's colours are true on
the standard it was made for and close on the other (the cart maps the
hues: `mkcolortab.py` makes the firmware's tables, `colortab.h`, from an
NTSC and a PAL palette: `python mkcolortab.py NTSC.act PAL.act`).
Design: `docs/superpowers/specs/2026-11-29-video-player-design.md`; the
file: `a8v.py`.

## The easy way: convert.ps1 / convert.sh

Run from the repo root. The first run makes a Python environment in
`tools/a8video/.venv` and installs numpy and opencv-python into it (Python 3
is the only thing you install yourself); ffmpeg, for the clip's sound, is
optional and found by itself (without it the video is silent, and the script
says how to get it).

    Windows (PowerShell):  .\tools\a8video\convert.ps1 CLIP.mp4 [-Start 5] [-End 20] [-Out NAME.A8V] [-Preview] [-Grey] [-Smooth 1]
    Linux / macOS:         tools/a8video/convert.sh CLIP.mp4 [--start 5] [--end 20] [--out NAME.A8V] [--preview] [--grey] [--smooth 1]
    Windows, no typing:    drag the clip onto tools\a8video\convert.bat

The file is named after the clip (capitals, letters and digits, at most 27
characters, so the cart's menu shows it whole: `My Clip (v2).mp4` becomes
`MY CLIP V2.A8V`) and written to the folder you ran it in; copy it to the
cart's drive (A8-PICOCART) and eject the drive. Any other option goes to
a8video.py as it is (`--audio`, `--palette`, `--ffmpeg`).
Windows needs `winget install Gyan.FFmpeg` for sound; Linux `apt install
ffmpeg` (and `python3-venv`); macOS `brew install ffmpeg`.

Or run the converter itself (needs Python 3 with numpy and opencv-python):

    python tools/a8video/a8video.py CLIP.mp4 -o CLIP.A8V --preview

- `--preview`: `CLIP-preview.avi` (what the Atari shows, raw scan
  lines, 59.92 fps), `-preview.wav` (what it plays), `-preview.png` (three
  pictures, the source beside the Atari's).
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
- `--palette ALTIRRA.pal`: Altirra's NTSC palette (export it from its
  colour settings, 768 bytes) instead of the built-in model.
- `--ffmpeg PATH`: where ffmpeg is. It's needed for the clip's sound and
  found on PATH, in `$A8V_FFMPEG` or in winget's install
  (`winget install Gyan.FFmpeg`). Without it the video is silent.

Needs Python 3 with numpy and opencv-python. Conversion takes about 1-1.5
s a picture (about 20 minutes a minute of 30 fps video), less for sample.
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

The file format (`test_a8v.py`, also run by `tests/run_tests.sh`), the
palette, the colour tables (`mkcolortab.py`: the same palette both sides
moves nothing, made-up palettes get their nearest hues, grey stays grey;
the firmware's `colortab.h` is two hue maps' tables), the picture (smoothing and `--grey`, bars found, the fit keeping the shape, a flat colour
getting the best mix there is, a tint and brightness a row, colours kept
between pictures, the bytes), the sound (levels, ramps, filters, WAV
files) and whole runs on a small made-up clip, and a short run of mksample.py (the cadence never shows a
picture early or late, previews, `--start`, `--end`, no sound).
