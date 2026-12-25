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
2. **Carts: one path** (the user: "Do it one way. It works or doesn't.
   ... all carts read from flash in a tight loop ... One path. Simple.").
   Every cart, every read, straight from flash in one tight loop (assembly
   if needed). No 128K cart buffer, no second path: the flash is fast
   enough or it isn't. **Bank 3 RAM is served by the same loop** (the
   user: "the two share address space and delicate timing"), from the
   Pico's RAM.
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

## Carts: one path

- **At launch** the cart finds where each 512-byte piece of the file is in
  flash, once. After that the bus path never touches the file system.
- **One tight loop** serves every read of every cart from flash: the
  address picks the piece, the piece gives the byte. A cart type is only a
  small description of how a $D5xx access picks a bank; a bank switch
  changes which pieces the loop reads, at once.
- **Worst case:** every read must be in time when it is a cold read at any
  address right after a bank switch.
- **Bank 3 in the same loop.** Cart ROM and bank 3 RAM share $8000-$BFFF
  and one timing budget, so one loop serves both, and **both are kept at
  all times** (the user: "RAM in RAM, ROM from flash"): bank 3's 16K
  always lives in the Pico's RAM and keeps its contents while a cart's ROM
  is switched in over it; the cart's ROM is always read from flash. Each
  access goes by the current map: ROM where the cart is switched in, RAM
  where it isn't. A cart's $D5xx bank register changes the map at run
  time (a cart that switches itself out leaves the RAM under it visible,
  as on a 48K machine); a write where ROM is mapped goes nowhere. This is
  how the 800 itself works (findings 2, 18, 20, 21): each 8K half is RAM
  (RD4/RD5 low: the RAM card answers reads and writes, the 74LS243s cut
  the cartridge off) or cartridge (RD high: the RAM card is off for reads
  and writes, both go to the cartridge, a ROM ignores the write, the RAM
  keeps its contents), never ROM for reads and RAM for writes. With no
  cart (disks, XEX, X=Boot) all 16K is RAM. The same loop answers $D5xx
  (a cart's bank register, the disk trap's window). Today's separate loops for bank 3
  (`emulate_bank3`, `emulate_atr400_b3`) and for each cart type fold into
  it. Bank 3's 16K is the Pico RAM the bus side still needs.
- **It works or it doesn't:** the timing test runs this loop (flash reads,
  RAM reads and writes, $D5xx) on both
  machines. If flash is too slow on one, the work stops there and the
  numbers decide what next; no second path is built in advance. The way
  back meanwhile is the previous release in `firmware/`.

## Our 6502 code lives in the cart's space (the user, 2026-12-02)

"Loaders should be in ROM space. The majority of our program should be
until a turn over to cart emulation." The 6502 side of the cart (the
loaders, the disk trap, the CAS loader, the menu) runs from the cart's own
addresses, the $D5xx window and the menu ROM, until the hand-over to the
program or the cartridge image. Atari RAM only where it can't be avoided,
and never the stack page. The cassette buffer is no free spot for CAS
files: every multi-part loader of the user's (Necromancer, Blue Max,
Boulder Dash, diag-400-01-ram) reads its records through it.

- **CAS files** (built on branch `tapes`, 2026-12-24:
  [its design](2026-12-24-tape-loader-design.md)): the routine that answers a
  loader's requests for more records runs in the $D5xx window; the
  vertical-blank vector points there only while the file is loading and
  is put back after the last record. `CasBoot` (was at $0100-$016F for
  the boot's copy) moves into the window too.
- **Later:** the XEX loader's copy code (today at $0700-$083A) the same
  way, where the program being loaded allows it.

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

| Pico RAM (264K) | `merge-bank3-bigcart` (measured) | Carts from flash, done |
|---|---|---|
| Cart buffer | 128K | 16K (bank 3) |
| The drive's sector map | 64K | 64K |
| Code in RAM | 31K | ~15K (one cart loop for the ~38 per-type loops; the command loop to flash) |
| The menu ROM's copy | 8K | 8K |
| Buffers and state | ~20K | ~10K (one file window, buffers at their natural size, the smallest objects) |
| Stacks and heap | 8K | 8K |
| **Free** | **1.9K** | **~140K** |

## The board and its clocks

**The board:** the purple Pico clone the project is built for (USB-C, 16
MB flash, more usable GPIO than the official Pico, which can't be used);
its chip reports itself as an RP2040 ("Model: Raspberry Pi RP2"). The
user's flash chip is a Boya (JEDEC `684018`); these clones also come with
Winbond or slower Z-bit flash (upstream's README), so a flash timing is
this chip's, measured on this cart, never a datasheet's.

**Clocks** (checked 2026-12-01): clk_sys is 250 MHz (`set_sys_clock_khz`
in `atari_cart.c`), confirmed by the 800 itself: its cycle counts 139
core cycles, 556 ns, the NTSC 558.7 ns. The flash clock is clk_sys over an
even divider, 2 at least on the RP2040 chip: 62.5 MHz normally, 125 MHz
while a big cart runs.

What still needs the Pico's RAM on the cart side: bank 3's 16K and the
trap's window. The XEX loader streams from flash through core 0 (the 6502
waits in the loader anyway).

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
4. **Flash:** the one cart loop's own cold read at random addresses, timed
   under the same conditions; its worst case. Verdict per machine:
   address-valid time (1) + that read against the deadline (2): **works**
   with a margin of 40 ns or more, **tight** from 0 to 40, **doesn't**
   below (the user wants to be aggressive; bank 3's loop runs at 85 ns on
   the 800; every step still goes to the user's test).
5. **Soak:** the one cart loop serving a test image from flash for a few
   minutes, random banks and addresses, every read checked (as BIGRAND
   does).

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
3. **Carts from flash, one loop** (goal 2): an 8K cart on the 800XL
   first, then the 800, then every cart type through the same loop, each
   step tried by the user; the cart buffer shrinks to bank 3's 16K.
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
