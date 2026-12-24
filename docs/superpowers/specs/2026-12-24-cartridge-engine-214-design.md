# The 400/800's own cartridge engine at 214.3 MHz

Branch `cartclock` (from `fu9000`). The user, 2026-12-24: "optimize code cycles rather than overclock"; "the Atari cart engine may
need to be all its own optimized version with no shared code"; "redo all the timings if it means we get stability".

**Why.** BIGRAND108 on the 800 has rare bad sums and then a crash, on the released v0.3 too. Measured on two carts
([margin](../../measurements/2026-12-24-margin.txt)): the flash at 125 MHz loses reads under a hard load, at 115 and below none; the
test program itself hung twice at a core clock of 240-250 MHz. The flash is rated for 108 MHz, the RP2040 for 200 MHz at 1.15 V.

**The clock.** 1500 MHz / 7 = 214.3 MHz while a cartridge runs, the flash at 107.1 (`bc_clk`): the PLL stays locked. The menu, disks,
the XEX feed and the consoles stay at 250.

**The budget** (cycles of 4.667 ns; a bus cycle 119.7). A flash byte takes 50-52 (measured). The byte is due 70 ns before PHI2's fall, the
address is there 180 ns after the fall before it: 308 ns, 66 cycles. The loop that polls for a moved address and samples it twice
(`bc_read8`/`16`) needs 76-82: the simulation fails with the address at 180 ns, passes at 100.

**The read loop, timed** (core 0, `bc_ras8`, `bc_ras16`; a 400/800 only; the XL/XE keeps its loops):
1. Polls pin S 3 cycles apart; at its fall D0-D7 are inputs at once (core 0 always sees the fall; core 1 may be in a flash read).
2. In the wait: the shared pointer is loaded (core 1 has stored a switch by then).
3. One sample of the address at a fixed time after the fall, where the menu's scan has shown it settled. No second sample, no select
   test before the load: a load in a cycle that isn't the cart's is wasted, no more; core 1 alone drives D0-D7's direction.
4. The lookup, the load, the byte to GPIO_OUT: 61 cycles from the sample (16K banks: 64).
5. Then what nothing waits for: R/W (a write to RAM in the view), an address that came late (a byte from RAM only).

The input synchronizers stay (the datasheet's advice): 2 cycles that the simulation doesn't count.

**Core 1** (`bc8_bank`) stays, its times in cycles of the new clock. Its flash read comes behind core 0's load in every cycle.

**Order:** the loop, the simulation at 100, 140 and 180 ns, the whole bench; the second cart (flash, clock, a long run of the engine's
reads); then the user's 800, on their word. After that the XL/XE and the feed.
