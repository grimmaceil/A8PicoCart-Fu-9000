# The review's work (test build v0.4.2.1): Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** v0.4.2's nine faults mended, what nothing reaches removed, the documents put right: one test build, v0.4.2.1, proven without a cart.

**Architecture:** Every change exists as a patch that applies to `797bc8b`, made and measured by the design's agents. The work is to apply
them in order as small commits, each with its quick gates, merge the three that meet in the manual by hand, then prove the one UF2 by the runbook.

**Tech Stack:** C for the RP2040 (pico-sdk, built in this PC's WSL `Ubuntu`), 6502 assembly (MADS), Python and bash tests, rp2040js.

**Spec:** [the design](../specs/2026-12-27-review-mends-design.md); behind it [the findings](../specs/2026-12-27-review-findings.md).

`R` = `C:\Users\grimm\source\A8PicoCart\A8PicoCart-400-800` (every Bash call begins `cd /c/Users/grimm/source/A8PicoCart/A8PicoCart-400-800`).
`D` = `.superpowers/mend042/design` (git-ignored: patches, reports, scripts). `G` = `D/gates` (the runbook `G/REPORT.md` and its scripts).
`FW` = `source/Pico VSCode Project/a8_pico_cart`. `W "…"` = `wsl.exe -d Ubuntu -e bash -lc "…"`.
`MADS=C:/Users/grimm/source/atari-diag-cassettes/tools/bin/mads.exe`.

## Global Constraints

- **No flash, no push.** Commits on `fu9000` only, small, the reason in the message, each ending with the session's two attribution lines.
- **Zero added cycles in core 1's loops:** `critical_path` 37 and 77 for `emulate_a52` and `emulate_a52_ras`, no path longer; `engine_identity`
  against v0.4.2's ELF (`C:\Users\grimm\Documents\A8PicoCart-builds\a8_pico_cart-v0.4.2-b8a18492.elf`, md5 `1ae210ba`): 36 names, `same` or `literals`, no `DIFF`.
- **Tight code, dense comments;** a patch is applied as it is: no reformatting, nothing added beside it.
- **Heavy runs** (minutes, many cores) on the network machines, each under `~/.atari-bench/runs.log` (wait for no open START, write START with
  an eta and END). This PC: edits, the 15 s WSL build, checks of seconds. One agent at a time uses the bench.
- **The user's games** never in git; deleted from the remote machines after a run.
- Commit only the paths of your task (`git add PATHS`, then `git commit`); never `git add -A`, never `git commit -a`.
- The menu's ROM and every player image stay byte for byte: `python tools/mkrom.py --check`, `python tools/mkbanner.py --check` say `matches`.

## Review Focus

1. **A RESET on a 400/800 once a game shows eight sets** must bring the game back: Task 8's lockstep `late12` (Congo Bongo, 9 s).
2. **A second 5200 game in one session:** 1.4 patches `start`'s jump in the fields; the next game's fill must run again (`a52_open` copies the
   player afresh). Task 2's test starts the core twice and checks the jump is `fill`'s again; Task 8 adds a lockstep run: game, ESC, game, RESET.
3. **A 5200 game with no right-slot cartridge** on an 800, a 400 and an XL must still start: Task 8's plain runs, 41 fields as v0.4.2's.
4. **A message of exactly 30 characters** must show whole: Task 3 runs `D/slotmsg/msgs.py` on the mended tree: no text over 30.
5. **The USB serial commands** after the UART is gone (removal 02) and printf lost `%f`: Task 6 runs `tests/sim`'s `usb_sim` on that commit's UF2.

---

### Task 1: The documents that wait for nothing; the gates' names

**Files:** `D/docs/docs-now.patch` (16 documents); `D/cango65/patches/K1-gates-names.patch` (`tests/engine_identity.py`, `docs/DEVELOPMENT.md`,
`docs/superpowers/plans/2026-12-19-nes-grey-first-build.md`).

**Interfaces:** Produces: `python3 tests/engine_identity.py OLD.elf NEW.elf` with no names = the 36; `critical_path.py` named in gate 2.

- [ ] `git apply D/docs/docs-now.patch`; `python .superpowers/tools-2026-12-24/docs26/lnk.py .` (0 bad), `python tests/check_private.py .` (PASS). Commit: "Docs: 13 statements the code doesn't bear out put right (the review, section 6)".
- [ ] `git apply D/cango65/patches/K1-gates-names.patch`; in WSL `python3 tests/engine_identity.py REF.elf REF.elf`: `36 same`. Commit.

### Task 2: The 5200 core's mends and their test (1.1, 1.5, 1.7, 1.8, 1.9, 1.2, 1.4)

**Files:** Modify `FW/a5200/a52.c`, `FW/a5200/a52_open.c`, `source/Atari Boot ROM/a5player.asm` (comments). Test: `tests/test_a52.c`.

**Interfaces:** Consumes: nothing. Produces: the test case's six checks, named in its output; `f->win[0x1FFC]` never 0 at a hand-over.

- [ ] **The test first.** `git apply D/a52mends/patches/test_a52.diff D/reset/diff/1.4-test_a52.diff`. Add to the `$9FFC` check the value and
  its neighbours (the refuter's form, `D/refute12/REPORT.md`), and one check for Review Focus 2: after a second `a52_open` the field's
  `start` jumps to `fill` again. Build and run it the way `tests/run_tests.sh:305` does (WSL, seconds): **every new check FAILs** on today's core.
- [ ] One mend at a time, the test after each: `a52-1.1.diff`, `a52-1.5.diff` with `a5player-1.5.diff`, `a52-1.7.diff`, `a52-1.8.diff`, `a52-1.9.diff`
  (all in `D/a52mends/patches/`), `D/refute12/mend12.core.diff`, `D/reset/diff/1.4-a52_open.diff` with `1.4-a5player-comments.diff`. Each
  clears exactly its own check. A commit a fault: "5200: FAULT in one line (the review, N.N)", the why in the body. The test goes in with the last.
- [ ] `python tools/mkrom.py --check` (MADS set): `a5player.h matches`. `W "bash …/G/build.sh HEAD t2 && bash …/G/static.sh t2"`: 36 of 36, 37 and 77, `ram_only: PASS`, `stack_room` ok.

### Task 3: The right slot (1.3) and the five messages (1.6)

**Files:** `FW/session.c`; the five strings' files, seven comments and eight tests of `D/slotmsg/msg.diff` (its `docs/` part is Task 4's).

- [ ] `git apply --exclude='docs/*' D/slotmsg/slot.diff`; commit "A 5200 game is refused with a cartridge in the right slot (pin safety; the review, 1.3)".
- [ ] `git apply --exclude='docs/*' D/slotmsg/msg.diff`, and the Game Boy's old text in `tests/gb/mkgb.py:584-585` (three times; `run_gb.sh` compares
  it exactly); `python D/slotmsg/msgs.py`: no text over 30; `tests/gb/run_gb.sh`'s made-up part passes. In WSL: `test_nes`, `test_bigcart`,
  `tests/mos/run_mos.sh made`, `tests/ay/run_ay.sh made`, the SMS harness, `tests/cores/run.sh` (as `D/slotmsg/REPORT.md` names them): pass. Commit.
- [ ] Build and static gates as Task 2's last step (name `t3`).

### Task 4: The manual for the mends

**Files:** `docs/manual/Troubleshooting.md`, `Atari-400-and-800.md`, `Cartridges.md`, `Console-Games.md`, `Quick-Start.md`, `The-Menu.md`, `README.md`.

The three sources overlap and none applies after Task 1: `D/slotmsg/msg.diff` and `slot.diff` (their `docs/` parts), `D/docs/docs-wait.patch`,
`D/reset/diff/3-manual.diff`. Merge by hand, each sentence once. Where two rewrite the same lines (Quick-Start 60-61, The-Menu 202-205,
Troubleshooting 5-9, Atari-400-and-800 77-82) `3-manual.diff`'s text stands; 1.3's two places in `docs-wait.patch`'s words:

- [ ] Troubleshooting's four rows with 1.6's new texts; 1.3's clause ("and 5200 games") in the manual's two places.
- [ ] After the cart's button: **RESET once, after letting go, on both machines; off and on only where RESET does nothing on a 400/800**
  (six places agree). The user's report ("seen on a real Atari, 2026-12-27"), naming no machine, with the one reason (a 400/800's RESET is a key
  that a stopped 6502 can't answer): one sentence in Troubleshooting's "The Atari locks up" and in Atari-400-and-800's "The cart's button", nowhere else.
  RESET in a console's game: the game goes on, after the Atari's own blue screen for a moment.
- [ ] `lnk.py` 0 bad, `check_private.py` PASS. Commit. (The manual's PDF: Task 9.)

### Task 5: The version

- [ ] `source/Atari Boot ROM/version.inc`: `v0.4.2.1`. `python tools/mkrom.py --check`: all `matches` (the ROM holds no version). Commit "v0.4.2.1: the review's mends".

### Task 6: What can go in the firmware

**Files:** `D/cangofw/replay/01.diff` … `11.diff` **without `05`** (`bank_size` stays: `tests/sim/bus_sim.mjs:643` and the lockstep's `bus42.mjs:648`
read the type table's rows as two numbers); a later diff that leans on 05's lines is re-made by hand, the same change and no more
(`D/cangofw/REPORT.md` names each step's files and its PC tests); with 06 the two document
lines `docs/atr-400-800.md:397`, `docs/400-800-PORT.md:991-993`.

- [ ] For N = 01 … 11 but 05: `git apply`, build `sN`, `static.sh sN PREVIOUS.elf` (36 of 36 against the step before **and** against v0.4.2's),
  the step's PC tests, the flash and RAM saved by the map as the report's table (01: 2,772 … 08: 168; 09 to 11: none, 09 and 11 the same UF2 md5 as before). A commit a step.
- [ ] On 02's UF2: `tests/sim`'s USB run (`usb_sim`: the serial `F`, `T`, `B` reports as before). After 04 and after the last: the bus simulator
  loads that tree's `bigcart.h` and starts one cartridge (one run of `tests/sim` on this PC, seconds).

### Task 7: What can go in the tools, the tests and the 6502 sources

**Files:** `D/cango65/patches/K2` … `K8` (not K9). K7's three player headers are made by `python tools/mkrom.py`, not patched.

- [ ] For each: `git apply`, `mkrom.py --check` and `mkbanner.py --check` (all `matches`: every image byte for byte), `tests/run_tests.sh`'s
  parts the patch touches. A commit a patch. After K8: `git status` clean, `lnk.py`, `check_private.py`.

### Task 8: The proof

By `G/REPORT.md`, steps 2 to 8, on **one** UF2 built once from `git archive HEAD` (`G/build.sh HEAD v0421`, `G/stage.sh v0421`). Results into
`.superpowers/mend042/v0421/`. One runner at a time; every long step under the run log.

- [ ] Static (step 4): 36 of 36 `same` or `literals` (the removals' replay ended at 31 and 5), rc 0, against v0.4.2's ELF; 37 and 77; `ram_only: PASS`; `stack_room` ok; `check_private` PASS.
- [ ] Unit suites with the user's games (step 5, debianai, `G/unit.sh`): every suite passes; read every SKIP.
- [ ] The scan (step 8, debianai). First the gate's harness (`G/scan`): offset `$1FFC` out of the hash in both cores (as `D/way12/run12.sh`
  does), and a counter for a CHBASE write in line 260 in v0.4.2's instrumented core; v0.4.2's 852 runs again with them. Then the mended core
  with 1.5's constant put back: **656 of 852 runs byte for byte v0.4.2's, 196 named by v0.4.2's counters (1.1: 179, 1.7: 6, 1.8: 11)**, none
  without a reason; `hit_f` 0; the dot's count per game as the design's (Castle Crisis, Zaxxon, no third).
- [ ] The bench (step 6): `sim`, then `altirra`, then `video`: 0 unexpected results each.
- [ ] The lockstep (step 7, hal9000): the runbook's 23 runs and two more (the right slot with `X.CAR`; Review Focus 2: game, ESC, game, RESET).
  Each shows what the runbook's table says, but `late12`: `$9FFC` reads `$01` (not `$FF`), and the game goes on; `resetfill` goes on; RESET then the button: the menu by itself; the right slot: refused, D0-D7 driven in 0 reads with S4 low.
- [ ] A failure: stop, find the commit by building the commits between (the simulation, not a cart), report; no mend of a mend without the reason found.

### Task 9: The record

- [ ] `docs/TEST-LOG.md`: v0.4.2.1's row and counts (the UF2's md5, "on no cart"); the README's changelog; the manual's PDF (`tools/mkmanual.py`);
  UF2, ELF and map to `C:\Users\grimm\Documents\A8PicoCart-builds` and `build\`.
- [ ] `docs/HANDOFF.md`: the state; questions 5 to 7 answered by the session on the user's word, each call named; the new questions (which hang;
  the dot in Castle Crisis; what to try at the first flash; serial `F`'s 125 MHz half; K9; the review's set-up on hal9000, which stays until then: a later bisect needs it; the eight junctions);
  the reference ELF's line in "Where things are". Commit.

### Task 10: The three big documents

By `D/docs/REPORT.md`, one after the other, `lnk.py` and `check_private.py` after each step, a line that leaves going word for word into that
document's one history page (`kept.py` proves it):

- [ ] `docs/TEST-LOG.md`: `D/docs/testlog-step.patch` (re-made if Task 9's row moved its lines). Commit.
- [ ] `tests/README.md` (about 50 lines written back first; "What changed, by version" to history). Commit.
- [ ] `docs/400-800-PORT.md` (finding 24 keeps a one-line stub; the 46 names that stand nowhere else stay findable). Commit.

### Task 11: The whole branch, read once more

- [ ] `git diff v0.4.2..HEAD -- source tests tools` against the design by two fresh reviewers (the firmware; the tests and tools): nothing that
  the design doesn't name; every comment true. What they find is mended and proven by the part of Task 8 it touches.
