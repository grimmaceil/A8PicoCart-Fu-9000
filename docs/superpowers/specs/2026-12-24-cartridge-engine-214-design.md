# The cartridge engine at 214.3 MHz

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

**The read loop, timed** (core 0, `bc_read`; one loop for both machines and every type):
1. Polls pin S 3 cycles apart; at its fall D0-D7 are inputs at once (core 0 always sees the fall; core 1 may be in a flash read).
2. In the wait: the shared pointer is loaded (core 1 has stored a switch by then).
3. One sample of the address, `at` cycles after the fall: 37 on a 400/800 (173 ns), 32 on an XL/XE (149 ns). No second sample, no select
   test before the load: a load in a cycle that isn't the cart's is wasted, no more; core 1 alone drives D0-D7's direction.
4. INTERP0 makes the table word's address of the sample, S5 with it; the load, the byte to GPIO_OUT: 8 cycles and the flash's 50-52
   from the sample, for 8K and 16K banks alike (the polled loops: 19-28 and the flash's).
5. Then what nothing waits for: R/W (a write to RAM in the view).

**The table:** a view is 40 words for every type: flags, the two 8Ks' RAM, their rows' words in turn (`bigcart.h`). Every switch, Bounty
Bob's too, is one store of the shared pointer.

The input synchronizers stay (the datasheet's advice): 2 cycles that the simulation doesn't count.

**Core 1** (`bc8_bank`, an XL/XE's `bc8_bankx`) samples the cycle 2 cycles later than `at` on its own clock (`BC_AT1`), not at the
scan's point: its steps must end inside 120 cycles, where they had 140. A step that ended past the fall made the next one late too, and
writes to $D5xx in cycles on end were lost (the simulation). Its flash read comes behind core 0's load in every cycle.

**`at` from a measurement** (to do): the menu samples the bus at each delay and again where it has surely settled, drives nothing, and
logs the differences; `at` is the settled point and a margin. It needs the user's machines.

**Order:** the loop, the simulation at 100, 140 and 180 ns, the whole bench; the second cart (flash, clock, a long run of the engine's
reads); then the user's 800 and 800XL, on their word. After that the feed.
