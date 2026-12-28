# The review's work: the design (test build v0.4.2.1)

2026-12-27. What becomes of [the review's findings](2026-12-27-review-findings.md). The user, asked which faults to mend and how:
**"Use your best judgement all the work is laid out"**, so every choice below is the session's, marked **(call)**, and theirs to overturn.
The facts behind each choice were measured first by eight agents, the choice for fault 1.2 by a refuter after them: their reports, the
patches (each passes `git apply --check` against `797bc8b`) and the scripts are in `.superpowers/mend042/design/NAME/` (git-ignored), `D/` below.

## Why

- v0.4.2 is published with nine faults, three that a user can meet. **The user, of the real machines (2026-12-27): "On hang I have to hit cart
  reset then computer reset but it doesn't always work and requires a power cycle."** A 400/800's RESET is a key: a 6502 that has stopped on a
  jam opcode never answers it. v0.4.2 makes that jam itself (1.2, and 1.3 with a right-slot cartridge). So the causes go; the way back cannot
  be made surer from a cartridge slot, which has no reset line (`D/reset`). Whether the user's hangs were this one is inferred, not known.
- The firmware carries what nothing reaches, and the documents say things the code doesn't.

## Goals, and what is not

- **One test build, v0.4.2.1 (call):** the nine mends, then what can go, each a small commit, one UF2, proven once and whole without a cart.
  One flash for the user when they allow one; a fault found later is bisected in the simulation, not on the machine.
- **Not in it:** RealSports Baseball's late controls (it would change the stream of games the user has called good); anything that changes a
  byte of the menu's ROM beyond the version; rewrites with an estimated saving; the USB serial `F` and `T`, `?`, the XL/XE's bus scan and
  KSS stay as they are (**calls**; the user's to drop).
- **Would make it a failure:** a cycle more in any of core 1's loops; a game's stream changed where no mend meant it; a flash or a push.

## Constraints

No flash, no push. Zero added cycles in core 1's loops, counted. One path. Heavy runs on the network machines under `~/.atari-bench/runs.log`.
The user's games never in git, and deleted from the remote machines after a run.

## Approaches

**Fault 1.2** (a 0 at `$9FFC` hangs RESET on a 400/800 in 10 games). Four ways, measured on the 71 games, 240,000 fields each (`D/way12`):

| Way | Cost |
|---|---|
| A: core 1 puts `$FF` back on an access of `$BFFC` | built and counted: 4 cycles more after the byte in every S5 cycle (14 to 18), both loops; the form without them makes the XL/XE's byte 6 cycles later. Against the hot-path rule |
| B: `chuse()` never uses the 1K at `$1C00` | Castle Crisis loses a character set in 73,572 fields |
| C in `chuse()`: a 0 there becomes 1 after the copy | the changed-set compare then sees a difference: 3,459 needless copies, 54 of 852 runs changed |
| **C at the field's end (taken):** `if (!f->win[0x1FFC]) f->win[0x1FFC] = 1;` as `a52_field()`'s last line | 16 bytes, core 1 untouched, no room lost, no window between copy and patch (core 1 never shows a field in the making). With the byte masked, 852 of 852 runs hash as before. **Castle Crisis: one dark grey dot (PF0 `$04` on black, one scan line) where a destroyed brick stood, in 42 % of its fields, on every machine; Zaxxon in 18 fields of 240,000; the other 69 games never** |

The refuter (`D/refute12`): stands. Two real threads, 7 billion reads: 0 zeros (v0.4.2: all). The whole cart with the mended UF2 in the
lockstep: `$01` read in 7 of 7 RESETs, the game goes on after 0.40 s; v0.4.2 jams 0.30 s after the key. Without RESET 78 of 78 fields are
v0.4.2's to the cycle. The same on every machine, not for the 400/800 only **(call: one engine)**.

**One build or two.** Two (mends, then removals) would mean two flashes or an unflashed first. One is taken: the removals leave every
instruction of the 36 timing functions and of all 428 functions in RAM the same (`D/cangofw`), and each is its own commit.

## 1. The mends

All in the order of the table; every patch is in `D/`. Core 1's code changes in none.

| Fault | The change | Patch | Flash |
|---|---|---|---|
| 1.1 a register write reaches the chip as 0 | `a52_field()`: `S.rv[0] = S.rv[2] = -1` | `a52mends/patches/a52-all.diff` | +4 |
| 1.5 VDELAY after RESET | `all()`'s list `0x3FFFFFFF`; the comments (264 cycles now) and `a5player.asm`'s (its 512 bytes stay the same) | the same, `a5player-1.5.diff` | 0 |
| 1.7 a BIOS line past `$FFFF` | zeros first, then the copy **(call: 12 bytes, the findings' form 20)** | the same | +12 |
| 1.8 CHBASE in the field's last lines | `io_wr`: `if (S.line > 259) return;` after `S.chbase = v` **(call: 12 bytes, the findings' form 76)** | the same | +12 |
| 1.9 the shift by 32 | the cart's result written out | the same | +4 |
| 1.2 `$9FFC` | above; the notes at `a52.c:319`, `a52_open.c:76` | `refute12/mend12.core.diff` | +16 |
| 1.4 RESET inside the fill | at the first A5_GO `start`'s `JMP fill` becomes `JMP go` in both fields: 2 lines in `a52_main`; the fill's first run (109.9 ms from 0.30 s after RETURN) stays open: nothing small closes it | `reset/diff/1.4-*.diff` | +72 |
| 1.3 a 5200 game with a right-slot cartridge | refused first in `game_open()`'s chain with `Cart needs right slot empty` (nothing fed or loaded yet) | `slotmsg/slot.diff` | +56 |
| 1.6 five messages a letter too long | `NES: ROM size wrong for mapper`, `GB: size not as in its header`, `NSF: expansion chip not played`, `VGM: AY8910+SN76489 not played`, `VGZ has samples: unpack to VGM`; seven comments say 30; eight tests' limit 31 becomes 30 (how the five got in) | `slotmsg/msg.diff` | 0 |

**The test** (`a52mends/patches/test_a52.diff`, +58 lines, 0.1 s; `reset/diff/1.4-test_a52.diff`, 2 lines): a 19-opcode 6502 runs the stream as
core 1 serves it, across a field's end; one made-up game, six checks. On v0.4.2's core all six fail, each mend clears exactly its own, the
`$9FFC` check passes only with 1.2's line. `way12`'s own test case is dropped (the same lines). The builder may add the value 1 and the two
bytes beside it to that check (the refuter tried it).

On the 71 games the five `a52.c` mends change the stream of 10,118 of 17,040,000 fields (1.1: 6,688 in 27 games, 1.5: 3,408, 1.8: 22), the
window in 6 (1.7), a game's own state in none; a register wrong at a field's end in 5,687 fields of 21 games becomes none.

## 2. What goes, what stays

**Goes, firmware (`D/cangofw/replay/01.diff` to `11.diff` without `05`, after the mends; 7,484 bytes of flash, 40 of RAM):** printf without
`%f %e %g` (2,772); no UART stdio and its seven `printf` (1,760; it also ends GPIO 0/1, the cartridge's A0/A1, being given to the UART on USB:
read from the SDK, not measured on a pin); seven empty TinyUSB callbacks; the type table linked once (2,156); the run-time
check of the built-in ROM; `menu_short_name`'s second body; `cas_read_record`'s clone; two switches nothing sets; lines only; 12 wrong
comments on the clock. `session.c:105` (step 11) lies six lines above 1.6's: the mend first.

**Goes, tools, tests and 6502 sources (`D/cango65/patches/K1` to `K8`; 777 lines out, 245 in, `xxd.exe`):** every assembled image stays byte
for byte (`mkrom.py --check`, `mkbanner.py --check`). **K1 first of all:** the gates' 36 names move into `tests/engine_identity.py`
(`vt_irq` is `vid_in_irq`; the 5200's three added), and `critical_path.py` becomes gate 2's second half. K5: the three players share `player.inc`.

**Stays (calls):** `bank_size` (step 05, 200 bytes: both bus simulators read the type table's rows as two numbers, and a parser change in
the tests and in the review's lockstep is not worth them); the NES's expansion sound (5,552 bytes: it rewrites `InfoNES_pAPUHsync`, RAM code of every scan line: a step of its own
with the NES speed gate, later); every other rewrite; the 5200's own leftovers and `scan_first`/`scan_chosen` (they change timing functions'
code); K9 (`atrMode`: 36 bytes for a meant DIFF in the menu's two loops; only `xl_identity.sh` goes); everything that changes the menu
ROM's bytes (242; 1,425 are free); merges inside a suite's own harness; the exports `A5_GO`, `A5_START` (1.4 uses them).

## 3. The documents

1. **Now** (`D/docs/docs-now.patch`: 42 edits in 16 files): 13 of the 17 statements, the "left out" lines.
2. **With the build** (`docs-wait.patch`, `reset/diff/3-manual.diff`, `msg.diff`'s rows): 1.3's two places; RESET in a game; the hang in five
   places; after the cart's button: **RESET once, after letting go, on both machines;
   off and on only where RESET does nothing on a 400/800.** Where the patches rewrite the same lines, `3-manual.diff`'s text stands (it says
   "once"); the user's report, with the one documented reason and naming no machine, goes into Troubleshooting and "The cart's button"
   only; 1.3's two places in `docs-wait.patch`'s words. The manual's PDF again.
3. **The three big documents, last** (`D/docs`): `TEST-LOG.md` (`testlog-step.patch`: 664 of 806 lines to one history page), `tests/README.md`,
   `400-800-PORT.md`. One way for all **(call)**: a line that leaves a document goes word for word into that document's one history page,
   nothing deleted outright (46 code names stand nowhere else), proven by `kept.py`; finding 24 keeps a one-line stub; `lnk.py` and
   `check_private.py` after every step.

## 4. The proof, without a cart

The runbook is `D/gates/REPORT.md` (its scripts beside it). On the one UF2, built from `git archive` with a build folder of its own:

1. Static, each commit and the last: `engine_identity` against v0.4.2's own ELF (md5 `1ae210ba`): 36 of 36 `same`, or `literals` where only a pool word moved (the removals end at 31 and 5), no `DIFF`; `critical_path` 37 and 77
   for the 5200's loops and no path longer; `ram_only`, `stack_room`, `check_private`.
2. The unit suites with the user's games (debianai).
3. The bench: `sim`, `altirra` (the generated headers stay v0.4.2's, but removal 06 is in the disks' mount: 21 minutes buy the certainty), `video`.
4. The lockstep, 25 runs on hal9000 (the runbook's 23, the right slot with `X.CAR`, and game, ESC, game, RESET): RESET on an 800 with 48K and 16K and on an XL; RESET 9 s into Congo Bongo (`$9FFC` reads `$01`, the game goes on); RESET in the
   old fill window; RESET then the cart's button (the menu by itself: it tests 1.4's claim that the RAM under the cartridge is kept); a 5200
   `.CAR` under three names; the right slot with `GAME.A52` and `X.CAR` (refused, D0-D7 driven in 0 reads with S4 low).
5. The scan of the 71 games (debianai) with 1.5's constant put back, since 1.5 changes every run's first field, and offset `$1FFC` left out
   of both cores' hashes (the gate's harness has no such mask yet: v0.4.2's 852 runs are made again with it and with a counter for a CHBASE
   write in line 260, which 1.8's form drops too: harmless, every field begins with its own CHBASE): **656 of 852 runs byte for byte
   v0.4.2's, the 196 others named by v0.4.2's own counters (1.1: 179, 1.7: 6, 1.8: 11)**; the dot's count per game as above.
6. The results and the UF2's md5 on top of `TEST-LOG.md`; the README's changelog; HANDOFF.

## 5. Left to the builder

The order of commits within a part; merging the two test diffs; `version.inc` = `v0.4.2.1` (eight characters: the banner cuts the last
digit to a column, as v0.4.1.5's; the menu's ROM holds no version, and the manual's pictures change at a release only); the bench's waiting.
Three patches meet in the manual's pages (`msg.diff`'s rows, `docs-wait.patch`, `reset/diff/3-manual.diff`, after `docs-now.patch`): merged by hand, once.

## 6. Only the machines can show (when a flash is allowed)

RESET a few seconds into Congo Bongo on the 800; RESET in a 5200 game, then the cart's button, on the 800 and the 800XL: the menu by itself;
how much the dot in Castle Crisis shows; Mr. Do!'s Castle's music and Mountain King's colours. **1.3 is not to be tried.**
