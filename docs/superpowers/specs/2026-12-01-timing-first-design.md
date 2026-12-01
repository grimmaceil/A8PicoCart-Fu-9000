# Timing first: the final design (2026-12-01)

The direction the user set on 2026-12-01, and the order of the work. The
project record is [../../400-800-PORT.md](../../400-800-PORT.md); this file
is the target it is heading for.

## Intent

The user's words: timing is the most important and the hardest part,
"that's why I'm so focused on ram and rom emulation". If the bus timing is
nailed down and measured, the rest of the development becomes easier and
measurable, and the cart can be more aggressive with the cycles (at the
risk of stepping back, which a measurement shows before the user does).
The project has grown; this file pins down where it is going.

## Goals

1. **A self-running timing test on the real machines** (the user's choice,
   "option A"): started from the menu with no other Atari program; status
   and instructions on the Atari's screen; results logged to a file on the
   cart's drive; Remember restarts it after each power cycle; run on the
   800, then the 800XL, until it says it is done. It measures what the
   cart's timing decisions rest on (below).
2. **No 128K cart buffer.** Cartridges served from the Pico's flash; bank 3
   RAM from the Pico's RAM. Best: both at once. If the 800's timing can't
   carry both, one or the other per launch ("most carts don't depend on as
   much ram"). Fallback for a bank-switched cart: a 16K bank window in RAM
   that core 0 refills on a bank switch.
3. **The two cores split by job:** core 1 serves the bus (ROM, RAM, the
   trap's window) and nothing else; core 0 does bank loads, SIO and disk
   files, USB, the menu's commands.
4. **No Pico-side buffers for slow devices.** Disks, the printer and tapes
   are read and written straight from flash through one shared 512-byte
   file system window; the disk trap already holds the 6502 in its wait
   loop until core 0 has a sector. The disk handling keeps everything it
   does; only its RAM goes. (Started in `merge-all`: FF_FS_TINY 1.)
5. **Tapes like a disk format.** A boot tape is a boot file in 128-byte
   records: the cart loads it the way it loads an XEX, with no OS cassette
   code, no beep, no key, no leader wait. Nothing is set up that needn't
   be ("eliminating any setup saves time").
6. **Lean RAM, shared code.** RAM code only where timing needs it;
   diagnostics compiled out of the normal build but kept (a diagnostic
   build) for the timing work; code reused rather than copied per feature;
   the smallest object necessary (the user): the smallest types that hold
   the range, flags as bits, structs without padding, constants in flash,
   no second copy of a buffer or table.
7. **Every cart the same** (the user, 2026-12-01: "all carts should be
   basically treated the same with a small abstraction for the file
   differences"): one engine over a page map instead of a loop per type
   (below).

## One engine: the page map

The Atari sees at most 16K of cartridge space at a time ($8000-$BFFF),
plus the $D5xx page. The engine splits it into small pages, each a pointer
to where its bytes are: flash (raw addresses, found once at launch, so the
bus path never goes through the file system: with an image in one piece
of flash only its first address is needed), RAM, or bank 3's writable RAM.
A cart type is a small description: bank size, which pages switch, how a
$D5xx read or write picks a bank, RD4/RD5. A bank switch rewrites a few
pointers, at once, so fast switching costs nothing. Where the timing test
says flash is too slow on a machine, those pages point into RAM.

- **16K of RAM covers every case.** Bank 3 needs real RAM (the Atari
  writes it); cart ROM needs none if flash is fast enough. Both share the
  same 16K of address space: an 8K cart at $A000 with 8K of bank 3 RAM at
  $8000, or a 16K cart and no bank 3.
- **A ROM copy buys nothing for a cart that switches banks fast:** a bank
  copy takes hundreds of µs, the 6502 can read the new bank within µs. A
  copy only buys timing for bytes that stay put, where flash is too slow.
- **The cost:** a page lookup is 2-4 core cycles (8-16 ns) more per read,
  and the engine replaces upstream's XL/XE loops, which have been the
  safety net (`xl_identity`). So it is proven on hardware type by type, as
  the big carts were, with today's loops kept in the build as the fallback
  until each type has passed the user's test.

## Non-goals and anti-goals

- Not a soft OS on the 400/800 (impossible: finding 9 and "Considered and
  not planned").
- Not a new flash file system now: the drive's wear-levelling layer (its
  60K sector map) keeps the user's files safe and stays until the cart
  buffer is gone; then RAM is no longer short.
- **Anti-goals:** the 800's start or RESET less reliable than today; a cart,
  disk or feature that works today breaking without the user choosing it;
  a timing change that only an emulator has seen going out as "done";
  the user's files lost or corrupted.

## Constraints (measured, not assumed)

- **The user's 800** (findings 8, 10): the Pico at 250 MHz, 4 ns a core
  cycle; pin S (RASTIME) falls with PHI2, low ~148 ns (37 cycles; 32-43
  with the 6502 running), period 139 cycles (~556 ns). The scan's sample
  point: 53 cycles, 212 ns after the fall. The 74LS243 buffers add ~20 ns
  to the cart's data path (finding 5). Data must be on the bus well before
  PHI2 falls (~70 ns set-up in the bus simulation). Bank 3's ATR loop has
  85 ns of that margin at a sample point of 57 and fails at 61 (finding 23).
- **Flash:** a byte by direct SSI costs ~250 ns at a 125 MHz flash clock
  (above the chip's rating; the user accepts it only while needed), ~365 ns
  at 62.5 MHz. The XIP cache is 16 kB, two-way, 8-byte lines: a hit is
  close to RAM speed. On the 800XL big carts run from flash with reads
  started on S5 low; most code reads there are retried and still in time
  (findings 16, 17).
- **What the 800 hasn't told us:** when S4/S5 and the address lines are
  settled after the pin S fall (finding 10: corrupted reads at 180 ns, good
  at 212; which signal was late isn't known), and how late a byte can be
  driven and still be read right. These two numbers decide goal 2 on the
  800. The test of goal 1 measures them.
- **The user's rules:** one change at a time on the reset path and the bus
  loops; emulators aren't proof; the right slot stays empty; no personal
  paths in the repo; the user does the final test of every build.
- **The Pico's RAM** (264K; `merge-bank3-bigcart`, 1.9K free): the cart
  buffer 128K; the drive's sector map 64K (60K map + 3.75K slot table);
  code in RAM 31K (the command loop `atari_cart_main` 6.3K of it, most of
  which needn't be); the menu ROM's copy 8K; buffers ~20K (printer 4.6K,
  drives 3.3K, Remember 2.8K, ...); stacks and heap 8K.

## Keeping in step with the Atari's clock

The user asked (2026-12-01) whether the Pico's clock could be an exact
ratio of the Atari's, or re-synchronised to it periodically.

- **An exact ratio isn't possible, and wouldn't hold.** The Pico's clock
  comes from the board's own 12 MHz crystal through the chip's PLL; the
  800's from its 3.579545 MHz crystal (a cycle of 315/176 MHz, ~558.7 ns).
  No PLL setting makes one an exact multiple of the other (the factor 11),
  the PLL can't take the Atari's clock as its reference, and two crystals
  differ by tens of ppm, so even a perfect ratio would slip a whole Atari
  cycle every few milliseconds.
- **The cart already re-synchronises every cycle:** every bus loop waits
  for the Atari's own edge (pin S falling on the 800, PHI2 on the XL/XE)
  and times its sample from it, so nothing builds up between cycles. The
  power-on measurement and the menu's scan set where in the cycle.
- **What is left is noticing the edge:** a polling loop sees it 1-3 core
  cycles late, and not the same each time. A PIO state machine can wait
  on the pin and act exactly N cycles after it, identically every cycle.
  If phase 1 shows the noticing jitter matters, the bus core's sampling
  moves to PIO timing (its own step, tried by the user).

## The RAM it should free (estimates, 2026-12-01)

| Pico RAM (264K) | `merge-bank3-bigcart` (measured) | The plan done, flash fast enough on both machines | The plan done, flash too slow on the 800 |
|---|---|---|---|
| Cart buffer | 128K | 16K (bank 3, and any cart page flash can't serve) | 128K (bigger carts must stay in RAM for the 800; up to 16K in the XIP cache's memory) |
| The drive's sector map | 64K | 64K | 64K |
| Code in RAM | 31K | ~15K (one engine for the ~38 per-type loops; the command loop to flash) | ~15K |
| The menu ROM's copy | 8K | 0-8K (it could sit in the XIP cache's memory while the menu runs) | 8K |
| Buffers and state | ~20K | ~10K (one file window, buffers at their natural size, the smallest objects) | ~10K |
| Stacks and heap | 8K | 8K | 8K |
| **Free** | **1.9K** | **~130-150K** | **~30K** |

Freed RAM can go back into timing: more hot banks for big carts, or a
400/800 big cart engine without a bigger board.

## Approaches for carts without the buffer

| | How | Trade-off |
|---|---|---|
| A. Straight from flash, every read (the big-cart engines) | Sample the address early, start the read, check the selects at the usual point, retry on a change | No RAM. Works on the 800XL; on the 800 the address may settle too late for a ~250 ns read |
| **B. Through the XIP cache** (recommended first) | A cart up to 16K is read once at launch; after that every read is a cache hit, near RAM speed, while core 0 keeps off the flash | No RAM, no retries for the common 8K/16K carts; core 0 must not run or read from flash while the cart runs (it has nothing to do then); a miss falls back to A's path |
| C. A 16K bank window in RAM, refilled on a bank switch | Core 0 copies the new bank from flash | A copy takes a few hundred µs, but a cart's next read of the new bank can come within µs: only safe with A's path as the fallback for bytes not yet copied (which is the big carts' "hot sectors") |
| **D. The XIP cache's 16K as plain RAM** | With the cache switched off, the RP2040's 16K of cache memory is ordinary RAM (`XIP_SRAM_BASE`, 0x15000000). A cart up to 16K is copied there at launch and served as today's RAM loops serve it | No flash write, no misses, today's timing if its reads are as fast as main RAM (phase 4 measures it). While the cart runs every flash read is uncached, so core 0 runs slowly from flash; it has nothing to do then. 16K at most |

| E. Read-ahead into a small RAM ring | Once a flash read is open the chip streams a byte every 16 ns (2 clocks at 125 MHz), ~35 times what the 6502 can take (one per ~560 ns); core 0 keeps the next bytes of the current bank in a small ring ahead of the 6502 | Sequential code becomes RAM hits; a jump pays the cold read (~112 ns of flash clocks plus the Pico's own work, ~250 ns all in), so it still needs A's path to be fast enough, or a jump's first byte from RAM (the hot sectors) |

**The board:** the purple Pico clone the project is built for (USB-C, 16
MB flash, more usable GPIO than the official Pico, which can't be used);
its chip reports itself as an RP2040 ("Model: Raspberry Pi RP2"). The
user's flash chip is a Boya (JEDEC `684018`); these clones also come with
Winbond or slower Z-bit flash (upstream's README), so a flash timing is
this chip's, measured on this cart, never a datasheet's.

**Clocks** (checked 2026-12-01): clk_sys is 250 MHz (`set_sys_clock_khz`
in `atari_cart.c`), confirmed by the 800 itself: its cycle counts 139
core cycles, 556 ns, the NTSC 558.7 ns. The flash clock is clk_sys over an
even divider, 2 at least on the RP2040 (1 only on the RP2350): 62.5 MHz
normally, 125 MHz while a big cart runs.

**B needs the image in one piece of flash.** On the drive a file is
512-byte pieces wherever they were written. The cache maps addresses 8K
apart onto the same set, so a 16K image fits its two ways only if its
pieces cover every set exactly twice; scattered pieces collide and miss
over and over. B therefore needs a launch slot: a reserved stretch of
flash outside the drive, where the launcher copies the image when it
differs from the one already there (one flash write per new cart, ~0.1 s
for 16K; none when the same cart starts again). A contiguous image also
makes A's per-piece pointer table unnecessary.

**Recommended:** D for carts up to 16K on both machines if phase 4 shows
its reads as fast as main RAM; otherwise B with the launch slot. A with
hot banks (C's idea) for bank-switched carts, per machine only where the
timing test's numbers leave a margin. Today's RAM loops stay as the
fallback until the user has run each step. The menu ROM's 8K copy and ATR
mode's BASIC image can move the same way. Bank 3 stays in main RAM: it is
RAM, and it must work while core 0 serves disks from flash at full speed.

**Misses on the 800.** Under B a cache miss takes A's path, which may be
too slow there: a wrong byte. So on a machine where A alone doesn't meet
the deadline, B must have zero misses by placement (nothing else reads
flash while the cart runs: core 1, its vectors and core 0's idle loop in
RAM), checked by the XIP cache's hit and access counters in phase 5.

What then still needs the cart buffer: bank 3's 16K, the trap's window, and
the XEX loader, which can stream from flash through core 0 (the 6502 waits
in the loader anyway). Goal: `cart_ram` from 128K to bank 3's 16K plus
small windows.

## The timing test (goal 1): the next build after `merge-all`

**Shape.** A menu entry (a key or a menu item: the builder's call; check the
free keys). It runs in the menu's own RAM loop the way the bus timing scan
does today: the 6502 runs from Atari RAM and only reads and writes the
cart's addresses as data, so a misread is counted, never executed. The
Pico changes one thing per pass; the 6502 counts mismatches and reports
through $D5xx; core 0 logs.

**Phases** (each a few seconds to a minute):
1. **Passive:** core 1 samples the GPIOs at 4 ns steps and records, from
   the pin S fall, when S4, S5 and CCTL go low and when the address lines
   last change (min, typical, max over many cycles). On the XL/XE, the
   same from the PHI2 rise. **Edge jitter:** the same edges timed twice,
   by the CPU's polling (as the bus loops see them) and by a PIO state
   machine (which reacts in the same core cycle, every time). The
   difference is how late and how unevenly the loops notice the Atari's
   clock; the 800's banner shows pin S low 32-43 cycles with the 6502
   running, and this says how much of that spread is the noticing.
2. **Read deadline:** the cart drives the expected byte N cycles after the
   fall, N swept from early to too late, at $A000 (S5), $8000 (S4, RD4 high
   only where bank 3 may be used) and $D5xx (CCTL). Result: the latest N
   with no error, per select; also the earliest the cart must let go.
3. **Write window:** the 6502 writes patterns to $D5xx (and to $8000/$A000
   where bank 3 may be used); the cart latches at several points; result:
   where write data is valid.
4. **Flash:** the Pico times its own reads under the same conditions: main
   RAM, the XIP cache's memory used as RAM (approach D), XIP cache hit, XIP
   miss, direct SSI byte at 62.5 and 125 MHz, a burst (sequential bytes
   once a read is open: approach E); worst cases. Verdict per
   machine and approach: address-valid time (1) + read (4) against the
   deadline (2): **yes** with a margin of 40 ns or more, **tight** from 0 to
   40, **no** below (the user wants to be aggressive; bank 3's loop runs
   at 85 ns on the 800; every step still goes to the user's test).
5. **Soak (optional):** a 16K test image served through approach D, then B,
   for a few minutes with checked reads (as BIGRAND does), the XIP
   counters showing the misses.

**Times** are given from PHI2's fall, the start of a cycle (on the 800
pin S falls with it; on the XL/XE pin S is PHI2), and deadlines as ns
before the next fall, so the two machines' numbers compare directly.

**Setup.** The 800 runs it as for bank 3: third RAM card out, right slot
empty; the screen says so first. The test checks the RAM probe's verdict:
not "free", it skips the $8000 parts and says why. The 800XL as it is.
"Done" means every phase ran once on each machine; each phase repeats its
passes internally.

**RAM and logging.** The menu leaves `cart_ram` idle, so the test keeps
its results there and writes them to the drive between phases (a flash
write stalls the flash, which phases 4 and 5 use); a power cut loses only
the phase that was running. The diagnostic build is the full firmware
with a compile-time switch, nothing removed.

**Safety.** The cart drives the data bus only while its own select is low
(never in a RAM cycle); bank 3 addresses only on a machine whose verdict is
"free"; no phase changes the reset path; the sweep never runs at power-on
without the user starting it.

**The user's side.** Choose the test, read the screen: "phase 2 of 5",
then "done on the 800: power off, put the cart in the 800XL" (the test
keeps its progress through Remember; the cart's button cancels it), then
"all done". Results in `/TIMING/` on the cart's drive, one text file per
machine and run; Claude reads them over USB.

## Order of the work

1. **`merge-all`** (running 2026-12-01): the file buffers cut (goal 4),
   then `menu-disks`, `printer-reader`, `video-tools`, `formats` merged on
   top of `merge-bank3-bigcart` (Build 1 good on the user's hardware, Build
   2 bank 3 on by itself), every local suite, intermediate UF2s to bisect
   with. The user's final test; then into `main`, and a release to
   `firmware/` with new usage notes.
2. **The timing test** (goal 1), in a diagnostic build, built on
   `merge-all`'s final head (its menu, Remember and RAM layout). The user
   runs it on both machines.
3. **Carts without the buffer** (goal 2), by the numbers: approach D (or
   B) on the 800XL first (its timing is known good), then the 800 if the
   deadline allows; then the page-map engine (goal 7), one cart type at a
   time with today's loop as the fallback, bank-switched carts from flash
   with it; then the menu ROM, BASIC and the XEX loader; `cart_ram`
   shrinks last, to bank 3's 16K and small windows. One change at a time,
   each tried by the user.
4. **Tapes like an XEX** (goal 5): boot tapes first; CLOAD tapes after
   (BASIC's `C:` needs a separate answer).
5. **RAM and code clean-up** (goal 6): the command loop's non-timing parts
   to flash, the diagnostic build flag, shared code (one table of where a
   file's 512-byte pieces are, for big carts, flash carts and disks).
6. **`xl-robot`**: Summer Games (needs the user's A/B on `main`'s
   `d679ba4e`).

## Left to the builder

The test's key or menu item, its log format, the exact sweep ranges and
pass lengths, how the test's progress is kept in Remember, and the
diagnostic build's switch. Anything that would change what the user sees
or does comes back to the user first.
