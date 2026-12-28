# ATR survey: which disk images run through the cartridge

Started 2026-11-28. The ATR mode (on every machine since `f81d94d`) serves
disk reads that go through the OS's own SIO routine, by trapping it
([atr-400-800.md](atr-400-800.md)). Loaders that skip the OS can't be served
from the cartridge port on any Atari. This survey sorts the user's ATRs by
what actually happens, so failures can be fixed or explained.

## The disks

On the cartridge in the folder `TEST`, numbered. The originals, under
their full names, are in `GAMES`. "Sectors" is from the file size: seven
images' headers claim twice the data the file holds (an old tool's bug;
the firmware sizes disks from the file, so that's harmless).

| # | File in `TEST` | Original name | Sectors (128 bytes) | md5 |
|---|---|---|---|---|
| 01 | 01 Ali Baba.atr | Ali Baba and the Forty Thieves.atr | 716 | dee4b72e |
| 02 | 02 Alice in Wonderland 1.atr | Alice in Wonderland - Disk 1.atr | 720 | 573fceeb |
| 03 | 03 Alice in Wonderland 2.atr | Alice in Wonderland - Disk 2.atr | 720 | 992253c8 |
| 04 | 04 Arcanoid II v1.atr | Arcanoid II (v1).atr | 77 | 98eabdaf |
| 05 | 05 Arcanoid II v2.atr | Arcanoid II (v2).atr | 106 | 1331afff |
| 06 | 06 Archon v1.atr | Archon (v1).atr | 220 (header: 440) | 595b3b65 |
| 07 | 07 Archon v2.atr | Archon (v2).atr | 189 (header: 378) | 1f34b905 |
| 08 | 08 Archon II Adept v1.atr | Archon II Adept (v1).atr | 286 (header: 572) | 65e26470 |
| 09 | 09 Archon II Adept v2.atr | Archon II Adept (v2).atr | 512 | 31e722d9 |
| 10 | 10 Arkanoid v1.atr | Arkanoid (v1).atr | 720 | 9ef5bd2f |
| 11 | 11 Arkanoid v2.atr | Arkanoid (v2).atr | 720 | 1c38d3fc |
| 12 | 12 Arkanoid v3.atr | Arkanoid (v3).atr | 720 | 6fb88b8d |
| 13 | 13 Arkanoid v4.atr | Arkanoid (v4).atr | 512 | 90d7cf6c |
| 14 | 14 Arkanoid v5.atr | Arkanoid (v5).atr | 283 (header: 566) | e46e5e90 |
| 15 | 15 Last V8.atr | Last V8, The (1986)(Mastertronic).atr | 720 | 824e1acc |
| 16 | 16 Lemmings.atr | Lemmings.atr | 720 | 3756e286 |
| 17 | 17 Mad Marbles.atr | Mad Marbles.atr | 1040 (enhanced density) | dc82d6cc |
| 18 | 18 Mario Bros v1.atr | Mario Bros. (v1).atr | 512 | 7956b584 |
| 19 | 19 Mario Bros v2.atr | Mario Bros. (v2).atr | 167 (header: 334) | 6134edc8 |
| 20 | 20 Mario Bros v3.atr | Mario Bros. (v3).atr | 720 | 678aa60e |
| 21 | 21 Mr Robot.atr | Mr. Robot and His Robot Factory.atr | 720 | 143080d6 |
| 22 | 22 Zaxxons Station.atr | Zaxxon's Station.atr | 720 | b7b8833c |
| 23 | 23 Zaxxon.atr | Zaxxon.atr | 720 | 05340b91 |
| 24 | 24 Air Raid 2000 BASIC.atr | Air Raid 2000 (19xx)(-)[BASIC].atr | 512 | 031ad08a |
| 25 | 25 Airwolf.atr | Airwolf (1985)(Elite)[cr Kilroy].atr | 137 (header: 274) | e3eb26dd |
| 26 | 26 Amazing Maze.atr | Amazing Maze (19xx)(Scott Martin)(PD)[k-file].atr | 56 (header: 112) | d3d4e36a |
| 27 | 27 Elite.atr | Elite - Firebird Edition [V1.01].atr | 1040 (enhanced density) | 47b3bf81 |
| 28 | 28 Maniac Miner.atr | Maniac Miner (1983)(Gentry)[k-file].atr | 298 (header: 596) | c79bdfad |
| 29 | 29 Zombies.atr | Zombies (1983)(Bram)[k-file].atr | 279 (header: 558) | a81666ef |

## How the hardware was tested

Firmware `f81d94d` or later. For each disk, on the 800 and on the 800XL.
On the 800XL with `f81d94d` hold OPTION while the menu restarts into the
ATR; from `4ae6988` don't (the cart turns BASIC off itself), **except for
#02 and #24, which need Atari BASIC**: with `4ae6988` hold OPTION for those
to keep BASIC on (with `f81d94d`, don't hold it) (#02 Alice in Wonderland's `AUTORUN.SYS`
runs `MAIN.`, a BASIC program; #03 is its second disk, swapped in when the
game asks; #24 is `WACE.BAS`). On the 800, BASIC is a cartridge and this
cart has the slot, so #02, #03 and #24 couldn't run there with `f81d94d`:
skip them, or note what happens. **That was before the cart could show
BASIC with a disk** (`cc5403c`, the same day): on a 400/800 the cart
shows the 8K BASIC image in `/BASIC-ROM` at $A000 with the disk, and
these disks run there; [2026-12-13](#2026-12-13-basic-on-the-800-and-the-altirra-column-again)
has the results. (Later builds: OPTION is no longer held. A tap of OPTION in
the menu switches BASIC on or off, "BASIC" shows in inverse (at the top;
from branch `printer-keys` on the switch line, row 22), and the disk
chosen next starts that way, on the 800 with the image in `/BASIC-ROM`.)

- **Where it stops:** before the title, at the title, after START, at a later
  load (new level, second part), or "plays fine for N minutes".
- **What it looks like:** a frozen picture, garbage, a black screen, a reboot,
  or back to the menu.
- **Whether RESET brings it back.**

Results below.

## Results

Hardware: the user's 800 and 800XL with `f81d94d`, 2026-11-28, in the
user's words (lightly edited). Altirra: `tests/altirra/survey.py`, 45 s on
an emulated 800 (OS-B NTSC, 48K) through the trap and from a plain drive,
nobody pressing START (so later loads aren't reached); "same" means both
runs ended in the same state.

| # | 800 | 800XL | Altirra (800) |
|---|---|---|---|
| 01 Ali Baba | endless load noises, "PLEASE WAIT" | "Please remove cartridge" | trap: stuck at PLEASE WAIT, 47 commands past the trap (it replaces VIMIRQ); plain: title. **v0.3 (2026-12-13): still fails on the 800 and the 800XL** (the user) |
| 02 Alice 1 | blue screen and cursor (no BASIC); **with BASIC on: works** (2026-12-13) | load noises fade, screen stays blue | needs BASIC: trap jumps into zero page; plain run switched to an XL. **With BASIC on (2026-12-13): its title, as a plain drive with a BASIC cartridge** |
| 03 Alice 2 | disk two of two; **with BASIC on: works with disk 1** (2026-12-13) | disk two | BOOT ERROR both ways (a data disk) |
| 04 Arcanoid II v1 | "K", then black with "#033" | scrambled, ends black with "#999" | trap: KIL at $076F after 44 s; plain: black with "#033", still running at 60 s |
| 05 Arcanoid II v2 | loads and plays | works, a little sprite corruption | same (title) |
| 06 Archon v1 | "K", loads and plays | stops at the first logo, "ECA" | same (demo) |
| 07 Archon v2 | "K", decompresses, freezes black | two decompression stages, then BASIC "READY" | same (black, running) |
| 08 Archon II v1 | loads and plays | stops at the first logo, "ECA" | same (title) |
| 09 Archon II v2 | loads and plays | loads; START: scrambled, freezes | same (title) |
| 10 Arkanoid v1 | loads and plays | loads and works (one-part load) | same (menu) |
| 11 Arkanoid v2 | loads and plays | same as 10 | same |
| 12 Arkanoid v3 | loads and plays | same as 10 | same |
| 13 Arkanoid v4 | loads and plays | same as 10 | same |
| 14 Arkanoid v5 | loads and plays | scrambled screen; FIRE tries to load the next part and fails (*) | same |
| 15 Last V8 | loads and works | (*) "loads and plays", or a quick blue screen with a cursor | same (title) |
| 16 Lemmings | works part way, then locks on a green screen | (*) "seems to work" | same (cyan screen) |
| 17 Mad Marbles | a couple of load noises, black, halt | title; START tries to load, nothing loads | **crashes from the plain drive too** (KIL; ED image) |
| 18 Mario Bros v1 | loads and works | loads, scrambles, crashes | same (title) |
| 19 Mario Bros v2 | loads and plays | quick load noises, black, halt | same |
| 20 Mario Bros v3 | loads and plays | short load, scrambles, blue with cursor | same |
| 21 Mr. Robot | loads (two stages) and plays | "BOOT ERROR" repeating (BASIC was on: the game's own check). With BASIC off (2026-11-29): the first part loads, the second never starts (see below) | same (title) |
| 22 Zaxxon's Station | starts to load, "Turbo-BASIC" | seems to work fine | same (Turbo-BASIC XL banner: an XL/XE program) |
| 23 Zaxxon | loads and plays (multi-part) | first logo, pause, black, blue "READY" | same (in game) |
| 24 Air Raid 2000 | "BASIC": blue screen and cursor (no BASIC) | blue screen and cursor | needs BASIC. **With BASIC on (2026-12-13): runs to its attract screen, as a plain drive with a BASIC cartridge** |
| 25 Airwolf | loads (multi-stage) and plays | "ERROR- 12 AT LINE 0" | same (title) |
| 26 Amazing Maze | loads and plays | BASIC "READY" | same (title) |
| 27 Elite | loads and seems to work | loads multiple stages fine | same (title) |
| 28 Maniac Miner | loads and plays | blue screen, "K" | same (title) |
| 29 Zombies | starts to load, black, hangs | "ERROR- 12 AT LINE 0" | **crashes from the plain drive too** (KIL) |

(*) The 800XL report has two entries numbered 14 and one numbered "67";
they are read here as 14, 15, 16 in order. To confirm.

RESET: "reset the cart, then RESET" gets back to the menu almost every time
on the 800XL and about 1 in 3 on the 800.

### What it says

**The 800: 19 of 29 played on 2026-11-28, without BASIC; with BASIC on,
Alice in Wonderland's two disks play too: 21 of 29** (2026-12-13, below).
Every failure but two has a reason that isn't the cartridge:
- #02/#03 and #24 need BASIC: on the 800 the cart shows its `/BASIC-ROM`
  image with the disk (from `cc5403c`; now the menu's BASIC switch, a tap
  of OPTION). Alice works that way (the user); Air Raid 2000 runs in
  Altirra. #22 is a Turbo-BASIC XL program (needs an XL).
- #17 and #29 crash from a plain drive in Altirra too: the images or the
  games, at least on a 48K 800.
- #04 shows "#033", exactly what the plain drive shows in Altirra; #07
  stays black both ways in Altirra. Probably the images (their other
  versions, #05 and #06, work).
- **Still the cart's:** #01 Ali Baba (it replaces VIMIRQ: next step, hook
  VSEROR too) and #16 Lemmings (locks part way, on a green screen; Altirra
  never got that far without input).

**The 800XL does far worse, and the pattern points at BASIC being on.**
"READY" (#07, #23, #26), "ERROR- 12 AT LINE 0" (#25, #29), "K" on a blue
screen (#28) and "Please remove cartridge" (#01: with BASIC on, RAMTOP is
$A0 and games take that for a cartridge) are what a boot disk does when
BASIC occupies $A000-$BFFF. Holding OPTION is what turns BASIC off.
**Confirmed** (the user, 2026-11-28): OPTION hadn't been held, and #26
Amazing Maze plays on the 800XL only with OPTION held, as does one other
disk. From `4ae6988` the cart turns BASIC off itself for ATRs on an XL/XE
(hold OPTION to keep it); the 800XL column is to be redone with that.
(Superseded since: BASIC is a menu switch, a tap of OPTION in the menu,
off unless switched on; OPTION held through the restart is no longer
used. The 800XL column still waits to be redone with it.)

**#21 Mr. Robot on the 800XL: two causes, neither the XL's trap** (branch
`xl-robot`, not merged; Altirra with the XL OS rev. 2, 64K):
- "BOOT ERROR" repeating was BASIC too. The game's boot code ($04A4 in its
  boot sectors) refuses to go on when $BFFC is 0 and RAMSIZ is under $B0 (a
  cartridge, or BASIC, at $A000), and returns to the OS with the carry
  set: sectors 1-5 again and again. With the menu's BASIC switch on it
  still does that, as it would from a drive with BASIC on.
- With BASIC off the first part loads, and after START the second part
  "never loads" (the user, 2026-11-29; on the 800 it plays). All 175
  sectors of the second part are in fact read, each with status 1, and
  then the game crashes on a black screen: its title's deferred VBI
  routine is still hooked. It unhooks itself at the first deferred VBI
  after the key, and the OS runs none during an SIO call; through the trap
  the load is over in about 25 frames, with only the gaps between the reads
  for a VBI to land in. Whether one does is the reads' phase against the
  frame: in Altirra 2 of 24 timings fail with the XL OS and 5 of 24 with
  OS rev. B, each one the same way every time. The trap's exit now waits
  for the next VBI when one came during a command
  ([atr-400-800.md](atr-400-800.md), "The wait for a VBI"): 48 of 48
  timings load and start the game. The user's 800XL had loaded it once
  without the wait, as luck of the phase allows. **On hardware with the
  wait (`ef32447`, `8ac787fc…`, the user, 2026-11-30): Mr. Robot, Zaxxon,
  Airwolf and Alice in Wonderland are fine, but Summer Games broke on the
  800 and the 800XL**, so that branch was never merged. Another wait takes
  its place (branch `diskvbi`, 2026-12-25, Altirra only: [finding
  22](400-800-PORT.md#hardware-findings)).
- **The missing player** (the user, 2026-12-23 and 2026-12-25) looks
  like neither, but the game's own pause, entered when ESC was the last key
  before the disk was started ([finding 25](400-800-PORT.md#hardware-findings);
  in Altirra, not confirmed on hardware). A plain drive shows both that and
  the black screen.
- Other disks whose later part failed on the 800XL (#09, #14, #17) were
  seen with BASIC on; they may be this too, or BASIC.

## In Altirra: how to read it

The trap and the plain drive end in the same state for 23 disks; Altirra
can't show the cart's real bus timing, and without input later loads aren't
reached, so "same" isn't "works". The first pass (25 s, through the trap
only, success = every disk command answered) was too weak: the user saw
games crash later.

## Why a disk can fail, and what can be done

| Cause | How it shows | What can be done |
|---|---|---|
| **Its loader skips the OS** (its own SIO code, fast or turbo loaders, many copy protections) | No disk command reaches the trap ("past the trap" stays 0, but the program waits for a drive) | Nothing from the cartridge port, on any Atari. Use an SIO device (SIO2PC, FujiNet, SDrive) |
| **It replaces VIMIRQ** with its own IRQ handler that doesn't chain to the trap (#01 Ali Baba, VIMIRQ = $6F80) | Later D1: commands go "past the trap" to the real SIO bus | Hook VSEROR as well: the OS's dispatcher still runs it. Needs a few more bytes in the trap's 256-byte window (11 free); see below |
| **It writes to $D500-$D5FF** to switch off any cartridge (common in cracks and loaders) | Loads, then crashes: a write to $D5FA shows the cart's ROM over the RAM at $A000; $D5F0-$D5F3 hold the saved IRQ and DOSINI vectors; $D5F4-$D5F7 and $D5F9 can start a bogus disk command, even a sector write | Firmware: lock the trap's registers once the boot has started, accept AW_GO only with a D1: device byte and a known command. Less likely than first thought: a static scan of the 29 images found no direct store to $D5F0-$D5FF (indirect or packed code wouldn't show). To settle it: an Altirra write breakpoint on $D5F0-$D5FB |
| **It relies on what SIO leaves behind** (POKEY's AUDCTL, AUDF3/4 and SKCTL in serial mode; BUFRLO, CHKSUM) | Wrong sound, or crashes if it uses those values | Make the trap's exit leave them as SIO's does |
| **Timing or copy protection** (sector timing, bad or duplicate sectors) | Fails at the check | Not possible with ATR images |
| **It needs BASIC** (#02 with #03, #24) | Error, READY, or a crash (#02 jumps into zero page without BASIC) | Switch BASIC on in the menu (tap OPTION): on an XL/XE the built-in BASIC, on a 400/800 the cart shows the 8K image in `/BASIC-ROM` with the disk. Alice in Wonderland works on the 800 that way |
| **It needs 64K / an XL** (e.g. Prince of Persia) | Crashes on a 400/800 | Run it on the XL/XE |

### Room in the trap's window

The window code (`AtrWin` in `A8PicoCart.asm`, at $D500) is 229 bytes plus
the registers at $D5F0-$D5FF; a VSEROR hook needs ~12 bytes of code and 2
for the saved vector, and 11 are free. The plan
(the record's "Disk images: the SIO trap and the drives" as it stood, "The Pico writes each command's routine":
[history/400-800-PORT-to-2026-12-27.md](history/400-800-PORT-to-2026-12-27.md#disk-images-the-sio-trap-and-the-drives-lines-780-829);
the window as it is: [atr-400-800.md](atr-400-800.md#the-window-d500-d5ff)): the Pico writes the routine for each command into the window
while the 6502 waits, so only a small fixed part stays resident, and the
copy loop (with a sector checksum) moves out of it. That makes room for the
VSEROR hook. (Done in `0126e20`; since then the window has 1 byte free,
$E7, and the hook still needs savings first: item 10 of the record's old "Open work",
[history/400-800-PORT-to-2026-12-19.md](history/400-800-PORT-to-2026-12-19.md#open-work). Ali Baba, the disk it
is for, is shelved since 2026-12-25: [HANDOFF.md](HANDOFF.md#open).)

## 2026-12-13: BASIC on the 800, and the Altirra column again

**The 800 column above was recorded with `f81d94d`, before the cart could
show BASIC with a disk.** Since `cc5403c` (the same day) a 400/800 gets the
8K BASIC image in `/BASIC-ROM` at $A000 with the disk; now it's the menu's
BASIC switch (a tap of OPTION; [the manual](manual/Disks-and-Tapes.md#basic)).
So the disks that need BASIC run on the 800:

- **#02 and #03 Alice in Wonderland: work on the 800 with BASIC on**,
  heavily tested on the user's hardware (both disks, auto-flip to disk 2
  and back, the save game, a start by Remember; [the test log of then](history/TEST-LOG-to-2026-12-25.md),
  2026-11-28 on, and with the 800's bank 3). The disk 1 image tested is the
  user's (md5 `f7adf707`, written by the game's saves); the survey's
  `573fceeb` copy is gone.
- **#24 Air Raid 2000** in Altirra, BASIC on (v0.3's menu ROM, Atari BASIC
  rev. C as `/BASIC-ROM`): it runs to its attract screen ("GAME OVER", "AIR
  RAID 2000"), the same as a plain drive with a BASIC cartridge. Not tried
  on the hardware.

**#01 Ali Baba still fails, on the 800 and the 800XL** (the user, v0.3,
2026-12-13). In Altirra (BASIC off): "PLEASE WAIT" through the cart, 47 D1:
commands past the trap, where a plain drive reaches the title. It replaces
VIMIRQ with its own IRQ handler, so its later reads go to the real SIO bus;
the fix (hooking VSEROR as well) is open work.

**The rest of the Altirra column's failures, again** (v0.3's menu ROM,
`tests/altirra/survey.py`, 45 s on an emulated 800, OS rev. B, 48K, no
input; through the cart and from a plain drive): the same as on 2026-11-28,
and the same both ways, so not the cart's in Altirra:

| # | Through the cart | Plain drive |
|---|---|---|
| 04 Arcanoid II v1 | "#033" on black, CPU stopped | "#033" on black |
| 07 Archon v2 | black, CPU stopped | black |
| 16 Lemmings | cyan screen (later loads need input) | cyan screen |
| 17 Mad Marbles | crash | crash |
| 22 Zaxxon's Station | Turbo-BASIC XL banner, stopped (an XL program) | the same |
| 29 Zombies | crash | crash |

`survey.py --basic-rom FILE` runs a set with BASIC on: through the cart
with the menu's switch on and the image as `/BASIC-ROM`, from a plain drive
with the image as an 8K cartridge.

## 2026-12-06: Ballblazer (v1)

`GAMES/Ballblazer (v1).atr` (720 sectors, md5 97275083): the first part
loads, the second never does (the user, v0.2.11, the 800). **Its loader
skips the OS**, the first cause in the table above: the boot sector loads
through DSKINV (served by the trap), and the second stage is read by the
game's own serial routine in sectors 14-15, which sets AUDCTL and the
serial clock, drives the COMMAND line through PBCTL ($D303), sends the
command frame through SEROUT and reads SKSTAT/SERIN itself. None of that
passes the trap, and the cart isn't on the SIO bus. Nothing from the
cartridge port can serve it, on any Atari: it needs an SIO device
(SIO2PC with RespeQt, FujiNet, SDrive). The user is checking which
`GAMES` images work on the MiSTer; this one is the first.

## 2026-12-06: Prince of Persia

`GAMES/Prince of Persia + AtariMax.car` (type 42, 1 MB), `+ MegaCart.car`
(type 30, 256K) and `+ DD.atr`: none work (the user, v0.2.12). Not the
cart's: the Atari 8-bit port needs **128K of RAM** (a 130XE, or an XL/XE
with a memory upgrade; its readme lists 128KB minimum), so it can't run on
the user's 800 (48K at most) or stock 800XL (64K), from any cartridge or
disk. The MiSTer runs it with its RAM set to 128K or more. Sources:
MobyGames, atariprojects.org, the AtariAge thread.

Boulder Dash: the user's bank 3 test (it "requires the ram to work") was
probably the ATR version: a disk gets bank 3 RAM on a 32K 800, a cartridge
image never does (`BANK3_CARTS` 0).
