# A8PicoCart Fu 9000

> **WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too.

A8PicoCart Fu 9000 is a cartridge for the **Atari 400, 800, XL and XE**: a
multi-cart, disk drive, cassette player, printer and video player in one,
on a purple Raspberry Pi Pico clone. It is a fork of Robin Edwards'
[A8PicoCart](https://github.com/robinhedwards/A8PicoCart): the same PCB,
case and Pico, with new firmware.

The fork began by making the cart run on an Atari 400 and 800. **That was just
the beginning.** Everything below works on an XL/XE too, and in the source the
cart plays games of three other consoles.

![The menu](../../images/manual/menu-root.png)

**The current release is v0.3** (13 December 2026):
[download the firmware](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/firmware)
(`a8_pico_cart-v0.3-6bdab837.uf2`). The source is at **v0.3.26**
and has no firmware file yet: it adds videos on PAL Ataris, cartridge files
by what is in them, NES, Game Boy and Atari 2600 games, and the rest below. These pages are
the cart's manual, for both; the same pages make `A8PicoCart Manual.pdf`
in the repository.

## What it does

- **Cartridges**: 64 cartridge types, 2K to 4 MB, on every machine; from
  v0.3.5 a CAR header is found whatever the file's name, and a dump without
  one gets a list of the types of its size to pick from
  ([Cartridges](Cartridges.md)).
- **Disks**: ATR, XFD and protected ATX images through the computer's own
  disk routine, up to four drives and a list of ten disks, BASIC on or off
  ([Disks and Tapes](Disks-and-Tapes.md)).
- **Tapes** (`.CAS`) and **programs** (`.XEX`).
- **Games of three other consoles**: [NES](NES-Games.md), [Game Boy](Game-Boy-Games.md) and
  [Atari 2600](Atari-2600-Games.md) (in the source). As an experiment, a fourth's:
  [Sega Master System](Master-System-Games.md).
- **A printer** that writes text files on the cart, a **text reader**, and
  **video clips** with sound ([Printer, Text and Videos](Printer-Text-and-Videos.md)).
- **Remember**: the cart starts what you played last at power-on.
- **The Atari 400 and 800**: the original works on the XL/XE only; this one
  runs on a 400/800 too, and gives a 32K machine 48K
  ([The Atari 400 and 800](Atari-400-and-800.md)).

## An experiment: v0.3.S1

[Sega Master System games](Master-System-Games.md) in 16 greys, in the source
on a branch of its own (`sms`). Not tried on an Atari yet.

## New in v0.3.14 to v0.3.26 (in the source)

No firmware file yet. "Tried" marks what has worked on a real Atari (an
NTSC 800 and 800XL); no PAL Atari has run it yet.

- **Games of three other consoles** (tried): [NES](NES-Games.md) in grey (v0.3.22),
  [Game Boy](Game-Boy-Games.md) and [Atari 2600](Atari-2600-Games.md) (v0.3.23).
- **Programs (`.XEX`)** are read from the cart's flash (tried), so up to 4 MB, 128K before (v0.3.14).
- **A game goes by its header** whatever its name: a NES or Game Boy game called `.BIN` or
  `.ROM` plays at once (v0.3.24). For a dump without one the type its start block fits is
  highlighted (v0.3.24; tried), and the rest follow with the most common first (v0.3.25; not tried yet).
- **An Atari 2600 game** starts at once: the cart finds its cartridge type by itself (v0.3.25; not tried yet).

## New in v0.3.2 to v0.3.10 (in the source)

- **Cartridge files by what is in them** (v0.3.5; tried with `.BIN` and
  `.ROM` files): a CAR header counts whatever the file is called, `.BIN`
  files are listed, and a dump without a header gets a list of the types
  of its size to pick from, the cart's guess first; Remember keeps the
  type picked ([Cartridges](Cartridges.md#car-rom-and-bin-files)). From
  v0.3.9 types that run alike are one choice, under the header `Select
  ROM/BIN type`; from v0.3.10 every type its own line, a choice's lines
  highlighted together.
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

## New in v0.3.1

Videos only ([Printer, Text and Videos](Printer-Text-and-Videos.md#videos));
no firmware file yet. From v0.3.3 clips play on an NTSC 800 and 800XL; not
tried on a PAL, mixed or SECAM Atari yet.

- Any `.A8V` plays on NTSC and PAL Ataris, at the right speed and pitch on
  both: the cart measures the machine. Mixed machines (an NTSC ANTIC with a
  PAL GTIA or the other way round) play too, and SECAM ones as PAL. A file
  made for the other standard gets the machine's nearest colours.
- A new file format (version 2): the clip's own frames, each once, at the
  clip's own rate up to 29.97 a second (NTSC) or 25 (PAL). v0.3's files
  still play.
- The converter's `--standard ntsc|pal`.

## New in v0.3

- One cartridge engine for every image, 2K to 4 MB, on the 400/800 and the
  XL/XE, with 30 more cartridge types than the original (64 in all).
- Bank 3 RAM under cartridges too, on a 32K 400/800.
- The USB drive no longer damages files on a much-used, nearly full drive.
  **Coming from v0.2.2, the original firmware or a build before v0.2.23,
  follow the [upgrade steps](USB-Drive-and-Firmware.md#upgrading-to-v03)**:
  the drive is made again once.
- Street Fighter II (sf2) runs right on the XL/XE.

## The pages

1. [Quick Start](Quick-Start.md)
2. [The Menu](The-Menu.md): the screen, every key, the joystick, the switches
3. [Cartridges](Cartridges.md)
4. [Disks and Tapes](Disks-and-Tapes.md)
5. [Printer, Text and Videos](Printer-Text-and-Videos.md)
6. [NES Games](NES-Games.md): in the source from v0.3.22, not released
7. [Game Boy Games](Game-Boy-Games.md): v0.3.23, the same
8. [Atari 2600 Games](Atari-2600-Games.md): v0.3.23, the same
9. [Master System Games](Master-System-Games.md): v0.3.S1, an experiment
10. [The Atari 400 and 800](Atari-400-and-800.md)
11. [USB Drive and Firmware](USB-Drive-and-Firmware.md): copying files, upgrading, flashing, diagnostics
12. [Hardware](Hardware.md)
13. [Troubleshooting](Troubleshooting.md): known issues and problem files
14. [Credits](Credits.md)
