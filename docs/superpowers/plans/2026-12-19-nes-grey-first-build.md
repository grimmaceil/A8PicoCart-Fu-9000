# A NES cartridge for the Atari: the first build (HIP grey, 30 pictures a second) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A NES emulator firmware for the A8PicoCart board. To the Atari it is a cartridge like the A8PicoCart (it holds the machine at power-on, shows the menu, answers the bus with the cart's proven timing), but it serves NES games and nothing else: a mapper-0 `.NES` file picked from its menu runs on the board's Pico and plays on the Atari in HIP grey at about 30 pictures a second, with POKEY sound and the Atari's sticks and keys as two NES pads.

**Architecture:** Its own firmware in its own repo (this folder), started from the A8PicoCart fork's source at `video-pal` 70c7f57 and stripped of everything that serves Atari cartridges, disks, tapes, XEX files, text and videos. Kept as they are: start-up, the menu ROM (byte-identical) and its engine, the bus timing scan, the USB flash file system, the video transport. The InfoNES core (three upstream files, mapper 0 only; none of upstream's SD card, USB, DVI or menu code) runs on core 0 from flash at 125 MHz in place of the video player's file producer. The game's program ROM is read in place from the cart's flash file system through a table of its 512-byte sectors, the way the cart's cartridge engine (`bc800.S`, `bigcart.h`) reads a cartridge; only its 8K of graphics is copied to RAM. The hardware is the A8PicoCart as it is: no pin changes. Core 1's `emulate_video` serves the existing 8K window, per-line records and field ring; a second 6502 player image (`nplayer`) sets the HIP grey registers and copies the Atari's inputs to `$D5F8-$D5FD`. Pure conversion code (grey table, packer, pads, sound level, timing stats) lives in `nes_video.c` and is tested on the host.

**Tech Stack:** C11 and C++17 on the Pico SDK 1.5.1 (arm-none-eabi-gcc, WSL distro `Ubuntu`), MADS 6502 assembler via `tools/mkrom.py`, gcc host tests (`tests/run_tests.sh`), the bus simulation (`tests/sim`, rp2040js) through `tests/bench.py`.

**Spec:** `docs/superpowers/specs/2026-12-19-nes-grey-first-build-design.md`

## Global Constraints

- **Scope is 30 pictures a second in grey and nothing else** (the user, 2026-12-19). No colour, palette snoop, other mappers, saves, PAL work, second stick button, or multi-key trick.
- **NES cartridges only, and NES formats kept apart from the Atari's** (the user, 2026-12-19). The one NES format is the iNES cartridge file: the extension `.NES` **and** the `NES\x1A` magic. No Famicom Disk System (`.FDS`), no `.NSF`, no `.UNF`, no headerless dump. The cart's own types are untouched: `.CAR`, `.ROM`, `.BIN`, `.XEX`, `.ATR` and the rest stay Atari files whatever their bytes, a `.NES` file is never offered the Atari cartridge type list, and an Atari file is never tried as a NES game.
- **This is a NES emulator, not an Atari cartridge emulator** (the user, 2026-12-19/20). It works as an Atari cartridge; it serves NES games instead of Atari ones. Bare and minimal: no code that serves an Atari cartridge, disk, tape, XEX, text file or video stays in the finished firmware.
- The repo is this folder, `source\A8PicoCart-NES`, branch `nes`, tag `cart-base` = the cart's `video-pal` 70c7f57. The cart's folders (`source\A8PicoCart\*`) are never edited; `git fetch cart` only reads one. The `cart` remote's push URL is `DISABLED` and `push.default` is `nothing`: nothing can reach the cart's repo, and a bare `git push` fails. `origin` is the user's **private** GitHub repo `A8PicoNES` (added on their word, 2026-12-20): only the controller pushes, `git push origin nes` after a task's review is clean; implementers and reviewers never push; its visibility is the user's to change. Later cart fixes come by `git cherry-pick -x`, never by merge.
- Kept files stay at their paths (`source/Pico VSCode Project/a8_pico_cart/...`) and the build target stays `a8_pico_cart`: the tests and later picks depend on both.
- **The timed code must compile exactly as the cart's.** After every commit that touches the firmware: `python3 tests/engine_identity.py ~/nes-ref-build/a8_pico_cart.elf build/a8_pico_cart.elf $L` with `L="emulate_boot_rom emulate_boot_rom_ras emulate_video emulate_video_ras emulate_reset_sled_ras video_core1 vt_irq measure_bus_timing bus_scan_loop bus_scan_loop_xl scan_xl_cycles.constprop.0 scan_xl_cycles.constprop.1 bc_ssi bc_leave"`: every body `same` (the caller check counts for the engines only). A function reported `missing` was dropped by the linker because nothing references it: that is a failure too. `boot_rom_atr_mode` stays a global passed as a variable (a literal 0 makes both menu engines vanish). The one planned difference is Task 6's branch in `emulate_video`'s write chain.
- The menu ROM (`A8PicoCart.asm`, `banner.asm`, `banner.inc`, `keytable.bin`) stays byte-identical in this plan: `python tools/mkrom.py --check` passes and `rom.h` does not change. Rows 22 and 23 of the menu then still name disk, BASIC, printer and Remember keys that answer nothing; correcting those two text rows is a later, separate change.
- The menu engine (`emulate_boot_rom`) runs on core 0; core 1 runs `emulate_video` alone, launched for a session. The emulator takes core 0 after ACTIVATE, where a video's producer ran.
- The board is the purple Pico clone: clk_sys 250 MHz at 1.10 V, never changed. Flash 62.5 MHz for the menu, 125 MHz (`bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY)`) during a NES session only.
- Core 1's read paths in `cart_engines.h` are not edited. The one edit to its write chain (Task 6) is its own commit, its own build, its own bus-simulation run and its own flash on the real 800.
- No 6502 code runs from cart space. All `$D5xx` writes come from Atari RAM, in blank lines, each followed by at least three bus cycles that are not the cart's.
- No flash write while core 1 serves the Atari.
- Tight code, dense comments: the fewest lines and layers that do the job, no wrappers or helpers for their own sake, no defensive checks the hardware can't produce, smallest types, flags as bits, constants in flash. Comments carry the why, the timing and the hardware.
- No ROM image, no machine details (host names, addresses) in the repo (`tests/check_private.py`). The user supplies the `.NES` file on the cart's drive and, for host tests, by the `NES_ROM` environment variable; a host test without it prints `SKIP` and passes.
- WSL build folders are this project's own (`~/nes-build`, `~/nes-ref-build`); never the cart's (`~/a8picocart-build`, `~/a8pc-*`). No junction is made for `tests/sim/node_modules` (the kept simulation uses `tests/sim/vendor/rp2040js`).
- Long simulations go through `python tests/bench.py` (it logs START/END in `~/.atari-bench/runs.log`); start only when no other session's START is open. Single runs while working stay on this PC.
- Firmware builds run in WSL: `wsl -d Ubuntu`, `BUILD_DIR=~/nes-build ./build.sh`. Test builds are named by `source/Atari Boot ROM/version.inc` (a new series so a UF2 or a `/TIMING.TXT` line is never taken for the cart's: `v0.0.1` the measurement, `v0.0.2` the strip, `v0.0.3` core 1's inputs, `v0.0.4` playable; seven characters at most, digits and dots). No push and no release without the user's explicit OK.
- Never drop a credit: the README's Credits, `CITATION.cff`, the ROM's header lines, the banner's credit lines and the cart's whole git history stay; add InfoNES (Jay's Factory) and pico-infonesPlus (Frank Hoedemakers / PicoPlus-devel) and ship their GPL texts.
- Real hardware decides: an emulator or simulation pass is not proof. One timing change per flash. What the 800 shows worse is reverted.

## Review Focus

1. **A `.NES` file whose sectors are scattered in the cart's flash, or a 16K program (mirrored at `$C000`):** it plays exactly as a contiguous 32K one. Tests in Task 3 (the host's shuffled sectors) and Task 2 (`nes_map` cases, below).
2. **A `.NES` file that is not a 24,592- or 40,976-byte mapper-0 image** (wrong magic, another mapper, a trainer, a 512-byte-padded dump, zero CHR): the menu shows its error box with a message; nothing is launched. Test in Task 4 (`nes_check` cases).
3. **Core 0 slower than the Atari** (a heavy game, 20 ms frames): the picture and sound slow or repeat, the cart keeps serving, nothing crashes; underruns are counted in `/NESTIME.TXT`. Test in Task 4 (vsim `slow=` run).
4. **RESET on the Atari mid-game:** the OS warm-starts into the cart, `nplayer` signs in again and the same session carries on with the grey registers set again. Test in Task 5 (vsim's new `reset=FRAME` option); the real OS's RESET is checked on the user's 800 in Task 7 Step 6.
5. **Every button held at once, and a stray key:** all eight buttons of both pads read together (none is an ordinary keyboard key); a key that is not P or ESC does nothing; P held does not toggle the pause over and over. Tests in Task 2 (`nes_pads`, `nes_pause_key`) and Task 7 (the pause's edge).

---

## File structure

All paths are in this repo. `FW` = `source/Pico VSCode Project/a8_pico_cart`.

| File | Responsibility |
|---|---|
| `FW/nes/infones/*` (new) | Pinned copies from pico-infonesPlus 9be9fbf: `InfoNES.cpp`, `InfoNES.h`, `InfoNES_System.h`, `InfoNES_Types.h`, `InfoNES_Mapper.h`, `InfoNES_pAPU.cpp`, `InfoNES_pAPU.h`, `K6502.cpp`, `K6502.h`, `K6502_rw.h`, `InfoNES_NSF.h`, `InfoNES_FDS.h`, `InfoNES_Region.h`, `mapper/InfoNES_Mapper_000.cpp`, `zapper.h`, `doc/GPL2`, plus `LICENSE` and `UPSTREAM.md` (commit, file list, every local edit) |
| `FW/nes/shim/FrensHelpers.h`, `settings.h`, `util/work_meter.h` (new) | The three headers upstream's submodules would supply |
| `FW/nes/nes_mapper0.cpp` (new) | Mapper table with mapper 0 only; null definitions/stubs for the other mappers', NSF's, FDS's and the region unit's symbols |
| `FW/nes/nes_port.cpp` (new) | The `InfoNES_*` platform callbacks; calls the C interface below |
| `FW/nes_video.h`, `FW/nes_video.c` (new) | Pure C, no SDK: the program ROM's sector table (`nes_prg`, `nes_map`), grey table, line map, HIP packer, pads, sound level, iNES check, timing stats |
| `FW/atari_cart.c` (modify) | `is_nes_file`, `nes_open`, `nes_run`, the per-frame and per-line hooks, menu dispatch, `/NESTIME.TXT` |
| `FW/cart_engines.h` (modify, Task 6 only) | One compare in `emulate_video`'s write chain |
| `FW/video.h`, `FW/video.c` (modify) | `VID_REG_IN`, `VID_PRIOR_HIP10`; `vid_build_field` gains a per-field PRIOR |
| `FW/CMakeLists.txt` (modify) | The C++ sources, include paths, C++17, `NDEBUG` for the emulator units |
| `source/Atari Boot ROM/nplayer.asm` (new) | The NES player image (from `vplayer.asm`) |
| `tools/mkrom.py` (modify) | Builds `nplayer.asm` into `FW/nplayer.h` (`NP_*`, `nplayer_bin`, `nplayer_img`) |
| `tests/test_nes.c` (new) | Host tests of `nes_video.c` |
| `tests/nes/nes_host.cpp`, `tests/nes/run_nes_host.sh` (new) | The emulator through `nes_port`'s C interface on the host; writes PGM pictures |
| `tests/video/vsim.c` (modify) | `player=nes`, HIP fields, the input registers |
| `tests/run_tests.sh` (modify) | Runs the new tests |

**The C interface between `nes_port.cpp` and the firmware** (declared in `nes_video.h`, `extern "C"` under `__cplusplus`):

```c
// called by nes_port.cpp; defined in atari_cart.c (firmware) and tests/nes/nes_host.cpp (host)
void *nes_alloc(unsigned n);                     // the emulator's RAM, from cart_ram; never freed
void nes_line(int y, const uint16_t *px);        // a drawn NES line (y 4-235), 256 grey levels 0-15 (bit 15: backdrop mark)
void nes_sound(int raw);                         // one sample a NES scan line: upstream's mix weights, no DC blocker
int  nes_frame(uint8_t pad[2], int drawn);       // once a NES frame: publishes a field, waits for room; 1 = quit
// called by the firmware; defined in nes_port.cpp
int  nes_start(const uint8_t hdr[16], const uintptr_t *sec, uint8_t *chr, uint8_t *piece);
                                                 // hdr: the file's first 16 bytes; sec[k]: where file sector k (512 bytes) is in memory;
                                                 // chr: 8,192 bytes of RAM for the graphics; piece: 512 bytes of RAM. 0 ok
void nes_main(void);                             // InfoNES_Cycle(): returns when nes_frame returned 1
// the program ROM read in place; defined in nes_video.c, read by K6502_rw.h (which includes nes_video.h)
extern uintptr_t nes_prg[65];                    // the byte at CPU address a ($8000-$FFFF): *(const uint8_t *)(nes_prg[(a - 0x7FF0) >> 9] + a)
void nes_map(const uintptr_t *sec, unsigned prg16k, uint8_t *piece);   // fills nes_prg from the file's sector addresses
```

---

### Task 1: The repo, the reference build, and the emulator core linked into the firmware

**Files:**
- Create: `FW/nes/infones/*`, `FW/nes/shim/*`, `FW/nes/nes_mapper0.cpp`, `FW/nes/nes_port.cpp`, `FW/nes_video.h` (the interface block above only), `FW/nes_video.c` (`nes_prg` and `nes_map` only)
- Modify: `FW/CMakeLists.txt`, `source/Atari Boot ROM/version.inc`

**Interfaces:**
- Produces: `nes_start`, `nes_main` (in `nes_port.cpp`); the declarations of `nes_alloc`, `nes_line`, `nes_sound`, `nes_frame` in `nes_video.h`.

- [ ] **Step 1: Make the repo** (Git Bash, in this folder; its own files, `index.html`, `NES-to-Atari-display-spec.md`, `docs/superpowers/`, collide with no cart path):

```bash
# in this folder (the A8PicoCart-NES project folder)
git init
git remote add -t video-pal --no-tags cart ../A8PicoCart/A8PicoCart-400-800
git remote set-url --push cart DISABLED
git config push.default nothing
git fetch cart
git checkout --no-track -b nes 70c7f57
git tag cart-base 70c7f57
printf '/.obsidian/\n' >> .gitignore
```

  Check: `git push cart nes` and a bare `git push` both fail; `git log --oneline -1` is 70c7f57. Copy `docs/superpowers/plans/2026-12-19-attachments/engine_identity.py` to `tests/engine_identity.py`. Make every path in `docs/superpowers/` repo-relative (no home folder: `tests/check_private.py` refuses them). Commit the design, this plan, the two project files and the script (`NES cartridge: the design, the plan, the identity check`). Set `version.inc` to `v0.0.1`.

- [ ] **Step 2: The reference and the baseline** (WSL, distro `Ubuntu`):

```bash
mkdir -p ~/nes-ref-src && git archive cart-base | tar -x -C ~/nes-ref-src
BUILD_DIR=~/nes-ref-build bash ~/nes-ref-src/build.sh        # once; the cart's own build at 70c7f57
tests/run_tests.sh && BUILD_DIR=~/nes-build ./build.sh
python3 tests/engine_identity.py ~/nes-ref-build/a8_pico_cart.elf build/a8_pico_cart.elf $L   # L: Global Constraints
```

  Expected: tests pass, a UF2 is named, every function `same` (only the version string differs). Record `arm-none-eabi-size`'s line and, from `build/a8_pico_cart.elf.map`, `__bss_end__` and `__HeapLimit`.

- [ ] **Step 3: Import the upstream files** listed in the file table from the clone at commit 9be9fbf (`https://github.com/PicoPlus-devel/pico-infonesPlus`), unchanged, and write `UPSTREAM.md`. Commit them alone, before any edit, so later diffs show only ours.

- [ ] **Step 4: Edit the imported sources, each edit listed in `UPSTREAM.md`:**
  - Remove every `__not_in_flash_func(...)` wrapper (the name stays, the section attribute goes) in `InfoNES.cpp`, `K6502.cpp`, `K6502_rw.h`, `InfoNES_pAPU.cpp`, `mapper/InfoNES_Mapper_000.cpp`, and any `__not_in_flash` on data tables in `InfoNES_pAPU.cpp`. Reason, as a comment in `UPSTREAM.md`: `.data` is copied at power-on before the 400/800's cartridge check.
  - `InfoNES_pAPU.h`: `APU_MAX_SAMPLES_PER_SYNC` from 882 to 8.
  - `InfoNES_pAPU.cpp`: replace the third `ApuQual` row with `{0x71F0DDB2, 0x71F0DDB2, 0x71F0DDB2, 65536, 114, 15720, 7471104}` (one sample a NES scan line; `pAPU_QUALITY` stays 3).
  - `InfoNES.cpp`: the four `Frens::f_malloc` calls and `InfoNES_pAPU.cpp`'s one become `nes_alloc` calls; the `f_free` calls go.

- [ ] **Step 4b: The program ROM read in place, 512 bytes at a time** (the cartridge engine's row scheme, `bigcart.h:352-358`: a word per 512-byte piece holding the piece's address less its offset, so a read is one table load and one add, as the upstream bank lookup it replaces). Each edit listed in `UPSTREAM.md`:
  - `nes_video.c` defines `uintptr_t nes_prg[65]` and `void nes_map(const uintptr_t *sec, unsigned prg16k, uint8_t *piece)`; `K6502_rw.h` includes `nes_video.h`. The byte at CPU address `a` (`$8000-$FFFF`) is `*(const BYTE *)(nes_prg[(a - 0x7FF0) >> 9] + a)`. File sector `k` holds program bytes `512k - 16` on (the 16-byte iNES header), so for a 32K program `nes_prg[k] = sec[k] - 512 * k + 16 - 0x8000`, k = 0-64 (entry 64 is the last 16 bytes: the vectors).
  - A 16K program is at `$8000` and again at `$C000`: entries 0-31 as above, entries 33-64 are `sec[k - 32] - 512 * (k - 32) + 16 - 0xC000`, and entry 32 (addresses `$BFF0-$C1EF`) is where the two meet: `piece` gets the program's last 16 bytes (from `sec[32]`) then its first 496 (from `sec[0] + 16`), and `nes_prg[32] = (uintptr_t)piece - 0xBFF0`.
  - `K6502_rw.h:119`: `return ROMBANK[(wAddr - 0x8000) >> 13][wAddr & 0x1fff];` becomes the table read above. The four sprite-DMA copies from ROM (`K6502_rw.h:509-521`, `InfoNES_MemoryCopy(SPRRAM, &ROMBANKn[...], SPRRAM_SIZE)`) become one 256-byte loop through the table (a page can cross a sector). `grep -n "ROMBANK\|ROMPAGE\|\bROM\b" ` over the imported files: no other read of program ROM may remain (mapper 0's `ROMBANKn = ROMPAGE(n)` lines are removed; `Map0_Init` keeps its `PPUBANK[n] = VROMPAGE(n)` lines, which now point into `chr` in RAM, so the picture code is not touched).

- [ ] **Step 5: Write the shims and `nes_mapper0.cpp`.**
  - `shim/FrensHelpers.h`: nothing but what still compiles after Step 4 needs. `shim/settings.h`: a struct with `flags.removeSpriteLimit` and `extern` object `settings`. `shim/util/work_meter.h`: empty inline `util::WorkMeterMark(uint16_t)` and `util::WorkMeterReset()`, no `MARKER_*` (`InfoNES.cpp` defines them).
  - `nes_mapper0.cpp`: `MapperTable[] = {{0, Map0_Init}, {-1, NULL}}`, `#include "infones/mapper/InfoNES_Mapper_000.cpp"`, `BYTE *DRAM`, and a definition for every symbol the linker reports missing from the dropped units, each null/false/empty. Expected set: `Map5_Wram`, `Map5_Ex_Vram`, `Map5_Ex_Nam`, `Map5_Gfx_Mode`, `Map5_Ex_Chr_Bank`, `Map4/85/30/13/96/111/19_Chr_Ram`, `Map185_Dummy_Chr_Rom`, `Map188_Dummy`, `Map16_Eeprom`, `Map555_Ram`, `Map16_Remap`, `Map268_Fits`, `SstFlash_Release`, `IsNSF`, `NsfIsPlaying`, `nsfSetupCpuState`, `ApuFdsEnable`, `fds_wave_buffer`, `fdsRenderAudio`, `InfoNES_RomCrc`, `settings`. The linker's list is the authority; define no symbol it does not ask for. (Task 3's host link has no `--gc-sections` and may ask for more of this set: add those then.)

- [ ] **Step 6: Write `nes_port.cpp`.** It defines:
  - `WORD NesPalette[64]`: filled from `nes_grey` (Task 2; until then all 0).
  - `InfoNES_PreDrawLine(int)`: `InfoNES_SetLineBuffer` on a static `WORD[256]`. `InfoNES_PostDrawLine(int line)`: `nes_line(line, buf)`.
  - `InfoNES_PadState(DWORD *p1, DWORD *p2, DWORD *sys)`: `uint8_t pad[2]; *sys = nes_frame(pad, drawn) ? PAD_SYS_QUIT : 0; *p1 = pad[0]; *p2 = pad[1]; drawn = 0;` where `drawn` is a static set to 1 by `InfoNES_LoadFrame` (which returns 0).
  - `InfoNES_SoundOutput(int samples, BYTE *w1..w6)`: for each sample `nes_sound(w1*6 + w2*3 + w3*5 + w4*51 + w5*80)` (upstream `main.cpp:949`'s weights; `w6` unused).
  - `InfoNES_SoundInit/Open/Close` empty (Open returns 1), `InfoNES_GetSoundBufferSize` returns 8, `InfoNES_MessageBox`/`InfoNES_Error`/`InfoNES_DebugPrint` empty, `InfoNES_ReleaseRom` empty, `InfoNES_Menu` returns 0, `InfoNES_ReadRom` returns -1.
  - `nes_start(hdr, sec, chr, piece)`, in this order (the emulator's memory must exist before the reset): `InfoNES_SetRegion(0); InfoNES_Init();` (four of the `nes_alloc` calls happen here; the fifth, the sound's 40-byte buffer, in `InfoNES_Reset` through `InfoNES_pAPUInit`: `InfoNES_Reset` is called once a session); `memcpy(&NesHeader, hdr, 16); nes_map(sec, NesHeader.byRomSize, piece);` (below); copy the 8,192 graphics bytes to `chr`, a byte at a time through `sec[]` (they start 16 bytes into a file sector and end 16 bytes into the last): `for (unsigned i = 0, o = 16 + NesHeader.byRomSize * 16384u; i < 8192; i++, o++) chr[i] = *(const BYTE *)(sec[o >> 9] + (o & 511));` and `VROM = chr`; `ROM = NULL` (nothing may read through it: a missed read site then faults on the host); `InfoNES_MemorySet(SRAM, 0, SRAM_SIZE); if (InfoNES_Reset() < 0) return 1; FrameSkip = 1; return 0;` (`FrameSkip` after the reset: `InfoNES_Reset` zeroes it, `InfoNES.cpp:660`). (`InfoNES_SetRegion` is in `InfoNES.cpp`; it compares `InfoNES_RomCrc`, Step 5's stub, value 0.)
  - `nes_main()`: `InfoNES_Cycle();` (it returns when `InfoNES_PadState` gave `PAD_SYS_QUIT`). `InfoNES_Main`, `InfoNES_Menu` and `InfoNES_Fin` are never called.

- [ ] **Step 7: `CMakeLists.txt`.** Add `nes_video.c`, `nes/infones/InfoNES.cpp`, `nes/infones/K6502.cpp`, `nes/infones/InfoNES_pAPU.cpp`, `nes/nes_mapper0.cpp`, `nes/nes_port.cpp` to `target_sources`; `nes`, `nes/infones`, `nes/shim` to the include directories; `set(CMAKE_CXX_STANDARD 17)` **above** `add_executable(a8_pico_cart)` (it only initialises targets made after it); `NDEBUG` and upstream's four `-Wno-*` options on those five files only (`set_source_files_properties`). Give `atari_cart.c` temporary empty definitions of `nes_alloc`, `nes_line`, `nes_sound`, `nes_frame` and one call the compiler cannot fold away: `static volatile uint8_t nes_link; if (nes_link) { nes_start(cart_ram, (const uintptr_t *)(void *)cart_ram, cart_ram, cart_ram); nes_main(); }` (Task 1 only, removed in Task 4). A call behind `if (0)` is dropped, and `--gc-sections` then discards the whole core without reporting its missing symbols.

- [ ] **Step 8: Build and read the map.** `BUILD_DIR=~/nes-build ./build.sh`. Expected: links with no warning from our files; the map shows `InfoNES_Cycle`, `InfoNES_DrawLine` and `K6502_Step` in `.text` (flash, `0x10......`) and none of them in `.data`. Record in `docs/TEST-LOG.md` under a new heading "NES, v0.0.1": text size before/after, `.data` + `.bss` growth, `__HeapLimit`, bytes free below `__StackLimit` (0x20040000). **Stop and report to the user if `0x20040000 - __HeapLimit` is under 4,096 bytes.** Separately run `tests/stack_room.sh build/a8_pico_cart.elf` (core 0's stack is in the scratch banks, not there): PASS.

- [ ] **Step 9: The existing tests still pass and the timed code is the cart's:** `tests/run_tests.sh`; the identity check (Global Constraints). Expected: as the baseline; every function `same`.

- [ ] **Step 10: Commit** (`nes: the InfoNES core, mapper 0 only, linked from flash`).

---

### Task 2: `nes_video.c`, the conversion code, host-tested

**Files:**
- Create: `tests/test_nes.c`
- Modify: `FW/nes_video.c`, `FW/nes_video.h`, `tests/run_tests.sh`

**Interfaces:**
- Produces (all in `nes_video.h`):

```c
#define NES_DATA_AT     (4 * VID_WIN_SIZE + VID_RING * sizeof(vid_field_t) + 2 * VID_BLOCK)   // in cart_ram: after the windows, ring and player image (44,352)
#define NES_FILE_MAX    40976                    // 16 + 32,768 PRG + 8,192 CHR: 81 file sectors
#define NES_SECTORS     81
#define NES_X0          8                        // the first NES column shown (240 of 256)
#define NES_Y0          5                        // the first NES line used (5-234: 230 lines)
extern const uint8_t nes_grey[64];               // NES colour -> luminance 0-15
int  nes_row(int y);                             // NES line -> screen row 0-191, or -1 (not shown); a group of six lines' fifth and sixth share a row (Task 7a)
void nes_mix(uint16_t keep[256], const uint16_t px[256]);   // Task 7a: keep[i] = (a + b + 1) >> 1 of the two luminances, bit 15 cleared
int  nes_blend(int y, const uint16_t **px, uint16_t keep[256]);   // Task 7a: nes_line's step: line y's row or -1 (a shared row's first line kept in keep; its second mixed in, *px = keep)
void nes_pack(const uint16_t px[256], uint8_t a[40], uint8_t b[40]);   // field A: GTIA 9 nibbles; field B: GTIA 10 codes
void nes_pads(const uint8_t in[6], uint8_t pad[2]);
int  nes_quit_key(const uint8_t in[6]);          // ESC down
int  nes_pause_key(const uint8_t in[6]);         // P down
uint8_t nes_level(int raw);                      // nes_sound's value -> 0-60
const char *nes_check(const uint8_t hdr[16], unsigned len);   // the file's first 16 bytes and its size: NULL ok, else the menu's message (<= 31 characters)
typedef struct { uint32_t n, sum; uint16_t min, max; uint16_t hist[33]; } nes_time_t;   // hist[k]: frames of k to k+1 ms, [32] the rest
void nes_time_add(nes_time_t *t, uint32_t us);
int  nes_time_text(const nes_time_t *t, uint32_t fields, uint32_t underruns, char *buf, int n);
```

- `in[6]` is what the 6502 writes to `$D5F8-$D5FD`, raw: `[0]` PORTA, `[1]` TRIG0, `[2]` TRIG1, `[3]` CONSOL, `[4]` SKSTAT, `[5]` KBCODE.

- [ ] **Step 1: Write the failing tests in `tests/test_nes.c`** (plain C, `failures`/`cases` counters and a final line like the other tests'):

```c
// nes_row (Task 7a, the user 2026-12-21: the sixth line blended, not dropped): lines 5-234 in groups of six,
// g = (y - 5) / 6, k = (y - 5) % 6, row g * 5 + (k < 5 ? k : 4): 192 rows, never down, the 38 with r % 5 == 4 and
// r < 190 two lines (nes_blend mixes them with nes_mix); lines 0-4 and 235-239 -1
CHECK(nes_row(4) == -1 && nes_row(5) == 0 && nes_row(9) == 4 && nes_row(10) == 4 && nes_row(11) == 5);
CHECK(nes_row(233) == 190 && nes_row(234) == 191 && nes_row(235) == -1);

// nes_pack, flat: every pixel luminance L -> A all (L << 4 | L); B all (c << 4 | c), c = (L + 1) >> 1 capped at 7
for (int L = 0; L < 16; L++) { fill(px, L); nes_pack(px, a, b); int c = (L + 1) >> 1; if (c > 7) c = 7;
    for (int i = 0; i < 40; i++) CHECK(a[i] == (L << 4 | L) && b[i] == (c << 4 | c)); }
// bit 15 (the backdrop mark) is ignored
fill(px, 0x8000 | 9); nes_pack(px, a, b); CHECK(a[0] == 0x99);
// geometry: A pixel i is the mean of px[8+3i .. 8+3i+2]; B pixel i of px[8+3i+1 .. 8+3i+4] weighted 1,2,2,1 (half a colour clock right)
fill(px, 0); px[8] = px[9] = px[10] = 15; nes_pack(px, a, b); CHECK(a[0] == 0xF0); CHECK((b[0] >> 4) == 3);   // (15*1 + 15*2) / 6 = 7.5 -> lum 8 -> code 4? see below
fill(px, 0); px[7] = 15; nes_pack(px, a, b); CHECK(a[0] == 0 && b[0] == 0);                 // column 7 is not shown
fill(px, 0); px[248] = 15; nes_pack(px, a, b); CHECK(a[39] == 0);                           // A stops at column 247
```

  Fix the one doubtful expectation before writing code, by the rule: A = `(p0 + p1 + p2 + 1) / 3` rounded to nearest; B luminance = `(q0 + 2*q1 + 2*q2 + q3 + 3) / 6`, code = `(lum + 1) >> 1`, capped at 7. For `px[8..10] = 15`: B pixel 0 reads px[9], px[10], px[11], px[12] = 15, 15, 0, 0: (15 + 30 + 3) / 6 = 8, code 4. So `CHECK((b[0] >> 4) == 4)`.

```c
// nes_pads: bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right; all Atari inputs are 0 = down.
// The buttons (the user, 2026-12-20): A = the trigger; B = SHIFT for player 1, the START console key for player 2;
// NES Select = SELECT and NES Start = OPTION, both players'; P pauses, ESC ends the session. No pad button is an
// ordinary key, so every button can be held with every other.
uint8_t idle[6] = {0xFF, 1, 1, 7, 0xFF, 0xFF};
nes_pads(idle, pad); CHECK(pad[0] == 0 && pad[1] == 0);
in = idle; in[0] = 0xFE; -> pad[0] == 0x10;  in[0] = 0xFD -> 0x20;  0xFB -> 0x40;  0xF7 -> 0x80;      // stick 1: PORTA bits 0-3 up, down, left, right
in[0] = 0xEF -> pad[1] == 0x10 (and pad[0] == 0);  0x7F -> pad[1] == 0x80;                            // stick 2: bits 4-7
in[1] = 0 -> pad[0] == 0x01;  in[2] = 0 -> pad[1] == 0x01;                                            // triggers: A
in[4] = 0xF7 -> pad[0] == 0x02 && pad[1] == 0;                                                        // SHIFT (SKSTAT bit 3 low): player 1's B
in[3] = 6 -> pad[1] == 0x02 && pad[0] == 0;                                                           // START (CONSOL bit 0 low): player 2's B
in[3] = 5 -> pad[0] == 0x04 && pad[1] == 0x04;                                                        // SELECT (bit 1): NES Select, both
in[3] = 3 -> pad[0] == 0x08 && pad[1] == 0x08;                                                        // OPTION (bit 2): NES Start, both
in[3] = 0, in[4] = 0xF7, in[1] = in[2] = 0 -> pad[0] == 0x0F && pad[1] == 0x0F;                       // everything held at once reads
// P ($0A) and ESC ($1C): SKSTAT bit 2 low and the code, bits 6-7 (SHIFT, CONTROL) ignored; never a pad bit
in[4] = 0xFB, in[5] = 0x0A -> nes_pause_key(in) == 1, pads 0;  in[5] = 0x4A (with SHIFT) -> 1;  in[5] = 0x1C -> nes_quit_key(in) == 1, nes_pause_key 0
in[4] = 0xFF, in[5] = 0x0A -> nes_pause_key 0 (the code of a key let go);  in[5] = 0x17 with bit 2 low -> neither, pads 0
// the upper bits of TRIG and CONSOL are not looked at
in[1] = 0xFE -> pad[0] == 0x01;  in[3] = 0xFE -> pad[1] == 0x02

// nes_level: 0 -> 0, monotonic, never over 60
CHECK(nes_level(0) == 0); for (int r = 0, p = 0; r < 40000; r += 7) { int v = nes_level(r); CHECK(v >= p && v <= 60); p = v; }

// nes_check
CHECK(nes_check(hdr1, 24592) == NULL && nes_check(hdr2, 40976) == NULL);       // "NES\x1A", PRG 1 or 2, CHR 1, mapper 0
// each refused with its own message: len < 16; bad magic; mapper != 0 (flags 6 high nibble or flags 7 high nibble); trainer (flags 6 bit 2);
// CHR 0; PRG 0 or > 2; len != 16 + PRG * 16384 + CHR * 8192 (a padded or cut file)
// every message strlen <= 31

// nes_map (nes_video.c, written in Task 1: these cases pass at once and pin it):
// a 40,976-byte image of bytes f(i), its 81 sectors at shuffled places: for every a in $8000-$FFFF the table read gives image[16 + a - 0x8000];
// a 24,592-byte image: for every a in $8000-$BFFF and $C000-$FFFF the read gives image[16 + ((a - 0x8000) & 0x3FFF)], $BFF0-$C1EF from `piece`

// nes_time: add 100 x 12,000 us and one 40,000 -> n 101, min 12000, max 40000 (capped 65535), hist[12] == 100, hist[32] == 1;
// nes_time_text fits 512 bytes and holds "mean", "min", "max", "underruns"
```

- [ ] **Step 2: Add the test to `tests/run_tests.sh`** (`gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$FW" "$HERE/test_nes.c" "$FW/nes_video.c" -o "$OUT/test_nes"` and run it) and run it. Expected: FAIL to link (`nes_row` undefined).

- [ ] **Step 3: Implement `nes_video.c`.**
  - `nes_grey[64]`: each NES colour's luma, 0-15, from the standard NES palette's RGB (0.299 R + 0.587 G + 0.114 B, scaled so white `$30` is 15 and black `$0F`/`$1D` is 0). Write the 64 values out as a literal table with the RGB source named in the comment.
  - `nes_pack`: the two formulas above, one pass over the 80 pixels, no division in the loop (multiply by a reciprocal or use small tables).
  - `nes_level(raw)`: `raw * 60 / NES_RAW_FULL`, capped at 60, with `NES_RAW_FULL` a named constant; its first value 16384, set from the measured peak in Task 3.
  - The rest as the tests pin them.

- [ ] **Step 4: Run the tests.** Expected: PASS, the new test prints its case count.

- [ ] **Step 5: Point `nes_port.cpp`'s `NesPalette` at `nes_grey`,** rebuild the firmware. Expected: links.

- [ ] **Step 6: Commit** (`nes: the grey table, HIP packer, pads, level, iNES check and timing stats, host-tested`).

---

### Task 3: The emulator on the host: pictures to look at, the sound's scale

**Files:**
- Create: `tests/nes/nes_host.cpp`, `tests/nes/run_nes_host.sh`, `tests/nes/shim/pico.h` (host only: `#pragma once`, `#include <stdint.h>`; three imported files include the SDK's `<pico.h>`)
- Modify: `tests/run_tests.sh`, `FW/nes_video.c` (`NES_RAW_FULL`)

**Interfaces:**
- Consumes: `nes_start`, `nes_main`, and it defines `nes_alloc`, `nes_line`, `nes_sound`, `nes_frame`.

- [ ] **Step 1: Write `run_nes_host.sh`**: `[ -f "$NES_ROM" ] || { echo "SKIP nes_host: set NES_ROM"; exit 0; }`, then `g++ -std=gnu++17 -O2 -DNDEBUG -I tests/nes/shim -I"$FW/nes" -I"$FW/nes/infones" -I"$FW/nes/shim" -I"$FW"` over the five emulator units and `nes_host.cpp`, `gcc -std=c11 -c` for `nes_video.c`, linked with g++; `PICO_RP2350` is not defined; run `nes_host "$NES_ROM" 600 OUTDIR`.

- [ ] **Step 2: Write `nes_host.cpp`.** `nes_alloc` is `calloc`; the file is read into a buffer and `sec[k] = buf + 512 * k` **shuffled**: the host copies the file's `(len + 511) / 512` sectors (49 or 81; the last holds 16 bytes, the buffers are calloc'd whole) to scattered places (reverse order, a gap between each), passes the first 16 bytes as `hdr` and a calloc'd `chr` (8,192) and `piece` (512) to `nes_start`, so a read that assumes the file is contiguous shows as a wrong picture or a fault. `nes_line` packs with `nes_row`/`nes_pack` into two 192 x 40 buffers. `nes_frame` counts frames, returns idle pads, and at frames 120, 300 and 599 writes three PGM files each: `fNNN-a.pgm` (80 x 192, luminance x 17), `fNNN-b.pgm` (80 x 192, code x 34) and `fNNN-hip.pgm` (160 x 192: column x = `(A[x >> 1] + (x ? 2 * B[(x - 1) >> 1] : 0)) * 17 / 2`: a code shows as luminance 2 x code, and the mode 10 field's first colour clock is border); returns 1 after the last frame. `nes_sound` keeps the peak raw value. At the end it prints and checks:
  - `nes_frame` was called 600 times, `drawn` was 1 on exactly 300 of them;
  - every drawn frame delivered lines 4-235 once each, in order;
  - 262 `nes_sound` calls between consecutive `nes_frame` calls (a tolerance of one);
  - the peak raw sound value.
  Expected failure before the code exists: does not compile.

- [ ] **Step 3: Run it with a ROM** (`NES_ROM=/path/to/game.nes tests/nes/run_nes_host.sh`). Expected: the checks pass. Open the three `-hip.pgm` files: the title screen is recognisable, text is readable. If a check on line order or sound count fails, the port is wrong, not the check: fix `nes_port.cpp`.

- [ ] **Step 4: Set `NES_RAW_FULL`** in `nes_video.c` to the printed peak rounded up to the next multiple of 256 (comment: which game, how many frames). Re-run `tests/run_tests.sh`.

- [ ] **Step 5: Show the user the three HIP pictures** (copy them to the scratch folder as PNG) before any hardware work. This is the first look at the picture; nothing is flashed yet.

- [ ] **Step 6: Commit** (`nes: the core on the host, HIP pictures, the sound's full scale`).

---

### Task 4: A NES session on the cart with the unchanged video player: the measurement

The repo is still the whole cart at this point (the strip is Task 4S, after the gate): this build answers go or no-go at the least cost. Core 1 and `vplayer` are untouched in this task. The picture is field A (GTIA 9, 80 columns) on every field; any key stops the session, as a video. This build exists to produce `/NESTIME.TXT` on the real 800.

**Files:**
- Create: `FW/nes_session.h`
- Modify: `FW/atari_cart.c`, `tests/video/vsim.c`, `tests/video/run_vsim.sh`, `tests/run_tests.sh`

**Interfaces:**
- Consumes: Task 1's and Task 2's interfaces; `video_core1`, `vid_win`, `vid_ring`, `vid_img`, `vid_seq`, `vid_ready`, `vid_pic_seq`, `vid_cur`, `vid_stop_req`, `vid_quit_req`, `vid_mstd`, `vid_underruns`, `vid_build_field`, `vid_fade_audio`, `vid_fade_in`, `bc_env_init`, `bc_ssi`, `bc_leave` (`bigcart.h:538-548`), `bigcart_forget`.
- Produces: `static int nes_open(const char *path, char *msg)`, `static void nes_run(void)`, `int is_nes_file(char *filename)`; the firmware's `nes_alloc`, `nes_line`, `nes_sound`, `nes_frame`; `volatile uint8_t vid_in[6]` (written by nobody yet: initialised to idle `{0xFF, 1, 1, 7, 0xFF, 0xFF}` by `nes_open`).

- [ ] **Step 1: The failing simulation.** Extend `tests/video/vsim.c` with a `source=nes` option: instead of a `.A8V` it links the five emulator units, `nes_video.c` and a copy of the session logic's field loop, runs `NES_ROM` for N fields on the simulated Atari and checks: a field is published for every NES frame; windows hold what `nes_pack` gives for the lines delivered; every record's PRIOR is `VID_PRIOR_LUM`, COLBK 0; the sound levels of field n are frame n's 262 samples through `nes_level`; `key=` stops it through the fade and QUIT. Add a `slow=US` option that delays the producer by that much per frame: the run must end with underruns counted and no other failure. Without `NES_ROM`: `SKIP`. Run it. Expected: FAIL (no source).

  To keep one copy of the logic, write the field loop once in `FW/nes_session.h` as `static inline` functions over the `vid_*` state (included by `atari_cart.c` and by `vsim.c`), not twice. How vsim takes it (vsim is one single-threaded C file whose core 0 is a hand copy of `video_run` that returns where the real loop waits; the implementer confirms the details against its main loop):
  - the emulator drives: before including `nes_session.h` vsim defines `__wfe()` as a call that runs the simulated Atari for one scan line (the main loop's body becomes that function), `__dmb()` as nothing, and `timer_hw->timerawl` as its clock; its own `pic_seq`/`pair0` take the firmware's names `vid_pic_seq`/`vid_cur`;
  - the build, in `run_vsim.sh` and `run_tests.sh`: `g++ -std=gnu++17 -O2 -DNDEBUG -c` the five emulator units (Task 3's include paths), `gcc -std=c11 -c` `vsim.c`, `nes_video.c`, `video.c`, `inflate.c`, link with g++;
  - the invocation keeps vsim's order, file, frames, then options: `run_vsim.sh "$NES_ROM" 600 source=nes [slow=20000] [key=...]`;
  - with `slow=`, `underruns > 0` is wanted; field 0's levels are checked through `vid_fade_in`'s formula (`level * k / (lines - 1)`);
  - a producer faster than the Atari must report its own busy time in `nes_time_t`, not 16,683 us (the timing fix in Step 3).

- [ ] **Step 2: `nes_open(path, msg)`.** Mount as `video_open` does; `f_open`; refuse a size over `NES_FILE_MAX` ("NES: file too big for the cart"); `f_read` the 16-byte header; `nes_check(hdr, f_size)` (its message into `msg`). Then the file's sectors, the way `bigcart.c:181-201` collects a cartridge's (FatFs is `FF_FS_TINY`: the one-byte read at a sector's start leaves `fil->sect` on that sector): for each of the file's sectors `f_lseek(fil, s * 512)`, `f_read` one byte, `sec[s] = XIP_BASE + flash_fs_sector_offset(fil->sect)` (0 from `flash_fs_sector_offset`: "Can't read flash memory"); `f_close`. Set up windows, ring, counters and the trace exactly as `video_open` does (same lines, `vplayer_bin`/`vplayer_img` for now). `cart_ram` from `NES_DATA_AT` (44,352): the 512-byte `piece`, the 8,192-byte `chr`, `sec[NES_SECTORS]` (324 bytes, used only inside `nes_start`), then the bump pointer for `nes_alloc` (26,920 bytes: RAM 2,048, SRAM 8,192, PPURAM 16,384, SPRRAM 256, the sound's 5 x 8; set before `nes_start`), then the flash clock's `bc_env_t` (348 bytes, must be in RAM); a `_Static_assert` proves the sum and `sizeof(vtrace_t)` fit `cart_ram` (44,352 + 512 + 8,192 + 324 + 26,920 + 348 + 16,424 = 97,072 of 131,072). `nes_start(hdr, sec, chr, piece)`, non-zero gives "NES: mapper not supported". Unlike `bigcart_load` no preflight read check is made (`bigcart.c:212-214`): the emulator's own code runs from the same flash at the same 125 MHz setup, so a board that misreads there fails in the code first; `bc_ssi`'s rule "nothing may read flash but RAM code" (`bigcart.h:547`) is the cartridge engine's, whose core 1 has a bus cycle to meet. The real 800 decides. The file is not written while a session runs (no flash write is made until core 1 is stopped), so the sector addresses hold.

- [ ] **Step 3: The hooks.**
  - `nes_line(y, px)`: `r = nes_row(y)`; if shown, `nes_pack` into the filling window pair's row `r` (lines 0-101 at offset `r * 40`, 102-191 at `0x1000 + (r - 102) * 40`): A into window `fill * 2`, B into `fill * 2 + 1`. At the first shown line of a drawn frame, first wait `while (vid_seq < vid_pic_seq && !vid_quit_req) __wfe();` and flip `fill` (the pair core 1 is not showing). **That wait is not the emulator's time:** `w = timer_hw->timerawl` before it and `t0 += timer_hw->timerawl - w` after (with a picture every second field this wait, not the ring-full one, is where core 0 idles; unmeasured it would make every mean 16,683 us).
  - `nes_sound(raw)`: `if (k < VID_LINES) audio[k++] = nes_level(raw);` (`lines` is not known before the first `nes_frame`).
  - `nes_frame(pad, drawn)`: stamp `t1 = timer_hw->timerawl`, `nes_time_add(&nt, t1 - t0)` (not for the first frame); then the field loop of `video_run` with the emulator as the source: wait for `vid_mstd`; `lines` from it; wait while `vid_ready >= vid_seq + VID_RING`; if `drawn`, `vid_cur = fill`, `vid_pic_seq = vid_ready`; pad the sound to `lines` with the last level (a PAL ANTIC has 312): `for (uint8_t v = k ? audio[k - 1] : 0; k < lines; k++) audio[k] = v;` `vid_fade_in` on field 0; `vid_build_field(f, lines, zero_colbk, audio, false, false, false)`; `f->win = vid_win[vid_cur * 2]` (field A only in this task); `__dmb(); vid_ready++`; on `vid_stop_req` publish the fade field (`vid_fade_audio` + `end = true`) and from then on wait for `vid_quit_req` and return 1. `nes_pads(vid_in, pad)`. Last, `k = 0`, `t0 = timer_hw->timerawl`.

- [ ] **Step 4: `nes_run()`.** In this order (nothing may read flash while the SSI is changed, and core 1 enters its RAM loop through the SDK's flash trampoline, so the clock changes while core 1 is still in reset and with interrupts off, as `bigcart.c:130-137` does):
  1. `bc_env_init(env)` at the normal clock; `irq = save_and_disable_interrupts(); bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY); restore_interrupts(irq);` (flash 125 MHz).
  2. `bus_ctrl_hw->priority`, `vid_active`, `multicore_launch_core1(video_core1)`, the trace's IRQ if `A8_LOG`: as `video_run`.
  3. `nes_main()`.
  4. The trace off, `vid_active = false`, `multicore_reset_core1()`; then `irq = save_and_disable_interrupts(); bc_leave(env); restore_interrupts(irq);` (the menu's 62.5 MHz and its read check); priority 0; `scan_keep = true`.
  5. Core 1 stopped and the flash clock normal: if `A8_LOG`, write `/NESTIME.TXT` with `nes_time_text` on the volume `nes_open` mounted (the global `FatFs`, `doneFatFsInit` 1): `FIL f; f_open(&f, "/NESTIME.TXT", FA_WRITE | FA_CREATE_ALWAYS); f_write; f_close;` and no `f_mount`. (The 6502 waits in RAM, polling once a field, until the menu answers.)

- [ ] **Step 5: The menu** (the 6502 knows no file types: it acts on OPEN_ITEM's answer in `$D501`; answer 6 is the video's launch, which is the NES launch as it stands). `is_nes_file` (the extension `.NES`, nothing else: not `.ROM`, `.BIN`, `.FDS` or `.NSF`) beside `is_video_file`; into `is_valid_file`; an `OPEN_ITEM` branch before the final `else`, as the video's: `bigcart_forget()`, `nes_open`, answer 6 and `cartType = CART_TYPE_NES` (`#define CART_TYPE_NES 251` in `atari_cart.c` beside `CART_TYPE_VIDEO`; 251 is unused), or 4 with the message; an `ACTIVATE` branch as `CART_TYPE_VIDEO`'s calling `nes_run()`. Remove Task 1's `nes_link` scaffolding. The `.NES` branch sits before the final `else` (the Atari cartridge loader, `load_file`), so a `.NES` file never reaches the Atari type guess or its pick list (answer 9), and nothing in `load_file` changes. Check by test (`tests/test_nes.c` or the menu's existing name tests): `is_nes_file` is true for `GAME.NES`/`game.nes` only; `is_valid_file` lists it; `GAME.ROM`, `GAME.BIN`, `GAME.FDS`, `GAME.NSF` are not NES files; a `.NES` file without the `NES\x1A` magic (an Atari image renamed) gets `nes_check`'s message "Not a NES cartridge file" and is not started.

- [ ] **Step 6: Run the tests.** `tests/run_tests.sh`, `tests/video/run_vsim.sh "$NES_ROM" 600 source=nes`, then with `key=` and with `slow=20000`, and `tests/stack_room.sh build/a8_pico_cart.elf` after the build (record the depth of `nes_run`'s path; the emulator's calls through function pointers are added by hand). Expected: PASS on all; the slow run reports underruns.

- [ ] **Step 7: Bus simulation** for the changed `atari_cart.c`: `python tests/bench.py sim --uf2 build/a8_pico_cart-v0.0.1.uf2 --map build/a8_pico_cart.elf.map --hosts ../A8PicoCart/A8PicoCart-release/.superpowers/bench-hosts.json` (the hosts file is git-ignored and lives only there; read only), after checking `~/.atari-bench/runs.log` has no open START of another session. Expected: 0 failures, and the identity check `same` for every function. If one differs, stop: GCC moved timed code, report it.

- [ ] **Step 8: Commit** (`nes: a .NES session with the video player's transport; /NESTIME.TXT`), then **hand the UF2 to the user for the 800**: flash by the cart's rule (the user's flash workflow), copy a mapper-0 `.NES` to the cart's drive (Pac-Man for a 16K program, Galaga for 32K), first check the menu, a folder and a search (the base's menu list code of v0.3.9-v0.3.11 has not run on hardware yet), start it, let the attract demo run two minutes, press a key, read `/NESTIME.TXT` off the drive.

- [ ] **Step 9: GATE, the user's number.** Pass: mean at or under 14,000 us with sound on and every second frame drawn. **If it fails, stop and report the histogram; do not start Task 5.** The design's next move then is the 6502 `step` function into RAM, and that is the user's decision.

---

### Task 4S: Strip it to the bare NES cartridge

Only after Task 4's gate passed. Every item is its own commit with its check; the identity check (Global Constraints) and `python tools/mkrom.py --check` run after each. A trial of this strip was built on 2026-12-20 and every timed function came out `same`: its diff is `docs/superpowers/plans/2026-12-19-attachments/trial-strip.diff` (a guide, made before the NES code existed; line numbers are the cart's at 70c7f57, `AC` = `FW/atari_cart.c`).

**Files:**
- Create: `FW/flash_clock.c` (`bc_env_init`, `bc_ssi`, `bc_leave` and what they need: `BC_RAM`, `BC_SYNC_AT`, `BIGCART_FLASH_DIV`, `BIGCART_RX_DELAY`, `BC_SYNC_WORDS`, `bc_env_t`), `FW/flash_clock.h`
- Modify: `FW/atari_cart.c`, `FW/cart_engines.h`, `FW/main.c`, `FW/flash_fs.c`, `FW/menu_names.c`, `FW/memmap_custom.ld`, `FW/CMakeLists.txt`, `FW/video.c`, `FW/video.h`, `tests/run_tests.sh`, `tests/ram_only.sh`, `tests/stack_room.sh`, `tests/xl_identity.sh`, `tests/sim/run_all.sh`
- Delete: the files named in the steps

- [ ] **Step 1: The command loop serves a NES cartridge only** (`atari_cart_main`, one commit, no file deleted yet). Kept as they are: the handshake, the diag answer, `cmd_watch`, the call `CALL_ENGINE(emulate_boot_rom, boot_rom_atr_mode)` with its variable argument; `READ_CUR_DIR`, `GET_DIR_ENTRY`, `GET_LONG_NAME`, `UP_DIR`, `ROOT_DIR`, `SEARCH`, `BUS_SCAN`, `BANNER` (served for real: the ROM jumps into the banner's code in Atari RAM); `OPEN_ITEM`'s folder branch. Changed:
  - `OPEN_ITEM`'s file branch is the `.NES` open alone: answer 6, or 4 with the message at `$D502`; `$D501` is set on every path. Never answer 1, 2, 3, 7, 8 or 9.
  - `is_valid_file` lists `.NES` alone.
  - `RAM_PROBE`: `$D501 = 0`, the fixed line `RAM: not probed` at `$D502`, and the `timing_log` call (as the XL/XE path makes it), so `/TIMING.TXT` keeps its shape.
  - `REMEMBER`: `$D501 = 0` (no auto-start). `RESET_FLASH`: `create_fatfs_disk()` alone. `NO_CART` answers 0; `ACTIVATE` keeps the misread guard and the session's arm, otherwise RD4/RD5 low (the cart off the bus, as X does today).
  - Every other command code (the menu's R, P, OPTION, K, `<` `>` keys and the rest): one `else` setting `$D501 = $D502 = 0`.
  Check: `arm-none-eabi-nm` shows no `atr400_run`, `load_file`, `reader_run`, `ram_probe_loop`, `video_run`; the simulation's menu runs (`tests/sim/run_all.sh` lines 25-61, 79-89) pass.
- [ ] **Step 2: The engines that served Atari things:** from `cart_engines.h` `feed_XEX_loader`, `emulate_atr400`, `emulate_reader`; `bank3_engines.h` and its include. Check: `nm` shows only `emulate_boot_rom(_ras)`, `emulate_video(_ras)`, `emulate_reset_sled_ras`; `tests/xl_identity.sh` with `KEEP="emulate_boot_rom"`: 1 identical, 0 differences.
- [ ] **Step 3: Cartridges:** `bigcart.c`, `bc800.S`, `bigcart.h` go once the three flash-clock functions are in `flash_clock.c` (instructions unchanged: the identity check names `bc_ssi` and `bc_leave`); `emulate_cartridge`, `load_file`, `cart_pick`, every `CART_TYPE_*` but `NONE` and `NES`. `bc_env_t`'s place is the NES session's (`cart_ram`, Task 4 Step 2). Check: `tests/ram_only.sh` re-pointed (`NEED="bc_ssi bc_leave"`, a flash-code control such as `bc_env_init`, the `bc800.S` rules gone) passes and its control fails.
- [ ] **Step 4: Bank 3:** `bank3.h` and its code in `AC`; the scan's `SCAN_LATEST_CLEAN` keeps its number (57 as a local constant in place of `BANK3_DELAY_MAX`). Check: no `bank3_` left; `bus_scan` and the scan loops `same`.
- [ ] **Step 5: Disks, tapes, printer, BASIC, the text reader, Remember, the USB flash tests:** `atr_sio.c`, `atr_dev.c`, `atr_tpl.c`, `atx.c`, `cas.c`, `basic_rom.c`, `prn_files.c`, `reader.c`, `remember.c`, `flash_test.c`, `flash_verdict.h` and their headers and code in `AC`, `main.c` (`cart_files_init` calls, the serial `F`/`T` tests; `?` and `B` stay), `flash_fs.c` (Remember's sectors), the linker script's assert text (keep a limit at the file system's start, 1 MB), `menu_names.c`'s drive list (keep `menu_margin`'s DIR tag). Check: the build links; `nm` shows no `rd_*`, `reader_*`, `remember_*`, `atr_*`; `test_flash_fs` and the trimmed `test_menu_names` pass.
- [ ] **Step 6: Videos:** `video.c`'s file half (`vid_parse_header`, `vid_fill_*`, `vid_map_colbk`, `vid_stream_*`), `inflate.c/.h`, `colortab.h` (65,792 bytes of flash), `vid_read`/`vid_seek`, `video_open`, `video_run`, `is_video_file`, `tools/a8video`, `video/`, `tests/video/mkclip.py` and the clip tests, `test_video`'s stream cases, `test_inflate`, `tests/ghdl`. Kept: `vid_build_field`, the fades, `vid_field_t` and `VID_*`, `video_core1`, `vt_irq` and the trace, `video_fault_paint`, and `vsim` with its `source=nes` mode only. Check: `emulate_video` still linked and `same` (the NES session references it).
- [ ] **Step 7: Tests, tools and the tree.** Remove the tests of removed code (`test_atr_*`, `test_atx`, `atx_replay`, `test_cas`, `test_basic_rom`, `test_prn_files`, `test_reader`, `test_remember`, `test_bigcart`, `test_bank3`, `test_flash_verdict`, `tests/bigtest`, `mkatx.py`, `mkcas.py`, `mkbigtest.py`, `mkdisktest.py`, `disktest.asm`, `tests/altirra`, the cartridge and disk runs of `tests/sim/run_all.sh` and its image list), and from the tree `pcbs/`, `images/`, the 3D print files, `firmware/`, the manual PDF and the cart's `docs/` (history and the tag keep all of it). Kept: `test_bus_timing`, `test_flash_fs`, `mkflashfs`, `test_reset_sled`, `test_menu_names`, `test_banner`, `test_nes`, `check_private.py`, `engine_identity.py`, `critical_path.py` (fed `objdump -d --no-show-raw-insn`: with raw bytes shown it reads every function as 0 cycles and passes), `xl_identity.sh`, `ram_only.sh`, `stack_room.sh` (core 1's entry is `video_core1`), `bench.py`, and the simulation's power-on, sled, badcmd, watchdog, scan, right-slot, directory, banner and search runs with a flash image holding `.NES`-named files made by `mkflashfs`. A short `README.md`: what this is, the Credits carried over whole, a pointer to the A8PicoCart project for the hardware and its history. Check: `tests/run_tests.sh`, `tests/sim/run_all.sh` (through the bench queue) and `tests/check_private.py` run clean; `tests/stack_room.sh` passes (the trial strip left core 0 only 336 bytes spare through the drive format's path: record the NES session's depth beside it and stop if any path has under 256 bytes spare).
- [ ] **Step 8: Names.** The firmware is **A8PicoNES** (the user, 2026-12-20): the drive label `A8-PICONES` (11 characters at most), `WELCOME.TXT` (says to copy `.NES` files), the USB product string and the serial `?` line take that name; the manufacturer string and the `(c)2023 Electrotrains` line stay as credit.
- [ ] **Step 9: Set `version.inc` to `v0.0.2`, build, run everything, commit, and hand the UF2 to the user.** On the 800 and 800XL: power-on, the menu, a folder, a search, a `.NES` start and its key-stop back to the menu, the cart's button, RESET, X (the cart off the bus), the USB drive on the PC, `/TIMING.TXT`, `/NESTIME.TXT` (as Task 4's or better: nothing in the strip should slow it). **GATE: the user's result.** This flash tests the strip alone.

---

### Task 5: `nplayer`, the NES player image (it replaces `vplayer` in Task 7)

**Files:**
- Create: `source/Atari Boot ROM/nplayer.asm`, `FW/nplayer.h` (generated)
- Modify: `tools/mkrom.py`, `tests/video/vsim.c`, `tests/test_nes.c`, `FW/video.h`

**Interfaces:**
- Produces: `nplayer.h` with `NP_BASE`, `NP_LEN`, `NP_MARK`, `NP_RAM_END`, `nplayer_bin[NP_LEN]`, `nplayer_img[512]`; in `video.h`: `#define VID_REG_IN 0xF8` (six registers, `$D5F8-$D5FD`) and `#define VID_PRIOR_HIP10 0x81`.

- [ ] **Step 1: Check the addresses are free in the video engine.** `grep -rn "D5F[89A-F]\|0xF[89A-F]" "source/Atari Boot ROM" FW/cart_engines.h FW/video.h FW/vplayer.h`. Expected hits, all harmless: `A8PicoCart.asm`'s `AW_DATA`/`AW_GO`/`AW_SHOW`/`AW_REWIND`/`AW_SIG` (`$D5F8-$D5FC`, the 400/800 ATR engine, never running in a NES session) and the `'A8PC'` read at `$D5FC` (a read: writes don't change what `emulate_video` serves). Stop and report only if `video.h`'s `VID_REG_*` or `emulate_video`'s own write chain has a value in `$F8-$FF`.

- [ ] **Step 2: The failing tests.**
  - `tests/test_nes.c`: `nplayer_img`'s sign-in page is `vplayer_img`'s (`+7` WAIT, `'A8PC'` at `$FC`); `NP_MARK == VID_MARK`; `NP_RAM_END <= 0x07FF`; `NP_LEN == VP_LEN`.
  - `tests/video/vsim.c`, option `player=nes`: uses `nplayer_bin`/`nplayer_img`; checks, per field: the 6502 writes PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE to `$D5F8-$D5FD` once, in blank lines, each write from RAM and followed by three bus cycles that are not the cart's; the eight registers `$D012-$D019` hold `$00,$02,...,$0E` after `rinit`; GRAFP0-3 are 0; no write to `VID_REG_STOP` whatever `key=` is held; the per-line stores still land at cycles 108, 112, 116; `float=` reaches the menu. A new vsim option `reset=FRAME` (vsim has none today): at that frame `pc = NP_START`, `S = $F0`, the in-RAM latch cleared, two `VID_START`s wanted; checked: the image loads again through `VID_REG_IMG`, `$D012-$D019` and GRAFP0-3 are written again, `vid_seq` carries on, no data error after the second start. Until Task 7 wires ESC a `player=nes` run has no stop of its own (nplayer writes no STOP, core 1 keeps no inputs yet): the harness sets `vid_stop_req = 1` at frame FRAMES in the 6502's place, and the fade, the missing marker, `gone` and `VID_QUIT` are checked as for a video; `key=` only sets the simulated inputs.
  Run both. Expected: FAIL (no `nplayer.h`).

- [ ] **Step 3: Write `nplayer.asm`** as a copy of `vplayer.asm` with exactly these changes (header comment: what differs and why):
  - `rinit`: the `pl` loop becomes `lda #0 / ldx #3 / g sta GRAFP0,x / dex / bpl g / ldx #7 / c txa / asl @ / sta COLPM0,x / dex / bpl c` (GRAFP0-3 = 0; `$00,$02,...,$0E` to `$D012-$D019`; 20 bytes for the old 24); no SIZEP/HPOSP writes. **A is `$10` on entry (the AUDC loop) and must be 0 on exit:** the `sta DMACTL` after `m1` uses it, and this loop ends with x = 0, A = 0. The four `hpos` bytes stay (the hand-back token).
  - The field's end, line LN-4: the SKSTAT/TRIG/CONSOL key test goes; in its place `lda PORTA / sta VID_IN / lda TRIG0 / sta VID_IN+1 / lda TRIG1 / sta VID_IN+2`. Line LN-3, after the marker check: the `KEYS`/`ARMED`/`VID_STOP` code goes; in its place `lda CONSOL / sta VID_IN+3 / lda SKSTAT / sta VID_IN+4 / lda KBCODE / sta VID_IN+5`. `PORTA = $D300`, `KBCODE = $D209`, `VID_IN = $D5F8`. SKCTL stays as `vplayer` sets it (debounce and scan on).
  - Nothing else: the loop, `step`, `resync`, the loader, the display list and the hand-back are byte for byte `vplayer`'s.

- [ ] **Step 4: `tools/mkrom.py`**: build `nplayer.asm` the way `vplayer.asm` is built and write `FW/nplayer.h` with the `NP_` prefix and `nplayer_bin`/`nplayer_img`. `python tools/mkrom.py` regenerates; `vplayer.h` and `rom.h` come out byte-identical (check with `git diff --stat`: only `nplayer.h` is new).

- [ ] **Step 5: Run the tests** (`tests/run_tests.sh`; `tests/video/run_vsim.sh "$NES_ROM" 600 source=nes player=nes`, and with `reset=300`, `float=`, `key=`). Expected: PASS. If a line's cycle count is over (`vsim` reports the late store), move one of the three-register groups to line LN-2; do not touch the loop.

- [ ] **Step 6: Commit** (`nes: nplayer, the grey registers and the inputs to $D5F8-$D5FD`). Nothing uses it yet: no flash.

---

### Task 6: Core 1 takes the input registers (the one timing-sensitive change)

**Files:**
- Modify: `FW/cart_engines.h` (`emulate_video`'s write chain only), `FW/atari_cart.c` (`vid_in`'s definition is already there)

**Interfaces:**
- Produces: core 1 stores the data byte of a write to `$D5F8-$D5FF` in `vid_in[addr & 7]` (`vid_in` grows to 8 bytes; `nes_pads` reads the first six).

- [ ] **Step 1: The failing test.** `tests/video/vsim.c` with `"$NES_ROM" 600 source=nes player=nes key=...`: the pad bytes the emulator gets follow the simulated sticks, triggers, console keys and Z, / one field later. Expected: FAIL (pads stay idle).

- [ ] **Step 2: The edit.** In `emulate_video`'s write chain, after the `VID_REG_QUIT` branch and before `goto trace`, one more link:

```c
				else if ((addr & 0xF8) == VID_REG_IN)	// $D5F8-$D5FF: the Atari's sticks and keys, raw (nplayer.asm; nes_pads)
					vid_in[addr & 7] = (last & DATA_GPIO_MASK) >> 13;
```

  No other line of `cart_engines.h` changes. Set `version.inc` to `v0.0.3`.

- [ ] **Step 3: Build, then compare core 1's code.** The identity check: every function `same` but `emulate_video` and `emulate_video_ras`, whose diff must be the new branch alone. `python3 tests/critical_path.py` on `objdump -d --no-show-raw-insn` of the reference and the new ELF for the five engines: the worst PHI2-to-data paths unchanged (20, 64, 22, 57, 64 cycles). Record both in `docs/TEST-LOG.md`. If a read path grew, try the link in another position of the chain once; if it still grows, stop and report.

- [ ] **Step 4: Host tests and vsim.** Expected: PASS, Step 1's included.

- [ ] **Step 5: Bus simulation through the bench** (as Task 4 Step 7, with its `--hosts`, the v0.0.3 UF2). Expected: 0 failures and the 400/800 timing maps unchanged against v0.0.1's.

- [ ] **Step 6: Commit** (`nes: core 1 keeps the Atari's inputs ($D5F8-$D5FF)`), then **the user flashes v0.0.3 on the 800 and 800XL** and checks: the menu, a folder, a `.NES` start and stop, the cart's button and `/TIMING.TXT`'s lines as on v0.0.2. This flash changes core 1 only in that one branch. **GATE: the user's result.** Worse than v0.0.2 anywhere: revert the commit and report.

---

### Task 7: HIP, the pads, pause and exit: the playable build

**Files:**
- Modify: `FW/video.c`, `FW/video.h` (`vid_build_field`), `FW/atari_cart.c` / `FW/nes_session.h`, `tests/test_video.c`, `tests/video/vsim.c`

**Interfaces:**
- Changes: `void vid_build_field(vid_field_t *f, int lines, const uint8_t colbk[VID_ROWS], const uint8_t audio[VID_LINES], uint8_t prior, bool apac, bool swap, bool end);` `prior` is the picture lines' PRIOR when `apac` is false (`VID_PRIOR_LUM` for mode 2 videos, `VID_PRIOR_LUM` / `VID_PRIOR_HIP10` alternating for NES); with `apac` true it is ignored.

- [ ] **Step 1: The failing tests.**
  - `tests/test_video.c`: the existing field cases with the new argument (`VID_PRIOR_LUM`) give byte-identical records to before; a field built with `VID_PRIOR_HIP10` has `$81` on scan lines 32-223 and `VID_PRIOR_LUM` on the blank lines.
  - `vsim`: `source=nes` now implies `player=nes`; Task 4's checks "PRIOR is `VID_PRIOR_LUM` on every record" and "any `key=` stops it", and Task 5's harness-made stop, are replaced by these: PRIOR by field parity on scan lines 32-223 and `$41` on the blank lines; only `key=esc` stops. Field n shows window `cur * 2 + (n & 1)` with PRIOR `$41` on even n and `$81` on odd n; a picture's two fields are its A and B windows; ESC held for a field ends the session through the fade and QUIT with no `VID_REG_STOP` write; SHIFT, a trigger and stick 1 reach pad 1; START and stick 2 reach pad 2; SELECT and OPTION reach both. P pauses: while paused the emulator does not run, fields go on being published with the same picture and silence (the sound faded down over the first field), and the next P **press** (an edge: the key up, then down) resumes; P held through 100 fields is one pause.
  Expected: FAIL.

- [ ] **Step 2: `vid_build_field`** takes `prior`; `video_run` passes `VID_PRIOR_LUM`.

- [ ] **Step 3: The session.** `nes_open` copies `nplayer_bin`/`nplayer_img`; `vplayer.asm`, `vplayer.h` and their part of `tools/mkrom.py` are removed (nothing plays a video any more; `test_nes.c`'s comparison of the two sign-in pages becomes fixed expected bytes). In `nes_frame`: `swap = vid_ready & 1`; `vid_build_field(..., swap ? VID_PRIOR_HIP10 : VID_PRIOR_LUM, false, false, end)`; `f->win = vid_win[vid_cur * 2 + swap]`; the stop request is `vid_stop_req || nes_quit_key(vid_in)` (ESC, confirmed by the user 2026-12-21). The pause lives in `nes_frame`: on a P press it stays in its field loop (same windows, `vid_fade_audio` once, then zero levels; the busy-time stamp excludes it) until the next press or a stop. Set `version.inc` to `v0.0.4`.

- [ ] **Step 4: Run all tests** (`tests/run_tests.sh`; the vsim runs of Task 5: 600 frames, `reset=300`, `float=`, `key=esc`; and `slow=20000`). Expected: PASS.

- [ ] **Step 5: Bus simulation through the bench** for v0.0.4 (with `--hosts`). Expected: 0 failures, maps as v0.0.3's.

- [ ] **Step 6: Commit** (`nes: HIP grey, two pads, P pauses, ESC ends the session`) and **hand v0.0.4 to the user.** On the 800 and 800XL: the picture (both fields, the flicker, the text), the sound, both sticks, SHIFT and START as the B buttons held together, SELECT and OPTION, P to pause and resume, ESC back to the menu, the cart's button back to the menu, RESET mid-game, and `/NESTIME.TXT` again (HIP packs two fields a picture). The user's eyes decide the grey table and the sound's level; adjust `nes_grey` or `NES_RAW_FULL` only on their word, one value set per flash.

---

### Task 8: The documents

**Files:**
- Modify: `README.md` (what it is, how to flash it and how to go back to the A8PicoCart firmware, how to copy games, the controls, the limits, the Credits), `docs/TEST-LOG.md`, `docs/DEVELOPMENT.md` (the layout, the `nes/` folder and how to refresh it from upstream, how cart fixes are picked, the identity check), `tests/README.md`

- [ ] **Step 1: Write them** from what was measured, not from this plan: `/NESTIME.TXT`'s numbers from the user's 800, the RAM and flash sizes from the map, the test counts. State the limits plainly: mapper 0 only, files of 24,592 or 40,976 bytes, NTSC machines, about 30 pictures a second, grey, the 800's left slot only.
- [ ] **Step 2: Credits and licence.** Add InfoNES and pico-infonesPlus with their authors and licences to the README's and manual's credits (none removed); `FW/nes/infones/LICENSE` and `doc/GPL2` are in the tree; note in the README that a firmware with the NES core is distributed under the GPL's terms. **Ask the user before any release or push**: upstream A8PicoCart has no licence file, the emulator is GPL, and how those go together and whether this is published at all are theirs to decide. No remote is added without their word.
- [ ] **Step 3: `tests/check_private.py`.** Expected: clean.
- [ ] **Step 4: Commit** (`Docs: NES games through the Atari, HIP grey: what was built and measured`).
