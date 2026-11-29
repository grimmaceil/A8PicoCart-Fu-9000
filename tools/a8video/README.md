# a8video: clips for the A8PicoCart Fu 9000 video player

Turns a video clip into an `.A8V` file the cart plays (copy it to the cart
over USB, pick it in the menu). The picture is APAC with a palette per
line: 75 x 96 colour pixels, each row a luminance line (GTIA mode 9,
tinted) and a hue line (mode 11, with its own brightness). The sound is 8
bits a scan line (15.7 kHz), played on POKEY's four voices. NTSC only.
Design: `docs/superpowers/specs/2026-11-29-video-player-design.md`; the
file: `a8v.py`.

    python tools/a8video/a8video.py CLIP.mp4 -o RICKROLL.A8V --preview

- `--preview`: `RICKROLL-preview.avi` (what the Atari shows, raw scan
  lines, 59.92 fps), `-preview.wav` (what it plays), `-preview.png` (three
  pictures, the source beside the Atari's).
- `--start S --end S`: a part of the clip (seconds).
- `--audio SOUND.wav`: the sound from a WAV file instead of the clip.
- `--palette ALTIRRA.pal`: Altirra's NTSC palette (export it from its
  colour settings, 768 bytes) instead of the built-in model.
- `--ffmpeg PATH`: where ffmpeg is. It's needed for the clip's sound and
  found on PATH, in `$A8V_FFMPEG` or in winget's install
  (`winget install Gyan.FFmpeg`). Without it the video is silent.

Needs Python 3 with numpy and opencv-python. The 8.4 s Rick clip takes
about 4 minutes and makes 747 KB (615 KB of picture, 132 KB of sound).
Black bars are cropped; the picture keeps its shape inside the 4:3 screen.

The sound clean-up comes from atari-diag-cassettes' `tools/mkhello.py`
(MIT, Michael Grimm).
