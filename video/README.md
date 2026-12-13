# Sample video

- `SAMPLE.A8V` (md5 `d56ad89e8493b74f8b951ec45cfcf4fb`, 734 KB, 8 s): a short sample
  clip for the cart's video player. Copy it to the cart's drive with your
  games; the menu lists it and RETURN plays it (NTSC Ataris; any key,
  START, SELECT, OPTION or fire goes back to the menu). Credit below.

The separate generated demo clip is no longer bundled; `SAMPLE.A8V` remains the repository's sample.
To make your own: [../tools/a8video/README.md](../tools/a8video/README.md).

## The file's header

Every `.A8V` file starts with 64 bytes (numbers little-endian). The
version is the format's: **version 1 is the format of release v0.3**, and
it changes only when the format does. The player (`video.c`,
`vid_parse_header`) plays version 1, NTSC, mode 1 and nothing else: any
other file gets a message in the menu (`A8V: a newer version`, `A8V: not
NTSC APAC`), never a misread picture.

| Bytes | Field | Value in v0.3 |
|---|---|---|
| 0-3 | magic | `A8V1` |
| 4 | version | 1 |
| 5 | TV standard | 0: NTSC |
| 6 | picture mode | 1: APAC with a palette per line |
| 7 | flags | 0 |
| 8-11 | fields (the clip's length, about 60 a second) | `SAMPLE.A8V`: 504 |
| 12-15 | pictures | `SAMPLE.A8V`: 210 |
| 16-63 | reserved | zeros |

The converter writes it (`tools/a8video/a8v.py`, `pack_header`).

<details><summary>Credit for SAMPLE.A8V (spoiler)</summary>

A short excerpt of Rick Astley's "Never Gonna Give You Up" music video (1987), credited to him and the rights holders. It is included only as a short sample demonstration of the player.

</details>
