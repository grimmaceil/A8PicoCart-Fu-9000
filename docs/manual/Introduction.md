# A8PicoCart Fu 9000

> **WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too.

A8PicoCart Fu 9000 is a cartridge for the **Atari 400, 800, XL and XE**: a
multi-cart, disk drive, cassette player, printer and video player in one,
on a purple Raspberry Pi Pico clone. It is a fork of Robin Edwards'
[A8PicoCart](https://github.com/robinhedwards/A8PicoCart): the same PCB,
case and Pico, with new firmware.

![The menu](../../images/manual/menu-root.png)

**The current release is v0.3** (13 December 2026):
[download the firmware](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/firmware)
(`a8_pico_cart-v0.3-6bdab837.uf2`). **v0.3.1** (15 December 2026) is in the
source and has no firmware file yet: it adds videos on PAL Ataris. These
pages are the cart's manual, for both; the same pages make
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

## New in v0.3.1

Videos only ([Printer, Text and Videos](Printer-Text-and-Videos.md#videos));
no firmware file yet, and not tried on a real Atari yet.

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
6. [The Atari 400 and 800](Atari-400-and-800.md)
7. [USB Drive and Firmware](USB-Drive-and-Firmware.md): copying files, upgrading, flashing, diagnostics
8. [Hardware](Hardware.md)
9. [Troubleshooting](Troubleshooting.md): known issues and problem files
10. [Credits](Credits.md)
