# More cartridge types (v0.2.21) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The cart serves CAR types 104-111, 69, 70, 67, 21, 53, 59 and 63 (Flicky, sf2), on both machines, with no change to the engine's instructions.

**Architecture:** Every type is a row in `bigcart_types` (`bigcart.h`) from which `bc8_build` makes views and a switch table for the unchanged engine (`bc800.S`). New here: one layout (`BC_LLO`, an image at $8000 only), one rule ("$FF is off"), and room for 256 16K banks (the views below bank 3's RAM, the file's sector list allowed above it until the launch's check ends).

**Tech Stack:** C (Pico SDK, RP2040 on the user's purple Pico clone), ARM Thumb assembly (unchanged), host tests in C (gcc), Python test-image makers, the rp2040js bus simulation (node).

**Spec:** `docs/superpowers/specs/2026-12-07-more-cart-types-design.md` (read it first: the banking rules, the room sums, what is left out).

## Global Constraints

- `bc800.S` does not change: not one instruction. Task 5 proves it.
- Banking behaviour as atari800's `src/cartridge.c` (master) implements it, cited in each row's comment, except type 67 (served as type 13's row: the spec says why).
- One path per type, no fallbacks. Tight, bare-metal code; dense comments welcome; the smallest objects (a new description field is a bit or a byte; maps `const`; no second copies).
- No personal paths, network shares or e-mail addresses in any tracked file (`tests/check_private.py`). Machine paths live in the session's brief only.
- Menu messages are 30 characters at most.
- Test build number v0.2.21 in `source/Atari Boot ROM/version.inc`; `rom.h` regenerated with `tools/mkrom.py`, never by hand.
- Nothing is flashed or pushed; the user does that on their word.

## Review Focus

1. **`cart_ram`'s top 24K while a 4 MB file loads.** The sector list runs past 104K to about 126K. If anything else keeps data there across a cartridge's load (the reset sled's 8K, BASIC's image, a directory, Remember), a failed load or the cart's button afterwards breaks. Expect: the menu works after a failed 4 MB load, and the sled works after the cart's button. Pinned in Task 3, Steps 5 and 6.
2. **Bank 3's RAM after a failed 4 MB load.** It holds sector-list bytes if the preflight fails. Expect: every later user of bank 3 (a disk, an XEX, a cartridge) clears it or doesn't care. Pinned in Task 3, Step 1 (`b3_clear_paths`), by reading every caller of `bank3_prepare`/`bank3_mem`.
3. **The launch's wait at 4 MB.** The menu waits for OPEN_ITEM's answer, and the command watchdog limit is 4 s. Expect: the answer comes well within both. Pinned in Task 3, Step 5 (the simulation's time to OPEN_ITEM's answer, printed and bounded).
4. **A right-slot image on the 800 with bank 3 on.** $A000-$BFFF is then bank 3's zeroed RAM, so $BFFC reads 0. Expect: the OS starts the right cartridge through $9FFE and doesn't take the RAM for a left one. Pinned in Task 2, Step 5 (the simulation's OS cold start with type 21 and bank 3).
5. **Type 63's power-on bank 254 with the $9FFC patch on a 400/800.** Bank 254's $9FFC may be 0. Expect: the patch applies to bank 254's view as to any 16K type's power-on view. Pinned in Task 3, Step 1.

---

### Task 1: Rows only: J(atari)Cart 104-111, aDawliah 69 and 70, XEGS 64K banks 8-15 (67)

**Files:**
- Modify: `source/Pico VSCode Project/a8_pico_cart/bigcart.h` (the `bigcart_types` table; one identity map for the counts)
- Test: `tests/test_bigcart.c` (`test_types`, `model_init`, `model_cctl`, `model_src`), `tests/run_tests.sh` (the `FAM` list of `flashfs-fam.img`), `tests/sim/bus_sim.mjs` (its cartridge model, the same rules)

**Interfaces:**
- Produces: rows `{104..111}`: `BC_K8(8,16,32,64,128,256,512,1024)`, bank_mask `0x00,0x01,0x03,0x07,0x0F,0x1F,0x3F,0x7F`, `BC_T_ADDR`, amask 0, aval 0, inv 0, off_lo `0x80`, off_hi `0x80`. Rows 69 and 70: `BC_K8(32)` / `BC_K8(64)`, bank_mask 3 / 7, `BC_T_COUNT`, `.map_mask = 3` / `7`, `.map = bc_map_count8` (`static const uint8_t bc_map_count8[8] = {0,1,2,3,4,5,6,7}`). Row 67: type 13's row with car_type 67.

- [x] **Step 1: Write the failing tests.** In `test_types`, take 110 out of `others` and add:
  - `bigcart_find(110)`: bank_mask `0x3F`, bank_size 8192, size 524288, start_bank 0.
  - For each of 104-111 and v in 0..255: `bc_rule(t, v)` == `(v & bank_mask) | (v & 0x80 ? BC_ST_LO_OFF | BC_ST_HI_OFF : 0)`.
  - For 69 and 70: `trig == BC_T_COUNT`, `map_mask == 3` / `7`, and `bc_rule(t, v) == v` for v ≤ map_mask.
  - For 67: every field equals type 13's except car_type.

  In the model:
  - `model_cctl` case 104-111: `m->bank = a & (size/8192 - 1); m->hi = !(a & 0x80)` on any access.
  - case 69/70: `m->bank = (m->bank + 1) & (size/8192 - 1)` on any access.
  - case 67: as 13.
  - `model_init`: 67 shows lo like 13.

  Add `(67,64),(69,32),(70,64)` and `(104,8)…(111,1024)` to `run_tests.sh`'s `FAM` (67 in `LO`). Add the same rules to `bus_sim.mjs`'s model.
- [x] **Step 2: Run, expect failures.** `bash tests/run_tests.sh` (in WSL): FAIL on "type 110 …" and the new types' checks (`bigcart_find` returns NULL).
- [x] **Step 3: Add the rows and `bc_map_count8` to `bigcart.h`**, each with a comment naming atari800's rule (`access_D5`: `new_state = addr` for J(atari)Cart, `(old+1)&3`/`&7` for aDawliah; type 67: why it is 13's row).
- [x] **Step 4: Run, expect PASS.** `bash tests/run_tests.sh`: all pass, `test_bc8` included (every new type's views against the model, with and without bank 3, on both machines).
- [x] **Step 5: Commit** `bigcart.h`, the tests and `flashfs-fam.img`: "Types 104-111 (J(atari)Cart), 69, 70 (aDawliah) and 67 (XEGS 64K banks 8-15): rows of the one engine".

### Task 2: An image at $8000 only: Right slot 8K (21), Low bank 8K (53), Right slot 4K (59)

**Files:**
- Modify: `bigcart.h` (layout `BC_LLO`; `bc_lo`, `bc_shown`, `bc_src`; the three rows; `BIGCART_MSG_RIGHT`), `bigcart.c` (`.patch` off for `BC_LLO`), `atari_cart.c:1029-1035` (`load_file`: 21 and 59 refused on an XL/XE)
- Test: `tests/test_bigcart.c`, `tests/run_tests.sh` (`FAM`), `tests/sim/bus_sim.mjs`, `tests/sim/run_all.sh`

**Interfaces:**
- Produces:
  - `BC_LLO` (appended to the layout enum): $8000-$9FFF = $FF for its first `8192 - size` bytes, then the image; $A000-$BFFF never shown.
  - `#define BIGCART_MSG_RIGHT "Right slot cart: 400/800 only"` (≤ 30 characters).
  - Rows `{21, 0, 0, 8192, 8192, BC_LLO, BC_T_NONE}`, `{53, …same}`, `{59, 0, 0, 4096, 4096, BC_LLO, BC_T_NONE}`.

- [x] **Step 1: Write the failing tests.**
  - `test_types`: take 21, 53 and 59 out of `others`; `bc_lo(bigcart_find(21))` true; `strlen(BIGCART_MSG_RIGHT) <= 30`.
  - `test_bc8`, for types 21, 53 and 59 on the three machines:
    - the power-on view's $A000 row is `BC_SRC_NONE` (bank 3's RAM with b3, the $FF block without);
    - `bc8_flags`: bit 0 set, bit 1 only with b3;
    - $9FFC keeps the image's 0: no patch. The test's `patched` argument is false for `BC_LLO`;
    - for 59, $8000-$8FFF reads $FF.
  - Model: `model_init` lo = true, hi = false for 21/53/59; `model_src` for them is `a < 8192 - size ? -1 : a - (8192 - size)` in half 0.
  - `FAM`: `(21,8),(53,8),(59,4)`, with 0 at the image's $9FFC.
- [x] **Step 2: Run, expect failures** (`bash tests/run_tests.sh`).
- [x] **Step 3: Implement.**
  - In `bigcart.h`: `BC_LLO` in `bc_lo`; in `bc_shown` half 1 is never shown for it; in `bc_src` half 0 is the end-aligned image.
  - In `bigcart.c`: `.patch = ras_mode && t->layout != BC_LLO`.
  - In `load_file`: `else if (!ras_mode && (bt->car_type == 21 || bt->car_type == 59)) strcpy(errorBuf, BIGCART_MSG_RIGHT);` placed beside the `right_slot_seen` test. The comment says why: the XL OS rev 2 only reads $BFFC/$BFFA/$BFFE (no $9FFC, no `JMP ($9FFE)`).
- [x] **Step 4: Run, expect PASS** (`bash tests/run_tests.sh`).
- [x] **Step 5: Simulation.** Add runs to `run_all.sh` (after the build of Task 5's step 2, or with a local build now):
  - type 21 on a 400/800 bus with `oscold`, bank 3 off and on: the OS's cold start reads $9FFC = 0 and jumps through $9FFE into the image (bus_sim's check: the first fetch at the image's init address);
  - type 21 on an XL/XE bus: OPEN_ITEM answers 4 with `BIGCART_MSG_RIGHT`;
  - type 53 on both: the bytes of $8000-$9FFF are served.
- [x] **Step 6: Commit**: "Types 21, 53, 59: an image at $8000 only (BC_LLO), no $9FFC patch; right-slot types refused on an XL/XE".

### Task 3: Flash MegaCart 4 MB (63)

**Files:**
- Modify:
  - `bigcart.h`: the row; a one-byte field `ff_off` and its test in `bc_rule`; `BIGCART_MAX_IMAGE` 4 MB; `BC8_VIEWS_MAX` 257; the `cart_ram` layout defines and their comments;
  - `bigcart.c`: `bigcart_load`'s order (bank 3's RAM cleared after the preflight); the static asserts; the preflight's passes;
  - the README's or docs' "2 MB" wherever it states the limit.
- Test: `tests/test_bigcart.c`, `tests/run_tests.sh` (a 4 MB image in a flash FS image for the simulation), `tests/sim/bus_sim.mjs`, `tests/sim/run_all.sh`

**Interfaces:**
- Produces:
  - Row `{63, 254, 0xFF, BC_K16(4096), BC_T_DATA, 0xE0, 0x00, 0, 0, 0, .ff_off = 1}`.
  - `bc_rule`: with `t->ff_off && v == 0xFF` → `BC_ST_LO_OFF | BC_ST_HI_OFF`.
  - `BC8_SEC_AT` stays after the pieces.
  - Two asserts:
    - `BC8_SEC_AT <= 104u * 1024u`: the views and the work area below bank 3's RAM;
    - `BC8_SEC_AT + BIGCART_MAX_SECTORS * 4u <= 128u * 1024u`: the sector list within `cart_ram`.

- [x] **Step 1: Write the failing tests.**
  - `test_types`: take 63 out of `others`. Type 63 has start_bank 254, 256 banks of 16384, and size 4194304. `bc_rule(t, v)` == v for v < 255 and both-off for 255, at addresses with `(a & 0xE0) == 0`.
  - The "at most 2 MB" check becomes 4 MB.
  - `test_bc8`: the cart_ram check becomes the two asserts above, with `BC8_TAB_BYTES == 257 * 256`.
  - The model:
    - `model_cctl` case 63: `if (w && !(a & 0xE0)) { if (d == 0xFF) m->lo = m->hi = false; else { m->bank = d; m->lo = m->hi = true; } }`;
    - `model_init`: bank 254, lo shown;
    - `model_src` as the 16K types.
  - `test_bc8` builds type 63's views on the three machines. The host test's arrays grow with the limits.
  - Review Focus 5: with zero = 1 and `!xl`, bank 254's $9FFC is patched to $FF in its view, and no other bank's is.
  - Review Focus 2, `b3_clear_paths`: a comment-checked list in the test file of every caller that uses `bank3_mem` after `bigcart_load`, each shown to clear or overwrite it. A read-through, not code. If one doesn't clear it, Step 3 adds the clear at that caller.
- [x] **Step 2: Run, expect failures** (`bash tests/run_tests.sh`).
- [x] **Step 3: Implement.**
  - The row, `ff_off`, the limits and the asserts.
  - In `bigcart_load`, move `memset(ram, 0, 16384)` after the preflight loop. The comment says the sector list may lie in bank 3's RAM until then.
  - Read `bc800.S` for anything that assumes 2 MB or 129 views. List what was checked in the commit message; change nothing there.
  - The preflight: at 4 MB its total time must stay under 2 s. Use the simplest rule (e.g. 4 passes up to 2 MB and 2 passes above, or one byte budget), stated in `BIGCART_PREFLIGHT_PASSES`' comment with the measured or computed seconds.
  - Confirm by reading that nothing in `cart_ram`'s top 24K must survive a cartridge's load: `BASIC_ROM_SIZE`'s image, the reset sled, `ATX_*`, Remember's buffers. Name each in the comment beside the assert.
- [x] **Step 4: Run, expect PASS** (`bash tests/run_tests.sh`).
- [x] **Step 5: Simulation.**
  - Make a 4 MB type 63 image (BIGPAT bytes) in its own flash FS image, `flashfs-4m.img`, so the others stay as they are. Add `bigcart=63` to `bus_sim.mjs`.
  - Runs on a 400/800 bus (delay=53), with and without bank 3, and on an XL/XE bus:
    - `run`: the power-on bank 254; writes of banks 0, 1, 127, 128, 253, 254; $FF off and back on; reads in the cycle after each switch; sequential reads over bank ends;
    - `check` (`bcbad`): OPEN_ITEM answers 4, then the menu's next READ_CUR_DIR works (Review Focus 1).
  - Print OPEN_ITEM's answer time in the run and fail it over 2 s of simulated time (Review Focus 3).
  - Add `bigstats`'s or `sled`'s run after the cart's button with the 4 MB image loaded first (Review Focus 1): the sled's bytes are right.
- [ ] **Step 6: Run `tests/sim/run_all.sh`**: every run as expected, the old ones included.
- [x] **Step 7: Commit**: "Type 63, Flash MegaCart 4 MB: 256 16K banks from bank 254, $FF off; the sector list above bank 3's start until the launch's check ends".

### Task 4: BIGRAND for the new banked types

**Files:**
- Modify: `tests/mkbigtest.py` (`FAMILIES`), `tests/bigtest/bigrand.asm` only if a new switching kind needs it
- Test: the bus simulation's `bcrun=N` on each new image

**Interfaces:**
- Consumes: Tasks 1 and 3's rows.
- Produces: `BIGRAND104.CAR` … `BIGRAND111.CAR`, `BIGRAND67.CAR`, `BIGRAND63.CAR` (`--rand`).

- [ ] **Step 1: Add the families.**
  - 104-111: 8K, banks = size/8K, by address, `cctl` 0x00 (A0-A6 the bank, as Atarimax 1 MB new).
  - 67: as 13 with `xegs`, the bytes written 8-15 (a new key `xegs8f`: the written byte has bit 3 set).
  - 63: 16K, banks 255 (0-254), by data at $D500 (`cctl` 0), start bank 254 (a key `start`).
  - aDawliah (69, 70): add a family only if `bigrand.asm` can hop by counting with a few lines (the hop code sits at the same place in every bank). Otherwise leave them to Task 1's simulation and say so in the commit.
- [ ] **Step 2: Make the images** (`MADS=… python tests/mkbigtest.py --rand --types 104,105,106,107,108,109,110,111,67,63 --out <the builds folder's bigrand-v0.2.21>`).
- [ ] **Step 3: Simulation.** For 110, 111, 67 and 63: `bcrun=3 bigcart=T bcimg=BIGRAND<T>.CAR` on a 400/800 bus with delay=53. Expect: 3 passes, error counts 0, no wrong read.
- [ ] **Step 4: Commit**: "BIGRAND for types 104-111, 67 and 63".

### Task 5: v0.2.21: build, full checks, docs

**Files:**
- Modify:
  - `source/Atari Boot ROM/version.inc` (`v0.2.21`), and `rom.h` regenerated;
  - `docs/400-800-PORT.md`: "Start here", the build table, the types and limits in "Carts over 128K" / "One engine";
  - `docs/cart-survey.md`: a v0.2.21 section with each new type, its image and its test, and the not-yet and can't lists from the spec;
  - `docs/TEST-LOG.md`;
  - the README's type list, if it has one.

- [ ] **Step 1: Version and menu ROM.** Set `version.inc`, then run `tools/mkrom.py` (MADS) and check that only `rom.h`'s version bytes changed.
- [ ] **Step 2: Build** with `BUILD_DIR=<own dir> ./build.sh` in WSL. Expect: a UF2 named after v0.2.21. Copy it to the builds folder as `a8_pico_cart-v0.2.21-types-<md5_8>.uf2`.
- [ ] **Step 3: Prove `bc800.S` unchanged.** Run `git diff <v0.2.20's commit 1359bf9> -- 'source/Pico VSCode Project/a8_pico_cart/bc800.S'`; expect empty output.
- [ ] **Step 4: All checks.** Each must pass:
  - `bash tests/run_tests.sh`;
  - `bash tests/ram_only.sh` (the engine's loops reach no flash code);
  - `bash tests/stack_room.sh`;
  - `tests/sim/run_all.sh <the new UF2>`: every run as expected;
  - `python tests/check_private.py .`.
- [ ] **Step 5: Docs** as listed under Files, in the docs' own style (newer results replace older in 400-800-PORT.md; every build's result goes in TEST-LOG.md). Give the user's test list for v0.2.21:
  - Flicky and sf2 on the 800XL and the 800;
  - TheCart's 21 on the 800, and its message on the 800XL;
  - TheCart's 63 on both;
  - the new BIGRANDs on both, with K on and off on the 800;
  - again: TheCart's type 1 with bank 3 on the 800, BIGRAND 30, the 1 MB diagnostics with bank 3.
- [ ] **Step 6: Commit**: "v0.2.21: types 104-111, 69, 70, 67, 21, 53, 59, 63 (docs, version)".
