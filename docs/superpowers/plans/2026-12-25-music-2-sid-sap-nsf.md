# Music 2: SID, SAP with the Atari trackers, NSF. Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** SID, SAP, NSF and the Atari's own tracker files play in the music session of plan 1.

**Architecture:** one 6502 with the C64's, the Atari's and the NES's sound chips, one overlay (`mos`), behind `music.h`'s three calls. The loaders run from flash. An Atari tracker's file is loaded with ASAP's 6502 player for it
and is a SAP from then on.

**Tech Stack:** as plan 1.

**Spec:** [../specs/2026-12-25-music-player-design.md](../specs/2026-12-25-music-player-design.md). The study: `.superpowers/sdd/2026-12-25-music/research-mos.md`, its prototype `P/mos/proto/` (`mos.c`, `mos6502.h`), its tunes `P/mos/tunes/`.

## Global Constraints

Plan 1's, all of them, and:

- State: the tune's 64K at the start of `ram`, the rest static, NOLOAD behind `mu`; 74,032 bytes in all today. Code and constants at most 24K in RAM; the SID's 4,096 bytes of waves stay in flash.
- A core uses core 0's hardware divider; nothing that interrupts core 0 may.
- No `double`, no `float`, no `strtol`: the loaders in integers.
- A tune's length: SAP's `TIME`, NSFe's `time`; a SID and an NSF have none (3 minutes, or 3 s of silence).
- The files' text is ISO 8859-1 or ASCII: as it is, `music.c` shows it.

## Review Focus

1. A header that lies: load, init or play address outside the 64K, 0 songs, a start song past the last, a file cut short: refused or played to the cut, never a write outside the 64K. (Task 1)
2. An init that never returns: `mos_song` must come back after a bounded number of cycles, and the tune play on from there. (Task 1)
3. A two- or three-SID file: the first chip's part plays, the others' writes go nowhere, not to the first. (Task 1)
4. NSF with an expansion chip, an RSID in BASIC: refused with a message that says so. (Task 1)
5. An Atari tracker's file saved at another address than its default, or with a wrong length in its header. (Task 2)

---

### Task 1: The core

**Files:** Create `FW/mos/mos.c`, `mos6502.h`, `mos_tab.h`, `mos_open.c` (flash), `UPSTREAM.md`, `LICENSE` (GPL-2.0-or-later, ASAP's), `tests/music/mkmos.py`, `tests/music/run_mos.sh`, `tests/music/mos_host.c`. Modify `FW/music.h` (three prototypes).

**Interfaces:** Consumes `music.h`. Produces `const char *mos_open(uint8_t *ram, uint32_t n)`, `void mos_song(int k)`, `void mos_play(int32_t *out, int n)`; for Task 2, in `mos.h`: the tune's description `mos_t` (machine, type letter, init, play, music and
load addresses, fastplay, stereo, the SAP's song) that `mos_open` fills and `mos_song` starts from.

- [ ] **Step 1:** `mkmos.py` writes made-up files, all of our own code: a PSID (three voices, a filter sweep), an RSID (CIA NMI digi), a SAP B, a SAP D, a SAP R, an NSF with a bank switch, an NSFe, and the bad ones of Review Focus 1 to 4. `run_mos.sh`:
  `same` (the prototype's PCM and ours of every real tune in `MUS_DIR`, bit for bit where the rate is the same; SKIP without), `made` (the made-up tunes' pitches by the spectrum, within 1 Hz), `bad` (Review Focus, under the address sanitizer),
  `cut` (each file cut at 25, 50, 75%). Expected: FAIL, no core.
- [ ] **Step 2:** The prototype into `FW/mos`, outputs at `mu.rate`, `mu.lines` a field. Gains before the level stage: SID x 3/4, POKEY and 2A03 x 2. Its own high-pass goes. `mu.wave`, `note`, `voices` (SID 3, POKEY 4, stereo 8, 2A03 5), `kind`
  (`SID 6581`, `SID 8580`, `SAP B`, `NSF`), `title`, `author`, `songs`, `song`, `len`.
- [ ] **Step 3:** RSID timing against libsidplayfp (on the PC only, nothing of it taken): the times of the $D418 and frequency writes of the 8 real RSIDs, over 60 s. Expected: a constant offset, no drift over 1 ms a minute.
- [ ] **Step 4:** On the M0+, the cache emptied before each field: Arkanoid (RSID) at most 7.3 ms, Ucieczka (SAP S) at most 8.1; PAL fields at most 10.8. Commit.

### Task 2: The Atari trackers' files

**Files:** Create `FW/mos/mos_mod.c` (flash), `FW/mos/players.h` (made by `tools/mkplayers.py` from ASAP's sources in `6502/`), `tests/music/run_mod6.sh`. Modify `mos_open.c`.

**Interfaces:** Consumes `mos_t`. Produces `const char *mod6_open(int kind)`: the file recognised by its name, checked, `mos_t` filled, the songs counted; `void mod6_load(uint8_t *mem)`: player and module into the 64K.

- [ ] **Step 1:** `run_mod6.sh`: every module of ASAP's `examples/` (15, fetched at 466f966 into a git-ignored folder; SKIP without; MPD, RMT8 and D8's variants by files `asapconv` or we make), `RMT RMT8 CMC CM3 CMR CMS DMC MPT MPD MD1 MD2 TMC TM8 TM2 DLT FC`: songs, song positions, FASTPLAY and length
  the same as ASAP's own `asapinfo`; the PCM the same as our core's on the SAP that `asapconv` writes. Cut and spoiled files under the address sanitizer. Expected: FAIL.
- [ ] **Step 2:** `asapinfo.fu`'s parsers in C, only what the start needs and the songs' lengths. MD1 and MD2 with their samples (`.D15`, `.D8` beside the file: opened by `mos_open` in flash; without them the module plays without the digis).
- [ ] **Step 3:** PASS; flash used by the players and loaders at most 36K. Commit.

### Task 3: Into the session

**Files:** Modify `FW/music.c` (`C_MOS`, the names, the three switches), `atari_cart.h` (`OV_SET(mos)`), `memmap_custom.ld` (`.ov_mos`, `.mu_mos`), `CMakeLists.txt`, `tests/run_tests.sh`, `tests/sim/video_run.sh`, `NOTICE`.

- [ ] **Step 1:** Names: `SID PSID SAP NSF NSFE` and Task 2's. None is taken by a computer's file: `CMC` to `FC` checked against `is_valid_file`.
- [ ] **Step 2:** `video_run.sh` for the made-up PSID and SAP: 400/800 and XL, NTSC and PAL, a change from a MOD to a SID and back (two overlays), up and down in one file. 0 underruns outside a change.
- [ ] **Step 3:** The gates; WAV pairs for the user (Commando, Last Ninja 2, Arkanoid, International Karate, an RMT, an NSF). The manual's page, README, NOTICE (ASAP, the 6502 players' authors by name, cRSID). Commit.
