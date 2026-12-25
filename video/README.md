# Sample video

- `SAMPLE.A8V` (md5 `afdf12e66d3ebf039e1e7c66a6a7fba7`, 668 KB, 8.4 s): a short
  sample clip for the cart's video player, in colour (mode 1).
- `SAMPLE GREY.A8V` (md5 `93f5d6a42548cfff65d333ed98217860`, 579 KB): the same clip
  in hi-res grey (mode 2), 16 greys at twice the rows.

Copy them to the cart's drive with your games; the menu lists them and RETURN
plays one (any key, START, SELECT, OPTION or fire goes back to the menu).
Credit below. Both are made for NTSC; on a PAL machine they play with close
colours, mapped by the cart. **They need firmware v0.4** (version 2
files with packed sound; its test builds from v0.3.3). v0.3 plays only version 1: its sample
is under the tag `v0.3`.

Since 2026-12-25 both are what today's converter makes of the clip: `--smooth
3` for the colour one, `--grey` for the other (before, `SAMPLE.A8V` was v0.3's
version 1 file, md5 `bb28d3b79bb0bcf68152585007c5f1d0`, its sound's ends mended).

The separate generated demo clip is no longer bundled; the two above are the repository's samples.
To make your own: [../tools/a8video/README.md](../tools/a8video/README.md).

## The file

Every `.A8V` file starts with 64 bytes (numbers little-endian), then its
records. There are two versions, and the cart (`video.c`, firmware v0.3.1)
plays both, NTSC or PAL: version 1 in mode 1, version 2 in modes 1 and 2,
its sound packed or not (the released v0.3:
version 1 NTSC files on NTSC machines only; v0.3.1's player has passed its
simulations and has not run on a real Atari yet): any other file gets a message in the menu
(`A8V: a newer version` for a version, a mode or a flag bit the firmware
doesn't know; `A8V: bad header or record`), never a misread picture. (v0.3.1
and v0.3.2 don't look at the flags and call mode 2 a bad header; neither was
released: v0.3.3 is the first that reads them.)

| Bytes | Field | Version 2 | Version 1 (release v0.3) |
|---|---|---|---|
| 0-3 | magic | `A8V1` | `A8V1` |
| 4 | version | 2 | 1 |
| 5 | TV standard | 0: NTSC, 1: PAL: whose colours the pictures have | 0: NTSC, 1: PAL |
| 6 | picture mode | 1: APAC with a palette per line; 2: hi-res grey | 1 |
| 7 | flags | bit 0: the sound is packed; bits 1-7: 0 | 0 |
| 8-11 | records | the clip's frames | its fields (v0.3's sample: 504) |
| 12-15 | | the sound's rate in mHz (samples in 1,000 seconds) | pictures (v0.3's sample: 210) |
| 16-63 | reserved | zeros | zeros |

**Version 2** is what the converter writes: the clip's own frames, each
once, in order. A record:

| Bytes | |
|---|---|
| 2 | `pic_len`: the picture's length (never 0) |
| 4 | `samples`: how many sound samples follow the picture |
| `pic_len` | the picture: a raw deflate stream of its 7,872 bytes (192 lines of 40 screen bytes, 192 COLBKs) XORed with the picture before (the first with zeros); 8,192 bytes at most |
| `samples`, or packed 3 x ceil(`samples` / 4) | the sound that plays while the picture shows |

**The sound.** The cart plays a level of 0 to 60 a scan line: POKEY's four
voices in volume-only mode, their volumes (0-15 each) added; that is all the
resolution there is. Not packed, a sample is a byte, 8 bits unsigned, played
as level (s x 60 + 127) / 255, rounded down. Packed (flags bit 0, what the
converter writes), a sample is the level itself, 6 bits, four samples in
three bytes: the three bytes as a little-endian 24-bit number have sample 0
in bits 0-5, sample 1 in bits 6-11, sample 2 in 12-17 and sample 3 in 18-23
(byte 0: sample 0 and the low 2 bits of sample 1; byte 1: sample 1's high 4
bits and sample 2's low 4; byte 2: sample 2's high 2 and sample 3). A
record's sound is whole groups: 3 x ceil(samples / 4) bytes, the spare
samples of the last group 0 and never played, so every record starts on a
byte (the cart reads a record's sound in pieces of 312 samples, 78 groups).
A packed file sounds exactly as the same sound unpacked; it is a quarter
less sound in the file (11.5 KB a second, not 15.3). A file's sound starts
and ends at the middle (level 30; 128 as a byte): the cart plays a file
round and round, and the end meets the start with no step. The cart fades
the first field up from silence when a video starts and the last down when
a key stops it.

**The picture.** 7,872 bytes: 192 lines of 40 bytes, two 4-bit pixels a byte
(the left one high), then a COLBK for each line. Mode 1, APAC: 96 rows of
two lines, line 2r row r's luminances (GTIA mode 9; its COLBK the row's
tint, hue << 4), line 2r + 1 its hues (mode 11; its COLBK the row's
brightness); the cart shows each row's two lines the other way round every
other field. Mode 2, hi-res grey (version 2 only): every line is 80
luminances in GTIA mode 9, 192 rows, its COLBK that line's tint (hue << 4,
the low nibble 0; the converter writes 0, grey); nothing is swapped between
fields. Both show the same area: 75 pixels wide from column 2 (the margins
are covered by the player).

The sound is the clock: a frame starts when the sound before it has
played. The file says nothing about TV fields or lines, and no frame is in
it twice. The converter keeps every frame of a clip up to the standard's
frame rate (29.97 a second NTSC, 25 PAL) and thins a faster clip to that; a
15 frames a second clip is 15 pictures a second in the file. Its sound rate
is a sample a scan line of the file's standard (15,699.759 Hz NTSC,
15,556.557 Hz PAL: 15699759 and 15556557 in the header), packed; `--grey`
makes mode 2.

**Version 1** is the format of release v0.3 (its `SAMPLE.A8V`): a chunk a
TV field of the file's standard, each a u16 picture length (0: the picture
before stays), 262 (NTSC) or 312 (PAL) sound bytes, one a scan line, then
the picture's stream; mode 1, no flags. Nothing writes it any more;
`tools/a8video/a8vupgrade.py OLD.A8V NEW.A8V` rewrites one as version 2
with the same pictures and sound (its bytes as they are, not packed).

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
exact colours are on the file's own standard. A mode 2 picture is converted
too: the two standards' greys aren't the same (measured palettes: NTSC's
luminance 4 is L* 21, PAL's 36), so each luminance goes to the other
standard's nearest (the same table: the entry of a grey pixel over a black
line), each line's tint to that table's tint, 0 staying 0: over the 16
levels the mean Lab distance is 9.7 not converted, 4.0 (NTSC on PAL) and 4.6
(PAL on NTSC) converted.

The converter writes the file (`tools/a8video/a8v.py`).

<details><summary>Credit for both samples (spoiler)</summary>

A short excerpt of Rick Astley's "Never Gonna Give You Up" music video (1987), credited to him and the rights holders. It is included only as a short sample demonstration of the player.

</details>
