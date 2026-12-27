# Hand-off: where A8PicoCart Fu 9000 stands

**Start a session here.** One page, kept current: what was true once goes to
[history/](history/README.md). Last updated 2026-12-27.

| | |
|---|---|
| Work folder and branch | `source\A8PicoCart\A8PicoCart-400-800`, branch **`fu9000`**. **Pushed 2026-12-27** as `main`, tag and release `v0.4.2`, on the user's word |
| The release | **v0.4.2**, firmware commit `55f266f`, UF2 `firmware/a8_pico_cart-v0.4.2-b8a18492.uf2` (md5 `b8a1849274ac7b50867f17c13af701df`): Atari 5200 games, the start with 16K, the loader's screen. It is v0.4.1.5 but for its name (2,588 of the 2,589 input sections the same size, the other is the name). The one before: tag `v0.4.1` |
| Tested | **On the user's Atari: the 5200 games (v0.4.1.3, 2026-12-26), the 800 with 16K (v0.4.1.5, 2026-12-27: "it works with only 16kb now"): settled.** **v0.4.2 itself, on carts 2 and 3: "v0.4.2 is good", "All 5200 games work", on the 800 with 16K and the 800XL (the user, 2026-12-27): settled.** v0.4.1 and v0.4: settled. The suites: [TEST-LOG.md](TEST-LOG.md) |
| Next | **The review of v0.4.2 is done** (2026-12-27): [nine faults, what can go, the documents](superpowers/specs/2026-12-27-review-findings.md); nothing is mended. **The user says what is mended** ([the questions](#questions-for-the-user), 5 to 7). Then [game saves](#1-game-saves-v043), with [the short log](#2-a-short-log-in-every-release-from-the-next-on). [What the push left](#the-push) |

## First: what the last session left open

**No flashing for now** (the user, 2026-12-27: "no more flashing cart for now"): no flash, and don't ask for one, until the user brings it up. Both carts have v0.4.2.

**One push waits for the user's word.** The user, 2026-12-27: "yes, push the docs and update the release page", asked and answered for when the `video` suite has passed on the published v0.4.2. **It has passed** (13:41, the queued run: `video: 0 unexpected result(s) in 117 runs`, `.superpowers/fw042/video.txt`; in [TEST-LOG.md](TEST-LOG.md)). The review session was told "no push", so it is still to do, and it would now carry the review's findings too (a public page that lists nine faults of the release): ask first.

1. `git push origin fu9000:main` (documents only: check with `git diff --stat origin/main..HEAD`) and
   `~/bin/gh.exe release edit v0.4.2 -R grimmaceil/A8PicoCart-Fu-9000 --notes-file .superpowers/fw042/release2.md`.

**The review found nine faults in v0.4.2, none mended** ([the findings](superpowers/specs/2026-12-27-review-findings.md); proofs in `.superpowers/review042/`). The three that matter: a register write that reaches the chip as 0 (27 of the 71 5200 games, every machine: 1 line); RESET on a 400/800 hangs the machine in 10 games (1 line in core 1's loop, or 2 in `chuse()` at a cost); a 5200 game is started with a cartridge in the 800's right slot (2 lines). All mends together are 15 lines; a build with them is v0.4.2.1 and needs the gates, the lockstep's RESET cases (`.superpowers/review042/lockstep-a/`: `run42.sh`, on hal9000 in `~/review042a`) and, with 1.2's first way, `critical_path.py`.

## The push

Done 2026-12-27: `main`, the tag `v0.4.2`, and the release with the UF2, `LICENSE` and `NOTICE` (its section 8 lists every licence text and
where it is). `gh` here defaults to Robin's repository: always `-R grimmaceil/A8PicoCart-Fu-9000`. The next push needs the user's word again. Left:

1. InfoNES v0.93J is GPL-2 only, its Pico ports GPL-3 ([the facts](history/SESSION-2026-12-21-NES.md#the-licence-question-for-the-owner)); one
   question to its author would settle it; not asked. And files of the original's without a known licence are linked with the GPL's cores.
   Both are said in [NOTICE](../NOTICE), section 8.
2. The sample video is a clip of others', without a licence: the user knows and published it.
3. [Issue 2](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/2) (which licence our code in the original's files has): answered 2026-12-26 on the user's word: MIT, as all of the user's own code.
   [NOTICE](../NOTICE), section 1, says it, on GitHub too (documents pushed the same day, `6e098ca`). Still open there, until they answer.

The manual's menu pictures come from the real menu program in Altirra: `.superpowers/tools-2026-12-24/shots/` (`shots.py`, then `conv.py`); the music player's from `tools/mkmusicshot.py`. A release's new version goes into them with `tools/mkmenupics.py`.

## The next release

In the user's order. Test builds are v0.4.2.N until they call one good.

### 1. Game saves (v0.4.3)

**Game saves** for the NES, the Game Boy and the Master System (the user, 2026-12-24: "for all the consoles except 2600"): `NAME.SAV` beside
the game, read at the start, written at `ESC` once core 1 is stopped.

### 2. A short log, in every release from the next on

The user, 2026-12-26, on what to ask someone who reports a bug: "releases should keep short logs in future release versions". v0.4.1 and v0.4.2 write none, so a report on it is
a photo of the menu after `?` and after a second. Not v0.4's seven files and no trace back (16,580 bytes of the arena): **one file, `/LOG.TXT`, at most 4K, then it starts over; one line a menu
start.** The line: a running number, the version, `R` or `X`, the bus measurement, the sample point, the RAM (v0.4's `timing_log`, `git show v0.4:"source/Pico VSCode Project/a8_pico_cart/timing_log.c"`), and
what ran before it: the file's name and type, how it ended (`ESC`, the button, power), a console's fields and underruns, a tape's records, a fault's core and pc. That needs a few bytes kept
over the button. Written in the menu only, never while something runs. The manual's "Reporting a problem" then asks for that one file.

### 3. Atari 5200 games: what is left

**In v0.4.2, done**: [the design](superpowers/specs/2026-12-26-atari5200-design.md), [how it works](DEVELOPMENT.md#atari-5200-games), [the record](TEST-LOG.md#v042-atari-5200-games-a-start-with-16k), the study in `.superpowers/sdd/2026-12-25-a5200/`. Left:

1. **Stills on the real machines, no flash** (less needed since games play there): four ordinary `.car` files, on cart 3 in `\1 TEST\5200`; how each must look: `.superpowers/sdd/2026-12-25-a5200/stills/*.png`. Settled by the games: they play. Delete the folder when the cart is on USB.
2. **"All 5200 games work" (the user, 2026-12-27: the 25 on cart 3, cart 2's twelve among them): no retest.** More when cart 2 is on USB again: **`\BIGTEST` goes (the user's yes, 2026-12-26; they delete it themselves in Explorer, the session's safety check refuses it; backup `.superpowers/cart2-backup-2026-12-26/`)** and fill its 530K from
   `.superpowers/sdd/2026-12-25-a5200/tmp/census/games/`; nothing else goes (`\DIAG` wasn't in that yes). Castle Blast and Koffi need the original BIOS in `/5200-ROM`.

3. **ColecoVision and real 5200 controllers** (the user, 2026-12-26: "auto detect what is connected on just the pico side and read them"; "make sure first that there is no risk"). The controller is in the Atari's port, so
   only the 6502 can read it, by writes the cart puts into the stream: no parts, no change to the Atari. Not built: first the user's clone measured.
   - **Pin 7 is the danger: +5V on an Atari.** A standard Coleco hand controller leaves 7 and 9 open (two pinouts found, no factory schematic) and has only switches and diodes: stick (common pin 8 = ground) and left button (pin 6) are an
     Atari stick's. One with a **spinner** (Super Action, Roller, wheel) switches 7 and 9 to pin 8: a short of +5V, **never plug one in**. A clone: pin 7 open to every other pin with every key and direction pressed.
   - **Keypad and right button** go to pin 5 (POT1), not grounded on an Atari: a key joins it to one to three of pins 1-4, the right button to 6. Quiet at 228, below it with a key down (a Joy2B+ is the other way round): that is the detection; idle it
     can't be told from a stick. Which key: port A's four lines as outputs, one high at a time, POT1 read, as Atari's own keyboard controller is scanned (rows pins 1-4). Only after pin 5 has moved: a Sega pad's chip would fight outputs.
   - **A real 5200 controller** has 15 pins: needs an adapter. Its keypad is 8 lines (3 columns, 5 rows), so one controller takes both ports' eight direction lines, POT0-1, TRIG0-1: wires only, not drawn yet.

### 4. Small ones

**Emulation runs on hal9000, not on this PC** (the user, 2026-12-27; for agents too, whatever an older brief says; the bench is free when `runs.log` has no open run). The lockstep is set up there: WSL `Ubuntu`,
`~/lockstep/root` (this PC's paths below it: node, `tests/sim`, the diag repo's `tools`, `.superpowers/ram16/run16` with its images and v0.4.1.3/4); `scp` files to `hal9000:C:/atari-bench/cart/lockstep/`, start with `ssh hal9000 "wsl -d Ubuntu -- bash SCRIPT"`; how: `.superpowers/ram16/halsetup.sh`, `halrun.sh`. 12 at once.

**The start with 16K and the loader's screen (v0.4.1.4, .5) are in v0.4.2**: [the record](TEST-LOG.md#v042-atari-5200-games-a-start-with-16k). Not reported: 32K with `48K` in inverse and the four XEX.

**An XEX that needs more RAM than there is should say so** (a report from a 400, 2026-12-26: Kooky Klimber, Kooky Diver, Robot Dungeon, Sokoban 2021): the cart has the file's load addresses and the
menu the RAM's size, nothing compares them, so it hangs. **Researched, waits for the user's word** (`specs/2026-12-26-ram-check-research.md`): compare the file's addresses, a warning with "start anyway"; no emulation; a CAR that copies itself to RAM can fail with 16K, which its header doesn't show. Only Sokoban 2021's need is published (48K); of the others and that 400 nothing is known: the photo after `?` twice and the files would tell.
**The user tries it on the 800** (they take the memory out one board at a time): `\ISSUE`, the user's own eight files (Downloads, 2026-12-26: Kooky Diver, Kooky Klimber, Robot Dungeon 2121, Sokoban 2021, each as
XEX and as CAR type 12), on cart 3 since 2026-12-26, for cart 2 in `.superpowers/cart2-next/ISSUE`; also copied to the NAS on the user's word. In an emulated 800 without the cart's own 16K: **48K: all eight run. 32K: the four CARs run, the
XEX don't (Sokoban: wrong colours and level). 16K: none.** The XEX load up to $8E20-$B2BF; the CARs copy 16K of themselves to $4000-$7FFF. **With 32K and K=48K on, the four XEX run too, in the lockstep with the real firmware** (v0.4.1.3 and .4: every byte
right, 0 wrong reads, the pictures the same as on 48K); K off: the title comes, the game is garbage after START. The user, 2026-12-27: "all the xex require 48kb": whether `48K` was in inverse then is asked, not answered. `K` pressed once switches it off, kept with Remember. If it was on: a fault of the
real bus in `emulate_bank3(BANK3_XEX)` no simulation shows; then a photo of the failing screen and of the RAM line (`?` twice, `t16/16`). The cart can't fill $4000-$7FFF, so a 16K 400 can run none of them.

Small ones from the reviews, each checked against the code first: Bruce Lee's ATX (CHKSUM one too low after the trap); a console game's start runs the
cartridge's flash check for nothing, 1.3 s a MB; Klax's line; Master System 78BBB2EC; RESET inside an XEX (2 bytes); on the Game Boy and the 2600
only the last key of a pause counts.

The music player is done ([its session](history/SESSION-2026-12-26.md)); KSS is built in without a name until a real file is at hand.

## Settled: read before any talk of clocks

- **The clock, decided 2026-12-24, not to be reopened:** a cartridge runs with the core at 214.3 MHz and the flash at 107.1 (rated 108), everything else at
  250 / 62.5. Too slow means fewer cycles, never a faster clock. 125 MHz for the flash is overclocking: both carts lose reads there under a hard load.
- **The crashes on the 800 are cured** since v0.3.32. BIGRAND108, which crashed every build before within minutes: about an hour, $1D5 passes, on the 800
  (v0.3.32); over $50 on the 800 and $A0 on the 800XL (v0.3.36), no errors. [The hunt](history/CRASHES-2026-12-24.md).
- **A simulation can't show a power fault**: it knows timing, not voltage or noise. Only the machines are evidence.
- **Not done, waits for the user:** one clock for the whole cart ([design](superpowers/specs/2026-12-24-one-clock-design.md), branch `oneclock`); the low-voltage
  test ([design](superpowers/specs/2026-12-24-power-design.md)): the core at 1.10 V in an Atari for an hour. It may need a replug: say so first.

## Questions for the user

Saved up while they are away; ask them together when they are at the PC.

1. The purple board's 3.3 V regulator: the marking on the small 5-legged part near the USB socket (a photo will do).
2. One clock for the whole cart: is [the design](superpowers/specs/2026-12-24-one-clock-design.md) right?
3. The four XEX of `\ISSUE` on the 800 with 32K, `48K` in inverse: do they run? And does v0.4.2 start on the 800 with 48K (the README and the release page say "no report yet")?
4. `Goldrunner.mp3` and `CREEP.ay` in cart 2's `\MUSIC`: do they play? No MP3 or AY has been on a real Atari; the release page and the manual say so and change with the answer.
5. The review's nine faults ([the findings](superpowers/specs/2026-12-27-review-findings.md), section 1): mend all? For 1.2 (RESET on a 400/800 in 10 games) which way: one line in core 1's loop (no window lost; the cycle count again), or `chuse()` keeps off 1K (Castle Crisis loses a character set in 73,572 of 240,000 fields)? For 1.4: the RAM filled only once a session?
6. RealSports Baseball reads no controls for up to a third of a second while it talks (findings, section 2): the chores in any line of the blank (2 lines, tried on the PC only), or leave it?
7. What can go (findings, section 5): the USB serial `F` and `T` flash tests (6,785 bytes), `?`, the XL/XE's bus scan (1,060 bytes of the menu's RAM set): keep or drop? And the rest of that section: all of it, in one build?

**Sessions start in `source\A8PicoCart-NES`:** the user's remote can't change folders. That folder's `CLAUDE.md` points here; every command begins with
a `cd` to this folder.

## Scope

One cartridge (a purple Pico clone, RP2040, 16 MB flash) for every Atari 8-bit computer, 400 to XE.
**Running on a 400/800 was just the beginning**; every feature is for the XL/XE as much:

- **The Atari's own:** cartridge images of 64 CAR types, 2K to 4 MB; disks (ATR,
  XFD, ATX; ten in a list, D1: to D4:); XEX to 4 MB; tapes in two parts; the printer
  to files; a text reader; videos; **music** (v0.4.1, 44 file types, pictures); Remember; 48K for a 32K 400/800.
- **Other consoles' games** come second (the user, 2026-12-25: "the atari computers is more important than the emulators"), by an emulator on the Pico and a small player on the
  6502: NES (from v0.3.22), classic Game Boy and Atari 2600 (v0.3.23), Master System (v0.3.29), Atari 5200 (v0.4.2). Read
  in place from flash; 0 underruns is the bar.
- **Out** (the user): Game Boy Advance; colour for Game Boy Color games. If
  Color-only games ever come (they are refused now), it is in 16 greys, and only when
  the user asks. Light guns, mice of the ST and Amiga. No games in the repository.

## Open

**Faults known** (first check what a game needs, RAM, OS, BASIC, NTSC or PAL, against the machine it failed on)

- **Ali Baba is shelved** (the user, 2026-12-25: "never worked on the cart, shelve it"): no work on it. Bruce Lee's ATX: a duplicate sector. Lemmings stops
  part way on the 800 ([atr-survey.md](atr-survey.md)).
- **8K machines: the menu stays black** (Altirra, 800 with 8K, v0.4.1, 2026-12-26): the banner at $1000-$1E20 lies over the OS's screen there. In the manual since. **And the start** (2026-12-27, the user asked): with 8K the OS looks for the cartridge 60-75 ms after its 6502 starts (emulated 800: served at 60 ms: starts, at 75: Memo Pad), ~100-110 after power-on; the menu is there at ~110: too late or by luck. It would take both: `MEASURE_SETTLE_MS` ~50, and the banner out of the RAM. **The user's idea for it: serve the banner from the cart's $8000-$9FFF** (RD4/S4): it fits, all 3,711 bytes ($1000-$1E7E in RAM now: 1,600 of picture, 2,111 of display list and colour code, which lie on the 8K machine's list at $1C20 and screen at $1C40). For 8K machines only: with 48K the menu's own screen is at $9C40, and the bank 3 check needs $8000-$9FFF free. An idea, not asked for as work yet; nobody here has an 8K machine to try it on.
  CTIA machines: no GTIA modes, so videos, NES, Master System and the music's pictures are wrong there (by the chip; not tried).
- SIC!'s register can't be read back at `$D5xx`. XL/XE: a `$D5xx` access right after another isn't counted (CAR 52, 69, 70).
- NES: one wrong line in Klax; no 5B sound; the noise channel's note length is twice the documented one (InfoNES's own; heard by nobody yet).
- Master System: two games stay black, 2D48C1D3 and 78BBB2EC ([what is left out](superpowers/specs/2026-12-23-sms-design.md#9-not-supported)).
- **The bench:** on hal9000 Altirra hangs at its start now and then ("0 commands", a wall-clock timeout, other cases each time): void, not a failure. On this PC all
  210 cases run. Cause not known.

**Seen once, not again, or not tried since**

- `NO DRIVE` for D2: in the ten-disk test with bank 3 (2026-12-01).
- RESET on the computer in a big cartridge crashed on v0.2.6; CAR 53, 59, 69, 70 on a real machine.
- The Joy2B+'s button 2 polarity: not read on a real pad.

**Later, in the user's order when it comes up**

- Videos: one file kind prepared for NTSC and PAL; the picture rate on a PAL machine.
- More CAR types, an engine change each: AST (47), DCart (112), Blizzard 32K (60), the scrambled Atrax (48, 49, 68).
- A real SIO disk on the two spare pins (GPIO 28, 29): waits for the user to say where COMMAND goes.
- NES: MMC5 (8 of the user's games) and the other boards refused.
- The documents shorter: `400-800-PORT.md`, `TEST-LOG.md` and `tests/README.md` are the biggest. After every step
  `python .superpowers/tools-2026-12-24/docs26/lnk.py .` and `python tests/check_private.py`; `engine_identity`'s list of names is the line `L="…"` in
  `superpowers/plans/2026-12-19-nes-grey-first-build.md`: move it to the script first.

**Waiting on others:** Robin Edwards' answer to [the drive's bug](https://github.com/robinhedwards/A8PicoCart/issues/26), reported 2026-12-13.

**Never tried on hardware:** a PAL, mixed or SECAM machine; an XE since v0.2.2; anything after v0.3 on a 400 (a user with a 48K one offered to test:
[issue 1](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/1)); an `.MP3` or `.AY`; the Joy2B+'s second button, trak-ball and driving controller; the printer, text reader
and Remember since 2026-12-01.

## The user's decisions in force

- **Not faults (2026-12-24):** an XEX that puts its screen where a small machine has no memory needs more RAM: not compatible, nothing to fix.
  Programs with a disk loader of their own (Ali Baba, Ballblazer v1): probably not fixable by the trap; a real SIO disk on the spare pins would be the way.
- **XEX files and cassettes are read from flash, no buffer** (2026-12-24): so since v0.3.14 and v0.3.34.
- **A push needs the user's word, each time**, and only what they have tested goes out.
- **Releases keep a short log** (2026-12-26; before it, 2026-12-25, all logs were to go, and v0.4.1 and v0.4.2 have none): [what it holds](#2-a-short-log-in-every-release-from-the-next-on).
- **Music (2026-12-25):** all popular 8- and 16-bit formats, the computers' first; **no 68000 on the cart**, only the sound chip is emulated (SNDH by the PC
  converter). **The sixth picture is a surprise: never tell or show the user what it is.**
- **No flashing for now** (2026-12-27), until they bring it up. After that: **ask before every flash**, each time; never leave a script waiting for the cart. The
  user flashes from other projects too.
- **Choose for the user:** what the cart can tell by itself, it does (a 2600 game's
  board); a list only where it can't, the suggestion first, then the most common.
- The type list is for the Atari's own dumps. A known header (CAR, NES, Game Boy) wins
  over a file's name.
- Console keys: START is Start (the 2600's RESET), SELECT is Select, fire is A, SHIFT or a
  Joy2B+'s button 2 is B, SPACE is pad 2's (OPTION before v0.3.36). S swaps the two
  joystick ports as if the plugs were, and back; SHIFT and SPACE stay (`vpad.c`, the user 2026-12-25). The 2600's button 2 and the Joy2B+ matter least (the user).
- Game Boy: the made-up lines have greys of their own; **Z** is 1:1; no other view. NES:
  grey, lines 1:1. The 2600: full colour, two POKEY voices. Its sound stays as it is
  (the user, 2026-12-25: "the 2600 is not capable, leave it be").
- Licence: as open as possible with attribution; the user's own code MIT. An unknown
  licence is credited and linked, not a blocker.
- **The documents say that the 400/800 was just the beginning** (2026-12-23): lead with what the cart does
  on every machine.
- **The Atari computers first, the consoles after** (2026-12-25): cartridge types and what the cart does for the Atari lead; the five consoles are one page,
  [manual/Console-Games.md](manual/Console-Games.md), keys first, credits and links at its end.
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
  changelog and the manual's page. At a release, read the known issues through: only what is still true ([Troubleshooting](manual/Troubleshooting.md), README).
- Commits on the work branch only, small, the reason in the message.

## The carts

All three have the drive name `A8-PICOCART`. **No flashing for now (2026-12-27); later a new yes for every flash**; the files may be moved off and on freely.

| Cart | State |
|---|---|
| **3** (volume 562177BD) | **v0.4.2** (md5 b8a18492, the release) since 2026-12-27 10:21, on the user's word, 364 files the same after it (before: v0.4.1.5); `\ISSUE` (the four games as XEX and CAR, for the 800's memory test) and `\5200` with 25 games; 2 MB free. `\MUSIC` has 126 files; two can't play, `Synth-a-sysmic.med` and `march of wonders.med` (MED 4): take them off when it is on USB. `\1 TEST\5200`: the stills. `BIGTEST` and `CARTS\TYPES` went off. All of it before: `.superpowers/cart-backup/2026-12-26/`; Mean Hamster's HamsterOS files, its first contents: `.superpowers/cart3-2026-12-25` |
| **2nd** (volume 56217749; the user's or the test one of 2026-12-24) | **v0.4.2** (md5 b8a18492, the release) since 2026-12-27, on the user's word, 283 files the same after it (before: v0.4.1.3); twelve games in `\5200` (Super Breakout and Frogger new). **`BIGTEST` still there, 6 KB free:** when the user has deleted it, copy `.superpowers/cart2-next/` (`ISSUE`, `5200`, 308K) onto the cart. `\MUSIC` has one tune of each type, 36 files (`.superpowers/cart2-music/`), an `.MP3` and an `.AY` among them; `CARTS\TYPES` went off for them. All of it before: `.superpowers/cart-backup/2026-12-26-cart2/` |
| The remaining one | v0.3.32 since 2026-12-24 |

## Where things are

| What | Where |
|---|---|
| Every build that was flashed (UF2, ELF, map) | `Documents\A8PicoCart-builds`; the newest in `build\` too (git-ignored) |
| WSL `Ubuntu`: v0.4.1's tree and build, **the reference for the next `engine_identity`** (`new.elf`); v0.4's | `~/music/build/d2`; `~/v040` |
| WSL `Ubuntu`: v0.3.30's clean tree, build and gate logs; the reference build of `engine_identity` | `~/v0330b` (`src`, `build`, `gates/`); `~/v0327` |
| Studies, prototypes, tools of a session (git-ignored) | `.superpowers/sdd/`, `.superpowers/tools-2026-12-23`; **`.superpowers/tools-2026-12-26`: build, stage and bench a tree, the rerun of hung Altirra cases, tunes through the PC's player (its `README.md`)**; the music's and the 5200's studies: `.superpowers/sdd/2026-12-25-music`, `2026-12-25-a5200`; **`.superpowers/tools-2026-12-24`: the quick build, single runs, margin sweep, trace, flash scripts, the Pico's test programs (its `README.md`)** |
| The tunes on the carts | cart 3: `.superpowers/cart-music-new` (41), the rest from the studies in `.superpowers/sdd/2026-12-25-music/tmp`; cart 2: `.superpowers/cart2-music` (`cart2-music.py`: where each is from) |
| Free Game Boy test ROMs; the cores we took from (git-ignored) | `.superpowers/roms/gb` (`SOURCES.md`); `.superpowers/upstream-2026-12-23` |
| The carts' drives as they were | cart 1: `.superpowers/cart-2026-12-23`, `cart-2026-12-24*`; cart 2: `.superpowers/cart2-2026-12-24`; the NES folder's `.superpowers/cart-backup-2026-12-21` |
| The bench's hosts file | `..\A8PicoCart-release\.superpowers\bench-hosts.json` |
| `source\A8PicoCart-NES` | the NES version's old repository: merged here in v0.3.22, retired |
| `..\A8PicoCart-branches` | old branches' worktrees, history |
