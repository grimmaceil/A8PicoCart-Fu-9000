# Hand-off: where A8PicoCart Fu 9000 stands

**Start a session here.** One page, kept current: what was true once goes to
[history/](history/README.md). Last updated 2026-12-24.

**This folder is the branch `zoom`, experiments, v0.3.Z2:** v0.3.26 with [the fourth console](#the-experiment-master-system-games-v03s1)
(branch `sms`) and the 2:1 zoom, key `Z` ([below](#open)). Not merged into `fu9000`, not tried on an Atari. The rest of this page is
`fu9000`'s.

| | |
|---|---|
| Work folder and branch | `source\A8PicoCart\A8PicoCart-400-800`, branch `fu9000`. Everything is merged back into it, `release-rc` and the NES version too, and the local `main` follows it (some 300 commits ahead of GitHub's `main`, **not pushed**) |
| Newest build | **v0.3.27**, commit `2c27ac5`, UF2 md5 `9e7e4421`: the core at 1.15 V, nothing else. Every gate and the full bench passed 2026-12-24 |
| On the user's cart | v0.3.27, flashed 2026-12-24 on their yes, its 242 files the same; since then four Game Boy games off (Mega Man Xtreme, Pokemon Pinball, Zelda DX, Wario Land; kept in `.superpowers/cart-2026-12-24/drive`) and the twelve Master System games on, in `/SMS`: v0.3.Z3 plays them. **To try: BIGRAND108 on the 800, long, well past PASS $29** ([Open](#open)) |
| Last build the user tried | v0.3.26 on the 800 (2026-12-24): the NES sound good; BIGRAND108 crashed, as on v0.3.25 ([Open](#open)). v0.3.24 (2026-12-23): Mr. Robot, the console keys and the type list's suggestion right; the 2600's second list not wanted, so v0.3.25 has none |
| Released | v0.3 (2026-12-13), the only UF2 in `firmware/`. The next release is v0.4 |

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

## The experiment: Master System games (v0.3.S1)

- **What it is:** `.SMS` files start from the menu as `.NES` files do, on every machine, 400 to XE: 16 greys, all 192 lines, two
  pads. A core of our own; the picture, the player and the session are the NES's. [Design](superpowers/specs/2026-12-23-sms-design.md),
  [plan](superpowers/plans/2026-12-23-sms.md), [where the code is](DEVELOPMENT.md#master-system-games).
- **Known, on the PC and the simulated Pico:** 332 of the user's 334 games show a picture (2,400 frames, made-up presses;
  nobody has played one through); 0 late fields in 24 games. v0.3.26's timed code is unchanged (34 names the same).
- **Not known:** everything on an Atari. It stays an experiment, on this branch, until the user has played it.
- **Next:** the plan's Task 9: the gates, the build's md5 in [TEST-LOG.md](TEST-LOG.md); then, on the user's yes to the
  flash, [their test](HARDWARE-TEST.md#the-master-system-experiment-v03s1).
- **Left out:** TMS9918 pictures, FM sound, light gun, paddle, sports pad, saves; two games stay black, 2D48C1D3 and
  78BBB2EC ([section 9](superpowers/specs/2026-12-23-sms-design.md#9-not-supported)).
- **In this branch `Z` is the zoomed view here too** (v0.3.Z2; what it does to the shimmer: [Open](#open)). `sms_main` calls `nes_line`
  or `nes_line2`: 7 cycles a drawn line in the normal view, 1 a line not drawn. This branch holds both experiments.

## To try on the 800

1. An `.a26`: RETURN plays it.
2. `\2600\HERO.bin`: `Atari 2600` is highlighted, RETURN plays it, no second list.
3. An Atari `.rom` or `.bin` without a header: the suggestion on top, then the most
   common types first.
4. A NES game you know well, with v0.3.26: the sound as before or better.

## Open

**To watch**

- **Cartridges and XEX files run the flash at 125 MHz.** The NES sessions did too, until
  the flash stopped answering in mid-game (SMB3's lock-ups); at 62.5 MHz they ran 15.8
  minutes clean. If a cartridge or an XEX locks up (a big one first: it reads the most), suspect
  this first.
- **BIGRAND108 and a Game Boy game crash alike on the 800** (the user, 2026-12-24): after a while the screen
  rolls with large random characters, locked; the cart's button changes nothing on the screen, only the
  power switch helps. BIGRAND108 on v0.3.25, and on v0.3.26 at about PASS $29 (some 5 minutes); on
  v0.3.25 it also ran to PASS $2A and more. The Game Boy game's build isn't known. **The cause isn't known.**
  Nobody touched the cart and it sits firmly (the user): not the slot. **The user: be careful with
  changes, it works well nearly always. No engine is changed for this without evidence.**
  - The two share no serving code: a cartridge's bytes come from flash at 125 MHz, a console's picture and
    player from the Pico's RAM, its game from flash at 62.5. They share the Pico's clock, 250 MHz at 1.10 V to
    v0.3.26 (the SDK's certified setting ends at 200 MHz and 1.15 V), and the start's bus measurement.
  - **Found 2026-12-24, on the user's Pico on USB** ([measured](measurements/2026-12-24-margin.txt)): at 1.10 V with D0-D7
    switching hard a core stops within seconds (7 runs of 8), at 1.15 V never (6 runs, 107 s). **v0.3.27 runs at
    1.15 V, nothing else changed.** INFERRED that this is the 800's crash: with the cart's own pin drive and
    nothing plugged in 1.10 V ran clean too. The 800 decides: BIGRAND108 well past PASS $29.
  - **If it still crashes on v0.3.27, next:** the flash at 125 MHz (cartridges, XEX) lost its read mode under the same
    load, 268 times in 45 s, at 62.5 MHz never. One change at a time.
  - The button: a jammed 6502 ignores the 800's RESET (hardware findings 12 and 13), whatever the cause.
  - Measured: the test program alone, 2,700 passes, no error; 94 starts since December, always 139 cycles and
    sample point 53; on the simulated 800 bus the real firmware runs passes $26 to $2D
    without an error, the bytes 99 ns before the cycle's end, 75 with the flash 24 ns slower.
  - The cart after the v0.3.26 crash held no record: a cartridge writes none. A NES, Game Boy or 2600 game
    does: press the cart's button once, wait five seconds, then the power switch, and `/VIDTRACE.TXT` has
    the last accesses before the crash; switching off first loses it.
- **Mr. Robot froze once on the 800** (v0.3.23) and works with v0.3.24; the disk code is
  the same in both, so the cause isn't known. If it freezes again: the 800 off and on,
  Mr. Robot first; then the same cart in the 800XL
  ([what is ruled out](history/SESSION-2026-12-23.md#open-mr-robot-froze-on-the-800-v0323-it-works-with-v0324)).

**Faults known**

- **Finding 22:** the trap starves a disk's deferred VBI, which crashes Mr. Robot after its
  title in 14 of 68 Altirra starts. The old fix (branch `xl-robot`) broke Summer Games,
  why isn't known ([finding 22](400-800-PORT.md#hardware-findings)).
- Disks: Ali Baba replaces the OS's serial interrupt; Bruce Lee's ATX (a duplicate
  sector); Lemmings stops part way on the 800 ([atr-survey.md](atr-survey.md)).
- `/TIMING.TXT` starts over at 16K. SIC!'s register can't be read back at `$D5xx`.
- **Experiment, branch `zoom` (v0.3.Z2), not merged, not tried on an Atari:** a NES or Master System game's `Z` shows columns 48-207, one a colour
  clock (`nes_pack2`). On the PC, a still picture's two fields differ as much as before on average (edges 1.3-1.5 times as much). A
  scroll's shimmer (a detail's change from a field to the same field a picture later, which flickers under 30 Hz; steps of 15): none at
  an even number of columns a picture (Contra, 2: 0.00, normal 1.25), more at an odd one, which swaps the two fields' columns (Super
  Mario Bros. walking, 3: 2.92, normal 0.00; running, 5: 2.94, normal 1.42). The same in seven Master System games, right held: 0.00 at an even number (normal 1.13), 2.22 at an odd one
  (normal 0.97; 0.00 at 3). So it is each game's speed: less in 73705C02, 0C6FAC4E, 65D7E4E0 and 5B3B922C, more in B519E833, BB54B6B0
  and 97993479. A second measure, written apart and right on made-up patterns worked out by hand, 13 games with other pads: less in nine
  (0C6FAC4E 1.92 to 0.27), more in the same three and in D6F43DDA (BB54B6B0 1.80 to 2.64). A hero who walks to the side leaves the picture
  (17A40E29). Next: the user's eyes on the 800.
- NES: one wrong line in Klax; no 5B sound; battery saves are lost at ESC; no fade-in after a pause.
- XL/XE: a `$D5xx` access right after another isn't counted (CAR 52, 69, 70). In the menu the cart
  drives D0-D7 while the 6502 writes to $A000-$BFFF (upstream's; nothing does).

**Seen once, not again, or not tried since**

- `NO DRIVE` for D2: in the ten-disk test with bank 3 (2026-12-01).
- RESET on the computer in a big cartridge crashed on v0.2.6; CAR 53, 59, 69, 70 on a real machine; the
  29 survey disks on the 800XL with BASIC off.
- The NES noise channel's note length is twice the documented one (InfoNES's own, `ApuC4LengthCounter`): heard by nobody yet, not changed.
- The Joy2B+'s button 2 polarity: not read on a real pad (the user plans to rewire a Genesis pad).

**Being made, each on a branch and folder of its own (the user, 2026-12-23); nothing of them goes into a v0.3.N**

- Sega Master System games in 16 greys, as the NES's: branch `sms`, `..\A8PicoCart-sms`; in this branch too, [above](#the-experiment-master-system-games-v03s1).
- The 2:1 zoom (Z), an experiment: this branch, above.
- **v0.3.Z3 = v0.3.Z2 with `fu9000` merged in (the core at 1.15 V, v0.3.27).** v0.3.S1 and v0.3.Z2 run at 1.10 V: don't flash them. The user's twelve games for it are on the cart, in `/SMS`.

**Next, in the user's order when it comes up**

- Tapes in two parts: no loader yet (serve the cassette's SIO from the `.CAS` through the
  trap), its own branch.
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

1. **A good v0.3.N first:** v0.3.27 tried on the 800; what fails is fixed in the next v0.3.N, each through the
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

- **No push at all until v0.4 has been tested; then one push.**
- **Ask before every flash**, each time; never leave a script waiting for the cart. The
  user flashes from other projects too.
- **Choose for the user:** what the cart can tell by itself, it does (a 2600 game's
  board); a list only where it can't, the suggestion first, then the most common.
- The type list is for the Atari's own dumps. A known header (CAR, NES, Game Boy) wins
  over a file's name.
- Console keys: START is Start (the 2600's RESET), SELECT is Select, fire is A, SHIFT or a
  Joy2B+'s button 2 is B, OPTION is port 2's.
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
| The one worked with (drive `A8-PICOCART`, `A8-PICONES` until 2026-12-23) | v0.3.25. 244 files, compared by md5 after the flash. `\2600`: 103 originals as `.a26` and `HERO.bin`; `\GB`: 36 popular games, the user's own; `\NES`: nine |
| The user's other cart | not touched; last known v0.3.21, a diagnostic build. Both carts have the same drive name now: ask if two could be attached |

## Where things are

| What | Where |
|---|---|
| Every build that was flashed (UF2, ELF, map) | `Documents\A8PicoCart-builds` |
| WSL `Ubuntu`: v0.3.26's clean tree, build and gate logs; the reference build | `~/v0326` (`src`, `build`, `gates/`); `~/v0325` |
| Studies, prototypes, tools of a session (git-ignored) | `.superpowers/sdd/`, `.superpowers/tools-2026-12-23` |
| Free Game Boy test ROMs; the cores we took from (git-ignored) | `.superpowers/roms/gb` (`SOURCES.md`); `.superpowers/upstream-2026-12-23` |
| The cart's drive as it was before | `.superpowers/cart-2026-12-23`; the NES folder's `.superpowers/cart-backup-2026-12-21` |
| The bench's hosts file | `..\A8PicoCart-release\.superpowers\bench-hosts.json` |
| `source\A8PicoCart-NES` | the NES version's old repository: merged here in v0.3.22, retired |
| `..\A8PicoCart-branches` | old branches' worktrees, history |
