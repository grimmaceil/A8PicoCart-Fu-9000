# Atari 2600 Games

**In the source since v0.3.23, not released.** Runs on the owner's NTSC
800. The cart's Pico runs a 2600 and
the Atari shows its picture and plays its sound; everything else in this
manual works as before.

## Games

- **Files:** `.BIN`, `.ROM` or `.A26`, copied to the drive as they are.
  RETURN on an `.A26` lists the cartridge types of its size ([below](#cartridge-types)),
  the cart's guess first: RETURN again plays it. On a `.BIN` or `.ROM` the
  list has the Atari computer's types too: `Atari 2600`, highlighted for most games (v0.3.24; else the
  last line: `*` or cursor right goes there), opens the 2600's list.
- **The picture:** full colour. The Atari's GTIA has the 2600's own 128
  colours: four on a line, a new four on each. 224 lines on NTSC, 239 on
  PAL; a PAL game is known by its lines, and its colours are changed to the
  machine's. **The sound:** the 2600's two voices on POKEY.
- **Not there:** a fifth colour in one line (it shows as one of the four),
  the Supercharger, ARM cartridges, 3E, the keypads, the light gun. One
  2600 frame an Atari field: an NTSC game runs a sixth slow on a PAL Atari,
  a PAL game a fifth fast on an NTSC one.

## Cartridge types

A 2600 file doesn't say which cartridge it is from. The cart guesses by its
size and content. If the game doesn't run, or runs wrong, `ESC` brings the
menu back: open the file again and pick another line; a wrong one can't harm
anything. In brackets is the short name that emulators and
file lists use.

| Size | The types listed (the guess moves to the top) |
|---|---|
| 2K | `Atari 2K (2K)`, `CommaVid (CV)` |
| 4K | `Atari 4K (4K)`, `CommaVid (CV)` |
| 8K | `Atari 8K (F8)`, `Parker Bros 8K (E0)`, `M-Network (E7)`, `Amiga Power Play (FC)`, `Activision 8K (FE)`, `Tigervision (3F)`, `UA Limited 8K (UA)`, `EconoBanking 8K (0840)`, `Fotomania 8K (0FA0)` |
| 10K | `Pitfall II (DPC)`: starts at once |
| 12K | `CBS RAM Plus 12K (FA)`: starts at once |
| 16K | `Atari 16K (F6)`, `M-Network (E7)`, `Tarzan 16K (JANE)`, `Amiga Power Play (FC)`, `Tigervision (3F)` |
| 32K | `Atari 32K (F4)`, `Amiga Power Play (FC)`, `Tigervision (3F)` |
| 64K | `Homestar Runner 64K (EF)`, `Dynacom Megaboy 64K (F0)`, `Amiga Power Play (FC)`, `Tigervision (3F)` |
| other sizes in steps of 2K, up to 512K | `Tigervision (3F)`, `Amiga Power Play (FC)` |

The versions with 128 bytes of extra RAM (`F8SC`, `F6SC`, `F4SC`) have no
line of their own: the cart sees the RAM in the file. Remember doesn't keep
a 2600 game or its type: after a power-on the menu comes up, or what
Remember had before.

## Controls

| 2600 | Atari |
|---|---|
| Joysticks | the sticks and triggers, ports 1 and 2 |
| A second button | a Joy2B+'s button 2; SHIFT (port 1), OPTION (port 2) |
| A third button | a Joy2B+'s button 3 |
| Paddles | paddles, nothing to switch on |
| RESET (it starts most games) | START |
| SELECT | SELECT |

| Key | What it does |
|---|---|
| `L` `R` | The left and the right difficulty switch: each press flips it (both start at B) |
| `C` | Colour, or black and white (it starts at colour) |
| `P` | Pause; `P` again goes on |
| `ESC` | Ends the game: the menu again (the cart's button does too) |

In Omega Race SHIFT or a Joy2B+ is the second button; CBS's Booster Grip
itself doesn't work.

## Messages

| Message | What it means |
|---|---|
| `Not a 2600 cartridge's size` | No 2600 cartridge has the file's size: another machine's file, or a damaged one |
| `A26: over 512K` | Too big for the cart |
