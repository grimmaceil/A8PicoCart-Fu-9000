# Music 1: logs out, the player, the pictures, the trackers. Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a MOD, MED, S3M, XM, IT, AHX or Hively file starts from the cart's menu and plays with moving pictures, on a firmware without logs.

**Architecture:** one more console session (`CV_MUS`) on the proven field loop. A core makes n outputs a field, `music.c` turns them into levels, text and keys, `vis.c` draws. SID, SAP and NSF (plan 2), the AY
family (plan 3) and the consoles' chips (plan 4) are cores behind the same interface.

**Tech Stack:** C for the RP2040 (SDK 1.5.1), Thumb-1, 6502 (MADS), rp2040js, gcc in WSL.

**Spec:** [../specs/2026-12-25-music-player-design.md](../specs/2026-12-25-music-player-design.md). Prototypes, git-ignored: `P` = `.superpowers/sdd/2026-12-25-music/tmp`.
`FW` = `source/Pico VSCode Project/a8_pico_cart`, `ROM` = `source/Atari Boot ROM`.

## Global Constraints

- One path, the simplest. The fewest lines and layers that do the job: no wrappers or helpers for their own sake, no defensive checks the hardware can't produce, smallest types, flags as bits, constants in ROM or
  flash. Speed, not style. Comments may be dense (the why, the timing, the hardware).
- Core 1's engines stay as Task 1 leaves them. No cycle more in any timed loop. Clock 250 MHz, flash 62.5 in a session.
- A field: a core at most 8.6 ms (NTSC) or 10.8 ms (PAL) in the simulator, the cache emptied before each; picture at most 2.9, session at most 0.4.
- A core's code and constants in its overlay, 37,088 bytes less the stack; its static variables NOLOAD in `mu_ram`; nothing of music in the common `.bss` but `mus.c`'s own few bytes.
- No pointers to functions (`tests/stack_room.sh` follows only calls by name). No flash write in a session.
- No tune, no ROM, nothing made from one in the repository; tests SKIP without the user's or fetched files, `MUS_DIR=`.
- `tests/check_private.py` before every commit. No push and no flash: each needs the user's yes.

## Review Focus

1. Every file in the folder is refused: next/previous must stop after one round, with the message, not search for ever. (Task 3)
2. A module cut short or with offsets past its end: refused or played to the cut, never a read outside the file. (Task 5)
3. A tune that ends in its first field, or is silent throughout: goes on to the next after 3 s, no storm of changes. (Task 3)
4. Right held down or pressed during a change: one tune a press. (Task 3)
5. `mod.name` without an extension, `MOD~1.ECH`, a text called `mod.txt`: the first two play, the third opens as text. (Task 3)

---

### Task 1: The logs out, the inputs' own way, Mr. Robot, the clock line

**Files:** as `P/inputs/logs-out.patch` (53) and `P/inputs/robot-and-clock-line.patch` (14 and `rom.h`); `ROM/version.inc`; `docs/HANDOFF.md`, `docs/TEST-LOG.md`, the PDF manual.

**Interfaces:** Produces: `vid_in_irq` on core 0 (on in `game_run` only), `vpad_irq`, `cv.pad`, `cv.key` as before; `A8_LOG`, `vtrace_t`, `AR_VT`, `nes_mark`, `ns_mark`, `nes_time_t` are gone.

- [ ] **Step 1:** `git apply` the two patches in that order; `version.inc` to v0.4.1; `tools/mkrom.py`, then `tools/mkrom.py --check`: no difference.
- [ ] **Step 2:** `./build.sh` in a clean tree (`git archive`), a build folder of its own. Expected: no warning, `__flash_binary_end` near `0x1005C868`.
- [ ] **Step 3:** The gates 2 to 4 of DEVELOPMENT.md. Expected: `engine_identity`'s only changed names are those in `research-inputs.md` section 4; `ram_only`, `stack_room`, `run_tests` PASS.
- [ ] **Step 4:** Commit the two patches as two commits. Then the bench: `sim` (with the XL/XE scan's new PAL run), `video` with `CONTROLS=1`, `altirra`. Expected: no unexpected result.
- [ ] **Step 5:** `tools/mkmanual.py`; TEST-LOG and HANDOFF; commit.

### Task 2: The interface and the third player

**Files:** Create `FW/music.h`. Modify `ROM/cplayer.asm`, `tools/mkrom.py`, `FW/cplayer.h` (made), `tests/test_cplayer.py`.

**Interfaces:** Produces: `mplayer_img`, `mplayer_bin` (in `cplayer.h`), and `music.h` = `P/display/music.h` with these changes, which every later task uses:
- `void x_play(int32_t *out, int n)`; `mu.mix[312]` (`int32_t`) is what it is given;
- `mu.beat`: bit 0 this field begins a row's beat, bit 7 the core knows the beat (trackers);
- `mu.quiet` (fields of silence so far), `mu.tries` (files refused in this change);
- `MU_RAM` follows from `sizeof(mu_t)`; `mu_ram` aligned to 8.

- [ ] **Step 1:** In `tests/test_cplayer.py` add the machine `mplayer` from `P/display/test_mplayer.py`: NTSC and PAL, WSYNC release 104 and 105; asserts PRIOR at 107/108, COLBK at 111/112 outside line 200, the latest WSYNC at
  most 103, the picture's bytes on cycles 20-98. Run: `python3 tests/test_cplayer.py`. Expected: FAIL, no `mplayer_bin`.
- [ ] **Step 2:** `cplayer.asm`'s four `.if MUS` edits (`P/display/cplayer.asm`, `patch.py`); `mkrom.py` assembles it three times.
- [ ] **Step 3:** Run it again: PASS; `mkrom.py --check` clean; `gplayer_bin` and `aplayer_bin` byte for byte as before.
- [ ] **Step 4:** Commit.

### Task 3: The session

**Files:** Create `FW/music.c`, `FW/font8.h`, `tests/test_music.c`. Modify `FW/session.c`, `session.h`, `cvideo.h` (`CV_MUS` = 4), `arena.h`, `memmap_custom.ld`, `atari_cart.c` (`is_valid_file`), `CMakeLists.txt`, `tests/run_tests.sh`.

**Interfaces:**
- Consumes: `music.h`, `mplayer_*`, `vis_open/frame/next/colour` (Task 4), `x_open/x_song/x_play` (Task 5).
- Produces: `int is_music_file(const char *name)` (core + 1, 0 none); `const char *mus_open(void)`; `void mus_main(void)`; `void mus_level(void)` (`mu.mix` to `cv.snd[0]`, `cv.k`); `void mus_voices(void)`;
  `void mus_text(void)`; `int mus_step(int dir)` (0, or 1 when every file was refused).

- [ ] **Step 1:** `tests/test_music.c` with a made-up core (a 440 Hz sine, two songs, `end` after 100 fields) over a folder image made as `mkflashfs.c` does. Tests: `level_quiet` (a sine at -34 dB reaches levels under 5 and over 55
  within a second), `level_never_clips` (from silence to full scale: 0 to 60, no wrap), `names` (Review Focus 5 and the table of extensions), `step_order` (305 names, both ways, as the menu's sort), `step_all_refused` (one
  round, returns 1), `silent_tune` (changes after 3 s, once), `held_key` (one change), `pal_first_field` (`vid_mstd` PAL: field 0 has 312 samples, rate 15,557). Run: `tests/run_tests.sh`. Expected: FAIL to link.
- [ ] **Step 2:** `music.c` from `P/display/{mus,folder,loop}.c`, with the spec's section 5: wait for `vid_mstd` first; `mus_level` = high-pass then the peak's gain (`tk_level` in `P/trackers/xmpa8/own/tk.c`), no `mu.err`. No `snprintf`.
- [ ] **Step 3:** `ns_frame`: for `CV_MUS` no `cv_dlist` and its copy, `vid_cur` still steps. `game_open`'s branch: `mu.path`, `vid_session_open(mplayer_img, mplayer_bin)`, the list by `f_lseek` and `f->sect` (no `bigcart_feed`), the
  overlay, `x_open`, `ns_open(NULL, mplayer_bin, 0)`, `ns_bot[i] = vid_win[i]`.
- [ ] **Step 4:** `arena.h`: `AR_MU` 44,352, `AR_MU_RAM` behind it, up to 128,268, with their asserts. `memmap_custom.ld`: a NOLOAD section a core, all at `cart_ram + AR_MU_RAM`, asserted below the arena's end.
- [ ] **Step 5:** Run the tests: PASS. Commit.

### Task 4: The pictures

**Files:** Create `FW/vis.c`, `FW/ear.h`, `FW/visart.h`, `tools/mkart.py`, `tests/test_vis.c`. Modify `tests/run_tests.sh`.

**Interfaces:** Consumes: `music.h` (`mu_row`, `mu_line`, `mu.voices/vol/hit/note/wave/beat`, `cv.snd[0]`, `cv.k`, `mu.vis`). Produces: `void vis_open(void)`, `void vis_frame(void)`, `void vis_next(void)`, `void vis_colour(void)`.

- [ ] **Step 1:** `tests/test_vis.c`: every picture with every palette, 600 fields of a made-up mix: `rows_all_written` (all of 0-159 and nothing outside, a pattern beforehand), `flash_limit` (the strict count of `P/visuals/flash.py`: at most 3 a
  second), `state_fits` (3,072 bytes). Expected: FAIL to link.
- [ ] **Step 2:** `P/visuals/vis.c` to 160 lines on `music.h`'s names; the FFT's work area in lines `vis_frame` then draws over; `mu.beat` used when bit 7 is set.
- [ ] **Step 3:** The toasters again: body silver (grey by GTIA 9 with hue 0 on both lines), slots and lever to be seen, wings no longer than the body, toast brown. Contact sheets of all six in all seven palettes; look at them.
- [ ] **Step 4:** Tests PASS; the M0+ run (`P/visuals/arm.sh` adapted): at most 2.9 ms with a cold cache. Commit.

### Task 5: The trackers' core

**Files:** Create `FW/trk/` (`trk.h`, `trk.c`, `trk_mix.c`, `trk_loop.S`, libxmp's files as `mk.py` makes them, `hvl.c`, `LICENSE`, `LICENSE.hively`, `UPSTREAM.md`), `tests/music/run_trk.sh`. Modify `memmap_custom.ld` (`.ov_trk`), `CMakeLists.txt`, `NOTICE`.

**Interfaces:** Consumes: `music.h`. Produces: `const char *trk_open(void)`, `void trk_song(int n)`, `void trk_play(int32_t *out, int n)`; `hvl_*` the same three.

- [ ] **Step 1:** `tests/music/run_trk.sh`: libxmp's own test files (fetched at 5c63c2f7 into a git-ignored folder; SKIP without) against the untouched libxmp: 260 the same but for 21 in place only, as the study's `t2.sh 1500` counts them; `cut`: each file
  cut at 25, 50 and 75% under the address sanitizer (Review Focus 2); `tempo`: BPM 130 over 180 s within 2 ms of it2play's. Expected: FAIL, no core.
- [ ] **Step 2:** `P/trackers/xmpa8` into `FW/trk`: rate `mu.rate`; the tick's remainder carried; arena `mu_ram` with 73,968 bytes or what `MU_RAM` leaves; static variables in the NOLOAD section; packed modules refused with `Packed module: unpack it first`.
- [ ] **Step 3:** Title, kind, songs (libxmp's sequences), `end`, `mu.beat` from the rows, `note`, `hit`, and `wave` for the first 8 voices: the mix after a voice less the mix before, every second sample.
- [ ] **Step 4:** Tests PASS; on the M0+ with a cold cache: 4th_Symmetriad.it at most 6.9 ms with the waves on. Commit.

### Task 6: All of it on the simulated machines

**Files:** Modify `tests/sim/video_sim.mjs`, `tests/sim/video_run.sh`, `tests/README.md`. Create `tests/music/mkmod.py` (a made-up MOD and a made-up AHX).

- [ ] **Step 1:** `video_run.sh` runs for the made-up MOD: 400/800 and XL, NTSC and PAL, ESC, P, C, fire, right (change of tune), RESET on an even and on an odd slot, the button. Checked: the picture's bytes and levels against the PC build, no
  wrong bus read, D0-D7 never out but in a cart read, 0 underruns outside a change of tune.
- [ ] **Step 2:** The time of core, picture and session together, the six heaviest real tunes: under 13.0 ms with the factor 1.10 on NTSC, 15.5 on PAL.
- [ ] **Step 3:** `P/listen/`: WAV pairs, ours at 60 levels and libxmp's, for the user. Commit.

### Task 7: The release build

- [ ] **Step 1:** All gates, the bench's three suites, on the UF2 that will be flashed. Its md5 and results in TEST-LOG.
- [ ] **Step 2:** The manual: a page `Music.md` (keys, formats, what isn't played, credits and links at its end); README's changelog; `NOTICE`; HANDOFF; the PDF. The Atari computers' features stay first.
- [ ] **Step 3:** Ask the user for the flash. Their machines decide.
