# Cartridges

The cart plays cartridge images from its drive: `.CAR`, `.ROM` and `.BIN`
files (`.BIN` from v0.3.5). Every
image, 2K to 4 MB, is served straight from the cart's flash, with the bank on
screen held in a 16K buffer in the Pico's RAM, by the same code on a 400/800
and on an XL/XE. (The original A8PicoCart copied images of up to 128K into
RAM and ran on the XL/XE only.)

## CAR, ROM and BIN files

A CAR file starts with a 16-byte header that names the cartridge type; a
ROM or BIN file is usually a plain dump with no header. From v0.3.5 the
cart goes by what is in the file, not by its name. A `.ROM` or `.BIN` with a header in it is
found out, and so is a `.CAR` without one:

![`.car`, `.rom` and `.bin` files side by side in the menu](../../images/manual/menu-cartridges.png)

| What the cart finds in a `.CAR`, `.ROM` or `.BIN` file | What RETURN does |
|---|---|
| A CAR header that fits the file | Starts it at once, as the type the header names |
| A NES, Game Boy or Master System game's header | Plays the game at once |
| No header | Shows the types of its size to pick from, the likeliest first (one possible type: starts at once) |
| `CART` at its start, but the rest doesn't fit | `CAR file is wrong size` |
| No header, and a size no cartridge has | `Unsupported ROM size` |

Every other file goes by its name's ending: `.XEX`, `.ATR`, `.XFD`, `.ATX`, `.CAS`, `.TXT`, `.A8V`, and the consoles'
`.NES`, `.GB`, `.GBC`, `.A26` and `.SMS`.

The same in full:

- **A file with a CAR header** starts as its header says, whether it is
  named `.CAR`, `.ROM` or `.BIN`. The header counts when the file starts
  with `CART`, then three zero bytes and the number of a type the cart has
  ([below](#supported-cartridge-types)), and the file is exactly 16 bytes
  longer than that type's image. The header's checksum isn't checked. A
  file that starts with `CART` but doesn't fit that gives `CAR file is
  wrong size`.
- **A NES or Game Boy game** named `.BIN`, `.ROM` or `.CAR` is known by its own
  header and plays at once (v0.3.24); from v0.3.29 also
  [a Master System game](Console-Games.md).
- **A file without a header** (a `.CAR` without one too) can be any type of
  its size: an 8K dump could be a standard 8K cartridge, an OSS 8K, a
  Phoenix ..., or an Atari 2600's. The menu
  shows the types of its size that run on this Atari in the file list's place under the header `Select ROM/BIN
  type`, the cart's guess first and highlighted, with `X=Boot Esc=Back` at
  the help line's end. **RETURN or fire starts the highlighted type**;
  `Esc`, `b`, or the stick left on the first row go back to the folder
  ([The type list](The-Menu.md#the-type-list)). Types that run alike are
  one choice, their lines highlighted together ([below](#types-that-run-alike-are-one-choice)).
  From v0.3.23 one line, up to 512K, is `Atari 2600`: it plays
  [an Atari 2600 game](Console-Games.md#atari-2600-cartridges).
  **The guess** (v0.3.24): an Atari cartridge has a start block, six bytes
  the Atari reads at power-on, and each type has it at a known place in the file. The first
  type that finds a valid one there leads the list; when none does, `Atari
  2600` leads. Types with the block at the same place (Williams, Express,
  Diamond, SpartaDOS X 64K) can't be told apart: the most common one leads. The rest of the
  list is in that order too, the most common types first (v0.3.25). (So a 2K and a
  40K, with one type here, show a list of two; before, they started at
  once, as a 4 MB still does.) A size no type has, the 2600's
  neither, gives `Unsupported ROM size`.
- **Remember** keeps the type picked: after a power-on the file starts as
  that type again, with no list. (A file remembered by firmware before
  v0.3.5 starts as the guess.)

Up to v0.3.4 the cart typed a ROM file by its size alone (8K standard, 16K
standard, 32K-128K XEGS), a `.ROM` with a header gave `Unsupported ROM
size`, and `.BIN` files weren't listed.

### Types that run alike are one choice

![A 64K file's types: the three XEGS lines under one highlight](../../images/manual/menu-type-list-64k.png)

Where one type's settings run another's every bank switch, the two are one
choice, and the cart serves the fuller one. (The user, 2026-12-19:
"shorten the list by combining the options that use the same engine to one
shared option. The user will often be guessing.") From v0.3.10 each type
still has its own line, by its own name, and a choice's lines follow each
other, one under the other with no indent, under one highlight: up and
down move a choice at a time. (v0.3.9 showed a choice as one row named
with all its numbers, `XEGS 64K (13, 34, 67)`.)

- **Standard 16K (2)** is MegaCart 16K (26) without its off switch (a write
  to $D5xx with bit 7 set): `Standard 16K (2)` and `MegaCart 16K (26)`,
  served as 26.
- **XEGS** (12, 13, 14, 23, 24, 25) is Switchable XEGS (33-38) without its
  off switch: `XEGS 32K (12)` and `Switchable XEGS 32K (33)`, up to the
  1 MB pair, served as the switchable one. XEGS 64K banks 8-15 (67) runs
  as XEGS 64K here: the 64K choice is three lines, `XEGS 64K (13)`,
  `Switchable XEGS 64K (34)`, `XEGS 64K banks 8-15 (67)`.
- **J(atari)Cart 1 MB (111)** runs exactly as the new AtariMax 1 MB (75):
  `AtariMax 8 Mbit 1 MB new (75)` and `J(atari)Cart 1 MB (111)`.
- **Right slot 8K (21)** runs exactly as Low bank 8K (53), which every
  machine serves: `Right slot 8K (21)` and `Low bank 8K (53)`, on an
  XL/XE too.

A choice's lines are in the order of their CAR numbers. A game for the
plain type never writes the off switch, so the choice runs it as its own
type would. A file with a CAR header still starts as
the type its header names. Remember keeps the row picked; a file
remembered by v0.3.5-v0.3.8 as one of the folded types (2, 12, 13 ...)
starts as that type's row.

### The sizes and their lists

The sizes, the guess and the list (the names as the list shows them, a
choice's lines joined by `+`; the sizes exact: 8K is 8,192 bytes, 1 MB
1,048,576), on a 400/800 and on an XL/XE but where said below. Every list
fits the screen (a 64K's, the longest, is eleven lines). Up to 512K `Atari
2600` follows as the last line (v0.3.23). From v0.3.24 the type whose start block the file has
moves to the top, or `Atari 2600` if none has (above). From v0.3.25 the most
common types come first, by how many cartridges of each MAME's catalogue
has; the homebrew types, which it doesn't count, are last by our own judgement:

| Size | The size's guess, first in the list | The rest of the list, in its order |
|---|---|---|
| 2K | 2K (57) | none |
| 4K | 4K (58) | Blizzard 4K (46), Right slot 4K (59) |
| 8K | Standard 8K (1) | Right slot 8K (21) + Low bank 8K (53), Phoenix 8K (39), OSS 8K (44), J(atari)Cart 8K (104) |
| 16K | Standard 16K (2) + MegaCart 16K (26) | Blizzard 16K (40), OSS 16K type B (15), OSS 16K 034M (3), OSS 16K 043M (45), J(atari)Cart 16K (105) |
| 32K | XEGS 32K (12) + Switchable XEGS 32K (33) | aDawliah 32K (69), MicroCalc/Ultracart 32K (52), Williams 32K (22), MegaCart 32K (27), J(atari)Cart 32K (106) |
| 40K | Bounty Bob 40K (18) | none |
| 64K | Williams 64K (8) | XEGS 64K (13) + Switchable XEGS 64K (34) + XEGS 64K banks 8-15 (67), SpartaDOS X 64K (11), Diamond 64K (10), Turbosoft 64K (50), Express 64K (9), MegaCart 64K (28), aDawliah 64K (70), J(atari)Cart 64K (107) |
| 128K | XEGS 128K (14) + Switchable XEGS 128K (35) | ATRAX 128K (17), Turbosoft 128K (51), SpartaDOS X 128K (43), AtariMax 1 Mbit 128K (41), MegaCart 128K (29), SIC!Cart 128K (54), J(atari)Cart 128K (108) |
| 256K | XEGS 256K (23) + Switchable XEGS 256K (36) | MegaCart 256K (30), SIC!Cart 256K (55), J(atari)Cart 256K (109) |
| 512K | XEGS 512K (24) + Switchable XEGS 512K (37) | MegaCart 512K (31), SIC!Cart 512K (56), J(atari)Cart 512K (110) |
| 1 MB | AtariMax 8 Mbit 1 MB old (42) | AtariMax 8 Mbit 1 MB new (75) + J(atari)Cart 1 MB (111), MegaCart 1 MB (32), XEGS 1 MB (25) + Switchable XEGS 1 MB (38) |
| 2 MB | MegaCart 2 MB (64) | MegaMax 2 MB (61) |
| 4 MB | Flash MegaCart 4 MB (63) | none: it starts at once |

The list leaves out what can't run on this Atari:

- **On an XL/XE:** Right slot 4K (59): the XL/XE OS doesn't start a
  right-slot cartridge. A 4K then lists two types. (An 8K's `Right slot
  8K (21)` line stays, with `Low bank 8K (53)`: that choice starts as Low
  bank 8K.)
- **On an 800 with a cartridge in its right slot** (keep it empty:
  [below](#on-an-atari-400-or-800)): every type that shows $8000-$9FFF
  (Standard/MegaCart, XEGS, MegaMax, Flash MegaCart, SIC!Cart, Blizzard
  16K, Bounty Bob, Right slot and Low bank). The lists left: 4K two, 8K
  four (1, 39, 44, 104), 16K four (15, 3, 45, 105), 32K four (69, 52, 22,
  106), 64K seven (8, 11, 10, 50, 9, 70, 107), 128K five (17, 51, 43, 41,
  108), 1 MB two (42, 75); 256K and 512K one each (J(atari)Cart).
  Where that takes the guess out, the first type left leads and is
  highlighted: OSS 16K type B for a 16K, J(atari)Cart for a 256K or 512K
  (before v0.3.23 those two got the message below). So RETURN twice starts
  an XEGS dump as a type it isn't, and the list doesn't say why: take the
  right slot's cartridge out. Without a list (a 40K, 2 MB or 4 MB: no type
  left; a Remember start whose type this Atari now refuses) the cart
  starts only the guess or the type remembered; if neither can run here:
  `Cart needs right slot empty`.

## Supported cartridge types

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
  `Cart needs right slot empty` (for a file without a header it leaves
  those types out of the list: [above](#car-rom-and-bin-files)).
- **Right slot images (types 21, 59)** run with the cart in the **left**
  slot (never put the cart itself in the right slot: it fries the Pico), on a
  400/800 only: the XL/XE OS
  doesn't start a right-slot cartridge, so on an XL/XE the menu says
  `Right slot cart: 400/800 only` for a CAR file of those types (and
  leaves Right slot 4K out of a headerless 4K's list; a headerless 8K's
  `Right slot 8K (21)` line is Low bank 8K's choice, which runs there).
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

From v0.3.5 a dump doesn't need converting for the cart to know its type
(the type list above), but a CAR file starts at once, with no list.

Utilities are available to convert ROM/BIN files into the CAR file format.
The ROM2CAR utility available on the Ultimate Cart website provides an easy
drag and drop interface: https://github.com/robinhedwards/UltimateCart/

## Problem files

- **`Unsupported ROM size`:** the file has no CAR header and its size is
  none of the thirteen above, nor a 2600 cartridge's.
- **`CAR file is wrong size`:** the file starts with `CART`, but the rest
  of its header doesn't fit: a type the cart doesn't have, or the file
  isn't 16 bytes longer than that type's image.
- **The wrong type picked** (the game doesn't run, or runs wrong): back to
  the menu with the cart's button (then RESET on the Atari if the menu
  doesn't come by itself) and pick another. With Remember on, switching
  off and on starts the same pick again; the button forgets it.
- **A file that is all $FF bytes** is a failed dump, not a game.
