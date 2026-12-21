# NES cartridges with bank switching, read in place from flash

Design, 2026-12-21. Nothing here is built or measured. Groundwork with the
source cites and the census of the owner's games:
`2026-12-21-nes-mapper-engine-notes.md` (same folder). State of the fork:
`docs/SESSION-2026-12-21-NES.md`.

## Intent

A8PicoNES plays mapper-0 games of up to 40,976 bytes. The owner wants "a
flash based cart engine like the atari cart engine": NES cartridges with bank
switching, of any size the drive holds, served from the cart's flash the way
the cart's own engine (`bigcart.h`, `bc800.S`) serves Atari cartridges. The
three games the owner put on the cart are the first targets: Super Mario
Bros / Duck Hunt (mapper 66), Contra (mapper 2), Tetris (mapper 1).

## The owner's decisions (2026-12-21)

- **Only what the NES sees is mapped.** The NES's CPU sees 32K of cartridge
  program at a time and its picture chip 8K of graphics: the engine keeps a
  view of those windows and nothing more, whatever the file's size.
- **No RAM buffer for ROM.** "We are not managing bus timing dictated by the
  NES since it's emulation ... probably don't need a ram buffer at all." ROM
  bytes are read in flash. RAM is used only where the real cartridge has RAM
  (graphics RAM, save RAM), which the emulator already allocates.
- **The file's sectors are mapped to a lookup table before launch.** Every
  512-byte sector of the file gets its place in flash recorded once, at open;
  a bank switch only indexes that table.

## Goals

1. Mappers 2, 3, 7, 66 and 1 (first step), then 4 (MMC3) on the same tables.
2. No copy of ROM into RAM; RAM use independent of the game's size beyond the
   sector table.
3. Mapper 0 games keep working. They get slower by the lookups and by
   graphics read in flash: the gate below says by how much is acceptable.
4. Core 1, the cart's timed functions and the pin behaviour are untouched:
   the identity check, the pin-watched firmware simulation and the bench
   before any hardware build, as for the first build.
5. A speed measurement on the real machine decides each step, as the first
   build's gate did.

## Non-goals

Battery saves written to the drive (the save RAM works within a session
only), other mappers, colour, PAL work, the Famicom Disk System, fixing
wrong headers (a file whose header and size disagree is refused with a
message).

## Constraints

- One core for the emulator; about 18% speed to spare with mapper 0 on the
  owner's 800XL (v0.0.1). Flash reads hit the 16 KB XIP cache or miss; a miss
  costs far more than a hit (13.7 ms a frame on hardware against 9.6 ms in
  the simulator, which models no misses). Graphics read in flash add misses
  in the picture's inner loop: this is the number to measure first.
- About 34 KB of `cart_ram` is spare in a NES session (97,080 of 131,072
  used); about 9 KB of RAM outside it.
- The iNES header is 16 bytes, so program banks and graphics banks start 16
  bytes into a file sector. A tile is 16 bytes and graphics start at file
  offset 16 + a multiple of 512, so a tile never straddles a sector. An 8K
  program bank does: its last 16 bytes are in a 17th sector.
- The emulator reads program ROM in one place (`K6502_rw.h`, through
  `nes_prg`) plus the sprite-DMA copy. It reads graphics through `PPUBANK[]`
  1K pointers in the picture code (`InfoNES.cpp`: the background, the
  sprites, sprite 0's hit) and in `$2007` reads (`K6502_rw.h`).

## Approaches

| | |
|---|---|
| **Views of the visible windows over a sector table, both program and graphics in flash** | **Chosen** (the owner's). One mechanism for every mapper and size; no ROM in RAM; the picture code is edited to fetch tiles through the view. |
| Graphics copied to RAM, program in flash | Serves 395 of the owner's 858 files and refuses the rest (graphics ROM over 32K); needs a second mechanism for MMC3. Dropped. |
| A contiguous copy of the game written into flash at launch | Plain pointers, no lookups, but a flash write of up to 1 MB at every launch with the Atari unserved meanwhile. Dropped. |

## The design

**The sector table, made at open.** `nes_open` walks the file once (as
`bigcart.c` collects a cartridge's sectors) and records each sector's place
in flash: 2 bytes a sector, the cart's own form since v0.3.13 (a slot number
in the flash file system, turned into an address by a shift and the base).
A 1 MB game is 2,049 entries, 4,098 bytes of `cart_ram`. The limit is what
fits beside the session's other data (the builder states it; over it, the
menu's message). The mapper-0 path uses the same table: `sec[81]` goes.

**The program view.** Four slots of 8K (`$8000`, `$A000`, `$C000`, `$E000`),
each with its own 17 words: word i is where that slot's bytes `512i - 16` on
are in flash, less the address, so a read is one index and one add as today,
with the slot's row chosen by the address's top bits (about 2 cycles more
than `nes_prg`'s 11; my estimate, to be counted in the compiled code). No
piece is ever put together in RAM: where two banks meet inside a sector each
slot's row simply points at its own sector. A switch of an 8K slot fills 17
words from the sector table (a 16K switch 34): a few hundred cycles, on a
register write.

**The graphics view.** Eight slots of 1K, each two or three words (a 1K bank
lies in up to three sectors because of the 16-byte shift), indexed by the
tile's address: the picture code asks for a tile's 16 bytes and gets a
pointer good for those 16 bytes. Every `PPUBANK[...] + offset` in the
picture code and the `$2007` read becomes that fetch. A switch of a 1K slot
fills its words from the sector table. Games whose graphics are RAM on the
cartridge keep `PPUBANK` pointing at RAM exactly as today (one test of the
cartridge's kind, outside the inner loop).

**Mappers as a table of types.** Like `bigcart_type_t`: a row per mapper
with its register decode (which writes switch what), slot sizes, mirroring
control, and for MMC1 its serial register, for MMC3 its bank-select and
scanline counter. Upstream's mapper files are the reference for behaviour,
not taken as they are (they assume contiguous ROM pointers). A host test
runs each type against an independent model, as `test_bigcart.c` does: for
random register writes, every address in both windows reads the byte the
model says, with the file's sectors scattered.

**Steps, each ending at a measurement or a check on the real machine:**
1. The sector table and the slot views for the program, mapper 0 unchanged
   in behaviour: measured against v0.0.3 (`/NESTIME.TXT`).
2. Graphics through the view for mapper 0 (still no switching): the cost of
   tiles from flash, measured. This is the gate for everything after it.
3. Mappers 2, 3, 7, 66: Contra and Super Mario Bros / Duck Hunt.
4. Mapper 1: Tetris.
5. Mapper 4 (MMC3), with its scanline interrupt.

## Tests

Host: the type table against the model; the views with scattered sectors,
16K and 32K and banked files; `nes_host` playing each of the three games to
pictures. Firmware simulation: a banked game on the real UF2, every pin
watched, the window compared with the host's picture. Identity check, bench,
then the owner's machines.

Test games come from the owner's NES folder, read only, by `NES_ROM`-style
variables. **No ROM image and nothing made from one is ever in the repo:
only CRCs** (the owner, 2026-12-21): a test names the game it wants by CRC
and size, checks the file it was given, and prints SKIP without one.

## Left to the builder

The exact word layout of a slot's row and of the tile fetch; whether rows
are filled on a switch or kept ready per bank where RAM allows; the size
limit; the order of the simple mappers.

## The read check (the owner, 2026-12-21: before the game is launched)

The walk that builds the sector table also reads every sector at the
session's flash clock (125 MHz) and compares it with a read at the menu's
clock; a sector that differs refuses the game with the menu's message, as
Atari cartridges are checked.

## Settled after the builder's read (my calls, from the owner's standing rules)

- **Behaviour is the documented hardware's, not upstream's**, where they
  differ (the owner's rule: copy documented or measured behaviour). The host
  test's model encodes the hardware: MMC1 ignores a write on the cycle after
  a write; MMC3's counter clocks as the picture chip's address line does.
  Bus conflicts on mappers 2, 3, 7, 66 are not modelled (licensed games are
  written to avoid them).
- **Reads past one tile through one pointer go.** Two places in the picture
  code do it (sprite 0's hit walk for 8x16 sprites, and the background at
  fine Y 8-15, which reads up to 23 bytes on): each row is fetched as the
  draw code and the real chip do, by tile and plane. This can move sprite 0's
  hit line by the difference from upstream's quirk; `nes_host` pictures of
  the mapper-0 games before and after are compared.
- **Every program read is a byte at a time**, so four slots of 17 words need
  no RAM piece, and `nes_map`'s piece for 16K games goes.
- **The read check is the NES's own code** in the NES's files: the cart's
  `bigcart.c` stays as merged (its preflight is among the timed functions the
  identity check pins).

## The gate (to confirm with the owner)

On the owner's 800XL, two minutes of play of the step's test game(s): **0
underruns** in `/NESTIME.TXT` (the Atari never repeats a field) and a mean
busy time recorded beside the last build's. The first build's 14 ms bar was
for the bare emulator; v0.0.1 measured 13,692 us, so a mean bar would leave
0.3 ms and the lookups alone would fail it while the picture stays whole.
`/NESTIME.TXT` of v0.0.3 is the baseline and is read before step 1.
