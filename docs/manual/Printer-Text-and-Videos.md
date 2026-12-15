# Printer, Text and Videos

## The printer

With **PRINTER** on (the default; `p` in the menu switches it), what a disk
program prints to the printer (P:) goes to text files on the cart, **one
file per print**: `/PRINTER/TEXTFILE0001.TXT`, `TEXTFILE0002.TXT`, ... (the
next number after the highest in the folder). A new file starts with the
first print after a disk or X=Boot is started, and with any print 10 seconds
or more after the last one.

- The cart's printer works for **disk images and X=Boot**. Cartridges, XEX
  files and tapes print to the real printer port (the SIO bus).
- **With PRINTER off**, P: goes to the SIO bus: a real printer.
- The files are plain text (Windows line ends); inverse letters become
  normal, other control characters dots.
- The switch is kept through RESET and the cart's button; with Remember on,
  over power-off too.
- With the flash full, or 9999 files, the program gets a printer error.

The print files are `.TXT` files, so the menu lists them, and the text
reader shows them on the Atari.

## The text reader

![The text reader](../../images/manual/menu-reader.png)

RETURN on a `.TXT` file opens it on the Atari's screen: 23 lines of text and
a status line (the name, the line number, how far into the file, and
`Esc=Back`).

| Key / stick | What it does |
|---|---|
| cursor up, `-`, stick up | A line up |
| cursor down, `=`, stick down | A line down |
| cursor right, `*`, stick right | A page on |
| cursor left, `+`, stick left | A page back |
| `Esc` or fire | Back to the list |

Plain text (PC or Mac line ends, tabs) and ATASCII files are both read; long
lines wrap. Characters the Atari doesn't have show as an inverse dot.
`WELCOME.TXT`, `/TIMING.TXT` and `/BASIC-ROM/README.TXT` open here too.

## Videos

The cart plays short video clips with sound (`.A8V` files) on an NTSC or a
PAL Atari. RETURN on one plays it, over and over; **any key, START,
SELECT, OPTION or the fire button of either joystick** goes back to the menu
(in the same folder). RESET doesn't stop it.

- **Try it:** the repository's
  [video/SAMPLE.A8V](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/video).
- **PAL and NTSC:** a clip plays on either. Its colours are true on the
  standard it was made for (the converter's `--standard pal`); on the other
  the cart maps each colour to the machine's nearest, so they are close.
  The speed and the pitch are right on both: the cart measures the
  machine's line rate as it plays and fits the sound to it, and the
  pictures follow the sound.
- **Any frame rate:** the file has the clip's own frames, each once. A
  clip up to the standard's frame rate, 29.97 a second for NTSC and 25 for
  PAL, is kept as it is (15, film's 24, 25; a 15 frames a second clip is
  half the size of a 30); a faster one (50, 60) is thinned to that rate,
  evenly (so `--standard pal` also thins a 30 frames a second clip to 25).
  No frame is ever added. The cart shows each picture for as long as its
  sound lasts on the
  machine it is in.
- **Make your own** from any clip a PC can play (mp4, avi, mov ...) with the
  converter in [tools/a8video](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/tools/a8video)
  (Windows, Linux, macOS; Python 3 is the only thing to install). A minute of
  video takes about 20 minutes to make and 2 to 6 MB of the drive.
- **The file's header** carries its format version: 2 now, 1 for the files
  of v0.3 (`SAMPLE.A8V`), which play as before; `a8vupgrade.py` in the
  converter's folder rewrites an old file in the new format.
  A file the player can't play is refused with `A8V: a newer version` or
  `A8V: not APAC`, never shown wrong.
