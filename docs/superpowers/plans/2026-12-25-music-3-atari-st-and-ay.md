# Music 3: the Atari ST and the other AY computers. Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Atari ST tunes (YM; SNDH through a converter on the PC), Spectrum and CPC tunes (PT3, VTX, AY) and MSX tunes (KSS) play in the music session.

**Architecture:** one sound chip engine, `ay.inc` (AY-3-8910 and YM2149, by events), in two overlays: `vgm` plays register lists (the converter's .VGZ; plan 4 adds the Sega chips to it), `ay` plays YM, VTX and PT3 and, with the cart's
own Z80, AY and KSS. No 68000 on the cart: the converter runs the tune's once, on the PC.

**Tech Stack:** as plan 1; the converter C++ with zlib, Visual Studio 2022.

**Spec:** [../specs/2026-12-25-music-player-design.md](../specs/2026-12-25-music-player-design.md). Studies: `research-sndh.md`, `research-chips.md` in `.superpowers/sdd/2026-12-25-music/`; prototypes `P/sndh/bench/` (`ay.inc`, `vgay.c`, `ymf.c`,
`sndh2vgz.cpp`), `P/chips/bench/` (`lh5.h`), and `FW/sms/sms_z80.c`.

## Global Constraints

Plan 1's, and:

- **A write lands on its exact chip tick**: time in whole parts of a tick (1/441 for VGM, 1/12288 for YM), never rounded to a fraction of a line.
- What isn't heard runs on: a tone that is off keeps its phase.
- The mix table (AtariAudio's, 5,984 bytes) stays in flash, one for both overlays. The one filter: four steps a line, 32 taps, as in `mos`.
- A format counts as in only when real files of it have played against another player on the PC. One that hasn't stays out of the menu's names.
- Opening a packed YM takes up to 1 s: core 1 shows the last silent field meanwhile; nothing else is needed.

## Review Focus

1. A packed file whose stream is cut or spoiled: refused or played to the cut; the unpacker never writes outside its window. (Tasks 1, 2)
2. A .VGZ or .VGM that isn't for a chip the cart has: refused by name, before plan 4 the Sega chips too. (Task 1)
3. A YM file kept as an LHA archive with another file name length, or with a header that begins like gzip's. (Task 2)
4. An AY or KSS file whose init never returns, or whose blocks overlap the player's own stub. (Task 3)
5. The converter: a folder dropped on it, a name with letters outside ASCII, a tune with 0 or 99 subtunes, one it can't run: a message, and on with the rest. (Task 4)

---

### Task 1: The register lists

**Files:** Create `FW/vgm/vgm.c`, `FW/vgm/ay.inc`, `FW/vgm/ay_mix.c` (flash), `tests/music/mkay.py`, `tests/music/run_ay.sh`.

**Interfaces:** Produces `const char *vgm_open(uint8_t *ram, uint32_t n)`, `void vgm_song(int k)`, `void vgm_play(int32_t *out, int n)`; `ay.inc`: `ay_wr(int r, int d)`, `ay_run(...)` as the prototype has them.

- [ ] **Step 1:** `mkay.py`: made-up .VGM and .VGZ files with writes at known ticks, one with SID voices, one with DMA sound, bad ones. `run_ay.sh`: `same` (the 39 converted tunes, `MUS_DIR`: bit for bit the prototype's), `made`, `bad`. Expected: FAIL.
- [ ] **Step 2:** The prototype into `FW/vgm`; `wave` for three voices and the DMA sound, `note` from the tone periods, title, author, year, `len` from the header; `end` at the list's end.
- [ ] **Step 3:** PASS; M0+ with a cold cache: Broken Buzzer at most 6.5 ms. Commit.

### Task 2: YM, VTX, PT3

**Files:** Create `FW/ay/ay.c`, `FW/ay/ym.c`, `FW/ay/lh5.h`, `FW/ay/pt3.c` (after pt3player aaa5c32, MIT), `UPSTREAM.md`.

**Interfaces:** Produces `const char *ay_open(uint8_t *ram, uint32_t n)`, `void ay_song(int k)`, `void ay_play(int32_t *out, int n)`.

- [ ] **Step 1:** Tests: 31 YM files against AtariAudio's lines (24 the same to the last bit, 7 at 99.9%, as the study); PT3 and VTX against a second player's register writes, frame for frame, on at least five real files each. Expected: FAIL.
- [ ] **Step 2:** The cores. YM2, YM4, `YM Tracker` and `YM Digimix` files refused by name.
- [ ] **Step 3:** PASS; YM at most 6.0 ms, PT3 at most 3. Commit.

### Task 3: AY and KSS

**Files:** Create `FW/ay/z80run.c`. Modify `FW/ay/ay.c`. The Z80 is `FW/sms/sms_z80.c`, compiled a second time for this overlay with its own memory and port macros, unchanged for the Master System.

- [ ] **Step 1:** Tests: at least five real files each, register writes against GME's (AY) and libkss's (KSS, PSG and SCC). Expected: FAIL.
- [ ] **Step 2:** Spectrum: 3.5 MHz, 50 Hz interrupt, ports $FFFD and $BFFD, the beeper on $FE; CPC: 4 MHz, the AY at 1 MHz. MSX: 3.58 MHz, ports $A0 and $A1, the SCC at $9800, banks read from the file as NSF's are.
- [ ] **Step 3:** PASS; at most 8.6 ms; the Master System's gates unchanged. YM2413 tunes refused by name. Commit.

### Task 4: The SNDH converter

**Files:** Create `tools/sndh2vgz/` (`sndh2vgz.cpp`, AtariAudio's files with their licence, `build.bat`, `README.md`), as `tools/a8video` is laid out.

- [ ] **Step 1:** `python tools/sndh2vgz/test.py`: 39 tunes (`MUS_DIR`) give the files the study's Linux build gave, byte for byte once unpacked; Review Focus 5. Expected: FAIL.
- [ ] **Step 2:** The study's 76 lines, zlib in, `\` paths, folders, several files; a .VGZ a subtune named `Title 01.vgz`, beside its source, never over an existing file.
- [ ] **Step 3:** PASS with the .exe built here. Commit (the .exe comes with the release, not into the repository).

### Task 5: Into the session

- [ ] **Step 1:** `C_VGM`, `C_AY`, their names, overlays and statics; the simulator's runs for a made-up YM and VGZ; the gates.
- [ ] **Step 2:** The manual's page with the converter's use, README, `NOTICE` (AtariAudio, pt3player, zlib), WAV pairs. Commit.
