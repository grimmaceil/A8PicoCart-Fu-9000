# sndh2vgz: Atari ST tunes for the A8PicoCart Fu 9000 music player

Turns an Atari ST tune (`.sndh`) into `.vgz` files the cart plays, one for
each subtune. An SNDH file is a 68000 program, a different one for almost
every tune, and the cart has no 68000: this program runs it once, on the PC,
and writes down what reaches the ST's sound chip, the YM2149, with the time
of every write. SID voices and the other timer effects are kept (a write is
at its place to 23 us), and so is the STE's DMA sound (as mono, in 8 bits).

## Use

Drop `.sndh` files, or a folder of them, on `sndh2vgz.exe`. Or name them:

    sndh2vgz "Magic Fly.sndh" "D:\Tunes\Mad Max"

In a folder it takes every `.sndh` and `.snd`, in the folders below too.
The `.vgz` files come beside each tune: `Rick Dangerous 01.vgz`,
`Rick Dangerous 02.vgz` ..., or without a number where there is only one.
Copy them to the cart. Windows only; there is nothing to install.

- The name is the tune's own title, or its file's name where it has none. What
  a file name can't have (`: ? / " * < > | \`) becomes `_`.
- A file that is there already stays as it is: the program says so and goes
  on. Two tunes of one title in one folder: the second is not written. Move
  the first, or give the second a folder of its own.
- Packed tunes (ICE 2.4) are unpacked. Another packer's say `not an SNDH
  tune`.
- `can't be run`: the tune's program stops with an error, never comes back,
  or is spoiled. If it is one subtune, the others are still written.
- Dropped files leave the window open until you press a key. From a command
  line or a script it never waits. The exit code is 0 when every subtune got
  its file, 1 when anything is missing: read the lines it wrote.

A tune plays for the length it names itself, or the one in the list
AtariAudio carries for the SNDH archive, or 3 minutes where neither knows. The
file ends there; it has no loop. How big it gets (39 tunes, measured):

| Kind of tune | K a minute |
|---|---|
| plain | 1.6 to 12 |
| samples mixed by the 68000 | 7 to 24, one 73 |
| SID voices | 61 to 214 |
| STE DMA sound | 200 to 714 |

A three-minute tune takes about 2 seconds.

## The file

A VGM 1.61, packed with gzip. Command `$A0` is the YM2149 at 2 MHz, `$52 $2A`
the DMA sound. `$A0 $1E bits` is our own: these voices' tones start again now
(the "sync square" effect). No chip of the family has a register `$1E`, so
other players pass over it. The tag (GD3) has the title, `Atari ST`, the
author and the year; with more than one subtune the title ends in `(2/8)`.

## Building it

    tools\sndh2vgz\build.bat

It finds Visual Studio 2022 (with "Desktop development with C++") by itself
and makes `build\sndh2vgz.exe`. All the sources are in this folder.

    python tools\sndh2vgz\test.py

builds it if a source is newer, then tries it on tunes the test makes up: every
register write and its time, a timer's writes, names, tag and lengths, 0, 1 and
99 subtunes, packed, cut and spoiled files, programs that never come back. With
`MUS_DIR` set to a folder with real tunes (`tunes/sndh/`) and what the first
Linux build made of them (`vgz/`), it compares those too, unpacked, byte for
byte but for the tag's place: 39 tunes, 104 files, half a minute on 16 cores. No tune is in the repository.

## Whose code

- `sndh2vgz.cpp`, `build.bat`, `test.py`: this project's.
- `atariaudio/`: [AtariAudio](https://github.com/arnaud-carre/AtariAudio)
  by Arnaud Carré, `c05942f`, MIT (`atariaudio/LICENSE`): the ST. Its `src`
  folder as it is, but for three places in `ym2149c.cpp`, marked
  `A8PicoCart`, that hand each register write to `sndh2vgz.cpp`. Inside it:
  - `external/Musashi/`: [Musashi](https://github.com/kstenerud/Musashi), the
    68000, by Karl Stenerud, MIT (the notice is in `m68k.h`), changed by
    Arnaud Carré. Its `readme.txt` and `history.txt` are left out.
  - `external/ice_24.*`: the ICE unpacker by Hans Wessels, public domain.
  - `external/lzh.*`: LZH by Haruhiko Okumura and Kerwin F. Medina; for YM
    files, not used here.
  - `external/timedb.inc.h`: the tunes' lengths, by Benjamin Gerard and the
    SNDH community.
- `zlib/`: [zlib](https://github.com/madler/zlib) 1.3.2 by Jean-loup Gailly
  and Mark Adler, zlib licence (in `zlib.h`): the 12 files that pack,
  unchanged.
