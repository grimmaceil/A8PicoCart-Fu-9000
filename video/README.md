# Sample video

- `SAMPLE.A8V` (md5 `d56ad89e8493b74f8b951ec45cfcf4fb`, 734 KB, 8 s): a short sample
  clip for the cart's video player (made for NTSC, in the first file format: on a PAL machine it plays with close colours, mapped by the cart). Copy it to the cart's drive with your
  games; the menu lists it and RETURN plays it (any key,
  START, SELECT, OPTION or fire goes back to the menu). Credit below.

The separate generated demo clip is no longer bundled; `SAMPLE.A8V` remains the repository's sample.
To make your own: [../tools/a8video/README.md](../tools/a8video/README.md).

## The file

Every `.A8V` file starts with 64 bytes (numbers little-endian), then its
records. There are two versions, and the cart (`video.c`, firmware v0.3.1)
plays both, NTSC or PAL, mode 1 and nothing else (the released v0.3:
version 1 NTSC files on NTSC machines only; v0.3.1's player has passed its
simulations and has not run on a real Atari yet): any other file gets a message in the menu
(`A8V: a newer version`, `A8V: bad header or record`), never a misread picture.

| Bytes | Field | Version 2 | Version 1 (release v0.3) |
|---|---|---|---|
| 0-3 | magic | `A8V1` | `A8V1` |
| 4 | version | 2 | 1 |
| 5 | TV standard | 0: NTSC, 1: PAL: whose colours the pictures have | 0: NTSC, 1: PAL |
| 6 | picture mode | 1: APAC with a palette per line | the same |
| 7 | flags | 0 | 0 |
| 8-11 | records | the clip's frames | its fields (`SAMPLE.A8V`: 504) |
| 12-15 | | the sound's rate in mHz (samples in 1,000 seconds) | pictures (`SAMPLE.A8V`: 210) |
| 16-63 | reserved | zeros | zeros |

**Version 2** is what the converter writes: the clip's own frames, each
once, in order. A record:

| Bytes | |
|---|---|
| 2 | `pic_len`: the picture's length (never 0) |
| 4 | `samples`: how many sound bytes follow the picture |
| `pic_len` | the picture: a raw deflate stream of its 7,872 bytes (192 lines of 40 screen bytes, 192 COLBKs) XORed with the picture before (the first with zeros); 8,192 bytes at most |
| `samples` | the sound that plays while the picture shows: 8 bits a sample |

The sound is the clock: a frame starts when the sound before it has
played. The file says nothing about TV fields or lines, and no frame is in
it twice. The converter keeps every frame of a clip up to the standard's
frame rate (29.97 a second NTSC, 25 PAL) and thins a faster clip to that; a
15 frames a second clip is 15 pictures a second in the file. Its sound rate
is a sample a scan line of the file's standard (15,699.759 Hz NTSC,
15,556.557 Hz PAL: 15699759 and 15556557 in the header).

**Version 1** is the format of release v0.3 (`SAMPLE.A8V` here): a chunk a
TV field of the file's standard, each a u16 picture length (0: the picture
before stays), 262 (NTSC) or 312 (PAL) sound bytes, one a scan line, then
the picture's stream. Nothing writes it any more;
`tools/a8video/a8vupgrade.py OLD.A8V NEW.A8V` rewrites one as version 2
with the same pictures and sound.

**Playing, on any kind of machine.** The 6502 player measures the machine
and tells the cart (`VID_START`'s data: bit 0 a PAL ANTIC, bit 2 an NTSC
GTIA). ANTIC makes the frame: the player waits for VCOUNT 130 and reads on
until it is neither 130 nor 131, 0 on an NTSC ANTIC (262 lines) and 132 on
a PAL one (312). GTIA says only the colours (`$D014`: `$0F` NTSC, `$01` PAL
and SECAM). Either chip can be either standard in one machine (the Altirra
Hardware Reference Manual, "Mixed PAL/NTSC systems"); a SECAM machine has
PAL's ANTIC and reports `$01`, so it plays as PAL. Core 0 builds fields of
the ANTIC's length (262 or 312 lines), the picture at scan lines 32-223 on
both. The cart plays a sound sample a scan
line and measures how long the machine's fields really take (a timestamp
at every field, averaged over 16), so it knows how many of the file's
samples go by in a line: 1 on the file's own standard (exactly 1.0 where
the machine's clock, as the Pico's crystal sees it, is within about 4 ppm
of the standard's; a sample skipped or played twice now and then further
off), 0.9% more or less on the other (a sample skipped or played twice
about every 109 lines), whatever the machine's crystal. Each picture comes in when its first
sample plays and stays until the next one's: the clip runs at its own speed
and pitch on any machine, at any frame rate, and a picture shows for a
field more or less at times. The pictures have the colours of the file's
standard. Where the GTIA is the other standard's the cart converts them as
it plays: each row's tint and brightness and each pixel's luminance and hue
go to the ones whose colour on that machine (the row's two lines mixed) is
nearest the file's on its own (a lookup, `colortab.h`, 32,896 bytes a
direction, made by `tools/a8video/mkcolortab.py` from a measured NTSC and
PAL palette). One file serves both standards. How close: measured on
`SAMPLE.A8V` (NTSC) shown on PAL, the mean Lab distance a pixel is 5.1
(12.9 not converted; 9.6 with v0.3.1's first tables, a hue map), and 4.4
for PAL pictures on NTSC: the same colours a shade off, greys still grey;
exact colours are on the file's own standard.

The converter writes the file (`tools/a8video/a8v.py`).

<details><summary>Credit for SAMPLE.A8V (spoiler)</summary>

A short excerpt of Rick Astley's "Never Gonna Give You Up" music video (1987), credited to him and the rights holders. It is included only as a short sample demonstration of the player.

</details>
