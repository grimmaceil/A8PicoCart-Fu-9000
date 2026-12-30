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
`WELCOME.TXT` and `/BASIC-ROM/README.TXT` open here too.

## Videos

The cart plays short video clips with sound (`.A8V` files) on an NTSC or a
PAL Atari. RETURN on one plays it, over and over; **any key, START,
SELECT, OPTION or the fire button of either joystick** goes back to the menu
(in the same folder). `P` pauses, and goes on again (not in the release, v0.4.2: there it ends the clip, as any key).

- **RESET on the Atari:** the clip goes on. **The cart's button:** a click, a black
  screen, and the menu comes back by itself a moment after the button is let go.
- **Try it:** `SAMPLE.A8V` (colour) and `SAMPLE GREY.A8V` (the sharper
  grey) in the repository's
  [video folder](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/video)
  (8 seconds, made for NTSC; for v0.4 or later).
- **PAL and NTSC:** one file plays on both, at the right speed and pitch, for the cart measures
  the machine as it plays. Its colours are exact on the standard it was made for; on the
  other the cart shows the nearest colours that machine has: a shade lighter,
  darker or off in tint here and there, greys still grey. A machine with an NTSC
  ANTIC chip and a PAL GTIA, or the other way round, plays too, and a SECAM
  Atari as PAL, in SECAM's colours and with 8 brightnesses of 16.
- **Any frame rate:** the file has the clip's own frames, each once: up to 29.97 a second
  for NTSC and 25 for PAL as they are (15, film's 24); a faster clip (50, 60) is
  thinned to that rate, evenly. No frame is ever added. (A 15 frames a second clip is
  smaller than a 30, but not half: the sound stays, and each picture costs
  more the further it is from the one before.)
- **Make your own** from any clip a PC can play (mp4, avi, mov ...) with the
  converter in [tools/a8video](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/tools/a8video)
  (Windows, Linux, macOS; Python 3 is the only thing to install):
  `convert.ps1 CLIP.mp4` (Windows) or `convert.sh CLIP.mp4` makes an NTSC
  file; add `-Standard pal` (Windows) or `--standard pal` for a PAL Atari's colours. A minute of
  video takes 2 to 3 minutes to make and 2 to 6 MB of the drive.
- **Black and white, sharper:** `-Grey` (`--grey` on Linux and macOS) makes
  a grey clip with twice the rows of a colour one: 75 x 192 pixels in 16
  greys, where colour has 75 x 96. It is the cleanest picture the player
  has, and converts in seconds.
- **Old files** (v0.3's format) play as before. A file the player can't play, a newer kind included, is refused
  with `A8V: a newer version` or `A8V: bad header or record`, never shown
  wrong. The format: [video/README.md](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/video/README.md).
- **Tried on a real Atari:** an NTSC 800 and 800XL, colour and grey. **Not tried yet:** a PAL, mixed or SECAM
  Atari (none at hand; the simulations of PAL and mixed ones pass).
