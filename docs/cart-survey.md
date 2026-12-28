# Cartridge images on the 400/800 and the XL/XE

The user's test set on the cart, `/CARTS` (copied 2026-12-07 from the
TrueNAS `ATARI800` folder): `TYPES`, 20 images of TheCart's unit tests (one
for each type the firmware runs up to 128K), and `GAMES`, four game ROMs.

## v0.2.14 (2026-12-07)

**The 800XL: all of them work.** **The 800: all work but** Rescue on
Fractalus and types 2 (Standard 16K), 12, 13, 14 (XEGS), 26, 27, 28, 29
(MegaCart) and 33, 34, 35 (Switchable XEGS) (the user). Every one of them
puts the cartridge at $8000-$BFFF (RD4 and RD5).

**Why, for the unit-test images: the 800's OS takes them for a right-slot
cartridge.** OS rev B's cold start, $F19B-$F1A9:

    LDX RAMSIZ ; CPX #$90 ; BCS skip     RAM top below $9000 (a 32K machine,
                                          or a 16K cart covering $8000)
    LDA $9FFC  ; BNE skip                 zero: a cartridge in the RIGHT slot
    INC $07    ; JSR $F23C               JMP ($9FFE): its init

Every TheCart unit-test image with a 16K window has $00 at $9FFC and
$0000 at $9FFE in the bank the cart shows at power-on, so the OS jumps to
$0000. A real 800 with these images on a real cartridge does the same.
An XL/XE has no right slot and no such check: they work there. A 16K
cartridge made for the 400/800 keeps $9FFC non-zero: Boulder Dash's ROM
has $90 there, and it runs on the 800. **Nothing for the firmware to do:
matching the real Atari.** (Blizzard 16K's image has the same zero, and
would be expected to fail the same way.)

**From v0.2.15 the cart makes them run on the 400/800** (the user: "If you
can simply detect and make these work automatically on the 800 then you
should"): `load_file` serves $FF at $9FFC on a 400/800 when the image has
0 there, for every type that shows $8000-$9FFF at power-on. The XL/XE get
the image unchanged. [DEVELOPMENT.md](DEVELOPMENT.md), "Compatibility
patches". To retest on the 800: types 2, 12-14, 26-29, 33-35 and Blizzard
16K.

**Rescue on Fractalus** (`GAMES`, a 64K raw ROM, served as XEGS 64K by its
size) has $20 at $9FFC, so not this. It is the XE cartridge release: to
check in Altirra's own cartridge emulation on an 800, with no firmware in
the way, whether it runs on a 400/800 at all.

## v0.2.15 (2026-12-07)

**"All the carts work now"** (the user, the 800): every image in `/CARTS`,
the 16K-window types with the $9FFC patch included.

## v0.2.16 (2026-12-07): every cartridge on the one engine. To test.

On a 400/800 every cartridge image now runs on the engine that ran the
carts over 128K (`bc800.S`: from flash, the 16K buffer), and bank 3 RAM
is under every cartridge
([400-800-PORT.md](400-800-PORT.md#one-engine-for-every-cartridge-on-the-400800-v0216)).
The XL/XE is unchanged. Build:
`a8_pico_cart-v0.2.16-bigall-buf16-399ae40e.uf2`. **Not on hardware yet:
everything below is to test on the 800** (the 800XL once, for "nothing
changed").

Before a cartridge starts the menu shows `Cartridge: 250 MHz, flash 125
MHz` (from v0.3.30 `214.3 MHz, flash 107.1 MHz`) for a second: now for every cartridge, small ones too.

**BIGRAND** (`tests/mkbigtest.py --rand`; the images are in the builds
folder's `bigrand-v0.2.16`): our random-access test, the cartridge's own
code hopping between its banks. Good: `PASS` counts up, `ERRORS 0000`,
`WRONG BANK 0000`, `BAD SUM 0000`, for ten passes; a crash or any count
is a fault of that type's switching or of the read's timing. Each with K
off and with K on (K on: the same counts; the 8K-window types then run
the two-row read loop). The cart's drive has about 380 KB free: the sizes
are below; one of the larger ones at a time, and those of 1 MB and more
only after making room.

**Type test**: TheCart's unit test of the type, in `/CARTS/TYPES` on the
cart (20 of them) or on the NAS in `_test/TheCart-UnitTests`. **Game**: a
game or program of the type, where one was found on the NAS
(`_GAMES`, `_test`, `_diag`).

| CAR type | BIGRAND (bytes) | Type test, game |
|---|---|---|
| 1 Standard 8K | none: no banks | `Standard 8 KB (1).car`; `pac-man.rom`, `Space-Invaders.rom` (8K, no header); `diag-deadtest-v0.16.car` |
| 2 Standard 16K | none | `Standard 16 KB (2).car` ($9FFC patch); `Boulder Dash.rom` (16K, no header) |
| 3, 45 OSS 034M, 043M | none: 4K banks | no image found |
| 15 OSS type B | none | `OSS two chip 16 KB (M091) (15).car` |
| 44 OSS 8K | none | no image found |
| 8 Williams 64K | `BIGRAND8.CAR` (65,552) | `Williams 64 KB (8).car` |
| 22 Williams 32K | `BIGRAND22.CAR` (32,784) | no image found |
| 9 Express 64K | `BIGRAND9.CAR` (65,552) | `Express 64 KB (9).car` |
| 10 Diamond 64K | `BIGRAND10.CAR` (65,552) | `Diamond 64 KB (10).car` |
| 11 SpartaDOS X 64K | `BIGRAND11.CAR` (65,552) | `SpartaDos X 64 KB (11).car` |
| 43 SpartaDOS X 128K | `BIGRAND43.CAR` (131,088; its upper 64K, $D5E0-$D5E7) | no image found |
| 12, 13, 14 XEGS 32K, 64K, 128K | `BIGRAND12.CAR` (32,784), `13` (65,552), `14` (131,088) | `XEGS 32 KB (12).car`, `64 KB (13)`, `128 KB (14)`; `Rescue on Fractalus!.rom` (64K, no header: XEGS 64K by its size) |
| 23, 24, 25 XEGS 256K, 512K, 1 MB (new) | `BIGRAND23.CAR` (262,160), `24` (524,304), `25` (1,048,592) | `XEGS 256 KB (23).car`, `512 KB (24)`, `1 MB (25)` |
| 33, 34, 35 Switchable XEGS 32K-128K | `BIGRAND33.CAR` (32,784), `34` (65,552), `35` (131,088) | `Switchable XEGS 32 KB (33).car`, `64 KB (34)`, `128 KB (35)` |
| 36, 37, 38 Switchable XEGS 256K-1 MB (new) | `BIGRAND36.CAR` (262,160), `37` (524,304), `38` (1,048,592) | `Switchable XEGS 256 KB (36).car`, `512 KB (37)`, `1 MB (38)` |
| 17 Atrax 128K | `BIGRAND17.CAR` (131,088) | `Decoded Atrax 128 K (17).car` |
| 18 Bounty Bob 40K | none: 4K banks, switched by accesses (reads or writes) to $8FF6-$8FF9 and $9FF6-$9FF9 | the user's own game file (2026-12-20): plays on the 800; on the 800XL it locked up in play up to v0.3.14 (a switch lost on core 1's late path), fixed in v0.3.15 |
| 26 MegaCart 16K | none: one bank | `MegaCart 16 KB (26).car` |
| 27, 28, 29 MegaCart 32K-128K | `BIGRAND27.CAR` (32,784), `28` (65,552), `29` (131,088) | `MegaCart 32 KB (27).car`, `64 KB (28)`, `128 KB (29)` |
| 30, 31, 32, 64 MegaCart 256K-2 MB | `BIGRAND30.CAR` (262,160), `31` (524,304), `32` (1,048,592), `64` (2,097,168) | `MegaCart 256 KB (30).car`, `512 KB (31)`, `1 MB (32)`, `2 MB (64)` (Prince of Persia's MegaCart image needs 128K of RAM: not a test) |
| 61 MegaMax 2 MB | `BIGRAND61.CAR` (2,097,168) | `MegaMax 2 MB (61).car` |
| 39 Phoenix 8K, 46 Blizzard 4K | none | no image found |
| 40 Blizzard 16K | none | `Blizzard 16 KB (40).car` ($9FFC patch) |
| 41 Atarimax 128K | `BIGRAND41.CAR` (131,088) | `Atarimax 128 KB (41).car`; `diag-cart-v0.16.car` |
| 42 Atarimax 1 MB (old) | `BIGRAND42.CAR` (1,048,592) | `Atarimax 1 MB (42).car`; `Time Wizard - Deluxe Edition`, `menu4car`, `Space Harrier` (1 MB each) |
| 75 Atarimax 1 MB (new) | `BIGRAND75.CAR` (1,048,592) | **`diag-cart-8mbit-v0.16.car`** (1,048,592): with K on it must find 48K and test every byte, the 8K under the cartridge with the cart off included; with K off 32K |
| 50, 51 Turbosoft 64K, 128K | `BIGRAND50.CAR` (65,552), `51` (131,088) | no image found |
| 52 Microcalc 32K | none: it counts accesses | no image found |
| 54, 55 SIC! 128K, 256K (55 new) | `BIGRAND54.CAR` (131,088), `55` (262,160) | no image found |
| 56 SIC! 512K (new) | `BIGRAND56.CAR` (524,304) | `SIC! 512 KB (56).car` |
| 57 2K, 58 4K | none | no image found |

**/CARTS retest, in this order** (each is what worked on v0.2.15, now on
the engine): the four games (`GAMES`); then `TYPES`, all 20; then the
BIGRANDs of the types whose switching is new on this engine, smallest
first: 12, 33, 27, 22 (32K each), 8, 9, 10, 11, 13, 28, 34, 50 (64K), 14,
17, 29, 35, 41, 43, 51, 54 (128K).

**Bank 3 (K=48K in inverse), what is new:**

| Launch | With K on |
|---|---|
| `diag-cart-8mbit-v0.16.car` (type 75) | 48K found and tested; the memory under the cartridge tested with the cart off |
| `diag-cart-v0.16.car` (type 41) | the same, if it tests it |
| an 8K game (`pac-man.rom`, `Space-Invaders.rom`) | runs as before (RAM at $8000-$9FFF: as on v0.2.14) |
| `OSS two chip 16 KB (M091) (15).car`, `Williams 64 KB (8).car`, `Express`, `Diamond`, `SpartaDos X 64 KB`, `Atarimax 128 KB (41)`, `Decoded Atrax` | the type test still passes (RAM at $8000-$9FFF beside it; the RAM in its place while it is off) |
| `Blizzard 16 KB (40).car`, `MegaCart`, `Switchable XEGS` tests | pass as with K off (a cartridge that covers $8000-$BFFF has no RAM while it is on; the RAM is there once it switches off) |
| disks, XEX, tapes, X=Boot | as on v0.2.15: nothing of theirs changed |

### v0.2.16 on the 800 and the 800XL (the user, 2026-12-07)

- **The 800, BIGRAND: these work:** 12, 33, 27, 22, 13, 28, 34, 14, 29, 35
  (and 8 and 9, which the user named in both lists).
- **"Memory tests with the bank 3 ram emulation and my 1MB atarimax cart
  works, memtest passes."** (`diag-cart-8mbit`, type 75, K on.)
- **The 800: "type 1, 8, 9, 10, 11, 17 and 41 don't start correctly until
  a reset key, the whole 8 to 16kb should be preloaded before cartridge
  launch."** All of them show 8K at $A000-$BFFF only. The 16K-window types
  start.
- **The 800XL: "type 1 doesn't work but all the rest do, it need the same
  reset key to start and display."**
- No cartridge images for 50, 51, 54, 43 (the BIGRANDs of those exist).

**What was found.**
- TheCart's test images are one small program (they differ in their text
  only): no start address, no run bit, an init routine ($A006) that
  copies two pages of the cartridge to $0600, sets its own display list
  and never returns. So "doesn't start" is: that copy or its start went
  wrong at the cold start after the launch, and went right after RESET.
- On the 800 the difference between the launch and RESET is where the
  bytes come from: at the launch every byte of the power-on bank came
  from flash (the buffer was empty and filled as the program ran); after
  RESET the bank was in the buffer. In the simulation the launch is right
  both ways, and the cartridge answers 14 bus cycles (8 µs) after
  ACTIVATE for an 8K-window type as for a 16K-window one, with and
  without bank 3: **the fault was not reproduced there.** v0.2.17 does
  what the user asked and takes that difference away: see below.
- The 800XL's type 1: **nothing was found.** The XL/XE's code for an 8K
  cartridge is upstream's loop, instruction for instruction as in v0.2.14
  and v0.2.15 (`xl_identity`), the menu's ROM is unchanged since v0.2.12,
  `load_file`'s XL path reads the same bytes to the same place, and the
  simulation starts an 8K CAR on an XL/XE bus and reads its bytes. The
  image is the same program as the Williams one, which works there. Not
  tried in Altirra. To tell an old fault from a new one: the same file on
  the 800XL with v0.2.15.

## v0.2.17 (2026-12-07): everything ready before ACTIVATE

At OPEN_ITEM, while the 6502 waits in RAM: the views and the switch
table, bank 3's RAM cleared, and **the power-on view's 8K or 16K copied
into the buffer**, with core 1's own view naming the buffer
(`bc8_preload`). The read loop serves the power-on bank from RAM from its
first cycle; a cartridge of 16K or less never reads flash at all once it
runs. ACTIVATE starts the two loops and nothing else. To test on the 800:
the seven that failed (TheCart's 1, 8, 9, 10, 11, 17, 41), with K on and
off; then one BIGRAND of each window (8 and 12) for "nothing lost".

### v0.2.17 on the 800 and the 800XL (the user, 2026-12-07)

- TheCart's 1, 8, 9, 10, 11, 17, 41 on the 800: **"they all pass on 800
  with the bank 3 virtual memory off and fail with it on. It should work,
  it worked before?"**
- BIGRAND8 and BIGRAND12: pass and pass.
- Type 1 on the 800XL: as v0.2.16 (needs RESET to start and display).

So the preload was not it: the start fails only with bank 3 under a
cartridge that shows $A000-$BFFF alone.

## v0.2.18 (2026-12-07): core 1 started before ACTIVATE

**The cause, from the OS's code** (rev B, disassembled: $F125 on). The
cold start's first step ($F23F) sizes the RAM, a byte every 4K from
$1000 up: it is at **$8000 about 320 bus cycles (0.18 ms) after the
menu's jump to the cold start**. Later ($F19B):

    LDX RAMSIZ ; CPX #$90 ; BCS +     RAM below $9000:
    LDA $9FFC  ; BNE +                0 there: a right slot cartridge
    INC $07    ; JSR ($9FFE)
    LDX RAMSIZ ; CPX #$B0 ; BCS +     RAM below $B000:
    LDX $BFFC  ; BNE +                0 there: the left cartridge
    INC $06    ; JSR ($BFFE)

With bank 3 under an 8K-window cartridge the RAM at $8000 is the cart's.
From v0.2.16 the cartridge's engine was started at ACTIVATE: core 1 reset,
the boot ROM's start sequence, its code copied. If that is not done 0.18
ms after ACTIVATE, the sizing finds nothing at $8000 and counts 32K; then
the engine is up, $9FFC is bank 3's RAM, cleared: **0: the OS takes it
for a right slot cartridge and jumps through $9FFE, also 0.** RESET sizes
the RAM again with the engine long up: 40K, no right-slot check, the
cartridge starts. With bank 3 off nothing answers at $9FFC (not 0); a
16K-window cartridge has its own byte there (or the patch's $FF): both
start. v0.2.15's bank 3 loop (`emulate_bank3`) started in microseconds.
This fits every result; **the core's real start time was not measured**
(the simulation's second core starts at once), and the 1 MB diagnostics
starting with bank 3 on is the one result it doesn't explain by itself.

**The fix:** core 1 is started when the cartridge is made ready, as the
last step of OPEN_ITEM (`bigcart_park`: its code and parameters in their
RAM bank, the core waiting at its start), and ACTIVATE only sets its "go"
word and enters the read loop. Any command between the two puts core 1
back (it lives where core 0's stack reaches in a flash write), and
ACTIVATE then starts it as before.

**In the simulation** (`oscold c1delay=400`: the OS's cold start cycle
for cycle, and a second core that takes 0.4 ms to start): v0.2.17 fails
(nothing answers the sizing's reads), v0.2.18 passes, every type.

**Bounty Bob's $9FFC patch** is now in the view of every $8000 bank while
$9000 has its bank 0 (it was in one view only; the simulation found it).

**The 800XL's type 1: not found, not fixed.** Compared between v0.2.14
(`f7a77d6`) and here: the 8K loop is upstream's, instruction for
instruction (`xl_identity`); the menu's ROM is the same since v0.2.12;
`load_file` puts the same bytes in the same place and `emulate_cartridge`
calls the same loop; the simulation starts an 8K CAR on an XL/XE bus.
Nothing of ours differs on that path. What decides it: that file on the
800XL with the v0.2.14 build.

To test on the 800: TheCart's 1, 8, 9, 10, 11, 17, 41 with K on (and
off); the 1 MB diagnostics with K on; BIGRAND8 and 12.

### v0.2.18 on the 800 (the user, 2026-12-07)

- TheCart's 1, 8, 9, 10, 11, 17, 41 with bank 3 on: **no change.** "17 worked once but didn't repeat, all the rest failed the same as before."
- What they show: "the display list loads and the screen is rainbow stripes, text and black text area missing", the look of every failing type.
- BIGRAND8 and 12, the user's short and long memory tests: pass.
- /TIMING.TXT: sample point 53 at every start ([measurements](measurements/2026-12-06-timing-v0.2.x.txt)).

**What the screen says.** The rainbow is the program's own last loop (`$0669`: `LDA VCOUNT / STA COLBK / JMP $0669`, run from page 6). So the init ran: the copy of $A000-$A1FF to $0600, `VVBLKI` = $E462 (XITVBV: the OS's VBI never touches the display again), `NMIEN` $40, `DLIST` $0672, `DMACTL` $22, `CHBASE` $E0, `COLPF1` $0E, `COLPF2` 0. Then its display doesn't show.

The display list at $0672: 70 x9, `42 $0699`, `48 $0789`, `42 $06C1`, `48 $0789`, `42 $06E9`, `48 $0789`, `42 $0711`, `48 $0789`, `42 $0739`, `41 $0672`. It, the text and the mode 8 rows are in pages 6 and 7; the characters are the OS's. **Nothing of the display is the cart's.**

**So v0.2.18's explanation was not this fault.** The right-slot path (the OS counting 32K, then `JSR ($9FFE)` = `$0000`) runs zero page into $000B. That byte is DOSVEC's high byte, $F2: a JAM opcode, so the 6502 stops before any program runs. It was followed in Altirra as a logic check of the OS's code only, and it can't make the rainbow. v0.2.18's park stays: it is harmless, and it does guarantee the RAM answers the OS's sizing.

**What is known:**
- The fault comes only with bank 3 on, only under an 8K-window cartridge, only at the launch's cold start. RESET makes it work, and it isn't certain (type 17 started once).
- Things that happen at a cold start and not at RESET:
  - the OS's RAM sizing;
  - the OS clearing $8000-$9FFF: 8K of writes into bank 3;
  - the engine just started.
- TheCart's program never switches banks, so it stays on core 1's own view from the preload; BIGRAND and the diagnostics switch early.
- Bank 3's 16K is apart from the buffer and the tables (`BANK3_RAM_AT`, the top of `cart_ram`).

Being found on branch `b3fix` with the bus simulation (the real OS rev B and TheCart's image on the 800's bus, launch against RESET, bank 3 on against off). The fix comes as v0.2.20.

## v0.2.19 (2026-12-07): the XL/XE on the same engine. To test on the 800XL.

The user: "xl too, one path for both machines". An XL/XE's cartridges
now run on the engine the 400/800 has (`bc800.S`: from flash through the
type's views, the power-on view in the 16K buffer, core 1 waiting from
OPEN_ITEM on), and upstream's loop for each type, the XL/XE's own
big-cart engines, their hot sectors and their counters are gone
([400-800-PORT.md's history](history/400-800-PORT-to-2026-12-27.md#the-xlxe-on-the-engine-v0219)). The
400/800's code is v0.2.18's, instruction for instruction. **Not on
hardware yet: everything below is to test on the 800XL**, and the 800
once for "nothing changed".

**What the 800XL shows that is new:**
- before every cartridge starts, the line `Cartridge: 250 MHz, flash 125
  MHz` for a second (as the 800 since v0.2.16);
- after a cartridge and the cart's button, the `?` row says `XL/XE: PHI2
  timing, no scan`: no `Big42 m0 s0 l0 t0 ...` counters any more (the
  engine counts nothing; BIGRAND's own screen is the judge);
- XEGS and switchable XEGS 256K, 512K, 1 MB (types 23-25, 36-38) and SIC!
  256K and 512K (55, 56) start there (they were "Unsupported CAR type").

**The 800XL, in this order:**

1. **TheCart's type 1** (`/CARTS/TYPES/Standard 8 KB (1).car`): the one
   that needed RESET on the 800XL since v0.2.16 with nothing found in its
   path. That path is gone: it now runs on the engine, which, unlike
   upstream's 8K loop, never drives D0-D7 in a write to $A000-$BFFF. Does
   it start and display at once?
2. **`/CARTS/GAMES`**, the four games, and **`/CARTS/TYPES`**, all 20:
   each worked on the 800XL before, on upstream's loops.
3. **BIGRAND of the seven types the old XL/XE engine ran clean** (30, 31,
   32, 42, 61, 64, 75; `m0 s0 l0 t0` then): `BIGRAND30.CAR`, `31`, `32`,
   `42`, `61`, `64`, `75`. Good: `PASS` counts up, `ERRORS 0000`, `WRONG
   BANK 0000`, `BAD SUM 0000`, for ten passes. (One of the 1 MB and 2 MB
   ones on the cart's drive at a time.)
4. **BIGRAND of the types that ran on upstream's loops**, smallest first:
   12, 33, 27, 22 (32K), 8, 9, 10, 11, 13, 28, 34, 50 (64K), 14, 17, 29,
   35, 41, 43, 51, 54 (128K).
5. **The types that are new on an XL/XE:** `BIGRAND23.CAR`, `36`, `55`
   (256K), `24`, `37`, `56` (512K), `25`, `38` (1 MB); TheCart's `XEGS 256
   KB (23).car` to `1 MB (25)`, `Switchable XEGS 256 KB (36).car` to `1 MB
   (38)`, `SIC! 512 KB (56).car`.
6. The 1 MB programs: `diag-cart-8mbit-v0.16.car` (type 75), `Time
   Wizard`, `menu4car`, `Space Harrier` (type 42).
7. A disk, an XEX and X=Boot once: nothing of theirs changed (the disks'
   loop on an XL/XE compiled with three stack slots in another order: the
   same instructions).

**The 800, once:** TheCart's 1 and 8 with K on and off, BIGRAND8, 12 and
30, the 1 MB diagnostics with K on: as v0.2.18 (which is still to be
confirmed there).

**In the simulation** (an XL/XE bus: the address valid 100 and 140 ns
after PHI2 falls, the MMU's selects with it): every type's script at
both, every read right and on the bus 127 ns or more before PHI2 falls
(a flash byte at 140 ns; 156 ns at 100 ns; a byte from the buffer 188
ns), the bus driven in no other cycle; BIGRAND's own program of types 8,
12, 13, 17, 27, 30, 33, 42, 54, 61, 75 for 300,000 bus cycles each, all
counts 0.

**A fault found on the way, in the simulation only:** the first build of
this (never flashed) waited for PHI2's rise after every step of core 1;
after a bank switch by a written byte (XEGS, MegaCart, Atrax, SIC!) made
from a program in RAM, core 1's work ran to the cycle's end and it then
sat out the next cycle: one read not driven, BIGRAND crashed at once
(types 12, 17, 30). The wait now ends by the time as well.
## v0.2.21 and v0.2.22 (2026-12-07): more types

### v0.2.22 on the 800 and the 800XL (the user, 2026-12-12)

Flashed 2026-12-08. On the cart then: TheCart's Right slot 8 KB (21), BIGRAND 104-110 and 67, with the earlier carts and BIGRANDs 8, 9, 12, 22, 27, 30, 33. **Flicky (110) and sf2 (63) don't start on the 800, and can't:** both are XL/XE games (each writes PORTB, $D301, to switch the OS ROM out for the RAM under it, which a 400/800 doesn't have; sf2's authors: a 64K XL/XE). **The 800XL** (the user, 2026-12-12): Flicky works; **sf2 runs with its font corrupt**, everything else right (open: its fonts are mostly served by the cart, at $8800 and $9000 of the bank in sight). "Everything worked except the 104 cart"; then, looked at closer: "it is moving but the mash of test is still. 7 passes", and its counts: "yessssss all zero". BIGRAND104 has one bank, so the pattern in its screen's lower part never changes: it only looked frozen. Not tried yet: TheCart's Flash MegaCart 4 MB (63) test, BIGRAND63 and BIGRAND111 (not on the drive yet: 4 MB each, one at a time), the K-on cases (the third RAM card was in), BIGRAND 64, and the 800XL.

### What was built

**Built as `a8_pico_cart-v0.2.22-types-13f2f8e0.uf2` (md5 `13f2f8e091b8039d340224935aedf726`), on v0.2.20 (branch `bigcart-all`). Not flashed yet.** v0.2.21 (`a8_pico_cart-v0.2.21-types-aae417c8.uf2`) had the same types and was superseded before flashing: its review found that 21, 53 and 59 with bank 3 on crash the 800 (below). The engine (`bc800.S`) is v0.2.20's, not one instruction changed; the new types are rows of `bigcart.h`'s table ([400-800-PORT.md](400-800-PORT.md), "More types, and 4 MB").

| CAR | Type | An image to try | Tested by (no hardware yet) |
|---|---|---|---|
| 104-111 | J(atari)Cart 8K-1 MB | `Flicky (512K, type 110).car`; `BIGRAND104.CAR` to `BIGRAND111.CAR` | host: the rule for every address; the simulation: each of 104-111 against the model on the 800's bus, 104, 110 and 111 on the XL's, 110 with bank 3; BIGRAND110's and 111's program |
| 69, 70 | aDawliah 32K, 64K | (no image at hand; no BIGRAND: its count switching doesn't fit the test's switch code) | host; the simulation against the model on both buses, 69 with bank 3 |
| 67 | XEGS 64K, banks 8-15 | `BIGRAND67.CAR` | host (it is type 13's row); the simulation on both buses, BIGRAND67's program |
| 21 | Right slot 8K | TheCart's `Right slot 8 KB (21).car` | host; the simulation: the OS's cold start on the 800's bus, bank 3 off and on (v0.2.22: the OS's left-cartridge check with it); refused on the XL's bus |
| 53 | Low bank 8K | (no image at hand) | host; the simulation on both buses |
| 59 | Right slot 4K | (no image at hand) | host; the simulation as 21 |
| 63 | Flash MegaCart 4 MB | `sf2-v1.14 (Flash MegaCart 4MB, type 63).car`; TheCart's `Flash MegaCart 4 MB (63).car`; `BIGRAND63.CAR` | host; the simulation with a 4 MB image on both buses and with bank 3, BIGRAND63's program |

**An image at $8000 only with bank 3 on (v0.2.22).** v0.2.21 crashed the 800 there, found in review before any flash. After a right-slot cartridge's init, OS rev B looks for a left one ($F1AC):

    LDX RAMSIZ ; CPX #$B0 ; BCS skip     RAM top below $B000 (a cartridge at $8000: $80)
    LDX $BFFC  ; BNE skip                 zero: a cartridge in the LEFT slot (no RAM test)
    INC $06    ; JSR $F239                JMP ($BFFE): its init

Bank 3's RAM is at $A000-$BFFF under such an image, cleared: $BFFC read 0 and the OS jumped to $0000. **The cart now puts $FF at bank 3's $BFFC for types 21, 53 and 59** (a 400/800, bank 3 on), its second compatibility patch ([DEVELOPMENT.md](DEVELOPMENT.md)): a real 48K 800 has power-up bytes there, hardly ever 0. With K off nothing is there and nothing is patched. The simulation's OS cold start applies this check now: v0.2.21's build fails it with 21 and 53, v0.2.22 passes with 21, 53 and 59. Not on the real 800 yet: item 3 of the list.

**What a type does differently from atari800:** 67 shows bank (byte & 7) at $8000 always (atari800: $FF there until a byte with bit 3 set is written; its software writes 8-15). 63 has no read-back of the bank at $D500-$D51F. On an XL/XE 21 and 59 answer `Right slot cart: 400/800 only`.

**The user's test list:**

1. **The 800XL:** `Flicky (512K, type 110).car` and `sf2-v1.14 (Flash MegaCart 4MB, type 63).car` start and play.
2. **The 800:** the same two (a 16K-window cart leaves the 800 32K: sf2 may want more than that).
3. **The 800:** TheCart's `Right slot 8 KB (21)` runs with K off, and with K on (there the cart puts $FF at bank 3's $BFFC: without it the OS takes the cleared RAM for a left cartridge and jumps to $0000; the simulation follows the OS's check, the real machine hasn't run it yet); **the 800XL:** it answers `Right slot cart: 400/800 only`.
4. **Both:** TheCart's `Flash MegaCart 4 MB (63)`.
5. **Both:** the new BIGRANDs (`bigrand-v0.2.21` in the builds folder: 104-111, 67, 63), ten passes with all counts 0; on the 800 with K on and K off. BIGRAND104 has one bank, so the pattern in the screen's lower part never changes: it looks frozen while PASS counts up (the user, 2026-12-12: "it is moving but the mash of test is still. 7 passes").
6. **Again, to show nothing else moved:** TheCart's type 1 with bank 3 on the 800, BIGRAND 30, the 1 MB diagnostics with bank 3; and **BIGRAND 64 on the 800 with K on, and on the 800XL**: a file over about 1.6 MB now has its sector list over bank 3's RAM while it loads, so MegaCart 2 MB's and MegaMax's load path changed.

The cart's drive needs about 8.5 MB for sf2, TheCart's 4 MB test and Flicky.

**Not yet** (each needs an engine change, one build each): the $D5xx read-back (SIC! 54-56, Flash MegaCart 4 MB's bank, DCart 112, AST 32K 47); Blizzard 32K (60); the scrambled Atrax images (48, 49, 68; the decoded Atrax 128K, 17, runs). **Can't be done:** The!Cart 32, 64, 128 MB (62, 65, 66: bigger than the cart's flash); the RAM carts (94-103); 76-93 and 160. (The 5200's types, 4, 6, 7, 16, 19 and 20, play as 5200 games since v0.4.2.) **Dropped:** telling headerless images apart by their start address (the diagnostics carts, menu4car and Time Wizard have one in every bank); a headerless file keeps its size rule.

## v0.2.20 (2026-12-07): the menu leaves ANTIC with a blank line, not its jump

**Built as `a8_pico_cart-v0.2.20-bigall-12a605c7.uf2`, on v0.2.19 (branch `bigcart-all`).**

### v0.2.20 on the 800 and the 800XL (the user, 2026-12-07): "all pass!"

"1 thru 9 and more all checks out. ram checks. ram bank 3 back in the 800 and the cart reset button works better too. all pass!"

The list it answers:
- **The 800, with K on:** TheCart's 1, 8, 9, 10, 11, 17, 41 start at once (text and black area at the first start, no RESET), then RESET once: still right.
- **The 800:** the same with K off; a 16K-window type; BIGRAND 8, 12, 30; the 1 MB diagnostics with K on; a disk with K on.
- **The 800XL:** TheCart's type 1 first (it needed RESET on v0.2.16-v0.2.18: the same ANTIC effect, now gone), then the `/CARTS` types and games and BIGRAND 30, 31, 32, 42, 61, 64, 75 on the XL/XE's new engine (v0.2.19's).

**The cause is confirmed on the 800**: the fix changes nothing but the menu's DMACTL before the launch.

**"17 worked once"** has a likely reason in v0.2.18's /TIMING.TXT. One start there has the RAM probe's verdict `odd` (line 356), and bank 3 stays off for a start like that. So RAM ended at $7FFF, the program's DMACTL write came at cycle 101, and the display showed. Which start it was is not recorded.

**TheCart's 8K-window images with bank 3 on (1, 8, 9, 10, 11, 17, 41):
"the display list loads and the screen is rainbow stripes, text and black
text area missing"; RESET, and they are right.** v0.2.18 changed nothing
there. The cartridge's engine is not the cause: ANTIC is, at the cycle
where their program turns the display on.

**What the program does** (the same in every one of them): init vector
$A006, never returns; it copies $A000-$A1FF to $0600, and from there
writes VVBLKI, NMIEN, COLPF1, DLISTL/H, DMACTL = $22, CHBASE once, then
`LDA VCOUNT / STA COLBK` for ever. Its display list and text are in page
6, the characters in the OS's ROM: after `JMP $062D` it reads nothing of
the cartridge. The rainbow is its last loop: it ran.

**The cause.** From the Altirra Hardware Reference Manual (ANTIC,
"Suspended display list DMA" and "Display list DMA enable/disable
timing"): with DMACTL's bit 5 off ANTIC repeats the instruction it had
last, without its address bytes; bit 6 of that instruction is cleared
across the vertical blank (a JVB becomes a jump); the instruction is
fetched at cycle 1 of a scan line, its address at cycles 6 and 7, and
DMA turned on after cycle 1 is too late for the instruction "but early
enough for the address fetches to occur". Then, cycle for cycle (the real
menu ROM, OS rev. B and `Standard 8 KB (1).car` in Altirra, the cartridge
as the tests' model; `tests/altirra/launchdl.py`):

| | bank 3 on (RAM to $9FFF) | bank 3 off, or a 16K window (RAM to $7FFF) |
|---|---|---|
| the menu's start (`launch_line`: 60 frames, then at once) | scan line 2, straight after the vertical blank: ANTIC's last instruction is the menu's JVB | the same |
| the OS's cold start: DMACTL = 0 ($F27D) | scan line 6: before the display list's first line, 8 | the same |
| ANTIC from then on | the jump, again on every scan line from 8, no address fetched | the same |
| the OS's clear of the RAM | 40K | 32K |
| **the program's write to DMACTL** | **scan line 14, cycle 3** | scan line 42, cycle 101 |

(The OS's write of 0 to $D40A, WSYNC, in its loop over the chips puts
everything after it at a fixed cycle of the scan line; the 8K more to
clear moves the program by 98 cycles.) At cycle 3 the instruction's slot
is past and the address's is to come: the repeated jump fetches the first
two bytes of the program's own display list, $70 $70, and ANTIC goes on
at $7070: cleared RAM, a blank line for each byte, for ever. Only the
background shows: the stripes. At cycle 101 ANTIC fetches a new
instruction at the next line's cycle 1, the program's first. **RESET
starts the OS again from the vertical blank's start** (the 400/800's
RESET is ANTIC's own interrupt, issued there; COLDST is still $FF, so it
is a cold start again): the same count of cycles on, the write comes at
scan line 260, in the vertical blank, where no display list runs: right
every time.

This is why only bank 3 under an 8K window fails, and why every other
result holds: the 16K-window types and bank 3 off write at cycle 101;
BIGRAND and the 1 MB diagnostics let the OS open its screen (through the
shadows, in the vertical blank) and don't write DMACTL themselves; v0.2.15
worked because no cartridge had bank 3 under it then (RAM to $7FFF).
v0.2.18's reason (the engine too late for the RAM sizing) does not give
this picture: with the real menu in Altirra and bank 3 made to answer
0.6 ms late, the OS jumps through $9FFE and the 6502 stops at $000B on a
black screen.

**What is not shown.** Altirra 4.40 doesn't lose the display, with the
write put on any of cycles 112 to 5 (TheCart's image with a delay
before its copy), so the cause is derived, not seen: the manual's
behaviour (it names cycles 0 and 1; the write here is at 3, before the
address's cycles), and the cycles. The 800 decides (below).

**The engine, looked at for it** (`bc800.S`, both cores, the write path,
the preload, the launch): nothing found, and the simulation passes with
the OS's cold start and, new, a cycle of ANTIC's at $8000-$9FFF before
each cycle of the program's copy loop in turn, as a read and with R/W
low (`oscold ref4=r|w`, bank 3 on). The 800 says the same every time the
menu starts: the RAM probe's verdict "free" needs exactly its own 60
cycles at $8000-$9FFF and its own 20 writes at $A000-$BFFF as the cart
sees them, so ANTIC's cycles don't show up there as others.

**The fix: the menu's ROM, `dl_quiet`**, before a cartridge's cold start
(`file_loaded`): it waits for scan line 12 and writes DMACTL = 0 itself.
ANTIC is then in the list's first blank lines ($70: lines 8-23, with the
banner and without), and that is what it repeats: no jump, no address,
no DLI. The OS's cold start follows as before. Nothing in the firmware's
loops changes (`rom.h` only); the XL/XE's menu is the same ROM (ANTIC
there is reset by RESET, and the same hand-over applies to it). After
it, in Altirra: the menu's write at scan line 12, the start at line 12,
TheCart's write at scan line 24, cycle 3, bank 3 on, and the picture
right as before.

**What stays TheCart's and the 800's.** On any 800 with RAM to $9FFF
their program writes DMACTL at cycle 3; it shows or not by what ANTIC
had last. After the menu: a blank line, right. After RESET: the vertical
blank, right.

To test on the 800 (on the build that has this ROM): TheCart's 1, 8, 9,
10, 11, 17, 41 with K on: text and black area at the first start, no
RESET; then RESET: still right. With K off, the 16K-window types,
BIGRAND8 and 12, the 1 MB diagnostics, a disk with K on, an XEX: as
before. The 800XL: every cartridge as before; its type 1, which needed
RESET "to start and display", may be the same thing (the XL OS turns the
DMA off the same way): try it.
