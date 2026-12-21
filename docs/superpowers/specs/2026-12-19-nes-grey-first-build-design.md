# A NES cartridge for the Atari: the first build (HIP grey)

Design, 2026-12-19, revised 2026-12-20. Nothing here is built or measured
on hardware. Sources read: the A8PicoCart fork's source (the `cart` remote,
branch `video-pal`, 70c7f57), `PicoPlus-devel/pico-infonesPlus` (HEAD
9be9fbf), `NES-to-Atari-display-spec.md` and `index.html` in this folder, the
Altirra Hardware Reference Manual (2026-01-02). File and line cites are from
those trees and will shift.

## Intent

**A NES emulator.** The A8PicoCart board is what it runs on and the Atari is
its screen, speaker and controllers, for fun (the user, 2026-12-19/20). To
the Atari it works as a cartridge exactly as the A8PicoCart does: it holds
the machine at power-on, shows a menu, answers the bus with the cart's proven
400/800 and XL/XE timing on the same pins. It does not serve Atari
cartridges, disks, tapes, programs or videos: it serves NES games.

It is its own firmware, flashed in place of the cart's (flashing the
A8PicoCart UF2 back makes the board a multicart again), in its own repo in
this folder, built from the cart's proven code and stripped to the minimum.
A `.NES` game picked from the menu runs on the board's Pico: the picture
comes out of ANTIC/GTIA through the cart window, the sound out of POKEY, and
the Atari's sticks and keys are the two NES pads. Upstream's own DVI/LCD
output, SD card, USB pads and menu are not used.

The first build is one picture format only, chosen by the user: **grey at
about 30 pictures a second, the highest resolution grey gives, static colour
registers, the video player's sound.** Other things are tried after it runs
on the real 800.

## Goals

1. Measure first: the bare emulator core on core 0 beside the bus loop, on
   the real cart, in milliseconds a frame.
2. A mapper-0 game playable at about 30 pictures a second, game logic at full
   speed, on the user's NTSC 800 and 800XL.
3. Core 1's bus code unchanged in its read paths. The 400/800 read path is at
   its limit (27 of 27 cycles); every proven timing constant stays.
4. The cart's menu, byte-identical on the 6502 side, listing `.NES` files and
   folders only. Entry as a video's. Exit: ESC (the stop path the player has)
   or the cart's button. RESET warm-starts into the same session, as a video
   does today.

## Non-goals (shelved by the user, 2026-12-19)

- Colour: ANTIC E, per-line or per-band colour registers, GTIA 10 colour, APAC.
- Palette snooping and a learned per-game colour file.
- Anything but NES cartridges: no Famicom Disk System, NSF music files or
  headerless dumps. The one format is the iNES file, `.NES` with its magic;
  the cart's Atari file types (`.CAR`, `.ROM`, `.BIN`, ...) are not touched
  and never mixed with it (the user, 2026-12-19).
- Mappers other than 0; games over 40,976 bytes; saves and save states.
- PAL machines (the video player itself is proven on NTSC only).
- The spec's 16K window at `$8000`, its wide playfield, its kernel in cart
  space, P/M sprite overlay.
- The stick's second button (see Input).

## Anti-goals

- Any change that moves core 1's 400/800 read timing without its own
  one-change flash and a run on the real 800.
- 6502 code executed from cart space (v0.3.8 moved the player to Atari RAM
  because the cart's button jams code run from the cart).
- Flash writes while the Atari is being served.
- A clock other than 250 MHz at 1.10 V.

## Constraints (verified by reading, with a second reader checking)

- **Board:** the purple Pico clone, 250 MHz; its Boya flash at 62.5 MHz for
  the menu and 125 MHz (the most it reads clean) while a big cart runs. GPIO 0-27 are the
  bus; 28/29 are spare and earmarked for SIO. No pins for anything new.
- **One core.** Core 1 is the bus loop with bus priority. Emulator, picture
  packing and sound share core 0: 15,903 core cycles per NES scan line.
  Upstream fills a whole RP2040 core at 252 MHz on heavy games; nothing is
  measured on this board.
- **Transport as built** (`emulate_video`, `video.c`, `vplayer.asm`): RD5
  high, 8K window `$A000-$BFFF`, 192 lines x 40 bytes of ANTIC mode F, lines
  0-101 at window offset 0 and 102-191 at `$1000`, display list and player
  image at `$BE10` (line 192 would land on it). Four windows, ring of four
  fields, an 8-byte record per scan line at `$D500-$D507` (PRIOR, COLBK,
  AUDC1-4, marker), stepped by the 6502's WSYNC write. The player loop runs in
  Atari RAM `$0600-$07FF`, 60 of 64 cycles a line.
- **RAM:** `cart_ram` is 131,072 bytes. Video part 44,352 (4 windows, ring,
  player image). About 11-12 KB is free outside `cart_ram`. The RAM recovery
  (the cart repo's `2026-12-19-cart-ram-shrink-design.md`) is design only and belongs to another session.
- **The emulator core draws NES lines 4-235 only** (232 lines), into a line
  buffer of 256 16-bit words; bit 15 marks the backdrop.
- **Keyboard:** POKEY reports one ordinary key. By the Altirra manual (5.8,
  citing the POKEY datasheet flowchart) switching debounce off does not
  report each held key; it registers a key only when the key with the next
  scan code is also down. The MiSTer core in `mister-atari800-faults`
  (`pokey_keyboard_scanner.vhdl:124-129`) does otherwise and is not evidence.
- **Licence:** pico-infonesPlus is GPL v3, the InfoNES core GPL v2.

## Approaches considered

| Picture | Result |
|---|---|
| **HIP grey**: GTIA 9 one field, GTIA 10 the next, static registers | **Chosen.** About 160 columns, 16 shades; one NES picture fills the two fields of 1/30 s; the player's loop, display list and sound are untouched. |
| GTIA 9 grey as the cart plays today | 80 columns: small text turns to blocks. |
| ANTIC E colour (4 fixed, per band, or per line) | Shelved by the user: costs core time and kernel writes; tried after this build. |
| The display spec as written (wide E, 240 lines, 16K, kernel in cart) | Needs a new branch in core 1's 400/800 read path and code in cart space; does not fit the cart as built. |

## The design

### Step 1: the measurement (decides whether step 2 happens)

- Build into the cart firmware: upstream `infones/InfoNES.cpp`, `K6502.cpp`
  (with `K6502_rw.h`), `InfoNES_pAPU.cpp`; a replacement mapper file holding
  only mapper 0 (`MapperTable {{0,Map0_Init},{-1,NULL}}`, including
  `mapper/InfoNES_Mapper_000.cpp`, with null definitions and stubs for the
  other mappers' symbols `InfoNES.cpp` names); stubs for the dropped NSF, FDS,
  region units; shim headers `FrensHelpers.h`, `settings.h`,
  `util/work_meter.h` (upstream's `hosttest/shim` is the model); one thin
  platform file with the `InfoNES_*` callbacks. C++17, `NDEBUG`.
- One small mapper-0 game from a `.NES` file on the cart's drive (the cart's
  own USB flash file system; none of upstream's SD card code). **Its program
  ROM is read in place through a table of the file's 512-byte sectors** (the
  user, 2026-12-19), as the cartridge engine reads a cartridge
  (`bigcart.h:352-358`, `bigcart.c:172-192`): a word per 512-byte piece, a
  read is one table load and one add, the same cost as the bank lookup it
  replaces. Only the 8K of graphics is copied to RAM (my call: the picture
  code reads it through 1K bank pointers in about eight places, and leaving
  that code untouched is the smaller change). No ROM is linked into the
  firmware. The user copies the ROM to the cart; it is never in the repo.
- The hardware is the A8PicoCart as built: the purple Pico clone bare, the
  cart's GPIO map unchanged, nothing added.
- Emulator data (RAM 2,048, SRAM 8,192, PPURAM 16,384, SPRRAM 256, sound
  buffers, 512-byte line buffer) at fixed places in `cart_ram` after the
  video part, never into the bus trace at its end. Sound buffers cut from
  5 x 882 to what one scan line needs.
- **The emulator's code runs from flash, with the flash at 125 MHz for the
  session** (the user, 2026-12-19): clk_sys / 2, RX delay 2, the big-cart
  setting, measured clean on this board's Boya chip (133 MHz fails) and proven
  in a warm 800XL (`docs/400-800-PORT.md` items 15-16, 2568-2572). The menu's
  62.5 MHz comes back at exit. Every `__not_in_flash_func` is removed from the
  emulator sources taken: as written they land in `.data`, copied at power-on
  before the 400/800's cartridge check. Nothing is moved to RAM unless the
  measurement says the core is too slow from flash; then the hottest function
  first (the 6502 `step`), into `.ram_deferred` or `cart_ram`'s spare.
- Core 1 serves `emulate_video` unchanged. Core 0 runs `InfoNES_Main` in
  place of the file producer, `FrameSkip = 1`.
- Timing: stamp `timer_hw->timerawl` after the ring wait returns and at the
  next per-frame hook; keep the busy times in `cart_ram`; at session end,
  after core 1 is stopped, write a short summary (min, mean, max, histogram,
  underruns) to `/NESTIME.TXT`. Nothing is written during play.
- Workload: the game's title and attract demo (no input exists yet), a few
  thousand frames. Run with drawing on and off.
- **Pass:** mean busy time of the emulator alone (sound on, every second
  frame drawn) at or under 14 ms a NES frame, which leaves about 2.6 ms of
  the 16.68 ms field for the packer and `vid_build_field` (my call; the
  existing fill is under 3 ms a picture by count). The user's 800 gives the
  number.

### Step 2: picture, sound, input

**Picture.**
- The emulator's `NesPalette[64]` holds Atari grey values instead of RGB, so
  the line buffer is already grey: per NES colour a GTIA 9 luminance (0-15)
  and a GTIA 10 code (0-7, luminance 2 x code), packed in one word below
  bit 15. `InfoNES_DrawLine` is not edited.
- Across: 3 NES pixels to 2 colour clocks, a fixed pattern; 240 of the 256
  pixels show (x 8-247), 8 lost each side. Field A (GTIA 9) pixel i covers colour clocks
  2i and 2i+1; field B (GTIA 10) covers 2i+1 and 2i+2 (GTIA shifts mode 10
  one clock right by itself). Each field's pixel is the mean of the NES
  pixels under it. No solver.
- Down: NES lines 5-234 (230 of the 232 drawn) to 192 in groups of six
  lines, five rows: a group's fifth and sixth lines share its fifth row,
  blended, each pixel the rounded mean of the two luminances,
  (a + b + 1) >> 1 (the user, 2026-12-21: "blend the dropped line"; dropping
  every sixth line took a row of pixels out of small text). 38 rows are
  blended; lines 233 and 234 are rows 190 and 191.
- Bytes: 40 a line, two pixels a byte, high nibble left, as the grey mode
  packs today. Window 2n takes field A, 2n+1 field B (APAC's existing
  two-window scheme).
- `vid_build_field`: one PRIOR per field (`$41` then `$81`, bit 0 kept as the
  hardware-tested player writes it) and COLBK `$00` on every line.
- **A second player image, `nplayer.asm`** (a copy of `vplayer.asm` with the
  changes below, built by `tools/mkrom.py` into `nplayer.h`): videos keep the
  proven `vplayer` with its APAC margin masks. In `nplayer`'s `rinit` the
  four margin-mask players go (GRAFP0-3 = 0, no
  SIZEP/HPOSP writes; under GTIA 10 they would show as grey bars); one-time
  write of `$00,$02,...,$0E` to COLPM0-3/COLPF0-3 (`$D012-$D019`). The four
  `hpos` bytes stay: they are the hand-back token. The image stays within its
  two pages. The per-line loop is not touched.
- Display list and DMACTL (`$22`) unchanged.

**Fields and pacing.** The Atari is the master. One field is published per
NES frame from the per-frame hook (`InfoNES_PadState`, which runs every
frame), not from `InfoNES_LoadFrame` (drawn frames only): wait while the ring
is full, build the field with that frame's 262 sound levels, publish. A drawn
frame is packed into the other window pair only after core 1 shows the last
picture (the existing `vid_seq >= vid_pic_seq` wait). A late core 0 replays a
field, as today.

**Sound.** As the video player: one level 0-60 a scan line through the four
AUDC writes. The APU gets one quality row for one sample per NES scan line
(15,720 Hz: `samples_per_sync_16` 65536, 114 cycles a sample); the sample is
scaled to 0-60 and stored at that line's place in the field.

**Input.** Read once a field in the blank lines, by the player in Atari RAM,
written to new `$D5xx` registers; the Pico packs the two pad bytes
(bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right).

| NES | Player 1 | Player 2 |
|---|---|---|
| D-pad | stick 1 (PORTA low nibble) | stick 2 (PORTA high nibble) |
| A | trigger 1 (TRIG0) | trigger 2 (TRIG1) |
| B | **SHIFT** | **START** (console key) |
| Select | SELECT (console key), both players | same key |
| Start | OPTION (console key), both players | same key |

The user's mapping (2026-12-20). Every button is an input that reads on its
own (PIA, GTIA, or POKEY's SHIFT line), none is an ordinary keyboard key, so
all can be held together: the one-key limit of POKEY's scan no longer touches
play. The user's first choice for NES Start was the RESET key "if reset is
not a problem": it is one (on a 400/800 it goes to the NMI, on an XL/XE to
the CPU's reset line, and no register reads it; the machine warm-starts), so
OPTION it is, as they said.

- **P pauses** (the emulator stops, the picture stays, the sound is silent;
  P again resumes) and **ESC ends the session** back to the menu (my call:
  OPTION, the earlier exit, is now NES Start; ESC confirmed by the user,
  2026-12-21). Both are ordinary keys read
  with POKEY's normal scan, one at a time, which is all they need. The cart's
  button also works. Upstream's pad combos (reboot to BOOTSEL, quick save,
  palette) are not compiled in.
- The new write registers are new compares in `emulate_video`'s write chain.
  **This is the one place that can move core 1's read paths**: it gets its own
  build and its own run on the 800, with the bus-timing simulation before.
  Addresses avoid `$D5DF`, `$D5EB-$D5EE`, `$D5F0-$D5F4`; writes come from RAM
  in blank lines, each followed by three non-cart bus cycles.

**Menu.** `.NES` is the only listed file type; opening it answers like a video
(the menu ROM `A8PicoCart.asm` is unchanged if the answer stays 6 and the
sign-in is kept). The file's sector table is built at open (the program read in place, the graphics copied); mapper 0 only, anything else is
refused with the menu's error box. Exit: on the stop request the fade field
is published, then the hook returns quit once the 6502 has acknowledged, and
the cart's menu comes back as after a video.

## Where the work lives

This folder is the repo: branch `nes`, started from the cart's `video-pal`
70c7f57 (tag `cart-base`), with the cart's history and credits. The cart's
own folders are never edited; a fetch-only `cart` remote reads one, and no
push can happen by accident (no `origin`, the push URL disabled). Later cart
fixes to kept files come by cherry-pick. The emulator sources go in as a
pinned copy of the upstream files needed, with their licence texts. Test
builds are a new version series (`v0.0.x`), so nothing is taken for the
cart's. No push and no release without the user's OK. Long simulations go
through `tests/bench.py` and the shared `runs.log`.

## What is kept, what goes

Kept as the cart has them: boot stage 2 and start-up (the hold of the Atari),
the menu ROM and banner (byte-identical; the 6502 knows no file types, it
acts on the Pico's answer), the menu engine on core 0, the bus measurement
and scan, the reset sled, fault and watchdog reports, the directory code, the
USB flash file system and drive, `/TIMING.TXT`, the video transport
(`emulate_video` on core 1, windows, ring, records, the trace), the flash
clock switch (`bc_ssi`, `bc_leave`, `bc_env_init`, in their own file).

Removed: cartridge images and their engines (`bigcart`, `bc800.S`, bank 3),
the XEX loader, disk, tape, printer and BASIC emulation, the text reader,
Remember, the USB flash tests, the A8V video file reader with its inflate and
colour tables, and the tests, tools and documents that cover only those.

**The proof that the strip changed no timing:** the timed functions (the two
menu engines, the video engines, the sled, the scan loops, the bus
measurement, the flash clock pair) are compared instruction by instruction
against a build of `cart-base` after every commit (`tests/engine_identity.py`).
A trial strip on 2026-12-20 came out identical in all of them, and so did
v0.3.8 (the last build run on both of the user's machines) against the base.
Identity proves the instructions, not the bus: the real 800 and 800XL decide.

Known and accepted for the first build: menu rows 22 and 23 still name the
disk, BASIC, printer and Remember keys (they now answer nothing) and the
banner shows the cart's name. Correcting the two text rows and the banner art
are later, separate, data-only changes.

## Tests

- Bus simulation (`tests/sim`) for every firmware build that touches
  `cart_engines.h` or `atari_cart.c`, through the bench queue.
- The video simulator (`tests/video/vsim.c`) extended for the HIP fields and
  the new registers.
- A host build of the packer (NES line to the two 40-byte lines) against a
  reference in Python.
- The real 800 and 800XL decide every step; one timing change per flash.

## Left to the builder

- The exact 3-to-2 weights and the grey table values (start from NES
  luminance; the 800's screen decides).
- The `$D5xx` addresses of the input registers and the order of the reads.
- Which emulator functions, if any, run from RAM, from the measurement.
- The scale from APU sample to 0-60.
- The layout of emulator data inside `cart_ram`.

## Later, in the order the user asks

Colour (ANTIC E with palette snoop and a learned file), the stick's second
button on a paddle line (after a meter check of the stick), bigger mappers,
PAL.
