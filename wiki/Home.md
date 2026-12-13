# A8PicoCart Fu 9000

A8PicoCart Fu 9000 is a cartridge for the **Atari 400, 800, XL and XE**: a
multi-cart, disk drive, cassette player, printer and video player in one,
on a purple Raspberry Pi Pico clone. It is a fork of Robin Edwards'
[A8PicoCart](https://github.com/robinhedwards/A8PicoCart): the same PCB,
case and Pico, with new firmware.

![The menu](https://raw.githubusercontent.com/grimmaceil/A8PicoCart-Fu-9000/main/images/manual/menu-root.png)

**The current release is v0.3** (13 December 2026):
[download the firmware](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/firmware)
(`a8_pico_cart-v0.3-6bdab837.uf2`). This wiki is also the cart's manual:
the same pages make `A8PicoCart Manual.pdf` in the repository.

## What it does

- **Cartridges**: 64 cartridge types, 2K to 4 MB, on every machine
  ([Cartridges](Cartridges)).
- **Disks**: ATR, XFD and protected ATX images through the computer's own
  disk routine, up to four drives and a list of ten disks, BASIC on or off
  ([Disks and Tapes](Disks-and-Tapes)).
- **Tapes** (`.CAS`) and **programs** (`.XEX`).
- **A printer** that writes text files on the cart, a **text reader**, and
  **video clips** with sound ([Printer, Text and Videos](Printer-Text-and-Videos)).
- **Remember**: the cart starts what you played last at power-on.
- **The Atari 400 and 800**: the original works on the XL/XE only; this one
  runs on a 400/800 too, and gives a 32K machine 48K
  ([The Atari 400 and 800](Atari-400-and-800)).

## New in v0.3

- One cartridge engine for every image, 2K to 4 MB, on the 400/800 and the
  XL/XE, with 30 more cartridge types than the original (64 in all).
- Bank 3 RAM under cartridges too, on a 32K 400/800.
- The USB drive no longer damages files on a much-used, nearly full drive.
  **Coming from v0.2.2, the original firmware or a build before v0.2.23,
  follow the [upgrade steps](USB-Drive-and-Firmware#upgrading-to-v03)**:
  the drive is made again once.
- Street Fighter II (sf2) runs right on the XL/XE.

## The pages

1. [Quick Start](Quick-Start)
2. [The Menu](The-Menu): the screen, every key, the joystick, the switches
3. [Cartridges](Cartridges)
4. [Disks and Tapes](Disks-and-Tapes)
5. [Printer, Text and Videos](Printer-Text-and-Videos)
6. [The Atari 400 and 800](Atari-400-and-800)
7. [USB Drive and Firmware](USB-Drive-and-Firmware): copying files, upgrading, flashing, diagnostics
8. [Hardware](Hardware)
9. [Troubleshooting](Troubleshooting): known issues and problem files
10. [Credits](Credits)
