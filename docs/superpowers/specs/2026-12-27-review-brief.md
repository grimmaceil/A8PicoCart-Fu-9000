# Review of v0.4.2: the brief for a Fable session

2026-12-27. The user: "v0.4.2 is good. wrap up all the document updates and handoff for a new fable review session". v0.4.2 is published and on both carts. This page is
all a reviewer needs beside [the hand-off](../../HANDOFF.md); read that first (rules, decisions in force, what is settled).

## What to do

**Find faults, prove them, write them down. Change no code:** the user decides what is mended, after the report.

1. **The code since v0.4.1:** `git diff v0.4.1..v0.4.2 -- source tests tools`, 1,841 lines added, 590 of them made by tools (`a5200/a52_tab.c`, `a5player.h`, `a52_bios.h`). The finished 5200 code has had no review of its
   own on record; the 16K start had one (five agents, one of them trying to refute it).
2. **What can go:** the user, 2026-12-26: "the overall codebase can be compacted too". Whole firmware: dead code, a thing written twice, comments that tell history instead of the why. Bytes or lines each would save.
3. **The documents:** a statement in README, manual or release page that the code doesn't bear out. The biggest to shorten: `400-800-PORT.md` (3,900 lines), `tests/README.md` (2,500), `TEST-LOG.md` (800).

## Where to look first in the 5200 code

`FW` = `source/Pico VSCode Project/a8_pico_cart`. The design: [2026-12-26-atari5200-design.md](2026-12-26-atari5200-design.md); the way a field goes: [DEVELOPMENT.md](../../DEVELOPMENT.md#atari-5200-games).

| Where | Why |
|---|---|
| `FW/cart_engines.h`, `emulate_a52` | core 1's loop: 37 cycles from PHI2 to the byte on an XL/XE, 77 on a 400/800 (the videos' loop: 20 and 49). The page turns at `$BE00`, `$BF00`, `$BFF6`; `$D5EF`, the cartridge off the bus |
| `source/Atari Boot ROM/a5player.asm` | the Atari's 6502: the start, RESET, the way out |
| `FW/a5200/a52.c`, `cpu52.h` | the 6502, the field's two outputs, the waits before WSYNC (one fault of that kind was found by the user: Galaxian's text) |
| `FW/a5200/a52_open.c` | sizes, one chip or two, Bounty Bob's banks, `/5200-ROM`, the seven games known by CRC |
| `FW/session.c`, `memmap_custom.ld` | shared with every console, the music and the videos: the arena from its start on, the set `.ov_a52` in the games' slot |
| `A8PicoCart.asm`, `BASICOff`; `atari_cart.c`, `MEASURE_SETTLE_MS` | the 16K fixes: every XEX and tape, every power-on |

**Never tested, in no simulation and by nobody on record:** RESET and the cart's button during a 5200 game; NES, Game Boy, 2600, Master System and music on a machine with 16K; the picture of a video there
(it runs, nobody looked); a CAR 5200 file named `.BIN` or `.ROM` from the menu; a PAL machine with a 5200 game.

**Looked at already, no fault:** the path in `own_bios` (32 bytes: the short name always fits); `emulate_atr400_ras`, the one name `engine_identity` calls DIFF against v0.4.1 (three stack slots changed places, 272
lines and 61 cycles as before).

## Not findings

What the hand-off lists as settled, shelved or decided: the clock (214.3 / 107.1), the 2600's sound, Ali Baba, the open licence points, 8K machines, saves, the missing short log, the XEX memory warning.
And what the user's machines showed working, all 25 games of the 5200 on the carts among it (the 800 with 16K, the 800XL): their result stands above any emulator's.
**The music player's sixth picture is a surprise: not a word about it to the user, in the report either.**

## How to check

- **Heavy work goes to the network machines**, agents' runs too: `hal9000` first, `debianai`, `benchvm`; logged in `~/.atari-bench/runs.log`, one run at a time, other projects use it as well.
- The unit suite: `python .superpowers/remote.py NAME 295 "bash tests/run_tests.sh"`. The others: `python tests/bench.py sim|altirra|video --uf2 F --map M --hosts H` (`H`: `..\A8PicoCart-release\.superpowers\bench-hosts.json`; `video`
  also `--runs .superpowers/fw042/runs.txt`). The published build with its map: `.superpowers/fw042/`; its results: [TEST-LOG.md](../../TEST-LOG.md#v042-atari-5200-games-a-start-with-16k).
- The whole cart with a 5200 game in the simulator: `.superpowers/a5200-build/ls.sh`; against atari800: `all.sh` there; the stream in Altirra: `alt/alt52.py`. On hal9000: the hand-off, "Small ones".
- No flash, no push. The diag session works in `A8PicoCart-diag`, branch `diag`: leave it.

## The report

`docs/superpowers/specs/2026-12-27-review-findings.md`, the worst first. For each: the file and line, what goes wrong with which input on which machine, how it was proven (a run, not a reading alone; if it was only read, say so), the
smallest mend and its size in lines. Then what can go, with its size. A second agent tries to refute each finding before it is written down. To the user: the count, the worst three in plain words, and which need their machines.
