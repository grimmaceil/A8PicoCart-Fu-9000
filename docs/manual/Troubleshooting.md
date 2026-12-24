# Troubleshooting

## The Atari locks up

In this order, before switching off:

1. **Press the cart's button** (on the cart, the Pico's reset).
2. **Press RESET on the Atari, twice.** The menu comes back.
3. Only if it still doesn't: **switch the Atari off and on.**

## Known issues and limits (v0.3 and v0.3.26)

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
- **Videos:** v0.3 plays them on NTSC Ataris only. v0.3.1 and later play
  any file on NTSC, PAL and mixed machines (a SECAM one as PAL; its FGTIA
  shows 8 brightnesses of 16 in the pictures' brightness lines); a clip
  made for the other standard has close colours, not true ones. The player
  has run on an NTSC 800 and 800XL, not yet on a PAL, mixed or SECAM Atari
  (its simulations pass); a file made by today's converter needs v0.3.3 or
  later ([Videos](Printer-Text-and-Videos.md#videos)).
- **The cart's button on a 400/800 with less than 48K** can lock a game up
  until the Atari is switched off and on:
  [The Atari 400 and 800](Atari-400-and-800.md#the-carts-button).
- A `/BASIC-ROM/README.TXT` written by firmware before v0.3.4 calls the
  switch line "the second row from the bottom": it is the bottom row. (The
  cart writes the file only when it's missing: delete it on USB for the
  new one.)
- What v0.3 was tested on: the developer's 800 (32K plus the cart's 48K
  feature) and 800XL; so was what the source adds since. A user runs v0.3 on a 48K Atari 400: everything
  they tried works. An XE: v0.2.2 was reported working, nothing since.

## Messages

The menu shows these in its error box (press a key on the keyboard, or
fire, to go on).

| Message | Why |
|---|---|
| `Unsupported ROM size` | A cartridge file without a CAR header whose size no type has: not 2K, 4K, 8K, 16K, 32K, 40K, 64K, 128K, 256K, 512K, 1 MB, 2 MB or 4 MB exactly, nor a size a 2600 cartridge has ([Cartridges](Cartridges.md#car-rom-and-bin-files)). (Up to v0.3.4: a `.ROM` not 8, 16, 32, 64 or 128K, a `.ROM` with a header included) |
| `CAR file is wrong size` | The file starts with `CART`, but the rest of its header doesn't fit: a type the cart doesn't have, or the file isn't 16 bytes longer than that type's image. (Up to v0.3.4 also `Unsupported CAR type` and `Bad CAR file`) |
| `Cart needs right slot empty` | An 800 with a cartridge in its right slot: take it out, and switch off and on |
| `Right slot cart: 400/800 only` | A file whose CAR header says type 21 or 59, on an XL/XE |
| `XEX too big (>4 MB)` | An XEX file over 4 MB (up to v0.3.13: `Cart file/XEX too big (>128k)`, over 128K) |
| `Big cart: file not in flash`, `Flash check failed` | The cart couldn't read the file's place in its flash (a cartridge's, from v0.3.14 an XEX's, from v0.3.22 a console game's; up to v0.3.13 `Big cart: flash check failed`). Copy the file again; if it stays, a flash reset |
| `CAS file has turbo data` | A turbo tape: not supported |
| `No records in the CAS file`, `Bad CAS file`, `CAS boot record N is bad` | The tape image is empty or damaged |
| `Not an A8V video`, `A8V: bad file` | The video file is damaged (cut short, or its picture data broken) |
| `A8V: a newer version` | A video made for a later firmware (on v0.3: any file of today's converter) |
| `A8V: bad header or record` (v0.3: `A8V: not NTSC APAC`) | A picture mode other than APAC, or a header or first record the cart can't play (no records, no sound rate, a first picture missing): a damaged file or another program's. On v0.3 also a PAL file |
| `Not an iNES file`, `NES file too short`, `NES file is wrong size` | Not a NES cartridge's file, or a damaged one |
| `NES file has a trainer` | 512 bytes of extra code before the game: not supported |
| `NES: mapper not supported` (v0.3.22: `NES: mapper 0 1 2 3 4 7 66 only`), `NES: ROM sizes wrong for mapper` | A cartridge the cart can't play ([NES Games](NES-Games.md#cartridge-types)), or a header with a wrong number |
| `GB: file too short`, `GB: bad header checksum`, `GB: size not as its header says` | Not a Game Boy cartridge's file, or a damaged one |
| `GB: for Game Boy Color only` | The game doesn't run on a plain Game Boy, which is what the cart plays |
| `GB: cartridge not supported` | A mapper that the cart doesn't have: MBC6, MBC7, TAMA5, the camera ([Game Boy Games](Game-Boy-Games.md#games)) |
| `SMS: not a cartridge's size` | Not a Master System cartridge's file, or a damaged one ([Master System Games](Master-System-Games.md#messages)) |
| `Not a 2600 cartridge's size` | No 2600 cartridge has the file's size: another machine's file, or a damaged one |
| `NES: file too big for the cart`, `GB: over 2 MB`, `GB: over 32K of cartridge RAM`, `A26: over 512K`, `SMS: over 1 MB` | Too big for the cart (a NES game: over 1 MB) |
| `Games need a build with logs` | This firmware was built without the logs (`A8_LOG=0`), and the consoles' games get their controls through them |
| `Bad ATR file`, `Can't open ATR file` | The disk image is damaged or gone; with a drive list, its place first (`D2: Bad ATR file`) |
| `Nothing remembered to start`, `Remembered file not found` | Remember's file was moved or deleted: the menu shows its folder |
| `Can't open file`, `Can't read file`, `Can't read directory`, `Can't read flash memory`, `Problem searching flash` | The cart's drive is damaged: copy your files off, then a [flash reset](USB-Drive-and-Firmware.md#the-flash-reset) |
| `Pico fault ...`, `Pico stalled in cmd ...` | The firmware crashed and restarted. Please report it, with the message |

No message, but no BASIC on a 400/800 or a 1200XL: see `/BASIC-ROM` in
[Disks and Tapes](Disks-and-Tapes.md#basic).

## Problem files

- **`.CAR`, `.ROM` and `.BIN` files** are taken by what is in them, from
  v0.3.5: a CAR header wherever it is, and without one the types of the
  file's size to pick from ([Cartridges](Cartridges.md#car-rom-and-bin-files)).
  Up to v0.3.4 the menu didn't list `.BIN` (rename it `.ROM`), and a CAR
  file named `.ROM` gave `Unsupported ROM size` (rename it `.CAR`).
- **A game that doesn't run after a pick from the type list:** it may be
  another type of that size. Back to the menu (the cart's button) and pick
  another; with Remember on, the button also forgets the wrong pick.
- **An Atari 2600 `.BIN` or `.ROM`** that shows a black or garbled screen was
  started as an Atari computer's cartridge: pick `Atari 2600`, first or last in the list
  (v0.3.23; no need to rename it `.A26`).
- **A file of nothing but $FF bytes** is a failed dump, not a game.
- **ROM2CAR** (in the Ultimate Cart project,
  https://github.com/robinhedwards/UltimateCart/) converts ROM/BIN files to
  CAR files with a drag and drop; a CAR file starts with no list.

## Reporting a problem

Say which Atari (400, 800, XL, XE; its RAM), what you started, what the
screen showed, and attach `/TIMING.TXT` from the cart's drive. Issues:
https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues
