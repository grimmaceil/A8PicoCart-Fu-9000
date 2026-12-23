# A8PicoCart Fu 9000: development environment and tests

How to build the firmware and the menu ROM, run the tests, and flash a
cart. The detailed description of every test is in
[../tests/README.md](../tests/README.md); the project's working record
(status, hardware findings, open work) is
[400-800-PORT.md](400-800-PORT.md), every build's hardware result
[TEST-LOG.md](TEST-LOG.md), and the list of all docs [README.md](README.md).
Some suites and tools below say which branch they came from: on branch
`merge-all` (2026-12-01) all of those branches are merged (`xl-robot`
alone is not).

## What you need

| Tool | Version used | For |
|---|---|---|
| Linux, or Windows with WSL | Ubuntu (WSL 2) | building and the host tests |
| [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) with TinyUSB | 1.5.1 | the firmware |
| CMake | 3.29.6 (3.13 or later) | the firmware |
| [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (`arm-none-eabi`) | 12.3.Rel1 | the firmware, and the Game Boy's and the 2600's cores in `run_tests.sh` |
| gcc, make, Python 3 | distribution's | host tests, tools |
| [MADS](https://github.com/tebe6502/Mad-Assembler) (Mad Assembler) | 2.1.9 | the Atari menu ROM and the video player's 6502 code |
| Node.js | 18 or later | the bus simulation, and those cores (rp2040js and the RP2040 boot ROM are kept in `tests/sim/vendor/rp2040js`, with rp2040js's LICENSE: no `npm install`, no download) |
| [Altirra](https://www.virtualdub.org/altirra.html) | 4.40 | the 6502-side tests (Windows) |
| Your own Atari OS ROMs | | the Altirra tests (not in the repo: copyrighted) |
| Python 3 with numpy and opencv-python, ffmpeg | | the video converter (`tools/a8video`) |

`build.sh` finds the SDK in `$PICO_SDK_PATH` (default `~/opt/pico-sdk`) and
adds `~/opt/cmake/bin` and `~/opt/arm-gnu/bin` to `PATH` if they exist.

## Build

    ./build.sh                       # build/a8_pico_cart.uf2 (+ .elf, .elf.map)
    BUILD_DIR=~/my-build ./build.sh  # CMake build directory (default ~/a8picocart-build)

Give every checkout (git worktree) its own `BUILD_DIR`: two checkouts
sharing one build directory overwrite each other's builds.

    A8_LOG=0 ./build.sh               # without the logs written to the cart's flash (/TIMING.TXT): a release

`A8_LOG` is on by default (CMake's option): the list of what it covers is
[400-800-PORT.md](400-800-PORT.md#logs).

**The menu ROM is not built by `build.sh`.** The Atari side (the menu, the
disk trap, the players of videos and of the consoles' games) is 6502 assembly in
`source/Atari Boot ROM/`; the firmware includes it as `rom.h`, `vplayer.h`,
`nplayer.h` and `cplayer.h`. After any change to
the assembly, and after every merge (never merge `rom.h` by hand):

    MADS=/path/to/mads python tools/mkrom.py          # writes build/rom/A8PicoCart.rom and the four headers
    MADS=/path/to/mads python tools/mkrom.py --check  # compares only

`rom.h` also gets `A8PicoCart_rom_diag_text`, from the menu's labels: where
the firmware writes its diagnostic line into the menu's ROM.

**The menu's banner** (`tools/banner/banner-320x40.png`, the user's art) is
made by `tools/mkbanner.py`: the art in ANTIC mode E with its colours per
line and within lines, the DLI's raster kernel and the RAM code
(`source/Atari Boot ROM/banner.asm`), into `banner.h` (never by hand), and
`tools/banner/preview.png`, the result in the 800's colours. After a change
to the art, the tool or `banner.asm`:

    MADS=/path/to/mads python tools/mkbanner.py          # writes banner.h, tools/banner/preview.png, build/banner/
    MADS=/path/to/mads python tools/mkbanner.py --check  # compares banner.h only

The firmware embeds the build date, so two builds of the same commit on
different days differ by one byte.

**The version** is set in one place, `source/Atari Boot ROM/version.inc`
(seven characters at most, e.g. `v0.2.11`). The cart draws it into the menu's
banner (top left: `banner.c`), and
`build.sh` also writes the UF2 as `build/a8_pico_cart-v0.2.uf2`; a release
in `firmware/` takes that name. It goes up by 0.1 with each push to GitHub,
and a push happens only on the user's explicit OK after a test (or for docs
only). v0.2 is the first.

## Tests

Run all of these before a build goes on hardware. None of them can prove
bus timing on a real machine (Altirra has no bus timing, and rp2040js isn't
cycle-exact): changes to the bus loops or the reset path are tested on real
hardware, one change at a time. A test must check the behaviour, not just
that the commands ran, and each suite has controls that must fail.

| Suite | Runs on | What it checks |
|---|---|---|
| `tests/run_tests.sh` | Linux/WSL: gcc, Python 3, `arm-none-eabi-gcc` and `node` (on `PATH`, or in `~/opt/arm-gnu/bin`, `~/.local/bin`) | host unit tests of the firmware's portable parts: bus timing maths, the USB drive's flash layer (`test_flash_fs`), the ATR/SIO commands and drive list, the disk templates, BASIC image, menu names, Remember's record, the flash verdict, the video decoder and player (with a 6502 simulation), and more, the Game Boy's and the 2600's two rows below among it. `SLED_TESTS=1` adds the reset sled's 8000-case test. On branches: `test_bigcart` (`bigcart1`), `test_bank3` (`bank3`), `test_prn_files` and `test_reader` (`printer-reader`), `test_atx`, `atx_replay` and `test_cas` (`formats`), `test_many` and `atr_dev_controls.sh`, the drive list's controls (`menu-disks`) |
| `tests/check_private.py` | Python | no personal paths (home folders, network shares) or e-mail addresses in the tracked files; run by `run_tests.sh`, which skips it where git can't list the checkout's files (a Windows worktree under WSL): run `python tests/check_private.py .` with the Windows git then |
| `tests/xl_identity.sh` | Linux/WSL | the bus loops of upstream's that are still in the build (the menu's, the XEX feed's) compile to the same instructions as upstream's, and upstream's cartridge loops are gone (from v0.2.19 the cartridges run on `bc800.S` on both machines); builds upstream once |
| `tests/ram_only.sh` | Linux/WSL | code that runs with the flash off calls and reads no flash |
| `tests/sim/run_all.sh` | Node 18+ | the real UF2 in rp2040js against simulated XL/XE and 400/800 buses, and on USB; controls that must fail |
| `tests/test_cvideo.c`, `tests/test_cplayer.py` | Linux/WSL, gcc; Python | what the Game Boy and the 2600 share: the display lists and the scan lines' records, every byte; the 6502 player, every write by value and cycle, on NTSC and PAL |
| `tests/gb/run_gb.sh`, `tests/vcs/run_vcs.sh` | Linux/WSL, gcc, the Arm tools, Node | the Game Boy's and the 2600's cores on the PC and as Cortex-M0+ code: made-up games pixel by pixel, the files to refuse, and the speed gate |
| `tests/altirra/run_all.py` | Windows, Altirra 4.40 | the menu and the disk trap's 6502 code with the real OS ROMs and a model of the cart |
| `tests/altirra/survey.py --atrs DIR` | Windows, Altirra | a folder of disk images through the trap and from a plain drive |
| `python -m unittest discover -s tools/a8video/tests` | Python | the video converter (branch `video-tools`: also `--smooth`, `--grey` and `mksample.py`) |
| `python tests/altirra/formats.py --rom ... --images DIR` | Windows, Altirra | branch `formats`: real ATX and CAS images through the trap against Altirra's own 810 and recorder (the made-up ones run in `run_all.py`) |

**Test media to try on the real machines** (made by scripts, never in
git):

| Tool | Branch | Makes |
|---|---|---|
| `python tests/mkbigtest.py [--out DIR] [--rand]` (MADS) | `bigcart1` | `BIGTEST<type>.CAR`, bank-walking test cartridges for every big cart type, and with `--rand` `BIGRAND<type>.CAR`, random-access tests that run code from the banks: [400-800-PORT.md](400-800-PORT.md), "Our own test cartridges" |
| `python tests/mkdisktest.py DIR --count N` (MADS) | `menu-disks` | `DTnn-01.ATR` ...: a set of N quick test disks for the drive list, each showing which disk each drive has |
| `python tests/mkatx.py OUT.atx`, `python tests/mkcas.py OUT.cas` | `formats` | a made-up protected ATX and a made-up tape (no program of anyone's), used by the tests |

**Tools** beside the firmware: `tools/mkrom.py` (the menu ROM and `rom.h`,
above), `tools/mkbanner.py` (the menu's banner and `banner.h`, above), `tools/dis6502.py` (a small 6502 disassembler), `tools/a8video`
(the video converter; on branch `video-tools` also `convert.ps1`,
`convert.sh` and `convert.bat`, which set up a Python environment on first
use, and `mksample.py`, which can make an optional demo clip).

The Altirra tests need your own OS ROM dumps in `tests/altirra/roms/` (see
its README for the CRCs) and environment variables:

    ALTIRRA=C:\path\to\Altirra64.exe MADS=C:\path\to\mads.exe \
        python tests/altirra/run_all.py --rom build/rom/A8PicoCart.rom --osdir tests/altirra/roms --out <new folder>

Start every Altirra run in a new `--out` folder (old flag files end runs at
once). `tests/sim/run_all.sh` compares with an upstream build in
`build/baseline/` for its controls.

## NES games

What it is and its controls: the README's [NES games](../README.md#nes-games).
`FW` = `source/Pico VSCode Project/a8_pico_cart`.

- **Where:** `FW/nes/infones/`, upstream's InfoNES files pinned at
  pico-infonesPlus 9be9fbf (`UPSTREAM.md`: the files, every local edit
  numbered, the licences); `FW/nes/nes_port.cpp` (InfoNES's platform
  calls), `FW/nes/nes_mapper0.cpp` (the mapper table: one init, whatever the
  board: `nes_video.c`'s `nes_types` has them, a row a mapper), `FW/nes/shim/` (three headers upstream's submodules supply);
  `FW/nes_video.c`/`.h` (pure C: the views over flash, the boards, grey,
  the packer, the sound level, the iNES check, the timing text),
  `FW/session.c`/`.h` (the session on core 0, all three consoles'), `FW/vpad.c`/`.h` (the
  virtual pad and the encoders' decoders), `FW/arena.h` (the NES row of
  `cart_ram`), `source/Atari Boot ROM/nplayer.asm` (the 6502 player;
  `tools/mkrom.py` writes `FW/nplayer.h`).
- **Upstream's changes** are taken by hand: `UPSTREAM.md` names the pinned
  commit and every local edit (`git diff <import>.. -- nes/infones` shows
  them); a refresh is the listed files from the newer commit, the edits
  made again, the commit line changed, then the gate below.
- **The identity check** (the consoles must leave the cart's timed code as
  it is): `python3 tests/engine_identity.py REF.elf NEW.elf $L`, `REF` the
  build of v0.3.22 (`git archive e4a6a96` in a folder and a `BUILD_DIR` of
  its own), `L` the 34 names in the first plan's Global Constraints
  (`superpowers/plans/2026-12-19-nes-grey-first-build.md`): every name `same`.
- **Tests:** `tests/run_tests.sh` runs `test_nes`, `test_vpad`,
  `tests/nes/test_rmw.cpp`, `tests/nes/test_irq.cpp` and vsim's NES cases (`source=nes`); with
  `NES_ROM` (and `NES_CONTRA`, `NES_SMBDH`, `NES_TETRIS`, `NES_SMB3`, each taken only by
  its size and CRC-32) also `tests/nes/run_nes_host.sh`, the emulator on
  the PC with pictures as PGM. `tests/sim/video_run.sh` with `NES_ROM` to
  `NES_ROM5` runs the real UF2 in rp2040js with every pin watched (lines
  `{13-20, 26, 27}`); the bench is `tests/bench.py`. Games come from the
  user's own folder, never the repository (`check_private.py` fails on a
  tracked `.nes`).
- **The gate** before a build goes on the cart (the second plan's Global
  Constraints): identity, the pin-watched simulation, vsim `source=nes`,
  the bench; then two minutes of play on the 800XL, 0 underruns in
  `/NESTIME.TXT`, the busy mean recorded beside the last build's. A
  build's md5 is written in TEST-LOG before it is flashed, over serial
  (`B`) with `?` checked after.
- **The flash stays at the menu's 62.5 MHz in every session** (from
  v0.0.26): at 125 it stopped answering in the middle of a game on the
  user's 800.
- **The plans and the record:** `superpowers/plans/2026-12-19-nes-grey-first-build.md`,
  `superpowers/plans/2026-12-21-ram-then-nes-cartridges.md` (a done note on
  each task), their designs in `superpowers/specs/`, the hand-off
  [SESSION-2026-12-21-NES.md](SESSION-2026-12-21-NES.md), every build's
  result in [TEST-LOG.md](TEST-LOG.md) (the `v0.0.x` rows: A8PicoNES's,
  merged in v0.3.22).

## Game Boy and Atari 2600 games

How to play them: the README's [Game Boy](../README.md#game-boy-games) and
[Atari 2600](../README.md#atari-2600-games). Why each thing is as it is, with
the measurements: [the design](superpowers/specs/2026-12-23-gb-2600-design.md);
the tasks: [the plan](superpowers/plans/2026-12-23-gb-2600.md). Nothing of it
has run on an Atari yet.

- **The way a frame goes:** core 0 runs the console and draws into
  ANTIC mode E rows, 40 bytes each, four colours a line; `cvideo.c` makes the
  8-byte record of every scan line (its colours and sound levels) and the
  display list; core 1 serves both with the video player's engine, which
  isn't edited; `cplayer.asm` on the 6502 writes six registers a line. One
  console frame a field, one field ahead. A game is read in place from the
  flash, sector by sector through a list.
- **Where:** `FW/session.c`/`.h` (the session of all three consoles: open,
  the field loop, pause, `ESC`, the time file), `FW/cvideo.c`/`.h` (what the
  two share, and what a core gives and gets: `cv_row`, `cv_frame`, `cv.key`),
  `FW/gb/` (`peanut_gb.h`, `gb_apu.c`, and `gb_core.c`, the glue with the
  made-up lines), `FW/vcs/` (`vcs_core.cpp`), `source/Atari Boot ROM/cplayer.asm`
  (assembled twice by `tools/mkrom.py` into `FW/cplayer.h`: `GP_` the Game
  Boy's, `AP_` the 2600's), `FW/vpad.c` (`vpad_gb`), `FW/arena.h` (the
  `AR_CV_` rows).
- **RAM:** a core's code, constants and all, runs from RAM. The NES's, the
  Game Boy's and the 2600's lie at one address (`memmap_custom.ld`: `.ov_nes`,
  `.ov_gb`, `.ov_vcs`), and `game_open` copies in the one it starts
  (`ov_load`). Both new cores are built at `-O2`, as the speed gates build and
  measure them; `-O3` fits too.
- **Tests** (Linux/WSL; [tests/README.md](../tests/README.md), "The Game
  Boy's and the 2600's cores"):

      tests/gb/run_gb.sh                    # all of the Game Boy's; "gate": the speed gate alone
      tests/vcs/run_vcs.sh                  # all of the 2600's; "host": without the speed gate
      python3 tests/test_cplayer.py
      tests/cores/run.sh gb host GAME.gb 600 OUT    # any game: its last picture and all its sound in OUT

  Games of your own by their folder, read only: `GB_DIR`, `A26_DIR`. The free
  Game Boy tests are looked for in `.superpowers/roms/gb` (git-ignored);
  without either the scripts say `SKIP`.
- **The speed gate:** the core's own code in rp2040js at 250 MHz with the
  flash cache as measured on the board, each frame's time and 10% more:
  no late field, 15.0 ms or less on average. Every game of a folder on the
  bench: `tests/bench.py cores`.
- **Whose code:** `FW/gb/UPSTREAM.md`, `FW/vcs/UPSTREAM.md` (every project with
  its repository and commit, what was taken, what was changed), the licences
  beside them, and [NOTICE](../NOTICE).

## Flash and diagnose

- **Flash:** hold BOOTSEL while plugging the Pico into USB (or, with the cart
  on USB, eject its drive and send `B` over its USB serial port). Copy the
  UF2 to the `RPI-RP2` drive; the cart comes back as the `A8-PICOCART`
  drive. Eject it before unplugging: the drive's sector map is written by
  a 250 ms alarm after the last write (`msc_disk.c`), so a cart pulled out
  right after a copy can lose what was copied.
- **USB serial** (any terminal, any baud rate): `?` prints the boot
  diagnostics and the flash chip's ID; `F` runs a flash read test; `T` runs
  the flash byte test (below); `B` reboots into the bootloader (eject the
  drive first). (`M` and `S`, the flash read measurement for big carts,
  were removed at the merge of `bank3` and `bigcart1`, for RAM.)
- **`T`, the flash byte test** (`flash_test.c`, from v0.2.2; about 10
  seconds). It measures how one byte is read from flash at the cart's
  clock (250 MHz) with the big carts' flash divider (2), at RX sample
  delays 1 and 2: 4096 places in the drive's first 4 MB, each compared with
  its word read first at the USB setup, 256 rounds of 4096 reads a line
  (one round if the way reads wrong), each round with interrupts off. A
  line per way, with the wrong bytes and each read's time in clk_sys
  cycles: `a` today's read (an XIP `ldrb`, 32-bit SSI frames); `b` the
  same with 8-bit frames; `c` a direct 8-bit read from the SSI, its status
  polled, then with a fixed wait (the shortest wait in nops from which
  every byte is right, and a line with one more); from v0.2.28, before `b`:
  `d` an `ldrb` through the cached XIP window with the cache flushed (a
  miss: a line of 8 bytes from flash) and `e` the same place read twice
  (the second a hit). The last lines say
  whether the SSI is back as before (`restored: ... (as before)`) and
  `flash byte test done`. **It can hang at step `b`**, with interrupts off:
  the line before it says so (`b next: if the cart stops answering here,
  the XIP waits for ever with 8-bit frames: unplug it`). Eject the drive
  first, as for `B`. In the USB simulation: `usb_sim.mjs cmd=T`
  ([../tests/README.md](../tests/README.md)).
- **On the Atari:** `?` in the menu (not shown on screen) shows the bus
  timing line and the bus scan's map (the counters of carts over 128K
  went with v0.2.19's engine); `?` twice the RAM probe's line, and K the
  bank 3 switch. How to read them: the manual's "The Menu", "Diagnostics"
  ([manual/The-Menu.md](manual/The-Menu.md)), and
  [400-800-PORT.md](400-800-PORT.md#reading-the-diagnostics).
- Never have the cart plugged into USB and an Atari at the same time.

## Conventions

- Commits are small, one change each, with the reasoning in the message.
- Credit the work a feature is based on (see the README's Credits); copy no
  code under an incompatible licence.
- Test images, OS ROMs and copyrighted media stay out of git.

## Compatibility patches (what the cart changes in an image, and why)

The firmware serves images as they are, with two exceptions so far (the second changes no image: a byte of the cart's RAM):

- **$9FFC on a 400/800** (v0.2.15; from v0.2.16 `bc8_build` in
  `bigcart.h`). A 400/800's OS (rev A/B, $F19B) takes $9FFC = 0 for a
  cartridge in the right slot whenever RAM ends below $9000, and jumps
  through $9FFE. A cartridge that shows ROM at $8000-$9FFF at power-on
  (`bc_lo`: 16K, XEGS, MegaCart, Bounty Bob, Blizzard 16K, MegaMax; not
  SIC!, which shows only $A000-$BFFF then) and has 0 there (made for the
  XL/XE) crashes a real 800. On a 400/800 only, the cart serves $FF there
  instead. The image stays in flash as it is: the 512 bytes that have the
  byte (of the view at power-on) are copied to RAM, the byte made $FF,
  and that view's word pointed at the copy; the read loop reads it as any
  other piece (Bounty Bob: in the view of every $8000 bank, while $9000
  has its bank 0). An XL/XE gets the image unchanged. The
  one cost: a program that reads that byte itself, in the power-on state,
  sees $FF. Tests: `test_bigcart.c` (every type, with the 0 and without);
  the bus simulation's `famfs` images have the 0 and must read $FF
  (`bigcart=rom16`, `12`, `18`, ... on a `ras` bus); an XL/XE reads the
  image's 0 (the same runs on an `xl` bus). Details and the user's results:
  [cart-survey.md](cart-survey.md).
  **Not for an image at $8000 only** (v0.2.21: Right slot 8K and 4K, Low
  bank 8K; CAR 21, 59, 53; `BC_LLO`): there the 0 is the cartridge's own,
  how the OS finds it and jumps through $9FFE. (That an XL/XE refuses 21
  and 59 is a menu message, not a patch: its OS starts no right-slot
  cartridge.)
- **$BFFC of bank 3's RAM under an image at $8000 only** (v0.2.22;
  `bigcart_park` in `bigcart.c`). What: on a 400/800 with bank 3 on, a
  cartridge of layout `BC_LLO` (CAR 21, 53, 59) has bank 3's RAM at
  $A000-$BFFF; the cart writes $FF to that RAM's $BFFC before the start.
  Why: after the right cartridge's init the OS (rev B, $F1AC: `LDX
  RAMSIZ / CPX #$B0 / BCS / LDX $BFFC / BNE / INC $06 / JSR ($BFFE)`)
  looks for a left cartridge whenever RAM ends below $B000, with no RAM
  test: the cleared RAM's 0 is a cartridge to it, its init at $0000
  (v0.2.21 crashed so, found in review). A real 48K 800 has its power-up
  bytes there, hardly ever 0: the cart makes it always so. Where: only
  `BC_LLO`, only a 400/800, only with bank 3 on; written after
  `bank3_prepare`'s clear, on both launch paths. Cost: one byte of RAM
  that isn't 0 at the start; the program may overwrite it. Tests: the bus
  simulation's `oscold` follows the OS's check (`bigcart=21`, `53`, `59`
  with `b3on`): the run fails if $BFFC reads 0 there and ($BFFE) isn't in
  an image; v0.2.21's build fails it.

A new patch goes here too, with the same: what, why, where, its cost.

## The flash layer under the USB drive (`flash_fs.c`)

The USB drive and the cart's FatFs see a disk of 512-byte sectors;
upstream's `flash_fs.c` puts each in a slot of the flash. From 1 MB to the
16 MB end there are 3840 blocks of 4K: the first 15 hold the map (an 8-byte
header, then a 16-bit entry per sector, block << 3 | slot, 0 for none),
each of the others 8 slots. A write goes to a free slot (in an erased
block, or one erased with its live slots copied back: a 4K buffer on the
stack, which `stack_room.sh` counts) and frees the sector's old one. The
layer knows nothing of FAT, and FatFs and USB send no TRIM: a deleted
file's sectors keep their slots, so once every sector has been written,
every slot is taken.

**The bug** (upstream's, found 2026-12-12, fixed in v0.2.23): the drive had
30,716 sectors, one per map entry, but there are only (3840 - 15) x 8 =
30,600 slots. On a much-used drive with all of them taken, a write to one
of the other 116 sectors found no slot, and `getNextWriteSector()` handed
out "slot 8" of a full block: the next block's first, another sector's,
programmed over it (flash bits only go from 1 to 0). Each such write did it
again. chkdsk sees nothing: the FAT is consistent, the aliasing is below
it. On the cart: a sector of `sf2.car` and one of TheCart's SpartaDOS X
test held data written later, and two of a BIGANTIC63 held another of its
own sectors' data.

Reported upstream on 2026-12-13: [robinhedwards/A8PicoCart#26](https://github.com/robinhedwards/A8PicoCart/issues/26).

**The fix:** the drive has a sector per slot. `SECTOR_NUM`
(`fatfs_disk.h`) is `(NUM_FLASH_SECTORS - 15) * 8`, 30,600, the one size
FatFs's bounds, `f_mkfs` and the USB drive's capacity use, and
`fatfs_disk.c` asserts it fits the slots and the map. With no more sectors
than slots, a sector without a slot always finds a free one. If none is
free all the same (a drive formatted at the old size, until the flash
reset) the write fails and writes nothing: `getNextWriteSector()` returns
0 (no entry: block 0 is the map's), `flash_fs_write_FAT_sector()` false,
`fatfs_disk_write()` `RES_ERROR`, and USB a write error. The map's layout
is the same (30,716 entries; the last 116 stay 0). No reformat by itself:
the user reformats a drive of the old size with the menu's flash reset
(fire held on joystick 1 at power-on, then R), after a backup. Test:
`tests/test_flash_fs.c` builds `flash_fs.c` on a fake 16 MB flash, writes
every sector once and then random ones, reads the map back, and has the
old size's sectors refused; v0.2.22's code fails it (116 sectors in
another's slot).
