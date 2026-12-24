# A flash-based NES cartridge engine: groundwork notes

2026-12-21. Notes for a design conversation with the owner. **Not a design:
nothing here is chosen, built or measured on hardware.** Three read-only
surveys (the cart's cartridge engine, the emulator's mapper interface, the
owner's games), checked at the source where they disagreed.

`FW` = `source/Pico VSCode Project/a8_pico_cart`. "Upstream" = pico-infonesPlus
at the commit `FW/nes/infones/UPSTREAM.md` pins (9be9fbf); its
`infones/mapper/InfoNES_Mapper_NNN.cpp` files are **not in this tree** (only
mapper 0's is), so their line numbers below are upstream's. INFERRED marks
what was reasoned, not read or measured. Line numbers are of branch `nes` at
905fbad and will shift.

## What was asked

The owner, 2026-12-21: "get ready to start working on a flash based cart
engine like the atari cart engine" (`docs/history/SESSION-2026-12-21-NES.md:74-87`).
That is: NES games with bank-switching mappers, their ROM read in place from
the cart's flash file system (512-byte sectors scattered in flash), the way
`FW/bc800.S` and `FW/bigcart.h` serve Atari cartridges.

Today the cart plays mapper 0 only:

- `nes_check` refuses any mapper but 0, any CHR but 8K, any PRG but 16K or
  32K, a trainer, and a file whose size is not exactly header + PRG + CHR
  (`FW/nes_video.c:159-176`).
- `nes_open` refuses a file over `NES_FILE_MAX` = 40,976 bytes, 81 sectors
  (`FW/nes_video.h:37-38`, `FW/atari_cart.c:2318`).
- `nes_start` copies exactly 8,192 bytes of graphics to RAM
  (`FW/nes/nes_port.cpp:56-57`).
- The mapper table has one row (`FW/nes/nes_mapper0.cpp:15`).

The three games the owner put on the cart are mappers 66, 2 and 1 (below):
all three are refused today.

## How the Atari cartridge engine works (what to copy)

Source: `FW/bigcart.h`, `FW/bigcart.c`, `FW/bc800.S`;
`docs/400-800-PORT.md:2728` on ("One engine for every cartridge").

**A type is a row of data.** `bigcart_type_t` (`FW/bigcart.h:64-85`, the
table from `:109`): bank size, image size, layout (what a bank is at
$8000-$9FFF and $A000-$BFFF, `:40-50`), trigger (what switches, `:51-57`),
masks, an optional small value-to-bank map (`:87-95`), the menu's name. Three
pure functions read a row: `bc_rule` (trigger value to new state, `:276-288`),
`bc_view` (state to view number, `:297-301`), `bc_src` (a view's byte to the
image offset, `:315-331`). The header needs no Pico, so `tests/test_bigcart.c`
runs every type through the same code against a separately written model.

**A view is rows of piece addresses.** A row is 20 words (`:361`); words 0-16
each hold where the 512 bytes of that part of the 8K are, less their offset,
so a read is `row[(o + hdr) >> 9] + o` (`:353-360`, `FW/bc800.S:30-43`).
Seventeen words because a CAR's 16-byte header puts an 8K's byte 0 sixteen
bytes into its first sector: an 8K touches 17 sectors. A word names a file
sector in flash, the block of $FF, RAM, or a **piece**: 512 bytes put
together in RAM where two banks meet inside one file sector or a byte is
patched (`bc8_piece`, `:436-448`; `bc8_build`, `:451-499`). 8K and 16K banks
never need a piece (the 17th word takes up the header); only 4K banks do
(`BC8_PIECES` 18, `:387`).

**A switch is one word.** `bc8_build` makes a 256-word table, value to view
address (`:494-497`); core 1 loads `lut[v]` and stores it to the one shared
pointer (`FW/bc800.S:886-891`); core 0 reloads the pointer at the first read
after a cycle that was not the cart's (`:286`). Bounty Bob, whose trigger is
a read of the cart itself, instead copies nine words into the view in sight
(`FW/bc800.S:789-799`).

**The file's sectors.** `bc_list` (`FW/bigcart.c:165-189`, static): for each
512 bytes one `f_lseek` and a 1-byte `f_read` (FatFs is `FF_FS_TINY`, so
`fil->sect` is then that sector), `flash_fs_sector_offset` gives its place
(`FW/flash_fs.c:190-198`). The list is 2 bytes a sector: the 512-byte slot
number from `HW_FLASH_STORAGE_BASE` (`FW/flash_fs.h:25`). The same pass sums
the bytes as FatFs reads them.

**The preflight.** `bc_check` and `bc8_preflight` (`FW/bigcart.c:128-142,
194-207`): RAM code, interrupts off, the flash at 125 MHz, every byte read
through the uncached window by the list, sums `s1 += byte; s2 += s1`
(`FW/bigcart.h:338-351`) against FatFs's; 4 passes, 1 over 2 MB; about 0.25 s
a MB a pass (`:531-536`).

**The cached window, measured on the owner's board** (`FW/bigcart.c:63-75`):
a byte the XIP cache has costs 2 cycles, as RAM; a miss 56-57; the cache is
16K, 2 ways, 8-byte lines. An XL/XE's views use the cached window (`:222`).

**The lookup's cost in `bc800.S`:** 4 cycles of arithmetic, 2 for the row
word, 2 for the byte; 2 more for the shared pointer on a first read
(`FW/bc800.S:65-70, 259-267, 286-287`). Everything is in registers.

What carries to a NES engine:

| From the cart | In NES terms |
|---|---|
| a const row a type, pure functions, a host test against a separate model | a row a mapper (slot sizes, fixed banks, register masks); INFERRED: MMC1 and MMC3 hold more state than a bank number, so they also need a small write function |
| a row of 17 words an 8K | `nes_prg[65]` already is one view in this form (`FW/nes_video.c:8-36`) |
| a switch = words made at load, stored at run time | a switch rewrites table words inside the emulated write, on core 0: no shared pointer, no race |
| pieces where banks meet inside a sector | the 16-byte iNES header makes the same seams (below) |
| the 2-byte sector list, `bc_list` | the NES list is 4 bytes a sector today (`FW/atari_cart.c:2271, 2320-2327`) |
| the preflight | none today, on purpose (`FW/atari_cart.c:2290-2297`: the emulator's own code runs from the same flash at 125 MHz) |
| a made-up test cartridge of every type (`tests/mkbigtest.py`, `tests/run_tests.sh:74`) | made-up bank-switched iNES files; the host build of the core is `tests/nes/` |

What does not carry: everything timed to the Atari's bus cycle (two samples
of the address, the sample point, the 48-49 cycle flash wait,
`FW/bc800.S:45-135`); core 1's bank side, its 16K buffer and the 2,048-cycle
stay (`FW/bc800.S:137-228`); RD4/RD5, the flags word, bank 3's RAM rows, the
$9FFC patch; the XEX read-ahead (it needs core 1). In a NES session core 1
runs the unedited `emulate_video`.

Two cart files matter if code is shared: `bc_list` and `bc_check` are static
in `FW/bigcart.c`, and `tests/engine_identity.py` pins
`bc8_preflight.constprop.0`, `bc_ssi` and `bc_leave` to the cart's own build
(`docs/superpowers/plans/2026-12-19-nes-grey-first-build.md:20`). `nes_run`
already calls `bc_env_init`, `bc_ssi`, `bc_leave` (`FW/atari_cart.c:2371-2395`).

## The emulator's mapper interface today

**The table.** `MapperTable[] = {{0, Map0_Init}, {-1, NULL}}`
(`FW/nes/nes_mapper0.cpp:15`); `InfoNES_Reset` finds the number and calls its
init (`FW/nes/infones/InfoNES.cpp:718-758`). The prototypes of every upstream
mapper are already in `FW/nes/infones/InfoNES_Mapper.h` (`:140-365` for 1, 2,
3, 4, 7, 11, 66, 71).

**The hooks** (function pointers a mapper's init sets):

| Hook | Called | Site |
|---|---|---|
| `MapperWrite` | a write to $8000-$FFFF | `FW/nes/infones/K6502_rw.h:577` |
| `MapperSram` | after a store to $6000-$7FFF | `K6502_rw.h:565-569` |
| `MapperApu`, `MapperReadApu` | $4018-$5FFF | `K6502_rw.h:560`, `:231` |
| `MapperHSync` | every scan line, after the line's CPU slice | `InfoNES.cpp:1165` |
| `MapperVSync` | once a frame | `InfoNES.cpp:1306` |
| `MapperPPU` | each background tile, only if not mapper 0's stub | `InfoNES.cpp:762, 1626, 1685, 1768` |
| `MapperRenderScreen` | twice a drawn line | `InfoNES.cpp:1507, 1804` |
| `MapperSprPPU` | null but for mappers 9 and 10 | `InfoNES.cpp:706, 2077` |

Mapper 0's stubs are 2-4 bytes each and serve every hook a mapper does not
use.

**Program ROM: one expression.**
`*(const BYTE *)(nes_prg[(wAddr - 0x7FF0) >> 9] + wAddr)` at `K6502_rw.h:120`,
and the same in the sprite-DMA loop (`:509-514`, 256 bytes). Entry k covers
CPU $7FF0 + 512k on; `nes_map` fills it as `sec[s] - 512s + 16 - $8000`
(`FW/nes_video.c:25-37`). `ROM` is NULL and `ROMBANK[]`, `ROMPAGE`,
`ROMLASTPAGE` are dead (`FW/nes/nes_port.cpp:59`, UPSTREAM.md local edit 5):
an upstream mapper file taken unchanged would read through NULL.

Counted in the kept v0.0.3 ELF (`.superpowers/keep-2026-12-21/builds/`,
disassembled for these notes; a static count, not a timing):

- The opcode fetch in `step()` has the lookup inline: `ldr` (the constant
  -$7FF0, literal pool), `ldr` (the table's address, from the stack), `adds`,
  `asrs #9`, `lsls #2`, `ldr`, `ldrb` = **11 cycles** on a cache hit, 15 with
  the $8000 test and its branch.
- `step()` has 24 inline copies of the lookup and 143 calls of the
  out-of-line `K6502_Read`; through the call a ROM read is about 28 cycles
  (call, push, test, the same 11, branch, pop).
- Upstream's warning stands (`K6502_rw.h:82-100`): this branch runs about
  16,000 times a frame; 5 cycles added cost them about 0.3 ms a frame, and
  added code pushed the opcode dispatch's conditional branches out of reach.
  Any change to the expression must be disassembled again.

**Graphics: `PPUBANK[16]`, 1K pointers.** 0-7 the pattern tables, 8-11 the
name tables, 12-15 the rest of PPURAM. `InfoNES_SetupPPU` points all 16 into
the 16K PPURAM (`InfoNES.cpp:834-835`); mapper 0's init then points 0-7 at
`VROM`, the 8,200-byte RAM copy. Every pattern read has one form,
`PPUBANK[(ch >> 6) + bankOfs] + ((ch & 63) << 4) + row`, then two bytes 8
apart:

| Read | Site |
|---|---|
| background, left block / main loop / right block | `InfoNES.cpp:1595-1598`, `:1647-1653`, `:1734` |
| sprites | `InfoNES.cpp:1933-1937` |
| sprite 0 hit: the sprite's row, the background under it | `InfoNES.cpp:2154-2155`, `:2168-2169` |
| sprite 0 hit line: walks 8 or 16 rows with `data += stride` | `InfoNES.cpp:2277-2301` |
| $2007 read | `K6502_rw.h:141` |
| $2007 write to a pattern table | `K6502_rw.h:406-408` (allowed when the bank is outside `VROM`..`VROMLimit`) |

Facts that save work:

- **CHR-RAM games need no new RAM.** With no CHR ROM the pattern tables stay
  the bottom 8K of PPURAM (`InfoNES.cpp:834-835`; `PPURAM_SIZE` 0x4000,
  `InfoNES.h:25`; `CRAMPAGE`, `InfoNES_Mapper.h:42`) and
  `byVramWriteEnable` is set (`InfoNES.cpp:848`). The 8,200-byte buffer is
  then unused. (In every CHR-ROM game that bottom 8K of PPURAM is idle.)
- **SRAM is there already:** 8,192 bytes in `NES_HEAP` (`FW/nes_video.h:33`),
  cleared in `nes_start`, read and written through `SRAMBANK`
  (`K6502_rw.h:565`). `SRAMwritten` is set (`:566`) and read by nothing.
- `InfoNES_SetupChr` is empty (its body is under `#if 0`,
  `InfoNES.cpp:2318-2325`): the call every upstream mapper makes after a CHR
  switch does nothing.
- Mirroring: `InfoNES_Mirroring(n)` rewrites `PPUBANK[8-11]`
  (`InfoNES.cpp:859-879`); it serves every mapper as it is.
- IRQ: `IRQ_REQ` (`FW/nes/infones/K6502.h:53`), `K6502_Set_Int_Wiring`
  (`K6502.cpp:601`).

## What each common mapper needs

Upstream's files, read at the pinned commit. All set `MapperWrite` to their
own, every other hook to mapper 0's stub and `SRAMBANK = SRAM`. Only mapper 4
uses another hook (`MapperHSync`).

| Mapper | Upstream file | State | Program | Graphics | Mirroring | IRQ |
|---|---|---|---|---|---|---|
| 2 UxROM | `_002.cpp`, 63 lines | none | write: 16K at $8000; last 16K fixed at $C000 (`:43-46, 55-63`) | CHR RAM | header | none |
| 3 CNROM | `_003.cpp`, 94 | none | fixed, as mapper 0 | write: one 8K bank | header | none |
| 7 AxROM | `_007.cpp`, 70 | none | write bits 0-2: one 32K bank | CHR RAM | write bit 4: one screen | none |
| 66 GxROM | `_066.cpp`, 96 | none | write bits 4-7: 32K (`:70-81`) | bits 0-3: 8K (`:84-94`) | header | none |
| 11 Color Dreams | `_011.cpp`, 96 | none | bits 0-1: 32K | bits 4-7: 8K | header | none |
| 71 Camerica | `_071.cpp`, 77 | none | as mapper 2, the register at $C000-$FFFF | CHR RAM | header | none |
| 1 MMC1 | `_001.cpp`, 448 | a 5-bit serial shift register, four registers, about 44 bytes as written | 16K at $8000 with the last fixed, 16K at $C000 with the first fixed, or 32K (`:401-446`) | 4K or 8K banks; CHR RAM in 4K pages | register 0 | none; SRAM at $6000 |
| 4 MMC3 | `_004.cpp`, 535 | 8 registers, bank numbers, 6 IRQ bytes, about 46 bytes | two 8K banks free, the last 8K fixed, the second-last at $C000 or $8000 by bit 6 (`:417-431`) | two 2K and four 1K banks, the halves swapped by bit 7 | $A000 bit 0 | a counter clocked once a scan line (`Map4_HSync`, `:382-412`) |

**Program banks in the flat table.** An 8K slot s (CPU base $8000 +
$2000 s) always covers 17 entries, 16s to 16s + 16. Entries 16, 32 and 48 are
**seams**: each holds the last 16 bytes of the lower slot and the first 496
of the upper (the header's 16 bytes again, as on the cart). In the file, 8K
bank n is sectors 16n to 16n + 16. Where the two banks at a seam follow each
other in the file the seam is simply a file sector; where they do not it must
be a 512-byte piece in RAM, as `nes_map` makes for a 16K program's mirror
today (`FW/nes_video.c:32-36`). With `sec'[s] = sec[s] - 512s` kept from the
load, an entry is `sec'[16n + i] + (16 + 8192n - base)`: a load, an add, a
store.

| Mapper | A switch rewrites | Seams | RAM pieces |
|---|---|---|---|
| 7, 66, 11 | all 65 entries | none (a 32K bank is consecutive in the file) | 0 |
| 3, 0 | nothing | the 16K mirror's, at load | 0 or 1 |
| 2, 71 | entries 0-31 | 32: 16 bytes of the new bank's end before the fixed bank's 496 (copied once): a 16-byte copy a switch | 1 |
| 1 | 16K at $8000: as mapper 2. 16K at $C000: entries 33-64 and a 496-byte copy into seam 32. 32K: no seam | 32 | 1 |
| 4, bit 6 clear | R6: entries 0-15 and 16 bytes into seam 16. R7: entries 17-31, 496 bytes into seam 16, 16 into seam 32. Seam 48 is a file sector | 16, 32 | 2 |
| 4, bit 6 set | R6 at $C000: entries 33-47, 496 bytes into seam 32, 16 into seam 48. R7: as above | 16, 32, 48 | 3 (1,536 bytes) |

INFERRED costs, not measured: a rewritten entry is about 6 cycles, so 8K is
about 100 cycles, 16K 200, 32K 400 (1.6 us). A 16-byte copy is some tens of
cycles. A 496-byte copy from flash the cache has not got is 62 cache lines,
about 15-30 us. How often games switch is general knowledge, not traced: a
few to a few tens of times a frame; 100 switches of 32K a frame would be
0.16 ms.

**The other table shape** (the cart's row, a slot at a time): 68 entries, 17
a slot, index `((a - $7FF0) >> 9) + (a >> 13) - 4`. No seam is shared, so
**no piece ever** for 8K-aligned banks and no copy at a switch; a switch is
17 words a slot. Its price is two instructions (`lsrs`, `adds`) in every ROM
read, 2 cycles on the 11 counted above (INFERRED from the instruction set;
not compiled). At upstream's 16,000 reads a frame that is about 0.13 ms a
frame.

**Upstream behaviours to know before copying a file** (each is upstream's,
not the hardware's):

- Bank numbers are reduced with `%` (`_002.cpp:58`, `_003.cpp:81`,
  `_007.cpp:61`, `_066.cpp:75, 85`): a divide call on this CPU. Every PRG and
  CHR size in the owner's folder is a power of two but Action 52's, so a mask
  serves.
- `_003.cpp:81` divides by the CHR size: a mapper-3 file with no CHR ROM
  divides by zero.
- `Map4_Write` redoes all program and graphics banks at every $8000 write
  (`_004.cpp:252-256`), and games write $8000 before every $8001.
- MMC3's counter is clocked after the line's CPU slice (`InfoNES.cpp:1165`),
  not at the PPU's dot 260: INFERRED, a raster split can sit a line off.
- MMC1 (`_001.cpp:214-248`) resets its shift register when the register
  address changes rather than ignoring writes on consecutive cycles, and
  ignores the RAM-enable bit.
- No bus conflicts are modelled (2, 3, 7, 66 take the byte as written).
- The save-state functions in `_001.cpp` and `_004.cpp` are not needed.

## The hard part: graphics in flash

Program bytes are fetched one at a time by an interpreter that already costs
tens of cycles an instruction. Graphics are read in the picture's inner loop,
33 background tiles a line plus the sprites, and the three biggest mapper
families switch them in 1K, 2K, 4K or 8K banks.

**Where a tile lies.** CHR starts at file offset 16 + PRG, PRG a multiple of
16,384, so tile n starts 16(n + 1) bytes into a sector: a sector is 32 tiles
and **a tile never straddles a sector**. A 1K bank (64 tiles) is three runs:
tiles 0-30, 31-62, 63. So `PPUBANK`'s 1K pointers cannot point into flash as
they are: a 1K bank is never one contiguous run.

Worked out for these notes from the same arithmetic (not run):

- An 8x16 sprite uses tiles ch (even) and ch + 1; the pairs 30/31 and 62/63
  of each 1K bank lie in **different sectors**. The sprite path adds 16 to
  reach the second tile (`InfoNES.cpp:1934`, `:2154`) and the sprite-0 line
  walk steps `data` through both (`:2280-2301`): in place, those three sites
  must index the second tile, not add to the first's address.
- The known over-read (plane 1 at `data[8]` with a fine Y of 8-15,
  `FW/nes_video.h:34-36`) would run up to 8 bytes past a tile into whatever
  flash follows its sector: a wrong byte in a state that is already a glitch,
  not a fault, as long as the address is inside the XIP window.

**The ways to serve them:**

- (a) **Copy to RAM at a switch** (today's scheme, extended). INFERRED: 1K
  cold from flash is 128 cache lines, 40-50 us; 8K about 350 us. An MMC3 game
  with a status-bar split sets six registers twice a frame: 0.5-0.8 ms a
  frame. Keeps the 8,200 bytes.
- (b) **Copy the whole CHR ROM to RAM at load**, switch by `PPUBANK` pointers
  as upstream does. No picture code changes. Fits only what the spare RAM
  holds: 32K (16K for two of the three games on the cart).
- (c) **A pointer a tile:** 512 words (2,048 bytes), one for each tile of the
  8K pattern space, into flash, or into PPURAM for CHR RAM. A read is
  `tile[ch + base] + row`: INFERRED fewer operations than today's. A 1K
  switch is 64 words, 2K 128, 8K 512. Touches the read sites in the table
  above, the $2007 write guard, `InfoNES_SetupPPU`, and each mapper's
  `PPUBANK` lines. The 8,200-byte buffer goes.
- (d) **Three pointers a 1K bank** (24 words), index
  `slot * 3 + (((ch & 63) + 1) >> 5)`: a switch is 3 words, a tile read gains
  about 4 operations.
- (e) **Make the file contiguous in flash.** The flash file system maps every
  512-byte sector by itself (`FW/flash_fs.c:190-198`); contiguity would need
  new layout code and flash writes at open, and the 16-byte shift would still
  break 1K banks.

**What in-place graphics cost at run time** is the XIP cache: 16K, shared
with the emulator's own code (`step()` alone is 21,972 bytes of flash code,
`InfoNES_DrawLine` 3,968, in the kept ELF) and the game's program. A tile is
two 8-byte cache lines, used again for the 8 scan lines of its row. INFERRED:
a screen's distinct patterns, up to 512 tiles, are up to 1,024 of the cache's
2,048 lines; a bad drawn frame could miss about 2,000 times, 0.5 ms, on
drawn frames only (every other frame at `FrameSkip` 1,
`FW/nes/nes_port.cpp:63`). Only the real machine can say.

## The owner's games by mapper

The owner's NES folder, top level, sizes and first 16 bytes only: **858 .nes
files, 185,882,526 bytes**, all iNES, none NES 2.0, none with a trainer; 747
distinct titles; the median file is 262,160 bytes. A header's bytes 12-15 not
zero ("DiskDude!" on 56 files) means the mapper's high nibble is junk and was
dropped.

| Mapper | Files | Running total | PRG | Graphics: RAM / ROM to 32K / ROM over 32K | Battery |
|---|---|---|---|---|---|
| 0 NROM | 52 | 52 (6.1%) | 16-32K | 1 / 51 / 0 | 0 |
| 1 MMC1 | 242 | 294 (34.3%) | 32-512K (175 at 128K) | 53 / 23 / 166 | 30 |
| 2 UxROM | 111 | 405 (47.2%) | 128K (105), 256K (6) | 111 / 0 / 0 | 1 |
| 3 CNROM | 63 | 468 (54.5%) | 32K | 0 / 62 / 1 | 0 |
| 4 MMC3 | 243 | 711 (82.9%) | 32-512K (182 at 128K) | 3 / 7 / 233 | 20 |
| 7 AxROM | 40 | 751 (87.5%) | 64-256K | 38 / 0 / 2 | 0 |
| 11 Color Dreams | 40 | 791 | 32-512K | 1 / 11 / 28 | 0 |
| 66 GxROM | 3 | 794 | 64-128K | 0 / 3 / 0 | 0 |
| 71 Camerica | 10 | 804 (93.7%) | 64-256K | 10 / 0 / 0 | 0 |
| 79 | 14 | | 32K | 0 / 12 / 2 | 0 |
| 5 MMC5 | 10 | | 128-512K | 0 / 0 / 10 | 6 |
| 232, 9, 64, 113 | 5, 3, 3, 3 | | | | |
| 118, 119, 228 | 2 each | | | | |
| 8, 13, 15, 34, 41, 47, 65, 68, 69, 105 | 1 each | | | | 105: 1 |

By graphics alone: **224 files use CHR RAM, 171 have 8-32K of CHR ROM, 463
have more than 32K** (64-512K). The one-register mappers (2, 3, 7, 11, 66,
71) are 267 files; with mapper 0, 319 (37%), of which 31 have more than 32K
of graphics. Mappers 1 and 4 are 485 files (57%), of which 399 have more than
32K. 58 files have the battery bit; 10 the four-screen bit (INFERRED: real
only on the two Gauntlets).

**The three games on the cart** (headers read again for these notes):

| File | Bytes | Sectors | Header bytes 4-7 | Mapper | PRG | Graphics |
|---|---|---|---|---|---|---|
| Super Mario Bros - Duck Hunt (U) | 81,936 | 161 | 04 02 21 40 | 66 GxROM | 64K: two 32K banks | 16K ROM: two 8K banks |
| Contra (U) | 131,088 | 257 | 08 00 21 00 | 2 UxROM | 128K: eight 16K banks | RAM |
| Tetris (U) [!] | 49,168 | 97 | 02 02 11 00 | 1 MMC1 | 32K | 16K ROM, in 4K or 8K banks |

None needs MMC3, an IRQ, a battery, or more graphics than fit in RAM. A plain
Super Mario Bros is not in the folder (INFERRED: it is mapper 0, 40,976 bytes, and
would play today); the Mario files are this combo, the Track Meet combo
(mapper 1), Super Mario Bros 2 and 3 (mapper 4).

Well-known titles: mapper 1 has Zelda 1 and 2, Metroid, Mega Man 2, Final
Fantasy, Dragon Warrior 1-4, Tetris; mapper 2 Contra, Castlevania, Mega Man,
Duck Tales, Metal Gear; mapper 3 Gradius, Arkanoid, Paperboy; mapper 4 Super
Mario Bros 2 and 3, Mega Man 3-6, Kirby's Adventure; mapper 7 Battletoads,
Marble Madness, RC Pro-Am 2.

**Headers that cannot be trusted.** Four "mapper 0" files have 32K of CHR
(Pipe Dream, Gyruss, Mystery Quest, Donkey Kong Classics: INFERRED really
mapper 3); Fire Hawk [a1] reads as mapper 15 (INFERRED really 71); 6 files
are longer than their header says, so today's exact-size rule refuses them.

**Sizes.** Largest: Action 52 2,097,168 (mapper 228), Maxi 15 1,048,592
(mapper 11), Kirby's Adventure 786,448 (mapper 4), then two of 655,376 and 29
of 524,304. The cart's drive is 30,600 sectors, 15,667,200 bytes
(`FW/flash_fs.h:21-27`, `FW/fatfs_disk.h:24`): the folder is 12 times that.
The cart holds a chosen shelf of games beside the Atari files, never the
collection.

## Budgets

**RAM.** `cart_ram` is 131,072 bytes. A NES session uses 97,080
(`FW/atari_cart.c:2264-2274`): windows, ring and player image 44,352; the
piece 512; graphics 8,200; the sector table 324 (81 x 4); the emulator's heap
26,920; `bc_env_t` 348; the trace 16,424. **33,992 spare.** Outside
`cart_ram` about 9 KB is free below the stacks (the kept ELF: the heap's
limit 0x2003DCA0, the stacks from 0x20040000); `nes_prg` is there, in `.bss`.

| Item | Bytes |
|---|---|
| sector list at 4 bytes a sector: Tetris / SMB-Duck Hunt / Contra | 388 / 644 / 1,028 |
| ... a 256K / 512K / 768K file | 2,052 / 4,100 / 6,148 (half at 2 bytes a sector, the cart's form) |
| seam pieces: mappers 2, 1, 71 / mapper 4 | 512 / 1,536 |
| the whole CHR ROM in RAM: 16K / 32K (plus the over-read's 8) | 16,392 / 32,776, in place of 8,200 |
| a pointer a tile | 2,048, in place of 8,200 |
| mapper state | under 64 |
| CHR RAM, SRAM | 0: both are in the heap already |

INFERRED totals: graphics whole in RAM with a 32K CHR ROM, about 122,000 to
125,000 used (6-9 KB spare); everything in place with a 768K MMC3 file,
97,776 used. The cart's planned arena of 88,216 bytes
(`docs/superpowers/specs/2026-12-19-cart-ram-shrink-design.md:277-280`) is
smaller than today's NES session before anything is added.

**Flash.** The firmware ends at 292,032 bytes of the 1 MB below the file
system (the kept ELF's `__flash_binary_end`): about 756 KB free for code.
INFERRED code sizes, nothing compiled: about 100 bytes each for mappers 2, 3,
7, 11, 66, 71; 500-700 for MMC1; 700-900 for MMC3; 250-300 shared. The games
themselves take drive space: the three on the cart are 262,192 bytes.

**Speed.** One core. Measured on the owner's 800XL with v0.0.1, mapper 0:
mean 13,692 us busy of a 16,683 us frame, **about 3.0 ms (18%) to spare**,
skipped frames 6-8 ms, drawn 18-23 ms (`docs/history/SESSION-2026-12-21-NES.md:21-25`).
v0.0.3 added the line blend and its own timing file has not been read. At
250 MHz 0.1 ms is 25,000 cycles. Against the 3.0 ms, all INFERRED:

| Cost | A frame |
|---|---|
| program switches, 100 a frame of 32K (far more than a game makes) | 0.16 ms |
| two more instructions in every ROM read (the 68-entry table) | about 0.13 ms |
| MMC3's line counter, 240 calls | under 0.05 ms |
| graphics copied to RAM at each switch, an MMC3 split game | 0.5-0.8 ms |
| graphics in place, cache misses on a bad drawn frame | about 0.5 ms a drawn frame |
| a pointer a tile rewritten 12 times a frame in full | under 0.2 ms |

The mappers of the three games on the cart add almost nothing to the
emulator's work: a write now and then, no hook per line or per tile.

## Approaches worth laying out

Three whole shapes. Their parts are separable (the program table's form, how
graphics are served, how a mapper is described, a read check or none), so
the conversation can mix them; no choice is made here.

**1. Program in place, graphics in RAM.** A switch rewrites `nes_prg`'s
entries (65, with seam pieces); the whole CHR ROM is copied to RAM at load
and switched by `PPUBANK` pointers as upstream does; mappers are upstream's
files with their `ROMBANKn =` lines turned into one set-bank call.

- Costs: about 25 KB more RAM for a 32K CHR ROM (6-9 KB left); a file with
  more than 32K of graphics ROM is refused.
- Leaves untouched: `K6502_rw.h:120`, all of `InfoNES.cpp`'s picture code.
- Serves 395 of the 858 files by graphics class: all of mappers 2, 66, 71,
  62 of 63 of mapper 3, 38 of 40 of mapper 7, 76 of 242 of MMC1, 10 of 243 of
  MMC3; all three games on the cart.
- The 463 files beyond it need one of the other two, which would then be a
  second way of serving graphics or would replace this one.

**2. Everything in place.** The program as in 1; graphics through a pointer a
tile (or three a 1K bank) into flash.

- Costs: edits at about nine read sites in upstream's `InfoNES.cpp` and
  `K6502_rw.h`, the 8x16 pairs and the sprite-0 walk reworked, every mapper's
  graphics lines rewritten; more local edits to carry when upstream is
  updated (UPSTREAM.md lists six today); the XIP cache in the picture's inner
  loop, which only hardware can judge.
- Gains: RAM use falls below today's; one way for every size of game, CHR RAM
  included (the pointers name PPURAM).
- Serves every file of the mappers written.

**3. The cart engine's shape, whole.** A const row a mapper and pure
functions shared with a host test and a separately written model; a row of 17
words an 8K slot (68 entries, no pieces, no copies at a switch); the 2-byte
sector list from a shared `bc_list`; `bc_check`'s preflight before a game
starts. Graphics as in 1 or 2.

- Costs: two instructions in every ROM read (to be disassembled and timed);
  `FW/bigcart.c` edited to share its static functions, a cart file that
  merges from the cart's repo and that the identity test pins; a preflight's
  0.25 s a MB a pass at each start; MMC1 and MMC3 still need code beside
  their row (INFERRED); the most design before the first game runs.
- Gains: one description for every mapper, checked on the host as the Atari
  types are; no seam cases (MMC3's are the awkward ones in 1 and 2).

## Questions for the owner

1. Which games first? The three on the cart need mappers 66, 2 and 1. Is
   MMC3 (243 files: Super Mario Bros 2 and 3, Kirby, Mega Man 3-6) part of
   this piece of work or the next?
2. Graphics: is a copy in RAM acceptable (it covers the three games and 395
   files, and refuses more than 32K of graphics ROM), or must graphics be
   read in flash from the start, as the program is?
3. May upstream's picture code (`InfoNES.cpp`) be edited for in-place
   graphics, given this fork carries its edits across upstream updates?
4. "Like the Atari cart engine": how literally? A table of mapper rows with a
   host test against a separate model, as `bigcart.h` and `test_bigcart.c`,
   or upstream's mapper functions adapted?
5. May `FW/bigcart.c` be edited so the NES shares `bc_list` and `bc_check`,
   or must cart files stay as merged and the NES keep its own copy?
6. A read check of the game's sectors at 125 MHz before it starts, as
   cartridges get? There is none today, by decision.
7. Battery saves (58 files: Zelda, Final Fantasy, Dragon Warrior, Kirby):
   wanted, and if so written to the cart as a file when the game is left?
8. Wrong or dirty headers and over-long files: refuse them with a message, or
   correct the known ones?
9. If a heavy game does not hold full speed: is spending part of the 18%
   acceptable, and what gives first, the speed or the picture rate?
10. Is there a largest file to plan for (Kirby's Adventure is 768K, Maxi 15
    1 MB), given what the drive has free beside the Atari files?

## Unverified

- Every cycle and microsecond figure marked INFERRED. The only counts read
  from a build are the ROM lookup's instructions in the kept v0.0.3 ELF;
  nothing was timed.
- The 18% margin is v0.0.1's, mapper 0, NTSC, on the 800XL. v0.0.3's
  `/NESTIME.TXT` and `/VIDTRACE.TXT` have not been read; PAL is untested.
- The XIP cache's behaviour with a larger program and with graphics read in
  place. The emulator's own flash code already exceeds the cache's 16K.
- That the over-read past a tile in flash is harmless at the last sector of
  the flash (an address past the 16 MB chip): not checked against the
  RP2040's XIP window.
- How often real games switch program and graphics banks: general knowledge,
  not traces of these files.
- The seam and 8x16 arithmetic was worked out on paper, not run.
- Upstream's mapper files were read, not compiled here or run on the host
  build; their accuracy with these games is unknown.
- The true mappers of the files with suspect headers; the folder inside the
  NES folder and its .7z, .zip and .rom files were not opened; counts are by
  file, and 111 files are second dumps of a title.
- The drive's free space was not measured for these notes (about 588 KB at
  the last look, before or after the three games is not known).
- A preflight through the uncached window does not itself prove the cached
  window's reads; the cart's XL/XE engine relies on the same.
- Whether sharing `bc_check` keeps `bc8_preflight`'s compiled form the same
  as the cart's (the identity test would say).
