# Tests

None of these need an Atari. This page says what each suite checks, and how it is told apart from one that only ran:
its controls, runs that must fail. **How to run them all, and which must pass before a build goes on the
cart: [../docs/DEVELOPMENT.md](../docs/DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart).**

Build first: `./build.sh` (Linux/WSL, Pico SDK 1.5.1) puts `build/a8_pico_cart.uf2` and its
`.elf.map` in `build/`.

| Suite | Section |
|---|---|
| Unit tests on the PC | [run_tests.sh](#unit-tests-run_testssh) |
| The real UF2 on simulated buses, and on USB | [sim](#bus-simulation-simrun_allsh), [USB](#on-usb-simusb_simmjs-in-simrun_allsh) |
| The 6502's side in Altirra | [altirra](#the-atr-mode-in-altirra-altirrarun_allpy) |
| Videos, tunes and the consoles' games on a simulated Atari | [vsim](#the-video-player-on-a-simulated-atari-videovsimc), [the real UF2](#the-video-player-on-the-real-firmware-simvideo_simmjs) |
| The Atari 5200's and 7800's sessions, the pads | [`test_a52.c`, `test_a78.c`, `test_vpad.c`](#the-atari-5200s-and-7800s-sessions-the-pads) |
| The Game Boy's and the 2600's cores | [cores](#the-game-boys-and-the-2600s-cores-coresrunsh) |
| The NES's emulator on the PC | [nes](#the-ness-emulator-nesrun_nes_hostsh) |
| The Master System's core and its Z80 | [sms](#the-master-systems-core-smsrun_smssh) |
| The music's session, its pictures and its cores | [music](#the-musics-cores-musicrun_sh) |
| All of these on other machines | [the bench](#the-bench-benchpy) |
| The built code itself | [RAM only](#ram-only-check-ram_onlysh), [stack](#stack-room-stack_roomsh), [identity](#the-timed-code-against-the-carts-engine_identitypy), [timing](#static-timing-critical_pathpy) |
| Test cartridges and disks for the real machines | [big carts](#test-cartridges-over-128k-mkbigtestpy), [disks](#quick-test-disks-for-the-drive-list-mkdisktestpy) |

v0.4.2.12's counts, 0 unexpected in each: `sim` 534 runs (60 of them must fail), the bench's `video` list 105 runs,
`altirra` 213 cases.

One thing here is not a test of the build: `tests/margin/`, a program for the RAM of a real Pico on USB, shows how far
that Pico is from failing at the cart's clock, and plays the Master System's, Game Boy's and 2600's cores on it
([../docs/DEVELOPMENT.md](../docs/DEVELOPMENT.md)).

What changed in the tests from version to version up to v0.3.25, and the runs and results of then:
[docs/history/TESTS-README-to-2026-12-27.md](../docs/history/TESTS-README-to-2026-12-27.md).

## Unit tests: `run_tests.sh`

    tests/run_tests.sh      # Linux/WSL: gcc, python3; the Arm tools and node for the cores' runs on the simulated Pico

The firmware's own C files built for the PC, each with a test program. It ends at the first test that fails; what runs
side by side (the music's, the cores' and the NES's scripts) shows its output at the end. No image, game or clip of
anyone's is needed: the files are made up here. What needs one of the user's prints `SKIP` without it:

| Variable | What it adds |
|---|---|
| `SLED_TESTS=1` | `test_reset_sled`: slow, for a change to `reset_sled.c` or the menu ROM's `ResetSled` |
| `MUS_DIR` | the reference players and real tunes for [the music's cores](#the-musics-cores-musicrun_sh) |
| `NES_ROM`, `NES_CONTRA`, `NES_SMBDH`, `NES_TETRIS`, `NES_SMB3`, `NES_ARKANOID` | games for [the NES's emulator](#the-ness-emulator-nesrun_nes_hostsh); `NES_ROM` for `vsim source=nes` too |
| `GB_DIR`, `A26_DIR`, `SMS_ROM`, `SMS_DIR`, `ZEX` | games and exercisers for the other cores |
| `SMS_PADDLE` | a folder with the seven Master System games that take a paddle, by `sms/test_pdl.c`'s names |

The OS ROMs in `tests/altirra/roms` (`test_tape`) are left out where they aren't.

It also makes what the bus simulation reads: the flash images `tests/sim/flashfs*.img` and `tests/sim/reader-page.bin`
(not in git). Three of them, `flashfs-rand12.img`, `-rand30` and `-rand108`, need `BIGRAND12.CAR`, `BIGRAND30.CAR` and
`BIGRAND108.CAR` in `tests/sim`, made once with MADS:
`python tests/mkbigtest.py --rand --types 12,30,108 --out tests/sim`.

**The bus and the disks**

- **`test_bus_timing.c`** (`bus_timing.h`): the rule that tells PHI2 (XL/XE) from RASTIME (400/800) on cartridge pin S
  and picks the bus sample point.
- **`test_atr_sio.c`** (`atr_sio.c`, the drive behind the ATR mode, [docs/atr-400-800.md](../docs/atr-400-800.md)):
  every disk command on SD, ED, DD and 512-byte-sector images in memory; where a file's sectors are (ATR headers, XFD
  sizes, DD images with 256-byte boot sector slots in both layouts); the header's write-protect flag refusing writes and
  format; the PERCOM blocks, double-sided ones included.
- **`test_atr_tpl.c`** (`atr_tpl.c`, which makes the routine the SIO trap's work area gets for each command): the table
  in the real boot ROM (`rom.h`) is version 2 and right; stale or damaged ones are refused. Every routine runs in a
  small 6502 against a model of the data port, for 1-512 bytes at buffers on and across page edges: a read copies
  exactly the buffer, a misread byte is fetched again (three tries, then STATUS = `$8F`), a send delivers the bytes and
  then the sum `atr_sum6502()` has.
- **`test_atr_dev.c`** (`atr_dev.c`, the drive list and the printer):
  - which disk is which drive with 1-10 disks (D1:-D4:; D5: and up are nobody's), each with its geometry and write
    protection; D2: reads what D1: wrote when both have one disk;
  - SELECT held at a D1: command after one without it puts the list's next disk in D1:, once, through the whole list and
    round; held longer, other keys, other devices' commands and a single disk change nothing; D2:-D4: keep their disks
    in every check;
  - auto-flip (`atr_drives_search`, the clock passed in): a DOS 2 directory search that starts again flips, a found
    file, half a search, the VTOC or a write in between never; without a directory, a probe of up to 8 reads, a pause of
    1.5 s and the probe's first sector again; a read after a pause of a sector that is all zeros on D1:'s disk and isn't
    on another goes to the first disk with data there. Where a DOS 2 directory ends, and what isn't one. One flip at a
    read, none with one drive, the clock's wrap;
  - the printer: a `W` record's text (EOL to CR LF, padding, tab, inverse), the status block, refused commands; the
    print files' numbers and names (`/PRINTER/TEXTFILEnnnn.TXT`; the highest + 1; with 9999 there the lowest free one)
    and when a new file starts (the first record, or one 10 s or more after the last).
  - Controls (`atr_dev_controls.sh`): six wrong drive lists, each `atr_dev.c` with one line changed, must fail.
- **`test_prn_files.c`** (`prn_files.c`): the print files on a FAT volume in memory with the repo's own FatFs: the
  folder made, 0001 to 0003 with their text, gaps, other files, 9999, a file in the folder's place, a full volume;
  existing files untouched.
- **`test_atx.c`** (`atx.c`): ATX (VAPI) images on the made-up protected disk of `mkatx.py` (a sector twice on its
  track, a CRC error, a missing sector, one without data, a weak, a long and a deleted one). The turning disk, the clock
  passed in, against times worked out by hand: a sector just missed and just caught, the seek, the duplicates in turn,
  four tries at a bad sector, two turns for a missing one, weak bytes new at every read, the status bytes; writes and
  format refused; files cut short or full of rubbish; double and enhanced density.
- **`atx_replay.c`** gives `atx.c` the reads the Altirra test program made of that disk through the model of the cart
  (`atx_altirra.trace`): the same copy of every sector, the same status, no later than the model. That ties the model
  the 6502 side is tested with to the firmware's code. `altirra/formats.py` writes the trace: copy its `atxtest.trace`
  there when the model or the test program changes.
- **`test_cas.c`** (`cas.c`): tapes made in the test: SIO's checksum, part 1's NREC + 1 records and the next request
  getting part 2's first, records past `baud` and unknown chunks, a wrong checksum, short records and a program's own
  lengths up to 512, the tape's end, the refusals. `test_cas A.CAS ...` checks real ones against their own records.
- **`test_tape.c`**: the boot ROM's own tape code (`CasBoot`, the window's pieces, the copy routine `atr_tpl.c` makes)
  and the real OS ROMs (OS A, OS B, XL rev. 2) in a 6502 on the PC, a VBI a frame, the cart's side by `cas.c`. A tape in
  two parts: part 1 loaded over page 6, whose program reads `C:` to its end, then through SIOV a record of 40 bytes, one
  with a wrong sum, and past the end. Checked: status, stack, CRITIC, the motor, BOOT?, CASINI and VVBLKI; that CRITIC
  set by the program takes no record; that a key's IRQ under the VBI ends; that the VBI's second stage runs while
  records load; that C:'s open doesn't wait for a leader; that the program's own CDTMF3 is left alone; the record after
  part 1 against what the OS's own RBLOKV makes of it. Controls: no `TapeVbi`; it without its I test, its `sty CASFLG`,
  its `sty Critic`, its end of the leader's wait. A tape of yours: `test_tape ROMDIR -secs 60 TAPE.CAS`.

**The drive**

- **`test_flash_fs.c`** (`flash_fs.c`, the layer under the USB drive) on a fake 16 MB flash (an erase makes ones, a
  program only clears bits; a program onto bytes that aren't erased, past the end or misaligned is a fault). Every
  sector of the drive (`SECTOR_NUM`) written once, each followed by a rewrite of an older one, then 8 rounds of 4,096
  random rewrites, the map read back from flash: after each step every sector has a slot of its own and reads back what
  was last written. A drive of the old size (30,716 sectors, before v0.2.23): its 116 sectors past the slots are
  refused, changing nothing. A map torn by a power cut in older firmware: those sectors read as never written, and get
  slots when written.
- **`test_power_cut.c`** (about a minute on 8 processes): the power out at any flash step (`flash_fs.c`, `fatfs_disk.c`,
  FatFs; [the design](../docs/superpowers/specs/2026-12-24-drive-power-cut-design.md)). A mount, a disk's sector, a
  file, 32 KB from the PC, a print, a game's save and the flash reset, each whole once with its erases and pages
  recorded; then the flash with only the first k of them, for every k, mounted in a process of its own: every sector
  what it was at the last sync or a later write to it, the other files whole, the operation's own file old or new. The
  mount's repair is cut at each of its steps too, and each journal page half done. On a fresh drive, one whose slots
  were all used, one with few free. Then a soak of thousands of cuts in the middle of a step. `make FILE KIND` and
  `read FILE`: a drive written by one build's code, read by another's.
- **`test_save.c`** (`save.c`, a console game's `.SAV`) on a volume with every disk write counted: no file yet, saved,
  read back, only looked at (no write at all), one byte changed, no battery, a longer file's tail kept, a shorter file,
  names, a short name that is another save's too, a read-only file, a full drive (a new save leaves nothing, a shorter
  one stays as it was, a whole one is written); Save prefs, then the end of the game: written once, and again after a change.
- **`test_savekey.c`** (`savekey.c`), the memory card's chip by a console's side of its two lines: bytes and pages written and read, the address that goes
  on, a page's end, what isn't acknowledged, the card out.
- **`test_runlog.c`** (`runlog.c`, `/CART.LOG`): every way a run ends as its line (power on, the button, a fault, a
  stalled command, ESC with its fields and late ones, a tape's records; a line the menu's own fault leaves waiting for
  the next file); RAM without a whole record of the last run; an XL/XE's line; 100 of the longest paths, the file never
  over 4,096 bytes and the newest line always its last; a full drive and no drive.

**The menu**

- **`test_menu_names.c`** (`menu_names.c`): names in 36 characters (longer ones shortened in the middle, the extension
  kept; 31 after "Starting "), the whole name cut to the `$D5xx` window's room, the margin's place (`$D528`), the drive
  list behind `>` and `<` (disk images only, no duplicates, ten at most) and its tags: `D1:` to `D4:`, ` 5:` to ` 9:`,
  ` 0:`.
- **`test_banner.c`** (`banner.c`): the banner chunk by chunk as the menu copies it to RAM, the version drawn into its
  black box and nothing else changed; with `version.inc`'s version and with one too wide for the box (cut at its end).
- **`test_reader.c`** (`reader.c`, the text reader's rows): the line ends (LF, CR, CR LF, `$9B`, mixed), every byte's
  screen code in ASCII and ATASCII and how the kind is decided, UTF-8, tabs, the wrap; 24 made-up files row by row
  against a reference written apart from `reader.c`; lines and pages down to the end and back, thousands of moves at
  random with the page compared after each; files of 0 to 25 lines, the status row, the index's limit, read errors; a
  megabyte file opened with a few blocks read. `--page` writes `sim/reader-page.bin`.
- **`test_remember.c`** (`remember.c`, Remember's record in its two flash sectors): version 2 (2,836 bytes, ten paths)
  with every kind of item, and version 1 (1,300 bytes, four paths), which still reads and stays until something changes;
  what isn't a record (each single bit wrong, a write or an erase cut short at every byte, another version, length or
  kind); the newer of two through the number's wrap, the older if the newer is damaged; what is written when (the other
  sector, nothing for a state already there or with Remember off; after power lost at any byte the old state or the
  new); what the Pico starts with (`remember_start`, `printer_start`): the record's state, or after the cart's button
  nothing but the printer switch; the type picked from the type list (byte 15).
- **`test_basic_rom.c`** (`basic_rom.c`): which file in `/BASIC-ROM` is the 400/800's BASIC (`*.rom`, then `*.bin`, then
  `*.car` without its header), the README the firmware writes there, and AW_SHOW's bits (1 the image, 2 the switch).
- **`test_reset_sled.c`** (`SLED_TESTS=1`): what a 400/800 gets after the cart's reset button. The sled built from the
  real boot ROM runs in a small 6502 from every address a 6502 can come to it at, and must end at the OS's cold start
  with I set, NMIEN = 0, one write to `$D5DF` made from the stack page and no read of the cartridge after it. ROMs
  without the sled's code, or with vectors the OS wouldn't call, are refused.

**Cartridges and RAM**

- **`test_bigcart.c`** (`bigcart.h`): the cartridges, all served from flash by one engine (`bc800.S`) on both machines.
  - The types' table; the preflight's sums (one wrong bit changes the first, two bytes that changed places only the
    second); the layout in RAM (68,928 bytes, bank 3's RAM right after them).
  - **Every type's views** as `bc8_build` makes them, for a 400/800, one with bank 3's RAM and an XL/XE, from a file
    with and without a header whose sectors lie scattered: every state's bytes against a model of the cartridge written
    apart from the descriptions; a 0 at `$9FFC` patched on a 400/800 only. The control: a description with one rule
    changed must show as wrong bytes.
  - **A file by its bytes** (`test_pick`, `test_start`, `test_vcs`;
    [the design](../docs/superpowers/specs/2026-12-18-cart-type-pick-design.md)): the CAR header's rule on headers of
    every type; the guess for each size and by the start block; the groups (every `as` link proved, none missing); the
    types a headerless file of each size may be on a 400/800, with a right-slot cartridge, and on an XL/XE, and the
    menu's lines for them; the refusals; the names; the sizes that put `Atari 2600` on the list.
- **`test_bank3.c`** (`bank3.h`, bank 3 RAM's detection): the menu's RAM probe on machines with 16K, 24K, 32K and 48K, a
  bad card, and RAMSIZ disagreeing; the log of bus cycles as the Pico's pins would show it. Only the 32K machine gets
  "free" (a right-slot ROM the pins don't show too: the rule is that slot empty); a log that isn't whole, or a pattern
  seen in a read, never does. The diagnostics' line and key K's lines as text.
- **`test_flash_verdict.c`** (`flash_verdict.h`): the decision table of the flash read measurement that is gone from the
  firmware (USB serial `M`): the clock, the RX delay and the engine it chose from tables made by hand. Only this test
  uses the header now.

**Videos** (`video.c`, `inflate.c`; [the design](../docs/superpowers/specs/2026-11-29-video-player-design.md))

- **`test_inflate.c`**: the deflate decoder against zlib's own streams (`video/mkinflate.py`: every block type, level
  and strategy, matches 32K back, empty and one-byte inputs); every stream cut short (`INFLATE_ERR_INPUT`), a byte too
  little room (`INFLATE_ERR_OUTPUT`, nothing written past it), and streams made bit by bit with what zlib never makes.
- **`test_video.c`** on ten made-up clips (`video/mkclip.py`: two version 1 files, eight version 2 files; 15 to 30
  pictures a second, three with the sound packed, two in mode 2, hi-res grey), each with `STEM.expect`, the file's
  records, sound and pictures made without the `.A8V`:
  - the header's refusals, and clips cut or damaged at every kind of place, each with its error (`VID_ERR_READ`,
    `_DATA`, `_FORMAT`, `_VERSION`);
  - the sound: an 8-bit sample s as round(s x 60 / 255), packed samples bit by bit; the four voices for every level
    0-60; the fade in and out;
  - the pictures: each field's records for 262 and 312 lines, as they are and swapped, and in mode 2; the colours of a
    file on the other standard's machine (`colortab.h`: each table's rules, some of its output by hand, both windows and
    every COLBK as `video/vpos.h` maps the picture a pixel at a time). What colours the tables give is
    `tools/a8video/tests/test_colortab.py`'s to measure (numpy, OpenCV: not run here);
  - the rate: each clip on an NTSC and a PAL machine for 640 fields, nominal, 1% slow, 1% fast and changing at field
    300: every sample the one at the position `vpos.h` works out from the timer's stamps, the step within a last bit of
    the machine's real ratio; field times that aren't the machine's left out of the measure. `vpos.h` is the rule
    written a second time: a slip in either copy shows, a fault both share doesn't.
- **`video/vsim.c`**, the player on a simulated Atari, [below](#the-video-player-on-a-simulated-atari-videovsimc).
- **`tools/a8video/tests/test_a8v.py`**, **`test_a8vupgrade.py`**: the converter's file format, and a version 1 file
  rewritten as version 2 (the converter's other tests: [its README](../tools/a8video/README.md)).

**The tests' own tools:** `test_bench_ghdl.py`, `ghdl/test_check_video.py` and `test_engine_identity.py` check the
bench's `ghdl` plan, its checker and `engine_identity.py`'s verdicts on made-up text; `check_private.py` runs last.

The rest of `run_tests.sh` is in the consoles' and the music's sections below.

## Bus simulation: `sim/run_all.sh`

    tests/sim/run_all.sh [NEW.UF2] [UPSTREAM.UF2]
    node tests/sim/bus_sim.mjs UF2 xl|ras expect-pass|expect-fail MAP [OPTIONS]      # one run

Runs the real UF2 in [rp2040js](https://github.com/wokwi/rp2040js) (Wokwi's RP2040 emulator, MIT) and drives the
cartridge port like an Atari, in nanoseconds: PHI2 or RASTIME on pin S; address, S4/S5, CCTL and R/W garbage until 140
ns into PHI1; CPU write data from PHI2 + 100 ns. Each run checks that the cart drives the right byte from 70 ns before
PHI2 falls until 5 ns after, never drives the bus in other cycles, captures CCTL writes, and answers the menu's `$D5DF`
command handshake. A run's script starts once the menu loop has started (`cart_d5xx[0]` = `$11`, found through the map
file; without one, once RD5 goes high). Its report ends with the Pico's time simulated and how long that took.

Needs Node 18+ and nothing else: rp2040js (1.4.3 with a second core and this repo's fixes) and the RP2040 B1 boot ROM
are in `sim/vendor/rp2040js`. It needs the flash images and the page `run_tests.sh` makes; it looks for every one first
and stops with the names of the missing ones (exit 2). `BENCH_LIST=1` prints the runs instead of running them. An
upstream build at `build/baseline/a8_pico_cart.uf2` adds the upstream control (checked against upstream's own `rom.h`,
from git).

What it can't do: rp2040js isn't cycle-exact and models no analogue effects or flash timing; it can't write flash, so
the script stands in for the firmware's writes; and it knows only the bus timing you give it. A second core runs only
with `bigcart=`: elsewhere the script plays core 1's part, or runs core 1's loop alone.

**The menu and its commands**, on both buses:

- the menu loop with RASTIME low for 70, 100 and 130 ns, NTSC and PAL, a slow address, the 800's slower CCTL decode, a
  clock that starts late, settles, or never starts; with the unused blocks' clocks off (`gates`: one run, fails if none
  was switched off);
- power-up: RD5 high first thing in `main()` (`rd5by=`) and until the menu is served (`readyby=`), after a power-on by
  130 ms; also with no Atari clock (`readyonly`);
- **the reset sled:** after the cart's button on a 400/800, RD5 stays low until the sled is served, its bytes are read
  at `$A000-$BFFF` and `$D5xx`, other CCTL writes change nothing, and the menu follows within 20 bus cycles of the write
  to `$D5DF`. Every 400/800 run without `reset=por` starts that way; `sled` reads more of it, also at the timing
  margins, and `sled reset=por` must fail. An XL/XE gets the menu at once;
- `badcmd`: ACTIVATE_CART with nothing chosen is refused with a message, not the cart switched off; `badcmd=atr`: after
  a disk's OPEN_ITEM with no MOUNT_ATR_400;
- after a watchdog reboot (`reset=wd diag=fault|hang diagcmd=NN`) the menu's repeated command gets the reason as its
  error;
- `dirtest=N:NAME`: READ_CUR_DIR and GET_DIR_ENTRY against a real flash file system; `bannertest` (control:
  `bannertest=ctl`, one byte expected wrong): the banner chunk by chunk with the version drawn in;
- `drivetest`: names and drives: a name of 60 characters as listed, its rest (`$D528`) and whole (GET_LONG_NAME);
  ADD_DRIVE and REMOVE_DRIVE (a CAR, a duplicate and a missing entry refused); MOUNT_ATR_400 with two drives, one and
  none; the BASIC switch; the printer switch; X=Boot, which with the printer off and no BASIC image answers 0 on a
  400/800 (the cart goes off) and 3 on an XL/XE. `activate=on|off`: the firmware's own patch of the trap in ATR mode
  (`pprn` `$40` or `$FF`, `pdrv` 1);
- `searchtest` (control: `searchtest=ctl`): SEARCH's results in a folder: their long names, mounted and added to the
  drive list by the folder's path;
- `nestest`: [the consoles' games in the menu](#nestest), below.

**The bus timing scan** (`scan`): the cart finds its sample point with the menu echoing reads back; it must never drive
a RAM cycle. After RESET: [below](#the-bus-timing-scan-after-reset).

**Drives:**

- `rtest=tenwrite`: ten ADD_DRIVEs with Remember on, each written to flash as a version 2 record, an eleventh refused,
  the tags, all ten mounted, the tenth taken out. `rtest=ten`: a ten-disk record pending after a power-on, mounted,
  nothing written; after the cart's button it must fail. `v1`: records as the older firmware wrote them start what they
  started, are struck out by the button, and are replaced only when something changes (`rtest=oldrec`, which must fail
  without `v1`);
- `disktest` (`flashfs-m.img`): ten disks through core 0's own command path (`atr400_run`, `atr_dev.c`, `atr_sio.c`,
  FatFs), 22 passes as `mkdisktest.py`'s set reads them, SELECT held at every other: D1: goes through the ten, D2:-D4:
  keep disks 2-4. Control: `d2moves`. `diskwrite`: a sector written to D1: and read back, one map block through the
  drive's journal; the same bytes again program nothing;
- `tapetest` (`flashfs-f.img`): the firmware's own path to a tape: the refusals (an ATX, a tape with an `fsk ` chunk,
  one with no boot file), the window with the pieces in it, part 1 to LOAD and its `$88`, the program's reads, and
  VVBLKI's way out 5 s after the last record. Control: `tapetest=early`, after 4 s;
- `engine=emulate_atr400`: the ATR mode's bus loop (core 1's), white box, also at the timing margins: the boot ROM while
  visible and nothing while hidden, the `$D5xx` window (code `$00-$E7`, not writable; registers `$E8-$FF`), the data
  port, and `AW_GO` as core 0 gets it.

**The text reader:**

- `readertest page=sim/reader-page.bin` (`flashfs-t.img`): the menu lists the text file, and OPEN_ITEM answers 7 and
  leaves exactly the page `reader.c` gives on the PC at `$B400` of the menu's ROM, the rest of the ROM and the directory
  list as they were, the watchdog off and `diag_in_menu` clear. Control: another page;
- `engine=emulate_reader`: core 1's loop, white box, on both buses and at the margins: the menu's ROM and the page,
  `cart_d5xx`, the page's last byte counted as a frame and no other read, moves at `$D5E0` added up with their signs,
  the command that ends it, and the bus left alone after it. With `fn=reader_core1 wdcheck` core 1's whole routine: the
  watchdog off while it serves, armed after the `$D5DF` write. The loop alone arms nothing: that run is the control.

**Remember** (`rtest=NAME`, the names in `bus_sim.mjs`): a record is placed in the flash image before the firmware
starts.

- After a power-on REMEMBER (`$0A`) says "pending" once and RESUME (`$0B`) starts the item: a cartridge (its bytes at
  `$A000`), an XEX, a tape, the drive list, X=Boot; RD5 and the menu as early as without a record. A newer record cut
  short or an older valid one in the other sector loses; a file that is gone gives the message and the root folder.
- After a watchdog reboot nothing is pending, but Remember, BASIC and the drive list are back, and the menu opens in the
  item's folder.
- The cart's button forgets (`rtest=button`): Remember off, no BASIC, no drives, one record "off" written to the other
  sector once the menu asks, nothing if it was off already (`rtest=off`). Controls: what a watchdog reboot keeps must
  fail after the button, and the button's test after a watchdog reboot.
- `rtest=write`: each change goes to the other sector with the next number, an unchanged state nowhere.
  `rtest=pickwrite`: the type picked from the list is the record's byte 15 (control: `pickrec=0`).
- The printer switch (`rtest=printer want=on|off`, `prnrec`, `prnbutton`; `prnkeep=on|off|bad` is what RAM holds before
  the start): on after a power-on whatever RAM holds; after the button and a watchdog reboot as RAM kept it, on or the
  record's if RAM kept nothing whole. Two controls.

**Bank 3 RAM** ([the design](../docs/superpowers/specs/2026-11-29-bank3-design.md)):

- `ramprobe=48|48v|32|24|16|rom`: the menu's RAM probe as the 6502 runs it, on a machine with that much RAM (`48v`: the
  card's bytes are on the cart's pins; `rom`: a ROM in the 800's right slot). The verdict and the line must be that
  machine's (`want=` expects another's: a control), also after the scan. `nodummy` leaves out the reads before the
  writes (verdict "odd"), `hidew` and `hidew5` keep the writes off the cart's pins (not "free");
- `rightslot`: a right-slot cartridge ties RD4 to +5 V, which the cart reads once at its start: the verdict is "right",
  K is refused, and the cart never drives RD4. Without it such a ROM looks like an empty bank, and K on it is **the
  contention control**: the cart drives reads the ROM answers, and the run must fail;
- **the contention check:** in a read a RAM card answers and in every write at `$8000-$BFFF` the cart must not drive
  D0-D7 at any of three points of the cycle. `cardreads` puts such reads into a loop's script: the bank 3 loop must fail
  it;
- `engine=emulate_bank3:0`, `:1` (the XEX feed's), `emulate_atr400_b3`: the loops that serve bank 3, white box, at the
  timing margins and at the user's 800's (`td=148 delay=49|53|57`): reads give the model's RAM, writes are latched, a
  write is never driven, RD4 and RD5 stay high. The loops without bank 3 must fail the same scripts, and `nobasic` too;
- `b3launch=on|off|start`: end to end: scan, probe, K's command or the menu's start-up step, RETURN on an XEX, ACTIVATE.
  On a 32K machine with the switch on the cart is the RAM; with it off, on another machine, with a right-slot cartridge,
  at a sample point over 57 (`late=58`) or after a failed self-test (`selffail`; `selfgone`: it never comes back) it
  drives nothing there. Each BANK3 answer is checked whole. `koff`: K's off lasts through RESET; `b3rem=on|old|off|k`:
  Remember keeps it. Controls: `b3want=on`, `oldmark`.

**Cartridges** (`bigcart=TYPE`), the engine on both buses with rp2040js's real second core, started by the firmware's
own launch:

- The script scatters the file's flash sectors and puts a model of the flash interface in place of rp2040js's stub (an
  uncached read's time from `xip=`: the suite's runs have 11, 53 cycles a byte, the board's longest). Then READ_CUR_DIR,
  OPEN_ITEM (the preflight at the fast divider, answer 1), ACTIVATE, and the engine against `cartModel`, a model of the
  cartridge in JavaScript: the power-on view, the type's own switches, the cart off and on, 4K banks, Bounty Bob's bank
  reads, the `$9FFC` patch on a 400/800 only.
- The images: `flashfs-big.img` (types 30, 31, 32, 42, 61, 64, 75), `flashfs-4m.img` (63, Flash MegaCart 4 MB:
  OPEN_ITEM's answer within 2 s), `flashfs-fam.img` with `famfs` (every type up to 128K and the later larger ones),
  `flashfs-rand*.img`. Every payload byte is a function of its place.
- Checked in every run: the menu at 250 MHz, the preflight and the engine at 214.3 MHz and 1.15 V; both loops alone in
  their code, interrupts off, core 0 writing GPIO_OUT only, core 1 the pins' directions, RD4's and RD5's pad control,
  its SysTick and the buffer; core 0 never waiting for core 1's flash read; a write never driven; when core 1 takes each
  fall of pin S it saw (at most 26 cycles late on a 400/800, 40 on an XL/XE; 48 where it set its time without the fall);
  when D0-D7 are let go.
- The bus: `s5clean` (the selects follow the address), `settle=20` (the address lines change together), the address
  valid at 100 and 140 ns on an XL/XE, at 100, 140 and 180 ns on a 400/800 (`td=148 delay=53`, the user's 800); 260 ns
  on both must fail.
- `b3on`: bank 3's RAM under and beside the cartridge. `oscold`: the OS's cold start on the cartridge's side, cycle for
  cycle. `c1delay=US`: the second core that late. `ref4=r|w` (with `oscold b3on`): a cycle of ANTIC's at `$8000-$9FFF`
  before each cycle of the cold start's copy loop. `stay=8`: the buffer is a view's after 8 bus cycles instead of 2,048,
  so that its fill runs among the script's switches (types 12, 18, 30, 33, 54).
- `bcbad` (a wrong bit now and then at the fast divider): `Flash check failed`, and the menu goes on; the control
  `bcwant=run` must fail. `bcreuse`: the directory read again between OPEN_ITEM and ACTIVATE: nothing may start.
  `rightslot`: types that show `$8000-$9FFF` are refused on the 800 (`Cart needs right slot empty`).
- `bcrun=N bcimg=BIGRANDnn.CAR`: the cartridge's own program on the bus: a 6502 with every bus cycle as the chip makes
  it, 64K of RAM, ANTIC's fetches and refresh; each read against the image, until its pass count is N with its three
  error counts 0. The suite runs the first 60,000 cycles (`bcmax=`) of BIGRAND30, 12 and 108 on a 400/800 and of 30 on
  an XL/XE; a whole pass, 13.2 million cycles, takes a quarter of an hour, by hand.
- `bcimg=FILE` (with `bcidx=`, `bcfiles=`) runs a CAR of your own from an `fs=` image that has it.

**A file without a header** ([the design](../docs/superpowers/specs/2026-12-18-cart-type-pick-design.md)):

- a `.BIN` and a `.ROM` with a CAR header open at once as their type; `cart16`, `rom16`, `rom32`, `rom64`, `rom128` and
  others get answer 9 and the type list: the guess's group first (the first type whose start block the file has, else
  the size's), a group's lines together. `Atari 2600` is a line of every list up to 512K: the last one for a file with
  an Atari start block, the first for one without. ESC, another entry opened after it, Remember (`resume`, `pickrec=T`:
  restarted as the type picked, no list), a type refused by a right-slot cartridge;
- `pick=T` picks type T: 15 and 40 for a 16K, 53 for an 8K `.BIN`, 8 for a 64K. The refusals: 3K
  `Unsupported ROM size `, `CART` with a header that doesn't fit `CAR file is wrong size`;
- controls: `nolist` (opened at once expected), `pickmark` (no group marked), `pickcar` (the CAR numbers' order),
  `nostart` (the size's guess whatever the bytes), `bcas=T` (another type's model), `pickesc=ctl`, `pickrec=0`.

**An XEX from flash** (`bigcart=xex`, `flashfs-x.img`: 135,468 bytes): OPEN_ITEM's answer 2 and size, ACTIVATE, then the
pages as the loader reads them: every byte the file's, core 0's every load a cache hit, none while core 1's read-ahead
(`xex_ahead`) holds the flash. `xexpages=N` (6), `xexall` (all 530), with `b3on` too. Controls: `xexjump` (page 2, then
7: never read ahead), `cachemiss`. `fault0`: core 0's fault in the feed (a stale word sends the page past SRAM): D0-D7
become inputs and stay so.

**Upstream's controls:** upstream's firmware and the XL/XE loops on a 400/800 bus must fail.

<a id="nestest"></a>**The consoles' games in the menu: `nestest`** (`fs=flashfs-n.img`). Eighteen made-up files: a good
and a bad one of `.NES`, `.GB`, `.GBC`, `.A26` and `.SMS`, games without their own extension, a tune (`GAME.NSF`). All
are listed; a `.FDS` isn't. OPEN_ITEM on a good one answers 6 (the player's launch), on a bad one 4 with its core's
message; an 8K `.ROM` or `.BIN` without a header 9, the Atari's type list, and its `Atari 2600` starts it. A 2600's
board is the core's own find. Controls: `nestest=ctl` (the `.FDS` expected listed), `nestest=board` (another board
expected).

**Other options of `bus_sim.mjs`,** to probe margins and reproduce problems:

| Option | What |
|---|---|
| `tads=` `td=` `period=` `setup=` `cctl=` | address settle, RASTIME low, the cycle, when data must be on the bus, CCTL's delay (ns) |
| `clockstart=` `wobble=` | a clock that starts late, or settles (ms) |
| `reset=run`, `por`, `wd` | the RUN pin (default; rp2040js doesn't model CHIP_RESET), a power-on, a watchdog reboot |
| `delay=` `lead` | an engine run's sample point; how early each kind of read's byte was on the bus (relative) |
| `maxms=` `rom=` `fs=` | simulated time limit; another `rom.h`; a flash image |
| `engine=NAME[:arg]` `fn=` | one loop of core 1's alone |
| `echoc1` `ppbsystick` `c1trace` | the hand-played core 1 of before; one SysTick for both cores; core 1's FIFO writes |
| `launchprobe launchby=` | when `$BFFC` is first answered after ACTIVATE |
| `anticcart` `anticads=` `noref` `anticfrom=` `warm=` `nodma` | ANTIC's fetches with `bcrun=`: see `bcrun=` in the script |

**The replay:** `replay=TRACE` plays a cycle trace of the diagnostics repository's Atari simulator
(`tools/sim.py --cycles --cycletrace FILE`; `sim/trace.mjs` reads it) to the firmware in place of a script, with no
feedback. Every read of the cartridge's must have the trace's byte on D0-D7 in the check window, no other cycle be
driven, RD4 and RD5 be as the cartridge holds them. The menu ROM from power-on (`reset=por`, to its first `$D5DF`
write), or a cartridge (`bigcart=T bcimg=FILE coldstart=HEX`). The control `replaypoke=CLOCK` flips the trace's byte at
that clock. By hand, not in a suite.

**The lockstep:** `lockstep` is driven by that repository's
`tools/sim.py --cycles --pico UF2 --picofs IMG --picosim bus_sim.mjs`: the real OS, the menu's 6502 code and a
cartridge's own program on a simulated Atari, every bus cycle answered by the firmware (its
`docs/design/cycle-trace-format.md`). With `bigcart=xex xexcheck=FILE` it checks every byte of the XEX feed against the
file; `sim.py` needs a change of its own for that. 50-140 s an Atari second.

## On USB: `sim/usb_sim.mjs` (in `sim/run_all.sh`)

    node tests/sim/usb_sim.mjs UF2 MAP [cmd=F|T|?|B] [want=REGEX] [not=REGEX]      # the other options: its head

The firmware on USB (no Atari clock) in rp2040js, with a small model of the flash interface in place of its stub. In
every run: the report to its end; no flash code while the SSI is off its normal setup; the SSI, `clk_sys`, the watchdog
and the pins back afterwards and the main loop going on; no bus pin driven. It shows nothing of the real flash chip or
SSI.

- **`cmd=F`**, the flash read test: `second pass differs in 0 of 1024 blocks`, `delay 3: no bad blocks in 3 passes`, and
  the second half at the cartridges' own clock,
  `214.3 MHz / 2 (flash 107.14 MHz), delay 2 (the cartridges'): no bad blocks in 3 passes`; no read with the flash over
  its rated 108 MHz.
- **`cmd=T`**, the flash byte test: its logic only. On the cart `T` measures how one byte is read at divider 2
  ([../docs/DEVELOPMENT.md](../docs/DEVELOPMENT.md), "Flash and diagnose"); the model just answers. The report must come
  to `flash byte test done`.
- **`cmd=?`**, **`cmd=B`**: sent as a terminal does, through rp2040js's host model of a CDC port, so TinyUSB's RAM code
  runs. `?` must answer its boot line; `B` its line, then the boot ROM's USB boot (RPI-RP2): how a cart with its case
  closed is flashed.

## The bus timing scan after RESET

In `sim/run_all.sh`: `scan rescans=N` presses RESET in the menu N times after the first scan, the Pico not restarted.
Each scan must start at the measurement's starting point (`ras_first_delay`) and choose what the first chose. Run with N
= 3, also at `td=130`. The control `drift` sets `ras_first_delay` to the point in use before each scan, as the firmware
did once, and must fail.

## The ATR mode in Altirra: `altirra/run_all.py`

Windows, with [Altirra](https://www.virtualdub.org/altirra.html) (4.40; `$ALTIRRA`), MADS (`$MADS`) and your own OS ROMs
in `altirra/roms` (see its README; nothing is committed), found by CRC: the 400/800 OS rev. A and B, NTSC and PAL, and
the XL/XE OS rev. 2 or 3. Missing ones are skipped.

    python tests/altirra/run_all.py --rom build/rom/A8PicoCart.rom [--osdir DIR] [--games DIR] [--only TEXT]
                                    [--part K/N] [--list] [--out NEW_FOLDER]

The menu ROM's real 6502 code against the real OS ROMs, the cartridge modelled by an Altirra custom device
(`altirra/a8pc400.atdevice.in`). It checks the 6502's and the OS's side only: the model has no bus, no timing and no
firmware in it. `--list` prints the cases' names; `--part K/N` runs every N-th from the K-th (the bench's way). Altirra
runs minimised, in portable mode with its own settings, and is stopped if an error box appears. `--rom` and its `.lab`
come from `tools/mkrom.py`.

**The disk trap.** The test disk (`atrtest.asm`, as SD, ED and DD) boots through the SIO trap, checks SIO through it,
and does it again after a warm start; with DBYT = 300 too, for the trap's routines over 256 bytes.

- An 800 with OS rev. A and B, 48K in the three densities, 16K, 32K and 40K in SD; an 800XL (the start-up stub must turn
  BASIC off, also through the RESET pass). One drive unless the case says otherwise: D2: must then time out on the real
  SIO bus.
- **Two drives and the printer:** D2: a data disk with 256-byte sectors; P: through CIO, kept as the firmware keeps it.
  A file per print: the model has the firmware's rule and reports where each file starts; the two passes, half a second
  apart, make one file, and with the pause set to 0.3 s ("a new file after 0.3 s") one each.
- **Printer off:** P: must reach the real SIO bus and nothing else change: the trap's compare is `$FF` (else `$40`), the
  disk's OPEN of P: ends with 138, a breakpoint at SIO's own exit sees the P: frames. This shows where P: goes, not that
  a printer prints.
- **The swap key** (a copy of the ROM whose trap reads a byte of the test disk's for CONSOL): D1:'s disk changes at each
  "up, then held"; never with one drive or with SELECT held from the start.
- **Auto-flip:** disks with DOS 2 directories (a search that starts again), without (a short read, a pause, the same
  read), and with a sector that is empty on one of them; D1:'s disk must change where `atr_dev.h`'s rules say. Controls:
  one drive, the sector empty on both, a DOS 2 disk. In every other case nothing may flip.
- **Write-protected images** (the ATR header's flag): the status bit, each write answered `$90` and not on the disk, the
  reads right; with D2:'s protected D1: is still written.
- **A spoiled byte** on its way to the 6502 or from it: once, the data goes over the bus a second time and the disk
  passes; every time, those commands end with `$8F` after three tries, and the test disk reports exactly those.
- **The deferred VBI** (`vbitest.asm`): 160 reads back to back must leave it one in every 8th frame (the trap's exit
  waits for it: Mr. Robot's title crashed without); the wait ends by itself with the VBI off or replaced and RTCLOK
  stopped; every outer call keeps its own status when the deferred routine calls SIO itself. Three answer times of the
  model's.

**The menu.** In every case that saves a screen (`run_altirra.fixed_rows`): rows 0-4 hold nothing (the banner is shown
there), row 22 is the help line ` Ret=Run < >=Drive B=Back X=Boot Esc=Find` in inverse, row 23 the switch line
` Option=BASIC P=PRINTER R=REMEMBER K=48K`, with exactly the switches that are on in inverse. After a command the 6502
must be in RAM: for 400 cycles the model answers like an undriven bus, and a PC in `$A000-$BFFF` fails.

- A disk opened on an 800 (OS A, B) and an 800XL; a name of 50 characters that scrolls and comes back, INSERT, `>`,
  CLEAR; two drives put in the list by `>`, taken out by `<`.
- **`?`** ([how to read it](../docs/400-800-PORT.md#reading-the-diagnostics)): the diagnostic line and the scan's map on
  rows 5 and 6, the RAM probe's line at the second `?`, all as before after the third.
- **The list** (20 files, ten disks): the tags, the seventeenth row, the pages by `*`, `+`, CTRL and the stick, the
  search box and its list (`[Search results]` on the help line), and the cursor's player/missile bytes on the
  highlighted row alone, on seventeen screens. Control: the tags read from `$D522`. The stick's left on the first entry
  goes a page back, then up.
- **Test disks:** `mkdisktest.py`'s set, 3, 5 and 10 in the list: a key with SELECT up, then held, then still held, for
  each disk. Control: nine of the ten listed.
- **The printer switch** (P, three times), **the flash reset** (Remember and BASIC off, the printer on), **BASIC**: with
  the switch on an 800XL starts its own, a 1200XL and an 800 the cart's `/BASIC-ROM` image (a stand-in: no BASIC is in
  the tests); without an image, or with the switch off, the disk runs as before.
- **X=Boot:** ATR mode with no drives, no command through the trap, BASIC by the switch; with the printer off too, the
  cart goes away (`cart off`) unless it still has BASIC to serve.
- **The type list:** its header `Select ROM/BIN type` on row 5, the types from row 6, ` X=Boot Esc=Back` on the help
  line; RETURN starts the guess, down and fire the second group; the bar covers a group's rows; ESC, B and the stick's
  left bring the folder back; `Atari 2600`, the last line, starts it. OS-B and the XL OS. Controls: the guess listed
  second, no line marked.
- **Remember:** a cartridge, an XEX (16K, 32K with K on and off), two drives, one disk, X=Boot, each starts with no key
  pressed, REMEMBER in inverse and "Starting" with the item's name; a file that is gone gives the message, then the
  directory; nothing pending starts nothing; R switches it.
- **Large cartridges:** a test cartridge of four 8K banks loads and runs (OS A, B, XL); a failed flash check shows its
  message on row 9, and a key brings the list back.

**Bank 3 RAM** (`altirra/bank3.py`). The real RAM probe on an 800 with OS rev. B and 16K, 24K, 32K, 40K and 48K, with OS
rev. A and 32K and 48K, and on an 800XL, which has no probe: the verdict, the line on row 6, and the test disk boots as
without it. On a 32K 800 the start-up step's self-test (` t16/16`; ` t0/16` when it fails) and the mark "K=48K". Then
the launches with bank 3 on: the test disk finds 48K; X=Boot; X=Boot with the printer off, where the cart is only the
RAM and the OS counts 48K; an XEX at `$9000`. With Remember, K's off kept, a 48K 800 and a failed self-test; after RESET
in the menu; after the flash reset. Controls: with the switch off that XEX never starts; K is refused on a 48K and a 16K
800. The model's bank 3 is two RAM layers.

**The text reader** (`altirra/reader.py`), on an 800 and an 800XL: "open, keys, leave, again": exactly the moves of the
keys pressed, the page at `$B400` by the display list's address, the menu's screen the same to the byte after ESC;
"RESET while open": back in the menu's list; "the stick and the trigger", with a copy of the ROM that reads them from
RAM. Three controls: a ROM whose cursor up sends a line down, one that doesn't put the screen address back, a model that
answers before the hand-over is over. What the page holds is `test_reader.c`'s and the bus simulation's.

**The cart's reset button** (`altirra/resetbutton.py`; the game is `resettest.asm`): the model takes the cartridge away
for 250 ms, 20 ms more for the Pico's boot, then serves the sled (an 800) or the menu (an 800XL). A disk game (also at
`$B000`, with its VBI routine at `$B100`, with timer IRQs), an XEX game (also one that fills page 6), a cartridge game,
X=Boot and the menu itself must end in the menu with the directory on the screen and no jam on the way, most with RESET
40 frames later. The button forgets Remember and BASIC and keeps the printer switch. Three controls, the firmware before
the sled, must fail; on an 800 a case also fails if the 6502 runs the menu's ROM from where the program was.

**ATX** (`altirra/formats.py`'s made-up disk): `mkatx.py`'s protected disk with `atxtest.asm` in its boot sectors, on OS
rev. A, B and the XL OS: `$90` with the data and the FDC status for the bad sectors, the two copies of the duplicate in
turn, weak bytes that change, eight reads of one sector in 100 frames, a write refused. Controls: the same file without
the drive's timing, and the disk as a plain ATR.

**Tapes never run in Altirra** (it loads tapes the real 800 never does): the eight tape cases still in the code are left
out. `test_cas.c`, `test_tape.c` and the bus simulation's `tapetest` have them; the 800 and the 800XL decide.

**By hand:**

| Command | What |
|---|---|
| `run_all.py ... --games DIR` | your own boot disks, 25 s and a screenshot each: only whether each disk command succeeded |
| `survey.py --atrs DIR [--secs 45] [--first N --last N] [--basic-rom FILE] [--out DIR]` | each disk through the trap and from a plain drive, on an 800 with OS rev. B, for the same time: screenshots side by side (`shotsheet.ps1`), the commands served and those that went past the trap, where the 6502 was, whether it stopped. A disk that stops from the plain drive too is the image or the game. Results: [../docs/atr-survey.md](../docs/atr-survey.md) |
| `formats.py --rom ROM --images DIR [--secs 90]` | each `.atx` on an 800 and an 800XL: through the trap, in Altirra's own 810 (`/accuratedisk`), and without the timing (reported, not judged). A pass: the same sectors in the same order with the same statuses, nothing past the trap, at most 2% of the RAM different. The reads are saved as `.trace` for `atx_replay` |
| `launchdl.py --rom ROM [--os OSB.rom] [--car IMAGE.car]` | a cartridge's start on an 800, with bank 3 under it and without: the menu turns ANTIC's display list DMA off itself in scan lines 8-23, so that ANTIC repeats a blank line and not a jump ([../docs/cart-survey.md](../docs/cart-survey.md), "v0.2.20"). Altirra doesn't show the lost display itself |
| `bigrand.py [--passes 10] [--types ...]` | the BIGRAND cartridges in Altirra's own cartridge emulation: a check of the test, nothing of ours in it |
| `startup.py --rom ROM --os OS.rom --ostype osa\|osb --out DIR [--delays ...] [--early 0\|1]` | what the OS does, and when, if the cartridge comes up late or raises RD5 before it serves |

## The video player on a simulated Atari: `video/vsim.c`

    tests/video/run_vsim.sh FILE.A8V [FRAMES] [OPTIONS]          # by hand; run_tests.sh builds it the same way

The real 6502 player (`cplayer.h`'s for music and videos: it runs from the Atari's RAM) on a small 6502 with the scan line's timing
(WSYNC, mode F's DMA, the display list's fetches, refresh), against a copy of core 1's engine (`emulate_video` needs the Pico) with the
real `session.h`, `cvideo.c`, `video.c` and `inflate.c` and a model of the Pico's 1 MHz timer.
ANTIC (`machine=`: 262 or 312 lines, VCOUNT) and GTIA (`gtia=`: `$D014`, the hues, the bus cycle) are each NTSC or PAL,
the two mixed machines too; `period=US` makes the machine's field that long.

Checked in every run: back in the menu (the OS's cold start) with every key up and the sound faded to 0; one VID_START;
no underruns; each line's PRIOR and COLBK written in cycles 100-113 of the line before or 0-20 of its own; no WSYNC
write past cycle 103; no cart read by the 6502 in the three bus cycles after its writes to the cart or to WSYNC (core
1's time); the 6502 only in the window's start and the loader until its RAM image, then only there; the display list and
its DMA on in every frame. That much holds with `noexpect`, for any `.A8V`. With `FILE.expect` beside the file
(`video/mkclip.py`), what the Atari gets is the clip's, field by field: each display line's 40 bytes at scan lines
32-223, PRIOR and COLBK, every other field with each row's two lines swapped, a file of the other standard mapped by
`vpos.h`, mode 2 as it is; the sound's level on each line at `vpos.h`'s position; and the cart's measured step against
the machine's rate.

`run_tests.sh` plays the made-up clips 645 times:

| Runs | What |
|---|---|
| 352 | the first four clips on all four ANTIC/GTIA pairs: 600 frames; a lost VID_START, a WSYNC write the cart misses or counts twice, a slip, a VID_FIELD at the split or the end missed or doubled (`fault=`), each mended within the frame after it; RESET in the picture's top and bottom; `P`; the player gone (`quit=`); each key that ends it, held from the start too, which mustn't end it |
| 48 | four more, packed sound and mode 2, on the same pairs |
| 13 | the last two, and machines 1% slow and fast |
| 4 | the repository's samples, `video/SAMPLE.A8V` and `SAMPLE GREY.A8V`, with `noexpect` |
| 228 | a clip started on each of a line's 114 cycles (`at=`), NTSC and PAL, so that VCOUNT is read on every one |

**The cart's button** (`float=FRAME.LINE.CYCLE [floatn=FIELDS] [ret=menu|sled|video] [fdma]`): from there the cart
answers nothing for FIELDS fields (3), every read a random byte; then it comes back as the menu, the reset sled or the
video still playing. `fdma`: ANTIC steals 3 cycles in 4 meanwhile. The 6502 must never leave its RAM image, POKEY not be
written after the mute, and the cold start come with the menu served within 8 fields. 498 runs: every 7th line of a
field, NTSC and PAL, each way back, with and without `fdma`. `floatcyc=N`: a glitch of N CPU cycles instead, errors only
in its frame and the next.

What it can't do: core 1 is a copy of the firmware's loop here, and the Pico's own timing isn't modelled.
The real UF2 is the next section's.

**The consoles' sessions:** a game in the clip's place, the cart's own `session.h` with the machine's real core, and its
6502 player (`nplayer.h`, `cplayer.h`). The core itself takes no Atari time (`slow=US` gives it some).

    run_vsim.sh GAME.GB|GAME.A26 [FRAMES] source=gb|a26 [as source=nes]
    run_vsim.sh GAME.SMS [FRAMES] source=sms [as source=nes]
    run_vsim.sh GAME.NES [FRAMES] source=nes [reset=FRAME[.LINE]] [pause=FRAME[.m]|menu=FRAME[.p|.fire|.esc|.end]] [slow=US] [quit=FRAME] [key=NAME] [held]
                [set=KEYS[@FRAME]] [fault=...] [float=...] [machine=...] [gtia=...]

- **`source=gb`, `source=a26`** check every line of every field: its registers (six; four in the last 11 lines and line
  0), each once, by value and, beside a picture, on its cycle; the bytes ANTIC reads, the rows as the core left them;
  none of the three pictures drawn into while it is shown; the inputs as the 6502 read them, once a field.
- **`source=nes`** checks the HIP picture (GTIA 9 on even fields, 10 on odd), every field over two ring slots with the
  split at scan line 200, the sticks read every line, the pads the emulator gets, the pause, RESET, and the stop by ESC
  alone. `set=`: the session's keys, one after the other.
- **`source=sms`** is `source=nes` in every check, with the Master System's core; the rows its picture leaves out are
  black.
- The state, the cartridge's RAM and the shared `cv` are full of `$A5` before the open, as a second session finds them.
- **`set=KEYS`**: keys pressed one after the other, 10 frames each, from frame 30 (or `@FRAME`). Game Boy: `z` `-` `=`;
  2600: `l` `r` `c`; each must reach the core once, in a pause for the next picture. NES and Master System: `j` `t` `d`
  a port's device, `1`-`8` its speed, `^` before one for port 2; `z` the aspect view, `x` the narrow view (no key while
  `z` is on): every picture whole in the view the keys left.

`run_tests.sh` runs all four on made-up games (`gb/mkgb.py`, `vcs/mka26.py`, `sms/mksms.py`; the NES on `NES_ROM`), and
seven controls that must fail: four of the Game Boy's and the 2600's (`cv_start` left out, two pictures in turn, two
colours swapped, the other zoom's list) and three of key X (no X, X taken while zoomed, a second game in the last one's
view). What each option checks: `vsim.c`'s head.

## The video player on the real firmware: `sim/video_sim.mjs`

    tests/sim/video_run.sh [FIELDS] [UF2]        # all of it: gcc, g++, python3 and node; FIELDS: the key's frame (30)
    node tests/sim/video_sim.mjs UF2 MAP FS.img FILE [OPTIONS]          # one run; every option: its head

The UF2 itself, both cores, on a simulated Atari with pin S as on the machine: the menu (reset sled, READ_CUR_DIR,
OPEN_ITEM, ACTIVATE), the reboot stub, the cartridge header, then the real player on a 6502 that makes its bus cycles,
ANTIC's DMA stealing some and WSYNC holding it, until a key, the fade and the menu again. Not in `run_all.sh`.

Checked from what the firmware drives: the display list ANTIC fetches; each display line's 40 bytes, PRIOR, COLBK and
sound level against `FILE.expect`, at the rate the firmware measured (its stamps within 2 us of the bus's own time, its
step the rule's bit for bit); VID_START's data; 262 or 312 lines a field; no underruns; every cart read driven 70 ns
before PHI2 falls and held to 5 ns after, nothing driven in other cycles; no cart access in the 3 bus cycles after a
write the cart works on, but ANTIC's own picture fetches, which are counted.

**The pins, in every run** (a listener on each GPIO: every change, not samples): GPIO 0-12, 21-25, 28 and 29 never
outputs; D0-D7 outputs only in a cart read and inputs again by PHI2 + 40 ns of every other cycle; RD5 high and RD4 low
throughout; D0-D7 inputs when core 0 resets core 1. Each run prints `pins: OE ever set on GPIO {...}`.

**`video_run.sh`** runs 97 with all the games given, 80 with none of yours; `CONTROLS=1` adds 47 that must fail (41
without a NES game), each for its own reason (`CTLS` in `video_sim.mjs`).

| Runs | What |
|---|---|
| 24 | videos: six clips (version 1 and 2, packed, mode 2) on NTSC and PAL; the two mixed machines; a machine 1% slow and one 1% fast (`period=`); two clips of 5 pictures that go round twice (`loops=`); RESET on a 400/800 and an 800XL; the cart's button on a 400/800, an 800XL and a PAL 400/800; core 1's fault |
| 23 | tunes: made-up MODs, an AHX, SIDs, a SAP, an NSF, GBS, VGM and VGZ, a YM, a PT3, an AY, SPCs, MP3s, a file its core must refuse and a text; every key in one of them; RESET and the button too |
| 36 | Game Boy, 2600 and Master System games, made up, four of them for the saves; and one of yours each with `GB_ROM=`, `A26_ROM=`, `SMS_ROM=` |
| 14 | the NES: `NES_ROM=` to `NES_ROM5=`, [below](#the-ness-emulator-nesrun_nes_hostsh), and two made-up programs (`tone.nes`, every voice from the first frame, NTSC and PAL; `save.nes`) |

`JOBS=N` (4) runs go at once, about 0.5 GB each; a run is a minute or two. `VIDEO_IMGS=DIR` keeps the clips and images;
where gcc and python3 aren't beside node, make them first with `VIDEO_IMGS=DIR tests/sim/video_run.sh mk` (again after a
change to a core). `LIST=FILE` writes the runs to a file instead, for `bench.py video --runs FILE`.

- **`button=F[:L[:C]] [hold=MS]`**: the cart's button at that frame, line and cycle: the Pico held in reset (150 ms),
  every cart read a random byte, then a second Pico with the first one's SRAM and flash. The 6502 stays in its RAM,
  POKEY is muted within 8 lines, the cold start comes with the menu served within 8 fields, and the real OS reaches the
  menu.
- **`reset=F[:L[:C]]`**: RESET with the real OS ROMs; the player comes back and the field it was in is played again.
  `odd` (a tune's): it must find core 1 on a bottom slot; the player then resyncs, and only that field's lines are let
  off (`ctl=strict` lets nothing off).
- **`fault1=F`**: core 1 faults in a read it serves (rp2040js raises no fault of its own, so the script makes one):
  D0-D7 become inputs within 2 us and stay so.
- **`miss=F`**: the 6502's marker reads in that frame give 0: it leaves the player, and the session ends by itself.
- **Consoles:** the same checks of the bus and the pins, and the picture, sound and pads against the same core on the PC
  with the same inputs (`host=`: `tests/cores/run.sh`'s, `sms/host.c`'s or `nes_host`'s output). A Game Boy's or 2600's
  lines are compared whole, 160 pixels and the level. A NES's field N is the host's frame N, and an odd field shows the
  even one's picture again; the Master System's core draws the odd frames instead. Underruns are counted, not failed:
  rp2040js isn't the Pico's time. A `.BIN` goes through the Atari's type list, an `.A26` at once. RESET and the button
  in such a session: `vsim` only.
- **Tunes:** `host=` is `music/run.sh`'s file. Every line of every field: the 40 bytes, PRIOR, COLBK and the level. A
  change of tune shows its silent field again while the next opens; any other repeat is an underrun and fails.
- **`saved=B:F[:L]`**: a made-up game fills its battery RAM; the `.SAV` is read out of the Pico's flash through the
  drive's map and FAT. `saved=none`: nothing written; `saved=full`: the message, and no file. In each of these runs
  `/CART.LOG` has the game's path and the session's end.

## The Atari 5200's and 7800's sessions, the pads

In `run_tests.sh`. Made-up games, a card and a wait stood in for (`a52shim/`), core 1 played by the test.

- **`test_a52.c`** (`a5200/`): the sizes taken and refused, the `.CAR` header, where 8K lands; the game's colours in the
  field's stream at their lines; the button, a key, S (the ports changed over), SHIFT and SPACE (the top buttons); P:
  the game's own field, silent, for as long as the pause lasts; M: the menu's (`a52shim/menu.h` walks its display list); a stick on the pots, and 228 with their power off; ESC; a second
  session starts afresh. Then the Atari's side: a 6502 runs the stream as core 1 serves it into a register file: a write
  carried over a field's end, CHBASE in the last line, every register again after a RESET, the menu's field (after a RESET too) and the
  game's registers after it, `$9FFC`, a screen line past
  `$FFFF`, players right of the screen.
- **`test_a78.c`** (`a7800/`): every board by its header and by its size, the headers that are wrong, a file without
  one, PAL; a sprite's bytes and colours in the window and the stream; two sticks with two buttons, RESET, SELECT,
  PAUSE, S; the memory card on port 2; G (grey); M: the menu, grey by it; a late core 0 leaves a picture out, not the game; ESC. The lines from a blank's end to the next
  (242, PAL 292: Robotron waits for them); the zones' interrupts, a line that MARIA builds shown in the next one's
  colours; no interrupt lost to a program that looks for the blank (Xenophobe's way); the TIA's voices stepped in all
  262 lines, both volumes first in the field; the paddles, with the test program for the carts (below), in both ports, all the way left and right too. And the planner alone (`a78_pic.c`), eight made-up lines: a player moved
  only when there is time, free registers taken for a colour, a colour whose first write comes late looked for again,
  black not given the ground's hue for a whole line, a small figure given to a player so that the floor keeps its
  registers, no player under thin letters, both colours of thick ones at 160 pixels, a register kept for a colour that
  comes back.
- **`test_vpad.c`** (`vpad.c`, the pads of every console's session): the record's ten registers, as the 6502 writes
  them, to both ports' pads; a core's map; the session's keys, the two ports changed over; a Joy2B+'s buttons on the pot lines (228 is a button down only on a line that read below it
  before).

**`pads/`**: two programs for a real Atari, built by `mkpads.py` (needs MADS), kept as files. `PAD7800.A78`: each paddle's reading, its lowest and highest so far, its button, and a
ball to hit; SELECT starts the two over. `PAD2600.BIN` (on a cart as `.A26`): a bar for each paddle, empty all the way right, the whole picture's height all the way left.

Against real games these two cores are compared by hand, outside the repository: the 5200 with atari800, the 7800 with
Pi7800.

## The Game Boy's and the 2600's cores: `cores/run.sh`

Linux/WSL; gcc, the Arm tools, Python 3 and Node. The test games are made up by scripts, and each script works out what
they must show from the consoles' documents, not from the core.

    tests/cores/run.sh gb|vcs host|arm ROM [FRAMES] [OUTDIR]
    tests/cores/run.sh self
    [A26_DIR=DIR] tests/vcs/run_vcs.sh [host]
    [GB_DIR=DIR] tests/gb/run_gb.sh [gate]
    python3 tests/test_cplayer.py

- **`cores/run.sh`**: the firmware's own core and `cvideo.c` without the cart, the ROM's sectors scattered as on the
  drive. `host`: on the PC with the address sanitizer. `arm`: as Cortex-M0+ code in rp2040js, with the speed gate. Both
  print a hash of all pictures and one of all sound, which must be the same; the inputs are random play unless `SCRIPT`
  gives them. `OUTDIR` gets pictures (`SHOTS`: which frames) and the sound; `MACH` is the Atari, `BIN` keeps the built
  program. Exit 1: a rule or the gate failed; 3: the core refused the file, with its message. `self`: the harness's own
  test on a made-up core, right and broken ones.
- **The speed gate** (`cores/arm.mjs`): the core at 250 MHz, all code in RAM, the game in flash at 62.5 MHz through the
  cache as measured on the board (a miss fills one word). Each frame's time and 10% on top, with one field ahead: no
  field late, 15.0 ms or less on average. It is a simulated Pico.
- **`vcs/run_vcs.sh`**: `mka26.py`'s cartridges, every pixel of their lines: a colour a line, the sprites and their
  copies, `RESP0` in the middle of the picture, `HMOVE`, the playfield, the 15 collisions, the switches, the paddles,
  the second buttons, all of AUDC's tones, a mark from every bank of every board, a PAL game told from an NTSC one, on
  the four Ataris; the 6507, the timer and the ports. Then the gate, and with `A26_DIR` (the user's games, read only) 14
  games known by their CRC-32, 300 frames each, the same on the PC and as M0+ code. `host`: without the M0+.
- **`gb/run_gb.sh`**: `mkgb.py`'s games, one a mapper (MBC1 and its multicart, 2, 3, 5, three MMM01s, HuC1, HuC3, Wisdom
  Tree's, M161), each picture pixel by pixel in both views and all five brightnesses, all the sound, on the PC and as
  M0+ code; the headers and sizes the core must refuse; what each battery keeps. With the free test ROMs in
  `.superpowers/roms/gb` (git-ignored): blargg's `cpu_instrs` and `instr_timing`, dmg-acid2 and rtc3test against their
  pictures, and mooneye's MBC1, MBC2 and MBC5 tests to 2 MB. Then the gate: two worst cases, the free games, and the
  user's in `GB_DIR` (read only). `gate`: that alone.
- **`test_cvideo.c`** (`cvideo.c`): what the two share: the four display lists and the record of every scan line,
  against bytes written out by hand; the sound of the consoles: without a filter the levels of v0.4.2.23 to the bit, the
  high and low pass and the equalizer by a sine through them, a boost turned down instead of cut off.
- **`test_osd.c`** (`osd.c`), the settings menu: each console's lines read back out of the picture by the font, stick, fire and
  keys, every kind of value, every line on the screen (the NES's 20), inside the Game Boy's 1:1 picture. In `vsim`: `menu=FRAME` with
  `.p`, `.fire` (Go on), `.esc`, `.end` (End the game); `pause=FRAME` is `P`'s, the picture as it was, `.m` the menu from there. Save prefs on the whole cart, core 1 beside the flash writes, and a 2600's memory card: `video_run.sh`'s `savenow=`, `saved=card`.
- **`test_cplayer.py`** (`cplayer.h`, the 6502's side of a Game Boy, 2600 or music session), cycle by cycle with ANTIC's
  DMA: each of the six registers once a line, on its cycle; every WSYNC by cycle 103; the split, the inputs, the end,
  the mute. 20 runs (the three players, NTSC and PAL, each machine's two pictures and the music's one, both WSYNC
  releases) and three controls that must fail.

Every game of a folder at once: the bench's `cores`, below.

## The NES's emulator: `nes/run_nes_host.sh`

    NES_ROM=GAME.NES [NES_ID=SIZE:CRC] tests/nes/run_nes_host.sh [OUTDIR [N [pal] [aspect]]]

In `run_tests.sh`; no game is in the repository, and a file given by `NES_ID` is taken only by its size and CRC-32. The
firmware's core on the PC, N frames (600; Start at 310 and every 300 after), its file's sectors scattered: every
picture's lines in order, a sound sample a scan line, the peak, and pictures in OUTDIR.

| `run_tests.sh` (1,500 frames) | `video_run.sh` | Game | Mapper | Its run in `video_run.sh` |
|---|---|---|---|---|
| `NES_ROM` (600) | `NES_ROM` | one of 32K or less | 0 | eight: NTSC, PAL, 800XL with fire, Z, `miss=`, `fault1=`, a pause, the menu |
| | `NES_ROM2` | a second one | 0 | a Joy2B+'s button 2 |
| `NES_CONTRA` | | Contra (U), 131,088 bytes, `C50A8304` | 2, graphics RAM | |
| `NES_SMBDH` | `NES_ROM3` | Super Mario Bros - Duck Hunt (U), 81,936, `666EE28E` | 66 | 800XL, SELECT; graphics switched twice a frame |
| `NES_TETRIS` | `NES_ROM4` | Tetris (U), 49,168, `0DD66846` | 1, MMC1 | PAL, SPACE |
| `NES_SMB3` | `NES_ROM5` | Super Mario Bros 3 (U) (PRG 1), 393,232, `0B742B33` | 4, MMC3 | SELECT; its title split by MMC3's IRQ |

`video_run.sh` compares fields 40 and 41 (a game must show something by then) and presses its key at frame 45.

**The speed gate, `nes/run_arm.sh GAME.NES|FOLDER [FRAMES]`:** the core as Cortex-M0+ code on a simulated Pico, 1,500 frames: the PC's pictures and sound, 15 ms a frame at most in the mean and no field late,
with 10% on top. A folder on the bench: `BIN=PROG tests/nes/run_arm.sh`, then `python tests/bench.py cores --core PROG --roms FOLDER --frames 1500`.

Made-up files, no game's code:

- **`test_nes.c`** (`nes_video.c`): the grey table, the display lists of both standards byte for byte, the picture's
  packers (normal, aspect and narrow, each on 200,000 random lines), the sound level, the iNES check, and every board's
  bank views against a model of its wiring from its NESdev page (`nes/boards.h`) under random writes.
- **`nes/test_rmw.cpp`**: the twelve read-modify-write instructions on a mapper's register: MMC1 takes the first of the
  two writes, UxROM the second.
- **`nes/test_irq.cpp`**: MMC3's IRQ: every latch to the line its bank switch shows from, the level, `I`, `CLI`, `PLP`,
  `RTI`, and `$E000` taking a waiting one back. The blank: its flag read a cycle later each time (seen, seen and no NMI, or lost, as on the chip), the NMI switched on in it one instruction later; the frame
  counter's interrupt acknowledged by `STA $4000,X`; `$2003` 0 again after the picture's lines.
- **`nes/test_boards.cpp`**: a made-up cartridge of each other board: the 6502's stores reach its latch at `$4100`,
  `$6000` or `$8000`, and `$2007`'s the graphics RAM and never the ROM.
- **`nes/test_fetch.cpp`**: MMC2's and MMC4's latches switched by a tile and by a sprite, each on its line; the cycle
  counters of RAMBO-1, H3001 and FME-7, RAMBO-1's by lines 4 cycles after MMC3's; mapper 71's sprite 0.
- **`nes/test_apu.cpp`**: the sound by its registers against NESdev's: the four duties, the triangle's sixteen levels,
  the 32 note lengths, the halted triangle staying on its step.
  `$4011` written alone makes no step, at any place in the line; a stream of writes is heard in full (Klax; Punch-Out).
- **`nes/test_mean.cpp`**: a scan line's sound sample is its voice's mean over that line, not a point of it (a point
  makes false tones): the pulses, the triangle and the noise against the chip's voice stepped every CPU cycle; and each
  note's pitch within 1 cent of NESdev's.
- **`nes/test_knob.cpp`**: the Atari's paddles as Arkanoid's knob: a made-up program with the game's CRC reads both ports; the whole
  turn count by count, either port, both players, the Famicom's wiring and Arkanoid II's, a Joy2B+ and any other game untouched. With `NES_ARKANOID` (Arkanoid (U), 49,168 bytes,
  `32FB0583` past the header) the game itself: its ship where the paddle is, in each player's turn.

## The Master System's core: `sms/run_sms.sh`

Linux/WSL; gcc, the Arm tools, Python 3 and Node. The core draws and plays through the NES's hooks (`nes_video.h`), so
it has a harness of its own, on the PC and as Cortex-M0+ code. Games are named by their CRC-32.

    [SMS_ROM=GAME.SMS] [SMS_DIR=FOLDER] [SCRIPT=PADS] tests/sms/run_sms.sh [FRAMES [OUTDIR]]
    tests/sms/run_sms.sh arm GAME.SMS|FOLDER [FRAMES]
    [ZEX=FOLDER] tests/sms/run_zex.sh

- **`host.c`**: `sms_open` and `sms_main` on a file whose sectors lie scattered and read-only; list, state and cartridge
  RAM of the session's sizes, each before a page that isn't there. It holds the core to what `session.h` relies on: 262
  `nes_sound` a frame, every second frame drawn, its lines once each and in order, black beside 192 lines, a picture
  whole in its view. First its own test: a made-up core breaks each rule once and must be told so by the rule's name.
- **`mksms.py`**: 16 made-up games. Each one's picture names what it tests and shows the value a Master System gives
  (from the documents) and the one it got: the three mappers, 48K, the cartridge's RAM, line interrupts, 224 lines, the
  64 colours, the sprites' limits and collisions, both pads, PAUSE and RESET, the sound. Looked at by eye once; the
  script keeps the hashes of picture and sound.
- **The Pico:** the same games through `cores/arm.mjs`: the PC's hashes and the speed gate. Its control, a core whose
  lines are packed 8 times, must fail it. Code and tables together: 32,000 bytes at most. `arm`: a game's or a folder's
  gate alone.
- **`test_pdl.c`**: the Atari's paddles as Sega's: a made-up program asks as Sega's routine does, every count, both ports, both players, a stick beside them; with `SMS_PADDLE`
  the seven games themselves, each following its paddle all the way.
- **The user's games** (read only): `SMS_ROM` one, `SMS_DIR` all of a folder, zipped or not: a line each and contact
  sheets, 112 to a sheet. `SCRIPT` (`FRAME:P=XX`, the NES's byte for pad `P`) in place of the made-up presses; a `Z` in
  front of it is the aspect view from the start.
- **`run_zex.sh`**: the Z80 alone. It calls the core and no library (it runs from RAM); where a run ends, the interrupt
  after `EI`, `HALT`, the NMI. With `ZEX` (the folder `roms` of https://github.com/superzazu/z80): zexdoc, 67 of 67
  groups in z80emu's very number of clocks; zexall, 62, the other five being the undocumented bits 3 and 5 of F. The
  control, one flag table entry wrong, must fail in that opcode's groups and no others.

What this can't show: core 1 beside it, and the session. Those are `vsim`'s `source=sms` and `sim/video_sim.mjs`, above.

## The music's cores: `music/run_*.sh`

In `run_tests.sh`; Linux/WSL, gcc, the Arm tools, Python 3 and Node. No tune nor anything made from one is in the
repository: the test files are made up by scripts, and what needs real tunes or a reference player takes them from
`MUS_DIR` and prints `SKIP` without it. Each script's head has its parts, what each must show, and what `MUS_DIR` must
hold.

- **`test_music.c`** (`music.c`, the session on core 0), with a made-up core and made-up pictures over the firmware's
  own FatFs on a volume in memory: a core's memory cleared before each open, the levels, the names and notes, the songs
  of a file, the folder's order both ways, a tune its core refuses, the changes of tune, PAL; the filters' curves (all off:
  the levels as without them), every control by its keys, the seek, the loop, a pause, the screen saver and its roll; the list and a text, the menu's screen saver, playlists.
- **`test_vis.c`** (`vis.c`, the pictures), under the address and undefined sanitizers: each picture with each palette,
  on NTSC and PAL, at 128 and 192 lines, with the beat known and found, over 600 fields of a made-up mix: every row and its words written and
  nothing beside them, three flashes a second at most, the state within its room. A second argument: that picture alone (`run_tests.sh` runs them side by side).
- **`music/skip.c`** (`HOST=skip.c music/run.sh IMAGE /TUNE ...`): a tune after 11 s passed over unheard (`mu.skip`, the seek) beside the same tune
  played through: loudness within 1.5 dB, the same notes.
- **A script a core:**

  | Script | Formats | Beside |
  |---|---|---|
  | `run_mos.sh` | SID, SAP, NSF | the study's prototype |
  | `run_mod6.sh` | the Atari trackers' files | ASAP's converter |
  | `run_trk.sh` | MOD, MED, S3M, XM, IT, AHX, Hively | libxmp, Hively Tracker, it2play |
  | `run_ay.sh` | VGM, VGZ, YM, VTX, PT3, AY, KSS | the prototype, Game_Music_Emu, libayemu, libvgm |
  | `run_gbs.sh` | GBS | logs of real tunes |
  | `run_spc.sh` | SPC | snes_spc |
  | `run_mp3.sh` | MP3 | minimp3 |

  Their parts, where a core has them: `made` (made-up files' tones within 1 Hz at their times, on an NTSC and a PAL
  Atari; the texts, the songs, the refusals), `bad` and `cut` (files that lie, are cut short or have bytes changed,
  under the sanitizers: refused or played, nothing written outside), `same` (the outputs beside the reference player's).
  A part's name after the script runs it alone, but for `run_trk.sh` and `run_mod6.sh`, which run whole.
- **`run_trk.sh`** (all of it needs `MUS_DIR` with libxmp): `reference`, libxmp's 623 test tunes, 1,500 ticks each: 511
  of them (`SAME`) have every voice's sample, volume, period and place as the untouched libxmp, fewer is a fail; every
  tune comes to its end. `cut`. `med4`, a made-up MED 4 whose synth sound's waveforms are held tick by tick to what
  MED's own player does with command E (the waveform list goes on from that line, for a note too; libxmp leaves it out).
  `alias`, a made-up saw at 978 Hz: what folds back from over the Atari's 7,850 Hz lies 40 dB under it (mixed at one time
  the rate: 18). `steps`, the same saw at 259 Hz: its overtones to 6 kHz within 1.5 dB of an Amiga's held samples.
  `tempo`, a made-up IT of a click a row for 180 s, every click within 2 ms. And the generated files are `trk/mk.py`'s.
- **`SCRIPT arm`** (not in `run_tests.sh`, and not for `run_mod6.sh`): the core alone as Cortex-M0+ code at 250 MHz over
  a flash at 62.5: a tune's average and longest field and the stack; a field over its time fails. `run_trk.sh vis`: the pictures, the sliders,
  the panel and the filters the same way.

A tune as the cart plays it, field by field (`music/run.sh`), and its session on a simulated Atari:
[`video_sim.mjs`](#the-video-player-on-the-real-firmware-simvideo_simmjs), "Tunes".

## The bench: `bench.py`

**The suites run on the bench, single runs on the notebook.** The bench is the user's other machines, reached by ssh. A
run spreads the suite's runs across them and gives the same result per run as a serial run, in minutes.

    python tests/bench.py sim --uf2 FILE [--map FILE]                # tests/sim/run_all.sh, run by run
    python tests/bench.py altirra                                    # tests/altirra/run_all.py, in parts
    python tests/bench.py all --uf2 FILE [--map FILE]                # both
    python tests/bench.py video --uf2 FILE --runs FILE               # sim/video_sim.mjs, a line of FILE a run
    python tests/bench.py cores --core PROG --roms DIR [--frames N] [--only TEXT]    # a core's speed gate, a job a ROM
    python tests/bench.py ghdl [--dry]                               # tests/ghdl: the video player on the fault core
    [--hosts FILE]                                                   # default .superpowers/bench-hosts.json

From Git Bash on the notebook (Python's standard library, ssh, and bash for the sim's list).

- **`sim`, `video`:** `--map` defaults to the UF2's name with `.elf.map`; the run stops if it isn't there. The sim needs
  the flash images `run_tests.sh` makes; `run_all.sh` stops with the names of the missing ones, so a run is never
  quietly shorter. `build/baseline`, if it is there, adds the upstream control.
- **`video`'s list:** `CONTROLS=1 LIST=FILE tests/sim/video_run.sh 30 UF2` writes it. Each file a run names goes along,
  with its `.expect`, its `-b.pgm` or `snd.raw` and the two OS ROMs, `osb_ntsc.rom` and `xl_rev2.rom`.
- **`altirra`** needs the menu ROM `build/rom/A8PicoCart.rom` (`tools/mkrom.py`) and stops if it is missing or isn't the
  bytes of `rom.h`.
- **`cores`:** PROG is a built core (`PROG.bin`, `PROG.sym`): `BIN=PROG tests/cores/run.sh gb|vcs arm ROM 2`, or
  `run_sms.sh`'s `m0`. `--frames` 600, `--only`: the ROMs with TEXT in the name. A ROM the core refuses is counted, not
  unexpected.

**The hosts file** is outside git (`.superpowers/` is ignored: no machine names or paths in the repository). JSON:

    {"hosts": [{"name": NAME, "ssh": HOST, "root": DIR, "node": FILE, "slots": N,
                "altirra_slots": N, "python": FILE, "altirra": FILE, "mads": FILE, "osdir": DIR,
                "ghdl_slots": N, "ghdl_core": DIR, "ghdl_env": FILE}]}

- `name`: for the lines; `ssh`: the host as ssh knows it (key auth: `ssh -o BatchMode=yes`); `root`: the host's copy of
  the cart, forward slashes on Windows too; `node`: its node (24, standard library only: rp2040js comes with the copy).
- `slots`: the most jobs at once on that host: the lower of its physical cores and its free memory over 0.5 GB (the
  heaviest run, `bigcart=63` with its 4 MB image, peaks at 349 MB; a light one at 105 MB).
- Altirra hosts (Windows) add `altirra_slots` (the most Altirra parts at once, within `slots`), `python`, `altirra` (its
  `.exe`), `mads` and `osdir` (the OS ROMs, outside the copy). The suite runs in as many parts as all hosts'
  `altirra_slots` together: 6 on the bench's one, for in an ssh session (no desktop) at most 8 GUI programs start at
  once.
- GHDL hosts (the Linux servers) add `ghdl_core` (the MiSTer fault core's tree there: only ever read), `ghdl_slots`, and
  `ghdl_env` if GHDL isn't `ghdl-llvm` on the PATH or Altera's library isn't `~/simlib`: a file the host's sh sources
  first (`A8_GHDL_LLVM`, `QUARTUS_SIMLIB`). There `root`, `ghdl_core` and `ghdl_env` are absolute paths of letters,
  digits and `._+-`, `root` and `ghdl_core` neither inside the other: else the host is left out with a line.

**The `ghdl` suite** ([ghdl/README.md](ghdl/README.md); not in `all`): two jobs, NTSC (155,000 cycles) and PAL
(150,000), each `run_vplayer.py run`, then `check_video.py`, on the host; about 10 minutes of two cores, plus the
testbench's build the first time. A host needs GHDL's LLVM backend, the fault core's tree, Altera's simulation library,
python3 and node. Each makes, all in `<root>/ghdl`: `core`, a fresh copy of `ghdl_core`; `llvm`, the build, kept from
run to run; `out/<std>`, a run's files and traces, which stay there. The checker's text comes back, in
`build/bench/ghdl/1.txt` (PAL) and `2.txt` (NTSC), or GHDL's last five lines if the run failed. The player's bytes are
the committed `cplayer.h`'s. `--dry` prints the plan with no ssh and without touching the log.

**The line.** Every session on the PC shares these machines through `~/.atari-bench/dispatch.py`, first come first served.
`bench.py` hands it its own command: when the turn comes the line runs that again with `DISPATCH_HOSTS`, the machines it
gives (one or more of the hosts file's), and logs START and END, with the machines and the status, in
`~/.atari-bench/runs.log`. `NEEDS` in `bench.py` says what a suite needs. A run cut off on the PC keeps its machines: see
that nothing of it runs there any more, then `dispatch.py end ID`.

**A run:**

1. Its turn; each host is asked to take its old copy away. One that doesn't answer is left out with
   a line.
2. The jobs: `BENCH_LIST=1 bash tests/sim/run_all.sh` prints each run's script and arguments instead of running it; the
   Altirra parts are `run_all.py --part K/N`.
3. The copy: `source/`, `tests/` (without `node_modules`, `__pycache__` and `altirra/roms`), `build/rom/` for Altirra,
   `build/baseline` for the sim, and the firmware as `fw/fw.uf2` and `fw/fw.elf.map`, one tar.gz unpacked by each host's
   tar.
4. `tests/bench_worker.mjs` on each host: jobs as JSON lines in, results out, no shell, each job's output capped at 1
   MB. The longest go out first (`build/bench-times.json`: each job's last time), never more on a host than its slots.

**What you see:** a line per job as it ends (its time, host, number and arguments, `ok` or `UNEXPECTED`), an unexpected
one with its output in full; every job's output in `build/bench/<suite>/<n>.txt`; at the end each suite's total, the
time and each host's job count. A worker that dies has its jobs reported as unexpected ("no result"), and the run goes
on on the others. The exit status is the number of unexpected results.

## Test cartridges over 128K: `mkbigtest.py`

    python tests/mkbigtest.py [--out DIR] [--types 42,61] [--spoil TYPE:BANK:ADDR] [--rand [--start-pass N] | --off | --antic]

Windows or Linux with MADS (`$MADS`). Writes `BIGTEST<type>.CAR` for each big cart type (42, 75, 30, 31, 32, 64, 61)
into `build/bigtest` (never in git). `bigtest/bigtest.asm` runs from RAM with interrupts off and walks every bank for
ever: the switch made by code in the cartridge with the next opcode from the new bank, a call into the bank, every
pattern byte ((low address byte EOR bank) + high address byte), the code area's sum; ANTIC shows eight lines of the
current bank's pattern. `--spoil 31:1b:9234` flips one bit, for a control.

A good run: `PASS` counts up (about 5 s a pass for 256K, 18 s for 1 MB, 35 s for 2 MB), and `ERRORS`, `WRONG BANK` and
`BAD SUM` stay 0000:

      BIG CART BANK TEST    CAR TYPE 42
      PASS 0003   BANK 5A
      ERRORS 0000  FIRST BANK -- AT ----
      WRONG BANK 0000   BAD SUM 0000

**`--rand`** makes the random-access test, `BIGRAND<type>.CAR` (`bigtest/bigrand.asm`): 256 rounds a pass from a seed
shown on the screen, each a random bank, that bank's own generated routine (about 1700 instructions of straight-line
code, run from the bank), 256 checked reads at random addresses, and hops between banks by code in the cartridge. About
8 s a pass for every type; `--start-pass N` repeats a seed. It takes 45 types: the seven above, and Williams, Express,
Diamond, SpartaDOS X, Atarimax 128K, Turbosoft, Atrax, MegaCart 32K-128K, SIC!, XEGS and switchable XEGS 32K-1 MB, XEGS
64K's banks 8-15, Flash MegaCart 4 MB and the J(atari)Carts. Not OSS, Bounty Bob, Microcalc, Phoenix, Blizzard and the
images without banks: the test's banks are 8K or 16K, switched to a number. `altirra/bigrand.py` runs them in Altirra's
own cartridge emulation, a check of the test itself; the bus simulation runs their first cycles on the firmware's engine
(`bcrun=`).

**`--off`** makes `BIGOFF<type>.CAR` (`bigtest/bigoff.asm`; 16K banks switched by a written byte: 63, 27-32, 64): what
Street Fighter II (CAR 63) does and BIGRAND never: the cart switched on and off again for every byte, by the game's own
copy loop, and the computer's RAM under the cartridge written, read back and read in turn with the cartridge. Its
counts: RAM BAD, CART BAD.

**`--antic`** makes `BIGANTIC63.CAR` and `BIGANTIC28.CAR` (`bigtest/bigantic.asm`): ANTIC fetches a screen's rows and
its character set from the cartridge's `$8000-$9FFF` in mode 4, and GTIA's collisions count what it read wrong. Four
blocks show the same five bars (red, green, blue, red, green) with gaps between:

| Block | Rows from | Character set from |
|---|---|---|
| 1 | the cartridge | the cartridge |
| 2 | the cartridge | RAM |
| 3 | RAM | the cartridge |
| 4 | RAM | RAM (the control: its count must stay 0000) |

Black players and missiles stand over the gaps: a wrong byte there is a collision, and a block with one in a frame
counts 1 (half the cells are watched; a wrong byte in a bar is a hole or a wrong colour for the eye). The top four lines
are the four modes with their four blocks' counts (hex), the running one marked `>`, 8.5 s each: BUFFER (the bank never
changes: from the cart's RAM buffer) or FLASH (the bank switched away and back in every vertical blank and before every
block: every byte from flash), the 6502 in RAM or calling into the cartridge (CRT). A count in block 2 and not 3: the
rows; in 3 and not 2: the character set; only in FLASH modes: the bytes from flash come too late for ANTIC. Controls:
`--spoil 28:0:8104` (a row byte), `28:0:9200` (a set byte). The bus simulation has no GTIA, so it can't run it as it is.

**`--vbi EXC[:...]`** makes `BIGVBI<type>.CAR` (`bigtest/bigvbi.asm`) for the bus simulation's `bcrun=` with
`anticcart`: the bank switched away for EXC x 100 cycles once a frame. Its options: the script's head.

## Quick test disks for the drive list: `mkdisktest.py`

    python tests/mkdisktest.py DIR --count N

Writes `DTnn-01.ATR` ... `DTnn-NN.ATR` (a set of N = 2-10; 18 sectors each, no DOS; never in git) from
`tests/disktest.asm` (MADS). Put a set in the drive list in order (01 first) and boot any of them: the screen shows in
big letters which disk D1: has (`D1: DISK 03 OF 05`), which disks D2:-D4: have, and a read count; any key reads again,
and SELECT held at a key gives D1: the next disk. `NO DRIVE` for a drive past the list, `OTHER DISK` for a disk of
another set. On the real machines it is the quick way to try the drive list.

## RAM-only check: `ram_only.sh`

    tests/ram_only.sh [THIS-BUILD.elf]        # WSL/Linux, after ./build.sh

The cartridges' code that runs with the flash off its normal setup (the preflight and the engine, the flash at
clk_sys/2) must be in RAM and neither call nor read flash, or the Pico hangs or runs garbage. In the build's disassembly
every `bc_*` function in RAM, and the six that must be there (`bc_ssi`, `bc_leave`, `bc8_preflight`, `bc8_enter`,
`bc_xex_enter`, `bc_read`), may call only RAM (`bl`, and not through a linker veneer, which may jump on to flash), call
through a register only in `bc_leave` (the boot ROM and boot2's RAM copy), and hold no flash address but the uncached
window's base; and every call of `bc_ssi`, which alone sets the fast divider, must come from RAM code. The control:
`bigcart_load`, flash code, must fail the same check.

**The engine's loops** (`bc800.S`: `bc_read` on core 0, the bank side `bc8_bank` and an XL/XE's `bc8_bankx` on core 1)
are held to more, since nothing may run or touch the flash beside them from a cart's start to the cart's button: no call
or return, no stack (sp is a pointer, set once), every branch inside the function, and only the loads and stores in the
script's head: core 0 the pins, the shared pointer, INTERP0, the view and the byte itself; core 1 the pins' directions,
RD4's and RD5's pad control, its SysTick, its parameters, the buffer and its row. The feed's read-ahead `xex_ahead` has
a list of its own. Their control: `bc_leave`, which calls and keeps a stack, must fail each. (The bus simulation checks
the same while the engine runs.)

## Stack room: `stack_room.sh`

    tests/stack_room.sh [THIS-BUILD.elf]      # WSL/Linux, after ./build.sh

Core 0's stack starts at the top of SCRATCH_Y and grows down into SCRATCH_X, where core 1's stack is; deeper than the
room between them, it overwrites core 1's frames (docs/400-800-PORT.md, "Lessons"). From the build's disassembly: each
function's frame (its prologue's `push`, `sub sp` and `add sp` of a literal) and calls (`bl`, a veneer to its target;
not through a pointer); the deepest path from `main` must fit above core 1's stack, and core 1's deepest (its entries, a
HardFault's frame and report) in its own; with the cartridges' engine, core 0's stack stays above the shared pointer in
SCRATCH_Y's first word. The control: `flash_fs_write_FAT_sector` must show its 4K buffer.

## No personal paths: `check_private.py`

    python3 tests/check_private.py [repo]

Run by `run_tests.sh`. Every tracked text file is checked for a home folder (as Windows, WSL, Git Bash or Linux write
it), a network share, and e-mail addresses other than GitHub's noreply ones; and no game or tune may be tracked (`.nes`,
`.fds`, `.nsf`, `.nsfe`, `.gb`, `.gbc`, `.gbs`, `.a26`, `.sms`, `.sid`, `.sap`, `.spc`, `.mp3`). It lists the lines and
exits 1 if it finds any. Binary files, the generated ROM headers and FatFs are skipped, and so are its own patterns.
Where git can't list the files (WSL's in a worktree of Windows' git) it says SKIPPED: run it with the other one. The
rule (the user's): no personal paths or details in the repository; the docs say "a backup on the user's PC", not its
path.

## Flash file system images: `mkflashfs.c`

    mkflashfs OUT.img [FILE | FOLDER/ | / | +N]...

Builds the cart's flash file system (flash_fs's sector map at 1 MB plus a FAT volume made by the repo's FatFs, of the
cart's size, `SECTOR_NUM`) on a PC, for `bus_sim.mjs fs=`. An argument ending in `/` makes a folder for the files after
it, `/` alone goes back to the root, `+N` fills the drive but for N sectors. Every sector of a file is in the map, one of
zeros too, as on the cart (the cartridges' engine refuses a file with a sector that isn't); the volume's own empty sectors
are left out. `run_tests.sh` builds it and makes the images in `tests/sim`:

| Image | What is in it |
|---|---|
| `flashfs.img`, `-r` | the menu's files, two ATRs among them, one with a long name; `-r` with a folder |
| `-s`, `-m`, `-n`, `-t`, `-f` | the search's folder; eleven numbered disks; the consoles' games; a text file; an ATX, an ATR and tapes |
| `-big`, `-4m`, `-fam`, `-rand12`, `-rand30`, `-rand108` | the cartridges: the seven over 128K, Flash MegaCart 4 MB, every other type, the BIGRANDs |
| `-pick`, `-16` | images without a header and `.BIN` files; a 16K one |
| `-x` | an XEX of 135,468 bytes |

## The timed code against the cart's: `engine_identity.py`

    python3 tests/engine_identity.py REF.elf NEW.elf [name...]        # WSL, the ARM tools on PATH; REF: the previous build

With no name the list is the script's own, 36 names. It says one of four things for each function:

| Verdict | What it means |
|---|---|
| `same` | every instruction, literal and caller as the reference's (addresses in flash or RAM compared as symbol+offset) |
| `literals` | the same instructions in the same order, only literal-pool words differ, each printed `old -> new`: a place moved, the code that reads it did not |
| `callers` | the body the same, a `bl` to it from other functions, both sets printed (`literals, callers` when both) |
| `DIFF` | an instruction differs, a clone of the name exists or the name is missing (the whole diff) |

The exit code counts `DIFF`s only, so `literals` and `callers` are never accepted by the script: a task that moves a
place or a call lists the names it accepts for each, and whoever reads the output checks the names and the printed words
against that list (any literal counts, a mask as much as an address).

## Static timing: `critical_path.py`

    python3 tests/critical_path.py PREVIOUS.dis NEW.dis [name...]     # arm-none-eabi-objdump -d --no-show-raw-insn of each ELF

For each emulation loop the worst-case cycles from seeing PHI2 (or, for the 400/800 loops, sampling the bus) to driving
the data bus. With no name it takes `engine_identity.py`'s 19 loops. It ends with 1 if a loop's worst path is longer
than the base's (`SLOW`; a loop the base hasn't got prints `SLOW` with 0 as its base), or if NEW has no count for a loop
(`NONE`: not measured).
