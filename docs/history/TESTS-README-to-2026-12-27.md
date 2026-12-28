# The tests' README to 2026-12-27: what changed by version, and what was taken out

[tests/README.md](../../tests/README.md) says what each suite checks today. This page has what left it on 2026-12-28,
as it was written (links put right and one piece's indentation taken off, nothing else changed): its last section,
"What changed, by version" (lines 2341-2647), whole; then 33 shorter pieces from its other sections: results of one
day, runs and options that went with the code they tested, and lines that another document has too. "Above", "below"
and "the section" in them mean the README's, and "docs/TEST-LOG.md" the test log of then (the rows named are on
[its history page](TEST-LOG-to-2026-12-25.md)). Each piece stands under its section's name with its lines in the README
of commit `2aee84f` (`git show 2aee84f:tests/README.md`), whole lines: where one starts or ends in the middle of a
sentence, the rest of that sentence is still in the README. At the end, [a second lot](#a-second-lot-the-same-day-what-the-scripts-no-longer-do)
of 16 pieces that left later the same day, with their lines in the README of commit `183ffe9`.

What the tests are today is not here: what only these lines said of today's scripts was written into the README's
sections first (`2aee84f`).

## What changed, by version (history)

Each as it was written then, newest first; where one disagrees with a section above, the section is
right. From v0.3.22 on the sections above are kept current instead.

- **v0.3.S1** (branch `sms`): Master System games: [a section of their
  own](../../tests/README.md#the-master-systems-core-smsrun_smssh), `source=sms` in `vsim`, a `.SMS` in `video_sim.mjs`, three files more in `nestest`.
- **v0.3.25:** `Atari 2600` starts the game, no list after it: `PICK_16K` is 2, 26, 40, 15, 3, 45, 105,
  200 (the most common first), and Altirra's two "Atari 2600" cases see type 200 started. In the bus
  simulation the control `pickcar` (the CAR numbers' order expected) and the control `nostart` (now on
  `rom64`: the size's guess expected where a start block leads) fail; `nestest` as below. `video_run.sh`
  has `LIST=` for the bench's `video`.

**From v0.3.23: Game Boy and Atari 2600 games.** Their tests are a section
of their own: [The Game Boy's and the 2600's
cores](../../tests/README.md#the-game-boys-and-the-2600s-cores-coresrunsh). Their sessions on the
simulated Atari (`source=gb`, `source=a26`): at the end of
[vsim's](../../tests/README.md#the-video-player-on-a-simulated-atari-videovsimc). The menu's
part: `nestest`, at the end of [the bus simulation's](../../tests/README.md#bus-simulation-simrun_allsh)
section.

**From v0.3.19: the XIP cache fills a word a miss.** `sim/bus_sim.mjs`'s
cache model (core 0's loads through the cached window, core 1's reads
ahead) fills only the 4-byte word read, not its 8-byte line, as measured
on the user's 800XL (v0.3.18): a line's other word is a miss of its own.
With the read-ahead of v0.3.14-v0.3.18 (a word a line) `bigcart=xex` on
the XL bus has 192 misses (one a line) and fails, as the 800XL did.

**From v0.3.15: Bounty Bob as the game switches.** `sim/bus_sim.mjs`'s
cartridge script for type 18 switches by writes too (`STA $8FF6` .. `STA
$9FF9` from the game's table at $A001, each with its `RTS`: the fourth
cycle of the STA, then the RAM cycles of the stack), then reads the 4K
just switched a few cycles on; and 400 switches right after cycles that
aren't the cart's (the game's `LDA $9FF9` run from RAM at $0DF0), with
1-12 RAM cycles before most and hundreds before some, so that the fill
is at every kind of step there. v0.3.14 on the XL bus: 200 bytes wrong
(core 1's late path took the switch's sample and skipped `.L_sel`); the
400/800 bus and v0.3.15: none.

**From v0.3.14: an XEX from flash** (the RAM design's step 3).
`run_tests.sh` makes `sim/flashfs-x.img` (BIGXEX.XEX: 135,468 bytes of
BIGPAT, over the old 128K limit, its last page part of one).
`sim/bus_sim.mjs` `bigcart=xex`: the cartridge harness with the feed's
loop as core 0's code (`emulate_bank3` with `b3on`), `xex_ahead` as core
1's, core 1's reads through the cached window putting lines into the
cache model (`fill1`): OPEN_ITEM's preflight and answer (2, the size),
ACTIVATE, then the loader's pages as ReadBuffer reads them (SetSegment
from RAM, $FFFF first; each page's bytes in a burst with 13 RAM cycles
each): every byte the file's, core 0's every load a cache hit, none while
core 1's read holds the XIP port (`hitWaits`); `xexpages=N` (6), `xexall`
(all 530 pages). Controls: `xexjump` (page 2 then 7: never read ahead) and
`cachemiss` (every read a miss) fail. The XEX runs elsewhere: `rtest=xex`
and the bank 3 launches (`b3launch`) take the size from the answer and
page 0 as the file's first bytes; `engine=feed_XEX_loader` and
`emulate_bank3:1` get a list (k = k, in `atr_buf`) and base (`cart_ram`);
both keep their pages inside `cart_ram` (its length from the map: arena.h's
`ARENA_SIZE`; `boot_rom` after it), and the bank 3 feed script after a feed
write reads bank 3's RAM in the next cycle now and then (ANTIC's DMA);
XL runs answer core 1's start with `tapetest` too. `ram_only.sh`: the rule
for `xex_ahead` (GPIO, the FIFO, its SysTick, its parameters, the list and
its line). `altirra/`: `xex.bin` is the file alone (filled to whole
pages); the model answers 2 with the size at $D502-$D505 (`xex_size`), its
page register 16 bits.

**From v0.3.12: the engine's views packed, the sector list 2 bytes a
sector** (the RAM design's step 2). `test_bigcart.c`: the layout (rows of
20 words; the table 257 x 160; the engine's area to 68,928; the list over
the buffer and core 1's view alone); the views of every type built with
the list in the model's RAM where the firmware has it (`sec16`: the map
entries, `base` the window), then preloaded over it; core 1's own view
within its 40 words; Bounty Bob's 16 states' views where `bc8_view_at`
puts them (v0.3.13: packed alike, as core 1's table has them).
`sim/bus_sim.mjs`: core 1 may write the buffer and its own view, 16,384 +
160 bytes (was + 256). `ram_only.sh`: core 1 may load its Bounty Bob
table's word (`ldr r1, [r1, r3]`); the `$FF6` literal is gone.

**From v0.3.11: the menu's list entries 54 bytes, a search's folders in a
table** (the RAM design's step 1). What changed: `run_tests.sh` makes
`sim/flashfs-s.img` (ALPHA.CAR; GAMES/ with PACMAN.CAR, DISK1.ATR and the
long-named disk, there only); `sim/bus_sim.mjs` `searchtest`: SEARCH "disk"
from the root gives two results in /GAMES, DISK1.ATR first; GET_LONG_NAME
of the long one reads its whole name in /GAMES; RETURN on it with an empty
drive list mounts `/GAMES/LONGNA~1.ATR`; ADD_DRIVE of DISK1.ATR puts
`/GAMES/DISK1.ATR` in the list and its margin says `D1:`; "zzz" finds
none. `run_all.sh`: on both buses, and the control `searchtest=ctl` (the
long name expected missing, as if looked for in the root) fails.

**From v0.3.10: every type on its own line, a group under one bar**
([../docs/400-800-PORT.md](../400-800-PORT.md), "Cart files by
content", its v0.3.10 note). What changed:
- `test_bigcart.c` (`test_pick`): every row has a name, at most 36
  characters, its own CAR number last as ` (N)`, each once; for every size
  on the three machines `bigcart_lines` gives each choice's group, every
  member once, in ascending CAR numbers, nothing past the count;
  `BIGCART_LINES_MAX` 11 (64K's) and at most 16 (rows 6-21); the 13 sizes'
  lines on a 400/800 by hand (16K: 2, 26, 3, 45, 15, 40, 105; 64K: 13,
  34, 67, 8, 9, 10, 11, 28, 50, 70, 107). It prints `64 rows named ... (the
  longest 9 choices, 11 lines)`. Two breaks in a copy of `bigcart.h` each
  fail: 67's row before 13's (the order), the lines without `as` (the
  members missing).
- `sim/bus_sim.mjs`: `pickLines` (each choice's members, the table's
  order), `pickLine` (a group's first line, OPEN_ITEM's n); `pickList`
  checks the lines' count, each line's name and its `$D501` mark (1 on a
  group's line after its first). `run_all.sh`: `bigcart=rom64 pick=8`
  (Williams, the line after XEGS 64K's three); the control `pickmark`
  (every mark expected 0) fails on lines 1 and 2.
- `altirra/`: the model's picks are lines (40 bytes: the group's type, the
  name, the mark at byte 39; `run_altirra.bigcart_groups` reads `as`);
  `PICK_16K` is 2, 26, 3, 45, 15, 40, 105; the bar must cover rows 6-7
  (`bar_on`'s rows), after down row 8 alone (fire starts 3), and a new
  case, down then up then RETURN: rows 6-7 again, the guess (26) started.
  A new control, a model with no marks: the bar one row, it fails.
  From v0.3.23 `Atari 2600` is the last line (200), and three cases open its
  list from there: its five lines, then RETURN (204 started) or ESC.

**From v0.3.9 (from `video-pal`'s 9bbd037): the type list's groups and
its header** ([../docs/400-800-PORT.md](../400-800-PORT.md), "Cart
files by content", its v0.3.9 note: types that run alike share a row, the
fuller one served; `Select ROM/BIN type` on row 5). What changed:
- `test_bigcart.c` (`test_pick`): an oracle by engine settings (`serves`:
  the same size, layout, banks, power-on state and fixed bank, the
  member's trigger at the same addresses or none, and from every state the
  member can reach every trigger value 0-255 leaves both alike, but that
  the served row may switch off on a data write with D7 set) proves every
  `as` link and that none is missing (every pair it relates is in one
  group), and must not relate eight pairs (104/1, 40/2, 2/26, 75/42,
  106/22, 61/64, 69/52, 52/69); the guess for each size is a group's row;
  the candidates are the groups of the size (each at its first row, the
  refusal the group's row's); all 13 sizes' lists on a 400/800, an 800
  with a right-slot cartridge and an XL/XE by hand (16K: 26, 3, 45, 15,
  40, 105; 64K: 34, 8, 9, 10, 11, 28, 50, 70, 107); the names: a group's
  row has one, 36 characters at most (`MENU_NAME_WIDTH`), its own and each
  member's number once in its `(a, b)`, a member none; `BIGCART_PICK_MAX`
  9. It prints `the pick: 64 types' headers, 13 sizes' guesses, 54 groups'
  rows named, 27 lists of two or more on three machines (the longest 9)`.
  Ten breaks, each in a copy of `bigcart.h` compiled against the real
  test: a wrong link (45 as 3), a missing one (67 alone), the candidates
  not through `as`, not once each, the guess a member (16K: 2), a name over
  36, a member's number left out of a name, a member named,
  `BIGCART_PICK_MAX` 11: each fails. The tenth, the refusal tested on the
  member's row, changes no list (each group's row is itself a row of its
  size and comes in on its own): an equivalent change, which no test can
  see. The copies aren't kept.
- `test_remember.c`: unchanged (the record keeps the row picked).
- `sim/bus_sim.mjs`: `BC_TYPES` reads each row's `.as` (and rows with no
  name); `pickCands` lists each row as its group's row, once, the guess
  (`BC_GUESS`, by size, as before) through its group (`bcGuess`).
  `run_all.sh`: the picks other than the guess are 15 and 40 (26 is the
  guess now); the controls `pick=40 bcas=26`, `pick=26 bcas=40`;
  Remember's runs and their control pick 40; a new run, `bigcart=rom64
  resume pickrec=13` (an older record's member type: the guess, 34).
- `altirra/run_all.py`: `PICK_16K` is 26, 3, 45, 15, 40, 105; the list's
  screen must have the header `Select ROM/BIN type` in inverse on row 5
  from column 4, the names from row 6, the bar on row 6 (7 after down),
  and ` X=Boot Esc=Back` at the help line's end. Three broken ROMs (the
  header blank; the list on row 5; the old `[Pick cart type]`) each fail
  "type list down and fire start the second OS-B" for their reason.

**From v0.3.5 (branch `video-pal`): a cartridge file is what its bytes
say, and a file without a header gets a type list** (OPEN_ITEM answers 9:
[../docs/400-800-PORT.md](../400-800-PORT.md), "Cart files by
content"). What changed in the tests:
- `test_bigcart.c` (`test_pick`): the header rule on made-up headers of
  all 64 types (right; the checksum random or 0, not looked at; the file
  one byte over or under, or without its 16 bytes; each of bytes 0-6
  wrong; 16 types the cart doesn't have); the guess for each of the 13
  sizes, a type of that size, a guess for every row's size and none for
  15 other sizes; the candidates for every size on a 400/800, an 800 with
  a right-slot cartridge and an XL/XE (as many as the rows served there,
  the guess first, the rest in the table's order, each once, nothing
  written past the count, none for other sizes), and six lists by hand
  (16K with a right-slot cartridge: 3, 45, 15, 105; 64K: 13, 8, 9, 10, 11,
  67, 34, 28, 50, 70, 107; 40K with a right-slot cartridge: none); the
  refusal messages; the names (30 characters at most, plain ASCII, their
  own number last, no two alike). "Type 67 is type 13's row" ignores the
  name too. It prints `the pick: 64 types' headers, 13 sizes' guesses, 27
  lists of two or more on three machines (the longest 11), 64 names`.
- `test_remember.c`: the record's byte 15, the type picked: a round trip
  for every kind with types 0-255 in steps of 15, nonzero for a cartridge
  only, the CRC right; a record from before reads 0; Remember off writes
  0; another type is a new write, the same type none. `same_state`
  compares the type, so every round trip and version 1 record checks it
  too.
- Both checked by 21 breaks, each made in a copy of `bigcart.h` or
  `remember.c` and compiled against the real tests (the header, the
  guess, the candidates, the messages, the names; byte 15 not written, not
  read, written for every kind, an old record not 0, the type at byte 11):
  every one fails. The copies aren't kept.
- `sim/bus_sim.mjs`: the runs that open a headerless image (`famfs`
  `bigcart=rom16`, `rom32`, `rom64`, `rom128`; `cart16`, `launch16`) get
  the list first, answer 9 where it was 1 (on v0.3.5's UF2 as built,
  `bigcart=rom16` failed with `OPEN_ITEM: a cartridge, ready to start:
  data $9, want $1`), and must pick from it; with a right-slot cartridge
  a headerless 16K now gets the list 3, 45, 15, 105 where it got `Cart
  needs right slot empty`. The new runs: "the type list" under [Bus
  simulation](../../tests/README.md#bus-simulation-simrun_allsh); Altirra's under [The ATR mode
  in Altirra](../../tests/README.md#the-atr-mode-in-altirra-altirrarun_allpy).

**From v0.2.19 (branch `bigcart-all`): an XL/XE's cartridges run on the
same engine as a 400/800's** (`bc800.S`), and upstream's cartridge loops
and the XL/XE's own big-cart engines, hot sectors and counters are not in
the build. What changed in the tests:
- `xl_identity.sh` is **cut down**: it used to compare every bus loop
  upstream has (20, the cartridge loops among them); those loops are gone,
  so it now checks that the two that stay, the menu's `emulate_boot_rom`
  and the XEX feed's `feed_XEX_loader`, are instruction-identical to
  upstream's, and that the 19 cartridge loops are **not** in the build
  (one still there fails it). The disks', the video player's, the sled's
  and the reader's loops are this fork's own and were never in it.
- `test_bigcart.c`: the XL/XE engines' tests (bank arithmetic, the hot
  sectors, the table, the counters' line) are gone with what they tested;
  every type's views are now built three ways: a 400/800's, one with bank
  3's RAM, and an XL/XE's (no bank 3, no $9FFC patch: the image's own
  byte).
- `ram_only.sh`: the bank side is checked twice, `bc8_bank` (a 400/800's)
  and `bc8_bankx` (an XL/XE's), where they are in flash (`bigcart_park`
  copies this machine's one to core 1's RAM bank); the engines' control is
  `bc_leave` (the XL/XE engine it used is gone).
- `sim/bus_sim.mjs`: `bigcart=` on an **`xl` bus** runs the same two-core
  script against `cartModel` as on a 400/800 bus (core 1 rp2040js's own on
  both: see the 400/800 bus under "carts over 128K" below; the
  power-on view from the buffer, the type's switches, off and on, Bounty
  Bob's bank reads; the image's own 0 at $9FFC: no patch there; no `b3on`
  and no `delay=`: the sample point is the firmware's fixed one). The old
  XL/XE script and its options are gone: `bchot`, `bcacct`, `b3rows`,
  `bigstats`. The XL/XE bus for it: `settle=20 s5clean` (the MMU's selects
  follow the address; the address lines change together), `tads=100` and
  `140`, `xip=7`. Without `settle=` the simulation's address is a new
  random value every 10 ns for up to 120 ns, and now and then shows the
  same wrong address at two samples 36 ns apart, which the read loop (as
  the old engine) takes for a settled one: that bus is the control that
  must fail. `cart16 launch16` and `rtest=cart` have no second core on
  either bus: they check that core 0 is in the engine with RD4/RD5 right
  (the bytes are `bigcart=`'s to read). Core 1's fall is reported on both
  buses (an XL/XE's limit: 40 cycles; PHI2 is low for 70).
- `sim/run_all.sh`: the XL/XE's cartridge runs rewritten for the engine
  (every type at 100 and 140 ns), the white-box runs of upstream's
  cartridge loops removed; it was not run whole on this build.

**From v0.2.16: a 400/800's cartridges are all served
by one engine** (`bc800.S`, fed by the type descriptions in `bigcart.h`),
not by upstream's loops, and no cartridge image is loaded into `cart_ram`
there. What checks it:
- `test_bigcart.c`: every type's description against a model of the
  cartridge written apart from it (from upstream's loops), through the
  views and the switch table `bc8_build` makes; with and without a
  header, with and without bank 3's RAM; the $9FFC patch; a control (a
  wrong rule must fail).
- `sim/bus_sim.mjs`: `bigcart=<type>` runs the engine's two cores against
  `cartModel` (the same model in JavaScript). `famfs` with
  `fs=flashfs-fam.img` (made by `run_tests.sh`: a CAR of each type up to
  128K and of the new larger ones (v0.2.21: 21, 53, 59, 67, 69, 70,
  104-111 too; the directory's index is by sorted name), and files without a header:
  `bigcart=rom16`, `rom32`, `rom64`, `rom128`); `b3on` sets bank 3 on for
  the launch (the RAM read and written under the cartridge and while it
  is off); `bcimg=` with `bcrun=` and `bcmax=` runs a `BIGRAND` image's
  own program for any type. The old option `buf16` is gone: there is one
  build. A cartridge started any other way on a 400/800 bus (`rtest=cart`)
  has no second core in the simulation: that run checks that core 0 is at
  the engine's start with the right file's view.
- `bus_sim.mjs`, from v0.2.18: `oscold` plays the 400/800 OS's cold start
  on the cartridge's side cycle for cycle after ACTIVATE (the RAM-or-ROM
  test of $BFFC, the RAM sizing at its real time, $9FFC, the init
  vector, a copy loop run from the cartridge), `c1delay=<us>` makes the
  second core take that long to start (a real one's reset and start are
  not instant; since core 1 is rp2040js's own, it is held that long at
  its entry), `launchprobe launchby=<cycles>` reports when $BFFC is
  first answered right after ACTIVATE. On a 400/800 bus without
  `bigcart=` the second core's start sequence is answered, and no core
  runs.
- `bus_sim.mjs`, from v0.2.20: `ref4=r|w` (with `oscold b3on`) puts a cycle of
  ANTIC's at $8000-$9FFF, a read or one with R/W low, before each cycle of
  the cold start's copy loop in turn: bank 3's RAM answers or takes it, and
  every read of the cartridge after it is still right.
- `altirra/launchdl.py`, from v0.2.20: a cartridge's start from the real menu
  ROM on an 800 (OS rev. B), with bank 3 under it and without: the menu
  must turn ANTIC's display list DMA off itself in scan lines 8-23 before
  the cold start (so that ANTIC repeats a blank line and not the menu's JVB
  as a jump: [../docs/cart-survey.md](../cart-survey.md), "v0.2.20"),
  and the cartridge's display list must run; it reports the scan line and
  cycle of the cartridge's write to DMACTL. `--car` takes an image of
  yours (TheCart's test images: cycle 3 with bank 3, 101 without). It
  fails on v0.2.18's menu ROM. Altirra doesn't show the lost display
  itself.
- `ram_only.sh`: the rules for the two loops' loads and stores, with the
  switch table, the views' flags and Bounty Bob's copy.
- `mkbigtest.py --rand`: `BIGRAND<type>.CAR` for 35 types (the seven over
  128K, and Williams, Express, Diamond, SpartaDOS X, XEGS and switchable
  XEGS 32K-1 MB, MegaCart 32K-128K, Atarimax 128K, Atrax, Turbosoft,
  SIC!). Not for OSS, Bounty Bob, Microcalc, Phoenix, Blizzard and the
  images without banks: the test's banks are 8K or 16K, switched to a
  number.
- (v0.2.16 to v0.2.18: `xl_identity.sh` unchanged, the XL/XE's cartridge
  loops upstream's; from v0.2.19 see above.)

**The merge of 2026-12-01** (`merge-all`). What the merge changed in the tests: the diagnostics are on **row 5**
(the ten-disk menu's list starts on row 6), so where this file says row 6
for them, `merge-all` has row 5. On `menu-48k` bank 3's line there is gone
(its mark, "K=48K" in the logo's top line, and the RAM line's tail are
checked instead) and **the list starts on row 5, 17 rows a page**: `?`
draws over its first row, "[Search results]" is on row 4 in the credit's
place, and the list run pages at 17 (`LIST_ROW` 5); the formats' flash image
is **`flashfs-f.img`** (`flashfs-t.img` is the text reader's); `drivetest`
expects a mounted disk's entry to be small (an open file has no sector
buffer: `FF_FS_TINY`); `tapetest` reads the list's tag at $D526; and
`check_private.py` must be run with the git that made the checkout (under
WSL `run_tests.sh` skips it for a Windows worktree).

## The pieces from the other sections

### Tests, lines 24-25

A part marked "(branch `name`)" came from that branch; all of them are merged but `xl-robot` (given up). What
changed in the tests from version to version: [at the end](#what-changed-by-version-history).

### Unit tests: `run_tests.sh`, lines 256-278

**(Branch `bigcart1`.)** And of `bigcart.h` (`test_bigcart.c`): carts over 128K, phase 1; and the 400/800's table (`bc800.S`'s lookup: a row for each 8K in cart order, every byte of every type found through it, none from RAM, word 17 of every row 0: a ROM's)
(the design: `docs/superpowers/specs/2026-11-29-bigcart1-design.md`, on branch `bigcart1`).
The cart types (CAR 42: Atarimax 1 MB old, starts in bank $7F; 75: new,
bank 0; 30, 31, 32, 64: MegaCart 256K, 512K, 1 MB, 2 MB; 61: MegaMax 2 MB,
switched by address as the Atarimax; nothing else is one) and `cart_ram`'s
layout (up to 1 MB as it was, 239 hot sectors; over 1 MB a table of 4097
entries and 223, banks 0-5 and 15,856 bytes of 6);
each bank's base; what an access to $D5xx does (Atarimax: any access, by
its address, A7 for off; MegaCart: only a write, by its data, D7 for off;
the bank kept while off); the hot sectors (each once, the start bank's
first and all of them, then from the image's start, exactly the room, the
two functions that give them agreeing; with `cart_ram`'s 239: type 42 has
bank $7F, banks 0-12 and 7152 bytes of 13, type 75 banks 0-13 and 7664
bytes of 14, type 30 banks 0-6 and 7664 bytes of 7); the table: a made-up
image in a file with and without a header, its sectors scattered over a
made-up flash, the hot ones copied to RAM, and every byte of every bank
found through `tab[q >> 9] + q` (the start bank's never from flash; a
table entry one sector off shows as wrong bytes); the preflight's sums
(the same in one piece or many, one wrong bit changes the first, two
bytes that changed places only the second); and the counters' line for
the menu (`Big42 m7 s1 l2 t3 r12 b5021`: missed, stale, late, tight,
retried (bytes driven after their read was started again), $D5xx accesses; nothing without the magic; five digits each and
40 characters at most, the worst counters first).

### Unit tests: `run_tests.sh`, lines 362-364

marker. Broken by hand (2026-12-19, not in a script): the sign-in page's +7
not WAIT, the fade's last record with the marker, AUDC2-4 in the line's own
record: each fails. The stream at

### Unit tests: `run_tests.sh`, lines 389-398

and `test_a8vupgrade.py`, a version 1 file rewritten as version 2
(standard library only; the converter's other tests need numpy and OpenCV,
see [its README](../../tools/a8video/README.md)). **(Branch `video-tools`.)**
The converter's tests also cover `--smooth` and `--grey` (hi-res grey, mode 2), and
`tools/a8video/tests/test_mksample.py` makes a short run of `mksample.py`
(the demo clip, drawn and synthesized in code); the converter scripts
(`convert.ps1`, `convert.sh`, `convert.bat`) set up a Python environment
and call `a8video.py`; `test_convert.py` runs copies of them beside a
stand-in `a8video.py` and checks what reaches it (skipped, saying so,
without bash or Windows PowerShell).

### The video player on a simulated Atari: `video/vsim.c`, lines 490-495

field a line early: kept, 16 of 65,536 for 16 fields). Broken on purpose
by hand (2026-12-18, not in a script): a player that took the first
VCOUNT not 130 (NTSC's 131 on line 261's cycle 111 read as PAL) fails on
16 of the 114 NTSC starts and passes from the usual one; with the 131
taken out of vsim's VCOUNT it passes all 228, so the model of it is what
catches it.

### The video player on a simulated Atari: `video/vsim.c`, lines 515-521

ends the video into the menu: a FAIL, said so). Broken by hand (2026-12-19,
not in a script: `vplayer.h` copies with the RAM image patched one way
each): gone's mute stored to RAM, the hand-back left out (COLDSV at once),
gone's jump through the cart's window, the hand-back's `$D5DF` data 0
(OPEN_ITEM) and an AUDC1 write after the mute: each fails for its own reason
(never muted; the cold start with the menu not served; PC out of the RAM
player; a menu command not the harmless one; POKEY written after the mute).

### The video player on the real firmware: `sim/video_sim.mjs`, lines 597-599

and 3 cycles after the write, none 2 after: in an 8-field NTSC run 3,456
after 2,360 WSYNC writes, in a 9-field PAL run 3,840 after 3,122; as after
v0.3's VID_CLOCK writes, which played on real NTSC machines with them). `loops=N`: the

### The video player on the real firmware: `sim/video_sim.mjs`, lines 649-653

and the menu's ROM be served at `$A000`. On the 800 (2026-12-19, 60 ms at
frame 12 line 150): 4 AUDC writes, the mute 1.1 lines after the button, two
hand-back writes (the first ends the sled), COLDSV 4.8 fields after the
reboot, the menu's CARTCS 415 ms later; on the 800XL the same, CARTCS 1,282
ms after COLDSV (its OS's cold start).

### The video player on the real firmware: `sim/video_sim.mjs`, lines 677-682

button's to end); before the fault every check as in any run. v0.0.1 as
first built left them driven (the cart's handler): contention in 358,334
checks of 119,464 cycles; now 136 ns (148 until v0.0.22, which tested the core first), then none (rp2040js's count: it
models no flash cache, so a fetch from flash costs what one from RAM does;
the path from the RAM vector table to the release, `isr_hardfault` and
`hardfault_report`, is RAM code, since md5 80abe109). `video_run.sh` runs

### The video player on the real firmware: `sim/video_sim.mjs`, lines 728-730

the first VID_QUIT, the menu back within 6 fields of the miss). v0.0.1 as first built (md5 5b9f0bcd) failed it: the emulator waited
for ever for room in the ring, the 6502 for the menu (vsim's `quit=FRAME`
shows the same on the host). `video_run.sh` plays it on a 400/800 and an

### The video player on the real firmware: `sim/video_sim.mjs`, lines 736-741

firmware's RAM before core 1 shows it: not the host's picture). v0.0.1
as first handed over (2026-12-20, md5 a77111dd; 80abe109 moves only
`isr_hardfault` into RAM) with Pac-Man (16K program) on
both buses: PASS, 45 fields, no underruns, under a minute a run; its 44
timed frames busy 9,595 us on average, 5,108 to 14,589 by rp2040js's
count (Galaga, 32K, `NES_ROM2`, on a 400/800: 9,659, 4,968 to 14,871).

### The bench: `bench.py`, lines 952-958

  From the morning of 2026-12-12 an Altirra there waited 65-70 s before its
  debugger started (two ~30 s waits in its input and game controller
  start-up, with no CPU), where a case had taken 11 s: the machine's, not
  Altirra's own; with it the suite takes ~40 min at 6 wide. **The cause** (2026-12-23): USB devices that
  no longer answer a request for their name; Altirra asks each at its start (DirectInput), 5 s a
  device. The two hubs plugged in again: 519 s for v0.3.25's 200 cases. Look there first if cases time out
  with nothing on the screen.

### Bus simulation: `sim/run_all.sh`, lines 1121-1125

- the cartridge loops (standard 8K, XEGS, Atarimax, MegaCart, XEX loader),
  white box: `cart_ram` is filled with a pattern and the CPU is pointed at
  the loop (from v0.0.7 the loop's set is copied into its slot from its
  load address first, as the command that picks its state would:
  `memmap_custom.ld`'s RAM code by state)

### Bus simulation: `sim/run_all.sh`, line 1174

- (the video player: vsim's `key=fire2` is port 2's fire, TRIG1, from v0.2.13)

### Bus simulation: `sim/run_all.sh`, lines 1338-1366

  - the preflight must read exactly the image's bytes that aren't kept in
    RAM at divider 2 (139,792 of 256K; 926,720 of 1 MB), four times
    (`BIGCART_PREFLIGHT_PASSES`), with no flash code
    running meanwhile and the SSI enabled and disabled only with interrupts
    off, and leave the SSI as it was;
  - on an XL/XE bus OPEN_ITEM then answers 1 and ACTIVATE starts the
    engine: divider 2 and RX delay 2 from then on, never a flash read at
    another divider, never flash code. The script is the cartridge's user:
    the start bank's vectors and bytes (type 42 from bank $7F, 75 and 30
    from bank 0), then a tour of banks kept in RAM and banks read from
    flash, each with a read in the cycle right after the switch, random
    reads (the MegaCart's both halves), reads back to back over a file
    sector's end (and from $9FFF on to $A000), a write to the cart's
    addresses (never driven), the same bank set again and two switches in
    a row; a MegaCart read of $D5xx (nothing changes); the cart off (its
    addresses never driven, though the script's S5 goes low as a 400/800's
    would) and on again; an address that changes while a byte from RAM is
    driven (the new byte must be there in time); and five stale reads: the
    address leaves the cartridge while a flash byte is being read, nothing
    may be driven, and `bigcart_stats` in the Pico's RAM must then say
    exactly 5 stale reads, the script's number of bank switches, and no
    missed or late byte;
  - `bcacct`, on a bus far too late for flash bytes (`tads=260`): the
    reads are wrong, and the run passes if the counters account for every
    cycle whose byte was wrong or not there in time (missed + stale, less
    the script's five, + late + tight: 243 of 243 cycles for the MegaCart,
    218 of 218 for the Atarimax). The control `bcacct=nomiss`, the same
    without "missed", must fail (15 of 243): a byte that comes after PHI2
    has fallen passes the stale check and was counted nowhere before;

### Bus simulation: `sim/run_all.sh`, lines 1413-1421

  - `b3rows` (a type with 16K banks): the read loop's RAM path, which no
    cart over 128K has in this build: the simulation makes one bank's row
    of $8000-$9FFF RAM's (its 17 words and word 17 an 8K of `cart_ram`'s
    address). That bank must then have RAM there beside its ROM at $A000: read
    through the same lookup, written with the 6502's byte (back to back,
    INC's two writes to one place, over a row word's end), never driven
    in a write; a write to the ROM stores nothing, the other banks keep
    their ROM, the RAM keeps its bytes over bank switches; the report has
    the RAM reads' leads from the cycle's start;

### Bus simulation: `sim/run_all.sh`, lines 1434-1437

three passes); `bcmax=N` stops after N cycles. Run by hand, not in a
suite: BIGRAND30, 31, 32, 64 and 75 at 140 and 180 ns on both builds,
3 passes each so far, of the 10 wanted (2026-12-02,
[docs/TEST-LOG.md](TEST-LOG-to-2026-12-25.md)).

### Bus simulation: `sim/run_all.sh`, lines 1439-1445

  The types on `bc_run_16k` (31, 32, 64 by the byte written, with 5, 6 and
  7 bank bits and the unused bits of the byte set at random; 61 by the
  address of a read or a write) run the same script: 31, 32, 64 and 61 on
  the engine bus, 61 also at `tads=140`; controls at `tads=180` (31, 61);
  the hot banks on the garbage bus (31); the counters' accounting at
  `tads=260` (64) and its control (61). A 2 MB run takes some minutes: its
  preflight is four passes of 1.98 million flash reads.

### Bus simulation: `sim/run_all.sh`, lines 1453-1458

  and `tads=140`, the latest that passes. Two controls must fail, with
  flash bytes late: `tads=180`, and the simulation's usual bus, where
  address and selects are garbage from 20 ns to `tads`; on that bus only
  the banks kept in RAM are asked for (`bchot`, at `tads=140`), and pass.
  So what these runs show is the engine's logic, and that a flash byte
  needs the select early: not that an 800XL's is early enough.

### Bus simulation: `sim/run_all.sh`, lines 1464-1468

  mapped), so an image with such sectors needs them mapped. Done by hand
  on 2026-11-29 with three of the user's images (Prince of Persia as
  MegaCart 256K and as Atarimax 1 MB, WUDSN's Atarimax unit test): the
  same script, every byte right; not in `run_all.sh`, the images aren't
  ours to commit

### Bus simulation: `sim/run_all.sh`, lines 1469-1473

- (branch `bigcart1`) the engine's counters on the menu's row 6 (`scan bigstats` on an XL/XE
  bus): placed in `bigcart_stats` before the firmware starts, they must be
  the bus timing scan's map after the cart's button (`Big42 s1 r22 l3 t4
  b55` as first built; now `Big42 m6 s1 l3 t4 r22 b55`), and after a power-on the map must be the usual `XL/XE: PHI2
  timing, no scan`

### Bus simulation: `sim/run_all.sh`, line 1529

(`bchot`, `bcacct`, `bigstats`, `b3rows` and `buf16`, described above as they were, went with the XL/XE's own engines in v0.2.19.)

### On USB: `sim/usb_sim.mjs` (in `sim/run_all.sh`), lines 1579-1582

bad blocks in 3 passes`). Until the merge of `bank3` and `bigcart1` it also
ran `M`, the flash read measurement (big carts phase 0), in 18 runs with
their controls: the measurement was removed then for RAM, and `cmd=M` is
refused now. What it can't show: anything about the real flash chip or

### On USB: `sim/usb_sim.mjs` (in `sim/run_all.sh`), lines 1601-1605

nothing driven, core 0 ending in `hardfault_report`. On the real
cart `T` can hang at step `b`, with interrupts off: the line before it
says so (`... the XIP waits for ever with 8-bit frames: unplug it`). Eject
the drive first, as for `B`: the drive's sector map is written by a 250 ms
alarm after the last write (`msc_disk.c`).

### Test cartridges over 128K: `mkbigtest.py` (branch `bigcart1`), lines 1702-1726

bus simulation has no GTIA and no interrupts: not there. In it, `bcrun=` on an
XL/XE has the MMU: S4 and S5 go low only while RD4 or RD5 is high, the
RAM under a cartridge that is off is the 6502's, and the report says
where in the cycle RD4/RD5 change; `anticcart` makes ANTIC's fetches a
screen that is all the cartridge's (display list, rows, character set,
players, both 8Ks in turn), `anticads=ns` gives ANTIC's cycles their
address that long after PHI2's fall (v0.2.22, BIGRAND63, `anticcart`:
right at 140 and 180 ns, bytes late at 220). `noref` leaves
ANTIC's refresh cycles out (the 6502 has them: a machine where they are
no free cycles for the cart's buffer), `anticfrom=N` shows no screen in the
first N frames (the time a new bank's fill may take). `mkbigtest.py --vbi
8:e7::e0:2` is sf2's text screen as its code has it: the screen's bank
($E0) is not the power-on one, the music's ($E7) is away once a frame, and
the wait leaves 1 cycle in 19 that isn't the cart's (sf2: `CMP $01 / BEQ`
at $B84B, 1 in 6, but 144 of its 240 display lines are held by WSYNC in
the bank's DLI code). `--vbi 8:e7::e0:2:e1:2`
changes the screen's bank ($E0, $E1) every 2 frames (`:1`: every frame):
sf2's menu clicked fast, its animations: the new bank has to be in the
cart's buffer before the next screen. The simulation has the RP2040's XIP
cache for the read loop's bytes (the views' words in the cached window):
16 KB, 2 ways, 8-byte lines; a hit as from RAM, a miss the uncached
read's time and 3 cycles; `cachemiss` makes every such read a miss (the
worst case), `warm=N` counts what ANTIC reads wrong or late in the first
N frames and fails on none of it (the frames in which the cache gets a
screen's bytes).

### Test cartridges over 128K: `mkbigtest.py` (branch `bigcart1`), lines 1728-1734

Checked by hand on 2026-11-30, not in a suite (Altirra with its own
cartridge emulation is not part of `run_all.py`, which models our cart):
every type in Altirra 4.40 on a 64K 800XL ran its passes with all three
error counts 0, and the spoilt image counted one error a pass at bank $1B,
$9234; and each image through the firmware's engines in the bus simulation
(`bus_sim.mjs bigcart=T bcimg=build/bigtest/BIGTESTT.CAR fs=` an image
made by `mkflashfs` from that CAR): every byte right.

### RAM-only check: `ram_only.sh`, lines 1752-1763

WSL/Linux, after `./build.sh`. The big carts' code changes the SSI's setup
and reads flash at clk_sys/2 from RAM; a call or a literal into flash there
would hang the Pico or run garbage (USB `F` once did, docs/TEST-LOG.md,
`370fd65`). In the build's disassembly every `bc_*` function in RAM, and
the 7 that must be there, may call only RAM (`bl`, and not through a linker
veneer, which may jump on to flash), call through a register only in
`bc_leave` (the boot ROM and boot2's RAM copy), and hold no flash address
but the uncached window's base: `bc_ssi`, `bc_leave` and `bc_preflight` for
the check before a big cart starts, `bc_enter` and the engines `bc_run_s5`,
`bc_run_s4s5` and `bc_run_16k` (assembly: their local labels aren't
symbols, so each is one body in the disassembly) while it runs. The
control: `bigcart_load`, flash code, must fail the same check.

### RAM-only check: `ram_only.sh`, lines 1777-1783

them read, the buffer and its own row written). Their control: the XL/XE
engine `bc_run_16k`, which counts through a literal's pointer, must fail
both. (The bus
simulation checks the same while the engine runs: above.) (Until the
merge of `bank3` and `bigcart1` the flash read measurement's 14 `fm_*`
functions were checked too, with `fm_sweep_line` as the control: removed
then, for RAM.)

### Flash file system images: `mkflashfs.c`, lines 1822-1825

The emulator is instruction-accurate, not cycle-exact, and doesn't model the
analogue side (bus capacitance, buffer delays beyond the fixed setup
allowance), so a pass here is evidence, not proof: the real test is an
Atari 400 or 800.

### The timed code against the cart's: `engine_identity.py`, lines 1848-1855

From v0.0.7 the RAM code is in sets that share a slot's addresses
(`memmap_custom.ld`), and objdump names a place after the nearest symbol
below it, maybe another set's: a branch target, an `ldr`'s word or a literal
inside a function of the section being read is named from that section's
functions, and a function's body ends at its `nm` size (the fill before a
set's linker stubs is not its code). On builds without sets that names the
same places as before: v0.0.6 against v0.3.19 prints A3's lines exactly.
`ram_only.sh` checks the engine's branches by address for the same reason.

### The ATR mode in Altirra: `altirra/run_all.py`, lines 1932-1934

  (rows as on branch `menu-disks`; on `main` the map is on row 6, the
  list's header on row 5, the switch line on row 22 and the help line on
  row 23)

### The ATR mode in Altirra: `altirra/run_all.py`, lines 1966-1968

  the help line, `Ret=Run < >=Drive B=Back X=Boot Esc=Find`, in inverse
  (as on branch `menu-disks`; on `main` the switch line is row 22 and the
  help line row 23, `Ret=Run </>=Drive B=Back X=Boot Esc=Find`);

### The ATR mode in Altirra: `altirra/run_all.py`, lines 2322-2327

reads are saved as `.trace` for `atx_replay` (above). 2026-11-29, the
user's `Necromancer.atx`: 147 sector reads, one of them the CRC error,
identical to Altirra's 810 on both machines; RAM 0.19% and 0.20% apart
(the title's animation); the title on screen; without the timing the
loader jams (a KIL at $09B6, its "copy" branch). Replayed through `atx.c`:
all 147 the same.

## A second lot, the same day: what the scripts no longer do

Read against the scripts once more, the README still had three kinds of lines that tell of an older state: how
a branch differed from `main` before it was merged ("on `main` ...": `main` has all of it since); runs that went
with the code they tested (`cardreads` on a cartridge's own loop, the bank 3 loop's modes `:2` and `:3`, a right
slot cartridge that the verdict couldn't tell from an empty bank); and the menu's rows as Altirra's cases checked
them before the banner (2026-12-06) and before the list began on row 5. The README says today's in their place.
Here they are as they were written, whole lines, each piece under its section's name with its lines in the
README of commit `183ffe9` (`git show 183ffe9:tests/README.md`), not `2aee84f`'s as above; where a piece starts
or ends in the middle of a sentence, the rest of it is in that commit's README. The bus simulation's pieces
stand without their four spaces of indentation, which would make them code here.

### Unit tests: `run_tests.sh`, lines 66-68

printer (as on branch `menu-disks`, where the list has ten disks and D1:
alone changes its disk; on `main` four drives, the whole list rotating at
a swap): which device is which drive for 1-4 disks, and for 5-10 (four

### Unit tests: `run_tests.sh`, lines 115-116

block and refused commands (on `main` all printing goes to one file,
`/PRINTER.TXT`, appended); **(branch `printer-reader`)** the print files (`/PRINTER/TEXTFILEnnnn.TXT`,

### Unit tests: `run_tests.sh`, lines 167-168

characters (branch `menu-disks`; 31 on `main`, with four drives and the
margin at $D522) (longer ones shortened in the middle, the extension kept; 31

### Unit tests: `run_tests.sh`, line 175

sectors: its bytes and CRC (version 2, branch `menu-disks`: 2836 bytes, ten paths; `main` writes version 1), every kind

### Bus simulation: `sim/run_all.sh`, lines 992-999

ramprobe=`), where `w16` in the line means the probe's writes were
latched right at the sample point the scan chose. Each write comes
after the read of its address that `STA (zp),Y` makes (`nodummy`
leaves those out: the verdict must then be "odd"; `hidew` keeps the
RD4 pass's writes off the cart's pins: not "free"); `ramprobe=rom` is
a 32K machine with a right slot cartridge, which the verdict can't
tell from an empty bank ("free"), and K on it is **the contention
control**: the cart then drives reads the ROM answers and the run must

### Bus simulation: `sim/run_all.sh`, lines 1010-1011

32K cartridge loop and the bank 3 loop, which serve them, must fail,
the 8K loop passes;

### Bus simulation: `sim/run_all.sh`, lines 1017-1019

reads, an 8K cartridge's ROM at $A000 (`:2`), Williams' bank register
with the cartridge switched off and on again (`:3`; the cartridge's
own loop and the 8K mode fail its script), the XEX feed's pages, the

### Bus simulation: `sim/run_all.sh`, lines 1032-1034

after a second bus timing scan (`rescan`; on `bank3` K was refused
there); with the switch off, or on a 48K, 24K or 16K machine, with a
right slot cartridge, at a point over 57 (`late=58`) or after a failed

### Bus simulation: `sim/run_all.sh`, line 1111

  and what goes left of it (GET_DIR_ENTRY's $D528; $D522 on `main`), the whole name

### The bus timing scan after RESET, lines 1481-1482

In `sim/run_all.sh` on branches `scan-drift` and `reader-scan-drift`
(finding 11): `scan rescans=N` presses RESET in the menu N times after the

### The bus timing scan after RESET, line 1488

and must fail (`main`'s firmware chooses 56, 62, 66, 68 and misreads at 68).

### The ATR mode in Altirra: `altirra/run_all.py`, lines 1693-1696

  no RAM). From `menu-48k` the line is on row 5 with, on a 32K 800, the
  start-up self-test's tail (` t16/16`; a 32K case whose self-test fails,
  the model's RAM taking no writes: ` t0/16`), and row 0 has bank 3's mark:
  "K=48K" in inverse on a 32K 800, normal after the failed self-test, none

### The ATR mode in Altirra: `altirra/run_all.py`, lines 1703-1704

  After K, row 0's mark (inverse on, normal off, none where refused) and
  row 5 blank are checked. With the firmware's `BANK3_AUTO` (`run_altirra.BANK3_AUTO`, on

### The ATR mode in Altirra: `altirra/run_all.py`, lines 1728-1741

  and `?` hides them again (how to read them:
  [../docs/400-800-PORT.md](../400-800-PORT.md#reading-the-diagnostics)).
  The run has a copy of the ROM with a banner where the firmware writes
  its own (the 22 characters before "Electrotrains 2023" in the ROM), and
  the model's menu answers the bus timing scan with a map at $D560, blanks
  the banner at the first command (the firmware changes it with every
  command) and has a file name long enough for its whole form to go over
  the map in the window. The screen is saved before `?`, after it and
  after a second `?`: row 4 must have " Fu 9000 M.Grimm 2026 " in
  inverse and the credit, and row 5 nothing; then the banner as the ROM had it at the menu's
  start, and the scan's map on row 5; then as at first. The logo, the
  list (rows 6-21: the file's name on row 6), the help line (row 22) and the switch line (row 23)
  must not change, and RETURN must then boot the disk;
- (branch `menu-disks`) the list ("menu list 16 rows ten disks", on an 800; the model's directory

### The ATR mode in Altirra: `altirra/run_all.py`, lines 1746-1754

  rows 6-15, the names from column 4, the long one in columns 4-39), `>` on
  an eleventh (not taken); down to the page's sixteenth row (21), on to the
  second page (entries 17-20 on rows 6-9, the rest blank), to its end, and
  back up to the first page with the highlight on row 21; `<` (the tenth
  disk's tag goes); `?` (the scan's map on row 5, the list as it was) and
  `?` again; ESC, a letter and RETURN: the search box on rows 8-10, then
  the search's list with "[Search results]" in inverse on row 5 and no rest
  of the box; `?` there (the map, then the search line again); B: the
  directory, row 5 blank. Then the page keys: `*` (the second page, the

### The ATR mode in Altirra: `altirra/run_all.py`, lines 1759-1771

  In each screen rows 0-4, 22 and 23 must be the
  logo, the title, the help line and the switch line, and the cursor must
  be four scan lines of players 0-3 and missile 0 on the highlighted row
  and nothing else. The model's menu must have had 11 ADD_DRIVE, 1
  REMOVE_DRIVE and 1 SEARCH. **Its control:** the same with a copy of the
  ROM that reads the tags from $D522, where they were: it must fail. (That
  the bar reaches column 37 on the screen was looked at once in a picture:
  the missile's position and width are write-only registers.);
- the menu's fixed rows, in every run that saves a screen
  (`run_altirra.fixed_rows`): row 0 is the logo's first line and nothing
  else, row 23 the switch line, ` Option=BASIC   P=PRINTER   R=REMEMBER  `,
  with exactly the words of the switches that are on in inverse, row 22
  the help line, `Ret=Run < >=Drive B=Back X=Boot Esc=Find`, in inverse;
