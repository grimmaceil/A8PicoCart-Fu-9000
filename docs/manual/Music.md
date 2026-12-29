# Music

RETURN on a music file plays it, on any Atari from the 400 to the XE, NTSC or
PAL, with a picture that moves to it. The cart plays the tune and draws the
picture; the Atari shows them, and the sound comes from its own TV or monitor.

At a tune's end the file's next tune starts, where it has more than one;
after its last the next file in the folder, and after the last file the
first: a folder of tunes is a playlist.

## Keys

| Key / stick | What it does |
|---|---|
| cursor right, `*`, stick right | The folder's next tune |
| cursor left, `+`, stick left | The folder's previous tune |
| cursor up, `-`, stick up | The file's next tune, where it has more than one |
| cursor down, `=`, stick down | The file's previous tune |
| fire, SPACE, RETURN | The next picture |
| `C` | The next colours |
| `P` | Pause, and on again |
| `Esc` | Back to the menu, in the same folder |

RESET and the cart's button do what they do in a [console's game](Console-Games.md). Remember doesn't keep a tune.

## The pictures

Six, in fire's order: an **equalizer**, **flowing colour**, **flying
toasters**, a **scope** for each voice, **diamonds** after the Atari Video
Music of 1977, and one to find out for yourself.

![The pictures, the sixth left out](../../images/manual/music.png)

Seven sets of colours: Atari, rainbow, fire, ice, C64, glow and grey. They
change by themselves after 64 beats; `C` changes them at once.

Three lines under the picture say what plays: the title, the author, and the
kind of file with the tune's number and the time.

## The files

| From | Files |
|---|---|
| Atari 400 to XE | `.SAP`, and the trackers' own files: `.CMC`, `.CM3`, `.CMR`, `.CMS`, `.DMC`, `.DLT`, `.FC`, `.MPT`, `.MPD`, `.MD1`, `.MD2`, `.RMT`, `.TMC`, `.TM8`, `.TM2` |
| Commodore 64 | `.SID`, `.PSID`, `.RSID` |
| Amiga | `.MOD` (4 to 16 channels), `.NST`, `.MED`, `.MMD`, `.MMD0` to `.MMD3`, `.AHX`, `.THX`, `.HVL` |
| Atari ST | `.VGZ`, `.VGM`, `.YM` (`.SNDH`: [made into `.VGZ` on a PC first](#atari-st-tunes-sndh)) |
| Spectrum, Amstrad CPC | `.PT3`, `.AY`, `.VTX` |
| PC | `.S3M`, `.XM`, `.IT` |
| NES | `.NSF`, `.NSFE` |
| Game Boy | `.GBS` |
| Super Nintendo | `.SPC` |
| Mega Drive, Master System | `.VGM`, `.VGZ` |
| Any | `.MP3` |

- `.MED` files are played from those of MED 2.10 on. The release, v0.4.2, plays only the newer ones, which begin with `MMD`.
- An Amiga's names work too: `mod.name`, `med.name`, `ahx.name`, `thx.name`, `hvl.name`.
- A file may have up to 2 MB, an `.MP3` up to 8 MB. Over 2 MB an `.MP3` needs a drive with clusters of 2K or more:
  the drive as the cart makes it has them, one formatted on a PC may not (`Music: over 2 MB`).
- **Not played:** packed Amiga modules (PowerPacker and the like: unpack them
  on a PC first), and of the `.MED` files those of MED 2 and 3 (`Not a module`)
  and songs whose samples are files of their own (`The module is broken`). In an `.S3M` the AdLib instruments are silent.
  `.NSF` files for a cartridge with a sound chip of its own, and C64 tunes in
  BASIC. Of a tune for two or three SIDs only the first is heard. A `.PT3` for
  three chips, `.YM` files with samples (Digimix, YM Tracker), and a
  `.VGM` or `.VGZ` for two chips of a kind.
  MP2, and MP3 in the rare "free format". A Mega Drive's `.VGZ` with sampled
  drums or voices: unpack it on a PC first (it is a gzip file) and name it `.VGM`.
- An `.MD1` or `.MD2` takes its samples from the `.D15` or `.D8` of the same
  name beside it; without that file it plays without them.
- A file the cart can't play is passed over when it is the next in the folder;
  picked in the menu, it says why ([Messages](Troubleshooting.md#messages)).

Whose work the players are, with links: [Credits](Credits.md#the-music-player).

A tune with no known length plays for 3 minutes; 3 seconds of silence end one
too.

## Atari ST tunes (SNDH)

An `.SNDH` file is a program for the ST's 68000, which the cart doesn't have.
`tools/sndh2vgz` runs it once on a Windows PC and writes down what reaches the
ST's sound chip: drop `.sndh` files, or a folder of them, on `sndh2vgz.exe`,
and copy the `.vgz` files that come beside them, one for each subtune, to the
cart. How to make the program, and more: `tools/sndh2vgz/README.md`.

## The sound

As in the videos: 60 loudness levels at 15,700 a second (NTSC) or 15,557
(PAL), made from POKEY's four volume registers. Quiet tunes are made louder by
themselves. Stereo is mixed into one.
