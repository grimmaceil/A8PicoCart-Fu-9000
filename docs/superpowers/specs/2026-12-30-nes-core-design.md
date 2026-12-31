# A NES core of our own: the design (2026-12-30)

The user, 2026-12-30: "Is there another more open nes emulator for a future version?", "start the new nes build",
"start the new NES core". Calls of the session are marked **(call)**.

## Goal

The NES's games play as they do in v0.5 or better, on a core that is this fork's and MIT, so that InfoNES (GPL 2 only) and its Pico ports (GPL 3), which can't be
given away together (`NOTICE`, section 8), leave the firmware. Nothing changes for the player: the same files, keys, saves, picture and sound.

**It fails if** a game of the user's plays worse than in v0.5, or if a line of it comes from InfoNES, its ports or another GPL emulator.

## Where it comes from

Written from the NESdev wiki's pages, named at each part. The writer of this core opened none of InfoNES's sources; of the old core only what
`UPSTREAM.md` and this fork's own files say about it was read. The 7800's core (`FW/a7800/`, GPL 3: it follows Pi7800) is the pattern for the *shape*, no source of lines.
What is there and ours (MIT), and stays: the 6502 (`a5200/cpu52.h`), the boards and the views over flash (`nes_video.c`), the packing of a line
(`nes_pack`), the levels (`nes_level`), the session, the pads and Arkanoid's knob.

## Considered

- **InfoNES's author asked for another licence:** settles one half; the ports are GPL 3 all the same, and it waits on others.
- **An MIT or BSD emulator ported** (fixNES, ObaraEmmanuel/NES, LaiNES, agnes): made for a PC, dot by dot, RGB, the ROM in RAM; what is left after the port is little
  more than what NESdev says.
- **Our own, by lines, on the shared 6502: taken.** The parts that are hard on this chip are done and proven; what is missing is the picture chip and the voices.

## What it is

Two files, `FW/nes/nes.c` (the 6502's memory, the picture chip, the frame, the pads) and `FW/nes/apu.c` (the voices), one header. All of it runs from RAM (`.ov_nes`, a slot of 36,440
bytes, of which today's core uses 11,632 and runs its 6502 from flash): no cache misses for code.

**The 6502.** `cpu52.h` with the NES's memory (`CPU_MEM`) and without decimal mode (one macro; the 5200's and the 7800's code stays the same to the byte). The program
is read through a pointer into the 512 bytes it is in; an instruction near their end, or after a bank switch, looks again.

**Time.** A line is 341 dots, 113 2/3 of the 6502's cycles, for every board (today: 114, but for six boards). The 6502 runs a line at a time, up to the next thing that has a
time: the line's end, MMC3's clock, an interrupt of the voices or of a board's counter. Everything else is done when somebody looks: a read of `$2002` compares the clock with the dot of
sprite 0's hit; **a write that changes the picture first draws the line up to the beam**, a tile at a time as the chip fetches them. So a split in the middle of a line shows where the NES shows it.

**The picture.** Every second frame is drawn, as today (HIP needs two fields a picture). A tile is two table reads, then four pairs of pixels from a table made when the palette changes; the
64 sprites are sorted into the lines once a frame, 8 a line as on the chip. The line goes to `nes_line` in greys, as today.

**The sound.** Each voice steps its own timer through the line and adds up what it puts out: the mean over the line, exactly, without the phase arithmetic of today's core. A write to a
register first brings the voices up to that cycle. The voices get the Atari line's 114 cycles, so that the pitch stays right; the frame counter and the sample channel run on
the 6502's cycles, since programs time by them. The weights of the voices stay ("NES sounds good").
`$4011`, the sample channel's level by hand: a stream of writes (under 2,000 cycles apart) is a sample and is heard; one that stands alone moves the zero of the samples, and makes no step. The
user on Klax, 2026-12-30: "bit banging all the audio". It writes 0 before every hit, from 122: 80 of the player's levels, which has 60, so the voices beside it were cut off with it.

**Boards.** `nes_video.c` keeps them; the names it took from InfoNES go. The counters say when they will hit, so their interrupt comes in its cycle, not at the next line. MMC3's clock
comes by the chip's rule: dot 260 with the sprites' tiles at `$1000`, dot 324 with the background's there, none with both in one table.

## What the whole set taught (2026-12-30)

The twelve games of the cart passed; of the 826 of the NAS's 857 that `nes_check` takes, about 20 hung on the first version. Six rules of NESdev's were missing, each now in the core with its test (`tests/nes/test_irq.cpp` but for the last), each named on
[Tricky-to-emulate games](https://www.nesdev.org/wiki/Tricky-to-emulate_games) or the chip's own page:

- **`$2002` read around the blank's start** (PPU frame timing): an instruction over the end of line 240 reads the flag before the NMI is taken; a dot too soon it loses both. The NMI is taken after the first instruction that ends two cycles or more after the flag
  (CPU interrupts). Without it: Ms. Pac-Man, Toobin', G.I. Joe, 720.
- **The NMI switched on in the blank** comes after the next instruction: Adventures of Lolo 2, Spelunker, Yoshi, RoadBlasters, Family Feud, Bard's Tale, Addams Family.
- **`CLI` and `PLP`** let an interrupt in an instruction later, `RTI` at once: Break Time, Vegas Dream.
- **`STA $4000,X` reads before it writes**, which acknowledges the frame counter's interrupt at `$4015`: Ironsword.
- **`$2003` is 0 again** after each line with the picture on: Dusty Diamond's All-Star Softball.
- **RAMBO-1's interrupt comes 4 cycles after its clock** (its page), MMC3's at once: Klax writes `$2006` by it just past dot 256's count of the rows. v0.5's one wrong line there is gone (`test_fetch.cpp`).

And one in the boards: **Alien Syndrome**'s header says MMC3, its board (Tengen's 800037, mapper 158) picks the name tables by the graphics banks' bit 7, as 118 does. Known by its CRC-32 now, and 158 taken as 118: v0.5 showed it without walls and scores.
Left: Stadium Events (CRC 63968624) is a damaged dump, `$22` in its program stops a real 6502 too (World Class Track Meet is the same game, whole); the Pro Action Replay is a cheat device that wants its own hardware; Krazy Kreatures `[a1]`, a changed dump.

## Left out (call)

As today: PAL games' speed, the colour emphasis bits, the boards `nes_check` refuses, expansion sound. Not modelled: `$2007` while the picture is drawn, MMC3 clocked by `$2006`, the
sprite overflow's fault, bus conflicts (but 144's). MMC2's latches aren't followed in a frame that isn't drawn.

## To beat (v0.5)

| | v0.5 | wanted |
|---|---|---|
| ms a frame, 250 MHz, all in RAM, the flash's misses (Super Mario Bros 3, Contra, Tetris) | 9.3, 9.4, 8.9 | less |
| RAM code; flash | 11.6 KB; about 57 KB | under 36,440 bytes; less |
| lines of source | 8,900 | about 600 |

## Steps, each with its proof

1. **The core on the PC**, beside today's, not in the build: the seven tests of `tests/nes/` on it (the boards, the IRQs, the latches and counters, the read-modify-writes, the knob, the voices and their mean),
   what the old core was held to and NESdev says otherwise put right in the test, not in the core.
2. **The user's games** against v0.5's core on the PC: pictures side by side, the sound's levels, on the same pads.
3. **The time**, on a simulated M0+ with the flash's cache (`tests/cores/arm.mjs`), against the table.
4. **The switch:** the new core in the build, InfoNES out of it and out of the tree, `NOTICE`, `LICENSE`, the documents. The gates. v0.5 is the way back.
5. **v0.5.1** on a cart, on the user's yes. Their ears and eyes decide.
