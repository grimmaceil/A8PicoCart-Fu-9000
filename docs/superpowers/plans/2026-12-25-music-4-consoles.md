# Music 4: the consoles' music. Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Game Boy (GBS), Master System and Mega Drive (VGM, VGZ) and Super Nintendo (SPC) tunes play in the music session.

**Architecture:** three cores behind `music.h`. GBS runs on the cart's own Game Boy core without its LCD; VGM joins plan 3's `vgm` core (the register lists), with an FM of our own over MAME's tables and the Master System's `psg()`; SPC is
blargg's snes_spc with its fast DSP. The user, 2026-12-25: "if we aren't growing the size too much then ok": all of it at most 64K of flash.

**Tech Stack:** as plan 1.

**Spec:** [../specs/2026-12-25-music-player-design.md](../specs/2026-12-25-music-player-design.md). Study: `.superpowers/sdd/2026-12-25-music/research-chips.md`, sections 2, 3 and 6; prototypes `P/chips/bench/` (`fm_own.c`, `fmtab.h`, `vgm.c`,
`spc_host.cpp`, `mkspc.py`), sources `P/chips/src/`.

## Global Constraints

Plan 1's and plan 3's, and:

- **Nothing from Genesis Plus GX** (its licence is non-commercial): the tables are MAME's (GPL-2+), which are the same, number for number.
- **No flash write in a session:** a VGZ with drum samples is refused, `VGZ with samples: unpack to VGM`; the same file as .VGM plays.
- The games' cores (`gb/`, `sms/`) keep their bytes: `engine_identity` and their gates before and after.
- What depends on `mu.rate` is worked out in `*_song`, never in `*_open`.
- Order of work is the order of the tasks; what doesn't fit into 64K together stays out from the end of the list.

## Review Focus

1. A header or a loop offset that points outside the file, a data block longer than the file: refused or played to the cut, nothing written outside. (Tasks 1, 2)
2. A GBS whose load address, stack or bank count is nonsense, whose init never returns, or which switches banks every field. (Task 1)
3. A VGM for a chip the cart has not (YM2151, OPL, a second chip): refused by name. (Task 2)
4. A VGZ whose loop begins in the middle of an inflated block: the loop is heard without a gap. (Task 2)
5. An SPC of an odd length, without its ID666 text, or with the text form of it; its length and fade from there. (Task 3)

---

### Task 1: GBS

**Files:** Create `FW/gbs/gbs.c`, `UPSTREAM.md`, `tests/music/mkgbs.py`, `run_gbs.sh`. The processor and the sound are `FW/gb/`'s, compiled a second time for this overlay with macros of its own.

**Interfaces:** Produces `const char *gbs_open(uint8_t *ram, uint32_t n)`, `void gbs_song(int k)`, `void gbs_play(int32_t *out, int n)`.

- [ ] **Step 1:** Tests: made-up files (tones on four voices, the timer's and the VBlank's rate, a bank switch, two songs); at least five real ones against GME's register writes and levels. Expected: FAIL.
- [ ] **Step 2:** Init and play by a stub, HALT for the rest; bank 0 for good and two 16K slots, the oldest leaves. `mu.song` from the header, 4 voices.
- [ ] **Step 3:** PASS; at most 6.5 ms with a bank fetched in the field; the Game Boy's gates unchanged. Commit.

### Task 2: The Sega chips

**Files:** Create `FW/vgm/fm.c`, `FW/vgm/fmtab.h` (by `tools/mkfmtab.py` from MAME's formulas). Modify `FW/vgm/vgm.c` (commands $50, $52, $53, $67, $80-$8F, $90-$95, $E0; the loop), `tests/music/run_ay.sh`.

- [ ] **Step 1:** Tests: the FM bit for bit the study's on 106,680 samples, all eight algorithms; five real .VGM and .VGZ of each console against libvgm; a loop heard without a gap. Expected: FAIL.
- [ ] **Step 2:** The study's FM (an operator at a time, up to 48 samples), averaged to a level a line; the PSG; a .VGZ's window and tables at the loop kept (35K). Voices: 6 FM, the PSG as one, the drums as one.
- [ ] **Step 3:** PASS; at most 5.5 ms; plan 3's lists unchanged to the last bit. Commit.

### Task 3: SPC

**Files:** Create `FW/spc/` (snes_spc `ec8ee2b`'s fast DSP and SPC700, cut to what plays; LGPL-2.1, `LICENSE`, `UPSTREAM.md`), `tests/music/mkspc.py`, `run_spc.sh`.

**Interfaces:** Produces `const char *spc_open(uint8_t *ram, uint32_t n)`, `void spc_song(int k)`, `void spc_play(int32_t *out, int n)`.

- [ ] **Step 1:** Tests: the study's two made-up files; at least five real ones against snes_spc's accurate DSP, the level a field within 0.5 dB. Expected: FAIL.
- [ ] **Step 2:** 64K to RAM, the DSP's registers at $10100, 32,000 Hz to the lines' rate; title, author, length from ID666. **Pitfall:** the wrong `SPC_DSP.h` plays silence, fast.
- [ ] **Step 3:** PASS; at most 8.6 ms on NTSC, 10.8 on PAL, the study's worst file named. Commit.

### Task 4: Into the session

- [ ] **Step 1:** `C_GBS`, `C_SPC`, the names `GBS`, `VGM`, `VGZ`, `SPC`, overlays, statics; the simulator's runs for a made-up file of each; the gates.
- [ ] **Step 2:** The manual's table, `NOTICE`, WAV files for the user. Commit.
