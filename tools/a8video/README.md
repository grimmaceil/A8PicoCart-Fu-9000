# a8video: clips for the A8PicoCart Fu 9000 video player

Turns a video clip into an `.A8V` file the cart plays (copy it to the cart
over USB, pick it in the menu). The picture is APAC with a palette per
line: 75 x 96 colour pixels, each row a luminance line (GTIA mode 9,
tinted) and a hue line (mode 11, with its own brightness); or, with
`--grey`, 16 greys at 75 x 192. The sound is a level of 0 to 60 a scan line
(15.7 kHz NTSC, 15.56 kHz PAL), what POKEY's four voices' volumes add up
to, written four levels in three bytes. The files it writes (format
version 2, the sound packed; `--grey`: mode 2) need the firmware of
v0.3.3 or later (v0.3.1 and v0.3.2, never released, play packed sound as
noise and refuse mode 2); the released v0.3 plays only its own
(version 1, NTSC) and refuses these with `A8V: a newer
version`.

**Frames.** The file has the clip's own frames, each once, with the sound
that plays while it shows; the converter never adds or repeats a frame.
Each frame goes where its own time in the clip says (its timestamp, so a
variable-rate clip, a phone's or a screen recording, keeps its timing; one
OpenCV gives none, as the last out of an MPEG-PS or AVI with B-frames,
comes a frame of the clip's nominal rate after the one before): its
record starts at that time, to the nearest sample. The clip ends at the
first frame at or after `--end`, or at the file's end where its last frame
does: that frame's time plus the step from the frame before it. A clip at
or under the standard's frame rate keeps every frame: 15 a second stays 15,
film's 24 stays 24, 25 and 29.97 stay. Half the pictures isn't half the
file: the sound is a fixed 11.5 KB a second, and a picture costs more the
further it is from the one before (it is stored as the difference). A
made-up 4 s clip at 14.99 a second made 0.60 of 29.97's picture bytes a
second and 0.81 of its file (24 KB against 29 KB a second).

A faster clip is thinned to the standard's rate, evenly by its own time:
NTSC 30000/1001 (29.97), PAL 25. The clip's time is cut in slots
of 1 / that rate, a picture at most in each, and a frame gets the first
free slot its time touches, give or take 1 ms (Matroska and WebM keep
times to the ms), or goes: 59.94 keeps every other frame on NTSC, 60 keeps
500 of 1,001, 30.000 1,000 of 1,001; 50 on PAL every other, 30 five of
six. The cart shows each picture for as long as its sound lasts on the
machine it is in: nothing in the file is tied to a TV's fields.

**`--standard ntsc|pal`** (default ntsc) picks the colours (the measured
palette of that standard, below), the sound's rate (a
sample a scan line of that machine, so the cart plays it one for one
there, to within the crystals) and the frame rate cap. The cart plays
either file on an NTSC, a PAL or a mixed machine (its ANTIC says the
lines, its GTIA the colours; a SECAM machine plays as PAL: use `pal`, its
colours are SECAM's, not tried) at the right speed and pitch (it measures
the machine's line rate and fits the sound to it); a file's colours are
true where the machine's GTIA is of the standard it was made for and close
on the other (the cart converts the colours as it plays: `mkcolortab.py` makes
the firmware's tables, `colortab.h`, from an NTSC and a PAL palette:
`python mkcolortab.py NTSC.act PAL.act`).

**The colours** are measured palettes, the two files beside the converter
(768 bytes each: 256 colours, entry hue x 16 + luminance, R G B): `ntsc.act`
(CRC32 EDE5DCFA) and `pal_vbxe126.act` (CRC32 6006E6E6), from a release of
the MiSTer Atari800 core this project tests against. The cart's hue tables
(`colortab.h`) are made from the same two. Before, the converter used
made-up palettes; PAL's had the hues running the wrong way round (its hue 4
was the real hue D), so earlier PAL files have wrong colours: convert them
again. `--palette FILE` uses another palette of the same layout instead
(Altirra's export from its colour settings, an `.act`).

**Old files.** The cart still plays the first format's files (release
v0.3: a record a TV field). `python tools/a8video/a8vupgrade.py OLD.A8V
NEW.A8V` rewrites one in the current format: the same pictures and sound,
the "same picture again" records gone (standard library only).
Design: `docs/superpowers/specs/2026-11-29-video-player-design.md`; the
file: `a8v.py`.

## The easy way: convert.ps1 / convert.sh

Run from the repo root. The first run installs numpy and opencv-python if
they're missing: on Linux and macOS into a Python environment in
`tools/a8video/.venv`, on Windows for your user (`pip --user`: COMODO's
VirusScope flags PowerShell starting a venv's own `python.exe` as a trojan;
the system Python isn't flagged). Python 3 is the only thing you install
yourself; ffmpeg, for the clip's sound, is
optional and found by itself (without it the video is silent, and the script
says how to get it).

    Windows (PowerShell):  .\tools\a8video\convert.ps1 CLIP.mp4 [-Start 5] [-End 20] [-Out NAME.A8V] [-Preview] [-Grey] [-Smooth 1] [-Standard pal]
    Linux / macOS:         tools/a8video/convert.sh CLIP.mp4 [--start 5] [--end 20] [--out NAME.A8V] [--preview] [--grey] [--smooth 1] [--standard pal]
    Windows, no typing:    drag the clip onto tools\a8video\convert.bat

The file is named after the clip (capitals, letters and digits, at most 27
characters, so the cart's menu shows it whole: `My Clip (v2).mp4` becomes
`MY CLIP V2.A8V`) and written to the folder you ran it in; copy it to the
cart's drive (A8-PICOCART) and eject the drive. Any other option goes to
a8video.py as it is (`--audio`, `--palette`, `--ffmpeg`; in PowerShell after
the clip, or it takes the option for the clip).
Windows needs `winget install Gyan.FFmpeg` for sound; Linux `apt install
ffmpeg` (and `python3-venv`); macOS `brew install ffmpeg`.

Or run the converter itself (needs Python 3 with numpy and opencv-python):

    python tools/a8video/a8video.py CLIP.mp4 -o CLIP.A8V --preview

- `--preview`: `CLIP-preview.avi` (what an Atari of the file's standard
  shows, raw scan lines, a picture a field: 59.92 a second NTSC, 49.86
  PAL), `-preview.wav` (what it plays), `-preview.png` (three pictures, the
  source beside the Atari's).
- `--start S --end S`: a part of the clip (seconds): its frames from the
  first at or after S, up to (not at) E; the picture and the sound start at
  that first frame's own time.
- `--smooth N` (default 1): how hard a row is held to the tint and
  brightness of the rows around it. Each row picks its own, and where two
  close colours tie a row would pick one and its neighbour the other, which
  showed as thin horizontal streaks on flat colours (cartoons, skies). With
  smoothing the 96 choices are made together (a Viterbi search: each row's
  error plus N times the step in tint and brightness from the row above):
  about half the jumps at 1 for the same error. 3 is flatter still, with
  slightly washed colours; 0 is the old behaviour.
- `--grey`: black and white at twice the rows: hi-res grey, the file's
  mode 2. Every one of the 192 scan lines is a picture line of its own (GTIA
  mode 9: 16 greys a pixel), 75 x 192 where colour has 75 x 96, at the
  clip's full light; each pixel is the grey nearest the clip's luma (in
  Lab, of the palette's 16). About 1 ms a picture to convert, no table.
  Sharper than colour and the cleanest picture; best for dark or low-colour
  clips. (Until 2026-12-18 `--grey` made an APAC file with every hue line
  black: 96 rows at half the clip's light with a black line between the
  rows. That is gone. Measured on the sample video's 210 pictures in grey:
  12.6 mean Lab distance from the source then, 4.6 now, most of that NTSC's
  greys being a little blue. No dithering: error diffusion measured 3%
  better seen blurred, 8% worse a pixel, 57% more picture bytes, and a
  quarter of the still pixels changing from picture to picture.) A grey file
  plays on the other standard with its greys converted (the two standards'
  luminances differ), still grey.
- `--audio SOUND.wav`: the sound from a WAV file instead of the clip.
- `--palette FILE`: another palette of the file's standard instead of the
  built-in measured one (768 bytes, entry hue x 16 + luminance: an `.act`,
  or Altirra's export from its colour settings). Its table is made on the
  first run with it.
- `--ffmpeg PATH`: where ffmpeg is. It's needed for the clip's sound and
  found on PATH, in `$A8V_FFMPEG` or in winget's install
  (`winget install Gyan.FFmpeg`). Without it the video is silent.

Needs Python 3 with numpy and opencv-python. Conversion takes 0.07 to
0.1 s a picture (2 to 3 minutes a minute of 29.97 fps video: 1,798
pictures; a 15 fps clip half that; measured 2026-12-18: a 3 s clip's 89
pictures in 6 s, 52 s before, on an idle PC; 8 s and 119 s on a busy one). The first run with a palette also makes its search table (15
to 40 s, once: a 33.5 MB file `a8video-....npy` in the temp folder, one for
NTSC and one for PAL, read from then on; delete them freely). It is plain
numpy: no compiler, no graphics card. The sound is a fixed 11.5 KB a second (11.4 PAL: 6 bits a scan line;
it was 15.3 at 8, of which the cart played 6), the pictures
what they compress to: `video/SAMPLE.A8V`, 8.4 s at 25 a second (210
pictures, `--smooth 3`), is 668 KB, 97 KB of it sound; `video/SAMPLE GREY.A8V`, the same clip with `--grey`, 579 KB.
The sound starts and ends at the middle level (its first and last 5 ms faded
in and out), so a clip goes round without a pop; the cart fades it up from
silence at the start and down at a key.
Black bars are cropped; the picture keeps its shape inside the 4:3 screen.

The sound clean-up comes from atari-diag-cassettes' `tools/mkhello.py`
(MIT, grimmaceil).

## A demo of our own

`mksample.py` makes an original demo clip from nothing: it draws 10
seconds (640 x 480, 25 fps: a title card with a colour sweep, a bouncing
ball, big text, a fade) with OpenCV and makes the sound (a rising tone, a
short tune, a blip at each bounce: sine waves with smooth envelopes, no
noise) with numpy, then runs a8video.py on both. It writes
`firmware/DEMO.A8V` unless `-o` says where; the file isn't in the
repository or the release (`video/SAMPLE.A8V` and `SAMPLE GREY.A8V` are the samples).

    python tools/a8video/mksample.py [-o DEMO.A8V] [--preview] [--keep DIR]

(250 pictures in 23 s, measured 2026-12-18). The same OpenCV build gives the same bytes;
another build's JPEG coder may change a few picture bytes. The clip and the
sound stay in `--keep DIR` if you want them.

Tests (no clip needed; about a minute, and the first run makes the NTSC
table; the few that need ffmpeg, bash or Windows PowerShell print SKIPPED
and why without them):

    python -m unittest discover -s tools/a8video/tests -v

The file format (`test_a8v.py`: version 2 written and read, its sound
packed (the bits by hand; records of 1 to 70,001 samples, the spare samples
of a last group 0) or a byte a sample, mode 2, version 1
read, no record without a picture, and refused as the cart refuses it: a
mode or a flag bit the version hasn't, a
header with no records or a rate of 0 or 2^25 mHz and over, a file cut
anywhere in a record, a record without picture or sound, a stream over
8,192 bytes, not deflate or not 7,872 bytes; and `test_a8vupgrade.py`: an
old file made new plays the same pictures and sound, one whose first field
has no picture is a one-line message; both also run by
`tests/run_tests.sh`), the
palettes (the two built-in files' CRC32, hue 0 the greys), the colour tables (`mkcolortab.py`: the same palette both sides
moves nothing, a palette with its hues turned round gets them turned back, grey stays grey;
the firmware's `colortab.h` is what the script makes from its two palettes, and the sample video's
pictures converted are within 5.6 (NTSC on PAL) and 4.8 (PAL on NTSC) mean Lab distance of themselves), the picture (smoothing, bars found, the fit keeping the shape at 96 and 192 rows, a flat colour
getting the best mix there is, a tint and brightness a row, colours kept
between pictures, a hue line's hue 0 black, the bytes; the search table: the
nearest mix on the grid's colours, near it between them, pictures as good
as the exact search's, its file made once, read after and named by the
palette; hi-res grey: white, black and a ramp's levels on both palettes, a
colour its luma's grey, a line its own level, the bytes, and the sample
video's pictures in grey: under 5 mean Lab from the source and under half
what APAC with black hue lines gave, printed), the sound (the cart's level
of every byte, both ends at the middle with the fades inside their lines and
no 0 near them, filters, WAV
files, an 8 kHz sound brought up unchanged, ffmpeg's at the clip's own
rate), which frames a file gets (`test_cli.py`, by their times, exact and
to the ms: every frame at or under the standard's rate, none added at any
rate, a faster clip thinned evenly, 29.97 against 30.000, 60, 25 on PAL,
frames at random times), whole runs on small made-up clips (previews,
`--start` between two frames: picture and sound from the frame's time,
`--end`, no sound, 15 to 59.94 frames a second on both standards, a sound
longer, as long and shorter than the pictures: the file starts and ends at
the middle level; `--grey`: a mode 2 file and its previews),
clips ffmpeg makes (variable-rate mkv and mp4, 29.97 mkv: each record at
its frame's time, the file as long as the clip; MPEG-PS, AVI and raw
clips whose last frames OpenCV gives no time), `test_convert.py` (what
convert.sh, convert.ps1 and convert.bat hand a8video.py, options before or
after the clip, the .bat's clip in a folder below), and a short run of
mksample.py.
