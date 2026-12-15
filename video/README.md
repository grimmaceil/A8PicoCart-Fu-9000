# Sample video

- `SAMPLE.A8V` (md5 `d56ad89e8493b74f8b951ec45cfcf4fb`, 734 KB, 8 s): a short sample
  clip for the cart's video player (made for NTSC: on a PAL machine it plays with close colours, mapped by the cart). Copy it to the cart's drive with your
  games; the menu lists it and RETURN plays it (any key,
  START, SELECT, OPTION or fire goes back to the menu). Credit below.

The separate generated demo clip is no longer bundled; `SAMPLE.A8V` remains the repository's sample.
To make your own: [../tools/a8video/README.md](../tools/a8video/README.md).

## The file's header

Every `.A8V` file starts with 64 bytes (numbers little-endian). The
version is the format's: **version 1 is the format of release v0.3**, and
it changes only when the format does. The player (`video.c`,
`vid_parse_header`) plays version 1, NTSC or PAL, mode 1 and nothing else: any
other file gets a message in the menu (`A8V: a newer version`, `A8V: not
APAC`), never a misread picture. A file plays on either kind of machine: the
6502 player tells the cart which it is (`VID_START`'s data: VCOUNT of the
last line, 130 or 155), and core 0 builds fields of the machine's length
(262 or 312 lines, the picture's first line 32 or 56) from the file's
sound, a sample a line, as one stream across the file's own fields. The
pictures have the hues of the file's standard: for a PAL file on an NTSC
machine, or the other way round, the cart maps each hue to the machine's
nearest (a lookup, `colortab.h`, made by `tools/a8video/mkcolortab.py`), so
the colours are close; true colours are still on the file's own standard.
It plays in real time there too, at its own pitch: the two standards' scan lines differ by 0.9%, so the
cart skips a sound sample about every 109 lines (an NTSC file on a PAL machine) or plays one twice (a PAL
file on an NTSC machine), and the pictures follow the sound. A field's chunk is a u16 picture length, 262 (NTSC) or 312 (PAL)
sound bytes, then the picture's deflate stream.

| Bytes | Field | Value in v0.3 |
|---|---|---|
| 0-3 | magic | `A8V1` |
| 4 | version | 1 |
| 5 | TV standard | 0: NTSC, 1: PAL |
| 6 | picture mode | 1: APAC with a palette per line |
| 7 | flags | 0 |
| 8-11 | fields (the clip's length, about 60 a second NTSC, 50 PAL) | `SAMPLE.A8V`: 504 |
| 12-15 | pictures | `SAMPLE.A8V`: 210 |
| 16-63 | reserved | zeros |

The converter writes it (`tools/a8video/a8v.py`, `pack_header`).

<details><summary>Credit for SAMPLE.A8V (spoiler)</summary>

A short excerpt of Rick Astley's "Never Gonna Give You Up" music video (1987), credited to him and the rights holders. It is included only as a short sample demonstration of the player.

</details>
