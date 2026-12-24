# A8PicoNES: where the cycles go (both Pico cores and the 6502)

2026-12-21. Notes, **not a design: nothing here is chosen or built, and
nothing in the repo was changed.** Three read-only surveys (core 0, core 1,
the 6502 player), with the numbers the ranking rests on counted again at the
disassembly and the profiles by the writer. State of the fork:
`docs/history/SESSION-2026-12-21-NES.md`. The mapper design these notes feed:
`2026-12-21-nes-mapper-engine-design.md` (same folder).

`FW` = `source/Pico VSCode Project/a8_pico_cart`. The build read is v0.0.3
(`build/a8_pico_cart.elf`, the one whose UF2 has md5 2a28cf3b...; a rebuild
of the tree gave the same UF2). Addresses are that ELF's and will shift.

How the numbers were got, and what each kind is worth:

- **Counted**: from `objdump -d` of the ELF with `tests/critical_path.py`'s
  Cortex-M0+ costs: 1 cycle an instruction, 2 for a load or store (1 to SIO),
  2 for a taken branch or `mov pc`, 3 for `bl`, 3 + N for `pop {.., pc}`.
  (The M0's 3 and 4 for branches are not the RP2040's.)
- **Measured (simulator)**: rp2040js running the real UF2
  (`tests/sim/video_sim.mjs`), with a profiler that books every core 0
  instruction's cycles to its function, a NES frame at a time. Pac-Man and
  Galaga, 374 frames each. **Limits: both stayed on their title and attract
  screens** (47.8% BNE and 47.3% LDA zp in Pac-Man: a wait loop), **the
  simulator has no flash cache**, no bus stalls between the cores, and says
  of itself "not cycle-exact". Build variants were compared by the firmware's
  own `/NESTIME.TXT` over 48 frames in the same simulator.
- **Modelled**: a cache model on every flash access of that run (16 KB,
  2-way, 8-byte lines as `FW/video.c:88` says, LRU). Counts misses; says
  nothing of what a miss costs.
- **INFERRED**: reasoned from the above, not counted or run. Every estimate
  below that is not one of the first three is marked.
- **Hardware**: only v0.0.1 on the owner's 800XL: mean 13,692 us a NES
  frame, frames not drawn 6-8 ms, drawn 18-23 ms. v0.0.3's own
  `/NESTIME.TXT` has not been read yet.

## What was asked

The owner, 2026-12-21: "The entire thing may not need to be assem8. Can you
disassemble the c version and see which parts can be optimized? The other
core needs enough time to deal with emulation and flash bank switching. Keep
in mind what can be balanced between the pico cores. On the Atari the same,
find some cycles. We just need the inputs."

The rules that bound every answer: the cart's timed code stays as the cart
compiles it (videos, cartridges, disks keep their engines untouched); nothing
ever drives a pin other than D0-D7, RD4, RD5, and D0-D7 only in the cart's
read cycles; a NES-only engine on core 1 would be new code, proven in the
pin-watched simulation and on hardware before it is trusted.

Short answers:

- **Assembly is not what is missing.** Core 0's time is compiled C that is
  mostly reasonable; the gains counted are in how it is laid out (flash
  against RAM, hot against cold paths, a literal a variable) and in work
  done for nothing (a sprite merge on lines with no sprite).
- **Nothing can be balanced between the cores while core 1 runs the cart's
  `emulate_video`**: it never returns and polls every bus cycle. Core 1 is
  idle for 66% of its cycles on an XL/XE (43% on a 400/800), in pieces of at
  most about 100 cycles (35 on a 400/800). Using them means a new engine.
- **The 6502's own cycles are free**: it has no other job and sits in WSYNC.
  16 of its 60 cycles a line are not needed for a NES session; freeing them
  gives the Pico nothing but makes room for an input sample every line.

## Core 0: where a frame's time goes

Every hot function is in flash (0x1001xxxx-0x1002xxxx); none is in RAM.
Flags: `-mcpu=cortex-m0plus -mthumb -O3 -ffunction-sections -fdata-sections`
for every file.

### A NES frame, simulator, no cache misses (Pac-Man; Galaga in brackets)

| part | not drawn, cycles | drawn, cycles | a NES line (of 262) |
|---|---|---|---|
| 6502: `step` and its read/write helpers (9,750 instructions x 94) | 917,400 | 918,900 | 3,500 (37.2 instructions) |
| 6502 slicing (`K6502_Step`, `stepSliced`, `procNMI`) | 40,200 | 40,200 | 153 |
| sound (`InfoNES_pAPUHsync`, five renderers, five `ApuWriteWave`, `InfoNES_SoundOutput`, `nes_sound`, `nes_level`) | 225,600 | 225,600 | 861 |
| line (`InfoNES_HSync`, `InfoNES_Cycle`, sprite 0's hit) | 56,000 | 57,000 | 214 |
| `InfoNES_DrawLine` | 0 | 1,510,000 (1,552,900) | 6,510 (6,690) on each of 232 drawn lines |
| `nes_pack` | 0 | 762,500 | 3,972 on each of 192 rows |
| `nes_blend` and its 512-byte copy (boot ROM routines) | 18,100 | 227,700 | |
| `nes_line`, `InfoNES_HSyncDraw` | 9,700 | 39,400 | |
| session (`nes_frame`, `vid_build_field`, `vt_irq`) | 16,100 | 32,400 | |
| memset | 6,300 | 7,700 | |
| **all** | **1,289,400 = 5.16 ms** (1,273,000 = 5.09) | **3,821,400 = 15.29 ms** (3,861,300 = 15.45) | 4,921 / 14,585 |

A drawn frame is 2.5M cycles of picture (65%): `InfoNES_DrawLine` 40%,
`nes_pack` 20%, blend 6%. A frame not drawn is 71% the 6502 and 17.5% sound.

Inside a drawn line of `InfoNES_DrawLine` (0x10012604, 3,968 bytes, 1,885
instructions; profile by address): 32 background tiles x 106 = 3,385; the
scan of all 64 sprites 794-876; the sprite buffer's clear plus the merge
over 256 pixels 1,576-1,780.

Against the 800XL: v0.0.1 in the simulator was 5.11 ms not drawn and 14.59
drawn, 19.2 ms a pair; on the 800XL 6-8 and 18-23, 27.4 ms a pair of the
33.4 ms two fields have. **The gap is about 8.2 ms a pair, 4.1 ms a frame,
30% of the hardware time**, and the simulator cannot show where it goes.
Core 0 is busy 82% of the time on the 800XL (13,692 of 16,683 us).

### The interpreter as compiled (`step(int)`, 0x10017b88, 21,972 bytes)

- **Dispatch, opcode in ROM: 20 instructions, 30 cycles** before the
  opcode's own work (0x10017bb4-0x10017c1a, counted again): PC load, bump,
  store and the test for ROM with its taken branch 9; the `nes_prg` read 11;
  the branch back and the bound check 4; the jump table's load (from flash,
  0x100405ac, 1,020 bytes) and `mov pc` 6.
- **One program-ROM read through `nes_prg`: 7 instructions, 11 cycles**
  (0x10017c1c-0x10017c28: literal, table base from the stack, add, shift,
  shift, table load, byte load; counted again, and the same 11 in the
  function compiled alone). Through the out-of-line `K6502_Read`
  (0x10013e60) about 26 with the call and return.
- **Clock and loop: 11 cycles** an instruction (load, add, store of the
  clock count 5; `bl` to the tail 3; compare and branch 3).
- So **41 of the mean 94 cycles are dispatch and loop**, before the opcode
  does anything. INX is 62 end to end (17 instructions of body, 21 cycles);
  LDA zp counts to 89 (measured 91).
- -O3 laid the ROM case of each inlined read out as the **cold** path: the
  handler tests for ROM, then reaches the read by `bl` to a block at
  `step`+0x3000 and on and comes back by `bl` (LDA zp: 0x10018dbc to
  0x1001b00e and back, 6 cycles of jumps, and the handler in two flash
  areas). Every program fetch takes it.
- PC, A, X, Y, SP, F and the clock are separate globals, each reached
  through its own literal (`-fdata-sections`); a flag update is 8
  instructions, about 13 cycles.
- Measured an opcode (core cycles, `step` plus helpers): LDA zp 91, BNE 94,
  INX/INY 63, CLC 50, STA zp 84, CMP # 103, ADC zp 126, LDA (zp),Y 146,
  JSR 152-169, STA abs,X 153, LDA abs,X/Y 160-178, LDA abs 175, STA abs
  197-207. **Real play uses more of the dear ones than a title screen**: the
  94 is a floor.

### The hot code against the 16 KB cache

| set | bytes |
|---|---|
| 6502: `step` 21,972, its jump table 1,020, `K6502_Read` 444, `K6502_Write` 1,232, `K6502_ReadAbsX`/`AbsY` 1,344 each, `K6502_ReadIY` 932, `K6502_AbsAddrSeq` 964, `stepSliced` 328, `K6502_Step` 44, `procNMI` 324 | 29,948 |
| picture: `InfoNES_DrawLine` 3,968, `nes_pack` 224, `nes_blend` 164, `nes_line` 164, `InfoNES_HSyncDraw` 176 | 4,696 |
| sound and line: `InfoNES_pAPUHsync` 1,128, `ApuRenderingWave1-5` 2,316, `ApuWriteWave1-5` 1,864, `dmcAdvance` 940, `InfoNES_SoundOutput` 104, `nes_sound` 40, `nes_level` 26, `InfoNES_HSync` 452, `InfoNES_Cycle` 540 | 7,410 |
| **all** | **42,054: 2.6 times the cache** |

`step` alone is larger than the cache; a game touches only the opcodes it
uses. Modelled misses a frame (not drawn / drawn):

| code in RAM | bytes | Pac-Man | Galaga |
|---|---|---|---|
| none (today) | 0 | 2,207 / 9,842 | 4,804 / 13,684 |
| the picture set | 4.7 KB | 2,065 / 2,092 | 4,679 / 4,757 |
| picture, sound and line | 12.1 KB | 215 / 229 | 995 / 1,006 |
| the 6502 set only | 29.9 KB | 68 / 6,303 | 220 / 5,760 |
| all three | 42.1 KB | 6 / 7 | 104 / 107 |

A drawn line costs 33-38 misses today because `step`, `InfoNES_DrawLine`,
`nes_pack` and the sound code push each other out every line (the sound code
alone takes 5,300-6,100 of a drawn frame's misses). With the picture and
sound code out of the cache the 6502 set mostly fits: on these title screens.

What a miss costs is not known. INFERRED: at least 56 core cycles (an 8-byte
line is 28 flash clocks of 2 cycles: 8 for address and mode, 4 dummy, 16 of
data; from the read command's shape, not from `bc_ssi`'s settings); 110-170
if the whole 800XL gap is misses.

### What the mapper engine adds (compiled alone, same compiler and flags)

- A program read through four slots of 17 words: 12 instructions, **16
  cycles against today's 11** (+5). Rows padded to 32 words (512 bytes of
  table, a shift for the multiply): **15** (+4). The design's "about 2 more"
  is low. At about 2.3 ROM reads an instruction (INFERRED: opcode plus
  operands), +4 is about 340 cycles a line, 0.36 ms a frame.
- A tile fetch through a view of 8 x 3 words: 18 against 13, +5 a tile,
  about 165 cycles a drawn line, 0.15 ms a drawn frame.
- Graphics read in flash, modelled (15,400-16,200 graphics byte reads a
  drawn frame): +880 to +980 misses a drawn frame with the code where it is,
  under 260 with the picture and sound code in RAM. Title screens have few
  distinct tiles; the bound is 33 tiles x 2 lines x 232 = 15,300.
- A bank switch (17 words filled from the sector table, 34 for 16K): a few
  hundred cycles a register write (INFERRED, the design's figure, not
  compiled). Against 1.3M-3.8M cycles a frame it is not where the time is;
  the per-read cost above is.

## Core 1: what a bus cycle costs and what is idle

`emulate_video` 0x20035800 (672 bytes) and `emulate_video_ras` 0x20035f48
(776 bytes), both in RAM. Every literal is RAM, SIO, SysTick or the timer:
core 1 reads no flash. A bus cycle is 139.7 core cycles. All counted from
the disassembly; `tests/critical_path.py` gives the same paths to data (22
and 57). Idle figures take a half cycle as 69.85 cycles (INFERRED: the
input synchroniser's 2 cycles ignored).

### XL/XE pass (poll loop 4 cycles a turn), from the load that sees PHI2 high

| cycle | work | idle |
|---|---|---|
| window read (ANTIC) | output enable +11, data +19, polling from +23; after the fall release +5, back at the poll +43 | about 47 while driving, 27 after: 74 |
| `$D5xx` record read | enable +13, data +24; after the fall +36 (the marker's +54) | about 76 |
| `$D5F8-$D5FD` write (an input) | capture loop from +13; after the fall +35 | about 35 |
| `$D5F4` write (the field) | after the fall about 68 | about 2 |
| not the cart's | classified by +19, capture loop (5 a turn) to the fall, then the raw ring's 12 and 4 more to the poll | 51 + 50 = **101** |
| WSYNC write | capture from +27 | 93 |

### 400/800 pass (`ras_delay` 44, `ras_late` 74; delay loop 8 a turn), counted again

| cycle | work | idle |
|---|---|---|
| window read | from the sample: enable +18, data +27, polling for the fall from +28; from the load that sees the fall: release +7, the trace's work, the delay loop at +41 of its 44 | 60-67 while driving, about 3 after |
| `$D5xx` record read | enable +19, data +27; after the fall +34 (the marker's +53: the next sample about 9 late, in a RAM cycle) | about 77 |
| an input write | after the fall +33 | 11 |
| the field write | after the fall about 82: the next sample about 38 late, in a RAM cycle | 0 |
| not the cart's | sample, +13 into the late-select loop (13 a turn) until 74-87 after the fall, then 39 (WSYNC 46) to the wait for the fall; after it 7 to the delay loop | 14-27 polling for the fall + about 40 in the delay loop = **55-67**, and 22-43 more polling for a late CCTL |

### A field (NTSC: 262 x 114 = 29,868 bus cycles, 4,172,560 core cycles)

7,882 window reads (192 x 40 picture, 202 display list), 1,703 record reads
(6 a line and the marker every second line), 262 WSYNC writes, 7 writes to
the cart, about 20,010 cycles not the cart's.

- XL/XE: about **2.76M cycles idle a field (66%)**.
- 400/800: about 1.81M (43%), plus 0.61M in the late-select loop.
- The trace (`A8_LOG`: `VT`, the raw ring) is about 674,000 busy cycles a
  field (16% of core 1): 34 of a window read's 43-cycle tail, 24 of a record
  read's 36, 18 of 39 in a cycle not the cart's. All of it is time that
  would otherwise be polled away; it delays no byte.

What that idle time is worth to core 0 today: nothing. The engine is the
cart's, it polls every cycle, and it has no hook. A NES-only engine could
use the 20,270 cycles a field that are not the cart's (1.2M gaps a second):

- XL/XE: one piece of work of up to about 100 cycles a gap, and it must
  still see PHI2 fall before the next wait for high.
- 400/800: two pieces that must not span the fall (`t_fall` is the sample's
  clock): about 35 cycles after the late-select loop closes, about 28
  between the fall and the sample.
- **The bound that makes it dangerous on a 400/800**: a sample 93-111 cycles
  late (3 before the next fall to about 15 after it) sees the old select and
  R/W, enables D0-D7 and misses the 25-37-cycle low pulse; the cart then
  drives the whole next bus cycle, up to about 560 ns of contention. Today's
  worst lateness is 38 (the field write), followed by RAM cycles. On an
  XL/XE a slip is a wrong or late byte, never a longer drive (release at
  most about 29 cycles after the fall). So "a slip is only a wrong byte"
  holds on the XL/XE and on a 400/800 only below that bound.
- Precedent in the cart: `FW/bc800.S` does one fixed unit a bus cycle timed
  from the fall, never a loop, and skips the step when a fall was not seen.

## The Atari's 6502: the line loop's cycles

`source/Atari Boot ROM/nplayer.asm`, `loop` (counted again):

| instruction | cycles | for a NES session |
|---|---|---|
| `lda $D500`, `sta PRIOR` | 8 | once a field is enough: `vid_build_field` gives every picture line the field's one value ($41 or $81) and blank lines $41 |
| `ldx $D501`, `stx COLBK` | 8 | never: every record's is 0 (`ns_colbk`) |
| `sta WSYNC` | 4 | needed: the cart's line clock |
| `ldy $D502`, `sty AUDC1`, three times `lda $D503+`, `sta AUDC2-4` | 32 | needed: the sound level, four voices |
| `stepa` only: `lda $D507`, `cmp #$A8`, `bne` | 8 | mutes POKEY within 2 lines when the cart leaves the bus; the checks at LN-3 and LN-1 stay either way |
| `stepb` only: `dec CNT`, `bne loop` | 8 | needed |
| **a line** | **60** of the 64 a mode F line leaves (62 on the two LMS lines) | **36-44 needed** |

Facts that bound what the Atari side can give:

- The 6502 gives the Pico nothing by being faster. What its accesses cost
  the Pico: each `$D507` read is a `VT` push and a `vt_irq` on core 0
  (0x200000c0, 184 bytes, RAM): 129 in the loop a field, about 129 cycles
  each (INFERRED by instruction count with entry and exit; the profile
  books 89 cycles of instructions an interrupt) = about 16,600 cycles, 67 us
  a field, 0.4% of core 0. Each input write costs the same once.
- **The inputs are taken once a frame**: `InfoNES_PadState` at NES line 241,
  which is `ns_frame`. The six writes at LN-4 and LN-3 are 0.2-0.3 ms before
  the field's end, the right place. More reads a field through today's path
  cost core 0 an interrupt each and buy nothing for a pad.
- **One field of input latency is lost in `ns_frame`'s wait** (INFERRED from
  the code and v0.0.1's frame times, not measured). Core 0 is held by
  `ns_line`'s wait for the windows, not by the ring, so a frame not drawn
  finishes at 24-29 ms into a 33.4 ms pair and reads the inputs then: the
  same sample the drawn frame before it read (the next arrives at 33.1 ms).
  Every second sample is never used; press to screen is 3.1-5.1 fields.
- With `PRIOR` and `COLBK` out of the line a display line has 20 cycles
  free: room for the stick byte every line (`lda PORTA`, `sta $D5F8`: 8),
  which the owner's encoder, trak-ball and 1351 notes ask for. Through
  today's trace path that is 262 more interrupts a field, about 31,000
  cycles, 0.75% of core 0 (INFERRED from the same count).
- Fewer cart reads give core 1 nothing under the cart's engine.

## Options ranked by gain per risk

Numbers are simulator NES-frame means over 48 frames of Pac-Man's start
unless said (base 9,815 us; fastest frame 5,111; slowest 15,249). Options 1, 2 and 5 together (the survey's combined build; corrected 2026-12-21, Task B3) measured 8,581 us (-12.6%); Galaga 9,884 to 9,170 (-7.2%).

1. **No sprite work on a line with no sprite.**
   Changes: in `InfoNES_DrawLine`, clear the sprite buffer and call
   `compositeSprite` only when the scan found a sprite (three lines).
   File: `FW/nes/infones/InfoNES.cpp` (and its entry in `UPSTREAM.md`).
   Saves: mean 9,815 to 9,088 us (-727); the slowest frame 15,249 to 13,587.
   Behind it: clear plus merge is 1,576-1,780 cycles on each of 232 drawn
   lines. Less in a game with sprites on most lines.
   Risk: low. `compositeSprite` writes a pixel only where the buffer is not
   0, so the picture cannot change.
   Proof: the host test's pictures before and after, byte for byte (the
   host's reference pictures were stale in this survey: every build, the
   base too, differed from them in the same bytes); the simulation;
   `/NESTIME.TXT` on the 800XL.

2. **The 6502's ROM read as the hot path, and one base for its globals.**
   Changes: `__builtin_expect(wAddr >= 0x8000, 1)` in `K6502_Read`;
   `-fno-data-sections -fsection-anchors` for `K6502.cpp` alone.
   Files: `FW/nes/infones/K6502_rw.h` (line 80), `FW/CMakeLists.txt`.
   Saves: mean 9,815 to 9,417 us (-398); the fastest frame 5,111 to 4,714
   (-7.8%); alone -207 and -231. `step` shrinks 21,972 to 19,700 bytes.
   Risk: low: layout only. The flag moves that file's variables, so the
   cart's timed functions must be shown unchanged.
   Proof: `tests/engine_identity.py`; the host test (same pictures and
   sound); the simulation; hardware.

3. **Read each input sample once: `ns_frame` waits two fields ahead, not four.**
   Changes: the constant in `ns_frame`'s wait (`vid_ready >= vid_seq + 2`).
   `VID_RING` itself stays: it is compiled into `emulate_video` and the
   memory layout.
   File: `FW/nes_session.h` (line 112).
   Saves: no cycles. One field (16.7 ms) of input latency: press to screen
   3.1-5.1 fields becomes 2.1-4.1 (INFERRED, above).
   Risk: low. A drawn frame's first 26 NES lines (about 0.7 ms, INFERRED)
   move behind the field boundary; core 0 is never more than one field
   ahead, so one very slow frame pair shows a field twice sooner than today.
   Proof: `tests/video/vsim.c` source=nes (a press's field against the
   frame that uses it; its slow and underrun cases); the bench; hardware.

4. **The picture, sound and line code in RAM for the session** (after the
   measurement below says misses are the gap).
   Changes: the 12.1 KB set of the table above into `cart_ram`'s spare
   (33,992 bytes) by a section with its load address in flash, copied by
   `nes_open`; attributes only, no assembly.
   Files: `FW/memmap_custom.ld`, `FW/atari_cart.c` (`nes_open`), section
   attributes in `FW/nes_video.c`, `FW/nes/infones/InfoNES.cpp`,
   `FW/nes/infones/InfoNES_pAPU.cpp`.
   Saves: modelled misses a frame 2,207 / 9,842 to 215 / 229 (Pac-Man),
   4,804 / 13,684 to 995 / 1,006 (Galaga): 5,800-8,200 fewer a frame. In
   time: INFERRED, 1.3 ms a frame at 56 cycles a miss, up to most of the
   4.1 ms gap. The simulator cannot show it.
   Risk: medium. The linker script changes (identity check). Calls between
   flash and RAM go through veneers. Core 0's fetches then share the four
   striped RAM banks with core 1, which has priority (`bus_ctrl_hw->priority`,
   `FW/atari_cart.c:2378`): each collision costs core 0 a cycle and the
   simulator does not model it. The RAM is what the mapper engine also
   wants.
   Proof: `tests/engine_identity.py`; the pin-watched simulation; then only
   the 800XL's `/NESTIME.TXT`, same game and scene, before and after.

5. **`nes_pack` two pixels a 32-bit word, a pass a field.**
   Changes: the 12-line function; the line buffer and `ns_keep` aligned to 4.
   Files: `FW/nes_video.c`, `FW/nes/nes_port.cpp`, `FW/nes_session.h`.
   Saves: mean -108 us (9,815 to 9,707); the slowest frame -217: about 7 of
   the loop's 98 cycles a byte pair (79 instructions, 0x10011c9c-0x10011d38).
   Risk: low: the same bytes as today's on 200,000 random lines on the host.
   Proof: that host comparison as a test; `tests/video` (vsim shares the
   code); the simulation.

6. **`PRIOR` once a field, `COLBK` once.**
   Changes: `lda $D5F8`, `sta PRIOR` after `s0`'s `jsr step` (record 32's
   +0 is 248 bytes ahead of record 1; the engine serves 256 bytes from the
   record pointer as it is), `COLBK` 0 in `rinit`; the four instructions
   leave `stepa`, `stepb` and `step`.
   File: `source/Atari Boot ROM/nplayer.asm` only (no builder or engine
   change).
   Saves: 16 of 60 6502 cycles a line (4,192 a field); cart reads 6.5 to 4.5
   a line. Nothing for either Pico core. It is the room for an input a line.
   Risk: low to medium. `PRIOR` must come from the cart each field (an
   underrun replays a field with its own window), not from a 6502 toggle.
   The border stays black in GTIA 10 because `COLPM0` is $00.
   Proof: vsim (the exact-cycle check becomes AUDC1 at 108; `PRIOR` once a
   field also on a replayed field and after a resync; `COLBK` in the
   register table); the pin-watched simulation again (the image changes);
   hardware.

7. **`nes_blend` without the copy.**
   Changes: the emulator draws a shared row's first line straight into
   `ns_keep`; the mix two pixels a word.
   Files: `FW/nes/nes_port.cpp`, `FW/nes_session.h`, `FW/nes_video.c`.
   Saves: the copy is measured: 58,200 cycles a drawn frame (38 x 1,532
   through the boot ROM routine). The mix is 14 cycles a pixel, 136,000 a
   drawn frame; a word-wide loop saves about 42,000 (INFERRED). Together
   about 0.4 ms a drawn frame, 0.2 ms a frame.
   Risk: low; the same arithmetic. Proof: the host tests and vsim.

8. **A table of which lines have sprites, in place of the 64-sprite scan.**
   Changes: about 20 lines, rebuilt on a `$4014` or `$2004` write.
   File: `FW/nes/infones/InfoNES.cpp`.
   Saves: the scan is 794-876 cycles a drawn line (measured by address): up
   to 0.74-0.8 ms a drawn frame (INFERRED: no variant was built).
   Risk: medium: sprite memory rewritten mid-frame, and the 8-sprite flag
   on the right lines. Proof: host pictures of games with sprites.

9. **Where the 6502 set lives** (decide from the cache counters, not before).
   At -O3 it is 29.9 KB and does not fit RAM beside option 4. `K6502.cpp`
   at -O2 is 17.4 KB (`step` 10,260 bytes) and costs +408 us a frame in
   instruction cycles (measured: 10,223 against 9,815; -Os +1,480, not
   worth it). With option 4 done the model leaves the 6502 set 215-1,006
   misses a frame in flash: little to win unless real play shows more.
   Risk: the RAM left for the mapper engine (33,992 - 12.1 KB - 17.4 KB).

10. **The marker out of the line loop.**
    Changes: `stepa`'s `lda $D507`, `cmp`, `bne` go; LN-3's and LN-1's stay.
    File: `nplayer.asm`.
    Saves: 129 interrupts a field on core 0, about 16,600 cycles, 67 us,
    0.4% (INFERRED); 8 6502 cycles every second line.
    Risk: with the cart's button the 6502 writes a floating bus into AUDC1-4
    for up to a field (16.7 ms) in place of 2 lines (127 us).
    Proof: vsim's float tests (the mute's line), the trace's 8 entries a
    field in place of 9.

11. **The 6502's state in registers** (PC and the clock held across an
    instruction).
    File: `FW/nes/infones/K6502.cpp`, every macro.
    Saves: 12-16 of the 94 cycles an instruction, 0.47-0.62 ms a frame
    (INFERRED from the counted sequences; option 2 already takes part).
    Risk: high: every opcode retested; write-back before every read or
    write that can see PC or the clock. Last, if at all.

12. **A one-sample-a-line sound path.**
    File: `FW/nes/infones/InfoNES_pAPU.cpp`.
    Saves: of sound's 861 cycles a line perhaps 400, 0.4 ms a frame
    (INFERRED). `nes_level`'s divide alone is about 32 cycles a line, 33 us.
    Risk: medium: the sound's timing against register writes. Option 4
    takes the sound code's misses without touching it.

13. **A NES-only engine on core 1 that keeps the inputs itself** (no trace).
    Changes: a new timed function, both passes; `emulate_video` stays byte
    for byte. About 7 cycles in the write path (INFERRED).
    Saves: core 0's `vt_irq` (67 us a field); ends the `A8_LOG=1`
    requirement and the FIFO's loss case (8 pushes within 127 us against a
    FIFO of 8); inputs every line without an interrupt each.
    Risk: high: new code on the bus. The same source built `A8_LOG=0` is
    22 to 24 and 57 to 62 by `tests/critical_path.py` (GCC's layout), so
    the paths must be counted or written in assembly as `bc800.S` is, with
    the 400/800 bound above guarded.
    Proof: critical paths no worse than 22 and 57; `engine_identity` for
    the cart's 34 names; the pin-watched simulation; hardware.

14. **Pack and blend on core 1 in the gaps.**
    Saves: of core 0's 0.99M cycles a drawn frame (3.96 ms) about 2.3 ms,
    1.15 ms a frame (INFERRED: core 0 still packs to 4 bits).
    Costs: 27,600 bytes for a raw frame (of 33,992 spare); 33,150 steps a
    picture against 40,022 gaps in its two fields (17% spare on a 400/800);
    one more field of lag.
    Risk: the highest here. Options 1, 4, 5 and 7 recover more on core 0
    alone.

Looked at and dropped (no gain to a Pico core, or none counted):

- Two or one POKEY voices a line: 16 or 24 more 6502 cycles, nothing for
  the Pico, and 31 or 16 levels in place of 61.
- A NES variant of `vid_build_field` (0x100068bc): it is 11,100 cycles, 45
  us a field.
- Records made by core 1: no time (the same 45 us); it would free the
  ring's 11,072 bytes (INFERRED).
- New engine code in the unstriped RAM at 0x20040000: at most 3% of core 0
  (INFERRED), unmeasurable in the simulator.
- Core 1 off the bus in the 70 blank lines: needs the sound prefetched into
  Atari RAM and one voice; not designed, no count.
- `K6502.cpp` or `InfoNES.cpp` at -O2 or -Os where they are: slower (+408,
  +1,480, +120 us).
- The two lines drawn and not shown (NES lines 4 and 235): 13,000 cycles,
  52 us a drawn frame.

## What to measure on hardware first

Before any option, on the 800XL, with core 1 and the player as they are:

1. **Read v0.0.3's `/NESTIME.TXT` and `/VIDTRACE.TXT`** (not read yet). Its
   histogram already splits frames not drawn from drawn. This is the
   baseline; the simulator's figure for the same build is 5.16 and 15.29 ms.
2. **A measuring build: the same code plus counters on core 0 only.**
   - *Flash cache misses*: the chip counts them. `xip_ctrl_hw->ctr_acc` and
     `ctr_hit` (0x14000010, 0x1400000C; 32-bit, a write clears) read and
     cleared in `ns_frame`: misses a frame = accesses - hits, summed apart
     for frames drawn and not. Core 1 reads no flash, so they are core
     0's. Against the model's 2,207 / 9,842 (Pac-Man) this says whether the
     model holds, and (busy cycles on hardware - the simulator's) / misses
     is the first figure for a miss's cost.
   - *The split*: the 1 us timer around the hooks that already exist.
     Picture: `InfoNES_PreDrawLine` to `InfoNES_PostDrawLine`'s entry
     (they bracket `InfoNES_DrawLine`). Pack: inside `ns_line` around
     `nes_blend` and `nes_pack`. Waits: `ns_line`'s (already taken out) and
     `ns_frame`'s. Sound: one pair around `InfoNES_pAPUHsync` in
     `InfoNES.cpp`. CPU and the line's rest: the frame less those. Sums a
     frame, apart for drawn and not, as five more lines in `/NESTIME.TXT`.
     About 12 cycles a pair, 4 pairs a line: under 1%.
   - Proof before it is flashed: `tests/engine_identity.py`, the
     pin-watched simulation, the bench, as for every build.
3. **Two minutes of real play, not the title** (the mapper design's gate):
   the simulator runs here never left the title screens.
4. Then options 1, 2 and 5 as one build, and option 4 as the next, each
   read against the build before it by the same file.

## Unverified

- **A miss's cost and the cache's line size.** The 8-byte line is the
  cart's own comment (`FW/video.c:88`); one web search found no
  authoritative figure. Everything in time that follows from misses is
  INFERRED until step 2 above.
- **That the 4.1 ms gap is cache misses.** Other parts of it: real play
  against title screens, bus stalls behind core 1, the simulator's own
  error, v0.0.1 against v0.0.3.
- **Real play's opcode mix**: the 94 cycles an instruction and the 6502
  set's few misses are title screens'.
- **Pictures unchanged by options 1 and 5**: argued from the code and (5)
  compared on the host; the simulator's picture check failed alike for
  every build, the base too (stale reference pictures).
- **The input latency chain** (option 3): built from the code's waits and
  v0.0.1's frame times.
- **Core 1's idle figures** assume a 69.85-cycle half cycle and
  `ras_delay` 44 (the default; the cart's bus scan can set another).
- **RAM code and the striped banks**: what core 1's priority costs core 0
  once core 0 fetches from RAM.
- **A bank switch's cycles** and the 2.3 ROM reads an instruction.
- Found on the way, the cart's own source, not this fork's to fix and never
  run: built `A8_LOG=0`, `emulate_video` on an XL/XE goes back to the wait
  for PHI2 high while PHI2 is still high after a cycle that is not the
  cart's, so one WSYNC write is decoded again every 20 cycles and steps the
  record pointer about 4 times (`FW/cart_engines.h`, the `continue` after
  the WSYNC test; INFERRED from the source and a build made to
  disassemble). The 400/800 pass waits for the fall and is not affected;
  `nes_open` refuses `A8_LOG=0` anyway.
- Light guns, PAL, the 400/800 on hardware: not looked at here.
