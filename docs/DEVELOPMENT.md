# A8PicoCart Fu 9000: development environment and tests

How to build the firmware and the menu ROM, run the tests, and flash a cart. What each
test checks, in detail: [../tests/README.md](../tests/README.md). Where the project stands:
[HANDOFF.md](HANDOFF.md). How the parts work and what the hardware taught:
[400-800-PORT.md](400-800-PORT.md). Every build's result: [TEST-LOG.md](TEST-LOG.md) (to v0.3.35: [history](history/TEST-LOG-to-2026-12-25.md)).

## What you need

| Tool | Version used | For |
|---|---|---|
| Linux, or Windows with WSL | Ubuntu (WSL 2) | building and the host tests |
| [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) with TinyUSB | 1.5.1 | the firmware |
| CMake | 3.29.6 (3.13 or later) | the firmware |
| [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (`arm-none-eabi`) | 12.3.Rel1 | the firmware, and the Game Boy's, the 2600's and the Master System's cores in `run_tests.sh` |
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

**The menu ROM is not built by `build.sh`.** The Atari side (the menu, the
disk trap, the players of videos and of the consoles' games) is 6502 assembly in
`source/Atari Boot ROM/`; the firmware includes it as `rom.h`, `nplayer.h`,
`cplayer.h` (the videos' and the music's in it) and `a5player.h` (the 5200's and the 7800's). After any change to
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

**The version** is set in one place, `source/Atari Boot ROM/version.inc`. The cart draws it into the menu's
banner (top left: `banner.c`; seven characters fit its box, so of a test build's `v0.4.2.12` the end isn't seen), and
`build.sh` also writes the UF2 as `build/a8_pico_cart-VERSION.uf2`; a release
in `firmware/` takes that name. A test build is one up in the last number; a
release is a plain version of the user's choosing (v0.2.2, v0.3, v0.4, v0.4.1, v0.4.2, v0.5), pushed
only on the user's explicit OK after a test. Every build that was flashed is kept outside
git with its ELF and map, named by version and md5.

## Tests

Run all of these before a build goes on hardware. None of them can prove
bus timing on a real machine (Altirra has no bus timing, and rp2040js isn't
cycle-exact): changes to the bus loops or the reset path are tested on real
hardware. A test must check the behaviour, not just
that the commands ran, and each suite has controls that must fail.

| Suite | Runs on | What it checks |
|---|---|---|
| `tests/run_tests.sh` | Linux/WSL: gcc, Python 3, `arm-none-eabi-gcc` and `node` (on `PATH`, or in `~/opt/arm-gnu/bin`, `~/.local/bin`) | host unit tests of the firmware's portable parts: bus timing maths, the USB drive's flash layer (`test_flash_fs`, and through power cuts `test_power_cut`), the ATR/SIO commands and drive list, the disk templates, BASIC image, menu names, Remember's record, the flash verdict, the video decoder and player (with a 6502 simulation), cartridges and the type list (`test_bigcart`), bank 3, the print files and the reader, ATX and tapes, the drive list with its controls, the music player's session, the saves and the log, the consoles' cores and sessions (with the Game Boy's and the 2600's two rows below). `SLED_TESTS=1` adds the reset sled's 8000-case test. A game of the user's it isn't given is a `SKIP` line |
| `tests/check_private.py` | Python | no personal paths (home folders, network shares) or e-mail addresses in the tracked files; run by `run_tests.sh`, which skips it where git can't list the checkout's files (a Windows worktree under WSL): run `python tests/check_private.py .` with the Windows git then |
| `tests/engine_identity.py` | Linux/WSL | 36 functions with timing (every bus loop, the engine, the video's and the 5200's; the list is in the script) are the same instructions as in the previous build |
| `tests/critical_path.py` | Linux/WSL | the 19 bus loops among them: the worst count of cycles from the bus sample to the byte on D0-D7, none more than in the previous build |
| `tests/stack_room.sh` | Linux/WSL | core 0's deepest call path stays above core 1's stack, core 1's in its own |
| `tests/ram_only.sh` | Linux/WSL | code that runs with the flash off calls and reads no flash |
| `tests/sim/run_all.sh` | Node 18+ | the real UF2 in rp2040js against simulated XL/XE and 400/800 buses, and on USB; controls that must fail |
| `tests/sim/video_run.sh` | Linux/WSL, Node | the real UF2 playing videos, tunes and the consoles' games on a simulated Atari, every line, colour and sound compared with the core on the PC; `CONTROLS=1` for the controls |
| `tests/bench.py` | Python, ssh | the suites on other machines ([below](#the-bench)) |
| `tests/test_cvideo.c`, `tests/test_cplayer.py` | Linux/WSL, gcc; Python | what the Game Boy and the 2600 share: the display lists and the scan lines' records, every byte; the 6502 player, every write by value and cycle, on NTSC and PAL |
| `tests/gb/run_gb.sh`, `tests/vcs/run_vcs.sh` | Linux/WSL, gcc, the Arm tools, Node | the Game Boy's and the 2600's cores on the PC and as Cortex-M0+ code: made-up games pixel by pixel, the files to refuse, and the speed gate |
| `tests/sms/run_zex.sh`, `tests/sms/run_sms.sh` | the same | the Master System's Z80 by zexdoc and zexall, and its core: the NES's hooks held to their contract, made-up games by their hashes, the speed gate |
| `tests/music/run_{trk,mos,gbs,ay,spc,mp3}.sh` | Linux/WSL, gcc, the Arm tools, Node | the music player's cores against each format's reference player, and their time on the simulated Pico |
| `tests/altirra/run_all.py` | Windows, Altirra 4.40 | the menu and the disk trap's 6502 code with the real OS ROMs and a model of the cart |
| `tests/margin/` | the user's Pico on USB, nothing plugged in; Windows, PowerShell | how far the Pico is from failing at the cart's clock, voltage and flash speed: a program for its RAM only (nothing written to flash), a step at a time from `run.ps1`; how to read it: [measurements/2026-12-24-margin.txt](measurements/2026-12-24-margin.txt) |
| `tests/margin/build.sh`, `games.py`, `run.ps1` | the same Pico | **the Master System, Game Boy and 2600 players themselves on the real Pico**, from its RAM: the user's games where they are in the cart's flash, D0-D7 switching, 600 frames of made-up presses, pictures and sound against the PC's checksums, a frame's time. Before a build with a changed player goes out |
| `tests/altirra/survey.py --atrs DIR` | Windows, Altirra | a folder of disk images through the trap and from a plain drive |
| `python -m unittest discover -s tools/a8video/tests` | Python | the video converter, `mksample.py` included |
| `python tests/altirra/formats.py --rom ... --images DIR` | Windows, Altirra | real ATX images through the trap against Altirra's own 810 (the made-up one runs in `run_all.py`); tapes never run in Altirra: `tests/test_tape.c` |

**Test media to try on the real machines** (made by scripts, never in
git):

| Tool | Makes |
|---|---|
| `python tests/mkbigtest.py [--out DIR] [--rand]` (MADS) | `BIGTEST<type>.CAR`, bank-walking test cartridges for every big cart type, and with `--rand` `BIGRAND<type>.CAR`, random-access tests that run code from the banks: [../tests/README.md](../tests/README.md#test-cartridges-over-128k-mkbigtestpy), "Test cartridges over 128K" |
| `python tests/mkdisktest.py DIR --count N` (MADS) | `DTnn-01.ATR` ...: a set of N quick test disks for the drive list, each showing which disk each drive has |
| `python tests/mkatx.py OUT.atx`, `python tests/mkcas.py OUT.cas` | a made-up protected ATX and a made-up tape (no program of anyone's), used by the tests |

**Tools** beside the firmware: `tools/mkrom.py` (the menu ROM and `rom.h`,
above), `tools/mkbanner.py` (the menu's banner and `banner.h`, above), `tools/a8video`
(the video converter; `convert.ps1`,
`convert.sh` and `convert.bat` set up a Python environment on first
use; `mksample.py` makes an optional demo clip), `tools/sndh2vgz` (Atari ST tunes to `.vgz`, on a PC). The firmware's generated tables:
`tools/mka52tab.py` (the 5200's), `tools/mkfmtab.py` (the Mega Drive's sound chip), `tools/mkplayers.py` (the Atari trackers' 6502 players),
`tools/mkart.py` (the music's pictures); each has `--check` or says how to compare. The manual's: `tools/mkmanual.py` (the PDF from `docs/manual/`;
Edge or Chrome prints it), `tools/mkmenupics.py` (a release's version into the menu pictures), `tools/mkshots.sh`, then `tools/mkshots.py` (the console menu, the Game Boy's
brightness and the music player, drawn by the firmware's own code).

The Altirra tests need your own OS ROM dumps in `tests/altirra/roms/` (see
its README for the CRCs) and environment variables:

    ALTIRRA=C:\path\to\Altirra64.exe MADS=C:\path\to\mads.exe \
        python tests/altirra/run_all.py --rom build/rom/A8PicoCart.rom --osdir tests/altirra/roms --out <new folder>

Start every Altirra run in a new `--out` folder (old flag files end runs at
once). `tests/sim/run_all.sh` compares with an upstream build in
`build/baseline/` for its controls.

### The gates before a build goes on the cart

All of them, on the UF2 that will be flashed, built in a clean tree (`git archive`) with a build
folder of its own. For a change of documents only: `check_private.py`.

1. `./build.sh`. After a change to the
   6502 side: `tools/mkrom.py --check`, `tools/mkbanner.py --check`.
2. `python3 tests/engine_identity.py PREVIOUS.elf NEW.elf`: every name `same`, or the change
   is one that was meant (the 36 names are in the script). Then `python3 tests/critical_path.py PREVIOUS.dis NEW.dis`
   (`arm-none-eabi-objdump -d --no-show-raw-insn` of each ELF): no loop `SLOW`, none `NONE` (not found in NEW: not measured); a new loop's count goes into [TEST-LOG.md](TEST-LOG.md).
3. `tests/ram_only.sh`, `tests/stack_room.sh`, `tests/check_private.py`.
4. `tests/run_tests.sh`, `tests/gb/run_gb.sh`, `tests/vcs/run_vcs.sh`,
   `tests/sms/run_zex.sh` and `tests/sms/run_sms.sh`, with the user's games by
   environment variable, read from their own folder (each one missing is a `SKIP` line; read them):

   | Variable | Game |
   |---|---|
   | `NES_ROM`, `NES_ROM2` | a 32K or smaller one: Pac-Man, Galaga |
   | `NES_ROM3` = `NES_SMBDH` | Super Mario Bros / Duck Hunt (mapper 66) |
   | `NES_ROM4` = `NES_TETRIS` | Tetris (MMC1) |
   | `NES_ROM5` = `NES_SMB3` | Super Mario Bros 3 (MMC3) |
   | `NES_CONTRA` | Contra (mapper 2) |
   | `GB_ROM`, `A26_ROM` | a game each for `video_run.sh` |
   | `GB_DIR`, `A26_DIR` | folders for `run_gb.sh`, `run_vcs.sh` |
   | `SMS_ROM`, `SMS_DIR` | a Master System game; a folder of them, zipped or not (`run_sms.sh`; `SMS_ROM` for `video_run.sh` too) |
   | `ZEX` | not a game: the folder `roms` of superzazu's z80, for `run_zex.sh` |

5. The bench, one suite after the other: `sim`, `altirra`, `video`. `altirra` only when the 6502 side, the disk code or
   the picture changed (the user, 2026-12-24): the players run on the Pico alone, and Altirra doesn't run them. `video`'s list:
   `CONTROLS=1 LIST=runs.txt tests/sim/video_run.sh 30 NEW.uf2`. It needs the two OS ROMs in
   `tests/altirra/roms/`: a new tree hasn't got them (only its README). Run it by `bash -lc`: node is on the login shell's PATH.
6. The UF2's md5 and the results in [TEST-LOG.md](TEST-LOG.md), then the user's yes, then the flash.
7. On the Atari: what changed, and what failed before. For a console's game: no `underruns` in its line of
   `/CART.LOG` after two minutes.

v0.4.2.12's counts, all as expected: `video` 105 runs, `sim` 534, `altirra` 212 cases.

### The bench

`python tests/bench.py SUITE --hosts FILE` spreads a suite over the user's other machines by ssh and
prints a line a job; an unexpected result comes with its output. The setup and the hosts file:
[tests/README.md](../tests/README.md#the-bench-benchpy).

- **Every suite that can runs there, on every host**; single runs stay on the PC. The Windows host
  (hal9000) has the fastest thread and is the only one with Altirra: it stands first in the hosts
  file, since a `video` run is one thread for minutes.
- **The machines are shared by every session on the PC, through one line**, first come first served:
  `~/.atari-bench/dispatch.py` (its head has the options; `show` lists the runs and the line).
  `bench.py` stands in it by itself; anything else heavy is started with its `run`. Only the user lets
  one in first.
- Suites: `sim`, `altirra`, `video`, `cores` (a core's speed gate on a folder of games), `ghdl` (the
  video player on the MiSTer fault core).

## NES games

How to play them: [manual/Console-Games.md](manual/Console-Games.md).
`FW` = `source/Pico VSCode Project/a8_pico_cart`.

- **Where:** `FW/nes/infones/`, upstream's InfoNES files pinned at
  pico-infonesPlus 9be9fbf (`UPSTREAM.md`: the files, every local edit
  numbered, the licences); `FW/nes/nes_port.cpp` (InfoNES's platform
  calls), `FW/nes/nes_mapper0.cpp` (the mapper table: one init, whatever the
  board: `nes_video.c`'s `nes_types` has them, a row a mapper), `FW/nes/shim/` (three headers upstream's submodules supply);
  `FW/nes_video.c`/`.h` (pure C: the views over flash, the boards, grey,
  the packer, the sound level, the iNES check, the timing text),
  `FW/session.c`/`.h` (the session on core 0, all the consoles'), `FW/vpad.c`/`.h` (the
  virtual pad), `FW/arena.h` (the NES row of
  `cart_ram`), `source/Atari Boot ROM/nplayer.asm` (the 6502 player;
  `tools/mkrom.py` writes `FW/nplayer.h`).
- **Upstream's changes** are taken by hand: `UPSTREAM.md` names the pinned
  commit and every local edit (`git diff <import>.. -- nes/infones` shows
  them); a refresh is the listed files from the newer commit, the edits
  made again, the commit line changed, then the gate below.
- **The identity check** (the consoles must leave the cart's timed code as
  it is): `python3 tests/engine_identity.py REF.elf NEW.elf`, `REF` the
  previous build (its ELF is kept with its UF2): every name `same`.
- **Tests:** `tests/run_tests.sh` runs `test_nes`, `test_vpad`,
  `tests/nes/test_rmw.cpp`, `tests/nes/test_irq.cpp` and vsim's NES cases (`source=nes`); with
  `NES_ROM` (and `NES_CONTRA`, `NES_SMBDH`, `NES_TETRIS`, `NES_SMB3`, each taken only by
  its size and CRC-32) also `tests/nes/run_nes_host.sh`, the emulator on
  the PC with pictures as PGM. `tests/sim/video_run.sh` with `NES_ROM` to
  `NES_ROM5` runs the real UF2 in rp2040js with every pin watched (lines
  `{13-20, 26, 27}`); the bench is `tests/bench.py`. Games come from the
  user's own folder, never the repository (`check_private.py` fails on a
  tracked `.nes`).
- **The gate:** [as for every build](#the-gates-before-a-build-goes-on-the-cart).
- **The flash stays at the menu's 62.5 MHz in every session**: at 125 it stopped answering in the middle of a game on the
  user's 800.
- **The plans and the record:** `superpowers/plans/2026-12-19-nes-grey-first-build.md`,
  `superpowers/plans/2026-12-21-ram-then-nes-cartridges.md` (a done note on
  each task), their designs in `superpowers/specs/`, the hand-off
  [SESSION-2026-12-21-NES.md](history/SESSION-2026-12-21-NES.md), every build's
  result in [the test log to 2026-12-25](history/TEST-LOG-to-2026-12-25.md) (the `v0.0.x` rows: A8PicoNES's,
  merged in v0.3.22).

## Game Boy and Atari 2600 games

How to play them: [manual/Console-Games.md](manual/Console-Games.md). Why each thing is as it is, with
the measurements: [the design](superpowers/specs/2026-12-23-gb-2600-design.md);
the tasks: [the plan](superpowers/plans/2026-12-23-gb-2600.md). On the user's 800
and 800XL: 0 underruns, a frame 3.2 ms on average (Game Boy) and 7.1 (2600), of 16.6.

- **The way a frame goes:** core 0 runs the console and draws into
  ANTIC mode E rows, 40 bytes each, four colours a line; `cvideo.c` makes the
  8-byte record of every scan line (its colours and sound levels) and the
  display list; core 1 serves both with the video player's engine, which
  isn't edited; `cplayer.asm` on the 6502 writes six registers a line. One
  console frame a field, one field ahead. A game is read in place from the
  flash, sector by sector through a list.
- **Saves:** `FW/save.c`/`.h`, `NAME.SAV` ([the design](superpowers/specs/2026-12-28-game-saves-design.md)), written in a session too (the menu's Save prefs: nothing core 1 uses may be in flash, `tests/ram_only.sh`); the 2600's and 7800's memory
  card: `FW/savekey.c`/`.h`; the settings menu (`M`): `FW/osd.c`/`.h` ([the design](superpowers/specs/2026-12-29-console-menu-design.md)); **the log:** `FW/runlog.c`/`.h`, `/CART.LOG` ([the design](superpowers/specs/2026-12-28-short-log-design.md)).
- **Where:** `FW/session.c`/`.h` (the session of all the consoles: open,
  the field loop, pause, `ESC`), `FW/cvideo.c`/`.h` (what the
  two share, and what a core gives and gets: `cv_row`, `cv_frame`, `cv.key`),
  `FW/gb/` (`peanut_gb.h`, `gb_apu.c`, and `gb_core.c`, the glue with the
  made-up lines), `FW/vcs/` (`vcs_core.cpp`), `source/Atari Boot ROM/cplayer.asm`
  (assembled twice by `tools/mkrom.py` into `FW/cplayer.h`: `GP_` the Game
  Boy's, `AP_` the 2600's), `FW/vpad.c` (`vpad_gb`), `FW/arena.h` (the
  `AR_CV_` rows).
- **RAM:** a core's code runs from RAM, with its constants if they fit. All the consoles' and the music's cores
  lie at one address (`memmap_custom.ld`: `.ov_nes`, `.ov_gb`, `.ov_vcs`, `.ov_sms`, `.ov_a52`, `.ov_a78`, `.ov_trk` and on), and `game_open` copies in the one it starts
  (`ov_load`). The biggest is the 7800's, 36,416 bytes: 40 are left.
- **Tests** (Linux/WSL; [tests/README.md](../tests/README.md), "The Game
  Boy's and the 2600's cores"):

      tests/gb/run_gb.sh                    # all of the Game Boy's; "gate": the speed gate alone
      tests/vcs/run_vcs.sh                  # all of the 2600's; "host": without the speed gate
      python3 tests/test_cplayer.py
      tests/cores/run.sh gb host GAME.gb 600 OUT    # any game: its last picture and all its sound in OUT

  Games of your own by their folder, read only: `GB_DIR`, `A26_DIR`. The free
  Game Boy tests are looked for in `.superpowers/roms/gb` (git-ignored);
  without either the scripts say `SKIP`.
- **Which file is which** (`load_file`, `atari_cart.c`): a known header wins over the name (CAR:
  `bigcart_header`; the consoles': `game_magic`). Without one, a `.bin` or `.rom` of a 2600
  cartridge's size has `Atari 2600` in its type list, on top if no Atari type's start block is in the
  file (`bigcart_first`). RETURN on it plays, as on an `.a26`: the core finds the board by itself, no
  second list.
- **The speed gate:** the core's own code in rp2040js at 250 MHz with the
  flash cache as measured on the board, each frame's time and 10% more:
  no late field, 15.0 ms or less on average. Every game of a folder on the
  bench: `tests/bench.py cores`.
- **Whose code:** `FW/gb/UPSTREAM.md`, `FW/vcs/UPSTREAM.md` (every project with
  its repository and commit, what was taken, what was changed), the licences
  beside them, and [NOTICE](../NOTICE).

## Master System games

Since v0.3.29. How to play them: [manual/Console-Games.md](manual/Console-Games.md). Why each thing is as it is, with the measurements:
[the design](superpowers/specs/2026-12-23-sms-design.md); the tasks: [the plan](superpowers/plans/2026-12-23-sms.md).

- **The way a frame goes:** the NES's. The core gives `nes_line` a line of 256 greys, `nes_sound` a level a line and
  `nes_frame` the end of a frame, and gets the pads from it; HIP, the four buffers, `session.h`, `nplayer.asm` and
  `vpad.c` are the NES's, unchanged. Every second frame is drawn, strictly; sprites are looked at in all of them, since
  games read overflow and collision.
- **Where:** `FW/sms/`: `sms_core.c` (memory, mappers, ports, VDP, PSG, `sms_open`, `sms_main`), `sms_z80.c`, `sms.h`
  (the state and the interface, all of it). In `FW/session.c` the NES's branch of `game_open` serves both.
- **Which file is which:** `.sms`, or `TMR SEGA` at `$7FF0` under another name (`game_magic`). `sms_open` finds the mapper;
  it refuses only a size that is no multiple of 8K.
- **RAM:** the core and its tables are the set `.ov_sms` (30,576 bytes), in the games' slot with `.ov_nes`, `.ov_gb` and
  `.ov_vcs`. Sets of one slot may not call each other, so what the NES's core and this one both call, `nes_line`,
  `nes_pack`, `nes_sound` and `nes_level`, is a set in front of it, `.ov_hip` (872 bytes), loaded for either. The
  state lies in the NES's heap, the cartridge's 16K of RAM behind the sector list (`FW/arena.h`).
- **Tests** (Linux/WSL; [tests/README.md](../tests/README.md#the-master-systems-core-smsrun_smssh)):

      tests/sms/run_zex.sh                            # the Z80; ZEX=FOLDER: zexdoc and zexall too
      tests/sms/run_sms.sh                            # the core: made-up games on the PC and the simulated Pico
      SMS_DIR=FOLDER tests/sms/run_sms.sh 2400 OUT    # ... and every game of a folder, contact sheets in OUT
      tests/sms/run_sms.sh arm GAME.SMS 600           # the speed gate alone, a game's or a folder's

- **The speed gate** is the Game Boy's. MEASURED on the simulated Pico, 24 games, 600 frames each: a mean of 4.45 to 5.87 ms
  a field, the slowest 11.71, none late. INFERRED for the 800, whose core 1 takes its share of the RAM: 5.0 to 6.5, and
  12.8.
- **Whose code:** `FW/sms/UPSTREAM.md`, and [NOTICE](../NOTICE), section 5.

## Atari 5200 games

Since v0.4.2. How to play them: [manual/Console-Games.md](manual/Console-Games.md#atari-5200-cartridges). Why each thing is as it is, with
the measurements: [the design](superpowers/specs/2026-12-26-atari5200-design.md).

- **The way a field goes:** the Pico runs the game's 6502 (`FW/a5200/`) and writes down each write to ANTIC, GTIA and POKEY with its cycle. That is the
  stream, 6502 code at `$BE00`, `$BF00`: `source/Atari Boot ROM/a5player.asm` runs it, so the Atari's 6502 does each write at the game's cycle; ANTIC
  fetches from the window at `$8000-$BBFF` what it fetched in the game. Core 1 serves both in `emulate_a52` (`FW/cart_engines.h`). No picture is converted.
- **Where:** `a5200/` has the core, the opening (`a52_open.c`: sizes, CAR types, `/5200-ROM`), the controllers and the BIOS (`a52_bios.h`); the set
  `.f52_ram` and `.a52_ram` (110,604 bytes) in the arena; its branch in `FW/session.c`. `tools/mka52tab.py` makes the tables.
- **Which file is which:** `.a52`, or a CAR header of type 4, 6, 7, 16, 19 or 20 under any name (`game_magic`).
- **Tests:** `tests/test_a52.c`, a made-up game, in `run_tests.sh`. The 71 games against atari800, the whole cart in the simulator and Altirra with the
  recorded stream are the study's, outside git: [the hand-off](HANDOFF.md) says where.

## Atari 7800 games

Since v0.4.2.8. How to play them: [manual/Console-Games.md](manual/Console-Games.md#atari-7800-cartridges). Why each thing is as it is, with
the measurements: [the design](superpowers/specs/2026-12-28-atari7800-design.md). Whose code: `FW/a7800/UPSTREAM.md`, and [NOTICE](../NOTICE), section 13.

- **The way a field goes:** as the 5200's, in the same stream and window (`FW/a5200/fields52.c`, `session52.h`, `emulate_a52`). But MARIA isn't the Atari's chip: `a78.c` makes
  each of its lines as 160 cells, and `a78_pic.c` plans the Atari's line from it: 40 bytes for ANTIC, four players, and the writes that change colours and
  places inside the line, each with its cycle. The planner's cycles are measured in Altirra: a colour written in cycle c shows from pixel 2c - 47 on, a place and a size from 2c - 43 on.
- **Where:** `a7800/` has the machine, the planner and the opening (`a78_open.c`: header, boards, headers known to be wrong by CRC); the sets `.f52_ram` and `.a78_ram` in the arena. The game
  is read in place from the flash, 128 bytes a page.
- **Time:** a field has 16.7 ms; the 58 games take 11 in the mean, Fatal Run 39 at its worst. `late()` leaves the picture of a field out when a whole field is lost.
- **Tests:** `tests/test_a78.c`, a made-up game and two lines for the planner, in `run_tests.sh`. The 58 games against Pi7800, their pictures on a model of the Atari, the time on a simulated M0+,
  the whole cart in the simulator and Altirra with the recorded stream are the study's, outside git: [the hand-off](HANDOFF.md) says where.

## The music player

Since v0.4.1. How to use it: [manual/Music.md](manual/Music.md). Why each thing is as it is, with the measurements:
[the design](superpowers/specs/2026-12-25-music-player-design.md).

- **The way a field goes:** `FW/music.c` (the session, in flash) lets the file's core make the outputs (`x_play`), turns them
  into POKEY's 60 levels, lets `FW/vis.c` draw the picture (`mu.rows` lines of it, a kind of line each: 16 brightnesses, 15 hues or text), writes the panel, and gives both to core 1 through the consoles' `cv_frame`.
  8.6 ms a field on NTSC, 10.8 on PAL. `FW/music.h` has the interface, all of it.
- **The cores**, one overlay set each in the games' slot, each with its `UPSTREAM.md`: `trk/` (MOD, MED, S3M, XM, IT; AHX, HVL),
  `mos/` (SID, SAP and the Atari trackers, NSF), `gbs/`, `vgm/` (VGM, VGZ), `ay/` (YM, VTX, PT3, AY), `spc/`, `mp3/`.
- **The controls** are `mus_main`'s, the keys its own (`cv.own`: the session takes neither `ESC` nor `P`). Seeking is `mu.skip`: a core lets its outputs pass and leaves out what only makes sound; one that doesn't look
  at it seeks right, only slower. The filters are one kind (`svf_run`), between the outputs and the levels; all off, they aren't run.
- **A new picture:** a function, its place in `vis.c`'s enum, its name and its `case`; `test_vis` holds it to its lines, its room and three flashes a second. **The sixth is a surprise: don't say in a document what it is.**
- **A new kind of file:** a row in `mus_ext`, and for a new core `x_open`, `x_song`, `x_play` and its `case` in `core_open` and `CORE`.
- **Tests** (Linux/WSL; [tests/README.md](../tests/README.md)): `tests/test_music.c` (the session) and a script a core,
  `tests/music/run_{trk,mos,gbs,ay,spc,mp3}.sh`: against each format's reference player, and the time a field on the simulated Pico.

## Flash and diagnose

- **Flash:** hold BOOTSEL while plugging the Pico into USB (or, with the cart
  on USB, eject its drive and send `B` over its USB serial port; on Windows
  `firmware\flash.ps1 FILE.uf2` does all of it). Copy the
  UF2 to the `RPI-RP2` drive; the cart comes back as the `A8-PICOCART`
  drive. Eject it before unplugging: the drive's sector map is written by
  a 250 ms alarm after the last write (`msc_disk.c`), so a cart pulled out
  right after a copy can lose what was copied.
- **USB serial** (any terminal, any baud rate): `?` prints the boot
  diagnostics and the flash chip's ID; `F` runs a flash read test at the menu's clock and at the cartridges'; `T` runs
  the flash byte test (below); `B` reboots into the bootloader (eject the
  drive first).
- **`T`, the flash byte test** (`flash_test.c`; 10 to 15
  seconds). It measures how one byte is read from flash at the
  menu's clock (250 MHz) with the flash divider 2, so at 125 MHz, faster than anything the cart does (a cartridge's flash runs at 107.1, the rest at 62.5), at RX sample
  delays 1 and 2: 4096 places in the drive's first 4 MB, each compared with
  its word read first at the USB setup, 256 rounds of 4096 reads a line
  (one round if the way reads wrong), each round with interrupts off. A
  line per way, with the wrong bytes and each read's time in clk_sys
  cycles: `a` today's read (an XIP `ldrb`, 32-bit SSI frames); `b` the
  same with 8-bit frames; `c` a direct 8-bit read from the SSI, its status
  polled, then with a fixed wait (the shortest wait in nops from which
  every byte is right, and a line with one more); from v0.2.28, before `b`:
  `d` an `ldrb` through the cached XIP window with the cache flushed (a
  miss: from flash) and `e` the same place read twice
  (the second a hit). The last lines say
  whether the SSI is back as before (`restored: ... (as before)`) and
  `flash byte test done`. **It can hang at step `b`**, with interrupts off:
  the line before it says so (`b next: if the cart stops answering here,
  the XIP waits for ever with 8-bit frames: unplug it`). Eject the drive
  first, as for `B`. In the USB simulation: `usb_sim.mjs cmd=T`
  ([../tests/README.md](../tests/README.md)).
- **On the Atari:** `?` in the menu (not shown on screen) shows the bus
  timing line and the bus scan's map; `?` twice the RAM probe's line, and K the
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

The firmware serves the Atari's images as they are, with three exceptions (the second changes no image: a byte of the cart's RAM):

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
- **Mr. Robot's sector 462** (v0.4.1; `atr400_read_page` in
  `atari_cart.c`). What: three bytes of the sector as it goes to the
  computer; the file stays as it is. Why: POKEY's KBCODE keeps the last
  key, and only another key changes it (finding 25). The game clears the
  OS's CH at its start ($3F9B), then polls KBCODE for ESC, its pause: an
  ESC from before the start froze its first level, the player missing.
  Now it polls CH ($3FCE: `LDA $02FC`), which it has cleared itself, and
  leaves the keyboard's IRQ on ($3FC4: $40 to IRQEN and POKMSK), so that
  the OS keeps CH. The program is coded on the disk by a running key,
  taken off by subtraction: a byte's change goes through as it is. Where:
  sector 462 with eight of its bytes as in this program, on every machine.
  Cost: one compare a sector. Test: Altirra, OS rev. B and XL, ESC
  pressed before the start: the game plays at once, ESC pauses it, another
  key goes on (without the three bytes it stands until a key); the bus
  simulation's `disktest` reads such a sector from its disk 10.

A new patch goes here too, with the same: what, why, where, its cost.

## The flash layer under the USB drive (`flash_fs.c`)

The USB drive and the cart's FatFs see a disk of 512-byte sectors;
upstream's `flash_fs.c` puts each in a slot of the flash. From 1 MB to the
16 MB end there are 3840 blocks of 4K: the first 15 hold the map (an 8-byte
header, then a 16-bit entry per sector, block << 3 | slot, 0 for none),
each of the others 8 slots. A write goes to an erased slot of the open
block (a block no map names, erased for it); when no block is free any more
to the sector's own slot, its block written anew. The layer knows nothing
of FAT, and FatFs and USB send no TRIM: a deleted file's sectors keep their
slots, so once every sector has been written, every slot is taken.

**A power cut** (the switch, the cart's button, the USB cable; design:
[2026-12-24-drive-power-cut-design.md](superpowers/specs/2026-12-24-drive-power-cut-design.md)):
up to v0.3.32 a block was erased and programmed again in place, and a cut in
between lost the map, or seven sectors of other files. Now a cut at any
flash step leaves a drive that mounts, every file not being written whole,
a sector being written the old one or the new one:

- `flash_replace(block, new4k)` is the only way a block that holds something
  is erased (the map's blocks at a sync; a data block when no block is free:
  a 4K buffer on the stack, which `stack_room.sh` counts). The new 4K go to a
  journal block, a record of 8 bytes commits them (the block's number with
  its complement above it, the 4K's CRC-32: half programmed or half struck
  it is no record), then the block is erased and programmed and the record
  struck out (zeros). 34 pages and a 4K erase. First it looks at the journal
  block: one that isn't all $FF (from a cut, or from another program that was
  in the flash) is passed over, its record with it.
- The journal is below Remember's sectors: 16 blocks at `0x0E0000`, erased
  together (64K) every 16th use, and 512 records at `0x0F0000`, erased when
  they are used up. `memmap_custom.ld` asserts that the firmware ends below.
- `flash_fs_mount` looks there first: a last record not struck out, its
  halves and its CRC right, is carried out again.
- A new drive or the flash reset (`create_fatfs_disk`): the header goes first,
  with the map's block 0 (`flash_fs_create`), and comes last, when the volume
  is finished (`flash_fs_created`): a cut in between leaves no header, and the
  next USB start formats.
- A sector's old slot is free only when the map that names the new one is in
  flash: `flash_fs_sync` makes `used_bitmap` again from the map. It writes the
  map's last block first, block 0 (the FATs, the root folder) at the end.
- One journal: a sync must not land in the middle of a write. The PC's sync
  is an alarm's (250 ms after its last sector), cancelled before each write
  and at the eject, which syncs before it answers.
- `fatfs_disk_write` leaves a sector alone whose bytes are there already.

The drive's layout is what it was: older firmware reads it, and the other way
round. `tests/test_power_cut.c` cuts the power at every flash step of a disk
sector, a file, a 32 KB copy, a print, a log line and the flash reset, on a
fresh drive and on one whose slots were all used, at every step of the mount's
own repair, in the middle of each record, and 40,000 times at random in the
middle of a step.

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
