# Cartridges

The cart plays cartridge images from its drive: `.CAR` files (a 16-byte
header that names the cartridge type) and `.ROM` files (a plain dump). Every
image, 2K to 4 MB, is served straight from the cart's flash, with the bank on
screen held in a 16K buffer in the Pico's RAM, by the same code on a 400/800
and on an XL/XE. (The original A8PicoCart copied images of up to 128K into
RAM and ran on the XL/XE only.)

## CAR files and ROM files

A CAR file says what kind of cartridge it is; a ROM file doesn't. An 8K ROM
could be a standard 8K cartridge or an 8K OSS one, so the cart decides a ROM
file's type by its size alone:

| ROM file size | Cartridge type |
|---|---|
| 8K | Standard Atari 8K |
| 16K | Standard Atari 16K |
| 32K | Atari XEGS 32K |
| 64K | Atari XEGS 64K |
| 128K | Atari XEGS 128K |

Any other size gives `Unsupported ROM size`. For anything else, use a CAR
file.

## Supported cartridge types (CAR files)

64 types. **New** marks the 30 the original A8PicoCart didn't have.

| Description | CAR type(s) | |
|---|---|---|
| Standard Atari 8K | 1 | |
| Standard Atari 16K | 2 | |
| Atari XEGS 32K-128K | 12-14 | |
| Atari XEGS 256K, 512K, 1 MB | 23-25 | New |
| Atari XEGS 64K, banks 8-15 | 67 | New |
| Switchable XEGS 32K-128K | 33-35 | |
| Switchable XEGS 256K, 512K, 1 MB | 36-38 | New |
| AtariMax 1 Mbit (128K) | 41 | |
| AtariMax 8 Mbit (1 MB), old and new | 42, 75 | New |
| MegaCart 16K-128K | 26-29 | |
| MegaCart 256K, 512K, 1 MB, 2 MB | 30, 31, 32, 64 | New |
| MegaMax 2 MB | 61 | New |
| Flash MegaCart 4 MB | 63 | New |
| J(atari)Cart 8K, 16K, 32K, 64K, 128K, 256K, 512K, 1 MB | 104-111 | New |
| SIC!Cart 128K | 54 | |
| SIC!Cart 256K, 512K | 55, 56 | New |
| aDawliah 32K, 64K | 69, 70 | New |
| Bounty Bob | 18 | |
| Williams 32K, 64K | 22, 8 | |
| OSS 8K | 44 | |
| OSS 16K (034M) | 3 | |
| OSS 16K (043M) | 45 | |
| OSS 16K (type B) | 15 | |
| SpartaDOS X 64K | 11 | |
| SpartaDOS X 128K | 43 | |
| Diamond 64K | 10 | |
| Express 64K | 9 | |
| Blizzard 16K | 40 | |
| Blizzard 4K | 46 | |
| Phoenix 8K | 39 | |
| 2K | 57 | |
| 4K | 58 | |
| Turbosoft 64K, 128K | 50, 51 | |
| ATRAX 128K | 17 | |
| MicroCalc/Ultracart 32K | 52 | |
| Right slot 8K (400/800 only; the cart in the left slot: it works from there) | 21 | New |
| Right slot 4K (400/800 only; the cart in the left slot: it works from there) | 59 | New |
| Low bank 8K | 53 | New |

Which types have been tried on a real 800 and 800XL, and how: the project's
[cartridge survey](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/docs/cart-survey.md).
Types 53, 59, 69 and 70 have been tried only in the bus simulation (no image
was at hand).

## On an Atari 400 or 800

- **Keep the 800's right cartridge slot empty.** A right-slot cartridge ties
  RD4 to +5V, and the Pico's pin on that line is a 3.3V pin wired straight
  to the cartridge edge: it can be damaged. If the menu sees a cartridge in
  the right slot, it refuses images that need $8000-$9FFF with
  `Cart needs right slot empty`.
- **Right slot images (types 21, 59)** run with the cart in the **left**
  slot (never put the cart itself in the right slot: it fries the Pico), on a
  400/800 only: the XL/XE OS
  doesn't start a right-slot cartridge, so on an XL/XE the menu says
  `Right slot cart: 400/800 only`.
- **48K for a 32K machine.** On a 400/800 without RAM at $8000-$BFFF, the
  cart puts its own RAM ("bank 3") wherever the cartridge shows nothing
  (an 8K cartridge leaves $8000-$9FFF): see [The Atari 400 and 800](Atari-400-and-800.md).
- **Two small fixes**, only where needed: a 16K image with 0 at $9FFC gets
  $FF there (the 400/800's OS would take the 0 for a right-slot cartridge),
  and an image at $8000 only gets $FF at bank 3's $BFFC (the OS's
  left-cartridge check). The image on the drive is never changed.
- **Games written for an XL/XE's memory don't run on a 400/800**, from this
  cart or any other. Flicky and Street Fighter II (sf2) switch the OS ROM
  out for the RAM under it, which a 400/800 doesn't have.

## Converting to CAR format

Utilities are available to convert ROM/BIN files into the CAR file format.
The ROM2CAR utility available on the Ultimate Cart website provides an easy
drag and drop interface: https://github.com/robinhedwards/UltimateCart/

## Problem files

You may come across files with a `.BIN` extension. These are often just ROM
files and can be renamed to `.ROM` (the menu doesn't list `.BIN` files). You
may also find ROM files where the menu gives the error `Unsupported ROM
size`. This happens when the ROM file is not one of the sizes above; often
the dump has already been converted to a CAR file (with a 16-byte header) but
has been wrongly named, and you can simply rename the file from `.ROM` to
`.CAR`. A file that is all $FF bytes is a failed dump, not a game.
