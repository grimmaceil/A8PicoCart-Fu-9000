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
(in the same folder). RESET on the Atari starts the clip again. **The
cart's button while a clip plays** (firmware v0.3.8 on): a click, a black
screen, and the menu comes back by itself a moment after the button is let
go (the player runs from the Atari's own memory and only reads the cart, so
the Atari keeps running while the cart restarts; before v0.3.8 it locked up
until it was switched off and on). The sound comes up from silence
when a clip starts and goes down when a key stops it; in between the clip
goes round without a pop (its sound ends at the level it starts at).

> **This is firmware v0.3.9, in the source.** The released v0.3 plays
> videos on NTSC Ataris only, and only the first file format
> (`SAMPLE.A8V`): it refuses a file from today's converter with `A8V: a
> newer version`.

- **Try it:** the repository's
  [video/SAMPLE.A8V](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/video)
  (8 seconds, made for NTSC). The copy there since 2026-12-18 goes round
  without a pop; the one of release v0.3 pops each time (its sound dropped
  to silence at the end and came back at the start).
- **PAL and NTSC:** a clip plays on either, and on a mixed machine (an
  NTSC ANTIC chip with a PAL GTIA, or the other way round): the player
  takes the TV lines from the ANTIC and the colours from the GTIA. A SECAM
  Atari plays it as PAL, in SECAM's colours; with the SECAM GTIA (the
  FGTIA) the pictures' brightness lines get 8 brightnesses of 16 (the
  Altirra Hardware Reference Manual; not tried). One file plays on
  both: its colours are exact on the standard it was made for, and on the
  other the cart converts them as it plays, picture by picture, to the
  nearest colours that machine can show (NTSC's and PAL's colours are not
  the same set). They come out close: the same colours a shade lighter,
  darker or off in tint here and there, greys still grey; side by side
  with the original you would see it, on its own hardly.
  The speed and the pitch are right on both: the cart measures how long the
  machine's TV fields take as it plays (the mean of 16; until it has
  them, a third of a second, a sound sample a TV line: under 1% off for a
  file of the other standard) and fits the sound to it, and
  the pictures follow the sound.
- **Any frame rate:** the file has the clip's own frames, each once. A
  clip up to the standard's frame rate, 29.97 a second for NTSC and 25 for
  PAL, is kept as it is (15, film's 24, 25; a 15 frames a second clip is
  smaller than a 30, but not half: the sound stays, and each picture costs
  more the further it is from the one before); a faster one (50, 60) is
  thinned to that rate,
  evenly (so a PAL file of a 30 frames a second clip has 25). No frame is
  ever added. The cart shows each picture for as long as its sound lasts on
  the machine it is in.
- **Make your own** from any clip a PC can play (mp4, avi, mov ...) with the
  converter in [tools/a8video](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/tools/a8video)
  (Windows, Linux, macOS; Python 3 is the only thing to install):
  `convert.ps1 CLIP.mp4` (Windows) or `convert.sh CLIP.mp4` makes an NTSC
  file; add `--standard pal` for a PAL Atari's colours. A minute of
  video takes 2 to 3 minutes to make and 2 to 6 MB of the drive.
- **Black and white, sharper:** `-Grey` (`--grey` on Linux and macOS) makes
  a grey clip with twice the rows of a colour one: 75 x 192 pixels in 16
  greys, every TV line a picture line of its own, where colour has 75 x 96
  (each colour row takes two lines). It is the cleanest picture the player
  has, and converts in seconds. (Before 2026-12-18 `-Grey` made a darker
  picture of 96 rows with black lines between them; that kind is gone.)
- **The file's header** carries its format version: 2 now, 1 for the files
  of v0.3 (`SAMPLE.A8V`), which play as before; `a8vupgrade.py OLD.A8V
  NEW.A8V` in the converter's folder rewrites an old file in the new format
  (the same pictures and sound). It also says which kind of picture the
  file has (colour or the sharper grey) and how its sound is stored (the
  converter now writes 6 bits a sample, all the Atari's four voices can
  play, a quarter less than the 8 before: nothing you can hear). A file
  the player can't play, a newer kind included, is refused
  with `A8V: a newer version` or `A8V: bad header or record`, never shown
  wrong.
- **Tried on a real Atari:** on an NTSC 800 and 800XL clips play (firmware
  v0.3.3 and later), the packed sound and the grey clips included; RESET
  starts the clip again, and from v0.3.8 the cart's button brings the menu
  back. **Not tried yet:** a PAL, mixed or SECAM Atari (none at hand; its
  simulations pass).
