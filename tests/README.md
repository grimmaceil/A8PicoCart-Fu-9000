# Tests

None of these need an Atari. They check the firmware's bus timing, which is
what differs between the XL/XE and the 400/800 (see
`source/Pico VSCode Project/a8_pico_cart/bus_timing.h`).

Build first: `./build.sh` (Linux/WSL, Pico SDK 1.5.1) puts
`build/a8_pico_cart.uf2` and its `.elf.map` in `build/`.

## Unit tests: `run_tests.sh`

Host `gcc` tests of `bus_timing_classify()`, the rule that tells PHI2 (XL/XE)
from RASTIME (400/800) on cartridge pin S and picks the bus sample point, and
of `atr_sio.c`, the drive behind the 400/800 ATR mode
([docs/atr-400-800.md](../docs/atr-400-800.md)): every disk command on
in-memory SD, ED, DD and 512-byte-sector images; where an image file's
sectors are (ATR headers, XFD sizes, DD images with 256-byte boot sector
slots in both layouts, read and written through those offsets); the
header's write-protect flag refusing writes and format; and the PERCOM
blocks, double-sided ones included. Of `atr_tpl.c`, which makes
the routine the SIO trap's work area gets for each command: the table in the
real boot ROM (`rom.h`) is checked, stale or damaged tables are refused, and
every routine is run in a small 6502 against a model of the data port, for
1-512 bytes at buffers on and across page edges: reads copy exactly the
buffer and nothing else, a misread byte is fetched again (three tries, then
STATUS = $8F), sends deliver the bytes and then a sum equal to the
firmware's `atr_sum6502()`; the table is version 2 (its 6-byte header and
the trap's two operands the firmware patches, `pdrv` `CMP #1` and `pprn`
`CMP #$40`; version 1, or an operand in the registers or the work area, is
refused). Of `atr_dev.c` (`test_atr_dev.c`), the ATR mode's drive list and
printer: which device is which drive for 1-4 drives; the disk swap key
(SELECT held at a D1: command after one without it rotates the list once;
held longer, other keys, other devices' commands, AW_GO = 0 and a single
drive change nothing; n swaps come back to the start); and, through
`atr_sio_command`, that each disk answers only for the drive it is in and
keeps its geometry and write protection when swapped. Auto-flip
(`atr_drives_search`, on disks kept in memory, the clock passed in): where
a DOS 2 directory ends on SD, ED and DD images with 0-64 files, and what
isn't one (the VTOC's bytes, an entry's flag, 512-byte sectors, too few
sectors, a failed read); a whole search and the next one flip, a found
file never does (not even as "the same again after a pause"), nor half a
search, the VTOC or a write in between; status and PERCOM reads and other
drives are passed over; without a directory, a probe of up to 8 reads, a
pause of 1.5 s and the probe's first sector again flip, and without the
pause, after 9 reads, after a write, or with another sector first, don't;
the empty sector: a read after a pause of a sector that is all zeros on
D1:'s disk and isn't on another flips to the first disk with data there
(past disks without, over three and four drives), and doesn't without the
pause, as the first command, after another command in the burst, with data
on D1:'s disk, with none on the others, beyond a disk's end, on a failed
read, or from a DOS 2 disk; with 256- and 512-byte sectors all of the
sector counts; only a burst's first read looks at sectors; with the retry
rule's flip at the same read it's one flip;
the clock's wrap; one drive never; round robin over three and four drives;
a directory written or a disk formatted is looked at again; and SELECT at
a retry swaps without a flip as well. The printer: a 'W'
record's text (EOL to CR LF, padding dropped, a record without EOL, 29-
and 20-byte records, tab, inverse and control characters), the 'S' status
block and refused commands (all printing goes to one file, `/PRINTER.TXT`,
appended; the line the firmware makes the file with on USB). And of `basic_rom.c`: which
file in `/BASIC-ROM` is the 400/800's BASIC (`*.rom`, then `*.bin`, then
`*.car` without its header), the README the firmware writes there, and
what the start-up stub reads from AW_SHOW (bit 1 the image, bit 2 the
menu's BASIC switch).
Of `reset_sled.c` (`test_reset_sled.c`; built every time but run only with
`SLED_TESTS=1 tests/run_tests.sh`, since its thousands of cases are slow and the
sled is done: run it when `reset_sled.c` or the menu ROM's `ResetSled` changes),
what a 400/800 gets after the
cart's reset button: the sled built from the real boot ROM is run in a small
6502 from every address a 6502 can come to it at ($A000 up to its code,
every byte of the JMPs included, and the $D5xx window), and must end at the
OS's cold start each time with I set, NMIEN = 0, one write to $D5DF made
from the stack page and no read of the cartridge after it (the test swaps
the menu's ROM in at that write, as the firmware does); ROMs without the
sled's code, with another version of it or with vectors the OS wouldn't call
are refused.
And of `menu_names.c` (`test_menu_names.c`): the menu's names in 31
characters (longer ones shortened in the middle, the extension kept), the
whole name cut to the $D5xx window's room, and the drive list behind the
menu's `>` and `<` (disk images only, no duplicates, four at most).
And of `remember.c` (`test_remember.c`): Remember's record for its two flash
sectors: its bytes and CRC, every kind of item; what isn't a record (each
single bit wrong, a write or an erase cut short at every byte, another
version, length or magic, a kind or drive count we don't have, a path
without its NUL); the newer of two, through the sequence number's wrap, and
the older one if the newer is damaged; and what is written when: the other
sector with the next number, nothing for a state that's already there or
with Remember off, and after power lost at any byte of a write the state
is the old one or the new one; and what the Pico starts with
(`remember_start`): the record's state, or after the cart's button nothing
(Remember off, no BASIC, no item, no drives), the record then switched
off by one write, and none if it was off already. The printer switch: the
record's flags bit 2 is "off", with every combination of the other
switches and with flag bits we don't know set beside it, and a record
without it (any from before the switch) reads as on; with Remember off
nothing of it is in the record; switching it is a new state, written once;
`remember_start` after the button keeps it and nothing else; and what the
Pico starts with (`printer_start`, `printer_keep_t`): after a power-on the
record's (on, without one) whatever RAM holds, after any other reset what
RAM kept, and the record's again if RAM holds zeros, ones, another magic or
a value that is neither "on" nor "off".
And of `flash_verdict.h` (`test_flash_verdict.c`): the decision table the
flash read measurement (USB serial `M`, big carts phase 0) ends with, on
tables made by hand: engine A at the lowest clock with a good address
sample point and the flash within its rating, B when direct reads don't
work or A isn't good there, a clock over the rating only when none within
is good, a marginal sample point only when nothing is good (then the
latest one), stop when nothing is clean or the path leaves under 180ns;
the margin is the next two clocks clean at the same RX delay (266 and 280
MHz are never the operating point); a failed stress read counts only when
it ran; the RX delay at a clock is the clean one with the most clean clock
steps above it, of several as good the middle one (the upper of two), a
gap in the clean delays changing nothing, and a clean delay that moves up
with the clock (200 and 216 MHz at 1-2, 232 and 250 at 2-3, 266 and 280
at 3) gives rank 1 at 200 MHz, delay 2, three steps, where the middle of
the widest run gave STOP; divider 4 doesn't count. Changing any of these
rules makes the test fail (checked by changing the header: the rating's
order, the same-delay margin, the stress read, the latest sample point,
the steps above left out of the delay's choice, the lower of two).

And of `bigcart.h` (`test_bigcart.c`): carts over 128K, phase 1
([the design](../docs/superpowers/specs/2026-11-29-bigcart1-design.md)).
The cart types (CAR 42: Atarimax 1 MB old, starts in bank $7F; 75: new,
bank 0; 30, 31, 32, 64: MegaCart 256K, 512K, 1 MB, 2 MB; 61: MegaMax 2 MB,
switched by address as the Atarimax; nothing else is one) and `cart_ram`'s
layout (up to 1 MB as it was, 239 hot sectors; over 1 MB a table of 4097
entries and 223, banks 0-5 and 15,856 bytes of 6);
each bank's base; what an access to $D5xx does (Atarimax: any access, by
its address, A7 for off; MegaCart: only a write, by its data, D7 for off;
the bank kept while off); the hot sectors (each once, the start bank's
first and all of them, then from the image's start, exactly the room, the
two functions that give them agreeing; with `cart_ram`'s 239: type 42 has
bank $7F, banks 0-12 and 7152 bytes of 13, type 75 banks 0-13 and 7664
bytes of 14, type 30 banks 0-6 and 7664 bytes of 7); the table: a made-up
image in a file with and without a header, its sectors scattered over a
made-up flash, the hot ones copied to RAM, and every byte of every bank
found through `tab[q >> 9] + q` (the start bank's never from flash; a
table entry one sector off shows as wrong bytes); the preflight's sums
(the same in one piece or many, one wrong bit changes the first, two
bytes that changed places only the second); and the counters' line for
the menu (`Big42 m7 s1 l2 t3 r12 b5021`: missed, stale, late, tight,
retried (bytes driven after their read was started again), $D5xx accesses; nothing without the magic; five digits each and
40 characters at most, the worst counters first).

And the video player's (`video.c`, `inflate.c`, `vplayer.h`; see
[the design](../docs/superpowers/specs/2026-11-29-video-player-design.md)).
`test_inflate.c`: the deflate decoder against zlib's own streams
(`video/mkinflate.py`: stored, fixed and dynamic blocks, every level and
strategy, many blocks, matches 32K back, the longest length, empty and
one-byte inputs, a picture's), each decoded with the tables kept from the
last and with new ones; every stream cut short (`INFLATE_ERR_INPUT`); a
byte too little room (`INFLATE_ERR_OUTPUT`, and nothing written past it);
and streams made bit by bit: a distance of 32,768, a stored block padded
with ones, and what zlib never makes (a distance before the start, length
symbols 286-287, distance symbols 30-31, block type 3, a stored block's
NLEN wrong, a code length code too full, a repeat with nothing before it).
`test_video.c`: the file's header (magic, version, NTSC, APAC, no fields,
no pictures, too short); a made-up clip (`video/mkclip.py`, written by the
converter's own `a8v.py`, so no clip of anyone's is in git: 47 fields, a
new picture two fields then three, one picture the same as the one
before) read field by field twice round, each field's sound, its picture
and whether it's new as `mkclip.py` says (`STEM.expect`, made without the
`.A8V`); the clip cut in a length, a sound or a stream (`VID_ERR_READ`), a
damaged stream and pictures that inflate to 5, 7,871 and 7,873 bytes
(`VID_ERR_DATA`), field 0 without a picture and a stream of 8,193 bytes
(`VID_ERR_FORMAT`; 8,192 plays), the way back to the start failing; the
four voices for every sample (volume only, adding up to round(s x 60 /
255), at most 1 apart); the fade; and the block the 6502 runs before
VID_START (JMP resync, 'A8PC' at $D5FC for the menu's reboot stub).
`video/vsim.c`, the player on a simulated Atari (below), plays the clip 12
times. And `tools/a8video/tests/test_a8v.py`, the converter's file format
(standard library only; the converter's other tests need numpy and OpenCV,
see [its README](../tools/a8video/README.md)).

## The video player on a simulated Atari: `video/vsim.c`

The real 6502 player (`vplayer.h`) runs on a small 6502 with the scan
line's timing (WSYNC; mode F's DMA: the display list, 40 playfield bytes,
refresh), against core 1's engine and core 0's loop (copies of
`cart_engines.h`'s `emulate_video` and `atari_cart.c`'s `video_run`, which
need the Pico) with the real `video.c` and `inflate.c`. `run_tests.sh`
plays the made-up clip: 600 frames; a lost VID_START, a VID_CLOCK write
lost and one counted twice, at line 0 and in the middle of a picture, each
mended within the frame after it (nothing wrong before it or after); and
each key that stops it (START, SELECT, OPTION, a key, SHIFT, fire), held
from the start as well, which mustn't stop it. Every run must go back to
the menu (the OS's cold start) with every key up and the sound faded to 0.
Each line's block must write PRIOR and COLBK in the horizontal blank before
its line, and no block run past its line; no cart read may come in the
three bus cycles after a VID_CLOCK or VID_FIELD write (core 1's time for
its work, as on a 400/800); no underruns. And what the Atari gets is the
clip's, field by field and in order: each display line's 40 bytes where
the display list (read from the cart as ANTIC reads it, at line 8 of each
frame) points, PRIOR (mode 9 or 11) and COLBK for each line, every other
field with each row's two lines the other way round, and the sound's level
on each line.

`video/run_vsim.sh FILE.A8V [FRAMES] [fault=NAME[@FRAME[:LINE]]] [key=NAME]
[held]` runs it by hand on any `.A8V` (with `FILE.expect` beside it, the
pictures and sound are checked too). What it can't do: core 0 and core 1
are copies of the firmware's loops, not the loops themselves (the bus
simulation runs the real UF2, but not a video), and the Pico's timing
isn't modelled, only the Atari's.

## Bus simulation: `sim/run_all.sh`

Runs the real UF2 in [rp2040js](https://github.com/wokwi/rp2040js) (Wokwi's
RP2040 emulator, MIT) and drives the cartridge port like an Atari, in
nanoseconds: PHI2 or RASTIME on pin S; address, S4/S5, CCTL and R/W
deliberately garbage until 140ns into PHI1; CPU write data from PHI2+100ns.
Each run checks that the cart drives the right byte from 70ns before PHI2
falls until 5ns after, never drives the bus on other cycles, captures CCTL
writes, and answers the menu's `$D5DF` command handshake.

- the menu loop on a 400/800 bus (RASTIME low 70/100/130ns, NTSC and PAL,
  slow address) and on an XL/XE bus
- the cartridge loops (standard 8K, XEGS, Atarimax, MegaCart, XEX loader),
  white box: `cart_ram` is filled with a pattern and the CPU is pointed at
  the loop
- the 400/800 ATR mode's bus loop (`emulate_atr400`, core 1's), white box,
  also at the timing margins: the boot ROM while visible and nothing while
  hidden (RD5 low), the $D5xx window (code $00-$E9, not writable) and its
  registers ($EA-$F7), the data port, and `AW_GO` (the sequence number and
  the byte written, `atr_go_arg`, as core 0 gets them), with the script
  playing core 0 through the firmware's RAM
- controls that must fail: upstream firmware, and the XL/XE loops, on a
  400/800 bus

- the menu's real first commands (READ_CUR_DIR, GET_DIR_ENTRY) against a
  real flash file system (`fs=sim/flashfs.img dirtest=N:NAME`; the image is
  built by `run_tests.sh` with `mkflashfs.c`, from the repo's own FatFs)
- names and drives on that file system (`fs=sim/flashfs.img drivetest`; one
  of the image's two ATRs has a name of 60 characters): the name as listed
  and what goes left of it (GET_DIR_ENTRY's $D522), the whole name
  (GET_LONG_NAME), ADD_DRIVE and REMOVE_DRIVE (a CAR, a duplicate and a
  missing entry refused; the list kept over READ_CUR_DIR), and
  MOUNT_ATR_400 with two drives, one, and an empty list (`num_drives` and
  `mountedATRs`' paths, read from the firmware's RAM); the BASIC switch
  (command $09: off at power-on, switched over with $D500 = 1, kept over
  READ_CUR_DIR); X=Boot (NO_CART answers 3, no drive mounted); and the
  printer switch (command $0C: on at power-on, switched over with $D500 =
  1, left alone by another parameter and by the BASIC switch), with X=Boot
  while it's off: the image has no `/BASIC-ROM`, so on a 400/800 bus
  NO_CART must answer 0 (the cart goes off) and on an XL/XE bus 3, and 3
  again on both once the printer is back on. With `activate=on|off` the
  run then sets the printer so, mounts `SHORT.ATR` as D1: and sends
  ACTIVATE_CART: in ATR mode the firmware's own patch of the trap
  (`atr400_run`) must be in `atr_win`, read from the Pico's RAM (rp2040js
  has no core 1 to serve it): `pprn`'s operand $FF with the printer off,
  $40 with it on, `pdrv`'s 1 (the offsets from the boot ROM's routines'
  table, checked against the two `CMP #` there). With the two values
  swapped both runs fail
- Remember (`fs=sim/flashfs.img rtest=NAME`, the names in `bus_sim.mjs`):
  a record placed in the flash image at $0FE000/$0FF000 before the firmware
  starts. After a power-on (`reset=por`) REMEMBER ($0A) must say "pending"
  once, with the item's name, and RESUME ($0B) start it: a cartridge (its
  bytes must then be on the bus at $A000 after ACTIVATE_CART), an XEX (the
  loader's bytes in $D5xx), the drive list (mounted as D1:, D2:), X=Boot;
  with RD5 and the menu as early as without a record (`rd5by=1
  readyby=300`); a newer record cut short or an older valid one in the
  other sector must lose; a file that is gone gives the message and the
  root folder. After a watchdog reboot (`reset=wd`) nothing is pending and
  RESUME is refused, but Remember, BASIC and the drive list are back, and
  the menu opens in the item's folder (`flashfs-r.img`, which has one),
  also when ROOT_DIR comes first. The cart's button (the RUN pin,
  `reset=run`) forgets (`rtest=button`, on both buses): with Remember, BASIC,
  two drives and an item in a folder in the record, nothing is written
  before the menu asks; REMEMBER then answers off, no BASIC, nothing
  pending, and one record is written, "off", to the other sector with the
  next number; RESUME is refused, the menu is in the root with no drives,
  and R switches Remember on again. With Remember off in the record
  (`rtest=off`) nothing is written, after the button or a power-on. Two
  controls: what a watchdog reboot keeps must fail after the button, and
  the button's test must fail after a watchdog reboot. And what is
  written (`rtest=write`): each change with Remember on to the
  other sector with the next sequence number, an unchanged state and
  everything with Remember off to neither. rp2040js can't write flash, so
  the script stands in for the firmware's `flash_remember_write` (it puts
  the record in the flash image and says it read back; once that it
  didn't, and the firmware must write again): the erase and program
  themselves are only tested on hardware
- the printer switch over resets (`rtest=printer want=on|off`,
  `rtest=prnrec`, `rtest=prnbutton`; `prnkeep=on|off|bad` puts the switch
  in RAM before the firmware starts, as the firmware that ran before the
  reset would have left it, in `printer_kept`, found through the map file).
  After a power-on it must be on whatever RAM holds; after the RUN pin
  (both buses) and a watchdog reboot what RAM kept, and on if RAM holds
  nothing whole and there is no record. Each run then switches it over and
  checks PRINTER's ($0C) and REMEMBER's (bit 3) answers, that nothing is
  written with Remember off, that with Remember on each change is a
  record with flags bit 2 for "off", that RAM has the new state, and that
  X=Boot with it off answers 0 on a 400/800 bus and 3 on an XL/XE bus. Two
  controls must fail: "on" after the button with "off" kept, and "off"
  after a power-on with "off" in RAM. With Remember on and the printer off
  in the record (`prnrec`) it starts off after a power-on and a watchdog
  reboot, with nothing written. The button with such a record
  (`prnbutton`): Remember is forgotten and the record struck out before the
  menu sends anything, the printer is what RAM kept (off; or on, if RAM
  says so), or what the record had if RAM kept nothing whole (no
  `prnkeep=`, or `prnkeep=bad`: `main()` keeps the record's in RAM before
  it strikes the record out), and R then writes it into the new record
- carts over 128K (`fs=sim/flashfs-big.img bigcart=30|31|32|42|61|64|75`; the
  image has seven made-up CARs of those types (8 MB), made by `run_tests.sh`, each payload
  byte a function of its place, so no cartridge of anyone's is needed). The
  simulation first scatters the file system's flash sectors (and rewrites
  the map), and puts a model of the flash interface in place of rp2040js's
  stub (the SSI's registers; an uncached XIP read takes 20 flash clocks
  times the divider and 13 cycles; `bcbad`: a wrong bit now and then at the
  fast divider). Then the menu's READ_CUR_DIR and OPEN_ITEM on the CAR, as
  RETURN does:
  - the preflight must read exactly the image's bytes that aren't kept in
    RAM at divider 2 (139,792 of 256K; 926,720 of 1 MB), four times
    (`BIGCART_PREFLIGHT_PASSES`), with no flash code
    running meanwhile and the SSI enabled and disabled only with interrupts
    off, and leave the SSI as it was;
  - on an XL/XE bus OPEN_ITEM then answers 1 and ACTIVATE starts the
    engine: divider 2 and RX delay 2 from then on, never a flash read at
    another divider, never flash code. The script is the cartridge's user:
    the start bank's vectors and bytes (type 42 from bank $7F, 75 and 30
    from bank 0), then a tour of banks kept in RAM and banks read from
    flash, each with a read in the cycle right after the switch, random
    reads (the MegaCart's both halves), reads back to back over a file
    sector's end (and from $9FFF on to $A000), a write to the cart's
    addresses (never driven), the same bank set again and two switches in
    a row; a MegaCart read of $D5xx (nothing changes); the cart off (its
    addresses never driven, though the script's S5 goes low as a 400/800's
    would) and on again; an address that changes while a byte from RAM is
    driven (the new byte must be there in time); and five stale reads: the
    address leaves the cartridge while a flash byte is being read, nothing
    may be driven, and `bigcart_stats` in the Pico's RAM must then say
    exactly 5 stale reads, the script's number of bank switches, and no
    missed or late byte;
  - `bcacct`, on a bus far too late for flash bytes (`tads=260`): the
    reads are wrong, and the run passes if the counters account for every
    cycle whose byte was wrong or not there in time (missed + stale, less
    the script's five, + late + tight: 243 of 243 cycles for the MegaCart,
    218 of 218 for the Atarimax). The control `bcacct=nomiss`, the same
    without "missed", must fail (15 of 243): a byte that comes after PHI2
    has fallen passes the stale check and was counted nowhere before;
  - `bcreuse`: READ_CUR_DIR between OPEN_ITEM and ACTIVATE puts the
    directory where the cart's table was; ACTIVATE must then be refused
    (`Ignored cmd FF`) and the flash stay at its own divider;
  - `bcbad`: OPEN_ITEM answers 4 with `Big cart: flash check failed`, the
    menu answers again at its own divider; the control, the same flash
    with the cart expected to start (`bcwant=run`), must fail;
  - a 400/800 bus: 4 with `Carts over 128K: XL/XE only`, no SSI access.

  The types on `bc_run_16k` (31, 32, 64 by the byte written, with 5, 6 and
  7 bank bits and the unused bits of the byte set at random; 61 by the
  address of a read or a write) run the same script: 31, 32, 64 and 61 on
  the engine bus, 61 also at `tads=140`; controls at `tads=180` (31, 61);
  the hot banks on the garbage bus (31); the counters' accounting at
  `tads=260` (64) and its control (61). A 2 MB run takes some minutes: its
  preflight is four passes of 1.98 million flash reads.

  The messages are read from `bigcart.h`. The bus for the engine runs:
  `s5clean` (the selects follow the address, as the XL/XE's MMU makes
  them: none is active while the address changes, or the same one stays
  if this cycle and the last select the same thing) and `settle=20` (the
  address keeps the last cycle's value until 20 ns before it is valid:
  a 6502's address lines change together), with `tads=100`, NTSC and PAL,
  and `tads=140`, the latest that passes. Two controls must fail, with
  flash bytes late: `tads=180`, and the simulation's usual bus, where
  address and selects are garbage from 20 ns to `tads`; on that bus only
  the banks kept in RAM are asked for (`bchot`, at `tads=140`), and pass.
  So what these runs show is the engine's logic, and that a flash byte
  needs the select early: not that an 800XL's is early enough.
  `bcimg=FILE` (with `bcidx=`, `bcfiles=`) runs a CAR of your own instead:
  the bus must then show that file's bytes, and `fs=` must be a file
  system with it. `mkflashfs` leaves all-zero sectors out of the map
  (they read as zeros), which the firmware refuses for a big cart
  (`Big cart: file not in flash`: on the cart every sector a PC wrote is
  mapped), so an image with such sectors needs them mapped. Done by hand
  on 2026-11-29 with three of the user's images (Prince of Persia as
  MegaCart 256K and as Atarimax 1 MB, WUDSN's Atarimax unit test): the
  same script, every byte right; not in `run_all.sh`, the images aren't
  ours to commit
- the engine's counters on the menu's row 6 (`scan bigstats` on an XL/XE
  bus): placed in `bigcart_stats` before the firmware starts, they must be
  the bus timing scan's map after the cart's button (`Big42 s1 r22 l3 t4
  b55` as first built; now `Big42 m6 s1 l3 t4 r22 b55`), and after a power-on the map must be the usual `XL/XE: PHI2
  timing, no scan`
- the 800's slower CCTL decode (`cctl=ns`) and an Atari clock that starts
  late or settles (`clockstart=ms`, `wobble=ms`), or never starts
- power-up: RD5 rises first thing in `main()` (`rd5by=ms`) and stays high
  until the menu is served (`readyby=ms`), even with no Atari clock
  (`readyonly`: stop there). `reset=por` makes it a power-on (the firmware
  then measures the bus until 200ms after boot); the default, `reset=run`,
  looks like the RUN pin (rp2040js doesn't model CHIP_RESET); `reset=wd` a
  watchdog reboot after a power-on
- `badcmd`: ACTIVATE_CART ($FF) with nothing chosen, as a misread command
  byte would be, must be refused with a message, not switch the cart off
- the reset sled: after the RUN pin (the cart's reset button; `reset=run`,
  the default) on a 400/800 bus, RD5 must stay low until the cart serves
  (not before 1 ms), the sled's bytes must be read at $A000-$BFFF and
  $D5xx, other CCTL writes change nothing, and after the write to $D5DF the
  menu must be served within 20 bus cycles. Every 400/800 run without
  `reset=por` starts that way; `sled` reads more of it (also at the timing
  margins) and forces it, so `sled reset=por` must fail: after a power-on
  the menu is served at once. An XL/XE bus gets the menu at once

Each run's script starts once the menu loop has started (`cart_d5xx[0]` =
$11, found through the map file); without a map file (the upstream
control), once RD5 goes high.

Needs Node 18+. The first run installs rp2040js and downloads the RP2040 B1
bootrom data from the rp2040js repository (`sim/bootrom.ts`, not committed).
Put an upstream build at `build/baseline/a8_pico_cart.uf2` to include the
upstream control (checked against upstream's own `rom.h`, from git).
`node sim/bus_sim.mjs <uf2> <xl|ras> <expect-pass|expect-fail> <map>` also
takes `tads=` (address settle, ns), `td=` (RASTIME low, ns), `period=`,
`setup=` (when data must be on the bus), `cctl=`, `clockstart=`, `wobble=`,
`readyby=`, `rd5by=`, `readyonly`, `reset=`, `badcmd`, `prnkeep=`, `activate=`, `maxms=` (simulated time limit), `rom=`
(another `rom.h`), `fs=`, `dirtest=`, `engine=NAME[:arg]` and `fn=`, and for
big carts `bigcart=`, `bcbad`, `bchot`, `bcwant=`, `bcacct`, `bcreuse`, `bigstats`, `s5clean` and
`settle=`, to probe margins and reproduce problems.

What the simulation can't do: rp2040js isn't cycle-exact and models no
analogue effects or flash timing; it can't emulate flash writes (only
`usb_sim.mjs` below does the firmware's writes itself); and it only knows
the bus timing you give it. A bus where CCTL settled with the address
passed here while a real 800 hung, until `cctl=` existed.

## On USB: `sim/usb_sim.mjs` (in `sim/run_all.sh`)

Runs the firmware on USB (no Atari clock) in rp2040js, sends it `M`, the
flash read measurement (big carts phase 0, docs/400-800-PORT.md), or with
`cmd=F` the flash read test, and checks the report. rp2040js's SSI is a
stub, so the script has a small model of the flash interface: the SSI's
registers, direct transfers (CTRLR1 + 1 frames of 8 or 32 bits, an answer
after the transfer's clocks times the divider), memory-mapped reads through
the uncached window (20 clocks times the divider), boot2's and the boot
ROM's standard SPI, and the firmware's flash writes at its start on USB
(the files it makes) done on the image. Every run checks: the report to
its end; no flash code while the SSI is off its normal setup or the chip
out of its continuous read mode; the SSI enabled and disabled only with
interrupts off; the SSI (CTRLR0, CTRLR1, SPI_CTRLR0, divider, RX delay),
`clk_sys`, the watchdog and the pins back afterwards and the main loop
going on; D0-D7 the only pins driven, from the SIO and the PWM, and only
with nothing plugged in; for a refused run, no SSI access at all; a flash
set up again only when the model made it leave its mode; after a run to
its end, nothing left out for the next; after a stopped run, what the last
one left out kept.

The 19 runs: all clean (engine A); a clean RX delay that moves up with the
clock (1-2 below 232 MHz, 2-3 from 232, 3 from 266: the summary's `200 MHz
d1-2: d2 ... +3`, and engine A at 250 MHz, RX delay 3, two steps, marginal
by the model's times, where the middle of the widest run said STOP); direct
8-bit reads giving no answer or the wrong bytes (engine B); errors over a
flash clock of 110 MHz (stop); errors only while D0-D7 switch, which only
the stress read finds (stop); the chip leaving its continuous read mode
over 130 MHz (set up again, the run goes on) and staying out (the watchdog
reboots the Pico; `?` afterwards says where, and leaves the clock for the
next run, watchdog scratch 2); a run after such a reboot at 266 MHz (266
and 280 left out, the summary reached); direct 8-bit reads that leave the
chip out of its mode for good (a reboot in `(1)` at the USB clock: `?`
names the direct reads, and the next run leaves them out, scratch 2 bit
15), and a run after that (`(1)` left out, engine B); a run stopped by a
key after a reboot at 266 MHz (the skip kept); the bus with an Atari that
is on (refused), one that is off (no stress read), parts on the Pico's
board on GPIO 24 and 25 (the stress read runs), and an Atari switched on at
the first divider-2 setting (pin S moves before the stress read: the run
stops, D0-D7 never driven); a key (stopped, no summary) and a CR alone (the
run goes on); and `F`, with its reference in `cart_ram`.

`node sim/usb_sim.mjs <uf2> <map>` takes `cmd=M|F`,
`bus=free|board|connected|powered|later`, `d8=ok|none|garbage|desync`,
`maxmhz=`, `dly2=A,B` (the RX delays that read right at divider 2) or
`dly2=A,B/232:B,C/266:C` (from clk_sys 232 MHz B and C, from 266 MHz C),
`noise=`, `desync=`, `stuck`, `skip=MHZ|direct`, `key=N[:cr]`, `reads=` (stress reads each way per
setting, 16384 by default), `xfer=` (cycles a transfer takes besides its
clocks), and `want=REGEX` / `not=REGEX` on the report. What it can't show:
anything about the real flash chip or SSI. Its times are the model's, and
the verdicts it reaches (marginal, stop) come from them; every rank of the
decision table is in `test_flash_verdict.c` instead. Each run takes about a
minute.

## Test cartridges over 128K: `mkbigtest.py`

    python tests/mkbigtest.py [--out DIR] [--types 42,61] [--spoil TYPE:BANK:ADDR]

Windows or Linux with MADS (`$MADS`). Writes `BIGTEST<type>.CAR` for each
big cart type (42, 75, 30, 31, 32, 64, 61) into `build/bigtest` (not
committed). `bigtest/bigtest.asm` is the 6502 program, assembled once per
type (the bank from an address or from a byte written; 8K or 16K banks;
the number of banks): it runs from RAM with interrupts off and walks every
bank for ever, checking each as the script's header says: the switch made
by code in the cartridge with the next opcode from the new bank, a call
into the bank, every pattern byte ((low address byte EOR bank) + high
address byte), the code area's sum; ANTIC shows eight lines of the current
bank's pattern. docs/400-800-PORT.md, "Our own test cartridges", has the
screen. `--spoil 31:1b:9234` flips one bit, for a control.

`--rand` makes the random-access test instead, `BIGRAND<type>.CAR`
(`bigtest/bigrand.asm`): 256 rounds a pass from a seed shown on the
screen, each a random bank, that bank's own generated routine (about 1700
instructions of straight-line code, worked through by the script as it
writes it so that it ends with A = bank EOR $5A), 256 checked reads at
random addresses, and hops between banks by code in the cartridge;
`--start-pass N` to repeat a seed. Checked as the other: every type in
Altirra's own cartridge emulation with all counts 0, a spoilt pattern byte
caught at its bank and address, every byte of each image right through
the firmware's engines in the bus simulation, and that run failing with
`tads=180`.

Checked by hand on 2026-11-30, not in a suite (Altirra with its own
cartridge emulation is not part of `run_all.py`, which models our cart):
every type in Altirra 4.40 on a 64K 800XL ran its passes with all three
error counts 0, and the spoilt image counted one error a pass at bank $1B,
$9234; and each image through the firmware's engines in the bus simulation
(`bus_sim.mjs bigcart=T bcimg=build/bigtest/BIGTESTT.CAR fs=` an image
made by `mkflashfs` from that CAR): every byte right.

## RAM-only check: `ram_only.sh`

WSL/Linux, after `./build.sh`. The flash read measurement changes the SSI's
setup and reads flash at trial settings from RAM; a call or a literal into
flash there would hang the Pico or run garbage (USB `F` once did,
docs/400-800-PORT.md's test log, `370fd65`). In the build's disassembly,
every `fm_*` function in RAM, and the 14 that must be there, may call only
RAM (`bl`, and not through a linker veneer, which may jump on to flash),
call through a register only in `fm_leave` (the boot ROM and
boot2's RAM copy), and hold no flash address but the uncached window's
base. The control: `fm_sweep_line`, flash code, must fail the same check.
The same rules for `bigcart.c`'s `bc_*` functions, which run with the flash
at clk_sys/2: `bc_ssi`, `bc_leave` (the one that may call through a
register) and `bc_preflight` for the check before a big cart starts,
`bc_enter` and the engines `bc_run_s5` and `bc_run_s4s5` (assembly: their
local labels aren't symbols, so each is one body in the disassembly) while
it runs (and `bc_run_16k`). 21 functions in all.

## Flash file system images: `mkflashfs.c`

`mkflashfs out.img file...` builds the cart's flash file system (flash_fs's
sector map at 1MB plus a FAT volume made by the repo's FatFs) on a PC, for
`bus_sim.mjs fs=`. An argument ending in `/` makes a folder for the files
after it. `run_tests.sh` builds it and makes `sim/flashfs.img` and, with a
folder, `sim/flashfs-r.img`.

The emulator is instruction-accurate, not cycle-exact, and doesn't model the
analogue side (bus capacitance, buffer delays beyond the fixed setup
allowance), so a pass here is evidence, not proof: the real test is an
Atari 400 or 800.

## XL/XE unchanged: `xl_identity.sh`

WSL/Linux, after `./build.sh`. Builds upstream (`fb0b361`) once into
`~/a8pc-upstream-build` and compares every bus loop upstream has
(`emulate_*`, `feed_XEX_loader`) with this build, instruction by instruction,
with addresses normalised. `emulate_microcalc` is the one expected
difference (no `% 5`, see docs/400-800-PORT.md).

## Static timing: `critical_path.py`

Reads `arm-none-eabi-objdump -d` output and reports, for each emulation loop,
the worst-case cycles from seeing PHI2 (or, for the 400/800 loops, sampling
the bus) to driving the data bus.

## The ATR mode in Altirra: `altirra/run_all.py`

Windows, with [Altirra](https://www.virtualdub.org/altirra.html) (4.40) and
your own OS ROMs in `altirra/roms` (see its README; nothing is committed),
found by CRC: the 400/800 OS rev. A and B, NTSC and PAL, and the XL/XE OS
rev. 2 or 3. Missing ones are skipped.

    python tests/altirra/run_all.py --rom build/rom/A8PicoCart.rom [--osdir DIR] [--games DIR] [--only TEXT]

Runs the boot ROM's real 6502 code against the real OS ROMs, with an Altirra
custom device (`altirra/a8pc400.atdevice.in`) modelling the cartridge. The
test disk (`altirra/atrtest.asm`, built by `altirra/mkatrtest.py` as SD, ED
and DD images) boots through the SIO trap and checks SIO through it, then
again after a warm start:
- on an 800 at 16K to 48K, with each 400/800 OS;
- on an 800XL with the XL OS (64K, BASIC on at power-on, as when a user
  switches on): every machine uses the trap, and the cart's start-up stub
  must turn BASIC off, also through the RESET pass;
- from the menu, on an 800 and an 800XL (the menu must open the ATR and
  mount it for the trap, and the disk must then boot);
- from the menu with a file name of 50 characters ("menu names drives", on
  an 800): left alone, the menu must fetch the whole name, scroll the line
  to the name's end (the screen is saved then) and put the short form back;
  then INSERT must show `D1:` left of the name, CLEAR take it away, `>`
  put it back, and RETURN boot the disk. The
  model's menu answers GET_LONG_NAME, ADD_DRIVE and REMOVE_DRIVE for this;
- the menu's timing and diagnostic lines ("menu diagnostics key", on an
  800). They are hidden until `?` (SHIFT and `/`) is pressed in the menu,
  and `?` hides them again (how to read them:
  [../docs/400-800-PORT.md](../docs/400-800-PORT.md#reading-the-diagnostics)).
  The run has a copy of the ROM with a banner where the firmware writes
  its own (the 22 characters before "Electrotrains 2023" in the ROM), and
  the model's menu answers the bus timing scan with a map at $D560, blanks
  the banner at the first command (the firmware changes it with every
  command) and has a file name long enough for its whole form to go over
  the map in the window. The screen is saved before `?`, after it and
  after a second `?`: row 4 must have " Fu 9000 M.Grimm 2026 " in
  inverse and the credit, and row 6 nothing; then the banner as the ROM had it at the menu's
  start, and the scan's map on row 6; then as at first. The logo, the
  list's header, the switch line (row 22) and the help line
  must not change, and RETURN must then boot the disk;
- the menu's fixed rows, in every run that saves a screen
  (`run_altirra.fixed_rows`): row 0 is the logo's first line and nothing
  else, row 22 the switch line, ` Option=BASIC   P=PRINTER   R=REMEMBER  `,
  with exactly the words of the switches that are on in inverse, row 23
  the help line, `Ret=Run </>=Drive B=Back X=Boot Esc=Find`, in inverse;
- the printer switch. "menu P key, printer off" (on an 800): P is pressed
  three times, and the switch line must show PRINTER in inverse at the
  start, in normal video after the first P, in inverse after the second
  and in normal video after the third, with PRINTER ($0C) sent each time;
  RETURN then boots a test disk that prints. The "printer off" test disk
  runs start with the model's switch off (`run()`'s `printer_on=False`;
  800 OS rev. A and B and 800XL with two drives, 800 with 16K, and a disk
  that doesn't print). In all of them P: must reach the real SIO bus and
  nothing else may change: the model prints nothing and sees no P: command
  through the trap; the trap's printer compare, read from the window at
  the end, is $FF (in every other test disk run it must be $40); CIO's
  status for the disk's OPEN of P: (the test disk keeps it, `RES_PRN`) is
  138 in both passes, the timeout of a bus with no printer, where it is 1
  with the switch on; on OS rev. A and B a breakpoint at SIO's own exit
  ($EA0D), which the trap never comes to, sees P: command frames
  (`A8PC_REAL_SIO_P`; with the switch on it must see none); the test
  disk's only failures are the printer's (codes 18, 19, 19, 19 per pass);
  and D1: and D2: still come through the trap, with no D1: frame at SIO's
  exit. Altirra has no printer on its bus here, so this shows where P:
  goes, not that a printer prints: that needs the real thing;
- from the menu with two files ("menu two drives", on an 800): `>` on the
  second (the test disk), `>` on the first (a data disk) and RETURN on the
  first; on the way `+` must do nothing, `-` move the highlight up, and `<`
  remove the last drive. The drive list must be what ATR mode serves, as in the firmware
  (`mount_drives`, `atr400_run`): the model's menu directory is its images,
  and its ATR mode has the list's drives in the list's order, so the test
  disk must boot as D1:, find the data disk in D2:, and the trap pass two
  drives on (`pdrv` = 2);
- with BASIC switched on (the cart's switch: the model starts with it on,
  or, in the "menu ... BASIC on" runs, OPTION is tapped in the menu, with a
  copy of the ROM whose menu reads a RAM byte for CONSOL; "BASIC" must then
  be in inverse on the switch line): an 800XL must keep its own BASIC, and the
  OS start it after the boot, whether or not the cart has an image; a
  1200XL (Altirra's, with the XL OS: no BASIC of its own) and an 800 (48K
  and 16K) must start the image in the cart's `/BASIC-ROM` (a stand-in
  cartridge, `fake_basic`: no BASIC is distributed with the tests); without
  an image, or with the switch off, the test disk must run as before;
- X=Boot from the menu ("menu X", on an 800 with 48K and 16K, and an
  800XL): ATR mode must start with no drives (`pdrv` = 0), no command come
  through the trap (on the 800 the OS's boot must be seen on the real SIO
  bus), the trap be in VIMIRQ, and BASIC follow the switch: off, the OS
  ends in its no-disk state with BASIC off; on, the OS starts BASIC (the
  XL's own, or the cart's image on the 800). With "printer off" the
  cartridge has only BASIC left to serve. "cart off" runs (800 OS rev. A
  and B, 48K and 16K, with BASIC off, and with BASIC on but no image): the
  model's NO_CART answers 0 and ACTIVATE takes the cartridge away, as the
  firmware does (`A8PC_OFF`); no ATR mode may start, no window be at
  $D5xx, nothing come through the trap, VIMIRQ and DOSINI not point into
  $D5xx, RAMTOP be the machine's whole RAM, and the OS's boot be seen on
  the real SIO bus. With BASIC on and an image on the 800, and on the
  800XL with BASIC off and on, ATR mode must start as with the printer on,
  the trap's printer compare $FF;
- two test disks, the second in D2: ("two disks"), and the two ways to get
  it into D1:. The swap key ("swap key", with a copy of the ROM whose trap
  reads a byte of the test disk's for CONSOL): SELECT up, held, held, up,
  held at five reads. Auto-flip ("auto-flip"): the test disk reads D1: as a
  program that asks again for what it didn't find, on disks with DOS 2
  directories (a file search that starts again) and without (a short read,
  a pause of 110 frames, the same read), and as programs that don't (a
  found file, a write in between, no pause, a long read). The empty
  sector ("empty sector auto-flip"): two disks, each with sectors of zeros
  where the other has data, read after a pause and without; controls with
  the sector empty on both disks, with one drive, from a disk with a DOS 2
  directory; and double density disks with the data in the second half of
  the sectors. D1:'s disk must
  change where the firmware's rules say (`atr_dev.h`), with one drive
  never, and in every other run the model must not flip at all;
- with a write-protected image ("write-protected", on an 800 and an
  800XL): the model takes the ATR header's write-protect flag (byte 15 bit
  0) from each image, as the firmware does (`atr_sio.c`; `make_device`'s
  `wprot`, `wprot2`). The protected drive's status byte 0 must have bit 3,
  each write to it be answered $90 (SIO's device error; DOS's error 144)
  and its data not be on the disk afterwards, while its reads work: the
  test disk reports exactly those failures. With D2:'s image protected and
  D1:'s not ("two drives, D2: write-protected"), D1: must still be
  written. Every other run has unprotected images, and every write must
  work there;
- Remember ("remember ..."): the model starts as the cart does after a
  power-on with Remember on and something remembered. With no key pressed
  the menu must show "REMEMBER" in inverse on the switch line and "Starting" with the item's
  name on the list's first row, send RESUME, and go the way RETURN on the
  item would: a small test cartridge must run, a small XEX be loaded by the
  menu's loader and run, a two-drive list boot the test disk as D1: with
  the data disk in D2: (each on OS-A, OS-B and the XL OS), one disk boot,
  X=Boot start ATR mode with no drives. A file that is gone: the cart's
  message, a key, then the directory, Remember still on. Remember on with
  nothing pending (as after a watchdog reboot): the directory, nothing
  started. And R in the menu: "REMEMBER" goes to inverse beside "BASIC"
  and "PRINTER", and back. With "printer off" the model starts as with a
  record that has the printer switch off: the switch line shows it
  (nothing pending), a remembered disk that prints starts and prints to
  the real SIO bus, and a remembered X=Boot switches the cartridge off.
  The flash reset ("menu flash reset, remember on, printer off"): the model
  starts with Remember and BASIC on and the printer off, and the menu is
  sent to its flash reset prompt at the trigger test (`check_trig`: the
  trigger isn't held in Altirra) with R waiting in CH. The switch line
  must show BASIC and REMEMBER before, and PRINTER alone after; the menu
  must send $0A, RESET_FLASH ($F0), $0A again, then read the directory.
  The model answers REMEMBER ($0A), RESUME ($0B) and RESET_FLASH (Remember
  and BASIC off, the printer on) for this; the flash record is the
  firmware's (the unit tests and the bus simulation);
- cartridges over 128K ("big cart" runs; the model's `BIG`: the menu's one
  file is such a cartridge, and OPEN_ITEM answers as the firmware's
  `load_file` does). On an 800XL RETURN must load it and the cartridge
  run: a test cartridge of four 8K banks (`test_big_cart`; the model banks
  it as an Atarimax, by any access to $D5xx, and starts in the last bank)
  that copies a routine to page 6, maps banks 0 to 3 and reads each one's
  first byte, takes the cartridge off with a write to $D580, reads $A000
  again, maps bank 3 once more and writes "BIG!": the four bytes must be
  the banks', the byte read while off none of them, and no error on the
  screen. With the preflight failing (`BIG` = 2) on the 800XL, and on an
  800 with OS rev. A and B, the firmware's message (`Big cart: flash check
  failed`, `Carts over 128K: XL/XE only`: both read from `bigcart.h`) must
  be on the screen's row 9, a key must bring the list back with the menu's
  fixed rows whole, OPEN_ITEM must have been sent once and the directory
  read again, and no cartridge may have started. This is the menu's 6502
  side; the firmware's own choice of answer is in the bus simulation;
- with a byte of one sector's data spoiled in the model, on its way to the
  6502 (reads of sector 100) or from it (the test disk's write), once per
  command or every time: the trap's sums must catch it. Once: the test disk
  passes and the data went over the bus a second time; every time: those
  commands end with $8F (SIO's checksum error) after three tries, and the
  test disk reports exactly those. On an 800 (OS rev. B, SD and DD) and an
  800XL.

- the cart's reset button (`altirra/resetbutton.py`, "reset button" runs;
  the game is `altirra/resettest.asm`, built as a boot disk, an XEX file
  and a cartridge). The model's button (a write of $B7 to $D7FF, by the
  game or the debugger) takes the cartridge away for 250 ms (RD5 low,
  nothing at $A000 or $D5xx), 20 ms more for the Pico's boot, then serves
  what the firmware serves: on an 800 the reset sled, until its code writes
  $D5DF, then the menu; on an 800XL the menu. In most runs RESET follows 40
  frames later. A run passes when the 6502 is in the menu's main loop with
  the directory on the screen, and no jam opcode came up on the way. On an
  800 (OS rev. A and B): a disk game (plain; running at $B000; with its VBI
  routine at $B100; with timer IRQs that start after the button), an XEX
  game (also one that fills page 6, where the menu's wait code was), a
  cartridge game (in its ROM, with a VBI routine there, or running in RAM),
  X=Boot and the menu itself; on an 800XL a disk game, an XEX game, a
  cartridge game and X=Boot. Three controls have the model behave as the
  firmware before the sled (RD5 high while it boots, then the menu's ROM at
  once) and must fail: the XEX game with page 6 filled, the cartridge game,
  and the disk game with the VBI routine at $B100. On an 800 every run also
  fails if the 6502 runs the menu's ROM from where the program was (in
  $A000-$BFFF after the menu's ROM came back without the sled, before
  RESET): that is the cartridge game control's cause, and where it leads
  depends on the menu's bytes there (a jam at $000B with the menu ROM of
  `16302bb`, through to the menu after RESET with `printer-keys`'s), so the
  control fails on the cause, whatever the ROM. The button forgets
  Remember ("Remember on" runs, 800 OS rev. B and 800XL): the model starts
  with Remember and the BASIC switch on, the XEX game is started and
  presses the button, RESET follows; the switch line must show both before
  the game, neither in the menu that comes back, and "REMEMBER" alone of
  the two after R is pressed there, and the menu must have asked ($0A) once
  when it came back and once at R. The printer switch is the one the
  button keeps: "PRINTER" must be in inverse on all three screens, and in
  the "printer off" runs, where the model starts with it off, in normal
  video on all three (the model's button leaves the switch alone, as the
  firmware's RAM does: the bus simulation has the firmware's side). The model's `$D7FE`
  (where the button's sequence has got to) and `$D7FD` (frames since the
  cartridge served again) are for the harness's breakpoints.

The model has one cartridge (`game.rom`, `run()`'s `game_rom`) and one XEX
file (`xex.bin`, `xex`: the file behind its 4-byte length in whole 256-byte
pages, served through $D5xx as the firmware's `feed_XEX_loader` does), and
ACTIVATE starts whichever was chosen. The Remember runs choose them with
RESUME (`pending`); in the reset button runs the XEX is the menu's file,
chosen with RETURN (`xex_in_menu`: OPEN_ITEM answers "an XEX"), and the
cartridge runs from power-on (`cart_runs`).

The test disk also reads and writes with DBYT = 300, for the trap's
routines for 257-512 bytes. The model (`make_device`'s `corrupt`,
`wcorrupt`: 0 off, 1 once, 2 always; `csec`: the sector) flips bit 0 of
byte 5 of that sector's data, and counts in two free bytes of its window,
which the harness reads at the end of a run (`win.bin`): $D5DC, the times
the 6502 read a command's data again; $D5DD, the times the model asked for
a write's data again. Ordinary runs fail if either isn't 0.

`--games` adds your own boot disks (25 seconds each, a screenshot each).
That only shows whether each disk command succeeded; games that crash later
pass. For a real comparison use the survey:

    python tests/altirra/survey.py --atrs DIR [--secs 45] [--first N --last N] [--out DIR]

It boots each disk through the trap and from a plain drive (no cartridge),
on an 800 with OS rev. B, for the same time, screenshots both, and lists
the disk commands served, those that went past the trap, where the 6502
was at the end, and whether either run's CPU stopped (a jam opcode; both
runs have the debugger on). `altirra/shotsheet.ps1` then puts each pair of
screenshots side by side, 8 disks per sheet. A disk that stops from the
plain drive too is the image or the game. Results:
[../docs/atr-survey.md](../docs/atr-survey.md).

Altirra runs minimised, in portable mode with its own settings file, and is
stopped if an error box appears. `build/rom/A8PicoCart.rom` and `.lab` come
from MADS (`mads A8PicoCart.asm -o:... -t:...`); `$ALTIRRA` and `$MADS`
locate the tools. Altirra checks the 6502 and OS side only: it knows nothing
of the cartridge's real bus timing.
