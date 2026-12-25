# Hand-off: where A8PicoCart Fu 9000 stands

**Start a session here.** One page, kept current: what was true once goes to
[history/](history/README.md). Last updated 2026-12-24.

| | |
|---|---|
| Work folder and branch | `source\A8PicoCart\A8PicoCart-400-800`, branch **`cartclock`** (checked out; its work tree clean): `fu9000` and the cartridge engine redone. It goes back into `fu9000` when the 800 has passed it. `fu9000` = the local `main` = `e64182a`, some 380 commits ahead of GitHub's `main`; **nothing is pushed** |
| To try next | **v0.4** (firmware commit `5374042`, md5 `e487c1ae`, `firmware/a8_pico_cart-v0.4-e487c1ae.uf2`): v0.3.36 under its release name, on both of the user's test carts since 2026-12-25 (by `flash.bat`, 255 files the same on each); a short check on both machines, then the push with the user's OK. run_tests and Altirra (210 of 210, on this PC; on hal9000 Altirra hangs at its start now and then) clean. Before it **v0.3.36** (commit `2fbb64c`, md5 `3b869bda`, `build/a8_pico_cart-v0.3.36.uf2`), on cart 3 and on one of carts 1 and 2 (by `firmware\flash.ps1`) since 2026-12-25 (their yes both times; 12 Altirra cases still to be run again: they timed out on hal9000 before the first command). **The user, first tries on the 800XL: Mr. Robot 3 starts of 3, Summer Games works once; BIGRAND108 running; later the same day: "everything is working"; BIGRAND108 "over $50 passes" on the 800 and $A0 on the 800XL, no errors**: Mr. Robot's black screen, SPACE and S in the console games. Before it **v0.3.35** (commit `259fb3e`, md5 `b2c48b01`, `build/a8_pico_cart-v0.3.35.uf2`), on cart 3 since 2026-12-25 03:17: v0.3.34 and Mr. Robot's fix, all suites clean. Before it v0.3.34, branch `cartclock`, commit `bb613f0`, md5 `4f7e74bb` (`build/a8_pico_cart-v0.3.34.uf2`): v0.3.32 with the drive safe against a power cut, the unused blocks off and tapes in two parts; 536 simulations, 0 unexpected ([TEST-LOG.md](TEST-LOG.md)). On cart 3 since 2026-12-25: **on the 800 it starts, two-part tapes load for the first time (NECROMANCER, the diag suite's 8K RAM check), Boulder Dash plays**, but its dug tunnels' lines are the game's bonus-life effect (settled); the user thinks of this build as a release candidate (2026-12-25); to do: power cuts, Bounty Bob, Pac-Man, the 800XL; Fable's review of the last four tape commits: nothing critical or important. **Never flash v0.3.30 or v0.3.31: no cartridge would start on them** |
| Newest build on `fu9000` | **v0.3.29**, commit `14e2f6b`, UF2 md5 `e60c7d1c`: v0.3.28 (the flash's clock pin at 4 mA, slow edges) with the branch `zoom` merged in: Master System games and the aspect view. State: [TEST-LOG.md](TEST-LOG.md) |
| On the carts | **v0.3.35 on cart 3** (2026-12-25); **v0.3.32 on carts 1 and 2** since 2026-12-24, their yes each time ([The carts](#the-carts)); a folder `1 TEST` at the top: BIGRAND108, Boulder Dash, Bounty Bob, Pac-Man |
| Last builds the user tried | **v0.3.32 on the 800 (2026-12-24, late evening): BIGRAND108 about an hour, PASS $1D5, no errors; on the 800XL about 15 minutes, no errors.** Before it: v0.3.29 on the 800 (2026-12-24): `Z` works; a Master System game 8,236 fields, 0 underruns; BIGRAND108 a BAD SUM. Then the released v0.3: a BAD SUM, a crash ([Open](#open)) |
| Released | v0.3 (2026-12-13), the only UF2 in `firmware/`. The next release is v0.4 |

## Settled: read before any talk of clocks

- **The crashes are in the cartridges.** They come first, before anything else on this page.
- **The clock, decided 2026-12-24, not to be reopened:** a cartridge runs with the flash at 107 MHz (rated 108) and the core at 214.3. That is the
  minimum unless the read loop loses cycles. 125 and 250 MHz are overclocking and are on their way out. Too slow means fewer cycles, never a faster clock.
- **The simulation can't show the crash if it is power** (the user): it knows timing, not voltage or noise. A pass there is never evidence that the
  crash is cured; only the 800 is.
- **The power question, the user's go-ahead 2026-12-24**, [design](superpowers/specs/2026-12-24-power-design.md): the 15 blocks no Atari mode uses are off
  from v0.3.33 on (any reset puts them on). The low-voltage test: once BIGRAND108 has run clean on the 800, the same build with the core at 1.10 V
  for an hour; clean there, the core's supply is ruled out. On the desk, cart 1 at 214/107 ([measured](measurements/2026-12-24-margin-214.txt)): under the hard load clean
  at 1.15 V for 30 minutes, hung within 10 minutes at 1.10, a core stops at once at 1.05: less than 50 mV of room; the old 250/125 loses flash reads at 1.15 V and hangs at 1.10 on the same cart. The 3.3 V rail the firmware can't lower: the regulator's marking first.
- **One clock, never switched**, is the user's wish: branch `oneclock`, [its design](superpowers/specs/2026-12-24-one-clock-design.md), work in progress.
- **A cart is plugged in and hung, the user is away:** no flash, no looking for it, no asking.

## The next session's work

The user's words, 2026-12-24, for the session after this hand-off. No cart and no user needed:

1. **The review by Fable: done 2026-12-24**, the whole firmware and the known issues; six reports in `.superpowers/review-2026-12-24/` (git-ignored). Cured in
   v0.3.32: the lookup's 24-bit adder, the buffer's late flash read. **What is left, in this order**, each checked against the code before it is changed:
   1. **The drive's map: done in v0.3.33**, [design](superpowers/specs/2026-12-24-drive-power-cut-design.md) (reviewed; `drivesafe` merged). Up to v0.3.32 a power cut in the
      menu's first second, a disk's write, 2 s after a print or during a copy can lose every file. To see on a cart: a copy, an eject, a start after a cut.
   2. **The power question** ([Settled](#settled-read-before-any-talk-of-clocks)): the code is done, for v0.3.33; the low-voltage test waits for the 800.
   3. Tapes in two parts from flash, then the game saves (both under [Open](#open)).
   4. Small ones, checked by the reviewers only: Bruce Lee (CHKSUM one too low after the trap: report 3, I4); a console game's start runs the cartridge's flash
      check for nothing, 1.3 s a MB (report 4, I1); Klax's line and SMS 78BBB2EC (cures tried on the PC: report 4); RESET inside an XEX (2 bytes: report 5, I1).
2. **"Be agentic and figure out how to sort the documents and dedupe, make terse to shorten. Make use of power tools too."** 83 `.md` files, 1.9 MB. The
   biggest: `400-800-PORT.md` 266K (52K of it the video player, some 80K cartridge engines that are gone), `TEST-LOG.md` 258K, `tests/README.md` 175K,
   `history/400-800-PORT-to-2026-12-19.md` 89K, `atr-400-800.md` 72K, `README.md` 64K. Known to matter:
   - A worktree and branch of its own, so the firmware's tree stays still for the bench; agents side by side, each with its own files.
   - One home a fact ([README.md](README.md)); what is superseded goes, git keeps it (name the commit). Measurements, hardware findings, the
     user's decisions, credits and licences stay.
   - After every step `python .superpowers/tools-2026-12-24/docs26/lnk.py .` (700 links, 0 bad) and `python tests/check_private.py`. Source files
     name these documents too: `git grep -l "400-800-PORT\|TEST-LOG\|atr-400-800"`; `tests/run_tests.sh` and `engine_identity`'s list read some.
   - `engine_identity`'s list of names is the line `L="…"` in `superpowers/plans/2026-12-19-nes-grey-first-build.md`: move it to the script first.

## Questions for the user

Saved up while they are away (their word, 2026-12-24: "save all your questions like that for when I'm there"). Ask them together when they say they are
at the PC, not before; add to this list instead of asking.

1. (Answered 2026-12-24: v0.3.32 is on cart 2, with the user for the 800; the files on both carts may be moved off and on freely.) When it is back: `/TIMING.TXT`'s settle line.
2. (Answered: v0.3.32 is on cart 1 too since 2026-12-24.)
3. One clock for the whole cart: is [the design](superpowers/specs/2026-12-24-one-clock-design.md) right? (It is what they asked for; its work waits for v0.3.32's test on the 800.)
4. The purple board's 3.3 V regulator: the marking on the small 5-legged part near the USB socket (a photo will do). No schematic of this board is on the web
   (searched 2026-12-24); other clones have a plain regulator (an AP2112 on a green one) where a real Pico has a buck-boost.

**Sessions start in `source\A8PicoCart-NES`:** the user's remote can't change folders. That folder's `CLAUDE.md` points here; every command begins with
a `cd` to this folder.

## Scope

One cartridge (a purple Pico clone, RP2040, 16 MB flash) for every Atari 8-bit computer, 400 to XE.
**Running on a 400/800 was just the beginning**; every feature is for the XL/XE as much:

- **The Atari's own:** cartridge images of 64 CAR types, 2K to 4 MB; disks (ATR,
  XFD, ATX; ten in a list, D1: to D4:); XEX to 4 MB; one-part tapes; the printer
  to files; a text reader; videos; Remember; 48K for a 32K 400/800.
- **Other consoles' games**, by an emulator on the Pico and a small player on the
  6502: NES (from v0.3.22), classic Game Boy and Atari 2600 (from v0.3.23). Read
  in place from flash; 0 underruns is the bar.
- **Out** (the user): Game Boy Advance; colour for Game Boy Color games. If
  Color-only games ever come (they are refused now), it is in 16 greys, and only when
  the user asks. Light guns, mice of the ST and Amiga. No games in the repository.

## Master System games

- **What it is:** `.SMS` files start from the menu as `.NES` files do, on every machine, 400 to XE: 16 greys, all 192 lines, two
  pads. A core of our own; the picture, the player and the session are the NES's. [Design](superpowers/specs/2026-12-23-sms-design.md),
  [plan](superpowers/plans/2026-12-23-sms.md), [where the code is](DEVELOPMENT.md#master-system-games).
- **Known, on the PC and the simulated Pico:** 332 of the user's 334 games show a picture (2,400 frames, made-up presses;
  nobody has played one through); 0 late fields in 24 games. v0.3.26's timed code is unchanged (34 names the same).
- **On the 800, v0.3.Z3 (2026-12-24):** "sms seems to run well, merge it in" (the user): merged in v0.3.29. Not tried on an XL/XE;
  the list: [HARDWARE-TEST.md](HARDWARE-TEST.md#master-system-games).
- **Left out:** TMS9918 pictures, FM sound, light gun, paddle, sports pad, saves; two games stay black, 2D48C1D3 and
  78BBB2EC ([section 9](superpowers/specs/2026-12-23-sms-design.md#9-not-supported)).
- `Z` is the aspect view, as in a NES game ([Open](#open)).

## To try on the 800

First v0.3.30's list, on top of [TEST-LOG.md](TEST-LOG.md). Then, not tried yet:

1. An `.a26`: RETURN plays it.
2. `\2600\HERO.bin`: `Atari 2600` is highlighted, RETURN plays it, no second list.
3. An Atari `.rom` or `.bin` without a header: the suggestion on top, then the most
   common types first.

## Open

**To watch**

- **CARTRIDGES CRASH, RARELY, ON THE 800: the work in hand** (the user: "I want it stable"). BIGRAND108 gets a BAD SUM now and then and crashes
  after minutes: a black screen, or random characters, locked; only the power switch helps. **Every build has it, the released v0.3 too** (2026-12-24: a
  bad sum seen at PASS $1E, a crash after $70). The pass numbers are when the user looked: never compare builds by them. It is not the slot and not
  their handling (their word). [Every run, measurement and what is ruled out](history/CRASHES-2026-12-24.md).
  - **Most likely, not proven:** the flash at 125 MHz. Under a hard load on D0-D7 both carts lose reads at 125, cart 2 at 120 too; neither at 115 or 108
    ([measured](measurements/2026-12-24-margin.txt)). A second one: the RAM-only test program hung twice, once on each cart, at 240-250 MHz and 1.15 V.
  - **The answer built: v0.3.30, branch `cartclock`** ([design](superpowers/specs/2026-12-24-cartridge-engine-214-design.md)). A cartridge runs at 214.3 MHz with
    the flash at 107.1, by one timed read loop for both machines and every type; everything else runs as before. **Simulated only:** 516 runs, 0 unexpected,
    every gate passes, and still it had two faults, cured in v0.3.32 (no cartridge would have started on a chip). The 400/800 has next to no room when the
    address comes as late as 180 ns (a flash byte of 53 cycles, the board's longest, passes, 55 not); an XL/XE has more.
  - **The XEX and tape feed: done in v0.3.31**, the flash at the menu's 62.5 MHz; its loops didn't change. In the simulation a 135 KB file is read whole on both
    machines, every byte in time, 240 ns to spare. Only the USB test `T` still runs the flash at 125 MHz.
  - **v0.3.32 on the 800: an hour of BIGRAND108 without an error** (2026-12-24, the user), where every build before it had a bad sum or a crash within minutes.
    The 800XL: 15 minutes, no errors. Not yet: games, `/TIMING.TXT`'s settle line (cart 2 has it once it is back on USB).
  - **NEXT with the user there:**
    1. (Done but for reading the log.) On the 800 the MENU ALONE first: every flash byte is there some 77 ns before the cycle's end in the simulation,
       and code with 70 crashed on this 800, with 85 it ran (finding 23): a BAD SUM now wouldn't say whether it was a late byte or the flash.
    2. `/TIMING.TXT`, the line ` settle ns`: pairs of ns after PHI2's fall and the reads whose address still moved after that. Where the zeros
       begin the address is in. `BC_AT_RAS` (`bigcart.h`, 37 cycles) is right for 180 ns in the simulation; each 4.7 ns less is a cycle more for the flash.
       (35 is too soon at 180.) Leave 2-3 cycles, then the simulation with `tads=` that number, then BIGRAND108 on the 800, left running. It is one 800's number: other machines' aren't known.
    3. The 800XL: BIGRAND108, a 16K game, a bank-switching one, Bounty Bob.
    4. Merge `cartclock` into `fu9000`, then `git fetch . fu9000:main`.
    5. Cart 2, when it is back: a long run of the engine's reads at 214.3/107.1, and why the test program hangs at 240-250 MHz.
  - After a crash in a NES, Game Boy or 2600 game: the cart's button once, five seconds, then the power switch, and `/VIDTRACE.TXT` has the last
    accesses; switching off first loses it. A cartridge writes no record.
- **Mr. Robot's missing player: found, mended in v0.3.35, on cart 3: it works on the 800, but "seldom on the 800xl" (2026-12-25): the title loads, then the second screen is black before the game, joystick or START alike (the user): finding 22, being worked on in `diskvbi`, the last thing before the release; the user confirms: it works started with keys, fails with the stick** (the user, 2026-12-25, v0.3.34, the 800XL). It is the game's pause: ESC was the
  last key before the disk was started with the stick, and POKEY keeps it ([finding 25](400-800-PORT.md#hardware-findings)). Seen in Altirra on both machines, from a
  plain drive too; that ESC was the last key at the user's is a guess. **To ask the user:** when it happens again, press SPACE: the player must appear.
  The menu then asks "Press RETURN" before it starts a disk; the SIO trap is unchanged.

**Faults known** (first check what a game needs, RAM, OS, BASIC, NTSC or PAL, against the machine it failed on: the user, 2026-12-24)

- **Finding 22, mended in v0.3.36:** Mr. Robot's black screen after the title on the 800XL. The trap's exit lets a deferred VBI run in every 8th frame of a load
  ([finding 22](400-800-PORT.md#hardware-findings)). On the user's machines (2026-12-25) Mr. Robot works and so does Summer Games, which the old wait (`ef32447`) broke.
- Disks: **Ali Baba is shelved (the user, 2026-12-25: "never worked on the cart, shelve it"): no work on it**; it replaces the OS's serial interrupt; Bruce Lee's ATX (a duplicate
  sector); Lemmings stops part way on the 800 ([atr-survey.md](atr-survey.md)).
- `/TIMING.TXT` starts over at 16K. SIC!'s register can't be read back at `$D5xx`.
- **The aspect view**, a NES or Master System game's `Z` (v0.3.29): all 256 columns averaged two to one, 128 of the line's 160 colour
  clocks, black beside them (`nes_pack2`), nothing cropped. The start is the normal view, 256 to 160, which "is right" (the user). To
  v0.3.Z3 `Z` cropped to columns 48-207, a misreading of their wish. On the 800 it works (the user, 2026-12-24: perhaps not necessary, leave it for now).
- **The Game Boy player works** (the user, 2026-12-24: "worked fine before"): its one crash isn't the player's (the review found nothing in it either).
  It came on a build up to v0.3.27, not known which; the same evening v0.3.27 (1.15 V) ran a game over 2 minutes with 0 underruns, and on the bare
  Pico under the hard load 4 of 4 games crash at 1.10 V, 4 of 4 run at 1.15 V ([the hunt](history/CRASHES-2026-12-24.md)). Not to be hunted as a Game Boy fault.
- NES: one wrong line in Klax; no 5B sound; a game's own saves (Zelda's) are lost at ESC: they would go to a file on the drive (the cart has no battery and needs none).
- XL/XE: a `$D5xx` access right after another isn't counted (CAR 52, 69, 70). In the menu the cart
  drives D0-D7 while the 6502 writes to $A000-$BFFF (upstream's; nothing does).

**Seen once, not again, or not tried since**

- `NO DRIVE` for D2: in the ten-disk test with bank 3 (2026-12-01).
- RESET on the computer in a big cartridge crashed on v0.2.6; CAR 53, 59, 69, 70 on a real machine; the
  29 survey disks on the 800XL with BASIC off.
- The NES noise channel's note length is twice the documented one (InfoNES's own, `ApuC4LengthCounter`): heard by nobody yet, not changed.
- The Joy2B+'s button 2 polarity: not read on a real pad (the user plans to rewire a Genesis pad).

**Next, in the user's order when it comes up**

- **Game saves for the NES, the Game Boy and the Master System** (the user, 2026-12-24: "for all the consoles except 2600"; the 2600's games have none).
  A game with save RAM: `NAME.SAV` beside it, read at the start, written at ESC once core 1 is stopped (the RAM is whole then: review 4, known
  fault 2). After the drive map's fix: a save is one more write to a drive that a power cut can lose today.
- **Tapes in two parts, straight from flash** (asked for 2026-12-24): [the design](superpowers/specs/2026-12-24-tape-loader-design.md): the headers
  say where part 1 ends; the tape stops there and moves a record at a time as the program asks. After the cartridges and the drive map's fix.
- Videos: one file kind prepared for NTSC and PAL; the picture rate on a PAL machine.
- More CAR types, an engine change each: AST (47), DCart (112), Blizzard 32K (60), the
  scrambled Atrax (48, 49, 68).
- A real SIO disk on the two spare pins (GPIO 28, 29): waits for the user to say where
  COMMAND goes.
- More of the Pico's RAM: the drive's map read from flash (about 53K), only when a feature
  needs it (plan `2026-12-21-ram-then-nes-cartridges.md`, F1).
- NES: MMC5 (8 of the user's games) and the other boards refused:
  [the list](history/SESSION-2026-12-23.md#what-is-built-v0323-9c331d8-uf2-md5-eae0ed93-in-documentsa8picocart-builds).

**Before v0.4 goes out** (the user, 2026-12-23: "maybe get a release out soon", and "don't jump to v0.4
until we have a good v0.3 build!")

1. **A good v0.3.N first:** v0.3.36 is the candidate ("everything is working", the user, 2026-12-25), `sim` and `video` clean, `altirra` running again. **Passed: power cuts on the 800XL (about 13 starts, all 237
   files equal), Archon v1, Blue Max.** Boulder Dash's tunnels were the game's own effect (the user agrees). Failed: Mr. Robot, mended in
   v0.3.35 (the player missing) and v0.3.36 (the black screen). The four consoles ran on the 800XL with v0.3.34, 0 underruns (the cart's logs, 2026-12-25). Fixes only; game saves after the release, if the user agrees; what fails is fixed in the next v0.3.N, each through the
   [gates](DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart) and the user's yes to the flash.
   The build that passes is the one released.
2. The user's test of that build: [the whole list](HARDWARE-TEST.md#the-whole-list), on the 800, then the 800XL.
3. Only when the user calls it good: `version.inc` says v0.4, nothing else in the firmware changes. The papers: the UF2 with its md5 in the name into `firmware/`, v0.3's out (it stays in its tag);
   README ("current release", the flashing steps, the changelog), `firmware/README.md`,
   `CITATION.cff`'s version and date, the manual's "in the source" lines and cover, the PDF.
4. The user's OK: `main`, the tag `v0.4` and a GitHub release in **one push**, `LICENSE` and `NOTICE` in it.
   With it the repository's description on GitHub, which still says "aiming to support the Atari 400/800".

What 1 and 4 rest on:

- The NES sound's DarcNES tables (no commercial use) are out since v0.3.26: our own, from NESdev's pages.
- InfoNES v0.93J is GPL-2 only, its Pico ports GPL-3; its author's repository is
  Apache-2.0 now. One question to them would settle it; not asked
  ([the facts](history/SESSION-2026-12-21-NES.md#the-licence-question-for-the-owner)).

**Waiting on others:** Robin Edwards' answer to [the drive's bug](https://github.com/robinhedwards/A8PicoCart/issues/26), reported 2026-12-13.

**Never tried on hardware:** a PAL, mixed or SECAM machine; an XE since v0.2.2; anything after v0.3 on a
400 (v0.3 runs on a user's 48K one, and they offered to test: [issue 1](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/1));
the Joy2B+'s second button, trak-ball and driving controller; the printer, text reader
and Remember since 2026-12-01.

## The user's decisions in force

- **Not faults (2026-12-24):** an XEX that puts its screen where a small machine has no memory needs more RAM: not compatible, nothing to fix.
  Programs with a disk loader of their own (Ali Baba, Ballblazer v1): probably not fixable by the trap; a real SIO disk on the spare pins would be the way.
- **XEX files and cassettes are read from flash, no buffer** (2026-12-24, again). XEX: so since v0.3.14 (core 1 reads the next page ahead into the
  chip's cache, no copy in RAM). **Cassettes still break it:** a CAS's boot file, 32K at most, is copied to RAM (`bigcart_feed_ram`), because its data
  lies between the records' headers. To do, with the
  two-part loader: [design](superpowers/specs/2026-12-24-tape-loader-design.md).
- **No push at all until v0.4 has been tested; then one push.**
- **Ask before every flash**, each time; never leave a script waiting for the cart. The
  user flashes from other projects too.
- **Choose for the user:** what the cart can tell by itself, it does (a 2600 game's
  board); a list only where it can't, the suggestion first, then the most common.
- The type list is for the Atari's own dumps. A known header (CAR, NES, Game Boy) wins
  over a file's name.
- Console keys: START is Start (the 2600's RESET), SELECT is Select, fire is A, SHIFT or a
  Joy2B+'s button 2 is B, SPACE is pad 2's (OPTION before v0.3.36). S swaps the two
  joystick ports as if the plugs were, and back; SHIFT and SPACE stay (`vpad.c`, the user 2026-12-25). The 2600's button 2 and the Joy2B+ matter least (the user).
- Game Boy: the made-up lines have greys of their own; **Z** is 1:1; no other view. NES:
  grey, lines 1:1. The 2600: full colour, two POKEY voices.
- Licence: as open as possible with attribution; the user's own code MIT. An unknown
  licence is credited and linked, not a blocker.
- **The documents say that the 400/800 was just the beginning** (2026-12-23): lead with what the cart does
  on every machine.
- Documents short and current. The older standing decisions (one path, one engine, no
  buffers, never delete the user's files, ...):
  [400-800-PORT.md](400-800-PORT.md#standing-decisions-the-users).

## How the work is done

- **Rules:** one path, the simplest; tight code, dense comments (say so in every brief for
  an agent that writes code); the real machines decide; retest only what failed.
- **Before a build goes on the cart:** the gates in
  [DEVELOPMENT.md](DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart), then the
  user's yes.
- **The bench** takes every suite it can (hal9000 is the fastest), one after the other:
  [DEVELOPMENT.md](DEVELOPMENT.md#the-bench).
- **After a build:** its entry on top of [TEST-LOG.md](TEST-LOG.md), this page, the README's
  changelog and the manual's page.
- Commits on the work branch only, small, the reason in the message.

## The carts

| Cart | State |
|---|---|
| **1, the user's** (drive `A8-PICOCART`) | v0.3.32; 254 files (BIGRAND30 taken off for `1 TEST`). `\2600`: 103 originals as `.a26` and `HERO.bin`; `\GB`: 36 popular games; `\NES`: nine; `\SMS`: 12. **A new yes for every flash** |
| **2** (the same drive name, 110 files) | "go ahead and use it for any needed further testing", any version (the user). **v0.3.32 in flash since 2026-12-24** (their yes), 110 files the same after it; with the user for the test on the 800. Its drive is backed up |
| **3** | **v0.3.35** since 2026-12-25 03:17, v0.3.34 before it (their yes each time, that build once); 237 test files, the list in `1 TEST\TESTS.TXT`. Before it: Mean Hamster's HamsterOS firmware 1.6.35, not saved (back with their `A8Pico-Factory-1.6.35.uf2`); its 11 files are in `.superpowers/cart3-2026-12-25`, ten of them still on the cart |

## Where things are

| What | Where |
|---|---|
| Every build that was flashed (UF2, ELF, map) | `Documents\A8PicoCart-builds`; the newest in `build\` too (git-ignored) |
| WSL `Ubuntu`: v0.3.30's clean tree, build and gate logs; the reference build of `engine_identity` | `~/v0330b` (`src`, `build`, `gates/`); `~/v0327` |
| Studies, prototypes, tools of a session (git-ignored) | `.superpowers/sdd/`, `.superpowers/tools-2026-12-23`; **`.superpowers/tools-2026-12-24`: the quick build, single runs, margin sweep, trace, flash scripts, the Pico's test programs (its `README.md`)** |
| Free Game Boy test ROMs; the cores we took from (git-ignored) | `.superpowers/roms/gb` (`SOURCES.md`); `.superpowers/upstream-2026-12-23` |
| The carts' drives as they were | cart 1: `.superpowers/cart-2026-12-23`, `cart-2026-12-24*`; cart 2: `.superpowers/cart2-2026-12-24`; the NES folder's `.superpowers/cart-backup-2026-12-21` |
| The bench's hosts file | `..\A8PicoCart-release\.superpowers\bench-hosts.json` |
| `source\A8PicoCart-NES` | the NES version's old repository: merged here in v0.3.22, retired |
| `..\A8PicoCart-branches` | old branches' worktrees, history |
