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
