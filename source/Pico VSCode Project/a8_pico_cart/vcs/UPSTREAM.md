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
| E7, FE, DPC, CV, UA and 0840 as well; E0 by eight patterns | 2K, 4K, F8, F6, F4, FA, E0, 3F, EF |
| A write takes effect at its bus cycle's end or a clock later; the playfield's at its next pixel | at the cycle's start, 3 pixels early |
| HMOVE by its pulses, also when HMxx or a strobe comes amid them (Cosmic Ark's stars); its 8 black pixels if a register is free | the whole motion at once, no black |
| A copy that has begun goes on after a strobe or NUSIZx, RESPx leaves the main copy out of its line | the whole line anew |
| Paddles, WSYNC past a line's end, a mirrored playfield told at the middle | none |

## Stella

What the 2600 does, down to the cycle, was taken from what **Stella** does, and its table of the boards' byte patterns is
used (`sigs` in `vcs_core.cpp`; Stella credits MESS for most of them), and its test for the extra RAM, a bank's first 128
bytes there twice (Pi2600 wants all 256 the same, which Dig Dug's aren't):

    https://github.com/stella-emu/stella
    Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony and the Stella Team, GNU General Public License v2

None of its code is here: when a write takes effect, how HMOVE's motion and its longer blank depend on the cycle, where a
strobed object appears, and the DPC's functions are written anew from its behaviour.

## The user's part

The rest is A8PicoCart's own. The licence questions are open until something is published: the 2600 design, section 10
(`docs/superpowers/specs/2026-12-23-gb-2600-design.md`).
