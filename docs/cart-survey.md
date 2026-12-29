# Cartridge images on the 400/800 and the XL/XE

What each cartridge type did on the user's 800 and 800XL while the one engine for all of them was built
(v0.2.14 to v0.2.22, December 2026), and what was found on the way. The state today: [400-800-PORT.md,
"Status"](400-800-PORT.md#status); the types: [the manual](manual/Cartridges.md#supported-cartridge-types); how the engine works:
[One engine for every cartridge](400-800-PORT.md#one-engine-for-every-cartridge-on-the-400800-v0216).

The user's test set, `/CARTS` on the cart: `TYPES`, 20 images of TheCart's unit tests (one
for each type the firmware ran up to 128K), and `GAMES`, four game ROMs. **BIGRAND** (`tests/mkbigtest.py --rand`) is this
project's own test: the cartridge's code hops between its banks at random. Good is `PASS` counting up with
`ERRORS`, `WRONG BANK` and `BAD SUM` at 0000 for ten passes.

## In short

| | 800 | 800XL |
|---|---|---|
| TheCart's 20 type tests, the four games | all (v0.2.15; with K=48K on, v0.2.20) | all (v0.2.20) |
| BIGRAND to 128K | 8, 9, 12, 13, 14, 22, 27, 28, 29, 33, 34, 35, 67, 104-108 (108 for an hour, v0.3.32) | every one tried; 67, 104-108 |
| BIGRAND over 128K | 30, 109, 110 | 30, 31, 32, 42, 61, 64, 75, 109, 110 |
| The 1 MB diagnostics (75), K on | memory test passes | |
| Flicky (110), sf2 (63) | can't: XL/XE games | play; sf2 since v0.2.31 |
| No result: no image was found | 3, 39, 43, 44, 45, 46, 50, 51, 52, 53, 54, 57, 58, 59, 69, 70 | the same |
| No result in the log | 23-25, 36-38, 55, 56, 111; TheCart's Flash MegaCart 4 MB (63), BIGRAND63 | 23-25, 36-38, 55, 56, 111; the same two of 63 (sf2 is a 63) |

The types without an image passed the host tests and the bus simulation only. Bounty Bob (18): the user's own file plays on both (the 800XL since v0.3.15).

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
patches".

**Rescue on Fractalus** (`GAMES`, a 64K raw ROM, XEGS 64K) has $20 at $9FFC, so not this; it works since v0.2.15.

## v0.2.15 (2026-12-07)

**"All the carts work now"** (the user, the 800): every image in `/CARTS`,
the 16K-window types with the $9FFC patch included.

## v0.2.16 (2026-12-07): every cartridge on the one engine

On a 400/800 every cartridge image runs on the engine that ran the
carts over 128K (`bc800.S`: from flash, the 16K buffer) since this build, and bank 3 RAM
is under every cartridge
([400-800-PORT.md](400-800-PORT.md#one-engine-for-every-cartridge-on-the-400800-v0216)).

**The images per type, for a retest.** BIGRAND with K off and with K on (on: the 8K-window types run
the two-row read loop). The type tests are TheCart's unit tests: 20 in `/CARTS/TYPES`, the others in the user's
collection. One large image at a time: the cart's drive has little room.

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

With K on a cartridge that shows only $A000-$BFFF has bank 3's RAM beside it at $8000-$9FFF, and in its place while it is off; one that
covers $8000-$BFFF has no RAM while it is on.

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

TheCart's test images are one small program (they differ in their text
only): no start address, no run bit, an init routine ($A006) that
copies two pages of the cartridge to $0600, sets its own display list
and never returns. The fault was not reproduced in the simulation. Its cause was found in v0.2.20: ANTIC, not the cartridge.

## v0.2.17 (2026-12-07): everything ready before ACTIVATE

At OPEN_ITEM, while the 6502 waits in RAM: the views and the switch
table, bank 3's RAM cleared, and **the power-on view's 8K or 16K copied
into the buffer** (`bc8_preload`). The read loop serves the power-on bank from RAM from its
first cycle; a cartridge of 16K or less never reads flash at all once it
runs. The way it is still done.

On the machines (the user, 2026-12-07): TheCart's 1, 8, 9, 10, 11, 17, 41 on the 800 **"all pass on 800
with the bank 3 virtual memory off and fail with it on. It should work,
it worked before?"**; BIGRAND8 and 12 pass; type 1 on the 800XL still needs RESET. So the preload was not it.

## v0.2.18 (2026-12-07): core 1 started before ACTIVATE

**What the OS does with bank 3 under an 8K window** (rev B, disassembled: $F125 on). The
cold start's first step ($F23F) sizes the RAM, a byte every 4K from
$1000 up: it is at **$8000 about 320 bus cycles (0.18 ms) after the
menu's jump to the cold start**. Later ($F19B):

    LDX RAMSIZ ; CPX #$90 ; BCS +     RAM below $9000:
    LDA $9FFC  ; BNE +                0 there: a right slot cartridge
    INC $07    ; JSR ($9FFE)
    LDX RAMSIZ ; CPX #$B0 ; BCS +     RAM below $B000:
    LDX $BFFC  ; BNE +                0 there: the left cartridge
    INC $06    ; JSR ($BFFE)

If the engine isn't up 0.18 ms after ACTIVATE, the sizing finds nothing at $8000 and counts 32K; then
$9FFC is bank 3's cleared RAM: 0, a right slot cartridge, and the OS jumps through $9FFE, also 0.
**So core 1 is started as the last step of OPEN_ITEM** (`bigcart_park`: its code and parameters in their
RAM bank, the core waiting at its start), and ACTIVATE only sets its "go"
word. Any command between the two puts core 1
back (it lives where core 0's stack reaches in a flash write), and
ACTIVATE then starts it. In the simulation (`oscold c1delay=400`: the OS's cold start cycle
for cycle, and a second core that takes 0.4 ms to start) v0.2.17 fails and v0.2.18 passes, every type.

**Bounty Bob's $9FFC patch** is in the view of every $8000 bank while
$9000 has its bank 0 (it was in one view only; the simulation found it).

### v0.2.18 on the 800 (the user, 2026-12-07)

- TheCart's 1, 8, 9, 10, 11, 17, 41 with bank 3 on: **no change.** "17 worked once but didn't repeat, all the rest failed the same as before."
- What they show: "the display list loads and the screen is rainbow stripes, text and black text area missing", the look of every failing type.
- BIGRAND8 and 12, the user's short and long memory tests: pass.
- /TIMING.TXT: sample point 53 at every start ([measurements](measurements/2026-12-06-timing-v0.2.x.txt)).

**So the right slot was not this fault.** The rainbow is the program's own last loop (`$0669`: `LDA VCOUNT / STA COLBK / JMP $0669`, run from page 6): its init ran, and
its display list ($0672), text and mode 8 rows are in pages 6 and 7, the characters the OS's. **Nothing of the display is the cart's.**
The right-slot path would have run zero page into $000B, DOSVEC's high byte, $F2: a JAM opcode, before any program. The park stays: it
guarantees the RAM answers the OS's sizing.

## v0.2.19 (2026-12-07): the XL/XE on the same engine

The user: "xl too, one path for both machines". An XL/XE's cartridges
run on the engine the 400/800 has since this build, and upstream's loop for each type, the XL/XE's own
big-cart engines, their hot sectors and their counters are gone
([history](history/400-800-PORT-to-2026-12-27.md#the-xlxe-on-the-engine-v0219)). XEGS and switchable XEGS 256K, 512K, 1 MB (23-25, 36-38) and SIC!
256K and 512K (55, 56) start there since (no word on those from the machines). The rest was tried on the 800XL as v0.2.20: all pass.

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
(types 12, 17, 30). The wait ends by the time as well.

## v0.2.20 (2026-12-07): the menu leaves ANTIC with a blank line, not its jump

### v0.2.20 on the 800 and the 800XL (the user, 2026-12-07): "all pass!"

"1 thru 9 and more all checks out. ram checks. ram bank 3 back in the 800 and the cart reset button works better too. all pass!"

- **The 800, K on and K off:** TheCart's 1, 8, 9, 10, 11, 17, 41 start at once, and after RESET; a 16K-window type; BIGRAND 8, 12, 30; the 1 MB diagnostics and a disk with K on.
- **The 800XL:** TheCart's type 1 (it needed RESET on v0.2.16-v0.2.18: the same ANTIC effect), the `/CARTS` types and games, and BIGRAND 30, 31, 32, 42, 61, 64, 75.

**The cause is confirmed on the 800**: the fix changes nothing but the menu's DMACTL before the launch.

**"17 worked once"** has a likely reason in v0.2.18's /TIMING.TXT. One start there has the RAM probe's verdict `odd` (line 356), and bank 3 stays off for a start like that. So RAM ended at $7FFF, the program's DMACTL write came at cycle 101, and the display showed. Which start it was is not recorded.

The cartridge's engine was not the cause: ANTIC was, at the cycle
where TheCart's program turns the display on.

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
| the menu's start (60 frames, then at once) | scan line 2, straight after the vertical blank: ANTIC's last instruction is the menu's JVB | the same |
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

**Altirra doesn't show it.** Altirra 4.40 doesn't lose the display, with the
write put on any of cycles 112 to 5, so the cause was derived from the manual's
behaviour (it names cycles 0 and 1; the write here is at 3, before the
address's cycles) and the cycles; the 800 confirmed it.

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
had last: after the menu a blank line, after RESET the vertical
blank: right both times.

## v0.2.21 and v0.2.22 (2026-12-07): more types

### v0.2.22 on the 800 and the 800XL (the user, 2026-12-12)

- **Both:** BIGRAND 104-110 and 67 and the earlier carts and BIGRANDs work. **The 800:** TheCart's Right slot 8 KB (21) too, K off.
- **Flicky (110) and sf2 (63) don't start on the 800, and can't:** both are XL/XE games (each writes PORTB, $D301, to switch the OS ROM out for the RAM under it, which a 400/800 doesn't have; sf2's authors: a 64K XL/XE).
- **The 800XL:** Flicky works; sf2 ran with its font corrupt (its fonts are mostly served by the cart, at $8800 and $9000 of the bank in sight). The cause was the
  buffer's stay: it gave the 16K buffer to the music's bank once a frame. **Perfect since v0.2.31** ([the findings](superpowers/specs/2026-12-12-sf2-800xl-findings.md)).
- BIGRAND104 has one bank, so the pattern in its screen's lower part never changes: "it is moving but the mash of test is still. 7 passes", all counts zero.
- Never tried on the 800: type 21 with K on (the third RAM card was in).

### What was built

The engine (`bc800.S`) is v0.2.20's, not one instruction changed; the new types are rows of `bigcart.h`'s table ([400-800-PORT.md](400-800-PORT.md#more-types-and-4-mb-v0221)).

| CAR | Type | An image to try | Tested by, before the hardware |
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

Bank 3's RAM is at $A000-$BFFF under such an image, cleared: $BFFC read 0 and the OS jumped to $0000. **The cart puts $FF at bank 3's $BFFC for types 21, 53 and 59** (a 400/800, bank 3 on), its second compatibility patch ([DEVELOPMENT.md](DEVELOPMENT.md)): a real 48K 800 has power-up bytes there, hardly ever 0. With K off nothing is there and nothing is patched. The simulation's OS cold start applies this check: v0.2.21's build fails it with 21 and 53, v0.2.22 passes with 21, 53 and 59. No result from the real 800.

**What a type does differently from atari800:** 67 shows bank (byte & 7) at $8000 always (atari800: $FF there until a byte with bit 3 set is written; its software writes 8-15). 63 has no read-back of the bank at $D500-$D51F. On an XL/XE 21 and 59 answer `Right slot cart: 400/800 only`.

**Not yet** (each needs an engine change, one build each): the $D5xx read-back (SIC! 54-56, Flash MegaCart 4 MB's bank, DCart 112, AST 32K 47); Blizzard 32K (60); the scrambled Atrax images (48, 49, 68; the decoded Atrax 128K, 17, runs). **Can't be done:** The!Cart 32, 64, 128 MB (62, 65, 66: bigger than the cart's flash); the RAM carts (94-103); 76-93 and 160. (The 5200's types, 4, 6, 7, 16, 19 and 20, play as 5200 games since v0.4.2.) A headerless image is told by its start block and offered in the type list since v0.3.5 ([Cart files by content](400-800-PORT.md#cart-files-by-content-v035)).
