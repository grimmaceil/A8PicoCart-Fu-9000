# The Atari 2600 core: whose work it stands on

`vcs.h` and `vcs_core.cpp` are A8PicoCart's own code in the shape of **Pi2600**, by Ivan Vettori, an Atari 2600 emulator
for the Raspberry Pi Pico:

    https://github.com/ivanvddr/Pi2600
    commit 74ed86f (2026-11-18)
    Copyright (C) 2026 Ivan Vettori, GNU General Public License v3.0

No file of it is here as it was. But the core was written after reading it and follows it, so it is under its licence, and
`LICENSE` is Pi2600's, byte for byte (git stores it with LF line ends, upstream's has CRLF). Each file's head keeps the
copyright, and says it was modified and how (GPL-3 section 5a).

## What is Pi2600's

- The shape: the whole machine in one object, every CPU bus access a cycle, the TIA drawn in spans only when a register
  changes or a line ends (`tia.h`, `catchUp` and `renderSpan`), each object a 160-bit mask made again when it is dirty
  (`rebuild`), a frame that ends when VSYNC falls.
- From `tia.h`: the masks and `dirty`'s bits, the collision pairs word by word, the shadow registers of the vertical
  delay, the fire buttons' latch, the sound channel (a divider and the 4, 5 and 9 bit shift registers).
- From `riot.h`: the timer kept as a start and a shift, nothing counted. From `cart.h`: the boards as windows into the ROM.
  From `cpu6502.h`: which bus accesses each opcode makes.

## What is different, and why

Pi2600 draws for a display of its own, from a ROM in RAM. Here the host is an Atari whose chips are the 2600's relatives
(the GTIA has the TIA's colour bytes, POKEY plays its levels), the ROM is in the cart's flash, and a frame has 16.7 ms.

| Here | In Pi2600 |
|---|---|
| A bus cycle is `T++`; the line's end is looked for once an instruction; WSYNC is one assignment | `tick()` every cycle |
| Mode E's 40 bytes a line from two bit planes, colours apart (`eol`) | a byte a pixel in a frame buffer |
| A colour changed inside a line takes a register the line isn't using (`take`) | any number of colours |
| The colour bytes to the GTIA as they are, or by hue between NTSC and PAL | a palette in RGB565 |
| A level a scan line and channel, for two POKEY voices | 31.4 kHz samples over I2S |
| The ROM in place, eight 512-byte views into the cart's sector list | the ROM copied to RAM, four 1K windows |
| E7, F0, JANE, FC, FE, DPC, CV, UA, 0840 and 0FA0 as well; E0 by eight patterns | 2K, 4K, F8, F6, F4, FA, E0, 3F, EF |
| A write takes effect at its bus cycle's end or a clock later; the playfield's at its next pixel | at the cycle's start, 3 pixels early |
| HMOVE by its pulses, also when HMxx or a strobe comes amid them (Cosmic Ark's stars); its 8 black pixels if a register is free | the whole motion at once, no black |
| A copy that has begun goes on after a strobe or NUSIZx (in its new size), RESPx leaves the main copy out of its line | the whole line anew |
| AUDC 2, 6, 10, 14 clocked twice in 31, 18 and 13 apart; 15 by the 5-bit register's ones | once in 31; the register at a third |
| Paddles, WSYNC past a line's end, a mirrored playfield told at the middle | none |

## Stella

**Stella** is the reference: what the 2600 does, down to the cycle, was taken from what it does, and its table of the boards'
byte patterns is used (`sigs` in `vcs_core.cpp`; Stella credits MESS for most of them), and its test for the extra RAM, a bank's
first 128 bytes there twice (Pi2600 wants all 256 the same, which Dig Dug's aren't):

    https://github.com/stella-emu/stella
    Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony and the Stella Team, GNU General Public License v2

None of its code is here: when a write takes effect, how HMOVE's motion and its longer blank depend on the cycle, where a
strobed object appears, the DPC's functions and the boards F0, JANE, FC and 0FA0 are written anew from its behaviour.

### Compared, 2026-12-23

The core was laid beside Stella 7.0 (build 8005, the released program, run without a window by its debugger's scripts): the same
file, the same inputs (RESET, then both sticks and buttons at random for 400 frames), the same CPU cycle; at 54 moments of
frames 30 to 593 the colour byte (COLUxx, not RGB) of every pixel that Stella has drawn since its last VSYNC, all 128 bytes of
RAM, A, X, Y, the stack pointer and the program counter. Of the user's collection, 623 original games and 1,577 others (PAL
versions, prototypes, hacks, copies):

| | Files | Played | Equal in all of it | Every pixel equal |
|---|---|---|---|---|
| Originals | 623 | 609 | 590 | 594 |
| Others | 1,577 | 1,507 | 1,461 | 1,475 |

Not played: the Supercharger's tapes. "Equal" is what the core draws before its own two limits, which are the host's: a fifth
colour in a line, and HMOVE's 8 black pixels where all four registers are taken. They change no pixel in 434 of the 609
originals, under 1 % in 143, 1 to 3 % in 20 and more in 12 (Congo Bongo 6.5 %, Atari Video Cube 20 %, the colour bars of test
cartridges up to 46 %). Where a game sends no VSYNC the two begin their pictures at different lines, and such a moment's pixels
aren't in the table (RAM, registers and cycle are): 26 moments in 8 of the originals that played, CompuMate and GameLine aside;
20 of them were equal at another height, 6 (3-D Tic-Tac-Toe, Maze Craze, the Supercharger's BIOS) couldn't be laid together.

What was wrong here and was put right by it: NUSIZx, RESMx and RESPx amid a copy; a copy's rest in the next line; RSYNC; writes
in a line with a late HMOVE; VBLANK amid a line; the collisions in the blank; Cosmic Ark's stars, a pixel off; the missile that
a double-width player lets go; the bits of a TIA read that nothing drives; the timer past 0; a paddle that isn't there; two
undocumented opcodes; four boards and some games' patterns; the tones of AUDC 2, 6, 7, 10, 14 and 15. `tests/vcs/mka26.py`
("odd", the tones, the boards) keeps them.

What still differs, all of it known:

- Collisions in the blank are looked for at HMOVE's strobe, not after a write among its pulses or without one: a latch in 1 of
  54 frames of Seaquest, in 2 of Save the Whales.
- NUSIZx on a wide copy's last pixels: 8 pixels in 2 frames of RealSports Boxing, 2 in 1 of Rocky & Bullwinkle.
- An object that starts while a late HMOVE's pulses still run stands a pixel off: 2 pixels in 1 frame of Treasure Island. A ball
  that CTRLPF narrows while it is under way in the blank is a pixel too wide: Moon Patrol's, in the background's colour.
- A register written between a line's two sound clocks counts for both: the level is one a line.
- At power-on the fire buttons' latches read as not pressed, in Stella as pressed: Space Jockey reads them before it clears them.
- What Stella makes up differs each time: Pitfall II's random numbers, a RAM's bytes at power-on (Video Life), a read of a
  cartridge RAM's write addresses (Crack'ed).
- The picture's place while there is no VSYNC (RESET held down in some games, Maze Craze) is another.
- Stella's debugger, stopped often, disturbs a timer that has run out: Condor Attack, Sea Master, Super Challenge Baseball, Maze
  Craze (PAL) and Quadrun went another way in some runs. Traced over the frames where they did, stopped at the inputs alone, no
  instruction differed.
- Not here: the Supercharger, CompuMate, GameLine, and the pirates' multicarts and scrambled boards.

## The user's part

The rest is A8PicoCart's own. The licence questions are open until something is published: the 2600 design, section 10
(`docs/superpowers/specs/2026-12-23-gb-2600-design.md`).
