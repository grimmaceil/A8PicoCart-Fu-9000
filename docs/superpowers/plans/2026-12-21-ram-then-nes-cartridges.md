# The Pico's RAM back, then NES cartridges from flash: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Carry the cart's RAM recovery on in this fork (the cart's line stopped at v0.3.19; the user, 2026-12-21: "Merge the forks so we can make the space needed for the nes emulator"), use the room to make the emulator faster, then play bank-switched NES cartridges read in place from flash: Contra (mapper 2), Super Mario Bros / Duck Hunt (66), Tetris (1). The stream code becomes modular where this work opens it.

**Architecture:** Each stage ends on the user's machine. **A**: `cart_ram` becomes the arena (`arena.h`: one layout a session, the NES one of them), malloc goes, `atari_cart_main` moves to flash, RAM code is loaded by state. **B**: a measuring build (the chip's flash-cache counters, a time split), then the cheap cycle options. **C**: the emulator's picture, sound and line code run from RAM in a NES session. **D**: the cartridge engine: a 2-byte sector table and a read check at open, a flat program view and a graphics view over flash, mappers as a table. **P**: the picture one to one (224 lines NTSC, 240 PAL). **E**: one virtual pad, raw inputs, one 6502 player. **F**: `fs_map` from flash (the riskiest RAM step) and the first plan's open items.

**Tech Stack:** as the first plan's (`2026-12-19-nes-grey-first-build.md`): C11/C++17 on the Pico SDK 1.5.1 in WSL `Ubuntu` (`BUILD_DIR=~/nes-build ./build.sh`), MADS via `tools/mkrom.py`, host tests (`tests/run_tests.sh`), the simulations (`tests/sim`, `tests/video`) through `tests/bench.py`.

**Specs:** `docs/superpowers/specs/2026-12-19-cart-ram-shrink-design.md` (§6-§9, §13: stage A), `2026-12-21-nes-cycle-budget-notes.md` (stages B, C), `2026-12-21-nes-mapper-engine-design.md` (stage D; approved by the user 2026-12-21 with the gate below; its last section holds what the survey settled). The survey this plan rests on, with a checker's verdicts in each file, and the plan's own review: `.superpowers/survey-2026-12-21/` (git-ignored): `survey-ram-map.md`, `survey-arena-users.md`, `survey-unload-share.md`, `survey-mapper-sites.md`, `survey-stream-seams.md`. A task's brief names the survey file and section it starts from. `FW` = `source/Pico VSCode Project/a8_pico_cart`.

## Global Constraints

The first plan's Global Constraints hold but for the four this plan changes on purpose:

- "Scope is 30 pictures a second in grey and nothing else": stage D adds mappers, stage E a second and third button (Joy2B+).
- "The cart's own files change only where the NES needs a hook": stage A edits the cart's own code (`atari_cart.c`, `bigcart.c:55`, `:301`, `flash_test.c`, the linker script): the cart's RAM work is carried on here.
- "All `$D5xx` writes ... in blank lines": Task P2's split write (one `$D5F4` a field at cycle 107/108 of scan line 199, then 6-7 RAM bus cycles before ANTIC's line-200 fetch; on a 400/800 core 1's next sample about 38 cycles late, in a RAM cycle, as the field-end write's) and Task E4's stick write in every line's horizontal blank (each with its own count and proof).
- "Videos keep `vplayer`": until Task E5.

New here:

- **v0.3.19 is the baseline, tested to release-candidate level** (the user, 2026-12-21). What it showed working is not retested; a step retests what it touched. The identity reference stays the cart's own build of v0.3.19 (`~/nes-ref19-build`), list `L` as in the first plan.
- **Pins first.** Before any build goes on the cart: `tests/engine_identity.py`, the firmware simulation with every pin watched (`tests/sim/video_run.sh` with `NES_ROM`, `NES_ROM2`: every pin line `{13-20, 26, 27}`), then the bench runs the task names.
- **`cart_engines.h`, `bank3_engines.h`, `bc800.S` are not edited** in any stage. No instruction of a pinned function may differ from the reference, bar what decision 5 names (`emulate_atr400`'s known three stack slots are gone since Task MOVE: it is v0.3.19's own again). Stage A's allowed differences are of two kinds only, each listed by name in its task: **literals** (an address word moved: Task A1's nine) and **callers** (the same body, called from another place: Tasks A3, D1).
- **One change a flash**: each task that changes the firmware is its own `v0.0.x` build (next: v0.0.4), its UF2 md5 said before it is copied; flashed over serial (`B`) onto the NES cart only, the cart out of the Atari. **After every flash, before the cart leaves USB: `?` answers** (the next flash depends on it).
- **The gate of stages B-E** (the user, 2026-12-21): identity, the pin-watched simulation with both NES ROMs, vsim `source=nes`, the bench; then on the 800XL two minutes of real play of the step's game(s): **0 underruns** in `/NESTIME.TXT`; the mean busy time is recorded beside the last build's, no bar on it. **The gate of stage A**: identity (literals and callers only where the task names them), the pin-watched simulation, the bench runs for what the step touched, then the user's machines with the short list the task gives.
- **The scene**: one game and place in it, written in TEST-LOG by the file's size and CRC-32, played for every measurement from B2 on. Host pictures are kept under `.superpowers/` (git-ignored), never committed.
- **Tight code, dense comments** (in every brief for an agent that writes code): the fewest lines and layers that do the job, no wrappers or helpers for their own sake, no defensive checks the hardware can't produce, smallest types, flags as bits, constants in flash; speed, not style; comments carry the why, the timing, the hardware.
- **Behaviour is the documented or measured hardware's.** A mapper task starts by reading the NESdev page for that mapper and writing the model from it (the survey's mapper facts are from memory and marked so); a device task (trak-ball, Joy2B+) starts from a reference or a dump of the user's own unit.
- **ROMs never in the repo, nor anything made from one.** A test names a game by size and CRC-32 only and prints SKIP without the file: Contra (U) 131,088 `C50A8304`; Super Mario Bros - Duck Hunt (U) 81,936 `666EE28E`; Tetris (U) [!] 49,168 `0DD66846`. Files are read from the user's NES folder, read only.
- Each task: an implementer from a written brief, then a reviewer; the controller pushes `origin nes` only after a clean review. No task starts before the one before it has passed its gate, unless the plan says otherwise (stage E's order is in its heading). **While the user is away, the hardware part of a gate may queue** (2026-12-21): the next task's software and simulations go on, each build kept with its md5; the user flashes and checks the queued builds in order, and a failure stops the queue: later builds are rebuilt on the fix.

## Decisions the user still owns (my recommendation is what the plan does)

1. (Built as recommended: Task A0.) **The identity check's rule for stage A.** Moving a session's place changes an address word in nine pinned functions, and moving `atari_cart_main` to flash changes who calls six; the script reports both as `DIFF`. Recommended: it gains two verdicts, `literals` and `callers` (Task A0), and each task accepts exactly the names it lists. This changes the gate's tool, so it is the user's call.
2. (Built as recommended: Task A1.) **Open disks are forgotten, not closed** when another session starts (the RAM design's rule, §6: `mountedATRs` moves into the arena; every disk write is already synced at once). A behaviour change in the cart's own code.
3. **A video's key stop with the one player** (Task E5): with raw inputs only, the stop is decided on the Pico and videos would need the trace build (`A8_LOG=1`, the default) as the NES does.
4. **The licence** (GPL-2 with the NES core) before anything is published: unchanged from the first plan's Task 8. (Corrected 2026-12-22: InfoNES v0.93J is GPL version 2 only, pico-infones' and pico-infonesPlus's changes GPL version 3; still the owner's: `docs/history/SESSION-2026-12-21-NES.md`, "The licence question".)
5. (Built as recommended: Task E4.) **`vt_irq` changes in Task E4** (core 0's interrupt handler, never on the bus, but one of the 34 pinned names): from E4 on its difference is accepted by name, with `emulate_video`, `emulate_video_ras`, `video_core1` still `same`.
6. (Built as recommended: Task E4.) **Where a port's device and an encoder's speed are set** (Task E4): recommended, keys in the session, read from the raw record on the Pico, kept for the session; the menu ROM stays byte-identical. Keeping them across sessions (a file, a menu page) is a later choice.

## Where the RAM stands and what each step gives (the survey, counted from the v0.0.3 map)

| | Free main RAM, one block |
|---|---|
| today (v0.0.3; v0.3.19 had 16,704) | 9,056 |
| A1 the arena, 97,252 bytes, `mountedATRs` in | **43,756** (v0.0.4, counted) |
| A2 malloc out (3,080) | about 46,556 |
| A3 `atari_cart_main` and its 76 own veneers to flash (7,700) | about 54,256 |
| A4 RAM code by state (7,896 less new veneers) | about 62,150 |
| A5 data by state (to be counted; the NES core's 7.4K and the disks' buffers the largest) | more |
| P2 the picture 1:1 (the NES row about 107,200: a second slot a field) | about 52,200 |
| C1 the NES's RAM code (12.1 KB and its veneers), there in every state | about 39,800 |
| after stage D (the NES row less 4,938: the piece, graphics copy and list go, a 4,098-byte list comes) | about 44,700 (INFERRED) |
| F1 `fs_map` from flash (53,248), only when a feature needs it | about 98,000 |

If the 6502 set joins C1 (17.4 KB at -O2), the last three rows are that much lower.

---

## Task 0: v0.0.3's files, before anything else is flashed

**Superseded 2026-12-21:** v0.0.3's own files were never written (the drive's were v0.0.1's); v0.0.6's took their place, read with v0.0.9: `/VIDTRACE.TXT` 9 entries every field with the six input writes (the input path proven on hardware), `/NESTIME.TXT` 478 fields, 0 underruns (TEST-LOG, v0.0.4's and v0.0.9's rows).

Every NES session's normal end rewrites `/NESTIME.TXT`, and `/VIDTRACE.TXT` is written only at the start after the cart's button (or a fault) in mid-session; a normal end clears the trace. So one session gives one file.

- [ ] The user, on v0.0.3 in the Atari: a game ended with ESC; then a game ended with **the cart's button in mid-game**; then the cart to USB.
- [ ] Copy both files into `.superpowers/hw-2026-12-21/` and their figures into TEST-LOG: the histogram (frames drawn and not), underruns, and from the trace its `bus` line and **9 entries a field with the six input writes** (the hardware proof of the input path). Back the drive up. No build.

## Stage A: the RAM

### Task A0: the identity check can say "literals" and "callers"

**Files:** `tests/engine_identity.py`; `tests/README.md` (one paragraph).

- [x] `literals`: the two bodies have the same instructions in the same order with the same sizes and pc-relative offsets, and differ only in literal-pool words; each differing word printed (`symbol+old -> symbol+new`, or the plain numbers). `callers`: the body `same`, the set of `bl` callers differs; both sets printed. `same` and `DIFF` keep their meaning; the exit code is non-zero for `DIFF` and `missing` only.
- [x] Prove it on what exists: HEAD against `~/nes-ref19-build` still gives 33 `same` and `emulate_atr400` `DIFF` (its instructions differ); a scratch ELF with one `cart_ram` offset changed gives `literals` for that function alone.
- [x] Commit. No firmware change, no flash. (604c6ec and the test's follow-up; review clean. A reviewer of a later task checks the printed words, not only the names: any literal-pool word that differs says `literals`.)

### Task A1: the arena (`arena.h`), a session's places at a time

**Steps 1-5 done 2026-12-21** (5a9745e, bdf2d4a, 420de54, 66582f0; each reviewed clean): v0.0.4, UF2 md5 `04e1ed99`, free RAM 43,756; identity exactly the nine `literals` and `emulate_atr400`'s known DIFF; `video_run.sh` 31/31 PASS with the pins `{13-20, 26, 27}`; the bench 503 runs, 0 unexpected. The two decision-2 sequences could not be scripted (the bus simulation runs no command sequence and the reader needs core 1); `drivetest` and the mounts run the new unmount path. Step 6 waits for Task 0 and the user.

**Start from:** `survey-arena-users.md` (its proposed `arena.h` in full, the file:line list, the nine functions and their words), the RAM design §6.

**The layout** (bytes from the arena's start; the symbol keeps the name `cart_ram`, which the simulations and `bc8_preflight` find by name; its size becomes `ARENA_SIZE`):

| Place | Offset | What |
|---|---|---|
| the cartridge engine | 0-68,928 | as today (`BC8_*`); the XEX's list and the CAS's file at 0 |
| `AR_BANK3` | 68,928-85,312 | bank 3's RAM, **fixed after the engine**, not "the arena's last 16K": no later layout moves the word in three Atari engines |
| the video | 0-71,792 | as today: windows, ring, image, stream, file |
| `AR_VT` | 71,792-88,216 | the trace, **fixed after the video's file**; it lies over bank 3's RAM as it does today (only the video engine and `vt_irq` write it) |
| the NES | 44,352-71,620 | the emulator's RAM (26,920) and `bc_env_t` (348) where a video has its stream; above the trace, 88,216-97,252: the piece, the graphics copy, the sector table (stage D replaces these three with its tables) |
| the menu | 0-18,380 | folder list, `search_dirs`, the probe's log; the reader from 18,380 up; K's self-test in `AR_BANK3` |
| the disks | 18,380-30,052 | `mountedATRs` (600, in from its own array), ATX, BASIC's image; `prn_scan` at 0 |
| the sled | 0-8,192 | until the 6502 writes `$D5DF` |
| USB | 0-32,768 | as today |

`ARENA_SIZE` = 97,252 (`A8_LOG=1`), each session's `_Static_assert` beside its places in `arena.h`; no `*_AT` into the arena anywhere else.

**The nine pinned functions whose literal words move** (and no instruction): `emulate_video`, `emulate_video_ras` (3 words each: the trace's `seq`, `mstd`, `seen`), `video_core1` (1), `vt_irq` (2), `emulate_reset_sled_ras` (1), `emulate_bank3` (2), `emulate_atr400_b3` (2), `bank3_selftest_loop` (1), `ram_probe_loop` (1). Any other pinned function not `same`, or an instruction changed in these nine, fails the step: put the place back and find another way (GCC re-laid `emulate_atr400` once for an unrelated edit to `atari_cart.c`).

- [x] **Step 1: `arena.h` and the NES and video rows.** The header with every place and assert, included by `atari_cart.c`, `bigcart.c`, `flash_test.c` only (it needs `video.h`, `ff.h`, `atari_cart.h`, `bank3.h`, `nes_video.h` before it; `nes_video.h` itself must not include it: the emulator's files and the host tests include `nes_video.h` without `ff.h`). `NES_DATA_AT` (`nes_video.h:32`, one user at `atari_cart.c:2268`) is deleted; `nes_open`/`nes_run`, the video's places and the trace (`atari_cart.c:1423-1427`, `:2085-2098`, `:2268-2274`) take theirs from `arena.h`. The array keeps 131,072 for now. Build; identity: the four trace users `literals`, the rest as before. `tests/run_tests.sh`, vsim (`tests/video/vsim.c:270`), `video_sim.mjs:1092`. Commit.
- [x] **Step 2: the cartridge, the feed, bank 3.** `AR_BANK3`; `bank3_prepare` loses its size argument, `bank3_image_size` goes, `loaded_size` stays only as the CAS's size handed to `bigcart_feed_ram` (`atari_cart.c:1064-1065`, `:1290-1325`, the four callers); `bigcart.c:55`, `:301`; `bus_sim.mjs:381`, `:2651`, `:2879`, `:3978`, `:4007`; `test_bigcart.c:229`, `:260`. Identity: `emulate_bank3`, `emulate_atr400_b3`, `bank3_selftest_loop` `literals`. Commit.
- [x] **Step 3: the menu, the reader, the probe, the sled, the disks, USB.** Their places (`atari_cart.c:207`, `:299-303`, `:780-796`, `:874-920`, `:1226`, `:1309`, `:1820`'s assert into `arena.h`, `:2431-2464`, `:3047-3051`; `flash_test.c:54`; BASIC's place in `bus_sim.mjs:394`, `:3996`). `mountedATRs` into the arena; `unmount_drives` only sets `num_drives = 0` (decision 2: the reader's state, a cartridge's views and a CAS's file then lie over the old FILs, and an `f_close` on those bytes is the fault to avoid). Identity: `emulate_reset_sled_ras`, `ram_probe_loop` `literals`. Commit.
- [x] **Step 4: the array shrinks to `ARENA_SIZE`.** The two externs; the tests' own 131072 / 104K / `0x1A000` numbers; the feed's white box reads 512 pages of `cart_ram` (`bus_sim.mjs:303`, `:413`, `:3980-3984`): its pages limited to `ARENA_SIZE / 256`, the fill not past the array (it would land on `boot_rom`); the stale comment at `tests/sim/run_all.sh:349-350`. Build v0.0.4. `nm`: free RAM about 43.4K (the number into TEST-LOG). `ram_only.sh`, `stack_room.sh`, `check_private.py`.
- [x] **Step 5: the simulations** (every session's place moved, so one run a session, no more): the pin-watched `video_run.sh` with both NES ROMs; through the bench queue the sixteen bus runs the cart's trial merge used (the XEX feed on both machines and with bank 3, Remember, bank 3 launches, 16K carts, disks, tapes), a video, the reader, one `sled` run, one probe run, one K self-test run (400/800), `usb_sim.mjs cmd=F`, and the two sequences for decision 2: mount (not started), reader, mount, start; mount, cartridge, RESET, mount.
- [x] **Step 6: the user's machines**, v0.0.4 (checked inside v0.0.6, 2026-12-21: all good, one bad 800XL start fixed by reseating). Five of the nine moved words run only on a 400/800, so **on the 800**: a menu start (the probe's RAM line), K on (the self-test), a cartridge and an XEX with bank 3, a disk with BASIC and bank 3, the cart's button from a running program (the sled), the button in mid-video and then `/VIDTRACE.TXT`. **On the 800XL**: a cartridge, a disk, an XEX, a video, the reader, a NES game, the cart's button. Commit, push.

### Task A2: malloc out

**Files:** `atari_cart.c` (`stristr`, `:408-411`, its one caller at `:453`: the two `strdup`/`free` become a case-blind compare in place), `CMakeLists.txt` (`PICO_HEAP_SIZE=0`).

- [x] Host test first: the search's compare on mixed case, an empty needle, a needle longer than the name. Then the change; **the map must hold no `__malloc_av_`** (Task C1 links code where the heap would grow). If a library still pulls malloc in, stop and say which: C1 then needs another answer.
- [x] Identity as after A1. The menu's search in the bus simulation (one run). v0.0.5 on the 800XL: a search. Commit, push.

### Task A3: `atari_cart_main` to flash

**Start from:** the RAM design §7; `survey-unload-share.md` (76 veneers are its alone; the clock is raised at about `atari_cart.c:3014`, `measure_bus_timing` at `:3037`).

- [x] Take `atari_cart_main` out of the time-critical section. The flash clock is already raised only inside RAM functions (`bc8_enter`, `bc_xex_enter`: `bigcart.c:325`, `:533`); the simulation's "flash code ran at the fast divider" trap must stay silent in every A1 Step 5 run that starts a session (rerun those: this task touches each start).
- [x] Identity: `callers` for exactly `emulate_boot_rom`, `emulate_boot_rom_ras`, `measure_bus_timing`, `ram_probe_loop`, `bank3_selftest_loop`, `emulate_reset_sled_ras` (called through a veneer now, not by `bl` from `atari_cart_main`; the check counts direct `bl` only, so the set may print as `['atari_cart_main'] -> []`: the reviewer reads the printed sets); everything else as after A1. `stack_room.sh` (its 1,312-byte frame stays on the stack). Free RAM about 54K.
- [x] v0.0.6 on both machines: A1's Step 6 lists (each start path moved). Commit, push.

### Task A4: RAM code by state

**Done in software 2026-12-21** (4ec1eae, 3de7103, 09eadad, 4834017; review clean): v0.0.7, md5 `1d1e5984`, free RAM 62,980; identity the A3 baseline exactly; bench 505 runs, 0 unexpected; `video_run.sh` 31/31; `usb_sim` `?`, `B`, `F`, `T` pass. GCC re-laid `emulate_atr400_ras`'s stack slots when `ov_load` sat inside `nes_open` or the USB mode: the loads moved to the call sites (a later edit to `atari_cart.c` can trigger it again: identity after every edit). Open (minor, the review): a misread ACTIVATE after a disk's OPEN_ITEM with no MOUNT on a 400/800 with bank 3 would run `emulate_bank3` from whatever run set is loaded (needs two misread command bytes): one guard line, in Task A5.

**Start from:** the RAM design §13; `survey-unload-share.md` (the sets and their bytes, the never-unload list, the checker's holes).

**The sets** (this build's sizes): resident 1,616 (the SDK's flash writes and mutexes, the fault path, `bc_ssi`, `bc_leave`, `bc8_preflight`); the menu slot 4,360 (boot ROM loops, the scans, the probe, the self-test, the reader, the sled); the run slot, one of: cartridge 1,004, feed and bank 3 1,088, disks 1,608, video and NES 1,716; USB 3,460 and setup 716 in the menu slot's place before the menu is up. One loader, `ov_load(set)`: one `memcpy` from the set's flash copy to its slot (it replaces the three copies at `atari_cart.c:3044`, `flash_test.c:116`, `:324`).

- [x] **First, `tests/sim/usb_sim.mjs` gains the `B` command beside `?`** (today nothing tests it, and a wrong first load loses serial flashing: the cart would have to be opened). Commit that alone.
- [x] **The linker script only.** The sets are chosen in `memmap_custom.ld` by the input-section names that exist (`.ram_deferred.<function>`, `.time_critical.<function>`), the menu and setup functions matched before `.data`'s `*(.time_critical*)` (`:131`); load addresses in flash, overlapping run addresses a slot. §13's `__ov` macro and its `bc800.S` line are not used: the three engine files are not edited. Every pinned function keeps its instructions and its alignment inside its set.
- [x] **The simulation follows**: `bus_sim.mjs:3975-3976` (the white box loads the engine's own set from its load address), `:1148`, `:2581`, `:3653` (a function's range from its set's section; with sets at one address a pc no longer names one function).
- [x] `ov_load` at: `atari_cart_main`'s start (setup, then the menu; the clock is raised before `measure_bus_timing`), before `tusb_init` on a USB boot, each command that picks a run state, `video_open`/`nes_open`. Never between `bc_ssi` and a loop. A set holding `vt_irq` is replaced only with `SIO_IRQ_PROC0` off (`video_run` and `nes_run` both remove the handler first: keep that order).
- [ ] Gate: identity; the pin-watched simulation; one bus run a run state and the USB runs (`?`, `B`, `F`); free RAM about 62K. v0.0.7: flash it, **prove `?` and `B` on the cart before it leaves USB**; then A1's Step 6 lists. Commit, push.

### Task A5: data by state

**Done in software 2026-12-21**, but for the NES core's statics: the count (`A5-count.md` in the ledger's folder); the guard, 648794f (v0.0.8, md5 `04be5485`); the moves, 641968c-3f0ed8d (v0.0.9, md5 `97371a14`, on the cart 2026-12-21): TinyUSB's `.bss`, ATR mode's own, a video's own and the menu's work area into the arena, free RAM 62,980 -> 69,520. **The NES core's statics are not moved** (the step after B3 and D2: still open).

The user, 2026-12-21: "Disk, printer, cassette, xex loaders and Atari specific rom engine isn't needed in the menu, video player or emulators. It could be loaded on demand or unloaded when not needed." A4 does that for their RAM code (a run slot holds one of: cartridge, feed and bank 3, disks, video and NES; none of them in the menu). Their flash code costs no RAM. This task does it for their **data** outside the arena: statics that are alive in one state only move into that state's arena row, where another state's data lies when it is not.

- [ ] **Count first** (no build): from the map, every `.bss`/`.data` object by the one state that uses it. Known so far: the NES core's 7,045 of `.bss` and 418 of `.data` (dead outside a NES session); `atr_buf` 3,072 (the disks' sector, the print text, Remember's record: its users decide whether it is one state's); the disks', printer's, cassette's and feed's own statics; TinyUSB's 2,377 (dead on every Atari boot). The list with bytes and the state goes into TEST-LOG and decides the steps below; an object two states share stays where it is.
- [ ] **The Atari engines' statics** (disks, printer, cassette, the feed, the cartridge engine) into their arena rows, a state a commit. An object a pinned function names (`atr_win`, `cart_d5xx` and the like) moves only if that function then differs in `literals` alone; otherwise it stays.
- [ ] **The NES core's statics** into the NES row, only if `step()` and the picture code compile no slower: upstream's globals are reached through literals today, and option 2 (B3) gives `K6502.cpp` one base; counted in the disassembly before it is kept. So this step comes after B3.
- [ ] Gate: stage A's; one bus run for each state whose data moved; the user's machines for those states. Free RAM into the table above.

---

## Stage B: measure, then the cheap cycles

### Task B2: the measuring build (core 0 only)

**Done 2026-12-21** (081f14c, f99a53d, f1cb7a0): v0.0.10, md5 `4c609e50`; `/NESTIME.TXT`'s split (the flash cache's misses, the frame's time in parts); checked on hardware inside v0.0.14.

**Start from:** the cycle notes, "What to measure on hardware first".

- [ ] `ns_frame` reads and clears `xip_ctrl_hw->ctr_acc` and `ctr_hit`: misses a frame, summed apart for frames drawn and not (vsim shares `ns_frame` and models only the timer: it gets `xip_ctrl_hw` as zeros). The 1 us timer around: the picture (`InfoNES_PreDrawLine` to `InfoNES_PostDrawLine`); `nes_blend` and `nes_pack` in `ns_line` with the wait between them taken out, as `ns_t0` does; the sound, through a hook in `nes_video.h` around `InfoNES_pAPUHsync`'s call (`InfoNES.cpp:1191`; `UPSTREAM.md` gets the edit); `ns_frame`'s wait. Five more lines in `/NESTIME.TXT`: `NES_TIME_TEXT` (640 for 626 today, `nes_video.h:62`) grows to the new worst case with the comment's count; `tests/test_nes.c` for the text.
- [ ] The gate; on the 800XL two minutes of **play** of the scene. This is the number stages C and D are judged by. Commit, push.

### Task B3: options 1, 2 and 5 as one build

**Done 2026-12-21** (3eb15fe, 33532f1, a31315d): v0.0.11, md5 `014adbfb`; host pictures and sound byte for byte after the reference was refreshed; `step()` 21,972 -> 19,700 bytes; checked on hardware inside v0.0.14.

- [ ] **1** `InfoNES.cpp` (`InfoNES_DrawLine`): clear the sprite buffer and merge only when the scan found a sprite; `UPSTREAM.md`. **2** `K6502_rw.h:80`: `__builtin_expect(wAddr >= 0x8000, 1)`; `-fno-data-sections -fsection-anchors` for `K6502.cpp` alone. **5** `nes_pack` two pixels a 32-bit word (line buffer and `ns_keep` aligned to 4).
- [ ] Host: refresh the host's reference pictures from the build **before** the change (the survey found them stale), then pictures and sound byte for byte after; option 5 against the old packer on 200,000 random lines as a test.
- [ ] The gate (option 2 moves one file's variables: identity matters). 800XL: the scene; the split and the misses beside B2's. Commit, push.

### Task B4: option 3, its own build

**Done 2026-12-21** (42501ac, 75a9028): v0.0.12, md5 `96040417`; a press a field sooner; kept: v0.0.14 showed 0 underruns on the 800 and the 800XL.

- [ ] `nes_session.h:112`: `ns_frame` waits two fields ahead, not four (one field less from press to screen). It saves no cycles and is the one option that can add a repeated field, so it is not mixed with B3. vsim `source=nes`: a press's field against the frame that uses it; its slow and underrun cases. The gate; if the 800XL shows underruns B3 did not, it is reverted. Commit, push.

---

## Stage P: the picture one to one (the user, 2026-12-21: "Match the nes lines 1 for 1")

**Start from:** `.superpowers/survey-2026-12-21/survey-overscan.md` and its checker's verdicts. NTSC: 224 Atari lines show NES lines 8-231 (what an NTSC TV showed); PAL: **239** lines, NES 0-238 on scan lines 8-246 (ANTIC's last hi-res line, 247, cannot be mode F while playfield DMA stays on: the Altirra hardware manual 4.6), chosen at session start from `MACH` bit 0. Full width, the scaler across (256 to 160) as today. Core 1's engine unchanged: a field is split over two window slots by the engine's own field step.

### Task P1: `PRIOR` once a field, `COLBK` once (the cycle notes' option 6)

**Done in software 2026-12-22** (f613714, f0c146c, 62e46f5; review clean): v0.0.13, md5 `e8e38ba5`. The line loop 60 -> 44 cycles (20 free a line), AUDC1 at 108; the player's pages 30 -> 57 bytes free. A core 0 fault in a NES session now freezes the picture grey, not red (the player no longer reads `COLBK`): the user's call.

- [ ] `nplayer.asm`: `PRIOR` from the cart once a field (an underrun replays a field with its own value), `COLBK` 0 in `rinit`; the four instructions leave the line loop (16 of 60 cycles a line back; about 27 bytes of the RAM image back). The blank lines of a GTIA 10 field change from `$41` to the field's value (`video.c:52`): shown in vsim and on the screen before it is kept (the border stays black: `COLPM0` is `$00`).
- [ ] vsim (the exact-cycle check becomes AUDC1 at 108; `PRIOR` once a field also on a replayed field and after a resync); the gate of stages B-E. Its own build.

### Task P2: 224 lines (NTSC), 239 (PAL), a field over two slots

**Done in software 2026-12-22** (design `P2-design.md` reviewed adversarially and revised first; 94516f9, e023a94, ad39429; review clean): v0.0.14, md5 `d34fee0e`. The top views stay the 8K windows; each bottom view is a 2,376-byte block above the trace; core 0 writes the display list (NTSC 234 bytes, PAL 248) once into all eight views; `vid_build_field` builds the whole field into the top slot and records 201 on go to the bottom slot. Arena 106,756, free RAM 60,416. Identity 34 same against v0.0.13. `video_run.sh` 32/32 (a PAL NES run added), bench 506 runs, 0 unexpected. Known limit: a `$D5F4` core 1 missed or counted twice would swap the halves until a RESET (the count says it cannot happen; the 5-byte field-end tag check does not fit page 0's 4 free bytes: back on the list when E3 re-plans the pages). The player's pages: 28 bytes free (page 0: 4, page 1: 24).

- [ ] **First vsim**: its `dma()` hard-codes picture lines 32-223, the LMS lines 32/134 and the JVB at 224 (`vsim.c:680-686`): taught the taller display list before it can prove anything.
- [ ] **The 6502**: the display list (234 bytes) for 224/240 mode F lines starting at scan line 16 (centred); the split write (`$D5F4`) at cycle 107/108 of the last top line, where `sta PRIOR` stood: 6-7 bus cycles not the cart's follow it before the next window fetch (counted; the 400/800's next sample about 38 late in a RAM cycle, as today's field write). The split step 57 of 63 cycles before its WSYNC (a `bit VCOUNT`/`bpl`, no flag), the loop entered at `stepb`. About 55-60 bytes of RAM image: P1's plus the 30 free; the image stays two pages (core 1 takes its page from data bit 0). After every `VID_START` the 6502 reads the slot's tag and steps once more if it says bottom.
- [ ] **Core 0**: two pairs of slots, each linked top -> bottom -> top; field n+1 published by one store (`bottom(n)->next = top(n+1)`); `vid_ready` held past any `seq`; progress read from top(n+1)'s stamp, not `vid_seq`; record 0's +6 the top/bottom tag. A NES records builder (`PRIOR` on lines 16-239, the two ranges, AUDC2-4 of the line before the split in the bottom slot's record 0). Row r = NES line 8 + r: `nes_blend`, `ns_keep` (512 B) and the line map go. The NES row re-laid around the fixed trace and bank 3: about 107,200 (the arena grows about 10K; no pinned word moves).
- [ ] **Proof**: identity (core 1 `same`; the trace and bank 3 did not move); vsim `source=nes`: row 191 from the top slot and 192 from the bottom, the split write's cycle and no cart cycle in the next 3, `PRIOR` and the sound across the split, `slow=` never shows a bottom at the top, `reset=`, `dropclock`/`dupclock` land on a top, `pause=`, `quit=`, the fade, PAL; the pin-watched simulation on both passes; the 800XL, then a 400/800 (the 400/800 pass is where a late sample would matter). Its own build.

## Stage C: the emulator's hot code in RAM

### Task C1: the picture, sound and line set (12.1 KB) runs from RAM in a NES session

**Done in software 2026-12-22** (ff3a0cf, e7107c7, 73e2c59; review clean): v0.0.17, md5 `fc0f48bf`. 26 functions and 18 veneers, 12,472 bytes in `.nes_ram` past `.bss`, copied by `nes_open`; free RAM 52,760. Before it, Task MOVE (0031e91, ad10b30; review clean): the NES session's code out of `atari_cart.c` into `nes_session.c`, D2's filler gone, and **`emulate_atr400` is now byte for byte v0.3.19's** (its known stack-slot difference is gone: identity against v0.3.19 has no DIFF from here on). To decide with v0.0.17's run: `dmcAdvance` (940 bytes) is in the set but its live callers are in flash.

**Start from:** the cycle notes' option 4 and its table of sets; A4's loader. Needs A2 (no heap).

- [x] **Decide first, from B2's and B3's counters** (2026-12-22, v0.0.14 on the 800, Galaga: 21,925 misses a drawn frame, 8,517 not drawn: far above the model's thousands: **go**): if misses a drawn frame are not near the model's thousands, this task stops here and says why in TEST-LOG.
- [ ] An output section `.nes_ram` after `.heap`, `> RAM AT> FLASH`, input name `.nes_ram.*` (a name matching neither `.text*`, `memmap_custom.ld:74`, nor `.time_critical*`, `:131`), `ASSERT(its end <= ORIGIN(RAM) + LENGTH(RAM))` (past that are core 1's stack and core 0's). In it by section attribute: `InfoNES_DrawLine`, `nes_pack`, `nes_blend`, `nes_line`, `InfoNES_HSyncDraw`, `InfoNES_pAPUHsync`, `ApuRenderingWave1-5`, `ApuWriteWave1-5`, `dmcAdvance`, `InfoNES_SoundOutput`, `nes_sound`, `nes_level`, `InfoNES_HSync`, `InfoNES_Cycle`. Loaded by `nes_open` through `ov_load`, before anything in it is called.
- [ ] The gate; the scene: 0 underruns, the misses and the mean beside B3's. If the counters then say the 6502 set's misses dominate, `K6502.cpp` at -O2 (17.4 KB) joins the set as its own build; otherwise it stays in flash. Commit, push.

---

## Stage D: NES cartridges from flash

**Start from:** the mapper design and `survey-mapper-sites.md` (every site with its line, the counted lookups, the holes). Sites: program reads `K6502_rw.h:120` and the sprite-DMA loop `:513-514`; pattern reads `InfoNES.cpp:1595`, `:1647-1649`, `:1734`, `:1933-1935`, `:2154`, `:2168`, `:2277-2301`, `K6502_rw.h:141`, the `$2007` write guard `:406-408`, `mapper/InfoNES_Mapper_000.cpp:45-50`; the three `nes_start` callers: `atari_cart.c`, `tests/nes/nes_host.cpp`, `tests/video/vsim.c:1178`.

### Task D1: the sector table, the read check, the flat program view; mapper 0 as before

**Done in software 2026-12-22** (fb16626, d363369, 101b58e; review clean): v0.0.15, md5 `a2752e1c`. The NES file through the cart's own `bigcart_feed`; `nes_prg[72]` (a read 11 -> 13 cycles in `step()`); the open's tail shared (`vid_session_open`); the pads in `vpad.c`. Dropped, with reasons: the shared run skeleton (all six forms re-laid `emulate_atr400`'s stack slots) and the flipped-byte host test of a NES check (the check is the cart's own). Free RAM 57,124.

- [ ] **The table**: 2 bytes a 512-byte sector (the cart's form: the flash map's entry; address = base + entry << 9), at its own place in the arena's NES row, for files up to 1,048,592 bytes (2,049 sectors, 4,098 bytes). `nes_open`'s size test (`atari_cart.c:2318`, `NES_FILE_MAX`) and assert (`:2273-2274`) follow; the host's and vsim's arrays sized by the same constant (`nes_host.cpp:82`, `vsim.c:1165`).
- [ ] **The list and the read check are the cart's own** (the shared-engine survey, `survey-shared-engine.md`): `nes_open` calls the public `bigcart_feed(&fil)`, which builds the 2-byte list at `cart_ram[0]` and runs the cart's 4-pass check at 125 MHz through `bc8_preflight` (its baked-in places, the list at 0 and `bc_env_t` at 58,688, lie in window 0 and in the NES heap, both written only after the check); then the list is copied to the NES row's place and `bigcart_forget()` clears the feed's state. A refused file gives the menu's message. `bigcart.c` is not edited; identity stays `same` (no new direct caller of `bc_ssi`, `bc_leave` or the preflight). No NES copy of the check and no cache flush: the preflight reads the uncached window, as the XEX feed's check does.
- [ ] **The view**: `nes_prg[72]`, a word a 512-byte step of the four 8K slots, each word the sector's address less the CPU address it serves; a read is `nes_prg[((a - 0x7FF0) >> 9) + (a >> 13)][a]` (index 4 + 17 x slot + step; 13 cycles compiled alone against today's 11: count it again inside `step`). `nes_map`'s piece for 16K games and `sec[81]` go; the sprite-DMA copy reads byte by byte through the view.
- [ ] **With it, shared session code** (no timed function): the session open's tail common to `video_open` and `nes_open` (windows, ring, the `vid_*` set, the trace's reset) as one function, and the run skeleton (`vid_session`, with A4's `vt_irq` order in one place).
- [ ] **With it, a pure move (stage E's first piece)**: `nes_pads`, `nes_quit_key`, `nes_pause_key` and their tests, unchanged, into `vpad.c`/`vpad.h`.
- [ ] Host: `tests/test_nes.c`'s `map_cases` become the view's test (every address of `$8000-$FFFF`, scattered sectors, 16K and 32K files; a 64-bit host's sectors in one block at `slot x 512`); the read check against a block with one flipped byte. `nes_host` pictures of the mapper-0 games byte for byte as before.
- [ ] The gate; the scene: 0 underruns, the mean beside the last build's (the lookup's cost on hardware). Commit, push.

### Task D2: graphics through the view (mapper 0, no switching): the measurement that gates the rest

**Done in software 2026-12-22** (edb0d72-1cc7ecc; review clean): v0.0.16, md5 `2df2e93b`, on the cart 2026-12-22 for the Galaga scene. `nes_chr[24]` (a tile 112 -> 113 cycles), one view for ROM and RAM, the 8K copy gone (arena 101,820, free RAM 65,236), fine Y `& 7` and the three 8x16 sites by tile; host pictures unchanged. Two things accepted for now: a 2-byte `memset` in `nes_open` that only keeps GCC from re-laying `emulate_atr400`'s stack slots (every edit of `atari_cart.c` risks that: the NES open/run code moves to its own file before D3), and the `$2007` read in `K6502_Read` costing the 6502 about 0.14 ms a frame.

- [ ] `nes_chr[24]`: three words a 1K slot (a 1K bank always lies in three sectors), indexed `((ch + 1) >> 5) + (ch >> 6) + 12 x table`, each word less the tile's offset in its 4K table (13 cycles alone, as today's fetch; count it in the tile loop). **One view for ROM and RAM**: a cartridge with graphics RAM has its words point into `PPURAM`; no second path. The `$2007` write guard tests `byVramWriteEnable` (`InfoNES.cpp:848`), not `VROM`. The 8K graphics copy goes.
- [ ] Every read past one tile through one pointer goes, as the chip reads: fine Y `& 7` (`InfoNES.cpp:1543-1544`; `nYBit` takes the same value) and **all three 8x16 sites** (the sprite draw `:1933-1935`, `InfoNES_SprHitBgLine` `:2154`, the sprite-0 walk `:2277-2301`) fetch tile `ch + (y >> 3)`, row `y & 7`: tiles 30/31 and 62/63 of a 1K bank lie in different sectors. `UPSTREAM.md`.
- [ ] Host: in `tests/test_nes.c`, every tile 0-255 of both tables, rows 0-7, both planes, and the `$2007` form, against a file with scattered sectors, with ROM words and with RAM words. `nes_host` pictures of the mapper-0 games before and after: any differing picture is looked at and explained before the step passes.
- [ ] The gate. **If the misses a drawn frame or an underrun say tiles from flash cost too much, stop: the design goes back to the user.** (The cache model: +880 to +980 misses a drawn frame with the picture code in flash, under 260 with it in RAM.)

### Task D3: mappers 2 and 66, then 3 and 7

**Done in software 2026-12-22** (d4af25a, c6d4fd6, a16f492; review clean): v0.0.18, md5 `7cbbe13d`. Facts from the NESdev pages (`D3-facts.md`); a 6-byte row a board in flash, `nes_write` as `MapperWrite` refilling only the changed slots (123 cycles an 8K program slot, 170 the 8K of graphics); the host model from the pages, 14 broken engines caught; `nes_host` plays Contra (title, stage 1 jungle) and Super Mario Bros / Duck Hunt (menu, World 1-1); `video_run.sh` 33/33 with a banked run (SMB/DH). Free RAM 53,664 (`dmcAdvance` back in flash). The D2 gate passed on hardware (v0.0.16), so it can go on the cart. Review minors for D4: UxROM's bank mask 0x3F (the cart's 1 MB), the unused `cs` field.

- [ ] First: the NESdev pages for the four; the host model written from them (not from upstream's files). A const row a type (which bits switch which slots, slot sizes, mirroring, a flags byte), one `MapperWrite`, one init; a switch refills the slot's words from the sector table in a plain loop (about 140 cycles an 8K slot, 54 a 1K slot). `nes_check` accepts the type and sizes that match the header, and refuses the rest with the menu's message. Bus conflicts are not modelled.
- [ ] Host: the type table against the model, random register writes, every address of both windows, scattered sectors; `nes_host` plays Contra and Super Mario Bros / Duck Hunt to pictures (by size and CRC, SKIP without the file).
- [ ] The gate, the pin-watched simulation with a banked game; 800XL: two minutes of play of each: 0 underruns. Commit, push.

### Task D4: mapper 1 (MMC1): Tetris

**Done in software 2026-12-22** (D4: 48769ce, c0dad50, 96c24f8; D4b: 0dbdadb, db19ae9, f68858c; both reviewed clean): v0.0.19 then v0.0.20, md5 `3568c02f`. MMC1 from the NESdev page (5 bytes of state, 32K of program unbanked as on Tetris's SEROM, power-on a reset), the read-modify-write as the page documents it (the old value written, then the new value's bit-7 reset only), the twelve macros passing the old value; `nes_host` plays Tetris into a game; `video_run.sh` 34/34 with Tetris on a PAL 400/800. A later code task may take the review's 3-line form that keeps v0.0.19's cycle count on other boards' writes (1 cycle a write now).

- [ ] First the NESdev page. The 6502 core writes once for a read-modify-write instruction, the new value only; the hardware writes the old value, then the new, and MMC1 takes the first and ignores the second (so `INC` on a `$FF` byte resets it). The twelve single-write macros (`K6502.cpp`: DEC `:144`, INC `:150`, ASL `:162`, LSR `:172`, ROL `:183`, ROR `:195`, SLO `:223`, RLA `:235`, SRE `:248`, RRA `:260`, DCP `:280`, ISC `:287`) pass the old value to the mapper **only when the type's row has the MMC1 flag bit**, the new value otherwise (the latches of 2, 3, 7, 66 and MMC3 keep the second write). `step()` disassembled again for size and branch reach (upstream's warning at `K6502_rw.h:82-100`); the mapper-0 mean beside the last build's. State: 5 bytes. Boards with 32K of program (Tetris's, by its sizes) are checked against the page.
- [ ] Host: the model with the serial writes, the reset bit, both program modes, both graphics modes, an `INC` on a `$FF` byte; `nes_host` plays Tetris to pictures. The gate with Tetris. Commit, push.

### Task D5: mapper 4 (MMC3)

**Done in software 2026-12-22** (210e92f, 817ff07, 176708c; not reviewed yet): v0.0.24, md5 `9021648f`. The owner named the game: Super Mario Bros 3 (U) (PRG 1), 393,232 bytes, `0B742B33`. Facts from the NESdev pages (`D5-facts.md`); `nes_mmc3` (8K program and 1K graphics slots, 12 bytes of state and 6 more of shown banks), `nes_hsync` as `MapperHSync` for mapper 4 alone (~33 cycles a line), the IRQ a level on a second bit of `IRQ_State`, `CLI`/`PLP`/`RTI` polling it (InfoNES edit 16; `step()` 19,636 -> 19,388 bytes). SMB3's split is where the chip has it: latch 192, the IRQ at the end of line 191, the picture off for line 193 alone. `test_irq` new; 25 broken engines caught; `video_run.sh` 35/35. Free RAM 53,272. Open: SMB3's sound is over `NES_RAW_FULL` for 36% of World 1-1 (DPCM), capped.

- [ ] First the NESdev page. The line renderer has no A12: the counter is clocked at `MapperHSync` once a visible line (0-239, and the pre-render line as the page says) of **every** frame, drawn or not, while `PPU_R1` shows background or sprites: right for the usual setup (background at `$0000`, sprites at `$1000`), a known difference otherwise, said in the README. State about 13 bytes. No game of the first three needs it: started on the user's word, with the game they name. It holds nothing else up.

---

## Stage E: the stream, modular (E3 after D4's gate; each of E3, E4, E5 its own `v0.0.x` and the gate of stages B-E)

**Start from:** `survey-stream-seams.md` and the hand-off's input section. No engine file is edited. In a session core 1's `emulate_video` compares only `$D5F4`, `$F0`, `$F2`, `$F1`, `$DF` on a write (`cart_engines.h:262-306`); every other `$D5xx` write goes to the trace. (Other engines do use `$D5E0` up: the reader, the disks, the menu. None runs in a session.)

- [ ] **E1 (done inside D1): the pad code in `vpad.c`.**
- [x] **E3 done in software 2026-12-22** (b806efb-dad6293; design `E3-design.md` reviewed and revised first; review clean): v0.0.21, md5 `7cf350af`. The ten registers one a blank line through zero-page pointers (no cart read before a write), POTGO after the pots, the virtual pad (`vpad.c`) with Joy2B+'s seen bits, P2's tag check back; page 0 30 bytes free, page 1 18. **The Joy2B+ facts contradict the hand-off**: the project's wiring, its test program and libretro's model say a held button reads 228 and a released one about 1 (a 330-ohm pull-up), so v0.0.21 takes 228 as pressed once a line has read low; to be settled on the owner's pad (BASIC: `PRINT PADDLE(0),PADDLE(1)` with each button up and held) before a Joy2B+ is trusted. Button 3 is read but drives no NES button yet (the owner's choice).
- [ ] **E3 (as first planned): the raw record and the virtual pad** (after P2: count the RAM image's bytes left first). Ten bytes at `$D5E0-$D5E9`: PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE, POT0-3. **One register a blank line** (the user: "one read and write a blank line, not a burst"): ten field-end lines, the read's and the store's operands stepped (self-modified: `sta abs,X` would put a dummy cart read before each write), `CNT` adjusted; POTGO written **after** the four pot reads (SKCTL is 3, the slow scan: 228 lines fit a field). The field-end code is in page 0 with 15 bytes free before `A8PC` at `$06FC`: the loop is assembled first, and if it does not fit there the task stops and says so. On the Pico: `ns_frame` takes ten (`r < 10`), `NS_SCAN` 32, the pots idle at 228 from `ns_open` (else two buttons read pressed until the first field); `vpad_t` grows as it is filled: 8 buttons in NES bit order, a byte of extra buttons (Joy2B+: a pot below open, 228, is pressed; the Joy2B+ wiring reference read first), the two raw pots; an 8-byte map a core in flash, the NES's the identity. `tests/video/vsim.c:475`, `:555-559`, `:1177`. Host tests of the scan.
- [x] **E4 done in software 2026-12-22** (45b7d4e-8d98e9d; facts `E4-facts.md` from Atari's CX22 service manual, the CX80 and 1351 manuals and the HRM; design reviewed and revised; review clean): v0.0.22, md5 `f0c8e3d9`. PORTA to `$D5E0` every scan line (cycle 7 on a picture line, 16 on line 200: three bus cycles before ANTIC's first fetch by the HRM); `vt_irq` (decision 5, 184 -> 364 bytes) keeps the inputs out of the ring and decodes a CX22 trak-ball (the motion's rising edge, signed by its latched direction) and a CX20 driving controller (Gray code); the 1351 in joystick mode is a stick; keys J T D (device), 1-8 (speed), CONTROL for port 2 (decision 6), every session starting at J and 8; an encoder moves the d-pad by its sign. Open: the CX22's top rate and the owner's CX80 kind (a per-line PORTA dump in `/VIDTRACE.TXT` settles both).
- [ ] **E4 (as first planned): the stick every line, encoders with a speed adjustment.** Option 6 is Task P1 (done before it). The stick write sits in the horizontal blank of every line with at least three bus cycles not the cart's after it (ANTIC's display-list and window fetches counted, both passes of the pin-watched simulation). `vt_irq` keeps input writes itself, out of the ring (which would hold 3.9 fields, not 113): decision 5; its growth a multiple of 4 and last in its set, `emulate_video`, `emulate_video_ras`, `video_core1` still `same`; the decoder (`vpad_enc`: `dx`, `dy` as int8 counts a field, scaled by the speed) and its table in the same RAM set (15,734 calls a second from an interrupt). The trace then shows no inputs (Task 0 took that proof). A device a port (stick, trak-ball, driving controller: a ball's pulses otherwise read as stick directions) and the speed: decision 6. The trak-ball's convention (which bit is direction, which motion, which edges) from Atari's document or a per-line PORTA dump of the user's own ball; the 1351's joystick mode tried the same way.
- [ ] **E5, studied 2026-12-22, recommended not to build** (read-only study and its check: `.superpowers/sdd/2026-12-21-ram-then-nes-cartridges/e5-study/report.md`; the owner decides): the players now share 405 of 535/523 bytes (the routines that are already the same source); the cycle budget needs two step bodies and two loops anyway (a video step with the stick is 68 cycles, over 63/61; one body would cost the NES 8 cycles a line and line 199 its fit); merged, the image is 79 bytes over its two pages (core 1 takes the page from data bit 0: no third page) unless the hand-back moves out; videos would gain nothing they use today, lose release builds (A8_LOG=0: the key stop would need the trace) and need a full retest of a player unchanged since v0.3.8. So: two players, videos keep their key stop (decision 3), reopened only when a video feature needs raw inputs on the Pico.
- [ ] **E5 (as first planned): one 6502 player** (`splayer.asm`) with a mode table from the Pico (the two players differ in 12 bytes of code); videos move to it last, after decision 3. The Pico's key stop is armed only after a field with every key up (`vplayer.asm:75`, `:205-209`: the key that started the video is still down); vsim case: the start key held. Its gate also a video on both machines.

## Task R: the whole-branch review's fixes (2026-12-22)

**Done in software** (d44aaa4-ea5c6d8, de74129; review clean): v0.0.23, md5 `082fd60b`. A read-only review of 2325b93..cb94196 in five areas, each finding verified (`.superpowers/sdd/2026-12-21-ram-then-nes-cartridges/branch-review/`). **The one important finding, there since v0.3.19: a core 0 fault in the XEX/CAS feed or bank 3's feed left D0-D7 driven against the Atari** (core 0 serves the bus there): the fault handler now releases them on either core (bus_sim `fault0` proves it; v0.0.22 fails it). Also: the command watchdog behind `nes_run`'s flash switch-back, the bottom slot's last record tagged (a missed field end caught), SKSTAT paired with its own KBCODE in `vt_irq`, MMC1's rule in the 3-line form (other writes back to v0.0.19's count), `xl_identity`'s branch targets by offset, USB `T` in the bench, ROM files kept out of git. The same fault-release fix belongs in the cart project (its v0.3.19 has no release at all): the owner's call.

## Stage F: after the cartridges

- [ ] **F1 `fs_map` from flash, only when a feature needs the RAM** (telnet and WiFi would; they need another board first: the purple clone has no radio). The flash format stays Robin's 512-byte map: a bigger unit gives no speed and does not shrink the cart's row (`survey-flash-unit.md`). The RAM design §7, step 8; 53,248 bytes: reads through XIP, two dirty map blocks in RAM, static (no 4K local: core 0's deepest path is the flash write, 7,448 of 7,936 bytes; `stack_room.sh`). `tests/test_flash_fs.c` first (writes over 1, 2 and 3 map blocks, a flush, a remount). The simulations cannot write flash, so on the cart: an ATR sector write, a print file's sync, a USB copy of a large file, RESET FLASH, then `B`. Its own build, a backup of the cart's drive before it.
- [ ] **F2** the first plan's open items: Task 7's four review minors, Task 8 (README, DEVELOPMENT, TEST-LOG, credits, the GPL texts, decision 4), the whole-branch review; the docs clean-up the cart's hand-off asks for (`docs/history/SESSION-2026-12-21.md`, "Next 1"); the manual's "bank 3 for XEX files and tapes up to 104K" (`docs/manual/Atari-400-and-800.md:21`: any XEX, tapes to 32K); one `fil_read` for `atx_file_read`, `cas_file_read` and `read_atr_sector`'s read (about 100 bytes of flash); ATR stays on FatFs (`survey-atr-flash.md`: already read on demand; a sector list would go stale on a write). Open for the user: after a MOUNT whose ACTIVATE never came, the reader writes over the forgotten disks' FILs, and a later ACTIVATE with no MOUNT would start ATR mode on them (not reachable from the menu ROM's own flows: A1 Step 3's review).
  **Done 2026-12-22, the docs** (2471370, 4b815a7, 5ae9192, 3188fba and the plans' commit; the review's fixes 3a978d6, 1af295e and the corrections' commit after them; facts `F2-facts.md`, report `F2-report.md` in the ledger's folder): the credits (README, CITATION.cff, the manual, 400-800-PORT.md: InfoNES, pico-infones, pico-infonesPlus with their licences), the GPL texts left in `FW/nes/infones/` beside the files they cover; the README's "NES games", DEVELOPMENT's NES section, the manual's NES chapter and `.NES` in its lists; the licence question for the owner in `docs/history/SESSION-2026-12-21-NES.md` (decision 4 corrected above); the first plan's Task 7 minors settled (one obsolete, one done; two open: vsim's one-field ESC, a test change, and the core 0 stamp, code) and Task 8 marked; the cart hand-off's list, a correction line each; the manual's bank 3 line. The whole-branch review was Task R. **Not done here:** one `fil_read` (code, not docs); the open item for the user below stands.

## Review focus

1. **A place moved in the arena that an engine holds as a number**: Task A1's nine, word by word; anything else is a failure.
2. **Two sessions' data alive at once** (BASIC with a mounted disk and bank 3; the trace over bank 3's RAM after the cart's button; the reader's state over `mountedATRs`): each layout's assert, the start's `VT_MAGIC` test.
3. **A wrong first set on a USB boot** (A4): `?` and `B` in the simulation and on the cart before it leaves USB.
4. **Flash code run at the fast divider** after `atari_cart_main` moved (A3) or a set was not loaded (A4): the simulation's trap in every session start.
5. **A banked game whose sectors are scattered, at a bank boundary inside a sector** (D1-D3), and an 8x16 sprite whose two tiles lie in different sectors (D2): every address and tile against the model.
6. **A read-modify-write on a mapper register** (D4: MMC1 takes the old value, every other type the new), and a graphics-RAM game after D2 (`$2007` writes still land).
7. **The read check's places at a NES open** (D1): the cart's list at 0 and `bc_env_t` at 58,688 are written over only after the check (window 0, the NES heap).
8. **A field split over two slots** (P2): a late field, a reset or a resync never shows a bottom half at the top.
