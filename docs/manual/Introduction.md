# A8PicoCart Fu 9000

> **WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too.

A8PicoCart Fu 9000 is a cartridge for the **Atari 400, 800, XL and XE**: a
multi-cart, disk drive, cassette player, printer, video and music player in one,
on a purple Raspberry Pi Pico clone. It is a fork of Robin Edwards'
[A8PicoCart](https://github.com/robinhedwards/A8PicoCart): the same PCB,
case and Pico, with new firmware.

The fork began by making the cart run on an Atari 400 and 800. **That was just
the beginning.** Everything below works on an XL/XE too.

![The menu](../../images/manual/menu-root.png)

**The current release is v0.4.2** (27 December 2026):
[download the firmware](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/firmware)
(`a8_pico_cart-v0.4.2-b8a18492.uf2`). These pages are its manual; the same pages make
`A8PicoCart Manual.pdf` in the repository.

## What it does

- **Cartridges**: 64 cartridge types, 2K to 4 MB, on every machine; from
  v0.3.5 a CAR header is found whatever the file's name, and a dump without
  one gets a list of the types of its size to pick from
  ([Cartridges](Cartridges.md)).
- **Disks**: ATR, XFD and protected ATX images through the computer's own
  disk routine, up to four drives and a list of ten disks, BASIC on or off
  ([Disks and Tapes](Disks-and-Tapes.md)).
- **Tapes** (`.CAS`) and **programs** (`.XEX`).
- **A printer** that writes text files on the cart, a **text reader**, and
  **video clips** with sound ([Printer, Text and Videos](Printer-Text-and-Videos.md)).
- **Remember**: the cart starts what you played last at power-on.
- **The Atari 400 and 800**: the original works on the XL/XE only; this one
  runs on a 400/800 too, and gives a 32K machine 48K
  ([The Atari 400 and 800](Atari-400-and-800.md)).
- **Games of six consoles**: Atari 7800, 5200 and 2600, NES, Game Boy and Sega Master System
  ([Games of Other Consoles](Console-Games.md)).
- **Music**: the tunes of the Atari and of the other computers and consoles
  of its time, and MP3, with pictures that move to them ([Music](Music.md)).

## New in v0.4.2

- **Atari 5200 games** (tried): `.A52` files and `.CAR` files of the 5200's types, in the 5200's own colours
  ([Games of Other Consoles](Console-Games.md#atari-5200-cartridges)).
- **A 400/800 with only 16K** starts the menu at power-on (tried on an 800; before, the Memo Pad came).
- **Programs and tapes** show their screen on a machine with 16K, and with 32K when `K=48K` is off. Before, it stayed black.

## New in v0.4.1

- **The music player** (tried; no `.MP3` or `.AY` was among the files).
- **Mr. Robot** (a disk) starts without asking for RETURN (v0.4 asked).
- **No log files** any more: the seven v0.4 wrote (`/TIMING.TXT`,
  `/VIDTRACE.TXT`, `/TAPE.TXT` and four that end in `TIME.TXT`) can be deleted on USB.
- **Master System games**: hi-hats that were silent are heard.

## New in v0.4

"Tried" marks what has worked on a real Atari (an NTSC 800 and 800XL); no PAL
Atari has run it yet. In brackets the test build that had it first.

- **Cartridge files by what is in them** (v0.3.5; tried with `.BIN` and
  `.ROM` files): a CAR header counts whatever the file is called, `.BIN`
  files are listed, and a dump without a header gets a list of the types
  of its size to pick from, the cart's guess first; Remember keeps the
  type picked ([Cartridges](Cartridges.md#car-rom-and-bin-files)). From
  v0.3.9 types that run alike are one choice, under the header `Select
  ROM/BIN type`; from v0.3.10 every type its own line, a choice's lines
  highlighted together.
- **Cartridges** run inside the flash chip's limits (v0.3.32; tried: the hardest
  memory test, over an hour on each machine without an error).
- **The drive** outlives a power cut while the cart writes (v0.3.34; tried).
- **Programs (`.XEX`)** are read from the cart's flash (tried), so up to 4 MB, 128K before (v0.3.14).
- **Tapes in two parts** load, and no tape waits for its leader (v0.3.34; tried).
- **Mr. Robot** (a disk) starts right on the 800 and the 800XL (v0.3.36; tried).
- **The cart's button while a video plays** brings the menu back by itself
  (v0.3.8; tried on both machines; before it the Atari locked up until it
  was switched off and on).
- **Videos** (v0.3.3; the sound and the grey tried): the converter's sound
  in 6 bits a sample, a quarter smaller; a clip goes round without a pop;
  `-Grey` makes sharper black and white, 75 x 192 in 16 greys
  ([Printer, Text and Videos](Printer-Text-and-Videos.md#videos)).
- **A clip made for the other standard** gets closer colours: the cart
  converts the colour each row shows (v0.3.2).
- **Fire closes an error box** too, as a key does (v0.3.4).
- The `/BASIC-ROM/README.TXT` the cart writes names the 1200XL (v0.3.4).
- Any `.A8V` plays on NTSC and PAL Ataris, at the right speed and pitch on
  both: the cart measures the machine. Mixed machines (an NTSC ANTIC with a
  PAL GTIA or the other way round) play too, and SECAM ones as PAL. A file
  made for the other standard gets the machine's nearest colours.
- A new file format (version 2): the clip's own frames, each once, at the
  clip's own rate up to 29.97 a second (NTSC) or 25 (PAL). v0.3's files
  still play.
- The converter's `--standard ntsc|pal`.
- **Games of four other consoles** (tried): NES (v0.3.22), Game Boy and Atari 2600 (v0.3.23),
  Sega Master System (v0.3.29). `ESC` ends a game, `P` pauses, `S` swaps the joystick
  ports, paddles too: [Games of Other Consoles](Console-Games.md).

## New in v0.3

- One cartridge engine for every image, 2K to 4 MB, on the 400/800 and the
  XL/XE, with 30 more cartridge types than the original (64 in all).
- Bank 3 RAM under cartridges too, on a 32K 400/800.
- The USB drive no longer damages files on a much-used, nearly full drive.
  **Coming from v0.2.2, the original firmware or a build before v0.2.23,
  follow the [upgrade steps](USB-Drive-and-Firmware.md#upgrading-to-v042)**:
  the drive is made again once.
- Street Fighter II (sf2) runs right on the XL/XE.

## The pages

1. [Quick Start](Quick-Start.md)
2. [The Menu](The-Menu.md): the screen, every key, the joystick, the switches
3. [Cartridges](Cartridges.md)
4. [Disks and Tapes](Disks-and-Tapes.md)
5. [Printer, Text and Videos](Printer-Text-and-Videos.md)
6. [The Atari 400 and 800](Atari-400-and-800.md)
7. [Games of Other Consoles](Console-Games.md): their keys, what plays, credits and links
8. [Music](Music.md): the keys, the pictures, every file type
9. [USB Drive and Firmware](USB-Drive-and-Firmware.md): copying files, upgrading, flashing, diagnostics
10. [Hardware](Hardware.md)
11. [Troubleshooting](Troubleshooting.md): known issues and problem files
12. [Credits](Credits.md)
