# Troubleshooting

## Known issues and limits (v0.3 and v0.3.1)

- **Atari 800: the cart in the right slot fries the Pico.** Left slot only:
  [The Atari 400 and 800](Atari-400-and-800.md#the-right-cartridge-slot).
- **XL/XE games on a 400/800:** games that use an XL/XE's extra memory
  (Flicky, Street Fighter II) don't run on a 400/800, from any cartridge.
  **Prince of Persia needs 128K** (a 130XE).
- **Disks with their own loaders** (fast loaders, much copy protection,
  high-speed SIO) can't load from a cartridge on any Atari: use a real SIO
  device. [Disks and Tapes](Disks-and-Tapes.md).
- **Disks that replace the computer's serial interrupt handler** (Ali
  Baba and the Forty Thieves) don't load past their first part: their later
  reads go past the cart. Not supported yet.
- **Tapes in more than one part** have no loader yet; turbo tapes are
  refused.
- **Videos:** v0.3 plays them on NTSC Ataris only. v0.3.1 plays any file
  on NTSC, PAL and mixed machines (a SECAM one as PAL; its FGTIA shows 8
  brightnesses of 16 in the pictures' brightness lines); a clip made for
  the other standard has close colours, not true ones. v0.3.1's player
  has not run on a real Atari yet (its simulations pass); a file made by
  today's converter needs v0.3.1 ([Videos](Printer-Text-and-Videos.md#videos)).
- **The cart's button on a 400/800 with less than 48K** can lock a game up
  until the Atari is switched off and on:
  [The Atari 400 and 800](Atari-400-and-800.md#the-carts-button).
- The menu's `/BASIC-ROM/README.TXT`, written by the firmware, calls the
  switch line "the second row from the bottom": it is the bottom row.
- What v0.3 was tested on: the developer's 800 (32K plus the cart's 48K
  feature) and 800XL. The release before it was also reported working on a
  400 and an XE.

## Messages

The menu shows these in its error box (press a key on the keyboard to go
on).

| Message | Why |
|---|---|
| `Unsupported CAR type` | The CAR file's type isn't one of the 64 ([Cartridges](Cartridges.md)) |
| `Unsupported ROM size` | A `.ROM` file isn't 8, 16, 32, 64 or 128K. Often it's a CAR file named `.ROM`: rename it |
| `CAR file is wrong size` | The CAR file's size doesn't match its type |
| `Bad CAR file` | The file is too short to be a CAR file |
| `Cart needs right slot empty` | An 800 with a cartridge in its right slot: take it out, and switch off and on |
| `Right slot cart: 400/800 only` | CAR type 21 or 59 on an XL/XE |
| `Cart file/XEX too big (>128k)` | An XEX file over 128K |
| `Big cart: file not in flash`, `Big cart: flash check failed` | The cart couldn't read the file's place in its flash. Copy the file again; if it stays, a flash reset |
| `CAS file has turbo data` | A turbo tape: not supported |
| `No records in the CAS file`, `Bad CAS file`, `CAS boot record N is bad` | The tape image is empty or damaged |
| `Not an A8V video`, `A8V: bad file` | The video file is damaged (cut short, or its picture data broken) |
| `A8V: a newer version` | A video made for a later firmware (on v0.3: any file of today's converter) |
| `A8V: bad header or record` (v0.3: `A8V: not NTSC APAC`) | A picture mode other than APAC, or a header or first record the cart can't play (no records, no sound rate, a first picture missing): a damaged file or another program's. On v0.3 also a PAL file |
| `Bad ATR file`, `Can't open ATR file` | The disk image is damaged or gone; with a drive list, its place first (`D2: Bad ATR file`) |
| `Nothing remembered to start`, `Remembered file not found` | Remember's file was moved or deleted: the menu shows its folder |
| `Can't open file`, `Can't read file`, `Can't read directory`, `Can't read flash memory`, `Problem searching flash` | The cart's drive is damaged: copy your files off, then a [flash reset](USB-Drive-and-Firmware.md#the-flash-reset) |
| `Pico fault ...`, `Pico stalled in cmd ...` | The firmware crashed and restarted. Please report it, with the message |

No message, but no BASIC on a 400/800: see `/BASIC-ROM` in
[Disks and Tapes](Disks-and-Tapes.md#basic).

## Problem files

- **`.BIN` files** are often just ROM files: rename them to `.ROM` (the menu
  doesn't list `.BIN`).
- **`Unsupported ROM size`:** the file isn't one of the five plain sizes; it
  may be a CAR file (16 bytes longer) with the wrong name: rename `.ROM` to
  `.CAR`.
- **A file of nothing but $FF bytes** is a failed dump, not a game.
- **ROM2CAR** (in the Ultimate Cart project,
  https://github.com/robinhedwards/UltimateCart/) converts ROM/BIN files to
  CAR files with a drag and drop.

## Reporting a problem

Say which Atari (400, 800, XL, XE; its RAM), what you started, what the
screen showed, and attach `/TIMING.TXT` from the cart's drive. Issues:
https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues
