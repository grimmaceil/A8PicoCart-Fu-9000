# The InfoNES core, from pico-infonesPlus

InfoNES by Jay Kumogata (Jay's Factory), ported to the Raspberry Pi Pico by
Shuichi Takano (pico-infones), extended by Frank Hoedemakers and the
PicoPlus-devel project (pico-infonesPlus). The copies here are pinned to:

    https://github.com/PicoPlus-devel/pico-infonesPlus
    commit 9be9fbf3babef69373e4054bfe3d29edd8fc9c73 (2026-12-19)

The sampled sound (DMC) follows Mesen2, by Sour (GPL version 3 or later, https://github.com/SourMesen/Mesen2). Every file
changed here says so on its first line.

Licences: `doc/GPL2` (InfoNES, GPL version 2), `LICENSE` (pico-infonesPlus,
GPL version 3: its top-level `LICENSE`). Both stay here, beside the files
they cover (`LICENSE` byte for byte upstream's; `doc/GPL2` the same text,
stored by git with LF line ends, upstream's with CRLF), not in a top-level
folder: the repository's own LICENSE is MIT and doesn't cover them (`NOTICE`). InfoNES v0.93J's terms are in
upstream's `infones/doc/readme.html` (not copied): "GPL2", no "or later".

## The files

From upstream's `infones/`, unchanged in the commit that imported them (only
the line ends are LF, by this repo's `.gitattributes`): `InfoNES.cpp`,
`InfoNES.h`, `InfoNES_System.h`, `InfoNES_Types.h`, `InfoNES_Mapper.h`,
`InfoNES_pAPU.cpp`, `InfoNES_pAPU.h`, `K6502.cpp`, `K6502.h`, `K6502_rw.h`,
`InfoNES_NSF.h`, `InfoNES_FDS.h`, `InfoNES_Region.h`,
`mapper/InfoNES_Mapper_000.cpp`, `doc/GPL2`. From upstream's top level:
`zapper.h`, `LICENSE`.

Not taken: the other mappers, `InfoNES_Mapper.cpp` (its table: ours is
`../nes_mapper0.cpp`: mapper 0 alone, whose init hooks the board
`../../nes_video.c` plays, edits 14-20),
`InfoNES_NSF.cpp`, `InfoNES_FDS.cpp`,
`InfoNES_Region.cpp`, `InfoNES_pAPU_Vrc7.cpp`, and all of upstream's SD card,
USB, DVI, menu and settings code. The three headers its submodules supply are
`../shim/`.

## Local edits

Every change to the files above since the import commit
(`git diff <import>.. -- .` shows them all):

1. The core runs from flash: every `__not_in_flash_func(name)` is `name`
   (the name stays, the section attribute goes): `InfoNES.cpp` 10,
   `K6502.cpp` 7, `K6502_rw.h` 2, `InfoNES_pAPU.cpp` 35 (12 of them data
   tables: `pulse_*`, `triangle_50`, `pulse_waves`, `ApuAtl`,
   `ApuFreqLimit`, `ApuNoiseFreq*`, `ApuDpcmCycles*`),
   `mapper/InfoNES_Mapper_000.cpp` 8. Why: those sections go into `.data`,
   and `.data` is copied at power-on, by crt0 at the ring oscillator's
   clock, before the 400/800's cartridge check (`atari_cart.c`, "Power-on").
   Removing the attribute moves the **functions** to flash; the 12 data
   tables stay in `.data`, as any non-const initialised array does (edit 6
   takes ten of them out).
2. `InfoNES_pAPU.h`: `APU_MAX_SAMPLES_PER_SYNC` 882 is 8: one sample a scan
   line (edit 3), so the sound's buffers are 5 x 8 bytes.
3. `InfoNES_pAPU.cpp`: `ApuQual`'s third row (`pAPU_QUALITY` stays 3) is
   `{0x71F0DDB2, 0x71F0DDB2, 0x71F0DDB2, 65536, 114, 15720, 7471104}`: one
   sample a NES scan line (114 CPU cycles), 262 x 60 = 15,720 a second.
4. The emulator's RAM: the four `Frens::f_malloc` calls in `InfoNES_Init`
   (`InfoNES.cpp`) and the one in `InfoNES_pAPUInit` (`InfoNES_pAPU.cpp`)
   are `nes_alloc` (`nes_video.h`, through `../shim/FrensHelpers.h`: the
   firmware's takes it from `cart_ram`, never freed); the `Frens::f_free`
   calls in `InfoNES_Fin` and `InfoNES_pAPUDone` are gone (both never run),
   each `if (X) { Frens::f_free(X); X = nullptr; }` now `X = nullptr;`.
5. The program ROM read in place, 512 bytes at a time (the cartridge
   engine's row scheme, `bigcart.h`: a word a 512-byte file sector, its
   address less its offset; `nes_map` in `../../nes_video.c` fills it):
   - `K6502_rw.h` includes `nes_video.h`.
   - `K6502_Read`, `$8000-$FFFF`: `ROMBANK[(wAddr - 0x8000) >> 13][wAddr &
     0x1fff]` is `*(const BYTE *)(nes_prg[(wAddr - 0x7FF0) >> 9] + wAddr)`,
     a table load and an add as before.
   - `K6502_Write`, `$4014` (sprite DMA): the four copies from `ROMBANK0-3`
     are one 256-byte loop through `nes_prg` (a page can cross a sector).
   - `mapper/InfoNES_Mapper_000.cpp`: `Map0_Init`'s `ROMBANKn = ROMPAGE(n)`
     lines are gone; its `PPUBANK[n] = VROMPAGE(n)` lines stay (`VROM` is the
     graphics' 8K in RAM: `nes_start`; edit 12 takes them out).

   No other read of the program ROM is left: `ROM` is NULL in a session
   (`../nes_port.cpp`); `ROMBANK`, `ROMPAGE` and `ROMLASTPAGE` are left in
   declarations, definitions and comments only (the other mappers used them).
6. `InfoNES_pAPU.cpp`: ten of edit 1's tables are `const`, as nothing
   writes them: `pulse_25`, `pulse_50`, `pulse_75`, `pulse_87`,
   `triangle_50`, `pulse_waves` (`const BYTE *const`; the four pointers
   that take its entries, `ApuC1Wave`, `ApuC2Wave`, `ApuMmc5P1Wave`,
   `ApuMmc5P2Wave`, are `const BYTE *`), `ApuAtl`, `ApuFreqLimit`,
   `ApuDpcmCyclesNtsc`, `ApuDpcmCyclesPal` (and `ApuDpcmCycles`, the pointer
   to one of them, `const DWORD *`). They leave `.data` for flash: `.data`
   17,196 bytes before, 16,844 after (the map). The two noise tables,
   `ApuNoiseFreqNtsc` and `ApuNoiseFreqPal`, stay as they are: they are
   written. `InfoNES_pAPUInit`'s `ApuC1Freq = ApuC2Freq = ApuC4Freq = 0;`
   assigns through the macro `ApuC4Freq` (`ApuNoiseFreq[(ApuC4c & 0x0f)]`,
   `InfoNES_pAPU.h`) with `ApuC4c` just set to 0: it zeroes entry 0 of the
   region's table (upstream's behaviour, kept: the noise at period 0 then
   does not run, `ApuC4Skip` 0).
7. (Two time marks round the sound in `InfoNES_HSync`, v0.0.10 to v0.4: taken
   out again with the logs.)
8. `InfoNES.cpp` (`InfoNES_DrawLine`): the sprite buffer's clear moves
   after the scan of the 64 sprites and, with `compositeSprite`, runs only
   when the scan found one (`nSprCnt`, declared and unused upstream, holds
   the count). `compositeSprite` writes a pixel only where the buffer is not
   0, so a line with no sprite is drawn as before; the clear and the merge
   were 1,576-1,780 cycles of every drawn line (Task B3, the cycle notes'
   option 1). The sprite clipping (`R1_CLIP_SP`) after it runs as before.
9. `K6502_rw.h` (`K6502_Read`): `if (wAddr >= 0x8000)` is
   `if (__builtin_expect(wAddr >= 0x8000, 1))`: -O3 had laid the ROM read
   out as `step()`'s cold path (the opcode fetch behind a taken branch, a
   handler's operand read a `bl` away and a `bl` back). With it,
   `-fno-data-sections -fsection-anchors` for `K6502.cpp` in
   `../../CMakeLists.txt`: the 6502's globals from one base. `step()`
   21,972 bytes to 19,700 (Task B3, the cycle notes' option 2).
10. `InfoNES.cpp` (`InfoNES_HSync`): the drawn lines, `PPU_Scanline >= 4 &&
   PPU_Scanline < 240 - 4`, are `(unsigned)(PPU_Scanline - nes_y0) <
   nes_ny`, the Atari's (`nes_video.h`: NTSC 8-231, 224 lines; PAL 0-238,
   239; `nes_dlist` sets them at the session's first field, NTSC's before):
   one to one, no line drawn the Atari doesn't show (Task P2). Sprite 0's
   hit is worked out apart (`InfoNES_SprHitBgLine`), so only pixels change,
   and upstream's per-drawn-line sprite overflow (its own "todo" says the
   undrawn lines lack it).
11. `K6502_rw.h`: edit 5's two program reads (`K6502_Read`'s and the
   sprite DMA's) index the flat view, `nes_prg[((a - 0x7FF0) >> 9) + (a >>
   13)]` (`../../nes_video.c`: the CPU's four 8K slots of 17 words, word 4 +
   17 x slot + step), for `nes_prg[(a - 0x7FF0) >> 9]`: a slot's words are
   its own bank's, so no piece is put together in RAM for a 16K program and
   the mappers to come switch a slot by refilling its 17 words (Task D1).
   The include's comment says so.
12. The graphics read in place (Task D2), through the graphics view
   `nes_chr` (`../../nes_video.c`: the PPU's eight 1K slots of three words,
   as a 1K bank lies in three file sectors, each word the sector's address
   less the tile's offset in its 4K pattern table; a cartridge with graphics
   RAM has its words point into `PPURAM`, one view for both). A tile's 16
   bytes are `NES_TILE(ch, 12 x table)` (`../../nes_video.h`), a PPU address
   `a` below `$2000` is `NES_PPU(a)` there, `nes_chr[(((a >> 4) + 1) >> 5) +
   (a >> 10)] + (a & 0xfff)`. The 8K copy of the graphics into RAM is gone
   (`../nes_port.cpp`: `VROM` stays NULL):
   - `InfoNES.cpp`: `InfoNES_DrawLine`'s three background fetches (the left
     block, `putBG`, the right block) and its sprite fetch,
     `InfoNES_SprHitBgLine`'s sprite row and background tile, and
     `InfoNES_GetSprHitY`'s rows: `PPUBANK[(ch >> 6) + bankOfs] + ((ch & 63)
     << 4)` is `NES_TILE(ch, chrOfs)`, `bankOfs` 0 or 4 is `chrOfs` 0 or 12.
   - No read past one tile through one pointer, as the chip reads: the fine
     Y is `(PPU_Addr >> 12) & 7` (`InfoNES_DrawLine`; `PPU_Addr` is 16 bits
     and a `$2007` increment can carry into bit 15, which the chip's 15-bit
     v hasn't: upstream then read rows 8-15, and past the last tile; `nYBit`
     takes the same value), and an 8x16 sprite's rows 8-15 are a fetch of
     the second tile, `ch | (y >> 3)` row `y & 7`, at all three sites (the
     draw and `InfoNES_SprHitBgLine` added 16 to one pointer;
     `InfoNES_GetSprHitY` walked one pointer over 16 rows, so rows 8-15 read
     the first tile's plane 1 and the second's plane 0). Tiles 30/31 and
     62/63 of a 1K bank lie in two file sectors.
   - `VROMLimit` is gone: `InfoNES_SetupPPU`'s assignment (its one reader
     was the guard below), then its definition (`InfoNES.cpp`) and extern
     (`InfoNES.h`), with nothing left to read it.
   - `K6502_rw.h`, `$2007`: a read below `$2000` through the view
     (`NES_PPU`); a write below `$2000` is stored through it when
     `byVramWriteEnable` (no graphics ROM in the header:
     `InfoNES_SetupPPU`), not by upstream's per-bank test against `VROM`,
     which, NULL, would pass every write (into the ROM's flash).
   - `mapper/InfoNES_Mapper_000.cpp`: `Map0_Init`'s `PPUBANK[n] =
     VROMPAGE(n)` lines and its `InfoNES_SetupChr()` call (an empty body)
     are gone. `PPUBANK[0-7]` keep `InfoNES_SetupPPU`'s `PPURAM` pointers,
     which nothing reads now (the dead MMC5 branches read
     `Map5_Ex_Chr_Bank`).
13. The picture, sound and line code runs from RAM in a NES session (Task
   C1): its definitions are `NES_RAM(name)` (`../../nes_video.h`: the
   section `.nes_ram.<name>`, which `../../memmap_custom.ld` places in RAM
   past `.bss` and `game_open` copies in from flash), where edit 1 took
   their `__not_in_flash_func(name)` away. `InfoNES.cpp`:
   `InfoNES_SetLineBuffer`, `InfoNES_HSyncDraw`, `InfoNES_Cycle`,
   `InfoNES_HSync`, `InfoNES_DrawLine`; `InfoNES_pAPU.cpp`:
   `ApuWriteWave1-5`, `ApuRenderingWave1-5`, `InfoNES_pAPUHsync`. The
   code is the same; their calls into flash (`K6502_Step`,
   `getPassedClocks`, the SDK's divide and `memset`, the once-a-frame
   calls) go through the linker's veneers. (`dmcAdvance` was in the set
   from Task C1 to D3: its live callers are the 6502's DMC register
   handlers, in flash, so it is back in flash, its definition edit 1's.)
14. The cartridge's boards (Task D3): mappers 0, 2, 3, 7 and 66, one
   latch each, are `../../nes_video.c`'s engine (a row a type: which
   bits switch which slots of the program and graphics views, the one
   screen; `nes_map`, `nes_write`):
   - `../nes_mapper0.cpp`'s `MapperTable` has the five numbers, each with
     `Map0_Init`.
   - `mapper/InfoNES_Mapper_000.cpp`: `Map0_Init` sets `MapperWrite` to
     `nes_write` (for `Map0_Write`, which stays, unused) and ends its
     bank setup with `nes_write(0x8000, 0)`, the latch's power-on value
     (no page gives one; 0 as emulators), which fills the views before
     the 6502's reset vector is read and sets mapper 7's one screen after
     `InfoNES_SetupPPU`'s header mirroring.
   - `InfoNES.h`: `InfoNES_Mirroring` is `extern "C"`, so `nes_write`
     (C) sets mapper 7's one screen through it (`InfoNES.cpp` defines it
     after that declaration: the same code, a C symbol).

15. MMC1, mapper 1 (Task D4), and the read-modify-write rule:
   - `../nes_mapper0.cpp`'s `MapperTable` has 1 too, with `Map0_Init`.
   - `mapper/InfoNES_Mapper_000.cpp`: `Map0_Init`'s two lines of edit 14
     are one, `MapperWrite = nes_on();`, at the second's place:
     `../../nes_video.c`'s `nes_on` is the board's power-on (a latch's 0,
     MMC1's reset over zeroed registers), which fills the views and sets
     the name tables, and returns the board's write (`nes_write`, a latch;
     `nes_mmc1`, MMC1's serial port).
   - `K6502.h`, `K6502_rw.h`: `K6502_Write` takes a third argument, a
     read-modify-write's old value; the two-argument form (every other
     caller) passes `byData` again. Its `$8000-$FFFF` case gives
     `MapperWrite` that old value when the board's row has `NES_MMC1`
     (`nes_f`), then the new value too where the new alone has bit 7
     (Task D4b): the 6502 writes the old value and then the new on the
     next cycle, and MMC1's serial port ignores the second, all but its
     bit-7 reset, which "is never ignored" (NESdev's MMC1 page). So `INC`
     on a `$FF` byte resets it and its `$00` is dropped (Bill & Ted),
     and `RRA`'s new bit 7 after an old value without it resets it
     (Shinsenden). Every other board gets the new value, as before. A
     plain write (`byOld` = `byData`) is one call; `step()`'s source is the same (GCC lays it out anew: 19,744 -> 19,636 bytes). Task R writes the case as the D4b review's three lines: the rare first call (MMC1, the new value alone with bit 7: `MapperWrite(wAddr, byOld), byOld = byData`), then the one call v0.0.19 had (`MapperWrite(wAddr, nes_f & NES_MMC1 ? byOld : byData)`). `byOld` then lives past no call, so no write copies it to a saved register: every write but an MMC1's takes v0.0.19's instruction count (D4b's form copied it: a cycle on every write at any address, about 10 us a frame in Contra's 2,424 writes); an MMC1 write takes 4 cycles more than D4b's (the test before its call), and `step()` is D4b's, instruction for instruction.
   - `K6502.cpp`: the twelve read-modify-write macros (`DEC`, `INC`, `ASL`,
     `LSR`, `ROL`, `ROR`, `SLO`, `RLA`, `SRE`, `RRA`, `DCP`, `ISC`) pass
     their old value as that third argument (`SLO`, `RLA`, `SRE`, `RRA`
     keep the new one in `byD1`, so `byD0` stays the old). A zero page
     address still folds the write to a RAM store; at the others `step()`
     loads the old value into a register, and its size is v0.0.18's (Task
     D4's report counts it).
   - `InfoNES.h`: edit 14's comment names `nes_video.c`'s boards.

16. MMC3, mapper 4 (Task D5), and the 6502's IRQ line as a level:
   - `../nes_mapper0.cpp`'s `MapperTable` has 4 too, with `Map0_Init`;
     `mapper/InfoNES_Mapper_000.cpp`: `Map0_Init` sets `MapperHSync` to
     `nes_hsync` (`../../nes_video.c`, in RAM) when the board's row has
     `NES_MMC3`, else to `Map0_HSync` as before (the other boards pay
     nothing). `nes_on` gives `MapperWrite` `nes_mmc3`.
   - The scan line counter: `InfoNES_Cycle` calls the hook after each
     line's 6502 slice, drawn or not, and it clocks on lines 0-239 and the
     pre-render line while `$2001` shows the background or the sprites. The
     chip counts rises of PPU A12, which InfoNES hasn't: the same with the
     background at `$0000` and the sprites at `$1000` (cycle 260 of each
     line). **A known difference otherwise**: the tables the other way
     round (the chip: cycle 324 of the line before), 8x16 sprites from both
     tables (up to four clocks a line), both in one table (none), `$2006`
     writes (each rise of A12 a clock).
   - `K6502.h`, `K6502.cpp`, `InfoNES_pAPU.cpp`: `IRQ_State` is two wires in
     a byte, asserted while it differs from `IRQ_Wiring` (1), so every test
     of it is as it was. Bit 0 low is the APU's request (`IRQ_REQ` clears
     that bit alone; taking the IRQ, `procNMI`, sets it again: a pulse, as
     upstream's); bit 1 high is MMC3's, a level until its `$E000`:
     a handler that leaves without it is entered again, and `$E000` takes
     back one that waits behind I. The DMC's `ownsIrqLine` looks at bit 0.
   - `K6502.cpp`: `CLI`, `PLP` and `RTI` that leave I clear with the line
     asserted end the slice (`irqPoll`; `endSlice`, out of
     `K6502_RaiseNmi`'s body), so `stepSliced` takes the IRQ there: `PLP`
     and `RTI` waited for the next line's start, `CLI` had the entry written
     out in `step()`. The chip takes it right after `RTI`, and one
     instruction later after `PLP` and `CLI`: here at once after all three
     (`CLI` as upstream). `step()` 19,636 -> 19,388 bytes.

17. The other boards of one latch, and DxROM (2026-12-23; the numbers:
   `../../nes_video.c`'s `nes_types`):
   - The mapper's number is read in one place, `nes_type` in `nes_video.c`:
     `nes_start` clears it in `NesHeader`, so `InfoNES_Reset` always finds
     mapper 0 and `../nes_mapper0.cpp`'s `MapperTable` has only that. (An
     old tool's name over bytes 7-15, "DiskDude!", made mapper 1 a 65:
     bytes 12-15 not all 0 in a header without NES 2.0's mark, and the
     number is flags 6's four bits, as NESdev's INES page says.)
   - `mapper/InfoNES_Mapper_000.cpp`: `Map0_Init` gives a board whose latch
     is below `$8000` (`NES_LOW`) its write as `MapperSram` (`$6000-$7FFF`,
     after the store to the RAM) and `MapperApu` (`$4018-$5FFF`) too.
18. `K6502_rw.h`, a `$2007` write below `$2000` (2026-12-23): stored if
   `nes_wr` (`nes_video.h`) has the bit of the address's 1K slot, in place
   of `byVramWriteEnable` (edit 12): mapper 119 shows graphics ROM and RAM
   side by side. Boards of one kind have all bits or none: as before.
19. A counter of the 6502's cycles (mappers 64, 65, 69; `NES_CNT`,
   2026-12-23): `Map0_Init` sets `MapperHSync` to `nes_cycles`
   (`nes_video.c`) and `SCANLINE_FRAC_NUM/DEN` to 1/3, the chip's 113 2/3
   cycles a line (every other board but edit 21's keeps 114: v0.3.22's pictures).
   `K6502.h`: `K6502_Now` has C linkage, for `nes_video.c`. An IRQ is taken
   at the start of the next line's slice, as edit 16's; a line is drawn
   after its slice, so a `$2006` pair at a line's end already moves that
   line: Klax's line 214 is the next row's.
20. MMC2's and MMC4's latches (mappers 9, 10; `NES_LAT`, 2026-12-23):
   `Map0_Init` sets upstream's two hooks, `MapperPPU` and `MapperSprPPU`,
   to `nes_fetch`. `InfoNES.cpp`:
   - The hook gets tiles `$FD` and `$FE` only. The tile loop looks for the
     next one ahead and draws the run up to it, then calls: with upstream's
     test inside the loop a hooked line cost 23 cycles a tile more. The
     loop, now without a test, is every board's: `InfoNES_DrawLine`
     3,652 -> 2,840 bytes, the pictures byte for byte the same.
   - It gets the line's 34th tile too, which the chip fetches and doesn't
     show.
   - `InfoNES_LatchLine`: the lines outside edit 10's 224 aren't drawn, but
     their tiles and sprites still reach the hook: Punch-Out's sprite that
     puts the latch back is on line 1.
   - `sprLatchBuild` and `sprLatchLine` (in RAM, with its caller's two
     tests) give it the tile's row (address bits 1-3): MMC2's `$0000` latch
     takes the top row alone.
21. Mapper 71 (Camerica; `NES_LEN`, 2026-12-23), for Fire Hawk, whose
   missions froze or flashed black without either:
   - `Map0_Init` gives it edit 19's 113 2/3 cycles a line: its split is
     timed by the DMC's IRQ (NESdev's "Tricky-to-emulate games").
   - Sprite 0's hit is worked out at line 0 from the name tables of that
     moment, but the game picks its terrain's (`$9000`) on line 2-4, and
     met the panel's row instead: line 187 for 180, and its wait for the
     hit ended after the next NMI. `nes_video.c` asks again at that
     write: `InfoNES_GetSprHitY` has C linkage, and
     `InfoNES_SprHitBgLine` advances the scroll from the line being run,
     not from 0 (at line 0 the same). A `$2006`, `$2005` or bank switch
     above the sprite is still not seen, on any board.
22. `InfoNES_pAPU.cpp`, the wave and length tables (v0.3.26): `pulse_25/50/75/87`,
   `pulse_waves`, `triangle_50` and `ApuAtl`'s values were DarcNES's (its `nes_psg.c`:
   no commercial use). In their place, written from NESdev's pages: `ApuDuty` (the four
   duties' eight steps, so `Index >> 26` for `>> 24`), `ApuTriangle` (steps of 17, not
   of 16 with one of 15) and `ApuAtl` (the documented half frames, halved: code 4 is 20
   frames, was 19). The pulses are no longer upside down; the levels (0-255), the
   mixer (`../nes_port.cpp`) and the high-pass (`nes_level`) are as they were.
   `tests/nes/test_apu.cpp` holds the three to the documented behaviour.
23. `InfoNES.cpp` (`InfoNES_HSyncDraw`; branch `zoom`): a drawn line's test of `IsNSF`
   (always false here: no NSF) is `nes_aspect`'s: set, the line goes to `nes_line2`
   (`../../session.c`), not `InfoNES_PostDrawLine`. The normal view pays nothing for it.
24. `InfoNES_pAPU.cpp`, a sample is its voice's mean over the scan line, and the notes' pitch (v0.4.2.2;
   `tests/nes/test_mean.cpp` holds both to NESdev's APU Pulse, APU Triangle and APU Noise):
   - `ApuRenderingWave1-4`: upstream read each voice at one point of the line, so a pulse's overtones over half the
     line rate came back as false tones (17 dB under the note, 10 at worst) and a noise that shifts 14 or 28 times a
     line was shifted once (11.6 dB too loud at period 8). Each sample is now the mean over the line's 114 CPU cycles,
     from the phase at its two ends, no stepping: `ApuPulse` (the part of the line the pulse is high), `ApuTriangleSum`
     (the steps' sum to a phase), the noise's shifts eight at once, the clear bits counted. `ApuC1Wave`, `ApuC2Wave`
     (edit 6's pointers) and `ApuTriangle` (edit 22) are gone; `ApuDuty` is MMC5's alone.
   - The noise's byte is 16.5 x its volume (0-247), was the volume: `../nes_port.cpp`'s weight for it is 6, was 99.
   - Edit 3's row: its three magics are `114 << 24`, the line's 114 CPU cycles in the triangle's and the noise's steps,
     exactly (`0x71F0DDB2` was 0.05 % under it).
   - The pitch: `ApuPulseSkip` is `(ApuPulseMagic << 1) / (t + 1)`, the triangle's skip `ApuTriangleMagic / (t + 1)`,
     NESdev's periods. Upstream's `magic / (t / 2)` and `magic / t` were 3 to 21 cents sharp from A3 to A5, up to 58
     above (the triangle to 64), and gave the periods t and t + 1 one pitch.
   - `InfoNES_pAPUInit` no longer zeroes `ApuC4Freq` (edit 6's last sentence): the noise runs at period 4, `$400E` 0.
     The two noise tables stay in `.data`: the mean reads the period every line.
25. `InfoNES_pAPU.cpp`, the halted triangle (2026-12-28; `tests/nes/test_apu.cpp`): `ApuRenderingWave3` gave 0 once a
   counter had ended the note, with the voice off in `$4015`, and at periods 0 and 1. The chip stops the sequencer
   and keeps its step (NESdev, APU: "It will continue to output its last value rather than 0"), so the 0 dropped the
   output at every note's end by the step it stood on: 13.2 levels of 60 at the mean, 24.9 at most, 11.7 dB under the
   triangle in 200-5,000 Hz. The byte is now 17 x the step the index stands on, the index kept: the next note goes on
   from it. Periods 0 and 1 with the counters running, where the sequencer steps at 55.9 and 28 kHz, give the wave's
   mean, 128 (APU Triangle: "ultrasonic frequencies are averaged into constant output at roughly half amplitude"; the
   pop at the change is the chip's). One byte stored, no `memset`: a line is one sample (edit 3's row).
   `InfoNES_pAPUInit` zeroes `ApuC3Index` with the others' (CPU power up state: after reset phase 0, the output 15).
26. `K6502_rw.h`, the pads' reads (2026-12-30; `tests/nes/test_knob.cpp`): the latches' bits 8-31, 0 but in Arkanoid (`../nes_port.cpp`), come
   with the pad's bit: `$4016` bit 1, `$4017` bits 4, 3 and 1, its knob and button.

Mapper 0 is compiled through `../nes_mapper0.cpp`, which includes
`mapper/InfoNES_Mapper_000.cpp` as upstream's `InfoNES_Mapper.cpp` did.
