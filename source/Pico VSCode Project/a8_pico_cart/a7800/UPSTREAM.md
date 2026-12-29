# The Atari 7800 core: whose work it stands on

`a78.c`, `a78_pic.c`, `a78_open.c` and `a78.h` are A8PicoCart's own code in the shape of **Pi7800**, by Ivan Vettori, an Atari 7800 emulator
for the Raspberry Pi Pico:

    https://github.com/ivanvddr/Pi7800
    commit 97ee64f
    Copyright (C) 2026 Ivan Vettori, GNU General Public License v3.0

No file of it is here as it was. But the core was written after reading it and follows it, so it is under its licence: `LICENSE`. Each file's
head keeps the copyright, and says it was modified and how (GPL-3 section 5a).

## What is Pi7800's

- MARIA a line at a time: the lists of lists and the display lists walked, 160 cells of 5 bits, the cycles they take from the 6502, the lists'
  interrupts, the holes in the graphics' addresses.
- The registers' places and which way each of them reads, the buttons' lines (one or two), the RIOT's timer, the TIA's two voices.
- The boards told by the file's header, and which of them have RAM, a POKEY or a fixed bank.

## What is different, and why

Pi7800 draws for a display of its own, from banks copied to RAM, at 300 MHz. Here the host is an Atari whose chips are the 7800's relatives (the
GTIA has MARIA's colour bytes, POKEY plays the voices), the game is in the cart's flash, and a field has 16.7 ms.

| Here | In Pi7800 |
|---|---|
| The 6502 is the cart's own, the 5200's (`../a5200/cpu52.h`) | its own, pages by a table |
| The game read in place from the flash, 512 views of 128 bytes | 16K banks copied to RAM |
| The picture as ANTIC's bytes, players, and colours written again inside the line (`a78_pic.c`); mode F for the 320-pixel lines | RGB565 for a TFT |
| The fields, the stream of 6502 code and core 1's loop are the 5200's (`../a5200/`) | none |
| Two TIA voices on two POKEY voices, a level a line; a cartridge's POKEY is the Atari's own | samples, a POKEY emulated |
| A field with no time to be drawn is run without its picture: the game keeps its speed and its sound | frames drawn as they come |
| The start's memory is empty, no BIOS | the same |

The core is compared with Pi7800 picture by picture: 58 games, 3,000 frames each, all the same.
