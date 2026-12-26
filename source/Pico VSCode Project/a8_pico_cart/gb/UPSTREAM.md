# The Game Boy core: where its code comes from

All of it is under the MIT License: `LICENSE` has every project's notice.
The design: `docs/superpowers/specs/2026-12-23-gb-2600-design.md`, section 4.

| Project | Author, as its notice says | Repository, pin | What is here |
|---|---|---|---|
| Peanut-GB | Mahyar Koshkouei, 2018-2023 | https://github.com/deltabeard/Peanut-GB `d0bcca7` | `peanut_gb.h`: the processor, the memory controllers, the timers, the LCD's modes |
| SameBoy | Lior Halphon, 2015-2019 | https://github.com/LIJI32/SameBoy | parts inside Peanut-GB |
| pico-gameboy | Ilya Maslennikov, 2023 | https://github.com/xrip/pico-gameboy `ef43fce` | `gb_apu.c`, `gb_apu.h`: its `ext/minigb_apu` |
| minigb_apu / MiniGBS | Alex Baines, 2017; Mahyar Koshkouei, 2019 | https://github.com/baines/MiniGBS | where that sound code comes from |
| CrankBoy | its contributors, 2024-2025; Risolvi Productions, 2023-2024; Paul Sorensen, 2023 | https://github.com/CrankBoyHQ/crankboy-app `ca3a78e` | ideas named below; none of its assembly (a Cortex-M7's) |

Read for how the cartridges bank and are told apart, no code taken:
[Pan Docs](https://gbdev.io/pandocs/) (public domain), SameBoy's `Core/mbc.c`,
[mGBA](https://github.com/mgba-emu/mgba) by Jeffrey Pfau (MPL 2.0),
[hhugboy](https://github.com/tzlion/hhugboy) and the
[Mooneye Test Suite](https://github.com/Gekkio/mooneye-test-suite) by Joonas
Javanainen (MIT).

## The files

Unchanged in the commit that imported them, 8c20c30, but for the line ends (LF,
by this repository's `.gitattributes`) and two names, so `git diff 8c20c30 -- .`
shows every edit:

- `peanut_gb.h`: Peanut-GB's `peanut_gb.h`.
- `gb_apu.c`, `gb_apu.h`: pico-gameboy's `ext/minigb_apu/minigb_apu.c`, `.h`.
- `LICENSE`: ours, the five projects' notices over the one licence text. The
  two e-mail addresses in minigb_apu's have `at` for the sign, as
  `tests/check_private.py` lets no address into the repository.
- `gb_core.c`: ours, the glue to the cart (`cvideo.h`): the header's checks,
  the rows of the screen on ANTIC's lines with the made-up line between two of
  them (the greys of its own and the little dither are the user's choice), the
  brightness and Z keys, the frame's end.

## What changed, and after whom

`peanut_gb.h`, 4,045 lines to 1,011. What the cart doesn't use is out: the boot
ROM, interlace and frame skip, 12 colours, the serial and error callbacks, the
library's own interface.

| Now | Before | After |
|---|---|---|
| The address space is a table of 512-byte pieces, `mem`: a byte is one load from it, with the game's sectors in place in the flash, wherever the file has them. Only `$FF00` on is a function | a function for every access, its `switch` by address, a callback for the ROM | ours |
| `__gb_run` runs from event to event (the LCD's next mode, TIMA's overflow, a serial byte). An opcode only counts down `left`; the time is `ev - left`, DIV and TIMA are worked out when they are read. An access to `$FF00-$FF7F` sees its own machine cycle | every opcode adds to the counters of all of them and tests each | CrankBoy's batch |
| The flags are the last result and its operands, worked out when asked for | four bits stored by every opcode | ours |
| The opcodes by macros, a line each; 11 that don't exist lock the processor up and the rest runs on | `gb_error`, then undefined | ours; the hardware (Pan Docs) |
| A line is drawn 16 pixels at a time: two table lookups turn a tile's row into pixels (the second table mirrors it), the palette goes over a word at once | a pixel at a time | CrankBoy's lookup. Its table has the palette in it and is made again when that changes; ours needs no remaking, for games that change it every line |
| The first ten sprites in OAM's order, whatever their X, then by X; drawn from the front, a pixel taken stays taken, also by one that hides behind the background | the ten leftmost, from the back | pico-gameboy; CrankBoy's mask of taken pixels |
| The window starts at the line where LY is WY while it is on | from WY as it was at the frame's start, down | pico-gameboy |
| VBlank's interrupt comes 32 clocks after LY is 144; the others wait for it, as the console takes it first | with it | pico-gameboy, which has no delay in HALT; the wait is ours |
| MBC1's multicarts, MMM01, HuC1, HuC3, Wisdom Tree's, M161. HuC3's clock stands still at what the game writes to its first 8 half bytes (the time), the rest of its memory reads 0: no alarm, no tone; the infrared of both sees nothing | none of them | Pan Docs. An MMM01 is known as SameBoy and hhugboy know it, but a dump with its menu first, which SameBoy turns round, is refused; a multicart as SameBoy knows it; Wisdom Tree's after Pan Docs and mGBA; M161 after hhugboy |
| The bank mask is the file's size; no mapper and over 32K is an MBC3 | the header's size | SameBoy (the second) |
| A STAT interrupt comes when a condition starts to hold and none did; LYC is compared when the LCD is switched on | at each condition; at the next line | the hardware (Pan Docs; mooneye's and Gambatte's tests) |

`gb_apu.c`, 776 lines to 330, on pico-gameboy's register behaviour:

| Now | Before | After |
|---|---|---|
| A mono level 0-60 a scan line, 262 a frame, for POKEY | 16-bit stereo | ours |
| Lengths, envelopes and the sweep go by the 512 Hz sequencer | a counter each, every sample | the hardware (Pan Docs) |
| A period in clocks | a frequency in Hz, by a division | ours |
| A write takes effect at its own time in the frame | the same | pico-gameboy |
| A level is a channel's mean over its scan line; a pitch over half of the lines' rate is its mean | a box over a few samples; the same | pico-gameboy |
| A volume written while the channel plays ("zombie mode") | the same | minigb_apu |
| pico-gameboy's AY and SN76489 output | out | |

## Compiled a second time

The music player's GBS core (`../gbs/gbs.c`) includes `peanut_gb.h` and `gb_apu.c` with macros of its own: `GB_MACHINE`, a header that puts
another machine round the processor, and `APU_LINES`, `APU_SAMPLE` and those beside them in `gb_apu.h`. Without them both files compile to
the same bytes as before the macros were there (2026-12-26, `gb_core.c.obj` and `gb_apu.c.obj` compared).
