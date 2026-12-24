# sf2 (CAR 63) on the 800XL: corrupt text. Findings so far

Working notes of the debugging session of 2026-12-12 (v0.2.22). No fix yet: root cause first.

## The fault
The 800XL, v0.2.22: sf2 v1.14 (Flash MegaCart 4 MB, CAR 63) plays, but its menu has horizontal lines and all
text is corrupt (glyphs "rolled", from a wrong address; colour tables wrong). Right on a MiSTer's core; Flicky
(110) right; every BIGRAND and TheCart test passes on the 800XL.

## What sf2 does (Altirra 4.40, 800XL 64K NTSC, access breakpoints, no stop)
- 0 reads of $D500-$D51F in 900 frames.
- Frames 246-422: a loader at $0700 in RAM, 336 bank writes a frame. Its loop, per byte:
  `LDX $00 / STX $D500` (bank 1, 2 or 3 on) `/ LDA ($A0),Y` (the cartridge) `/ LDX #$FF / STX $D500` (off)
  `/ STA ($A2),Y / STA $D019 / INC ...`. Three copies: bank 3 $81E1-$91CB to $C000 (the RAM under the OS),
  bank 1 $8000-$A42A to $275D, bank 2 $8000-$BF60 to $8000: THE RAM UNDER THE CARTRIDGE, the cart off.
  The cartridge's read comes 5 cycles after the "on" write, the RAM's write 6 cycles after the "off" write
  (STA (zp),Y: a dummy read of the same place the cycle before). 29,556 off/on pairs in all.
- After the loader the cart stays on (frames 470-2500, the title and the demo): the main code runs in RAM
  $1000-$7FFF and calls into banks ($F0-$F3, 0, 1, 4, 5, $E0-$E5, $FD); the VBI ($1621) switches to $FD,
  calls $1129 and restores the bank ($00); a DLI ($160B) switches to bank 5. The title's fonts and screen
  are in the RAM under the OS ($E000-$FBFF, PORTB $FE), display list $6000, ANTIC mode 4.
- THE TEXT SCREENS (after a button; frames 1150-2200 with the probe "pressing" by patching $6056/$16AA): banks
  $E0, $E1... each a whole screen with its own code: the 6502 waits in the bank ($B84B), and EVERYTHING ANTIC
  fetches is the cartridge's ROM: display list $8000, rows $8023 on, character sets $8800-$ABFF (CHBASE $88-$A8,
  set by DLIs whose code is in the bank too), players at $B000. The bank is on all the time: no $FF write there.
  Once a frame the VBI (lines 250-257) switches to bank $E7 (the music) and back, so the cart's 16K buffer is
  filled anew every frame and never whole: the bytes ANTIC gets come straight from flash.
- sf2's interrupt code for sampled sound ($1330, $4AC3: cart off, a sample from the RAM, the bank back) and a
  raster kernel at $CF2D (cart off, WSYNC, samples and colours per line, the bank back) exist; not seen running
  in the probes.

## Hypotheses
1. RD4/RD5 late: REAL IN THE ENGINE, NOT WHAT THE TEXT SCREENS HIT. The simulation: RD4/RD5 change 188-269 ns
   after PHI2's fall of the cycle after the write. A cycle that is itself an access to the 8K being switched
   sees it: BIGOFF63 with ANTIC's fetches from $B800 fails by 7 ANTIC reads right after an "on" write (the
   select comes with RD5, ~250 ns into the cycle; the first read needs ~300 ns from it). The 6502 can't hit it
   in sf2's loader (5-6 cycles between the write and the access). On the text screens nothing is switched off
   or on at all. Open for the game itself (the sample interrupt switches off and on all the time).
2. Off/on logic: KILLED for sf2's loader in the cycle-exact simulation (BIGOFF63, nodma: PASS, 24,609 bank
   writes, 0 errors, RD never wrong at an access). Never run on the real 800XL: BIGOFF63 is the test.
3. ANTIC's fetches from the cartridge: THE ONE LEFT, AND IT FITS. Everything the corrupt screens show is read
   by ANTIC from the cartridge, straight from flash; no test checks an ANTIC read on the real machine
   (BIGRAND's eight lines from $B800 are a pattern nobody can judge, its character set is the OS's). In the
   simulation the pattern (anticcart) is right while ANTIC's address comes as the 6502's (tads 140: bytes
   116 ns before the cycle's end at the least; anticads=180: 87 ns), and late from anticads=220 on (52 ns,
   12 ns at 260). A read from flash needs 300-324 ns from the address (22-26 cycles, the flash's 48, the poll),
   a byte from the buffer 184 ns less. NOT KNOWN: when ANTIC's address (and the MMU's S4/S5 with it) is on
   the 800XL's bus in ANTIC's cycles, and whether it settles in one step (sample 2 comes 36-40 ns after
   sample 1: lines that settle later than that start a flash load on a wrong address: a glyph "from a wrong
   address"). Only the 800XL can say: BIGANTIC63 (below).

## Next (the 800XL, v0.2.22, nothing flashed)
- BIGANTIC63.CAR: four blocks alike and still? Mode 0/2 (buffer) right and 1/3 (flash) wrong: ANTIC's bytes
  come too late from flash: the fix is on the buffer's side (sf2's bank must stay in RAM over the VBI's
  switch) or the read's cycles. All modes wrong: the address sampling. Block 2 or 3 alone: rows or set.
- BIGOFF63.CAR: RAM BAD / CART BAD must stay 0000.

## The reproduction's tools (new)
- tests/bigtest/bigoff.asm: BIGOFF<type>: sf2's copy loop, the RAM under the cartridge read back, cart and
  RAM read in turn, a write to the ROM. Built for now by a scratch script (mkbigtest.assemble +
  rand_image, -d:OFFV=255).
- tests/sim/bus_sim.mjs, bcrun= on an XL/XE: S4/S5 as the MMU makes them (low only while RD4/RD5 is high),
  what the 6502 gets and where its writes go by RD4/RD5 at the read's check point, and a report line
  "RD4/RD5: N changes, a-b ns after PHI2's fall; N in a cycle that is an access to the 8K they switch".
- v0.2.22, BIGOFF63, 1 pass on the XL bus: the program's counts 0 0 0; FAIL by 7 ANTIC reads of $B8xx in the
  cycle right after an "on" write: the byte 42 ns before the cycle's end at the least (wrong at the 70 ns
  point). RD4/RD5: 49,218 changes, 188-269 ns after the fall; 10 in a cycle that reads the 8K they switch.
- tests/bigtest/bigantic.asm (mkbigtest.py --antic): BIGANTIC63, for the eye. In Altirra: runs, modes change,
  BAD 00. mkbigtest.py --off: BIGOFF63 (and 27-32, 64). Altirra: 14 passes, counts 0.
- bus_sim.mjs: anticcart (ANTIC's screen all the cartridge's), anticads=ns.

## 2026-12-12, later: v0.2.23 and BIGANTIC v2
- The cart's drive had a corruption bug (fixed in v0.2.23); sf2.car and the first BIGANTIC63 on it each had a
  damaged sector. On v0.2.23, files verified: sf2 better, its text still corrupt, varying from run to run. The
  first BIGANTIC63 (stripes for the eye): block 3 (rows from RAM, set from the cartridge) right most often:
  suspect ANTIC's row fetches from the cartridge.
- BIGANTIC v2 (bigantic.asm, mkbigtest.py --antic: BIGANTIC63.CAR, BIGANTIC28.CAR): mode 4, five colour bars,
  collisions counted per block and mode (the file's head says how). Altirra: 0000 everywhere over 2200 frames;
  a spoilt row byte ($8104) or set byte ($9200): every block counts every frame. Not in the bus simulation
  (no GTIA, no interrupts).

## 2026-12-12, the fix: v0.2.25 (branch release-rc)

### Root cause
The buffer was given to another view at every switch. bc800.S's bank side (core 1) started its fill over at any
switch to a view that wasn't the buffer's: 16 cycles that aren't the cart's to copy the view, then 2 bytes a
such cycle, $A000-$BFFF's 8K first, then $8000-$9FFF's: 8,208 of them for 16K. sf2's text screens switch to the
music's bank ($E7) once a frame and back:
- measured (Altirra 4.40 on the bench's Windows machine, 800XL NTSC, 1,210 frames of $D500 writes): $E7 at line
  250, the screen's bank back at line 255: 492 bus cycles in 708 frames, 496-598 in about 150, the longest 787;
- the way back started the fill for the screen's bank from zero, every frame; and the 6502 waits IN the bank, so
  hardly a cycle is free (in the simulation about 21 a line): a frame gives some 5K of $A000's half, and
  $8000-$9FFF (the display list, the rows, the sets from $8800) NEVER got into the buffer. Everything ANTIC
  fetched came from flash: 184 ns later than from the buffer, and that is late for ANTIC's cycles on the 800XL
  (the simulation: from anticads=220 on).
BIGANTIC's FLASH modes do the same before every block (the DLI's switch away and back): a block's bytes all
came from flash. NOT EXPLAINED from the code: that the 800XL shows it only at the first row's top there (a read
from flash after a read is 20 ns later than a first read: the one difference seen).

### The fix (bc800.S, BC8_VIEW and .L_stay; bigcart.c: two words in bc8_bank_t)
The buffer stays with its view until another has STAYED: a switch to another view than the buffer's puts the
fill's state aside (P_SAVE) and counts 2,048 cycles that aren't the cart's in the new view (P_STAY; state 9 of
r11), from its start at every such switch (A, B, C: C's stay counts from C's switch). The new view's bytes
come from flash meanwhile (as they did while the fill ran). Back at the buffer's view before the count is out:
the state back, the shared pointer to core 1's own view: the buffer's bytes from RAM in the next cycle, a fill
under way goes on. The count out: the buffer is the view's in sight, the fill from its start. RD4/RD5 and the
selects follow every switch (before: not on the "same view" path). The read loop (core 0): not one instruction
changed. The switch's worst path after the fall: 1 cycle more.
2,048: 2.6 times sf2's longest excursion, if every cycle of it were free.

### What it costs
- A bank switched for good: whole in RAM after 10,256 free cycles instead of 8,208; from flash until then, as before.
- Two banks displayed in turn, each for more than 2,048 free cycles: as before (neither ever whole), the fill
  2,048 later each time. Each for less: better: the one the buffer has comes from RAM.
- A cart off and on (sf2's loader, per byte), interrupt code switching away and back: the buffer stays.

### The proof (the bus simulation, the XL bus; never a proof of timing: the 800XL decides)
tests/bigtest/bigvbi.asm, mkbigtest.py --vbi EXC[:OTHER[:VIA]] (BIGVBI63.CAR); bus_sim.mjs: a read of $D40B is
VCOUNT. The 6502 waits in the cartridge; at line 248, from RAM: the bank away, EXC * 100 cycles, back; ANTIC:
anticcart. `bus_sim.mjs UF2 xl expect-pass MAP fs=<mkflashfs of the CAR> bigcart=63 bcimg=BIGVBI63.CAR bcrun=2
anticcart anticads=220 settle=20 s5clean xip=7 reset=por maxms=1e9`:

| the run | v0.2.24 (61c02adc) | v0.2.25 (6f26725a) |
|---|---|---|
| --vbi 8 (800 cycles away, sf2's longest), anticads=220 | FAIL: 20 ANTIC reads wrong in the first rows after the switch ($8000, $b260, $9ff8, $8102...); 51 ns at the least | PASS: 28,296 ANTIC reads, 235 ns at the least; 213,082 bytes from the buffer, 0 from flash |
| the same, anticads=260 | | PASS, 188 ns at the least |
| the same, anticads=180 (the control) | PASS, 87 ns at the least, 24,478 bytes from flash | |
| --vbi 8:ff (the cart off instead), 220 | | PASS, 0 from flash; RD4/RD5 32 changes, none wrong |
| --vbi 12:0:1 (two banks, 1,200 cycles each: more than 2,048 together), 220 | FAIL | PASS, 0 from flash: the count starts anew at B to C |
| --vbi 12:0:ff (a bank, then off), 220 | | PASS, 0 from flash |
| --vbi 40 (4,000 cycles: a switch for good, twice a frame), 220 | | FAIL as predicted (the screen's bank must stay 2,048 and fill anew behind a 6502 in the cart); 180: PASS |

### The other checks on v0.2.25 (6f26725a)
- BIGOFF63, 1 pass: the 400/800 bus PASS; the XL bus, nodma: PASS, RD4/RD5 49,218 changes, 192-260 ns after the
  fall, none wrong; the XL bus with ANTIC: FAIL by the same 7 ANTIC reads as v0.2.24 (hypothesis 1 above: a read
  in the cycle after an "on" write; RD5's time, not the buffer's).
- BIGRAND42, 30, 33 and 63, 1 pass each on both buses (13.1-13.2 million bus cycles a run): counts 0, no read wrong.
- run_tests, ram_only, stack_room, check_private; the bench: the simulation 443 of 445 (the 2 stale tapetest),
  Altirra 184 cases, 0 failures; BIGANTIC28 and 63 in Altirra: 0000 everywhere.

### Next: the user's 800XL (nothing flashed yet)
sf2's text screens; BIGANTIC63 and BIGANTIC28: modes 1 and 3 (FLASH) must now look as modes 0 and 2. If the text
is still corrupt: the buffer isn't the cause on the machine, and what is left is hypothesis 1 (RD4/RD5's time).

## v0.2.25 on the 800XL (2026-12-12)

**v0.2.25 on the hardware (the user, 2026-12-12):** the 800: all tests pass (BIGRAND110, BIGRAND30, TheCart's Williams 64 KB, a disk). The 800XL: sf2 "looks better on the menu and the player match up screen but there is still corruption"; BIGANTIC28 and BIGANTIC63 "look the same as last time": corruption at the top of the first row in the FLASH modes (1, 3), BUFFER modes (0, 2) clean, all counters 0. So the buffer fix helped sf2 but is not the whole cause: BIGANTIC's FLASH-mode fault is untouched by it. Open: the next suspects are the cycle(s) right after a bank switch on the XL bus (core 1's switch work against the next sample point and D0-D7's turn to outputs; RD4/RD5 timing), to be shown in the simulation with BIGANTIC's exact pattern before any change.

**The lead for the second cause (2026-12-12, the user's question):** the 800XL was never tuned as the 800 was. The 800 scans its bus at every start and samples in the middle of its measured clean window (45-67, sample 53 = 212 ns; /TIMING.TXT). The XL/XE has no scan (its /TIMING.TXT lines: "XL/XE: PHI2 timing, no scan"): the engine samples at a FIXED 53 core cycles after PHI2's fall (BC8_XL_SAMPLE, bigcart.h), a number copied from the 800 at v0.2.19 and never measured on the 800XL. An address sampled before ANTIC's address and S4/S5 have settled gives "glyphs from a wrong memory address" (the user's first description). Next: measure the 800XL's clean window (a scan like the 800's, with PHI2) or one test build with a later XL sample point, one change, the 800XL decides; the simulation first with BIGANTIC's pattern and ANTIC's address late.

## 2026-12-12, later: BIGANTIC's fault was the test's; the 800XL's bus is clean (v0.2.26)

- **BIGANTIC v2's "corruption at the top of the first row" was the test program's.** Block 1's DLI sat on the last blank line before the block and ran ~110 cycles (Altirra's beam log: its `STA WSYNC` at line 64, cycle 5-19 in mode 0, 13-19 in mode 1: line 64 is block 1's first). So WSYNC held the 6502 to that line's cycle 105 and CHBASE changed after the line's fetches: block 1's first line came from the OS's font (the VBI's CHBASE $E0). Only block 1 shows it (blocks 2-4 switch between two identical sets), and the OS font's top rows are blank, so no collision was counted. Altirra shows it in every mode with its own cartridge (no Pico): the earlier Altirra checks read only the counters. **v3** (`bigantic.asm`: `$e0,$00` for each `$f0`, the DLI a line earlier) is clean in Altirra and, on v0.2.25/26, **on the 800XL in all four modes**. Caveat: from v0.2.25 on, the FLASH modes are served from the buffer too (the stay logic keeps it over their brief switch); on v0.2.24 they read flash, and the only fault the 800XL showed there was this artifact.
- **The 800XL's bus timing** (v0.2.26: the menu's bus scan on the XL/XE too, as core 1 samples): `25 ########*######## 57`, every step clean: the address and the selects are in by the scan's first step; the engine's fixed 53 is well inside. Not the cause.
- **sf2 on the 800XL**: still corrupt, "only slightly better" than v0.2.24. Both leads (BIGANTIC's FLASH modes, the XL's sample point) are cleared; what is left of the list: RD4/RD5's time after an "on"/"off" write (hypothesis 1: sf2's sample interrupts and raster kernel switch the cart off and on all the time), and flash latency for reads back to back while the 6502 waits in the cart (a bank served from flash before its fill: more than a frame of free cycles when the 6502 waits in the cart).

## 2026-12-12, the cycles look (branch `cycles`, from v0.2.26): the stay never ran out

### What sf2's text screens are, from its own code (bank $E0 of the image, disassembled)
- The display list at $8000: `44 23 80`, then 29 more mode-4 rows, 15 of them with a DLI, `41 00 80`: 240 lines of
  display, no blank line.
- The NMI's vector is $BD9D, in the bank (the OS ROM is off); the DLIs chain through `JMP ($1C69)`, 13 handlers in
  the bank, **144 `STA WSYNC` a frame**: for 144 lines the 6502 stands on an opcode fetch in the bank, held by RDY:
  cycles that are the cart's.
- The wait: `$B84B CMP $01 / BEQ $B84B`: 6 cycles, one of them ($01) not the cart's.
- So the 6502 leaves some 1,500 cycles a frame that aren't the cart's (an estimate from the code, not a trace;
  the simulation's BIGVBI left 5,500: its wait reads VCOUNT, 1 cycle in 7, on all 262 lines, and ANTIC's nine
  refresh cycles a line counted too).

### The cause (v0.2.25/v0.2.26)
BC8_STAY counted 2,048 cycles **that aren't the cart's**, from its start at every switch to another view than the
buffer's. sf2's screen bank comes after a switch, and the VBI switches away and back every frame: the count is
started again every frame and needs 2,048 free cycles within one. With some 1,500 (and ANTIC's refresh cycles, if
the 800XL's MMU shows them as not the cart's, 2,358 more: not known) the stay doesn't run out, or only just: the
screen's bank doesn't get the buffer, and every byte ANTIC fetches comes from flash, late for ANTIC's cycles,
every frame. The user's report on v0.2.26 fits: character text garbled and flickering, never settling, worse
after a new screen; bitmaps clean. BIGVBI couldn't show it: its screen bank is the power-on one, which is in the
buffer before the start.

### The candidates (one commit each; bc8_bank and both read loops instruction-identical to v0.2.26, by objdump)
- **A, `580a39b` + `2c65485`** (XL/XE bank side): in a cycle that is the cart's (a select low, CCTL high, not
  Bounty Bob) core 1 counts the stay and stores the four bytes read in the free cycle before, where no piece ends
  with them. The stay is 2,048 bus cycles (1.1 ms; sf2's excursion is 492-787); a free cycle between two of the
  cart's reads four bytes every time (the fill twice as fast there). The flash read, the view's copy and a piece's
  end wait for a free cycle as before. `2c65485`: the first commit lengthened a $D5xx cycle's way to its window
  from 5 cycles to 11, and the bench lost a switch by data in the cycle right after another one (types 12, rom32,
  61 on the XL bus): the CCTL test now comes first, 5 cycles as before. That second switch has a few cycles'
  margin in v0.2.26 too (lead 4, for switches by data as well): the simulation's poll phase is locked, the
  machine's is not.
- **B, `26e1f92`** (XL/XE bank side, on A and C; first made as `7302e13` on A alone): after a switch by a written byte RD4/RD5 are set right after the
  pointer's store, before the stay's logic (hypothesis 1 above: the cycle after an "on" write).

### Looked at and left (the list)
- Core 0's read loops: no cycle is wasted. Between the address and the flash load are the two samples and their
  tests (28 ns to sample 1, 36-40 ns to sample 2, 6 cycles of tests in the 16K loop): shortening them is another
  sampling design for an XL/XE's own read loop, not a saved cycle.
- Core 1's wait for the sample point loads P_CC_HI and moves r10 at every turn (8 cycles a turn): the sample is
  taken 59 cycles after core 1's fall, not 53 (pins 280-300 ns after PHI2's fall). 5 cycles a turn would take it 3
  earlier: no gain for a byte (D0-D7 go on 235 ns before the cycle's end), and it moves the sample point.
- RD4/RD5 from two words kept in the view (no shifts): 12 cycles (48 ns) earlier than B; a view's format changes.
- The SSI with 8-bit frames for the read loop's bytes (6 flash clocks, 48 ns, less a load): not in the
  simulation, and the fill reads words.
- The fill's flash read in a cycle that is the cart's but served from the buffer: a new mechanism, not a cycle.
- A second look at the selects after the sample point (an ANTIC address later than 280 ns gets no D0-D7 at all in
  its cycle): BIGANTIC is clean on the 800XL, so not needed there.

### The bus simulation (XL bus; logic and cycle counts, never the 800XL's analog timing)
`mkbigtest.py --vbi 8:e7::e0:2` (the screen's bank $E0 is not the power-on one, $E7 away 800 cycles once a frame,
the wait 1 cycle in 19 not the cart's), `bcrun=3` (12 frames), `anticcart settle=20 s5clean xip=7`:

| the run | v0.2.26 (29c52db) | A (2c65485) | A + B (7302e13: B on A alone) |
|---|---|---|---|
| anticads=220 noref anticfrom=4 | FAIL: 93,195 bytes from flash, ANTIC 51 ns before the cycle's end | PASS, 235 ns | PASS, 235 ns |
| the same, anticads=260 | | PASS, 199 ns | PASS, 199 ns |
| anticads=220 anticfrom=4 (refresh cycles free) | FAIL (not whole after 4 frames) | PASS (580a39b) | |
| anticads=180 noref (nothing late: the count) | 303,149 bytes from flash | 10,347 | 10,347 |
| BIGVBI63 (--vbi 8), anticads=220 / 260 | PASS 235 / 188 ns, 0 from flash | PASS 230 / 188 ns, 0 from flash | the same |
| BIGOFF63, 1 pass, with ANTIC | FAIL by 7 ANTIC reads after an "on" write, 42 ns; RD4/RD5 192-260 ns after the fall | the same 7 (43 ns; 192-270 ns) | PASS, 115 ns; RD4/RD5 112-192 ns |
| BIGOFF63, nodma | PASS | PASS | PASS |
| --vbi 8:ff, 12:0:1, 12:0:ff at 220; 40 at 180 (and 40 at 220: FAIL as predicted) | as recorded above | the same (580a39b) | the same (0c24f09, B before A's fix) |
| the bench's simulation suite, 445 runs | | 2 unexpected: the stale tapetest runs | the same 2 |

BIGRAND 42, 30, 33 and 63, one pass each (13.1 million bus cycles): counts 0, no read wrong, on the XL bus for A
and A + B and on the 400/800 bus (td=148 delay=53 xip=7 tads=180) for A + B. run_tests, ram_only (one store more
in its list, for B), stack_room, check_private.

What the simulation can't say: when ANTIC's address is on the 800XL's bus, whether its refresh cycles are free
cycles there, how many free cycles sf2 really leaves (the estimate is from its code). The 800XL decides: A alone
first (the text screens), then B (the game's off/on interrupt code).

## 2026-12-12, later: v0.2.27 (A) on the 800XL, and candidates C and E

**The user, v0.2.27 on the 800XL:** sf2 "better on static text almost everywhere"; text that changes fast
scrambles (the menu is right with slow clicks, two fast clicks scramble it, a slow one restores it); the roster
screen doesn't render; Blanka is scrambled running across the match-up screen and when the jet flies. So: a bank
that stays gets the buffer and is right; one that changes faster than the stay and the fill is read from flash.

### C, `b600161` (XL/XE bank side): the fill in the cart's own cycles
In a cycle that is the cart's core 1 reads the buffer's next four bytes from flash late in the cycle: 31-40 cycles
after its sample (103-117 after PHI2's fall), behind core 0's load for that cycle (begun 65 after the fall at the
latest for the 6502's address, 95 for an address at 260 ns). It ends 152-168 after the fall; the next cycle's first
load can't begin before 183. D0-D7 are inputs right after the read: 52-116 ns after the fall, and up to about
190 ns at a piece's end (once in 512 bytes of a fill) or behind a late flash load of core 0's (224 ns). Core 1's
time is set from the read's end; the next cycle gets its sample and D0-D7 and no step, and the polls take its
fall: a read every second cycle, 16K in some 8,300 bus cycles (4.6 ms) after the stay's 2,048 (1.1 ms), whatever
the 6502 does. BC8_STAY stays 2,048 (sf2's music excursion is 492-787 bus cycles). D (the read loop's sampling
made lighter for the XL/XE) was worked out and not built: 4 ns (8K) or 8 ns (16K) after a read, nothing on a
first read, for a second assembly of both read loops.

### E, `7f24de0` + `7bc74b8` (an XL/XE only): the read loop's flash bytes through the XIP cache
The user's board, USB T: a byte the cache has: 2 cycles; one it hasn't: 56-57 (the uncached window: 52-55). The
views' words name the cached window; the preflight and core 1's reads for the buffer go around the cache. What
ANTIC and the 6502 read again and again comes at RAM's speed from any bank. `7f24de0` did it for both machines,
and BIGRAND30, 33 and 63 failed on the 400/800 bus at the user's 800's timing (a read after a read from flash
has its byte 75 ns before the cycle's end there, the mark is 70, and a byte the cache hasn't comes 12 ns later:
a wrong opcode). `7bc74b8`: the cached window on an XL/XE only; bc8_bank and both read loops are
instruction-identical to v0.2.26, bc8_bankx is `7f24de0`'s. The bench did not see it (its 400/800 engine runs are
short scripts): BIGRAND on both buses belongs to every candidate's checks.

### The bus simulation (XL bus; `anticcart settle=20 s5clean xip=7`; logic and cycle counts, not the 800XL)

| the run | A (2c65485) | A + C (b600161) | A + C + B (26e1f92) | A + C + B + E (7f24de0; the same XL/XE code in 7bc74b8) |
|---|---|---|---|---|
| sf2's pattern (`--vbi 8:e7::e0:2`), anticads=180 noref: bytes from flash in 12 frames | 10,347 | 2,184 | 2,184 | 2 (2,182 from the cache) |
| the same, anticads=220 / 260, the screen from frame 1 | | PASS 235 / 199 ns | PASS 235 ns | PASS 235 ns (every read a miss: PASS, the 6502's bytes 123 ns) |
| the screen bank changed every frame (`...:e1:1`), anticads=220 noref | FAIL, 51 ns | PASS 230 ns (260: 188 ns) | PASS 230 ns | PASS 235 ns (260: 191 ns) |
| ... every 2 frames (`...:e1:2`) | FAIL, 52 ns | PASS 229 ns | | |
| the bank away 4,000 cycles twice a frame (`--vbi 40`), anticads=220, warm=3 | | | FAIL: 4,307 from flash, 51 ns | PASS: 81 from flash in the first frames, 27,039 from the cache (260: PASS) |
| BIGVBI63 (`--vbi 8`) 220 / 260 | PASS | PASS 230 / 188 ns | PASS | PASS |
| BIGOFF63 with ANTIC | the known 7 reads | the known 7 reads | PASS, 120 ns; RD4/RD5 112-184 ns | PASS, 105 ns |
| core 0 waited for a read of core 1's | never | never | never | never |
| the bench's simulation suite, 445 runs | 2 (tapetest) | 2 (tapetest) | 2 (tapetest) | 2 (tapetest) |

BIGRAND 42, 30, 33 and 63, one pass each, counts 0: the XL bus on A + C (b600161) and on E (7f24de0: the XL/XE
code of 7bc74b8), 63 there with every cached read a miss too; the 400/800 bus (td=148 delay=53 xip=7 tads=180)
on 7bc74b8. The bench on 7bc74b8: 445 runs, the 2 tapetest runs. `--vbi 40` warm=3 and the screen bank changed
every frame, anticads=220: PASS on 7bc74b8.

Not in the simulation: whether a byte the cache has is served while core 1's own read holds the XIP port (the
model serves it at once; by C's cycle counts the two don't meet); which way of a set the cache replaces; the
800XL's analog timing. The simulation's "fall taken" figure counts C's own SysTick stores after a read: 37-50
cycles in these runs (its limit of 40 is for a fall the polls take late).

## 2026-12-12, the speed fixes on the 400/800 (branch `cycles800`, from release-rc `5b4cae6` = v0.2.30)

The user: "bring the speed fixes to the 800 first". One commit a candidate; in each `bc_read8`, `bc_read16` and
`bc8_bankx` are instruction-identical to v0.2.30 (objdump): only `bc8_bank`, the 400/800's bank side, changes. The
bus simulation at the user's 800's timing (`ras td=148 delay=53 settle=20 s5clean reset=por xip=7 tads=180`),
BIGRAND one pass each (13.1-13.2 million bus cycles); the bench's 445 runs on each (the 2 stale `tapetest`
unexpected, as ever).

### A, `e976ae0` (v0.2.31 on the cart: the 800's tests good, sf2 perfect on the 800XL)
The stay's count and the buffer's stores in the cart's own cycles, as the XL/XE's A. One difference the 800
needed: the XL's way in (CCTL tested first in `.L_sel`) costs Bounty Bob's copy 3 cycles, and its copy is the
800's tightest path (72 cycles from the sample): the type 18 run then had core 1 take the fall up to 35 cycles
late (8 times over 26; v0.2.30: 15). A 400/800 leaves CCTL out of the sample's first test instead (`0x1a`): a
$D5xx access goes the free cycles' way, whose $x5xx test sends it to the polls 13 cycles after the sample (14
before), `.L_sel` sees a select only, and Bounty Bob's way through it is v0.2.30's instructions.

### C, `9806e92`: the fill's flash read in the cart's own cycles too
As the XL/XE's C, on A: four bytes every two bus cycles, a bank whole some 8300 cycles (4.6 ms) after its stay. A
piece's end, the 8K's last 16 bytes and the view's copy still wait for a free cycle (the 800's cycle has no room
for them). The 800's window, from the cycle counts and the simulation:
- **the read** starts 45 cycles before the cycle's end on core 1's clock, or when the way there gets there (37
  cycles from the sample, 44 with four bytes waiting): 101-128 cycles after pin S's fall (the simulation: up to
  511 ns after PHI2's fall). Core 0's flash loads start up to 284 ns after the fall (71 cycles); a load started
  88 cycles after it or later has its byte on the bus after the fall whatever core 1 does, so the read never
  costs a byte that could have been in time: in the simulation core 0 never waited for it. Anchored to the
  cycle's end, not to the sample point: with an earlier scan point it could end before the fall otherwise;
- **D0-D7 are held into the next cycle**: core 1 is stalled behind core 0's load and lets them go 3 cycles after
  its read, 55-171 ns after PHI2's fall by the cycle counts; the simulation: 153 ns at the latest, 23-30 % of the
  releases in BIGRAND later than 100 ns, 0.1 % later than 150 (v0.2.30 and A: 62 ns at the latest; the XL/XE's C on
  v0.2.30, working on the 800XL: 178). On a 400/800 the next cycle's address comes 140-180 ns after the fall, the
  RAM cards' cycles are kept off the cartridge's side by the 74LS243s (finding 18), and the 6502 drives a write's
  data from PHI2's rise, 279 ns: the hold ends 125 ns before that. A real EPROM cartridge holds the bus until its
  select is gone and its tDF, some 100 ns. The build that drove D0-D7 into PHI2's high half of the next cycle
  (`e728656b`, 2026-12-02: up to 330 ns) crashed BIGRAND on the 800, maybe for that (not proven); this is the
  800's one new exposure: BIGRAND (K off and on) on the 800 decides;
- the read ends by 699 ns, 140 ns into the next cycle, whose first load starts some 18 cycles after its address,
  past 200 ns: it finds the SSI free;
- the fall isn't seen: core 1's time is set from the cycle's length (`.L_late3`), the next cycle gets its sample
  and D0-D7 and no step. A $D5xx access in it counts from its sample point as ever, up to 40 cycles later.

| the 800 bus | v0.2.30 | A | C |
|---|---|---|---|
| BIGRAND42, bytes from the buffer | 195,432 | 232,444 | 316,207 |
| BIGRAND30 | 251,039 | 287,589 | 366,475 |
| BIGRAND33 | 477,754 | 486,775 | 493,243 |
| BIGRAND63 | 183,939 | 220,194 | 303,804 |
| BIGRAND, the tightest lead (read after read, 16K) | 75 ns | 75 ns | 75 ns |
| BIGVBI63 sf2's pattern (`--vbi 8:e7::e0:2`, anticcart, 12 frames): from flash, ANTIC's least lead | | 6,405, 91 ns | 2,100, 225 ns |
| the same without refresh cycles (`noref`) | | 10,347, 91 ns | 2,428, 225 ns |
| the screen's bank changed every frame (`:e1:1`) | | 62,603, 84 ns | 22,786, 225 ns |
| D0-D7 let go after PHI2's fall, at the latest | 62 ns | 62 ns | 153 ns |
| core 1's time set without the fall, at the latest | | | 40 cycles after it |

All counts 0, no read wrong, core 0 never waited for core 1. BIGOFF63 (sf2's off/on per byte) PASS on each.
BIGRAND42 with bank 3 (K on: the two-row loop, 75 ns its tightest lead) one pass: A 231,534 bytes from the buffer,
C 313,349, D0-D7 62 and 153 ns. C at other timings (BIGRAND30, 800,000 cycles): PAL 142 ns; the scan's point 45
with the address at 140 ns 91 ns; the point 61 168 ns (a later sample point moves the read and the hold later);
RASTIME low 100 ns 153 ns: all PASS. The XL bus: BIGRAND 42/30/33/63 the same to the byte as v0.2.30 on A and C
(their XL code is v0.2.30's).

### B: not ported
On the 800 B would move RD4/RD5 after a switch by data 80 ns earlier: BIGOFF63's 49,218 changes come 198-274 ns
after PHI2's fall on v0.2.30, A and C, 118-178 with B (a test build, not kept). What B mended on the XL/XE was its
MMU: S4/S5 come only with RD, so a late RD5 made a late select and a late flash load. A 400/800's S4/S5 come from
the address alone (finding 2): the cart sees its select on time and serves the read whatever RD does (BIGOFF63's
ANTIC reads in the cycle right after an "on" write: right, with and without B). RD there switches a 48K machine's
third RAM card (finding 20) and the 74LS243s' side (finding 18); whether a card selected 200-270 ns into a cycle
still answers it is the machine's to show, and B would move that, not remove it. The test that would:
`mkbigtest.py --off` for a 400/800 type (BIGOFF30, BIGOFF64) on the user's 48K 800, whose third card is the RAM
under the cart: RAM BAD and CART BAD must stay 0000.

### E: not on the 800
A byte the XIP cache hasn't comes 3 cycles (12 ns) later through the cached window; the 800 bus's tightest lead is
75 ns (a read after a read in the two-row loop: the 16K types, and every 8K type with bank 3 on), 63 with E, under
the 70 the simulation asks (7f24de0 failed BIGRAND30 there). `bc_read16`'s read after a read, from the poll that
sees the address move: 7 cycles to sample 1 and 10 to sample 2 (the 800's lines don't cross together: that is
its safety), 6 of tests, the load, 3 to the pins. A test of "the same address and S5" in one instruction, as the
one-row loop has, would save 2 of the 6, but its mask needs a low register and all eight are in use: not the 3
cycles without changing the sampling. The one-row loop (an 8K type without bank 3) has 95 ns, 83 with E: the cached
window for those alone would be a second window choice on the 800, for images that run the two-row loop at 75 ns
as soon as K is on. E stays an XL/XE's.

### What the simulation can't tell
The 800's analog side: whether D0-D7 held to 150 ns into a cycle that isn't the cart's disturb anything on its
bus (the simulation checks that no other cycle's byte is driven 40 ns after PHI2's rise and later); the real
addresses' and RAS's time (the simulation's 180 ns and 148 ns are the user's 800's measured window, not a
worst case); RD4/RD5 against a 48K machine's third card. BIGRAND on the 800, K off and K on, is the test for C.
