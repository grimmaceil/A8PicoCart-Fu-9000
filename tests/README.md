# Tests

None of these need an Atari. What each suite checks and how it is told apart from one that only ran:
its controls, which must fail. **How to run them all, and which must pass before a build goes on the
cart: [../docs/DEVELOPMENT.md](../docs/DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart).**

Build first: `./build.sh` (Linux/WSL, Pico SDK 1.5.1) puts `build/a8_pico_cart.uf2` and its
`.elf.map` in `build/`.

| Suite | Section |
|---|---|
| Unit tests on the PC | [run_tests.sh](#unit-tests-run_testssh) |
| Videos and the consoles' games on a simulated Atari | [vsim](#the-video-player-on-a-simulated-atari-videovsimc), [the real UF2](#the-video-player-on-the-real-firmware-simvideo_simmjs) |
| The NES's emulator on the PC | [`nes/test_*.cpp`](#the-video-player-on-the-real-firmware-simvideo_simmjs) |
| The Game Boy's and the 2600's cores | [cores](#the-game-boys-and-the-2600s-cores-coresrunsh) |
| The Atari 5200's session, the pads | [`test_a52.c`, `test_vpad.c`](#the-game-boys-and-the-2600s-cores-coresrunsh) |
| The Master System's core and its Z80 | [sms](#the-master-systems-core-smsrun_smssh) |
| The music's cores, its session and its pictures | [music](#the-musics-cores-musicrun_sh) |
| The real UF2 on simulated buses, and on USB | [sim](#bus-simulation-simrun_allsh), [USB](#on-usb-simusb_simmjs-in-simrun_allsh) |
| The 6502's side in Altirra | [altirra](#the-atr-mode-in-altirra-altirrarun_allpy) |
| All of these on other machines | [the bench](#the-bench-benchpy) |
| The built code itself | [RAM only](#ram-only-check-ram_onlysh), [stack](#stack-room-stack_roomsh), [identity](#the-timed-code-against-the-carts-engine_identitypy) |

A part marked "(branch `name`)" came from that branch; all of them are merged but `xl-robot` (given up). What
changed in the tests from version to version: [at the end](#what-changed-by-version-history).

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
refused). **(Branch `formats`.)** Of `atx.c` (`test_atx.c`), ATX (VAPI) images: on the made-up
protected disk `mkatx.py` writes (no program of anyone's: a single density
disk whose track 5 has a sector twice, half a turn apart, and one with a
CRC error, track 6 a sector that isn't there and one without data, track 7
a weak, a long and a deleted sector), the parser, and the turning disk with
the clock passed in, against times worked out by hand: a plain sector just
missed and just caught, the seek, which copy of the duplicate comes when
(back to back the two take turns), the four tries at a bad sector, two
turns for a missing one, weak bytes new at every read, the status
command's bytes after each, writes and format refused, files cut short or
full of rubbish, and double and enhanced density. `atx_replay.c` then gives
`atx.c` the reads the Altirra test program made of that disk through the
model of the cart (`atx_altirra.trace`, written by `altirra/formats.py`:
copy its `atxtest.trace` there when the model or the test program
changes): the firmware must read the same copy of every sector with the
same status, and answer no later than the model did. That ties the model
the 6502 side is tested with to the firmware's own code. Of `atr_dev.c`
(`test_atr_dev.c`), the ATR mode's drive list and
printer (as on branch `menu-disks`, where the list has ten disks and D1:
alone changes its disk; on `main` four drives, the whole list rotating at
a swap): which device is which drive for 1-4 disks, and for 5-10 (four
drives, D5: and up nobody's); the disk swap key
(SELECT held at a D1: command after one without it puts the list's next
disk in D1:, once;
held longer, other keys, other devices' commands, AW_GO = 0 and a single
disk change nothing; n swaps come back to the start; D2:-D4: keep their
disks: in every check of D1:'s disk the other three drives must have the
list's disks 2-4); and, through
`atr_sio_command`, that a disk answers for D1: when it's there, keeps its
geometry and write protection, and that D2: reads what D1: wrote when both
have one disk. **The ten-disk list** (branch `menu-disks`; `test_many`), each with 1, 2, 4, 5
and 10 disks: SELECT takes D1: through every disk in the list's order and
from the last to the first, while D1:-D4: answer with their disks' own
bytes and D5:-D8: don't answer; the DOS 2 search does, each disk with its
own directory end, looked up once per disk (ten kept); the retry rule
does; the empty sector goes on to the first disk after D1:'s that has data
(with ten: 8 on and round, 9 on, 1 on from the tenth to the first, past
two empty disks, never back to an earlier one or to a disk the list
doesn't have, and with data on none each disk is looked at once); and a
save disk in D2: stays through 40 mixed steps of all four. Its controls
(`atr_dev_controls.sh`, run by `run_tests.sh`): the test must fail for six
wrong drive lists, each `atr_dev.c` with one line changed (D1: round the
four drives only, D2: moving too, the empty sector's search from disk 2
or over the drives only, directory ends kept for four disks, a single disk
that swaps). Auto-flip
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
block and refused commands (on `main` all printing goes to one file,
`/PRINTER.TXT`, appended); **(branch `printer-reader`)** the print files (`/PRINTER/TEXTFILEnnnn.TXT`,
a file per print): a number's path and a name's number (any case; three
or five digits, other names and extensions and FatFs's short names
aren't print files), the next number (1 in an empty folder, the highest +
1 whatever the gaps and the order, other files ignored), a full folder
(with 9999 there the lowest free number, never 0; with every number
taken none), and the rule for a new file (the first record after a start,
then a record 10 s or more after the last one: not at 9.999 s, over the
clock's wrap, and a status command in between isn't output). And of `prn_files.c`
(`test_prn_files`, branch `printer-reader`): the print files made on a FAT volume in memory with
the repo's own FatFs, as on the cart: the folder made when it is missing,
0001, 0002, 0003 with their text, the names as a directory read gives
them, gaps, other files and a folder with a print file's name, 9999
there, a file in the folder's place, a full volume, and `/PRINTER.TXT` and
existing files untouched. And of `reader.c` (`test_reader`, branch `printer-reader`), the text
reader's rows: the line ends (LF, CR, CR LF, `$9B`, mixed, blank lines,
none at the end), every byte's screen code in ASCII and in ATASCII, how
the kind is decided, UTF-8 and the byte order mark, tabs, the wrap (at a
blank, at a tab, a word as long as the row, blanks at the wrap, 40
characters and a line end), 24 made-up files row by row against a
reference that wraps the whole file in one go (written apart from
`reader.c`: lines, then cells, then rows), moving down to the end and
back, and thousands of moves at random, with the page compared after
each one, pages (`rdr_jump`: whole pages on to the end, what is left, then nothing, and back the same way; pages and lines mixed at random; a file shorter than a page), files of 0 to 25 lines, the status row (name, line, percent),
the index's limit (MAX, and every line found on the way back), read
errors (ERR, the text ends there, nothing loops), and that a megabyte
file is opened with a few blocks read and a line up costs a few more.
Checked by breaking `reader.c` 21 ways: 20 fail, and one changes nothing
(the file's end is caught a second time). And of `basic_rom.c`: which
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
And of `banner.c` (`test_banner.c`): the menu's banner as the cart sends it
(CART_CMD_BANNER), every chunk as the menu copies it into RAM from $1000,
the version drawn pixel by pixel into the black box at the top left and
nothing else changed; built with version.inc's version and with one too
wide for the box (cut at its end).
And of `menu_names.c` (`test_menu_names.c`): the menu's names in 34
characters (branch `menu-disks`; 31 on `main`, with four drives and the
margin at $D522) (longer ones shortened in the middle, the extension kept; 31
after "Starting "), the
whole name cut to the $D5xx window's room, the margin's place after the
name ($D526), and the drive list behind the
menu's `>` and `<` (disk images only, no duplicates, ten at most) with its
tags: `D1:` to `D4:`, ` 5:` to ` 9:`, ` 0:`.
And of `remember.c` (`test_remember.c`): Remember's record for its two flash
sectors: its bytes and CRC (version 2, branch `menu-disks`: 2836 bytes, ten paths; `main` writes version 1), every kind
of item, a list of ten disks with every path as long as a path can be;
**records of version 1** (1300 bytes, four paths, as the firmware before
the ten-disk list wrote them; made by hand in the test): they read as the
list they are, with every drive count and switch; they stay when the state
is the same (no erase for the new layout) and a change is written as
version 2 to the other sector with the next number; the newer of an old
and a new record wins either way; the button strikes them out; what isn't
one (five drives, the other version's length, any bit wrong, a write cut
short); what isn't a record (each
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
The type picked from the type list (the record's byte 15, v0.3.5): a round trip for every kind with types 0-255 in
steps of 15, nonzero for a cartridge only, the CRC right; a record from before it reads 0; Remember off writes 0;
another type for the same file is a new write, the same type none.
And of `flash_fs.c` (`test_flash_fs.c`), the flash layer under the USB
drive: the real file built in on a fake 16 MB flash at the Pico's address
(erase: all ones; program: bits only go from 1 to 0; a program onto bytes
that aren't erased, past the end or misaligned is a fault). Every sector
of the drive (`SECTOR_NUM`) written once, each followed by a rewrite of
one written before it, then 8 rounds of 4,096 random rewrites, the map read
back from flash: after each step every mapped sector in a slot of its own
(`flash_fs_sector_offset`), every sector reading back what was last
written to it, no fault. Then a drive of the old size (30,716 sectors,
before v0.2.23): its 116 sectors past the slots, on a full flash, each
refused, changing nothing, and 4,096 rewrites after them. On v0.2.22's code it
fails: 116 sectors in another's slot ([../docs/DEVELOPMENT.md](../docs/DEVELOPMENT.md),
"The flash layer under the USB drive").
And the drive through a power cut (`test_power_cut.c`, a minute on 8
processes): `flash_fs.c`, `fatfs_disk.c` and FatFs on the
same kind of flash. A mount, a disk's sector, a file, 32 KB from the PC, a
print and the flash reset, each whole once, its erases and pages
recorded; then the flash with only the first k of them, for every k, mounted
in a process of its own: every sector what it was at the last sync or a later
write to it, 24 other files whole, the operation's own file old or new (of the
reset the old drive whole, a format, or the new one); where the mount writes
(its repair), cut at each of those steps too; and each page of a journal
record half done, a bit too many or too few in one of its words or in both
alike. On a fresh drive and on one whose slots were all used; on one with few
free, where a sector's write must sync by itself (counted: it must happen); a
print also where another program's bytes are in the journal's place. Then a
soak on the first two: 20,000 cuts each in the middle of a step (random bits
of an erase or a page done), the drive going on after each, 2,500 turns long.
And no flash step for the same sector again, nor for a mount with nothing to
mend. On v0.3.32's code every operation that writes fails. `make FILE KIND`
and `read FILE`: a drive written by one build's code read by another's.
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

**(Branch `bigcart1`.)** And of `bigcart.h` (`test_bigcart.c`): carts over 128K, phase 1; and the 400/800's table (`bc800.S`'s lookup: a row for each 8K in cart order, every byte of every type found through it, none from RAM, word 17 of every row 0: a ROM's)
(the design: `docs/superpowers/specs/2026-11-29-bigcart1-design.md`, on branch `bigcart1`).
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

And of `bigcart.h` (`test_bigcart.c`): the cartridges, all served from flash by the one engine (`bc800.S`'s lookup) on
both machines. The types' table (the CAR numbers that are ours, each once, with its file's sectors; the images for
`$8000` only; no message over the menu's 30 characters); the preflight's sums (the same in one piece or many, one wrong
bit changes the first, two bytes that changed places only the second); the layout (the buffer, core 1's view, the switch
table, 257 views of 40 words, the work area, the pieces: 68,928 bytes, bank 3's RAM right after them; the load's sector
list, 2 bytes a sector, over the buffer and core 1's view alone). **Every type's views** as `bc8_build` makes them, three
ways (a 400/800's, one with bank 3's RAM, an XL/XE's: no bank 3, no `$9FFC` patch), from a file with and without a
header whose sectors lie scattered over a made-up flash: every state's bytes against a model of the cartridge written
apart from the descriptions (from the rules of upstream's loops and atari800's `cart.txt`); a 0 at `$9FFC` patched on a
400/800, the image's own byte on an XL/XE; Bounty Bob's pieces within their room. The control: a description with one
rule changed (Williams with a bank bit inverted) must show as wrong bytes. **A file by its bytes** (`test_pick`; the
design: `docs/superpowers/specs/2026-12-18-cart-type-pick-design.md`): the CAR header's rule on made-up headers of every
type (the checksum not looked at; the size off by one, each of bytes 0-6 wrong, or a type the cart hasn't got: no
header); the guess for each size; the groups, by an oracle from the engine's settings that proves every `as` link and
that none is missing; the types a headerless file of each size may be on a 400/800, on an 800 with a right-slot
cartridge and on an XL/XE (the guess first, the rest in the table's order, each once), and the menu's lines for them (a
group's lines together; with `Atari 2600` 16 at most, rows 6-21), all 13 sizes' by hand; the refusals; the names (36
characters at most, plain ASCII, the CAR number last as ` (N)`, each once). `test_start`: where each type has its start
block in the file, by hand, and which six bytes are one. `test_vcs`: the sizes that put `Atari 2600` on the list.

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
`test_video.c`: the file's header, both versions (magic, version, NTSC,
APAC, no fields, no pictures or no rate, a rate of 33.5 kHz, too short);
made-up clips (`video/mkclip.py`, no clip of anyone's is in git, each with
`STEM.expect`, made without the `.A8V`: the file's records, their sound and
the picture each shows): two version 1 files as release v0.3 made them
(`video/a8v1.py`, the tests' own writer: 47 fields, a new picture two
fields then three, one picture the same as the one before) and eight
version 2 files written by the converter's `a8v.py` (25, 29.97, 15 and 24
pictures a second; four of them with the sound packed, levels four in three
bytes, in records of 523/524 and 622/623 samples, and three in mode 2,
hi-res grey); the header's refusals (`VID_ERR_VERSION` for a version, a
mode or a flag bit the firmware doesn't know: mode 2 and the packed flag are
version 2's alone); the version 1 clip read field by field twice round;
the clip cut in a length, a sound or a stream (`VID_ERR_READ`), a
damaged stream and pictures that inflate to 5, 7,871 and 7,873 bytes
(`VID_ERR_DATA`), field 0 without a picture and a stream of 8,193 bytes
(`VID_ERR_FORMAT`; 8,192 plays), the way back to the start failing; a
version 2 file cut in a record's lengths, its picture or the second piece
of its sound, a record with no picture or no sound, and a packed one cut a
byte short of its last group; the stream's levels: every 8-bit sample s as
round(s x 60 / 255), and packed sound made in the test bit by bit (a
record's sample i in bits 6i to 6i + 5 of its bytes, the spare samples of a
last group 63: a reader that plays one shows it) in records of 1 to 5 and
311 to 317 samples, read a line and a field at a time, twice round; the
four voices for every level 0-60 (volume only, adding up to it, at most 1
apart); the fade out, and the fade in of a video's first field (line k of n
at k / (n - 1) of its level); and the player's image as `vplayer.h` has it,
its page 0 the sign-in page core 1 serves before VID_START (+7 WAIT, not
the marker; 'A8PC' at $D5FC for the menu's reboot stub). The
colours of a file on the other standard's machine (`colortab.h`): each
table's rules (a row's entry only tint and brightness bits; greys stay grey:
tint 0 stays 0 and hue 0 stays 0 in its rows) and 6 rows and 4 pixels a
direction of `mkcolortab.py`'s output written out by hand (a table the wrong
way round fails); `vid_fill_screen` with a table maps both lines of every
row into both windows, as is and swapped, and `vid_map_colbk` both COLBKs of
every row, as `video/vpos.h`'s `vmap_pic` maps the picture a pixel at a time
(the same table, its own lookups); a grey picture stays grey; no table, the
picture's own bytes; mode 2's `vid_fill_grey`: without a table the file's
bytes in one window and the COLBKs untouched, with one every luminance and
tint as `vpos.h`'s `vmap_grey` has them, tint 0 still 0, and the 16
luminances a direction written out by hand; and for every new picture of the clips on both
machines the windows and COLBKs are the mapped ones on the other standard
and the file's on its own, the stream's picture unchanged. (What colours the
tables give is `tools/a8video/tests/test_colortab.py`'s to measure: it needs
numpy and OpenCV, so it isn't run here.) A field's records built for each
ANTIC, 262 and 312 lines and one record more, the picture's at 32-223
(written out as numbers): APAC's as it is and swapped (96 lines in mode 11;
the swapped one as the fade's field: its last record without the marker),
mode 2's (mode 9 on every line, each line's own COLBK, none in mode 11);
each record's PRIOR, COLBK and AUDC1, the line before's AUDC2-4 and the
marker. Broken by hand (2026-12-19, not in a script): the sign-in page's +7
not WAIT, the fade's last record with the marker, AUDC2-4 in the line's own
record: each fails. The stream at
the machine's measured rate: each clip on an NTSC
and a PAL machine for 640 fields (the file 11 to 16 times round), the
machine nominal, 1% slow, 1% fast and changing by 1% at field 300 (the
field times as the Pico's timer stamps them, whole microseconds, the 32
bits going round in the run): every sample the file's at the position
`video/vpos.h` works out from the stamps (the step 1.0 until 16 fields are
measured, then rate x 16 fields' time / (16 x lines), 16.16, to the
nearest; from sample 0 again at the file's end), each field's picture the
record's that its last line is in. `vpos.h` is the rule written a second
time, not `video.c` called: a slip in either copy shows, a fault both
copies share doesn't. What holds the rule to the machine itself: the step
within a last bit of the real ratio (the file's rate x the machine's line
time) and never more than two neighbouring values, exactly 1.0 with the
file's samples one for one on the file's own nominal machine, the samples
played against real time; and after the change the new step 20 fields
on. Field times that aren't the machine's (a field that takes
twice, 5 and 12 in a row, a stamp repeated) are left out of the measure:
the step may not move by a bit; a machine that changes by 10% is followed
in 20 fields, one that changes by 25% or -20% (more than the 1/8 a field
time may be off) in 28, the step the old one to the bit until then; and
`vid_stream_clock` by itself (`clock_cases`: the edge at 1/8 to the
microsecond, 7 and 8 in a row, a small first stamp, a stamp of 0).
`video/vsim.c`, the player on a simulated Atari (below), plays the clips 499
times and presses the cart's button in mid-video 498 times. And `tools/a8video/tests/test_a8v.py`, the converter's file format,
and `test_a8vupgrade.py`, a version 1 file rewritten as version 2
(standard library only; the converter's other tests need numpy and OpenCV,
see [its README](../tools/a8video/README.md)). **(Branch `video-tools`.)**
The converter's tests also cover `--smooth` and `--grey` (hi-res grey, mode 2), and
`tools/a8video/tests/test_mksample.py` makes a short run of `mksample.py`
(the demo clip, drawn and synthesized in code); the converter scripts
(`convert.ps1`, `convert.sh`, `convert.bat`) set up a Python environment
and call `a8video.py`; `test_convert.py` runs copies of them beside a
stand-in `a8video.py` and checks what reaches it (skipped, saying so,
without bash or Windows PowerShell).

**(Branch `bank3`.)** And of `bank3.h` (`test_bank3.c`), bank 3 RAM's detection: the menu's RAM
probe is modelled on machines with 16K, 24K (an 8K card), 32K and 48K (the
RAM card's bytes seen on the cart's pins or not), a bad card, and RAMSIZ
disagreeing with the probe; the log of bus cycles the Pico keeps is built
as its pins would show it. Only the 32K machine gets "free"; a log that
isn't whole (a cycle missing or added, a write latched wrong, an address
off by a bit, an overrun) or a pattern seen on the bus in a read never
does. The diagnostics' line and key K's lines are checked as text. The
model makes the read before each write that `STA (zp),Y` makes (60 bus
cycles in bank 3) and the pass with RD4 high, the one the Pico logs (a
card that isn't switched off shows as `d16`, writes that don't reach the
cart as `W0/20`, and a 40-cycle log is refused). As redesigned after the
user's 800 was measured: "free" is RAMSIZ $80, bank 2 whole, bank 3
nothing, `d0` and `W16`; a right slot ROM is "free" too, which the test
states (the rule: that slot empty).

## The video player on a simulated Atari: `video/vsim.c`

The real 6502 player (`vplayer.h`: from v0.3.8 the RAM player, its start in
the window, its loader at $0100 and its image's 2 pages at $0600) runs on a
small 6502 with the scan line's timing (WSYNC; mode F's DMA: the display
list's instructions, the blank lines' and the JVB's too, an LMS's address on
cycles 6-7 of lines 32 and 134, 40 playfield bytes, refresh), against core
1's engine (the records at $D5xx, the next at the 6502's WSYNC write, the
image's pages on VID_REG_IMG) and core 0's loop (copies of
`cart_engines.h`'s `emulate_video` and `atari_cart.c`'s `video_run`, which
need the Pico) with the real `video.c` and `inflate.c`, and the Pico's 1
MHz timer (the beam's cycles x the cycle's time: core 1's stamp of each
field's start, from which core 0 takes the machine's rate; `period=US`
makes the machine's field that long). The machine's ANTIC (`machine=`:
262 or 312 lines, VCOUNT as the HRM, 4.10, and the MiSTer core's
`antic.vhdl` have it: the next line's from cycle 111 of the line before,
on the last line's cycle 111 131 or 156, from 112 0) and its GTIA
(`gtia=`: `$D014`, the hues, the bus cycle from its colour crystal) are
each NTSC or PAL, the two mixed machines too (HRM ch. 4, "Mixed PAL/NTSC
systems"; a mixed machine's CPU clock isn't documented: the GTIA's
crystal is taken). `run_tests.sh` plays the four first made-up clips
(version 1 and 2, both standards) on all four ANTIC/GTIA pairs: 600
frames; a lost VID_START, a WSYNC write the cart misses and one it counts
twice, at line 0 and in the middle of a picture, each mended within the
frame after it (the records slip to the field's end, VID_FIELD starts the
next at its record 0; nothing wrong before it or after); and each key that stops it
(START, SELECT, OPTION, a key, SHIFT, fire on either port), held from the
start as well, which mustn't stop it (208 runs); four more clips, two with
the sound packed and two in mode 2 (one of them packed, one not), on the
same four pairs: 600 frames, a clock counted twice, a key (48); the other
two clips (15 and 24 pictures a second) and machines 1% slow and fast, a
packed and a mode 2 clip among them (13);
the repository's samples, `video/SAMPLE.A8V` and `SAMPLE GREY.A8V`, 600
frames with `noexpect` on an NTSC and a PAL machine (4); and a clip started on each of a line's
114 cycles (`at=CYCLE`; every other run starts on the same one) on an NTSC
and a PAL ANTIC, so the measure of the machine meets VCOUNT on every
cycle, NTSC's 131 on line 261's cycle 111 among them (228): 501 runs.
Every run must go back to the menu (the OS's cold start) with every key
up and the sound faded to 0, with exactly one VID_START (a slip of the
cart's records needs no resync). Each line's step (its writes after its
WSYNC write: the record it moved the cart to, less one) must write PRIOR
and COLBK in cycles 100-113 of the line before or 0-20 of its own (the
line's right end, the right-hand overscan, and ANTIC's horizontal blank,
111-16; the real core puts them on 107-108, in the overscan, and 111-112,
as the blank starts: `tests/ghdl`), and no WSYNC write come past cycle 103
(the step ran past its line); no cart read by the 6502 in its three bus
cycles after a `$D5xx` write or its WSYNC write (core 1's time for its
work, as on a 400/800: ANTIC's picture fetches in them, which a display
line has, aren't checked here; `video_sim.mjs` counts them); the 6502 only
in the window's start and the loader until its RAM image, then only there;
no underruns; the display list and its DMA on in every frame from
the first field to the quit (a frame that shows no display line fails:
DMA left off used to pass unseen). That much holds with `noexpect` (any
`.A8V`; without it a missing `FILE.expect` is an error). With it what the
Atari gets is the clip's, field by field and in order: each display line's
40 bytes where the display list (read from the cart as ANTIC reads it, at
line 8 of each frame) points, the picture at scan lines 32-223 on both
standards, PRIOR (mode 9 or 11) and COLBK for each line, every other
field with each row's two lines the other way round, a file of another
standard than the GTIA's with every line and COLBK mapped by `vpos.h`'s
`vmap_pic` (a pixel at a time, with the firmware's own table: its use is
checked here, its values in `test_video.c` and `test_colortab.py`), a mode
2 file with mode 9 on every line, each line its own in every field (nothing
swapped) and on the other standard's GTIA its luminances and tints as
`vmap_grey` has them, and
the sound's level on each line: the sample at `vpos.h`'s position, worked
out from the stamps (an 8-bit sample s as round(s x 60 / 255), a packed
file's as it is; in the first field, which comes up from silence, line k of
n at floor(level x k / (n - 1)), and in no other: a 600-frame run goes round
the file 11 times), the picture the record's at that position; and at the
end the cart's step against the file's rate x the machine's line time,
and that the measured step never moved by more than a scan line in 16
fields' worth (18 of 65,536) in the run (a fault run's resync makes a
field take twice: left out of the measure; a clock counted twice ends its
field a line early: kept, 16 of 65,536 for 16 fields). Broken on purpose
by hand (2026-12-18, not in a script): a player that took the first
VCOUNT not 130 (NTSC's 131 on line 261's cycle 111 read as PAL) fails on
16 of the 114 NTSC starts and passes from the usual one; with the 131
taken out of vsim's VCOUNT it passes all 228, so the model of it is what
catches it.

**The cart's button** (`float=FRAME.LINE.CYCLE [floatn=FIELDS]
[ret=menu|sled|video] [fdma]`): from that place of the beam the cart
answers nothing for FIELDS fields (default 3: the Pico in reset), every cart
read (`$D5xx` and the window) a random byte; then it comes back as the menu
(`$11` at `$D500`, every `$D5xx` write kept, a write to `$D5DF` a command:
only `CART_CMD_READER_CLOSE` allowed), as the 400/800's reset sled (NOPs,
`JMP $BFC0` at `$D5FD`; a write to `$D5DF`: the menu) or as the video still
playing (its engine saw the bus all along); `fdma`: in the float ANTIC
steals 3 cycles in 4 (a garbage display list). The 6502 must never leave
its RAM image, POKEY must not be written after gone's mute, and the OS's
cold start must come with the menu served and every key up, within 8 fields
of the cart's return; the steps' AUDC writes between the float's start and
the mute are counted (0-8, two lines; 16 at most when a random byte matched
the marker). `run_tests.sh` presses it on every 7th line of a field (each on
its own cycle), on an NTSC and a PAL ANTIC, back each of the three ways,
with and without `fdma` (498 runs). `floatcyc=N` makes it a glitch of N
CPU cycles instead, the video still playing after it, the run checked as a
normal one with errors only in its frame and the next (one on a marker read
ends the video into the menu: a FAIL, said so). Broken by hand (2026-12-19,
not in a script: `vplayer.h` copies with the RAM image patched one way
each): gone's mute stored to RAM, the hand-back left out (COLDSV at once),
gone's jump through the cart's window, the hand-back's `$D5DF` data 0
(OPEN_ITEM) and an AUDC1 write after the mute: each fails for its own reason
(never muted; the cold start with the menu not served; PC out of the RAM
player; a menu command not the harmless one; POKEY written after the mute).

`video/run_vsim.sh FILE.A8V [FRAMES] [fault=NAME[@FRAME[:LINE]]] [key=NAME]
[held] [machine=ntsc|pal] [gtia=ntsc|pal] [period=US] [noexpect] [at=CYCLE]
[float=FRAME.LINE.CYCLE [floatn=N] [ret=menu|sled|video] [fdma] | floatcyc=N]`
runs it by hand on any `.A8V` (with `FILE.expect` beside it the pictures
and sound are checked too; `noexpect` for any other file). What it can't
do: core 0 and core 1 are copies of the firmware's loops, not the loops
themselves (the bus simulation runs the real UF2, but not a video: see
below), and the Pico's timing isn't modelled, only the Atari's.

**The consoles' sessions** (`source=nes`, `source=sms`, `source=gb`, `source=a26`): a game in
the clip's place, the cart's own `session.h` with the machine's real core, and
its 6502 player (`nplayer.h`, `cplayer.h`) in `vplayer`'s. The core itself takes
no Atari time (`slow=US` gives it some).

    run_vsim.sh GAME.NES [FRAMES] source=nes [reset=FRAME[.LINE]] [pause=FRAME] [slow=US] [quit=FRAME] [key=NAME] [held]
                [enc=t:X:Y[@F]|d:R[@F]] [enc2=...] [set=KEYS] [fault=...] [float=...] [machine=...] [gtia=...]
    run_vsim.sh GAME.SMS [FRAMES] source=sms [as source=nes]
    run_vsim.sh GAME.GB|GAME.A26 [FRAMES] source=gb|a26 [the same but enc=] [set=KEYS[@FRAME]]

- **`source=nes`** needs a game of the user's (an empty name: `SKIP`); the others
  play made-up ones (`sms/mksms.py DIR`, `gb/mkgb.py DIR`, `vcs/mka26.py DIR`).
- **`source=sms`** is `source=nes` in every check (the player, HIP, the inputs), with
  the Master System's core; the rows its picture leaves out must be black. The state
  and the cartridge's RAM are full of `$A5` before the open.
- **`source=gb`, `source=a26`** check every line of every field: its registers
  (six; four in the last 11 lines and line 0), each once, by value and, beside a
  picture, on its cycle; the bytes ANTIC reads, the rows as the core left them; a
  display list that goes with its picture; none of the three pictures drawn into
  while it is shown; the inputs as the 6502 read them, once a field. The core's
  state, the cartridge's RAM and `cv` are full of `$A5` before the open, as a
  second session finds them.
- **`set=KEYS`**: keys pressed one after the other, 10 frames each, from frame 30
  (or `@FRAME`). NES: `j` `t` `d` a port's device, `1`-`8` its speed, `^` before one
  for port 2 (CONTROL). Game Boy: `z` `-` `=`; 2600: `l` `r` `c`. Each of these must
  reach the core once, in a pause for the next picture (`pause=400 set=z@505`).

`run_tests.sh` runs all three (the NES with `NES_ROM`), and four controls of the
new two that must fail. What each option checks: `vsim.c`'s head.

## The video player on the real firmware: `sim/video_sim.mjs`

What `vsim.c` can't do: the UF2 itself (both rp2040js cores, as `bigcart=`
in `bus_sim.mjs`) on a 400/800 bus with pin S as RASTIME, started from the
menu (reset sled, READ_CUR_DIR, OPEN_ITEM on the `.A8V`: `$D501` = 6,
ACTIVATE, the reboot stub's `A8` at `$D5FC`, the cartridge header), then the
real player (the RAM player since v0.3.8: its loader's reads of the image at
`$D5xx` checked against `vplayer_img`) on a 6502 that makes its bus cycles, ANTIC's DMA stealing cycles
(as `vsim.c`, plus the display list's own fetches: the instruction on cycle 1,
an LMS's or JVB's address on 6-7, as the MiSTer core's `antic.vhdl`) and WSYNC
holding the CPU (repeated reads), until a key, the fade and the menu's `$11`.
The machine's ANTIC (`machine=`: 262 or 312 lines, VCOUNT) and GTIA (`gtia=`:
`$D014`, the hues, the bus cycle) are each NTSC or PAL, the mixed machines too;
VCOUNT is the HRM's and the core's (the next line's from cycle 111; on the
last line's cycle 111 131 or 156, from 112 0). Checked from what the firmware
drives: the display list (3 blank lines, the picture at scan lines 32-223 on
both standards, the JVB back to the list's start), each display line's 40
bytes against `FILE.expect` (a file of another standard than the GTIA's:
mapped a pixel at a time with `colortab.h`'s bytes, read as text: the
firmware's own table, so its use is checked, not its values), PRIOR, COLBK and the sound level per line, the sound and the
pictures at the rate the firmware measured: its stamps of the fields' starts
are read out of its ring (rp2040js has the timer), each must be within 2 us of
the bus's own time of the write and their mean period within 0.01% of the
machine's, and the position follows from them by `vpos.h`'s rule; the
firmware's own step (`vid_s->step`, `.bss.vid_s` in the map, read as core 0
finishes each field) must be the rule's, bit for bit, in every field;
VID_START's data (bit 0 a PAL ANTIC, bit 2 an NTSC GTIA), ANTIC's 262 or 312
lines a field (WSYNC writes on the bus between VID_FIELD writes, and `lines`
of each field the firmware built), one start, no underruns, the 6502 never
at an address of the cart's but the window's start and the loader before
its RAM image, every cart read driven 70 ns before PHI2 falls and held to 5
ns after, nothing driven in other cycles, and no cart access, the CPU's or
ANTIC's, in the 3 bus cycles after a `$D5xx` write or the WSYNC write, but
for ANTIC's playfield fetches after the WSYNC write, which a display line
can't help: those are counted and printed (every display line has two, 1
and 3 cycles after the write, none 2 after: in an 8-field NTSC run 3,456
after 2,360 WSYNC writes, in a 9-field PAL run 3,840 after 3,122; as after
v0.3's VID_CLOCK writes, which played on real NTSC machines with them). `loops=N`: the
file must have gone round N times. `sim/video_run.sh [FIELDS]` plays two
version 1 and two version 2 clips, a version 2 clip with the sound packed
and a mode 2 clip (hi-res grey, PAL, packed: on the NTSC machine its
luminances mapped) on an NTSC and a PAL machine, a clip on
each mixed machine, one on a machine 1% slow and one on a machine 1% fast
(`period=`), 30 fields by default (the measured rate comes in at field 21;
under a minute a run: rp2040js does ~100 s per simulated second), and a clip
of 5 pictures (0.2 s) that must go round twice on a PAL machine (it goes
round 3 times: its step isn't 1.0 from field 21), and a packed one of 5
pictures (0.17 s, records of 524 and 523 samples) on an NTSC machine (round
3 times: the last group's spare samples, the first record again, no fade). `CONTROLS=1` adds the
controls (`CTLS` in `video_sim.mjs`), each of which must fail with its own
message, not with another (a run out of time is another): core 0 told an
NTSC ANTIC on a PAL one, a mixed machine's lines from its GTIA (v0.3.1's
rule) and its hues from its ANTIC (all three as RAM pokes of `vid_mstd`),
the display list's first instruction changed, a picture byte, the
firmware's step a bit high until its measure (no sample moves: only the step
check sees it), a wrong expected sound, WSYNC released early, a clip of
another standard than the GTIA's expected unmapped, the sound expected a
sample a line on the other machine, and expected at the standard's nominal
rate on a machine 1% off, the first field's sound expected as the file has
it (not up from silence), a packed file's flag cleared in the firmware's RAM
(its sound read a byte a sample), and a mode 2 file's mode made 1 there
(played as APAC: lines swapped, mode 11); RESET with `$BFFC` made `$FF`
(the OS finds no cartridge: the player never comes back), and on the cart's button gone's jump through the
window (`fromcart`: cart code at the button, as every line was before
v0.3.8: the 6502 jams on the floating bus), gone's mute left out
(`nomute`) and the hand-back left out (`nohand`: the cold start with the
menu not served); each at settings an unbroken run passes in the time it
is given. `video_run.sh` also runs RESET at frame 8 on a 400/800 and an
800XL (`reset=8`), and the cart's
button on a 400/800, an 800XL and a PAL 400/800 (below). Needs gcc and python3 for the clips and flash images, node for
the runs; where they aren't together (Git Bash on Windows) make the images
first where gcc and python3 are: `VIDEO_IMGS=DIR tests/sim/video_run.sh mk`
(WSL), then `VIDEO_IMGS=DIR tests/sim/video_run.sh` with node. Not in
`run_all.sh`.

`button=F[:L[:C]] [hold=MS]`: the cart's button at frame F, line L, cycle C
of the player: the Pico held in reset MS ms (default 150; the bus floating,
every cart read a random byte, ANTIC's checks off from there), then a second
rp2040js with the first one's SRAM and flash (CHIP_RESET HAD_RUN, its timer
from 0 again: `main` waits 100 ms for PHI2 before it serves; on a 400/800
the reset sled first, an XL/XE's menu at once; its start's
flash erases and programs done at their SDK calls). The
6502 must stay in its RAM (the PC check), POKEY be muted within 8 lines of
the button (gone's AUDC writes; the steps' writes before it counted) and not
written again before the cold start, the hand-back's `$D5DF` writes be
`CART_CMD_READER_CLOSE`, COLDSV come with the menu served within 8 fields
of the reboot, and the real OS (as `reset=`) then reach the menu's CARTCS
and the menu's ROM be served at `$A000`. On the 800 (2026-12-19, 60 ms at
frame 12 line 150): 4 AUDC writes, the mute 1.1 lines after the button, two
hand-back writes (the first ends the sled), COLDSV 4.8 fields after the
reboot, the menu's CARTCS 415 ms later; on the 800XL the same, CARTCS 1,282
ms after COLDSV (its OS's cold start).

The pins, in every run (a listener on each GPIO: every change rp2040js
makes, not samples): GPIO 0-12, 21-25, 28 and 29 never outputs; D0-D7 made
outputs only in a cycle that is a cart read (`$D5xx` with /CCTL low or the
window with /S5 low, R/W high; and the OS's writes to the window with
`reset=` and `button=`, which every engine serves as a read), and inputs
again by PHI2 + 40 ns of every other cycle, the menu's command writes and
the cycles after QUIT included; RD5 high and RD4 low on every cycle of the
session; D0-D7 inputs as core 0 resets core 1 after VID_QUIT, and for 1,000
cycles after the menu's ROM is read again (each of its bytes checked). Each
run prints `pins: OE ever set on GPIO {...}` with those counts. `ctl=pin`
puts one D0 output outside a cart read into the check's input (the
firmware untouched): it must fail for that.

`fault1=F`: core 1 faults in a read it serves. rp2040js raises no fault
of its own (an unmapped read gives `$FFFFFFFF`), so the simulation makes
one: in frame F, once core 1 has made D0-D7 outputs for a cart read, its
next instruction is a HardFault instead (`exceptionEntry(3)`, 16 cycles),
as a bus fault on its load of the byte would be. D0-D7 must be inputs
again within 2 us (`hardfault_report`, core 1's) and never outputs again,
the bus undriven in every cycle that isn't a cart read for the 3 fields
the run goes on (the cart serves nothing more: the 6502 leaves at its next
marker read and writes VID_QUIT a field, the menu never back: the cart's
button's to end); before the fault every check as in any run. v0.0.1 as
first built left them driven (the cart's handler): contention in 358,334
checks of 119,464 cycles; now 136 ns (148 until v0.0.22, which tested the core first), then none (rp2040js's count: it
models no flash cache, so a fetch from flash costs what one from RAM does;
the path from the RAM vector table to the release, `isr_hardfault` and
`hardfault_report`, is RAM code, since md5 80abe109). `video_run.sh` runs
it in a video and in a NES session.

Game Boy and 2600 games: `video_run.sh` plays the made-up ones (`tests/gb/mkgb.py`,
`tests/vcs/mka26.py`), and one of yours each with `GB_ROM=` and `A26_ROM=`. Every line's 160
pixels and sound level are compared with `tests/cores` given the same keys; ANTIC's
fetches are on cycles 20-98. A 2600's type lists are walked as the menu walks
them: a `.BIN` through the Atari's list and its `Atari 2600` first (`f8.bin`), an `.A26` at once. RESET and the cart's button in such a session: `vsim` only.

Master System games (branch `sms`): a `.SMS` in the `.NES`'s place, below, with the same player and checks.
`video_run.sh` plays the made-up ones (`tests/sms/mksms.py`), and one of yours with `SMS_ROM=`. `host=` is
`tests/sms/host.c`'s picture. Its core draws the odd frames, not the even: a picture shows in fields N - 1 and N of an
even N. On a PAL machine the rows above and below its 224 must be black. The pads are read as the core has them.

Music: a `.MOD`, `.AHX` or any other tune the menu takes in the `.NES`'s place, with `host=` the file
`tests/music/run.sh IMG /TUNE.MOD FRAMES OUT` writes (`host.c`: the firmware's `music.c`, `vis.c`, `trk/` and `cvideo.c` on the PC,
given the same inputs by the frame in `SCRIPT`). Every line of every field: the 40 bytes ANTIC reads, PRIOR and COLBK in force on it, the
sum of the four AUDC; no GTIA register written while a line shows. A change of tune shows its silent field again while the next opens: counted,
not failed; any other repeat is an underrun and fails. A tune's frames are the field shown, so a key's place doesn't depend on that wait.
`video_run.sh` plays the made-up ones of `tests/music/mkmod.py` (two MODs of two songs, an AHX, a file the core must refuse, a text; nothing
of a real tune): 10 runs, every key in one of them, and 6 controls (a picture byte, a line's PRIOR, an AUDC, field 10 twice, a pin, `strict`).
`reset=F:L odd`: a RESET that finds core 1 on a bottom slot makes the player start there and resync, a field with DMA off and no sound (v0.4
too): only those lines, a field's at most, and one VID_START more are let off; `ctl=strict` lets nothing off.

All of it at once: `tests/sim/video_run.sh [FIELDS] UF2` (57 runs with all the games given, `CONTROLS=1` with
its 37 controls; the Master System's and the music's come on top). A `VIDEO_IMGS` folder from before the music needs `mk` once more. On the bench: `LIST=FILE` writes the runs to a file instead, for `bench.py video --runs FILE`,
which sends the clips with their `.expect` and the two OS ROMs along.

A NES game (`NES_ROM=GAME.NES`: the user's, never in the repo; without it
`video_run.sh` prints a SKIP line): `video_sim.mjs` takes a `.NES` in an
`.A8V`'s place. The menu opens it as a video (`$D501` = 6), the same launch
and player, and the firmware's emulator runs on core 0, a field a NES frame
(`game_run`; the flash at the menu's 62.5 MHz from v0.0.26, at 125 before).
Checked besides the pins: one VID_START, every record PRIOR
`$41` and COLBK 0, the sound volume only (the emulator's levels aren't
expected), each display line's 40 bytes those of the window the field
names (read out of the firmware's RAM as core 1 starts the field), field
N's window byte for byte `tests/nes/nes_host`'s field A of frame N
(`host=DIR/fNNN-a.pgm`; a blank picture fails: nothing compared), and
field N - 1's too when N is odd (a picture every other frame, FrameSkip 1:
an odd frame shows the even one's again), underruns
counted, not failed (rp2040js isn't cycle-exact, no flash cache misses: not
the Pico's).
`miss=F`: the 6502's marker reads in frame F give 0 (a glitch on its
side), so it leaves the player and writes VID_QUIT with no VID_STOP, no
key: the session must end by itself (core 1 reset within two fields of
the first VID_QUIT, the menu back within 6 fields of the miss). v0.0.1 as first built (md5 5b9f0bcd) failed it: the emulator waited
for ever for room in the ring, the 6502 for the menu (vsim's `quit=FRAME`
shows the same on the host). `video_run.sh` plays it on a 400/800 and an
800XL, the key at frame 45, fields 40 and 41 compared (Pac-Man's first
picture is its frame 36), once with `miss=47` and once with `fault1=8`;
`NES_ROM2=GAME2.NES`, a second game if given (a 32K program, say), once
on a 400/800; `CONTROLS=1`
adds `pin` and `nespic` (a byte of field 41's window flipped in the
firmware's RAM before core 1 shows it: not the host's picture). v0.0.1
as first handed over (2026-12-20, md5 a77111dd; 80abe109 moves only
`isr_hardfault` into RAM) with Pac-Man (16K program) on
both buses: PASS, 45 fields, no underruns, under a minute a run; its 44
timed frames busy 9,595 us on average, 5,108 to 14,589 by rp2040js's
count (Galaga, 32K, `NES_ROM2`, on a 400/800: 9,659, 4,968 to 14,871).
`NES_ROM3=BANKED.NES`, a banked game if given (Task D3: Super Mario Bros -
Duck Hunt (U), mapper 66, whose menu switches its 8K of graphics twice a
frame from frame 9, so fields 40 and 41 are drawn through switched slots),
once on an 800XL with SELECT. `run_tests.sh` plays the two banked games of
Task D3 on the host too (`nes_host`, 1,500 frames, Start at 310, 610, 910
and 1210: into play, a pause, play), each named by its own variable and
taken only by its size and CRC-32 (`NES_ID`; SKIP for any other file):
`NES_CONTRA` (Contra (U), 131,088 bytes, `C50A8304`: mapper 2, graphics RAM)
and `NES_SMBDH` (Super Mario Bros - Duck Hunt (U), 81,936, `666EE28E`).
Task D5's is `NES_SMB3` (Super Mario Bros 3 (U) (PRG 1), 393,232,
`0B742B33`: mapper 4, MMC3), and `NES_ROM5` in `video_run.sh`: once on a
400/800 with SELECT, its title's curtain at frame 41, split by MMC3's IRQ.
`nes/test_irq.cpp` (no game: made-up files) runs that IRQ through the 6502
core: every latch 0-255 to the line its handler's bank switch shows from,
the level (left without `$E000`: entered again at once), I, `CLI`, `PLP`,
`RTI`, and `$E000` taking a waiting one back.
`nes/test_rmw.cpp` (made-up files too) runs the twelve read-modify-write instructions on a mapper's register through
that core: MMC1 takes the first of the two writes, the old value (and a reset from the second), UxROM the new.
`nes/boards.h` is a model of the other boards, each written from its NESdev
page: `test_nes.c` holds the engine's views to it under random writes until
every bank of a full-size file has been seen, and `nes/test_boards.cpp` runs
a made-up cartridge of each through the 6502 core, whose stores must reach
the latch at `$4100`, `$6000` or `$8000`, and `$2007`'s the graphics RAM
and never the ROM. `nes/test_fetch.cpp` looks at made-up pictures: MMC2's
and MMC4's latches switched by a tile and by a sprite, each on its line
(above and past the edge of the screen too), the cycle counters of
RAMBO-1, H3001 and FME-7, each IRQ to the line its bank switch shows from,
and mapper 71's sprite 0 hit under a name table picked in the picture.
`nes/test_apu.cpp` plays the sound's core by its registers: the four duties
(1, 2, 4 and 6 of 8 steps high), the triangle's 16 even levels and the 32
note lengths, each against NESdev's.

## The Game Boy's and the 2600's cores: `cores/run.sh`

Linux/WSL; gcc, the Arm tools, Python 3 and Node. Nothing of anyone's game is
in the repository: the test games are made up, by scripts, and each script
works out what they must show by itself, from the consoles' documents, not from
the core.

    tests/cores/run.sh gb|vcs host|arm ROM [FRAMES] [OUTDIR]
    tests/cores/run.sh self
    tests/gb/run_gb.sh [gate]
    [A26_DIR=DIR] tests/vcs/run_vcs.sh [host]
    python3 tests/test_cplayer.py

- **`cores/run.sh`**: the firmware's own core and `cvideo.c`, without the
  cart, the ROM's sectors scattered as on the drive. `host`: on the PC with
  the address sanitizer. `arm`: as Cortex-M0+ code in rp2040js, with the speed
  gate. Both print a hash of all pictures and one of all sound, so the two
  must say the same; the inputs are random play unless `SCRIPT` gives them.
  `OUTDIR` gets pictures (`SHOTS`: which frames) and the sound. Exit 1: a rule
  or the gate failed; 3: the core refused the file, with its message. `self`
  is the harness's own test, on a made-up core: right and broken ones, each
  of which must end as it should.
- **The speed gate** (`cores/arm.mjs`): the core at 250 MHz, all code in RAM,
  the game in flash at 62.5 MHz through the cache as measured on the
  board (a miss fills one word, 112 clocks more than a hit). Each frame's time
  and 10% on top, through the session's rule of one field ahead: no field
  late, 15.0 ms or less on average. It is a simulated Pico.
- **`gb/run_gb.sh`**: `mkgb.py`'s games, one a mapper (MBC1 and its
  multicart, 2, 3, 5, three MMM01s, HuC1, HuC3, Wisdom Tree's, M161: every
  bank, the RAM, the bits a register doesn't have; Pan Docs' behaviour), each
  picture pixel by pixel in both views and all five brightnesses, all the
  sound, on the PC and as M0+ code; the headers and sizes the core must
  refuse, each with its message. With the free test ROMs in
  `.superpowers/roms/gb` (git-ignored; without them `SKIP`): blargg's
  `cpu_instrs` and `instr_timing`, dmg-acid2 and rtc3test, against their
  pictures, and mooneye's MBC1 (with the multicart), MBC2 and MBC5 tests to
  2 MB. Then the gate: two worst cases made for it, the free
  games, and the user's own in `GB_DIR` (read only). `gate`: that alone.
- **`vcs/run_vcs.sh`**: `mka26.py`'s cartridges, every pixel of their lines: a
  colour a line, the sprites and their copies, `RESP0` in the middle of the
  picture, `HMOVE`, the playfield, the collisions, the switches, the paddles,
  the second buttons (SHIFT, SPACE, a Joy2B+, held for 100 frames), two tones,
  a mark from every bank of every board; an NTSC and a PAL game on the four
  Ataris; every board found by the core from the file's bytes. Then the gate, and with `A26_DIR` (the user's games, read only;
  without it `SKIP`) on 14 games known by their CRC-32, 300 frames each,
  whose pictures and sound must be the same on the PC and as M0+ code.
  `host`: without the M0+.
- **`test_a52.c`**: the Atari 5200's session with a made-up game: sizes and the `.CAR` header, the game's colours in the field's
  stream, a button, a key, ESC's way out (`a52shim/`: the card and the wait stood in for).
- **`test_vpad.c`**: `vpad.c`, the pads of every console's session: the record's ten registers, as the 6502 writes them,
  to both ports' pads; a core's map; the session's keys; a trak-ball's and a driving controller's counts into the
  d-pad, the setting keys; a Joy2B+'s second button on a pot line (228 is a button down only on a line that read
  below it before).
- **`test_cvideo.c`**: what the two share: the four display lists and the
  record of every scan line, against bytes written out by hand.
- **`test_cplayer.py`**: the 6502's side, `cplayer.h`'s own bytes cycle by
  cycle with ANTIC's DMA: each of the six registers once a line, on its cycle;
  every `WSYNC` by cycle 103; the split, the inputs, the end. 16 runs (both
  players, NTSC and PAL, two pictures each, both `WSYNC` releases) and three
  controls that must fail.

Every game of a folder at once: the bench's `cores`, below.

## The Master System's core: `sms/run_sms.sh`

(In the firmware since v0.3.29.) Linux/WSL; gcc, the Arm tools, Python 3
and Node. The core draws and plays through the NES's hooks (`nes_video.h`), so
it has a harness of its own, on the PC and as Cortex-M0+ code. No game nor
anything made from one is in the repository; games are named by their CRC-32.

    [SMS_ROM=GAME.SMS] [SMS_DIR=FOLDER] [SCRIPT=PADS] tests/sms/run_sms.sh [FRAMES [OUTDIR]]
    tests/sms/run_sms.sh arm GAME.SMS|FOLDER [FRAMES]
    [ZEX=FOLDER] tests/sms/run_zex.sh

- **`host.c`**: `sms_open` and `sms_main` on a file whose sectors lie scattered
  and read-only, as on the drive; list, state and cartridge RAM of the session's
  sizes, each before a page that isn't there. It holds the core to what
  `session.h` relies on: 262 `nes_sound` a frame, `nes_frame` as the blank
  starts, every second frame drawn, its lines once each and in order, none in the
  others; black above and below 192 lines, also right after 224; a picture whole in the view `nes_aspect` says. First its own test: a made-up core breaks each rule once, and must be
  told so by the rule's name.
- **`mksms.py`**: 15 made-up games. Each one's picture names what it tests and
  shows, line by line, the value a Master System gives (from the documents) and
  the one it got: the three mappers, 48K, the cartridge's RAM, line interrupts,
  224 lines, 224 and 192 in turn, the 64 colours, the sprites' limits and collisions, both pads,
  PAUSE and RESET, the sound. Looked at by eye once; `run_sms.sh` keeps the
  hashes of picture and sound.
- **The Pico:** the same games through `cores/arm.mjs`: the PC's hashes, and the
  Game Boy's speed gate. Its control, a core whose lines are packed 8 times,
  must fail it. Code and tables together: 32,000 bytes at most.
- **`arm`**: that gate alone, on a game or a folder.
- **The user's games** (read only; without them `SKIP`): `SMS_ROM` one, `SMS_DIR`
  all of a folder, zipped or not: a line each (greys, lines, samples cut, any
  rule broken) and contact sheets, 112 to a sheet, to look at. `SCRIPT`
  (`FRAME:P=XX`, the NES's byte for pad `P`) in place of the made-up presses; a `Z` in front of it, or alone, is the
  aspect view from the start (for `arm` too). Four of the made-up games run in it each time.
  `fNNN-a.pgm` and `-b.pgm` are the Atari's two fields as `nes_host` writes them.
- **`run_zex.sh`**: the Z80 alone. It calls the core and no library (it runs
  from RAM); where a run ends, the interrupt after `EI`, `HALT`, the NMI. With
  `ZEX` (the folder `roms` of https://github.com/superzazu/z80; without it
  `SKIP`): zexdoc, 67 of 67 groups in z80emu's very number of clocks; zexall, 62,
  the other five being the undocumented bits 3 and 5 of F. The control, one flag
  table entry wrong, must fail in the groups of that opcode and no others.

What this can't show: core 1 beside it, and the session. Those are `vsim`'s
`source=sms` and `sim/video_sim.mjs`, above.

## The music's cores: `music/run_*.sh`

In `run_tests.sh`; Linux/WSL, gcc, the Arm tools, Python 3 and Node. No tune nor anything made from one is in the
repository: the test files are made up by scripts, and what needs real tunes or a reference player takes them from
`MUS_DIR` and prints `SKIP` without it. Each script's head has its parts and what each must show.

- **`test_music.c`**: `music.c`, the session's part on core 0, with a made-up core and made-up pictures over the
  firmware's own FatFs on a volume in memory: the levels, the names, the folder's order, the changes of tune, PAL.
- **`test_vis.c`**: `vis.c`, the pictures: each with each palette on NTSC and PAL over 600 fields of a made-up mix:
  every row written and nothing beside them, three flashes a second at most, the state within its room.
- **A script a core:** `run_trk.sh` (MOD, MED, S3M, XM, IT, AHX and Hively, beside libxmp and Hively Tracker),
  `run_mos.sh` (SID, SAP, NSF), `run_mod6.sh` (the Atari trackers' files, beside ASAP's converter), `run_gbs.sh`,
  `run_ay.sh` (VGM, VGZ; YM, VTX, PT3, AY, KSS), `run_spc.sh` (beside snes_spc) and `run_mp3.sh` (beside minimp3).
  Their parts, where a core has them: `made` (made-up files' tones within 1 Hz at their times, on an NTSC and a PAL
  Atari; the texts, the songs, the refusals), `bad` and `cut` (files that lie, are cut short or have bytes changed, under
  the address and undefined sanitizers: refused or played, nothing written outside), `same` (the outputs beside a
  reference player's or the study's prototype's). Not in `run_tests.sh`: `SCRIPT arm`, the Pico alone (Cortex-M0+
  code at 250 MHz over a flash at 62.5: a tune's average and longest field and the stack; a field over its time fails).

A tune as the cart plays it, field by field (`music/run.sh`), and its session on a simulated Atari: "Music" under
[`video_sim.mjs`](#the-video-player-on-the-real-firmware-simvideo_simmjs).

## The bench: `bench.py`

**The suites run on the bench, single runs on the notebook.** The bench is
the user's other machines, reached by ssh: all of them for the bus
simulation, the Windows one also for Altirra (run from ssh, with no
desktop: its windows don't come up on the notebook). A run spreads the
suite's runs across them and gives the same result per run as a serial
run, in minutes.

    python tests/bench.py sim --uf2 FILE [--map FILE]   # tests/sim/run_all.sh, run by run
    python tests/bench.py altirra                       # tests/altirra/run_all.py, in parts
    python tests/bench.py all --uf2 FILE [--map FILE]   # both
    python tests/bench.py ghdl [--dry]                  # tests/ghdl: the video player on the fault core, NTSC and PAL
    python tests/bench.py cores --core PROG --roms DIR  # tests/cores: a core's speed gate, a job a ROM (Game Boy, 2600, Master System)
    python tests/bench.py video --uf2 FILE --runs FILE  # sim/video_sim.mjs, a console's game or a video on the real UF2: a line a run
                                                        # (all of video_run.sh's: LIST=FILE tests/sim/video_run.sh writes them)
    [--hosts FILE]   # default .superpowers/bench-hosts.json

From Git Bash on the notebook (Python's standard library, ssh, and bash for
the sim's list). `--map` defaults to the UF2's name with `.elf.map`; the run
stops if it isn't there. The Altirra suite needs the menu ROM,
`build/rom/A8PicoCart.rom` (`tools/mkrom.py`): without it `altirra` and `all`
stop with a line saying so; `sim` doesn't need it. The sim needs the flash
images and pages `tests/run_tests.sh` makes (`tests/sim/flashfs*.img`,
`reader-page.bin`, not in git): `run_all.sh` checks for every one before it
lists or runs anything and stops naming the missing ones, so a run is never
quietly shorter (it was: 386 runs of 445 in a worktree without them).

**The hosts file** is outside git (`.superpowers/` is ignored: no machine
names or paths in the repository). JSON:

    {"hosts": [{"name": NAME, "ssh": HOST, "root": DIR, "node": FILE, "slots": N,
                "altirra_slots": N, "python": FILE, "altirra": FILE, "mads": FILE, "osdir": DIR,
                "ghdl_slots": N, "ghdl_core": DIR, "ghdl_env": FILE}]}

- `name`: for the lines; `ssh`: the host as ssh knows it (key auth: `ssh -o
  BatchMode=yes`); `root`: the host's copy of the cart, forward slashes on
  Windows too; `node`: its node (24, standard library only), with rp2040js in
  `root/node_modules` or above (a one-time setup: the copy never touches it).
- `slots`: the most jobs at once on that host: the lower of its physical cores
  and its free memory over 0.5 GB (the heaviest run, `bigcart=63` with its 4 MB
  image, peaks at 349 MB; a light one at 105 MB).
- Altirra hosts (Windows) add `altirra_slots` (the most Altirra parts at once,
  within `slots`), `python`, `altirra` (its `.exe`), `mads` and `osdir` (the
  OS ROMs, outside the copy). The suite runs in as many parts as all hosts'
  `altirra_slots` together. On the bench's Windows machine Altirra runs 6
  wide (`altirra_slots` and `slots` 6): in an ssh session (no desktop) at
  most 8 GUI programs start at once (16 Altirras at once: 8 never start, and
  their cases time out). A case itself runs in seconds at a tenth of a core.
  From the morning of 2026-12-12 an Altirra there waited 65-70 s before its
  debugger started (two ~30 s waits in its input and game controller
  start-up, with no CPU), where a case had taken 11 s: the machine's, not
  Altirra's own; with it the suite takes ~40 min at 6 wide. **The cause** (2026-12-23): USB devices that
  no longer answer a request for their name; Altirra asks each at its start (DirectInput), 5 s a
  device. The two hubs plugged in again: 519 s for v0.3.25's 200 cases. Look there first if cases time out
  with nothing on the screen.

- GHDL hosts (the Linux servers) add `ghdl_core` (the MiSTer fault core's tree
  there, an absolute path: only ever read) and `ghdl_slots` (the most GHDL
  runs at once: the physical cores, a run each), and `ghdl_env` if GHDL isn't
  `ghdl-llvm` on the PATH or Altera's library isn't `~/simlib`: a file the
  host's sh sources first (`A8_GHDL_LLVM`, `QUARTUS_SIMLIB`). On such a host `root`,
  `ghdl_core` and `ghdl_env` are absolute paths of letters, digits and `._+-`
  (they go into sh scripts, `root` under an `rm -rf`), `root` and `ghdl_core`
  neither inside the other: else the host is left out with a line.

**The `ghdl` suite** (`tests/ghdl/README.md`; on its own, not in `all`): two
jobs, NTSC (155,000 cycles) and PAL (150,000), each `run_vplayer.py run` then
`check_video.py` on the host; about 10 minutes of two cores, plus
`tb_vplayer`'s build the first time. A host needs GHDL's LLVM backend, the
fault core's tree, Altera's simulation library, python3 and the node the sim
uses; one without `ghdl_core` and `ghdl_slots` is left out with a line. After
the copy (the same as the sim's, with `tests/altirra/roms/osb_ntsc.rom`, the
notebook's own) each host makes, all in the cart's own `<root>/ghdl`: `core`,
a fresh copy of `ghdl_core` (tar, without `sim/core_llvm_sim` and `.git`: the
tree itself is cd'd into and read, no more; the testbench and the patches go
into the copy), `llvm` (`A8_LLVM_WORK`: the build, kept from run to run, so
later builds are "up to date") and `out/<std>` (a run's files, `core.trace`
among them, and `out/<std>.txt`, GHDL's progress lines). The traces stay
there (1 to 1.2 MB each); only the checker's text comes back, in
`build/bench/ghdl/1.txt` (PAL) and `2.txt` (NTSC), or GHDL's last five lines
if the run failed. The player's bytes are the committed `vplayer.h`'s (no
assembler on the servers). Exit status: the failed checks. `--dry` prints the
plan (each host's two scripts as sh gets them) with no ssh and without
reading or writing the log. `tests/test_bench_ghdl.py` (in `run_tests.sh`)
checks the hosts, the jobs and the scripts' text; `tests/ghdl/test_check_video.py`
(in `run_tests.sh` too) the checker.

**The shared run log**, `~/.atari-bench/runs.log` on the notebook
(`ATARI_BENCH_RUNLOG` gives another, for tests): this
repository's bench and the diagnostics repository's use the same machines and
are both started from the notebook, so each logs its runs there, one line an
event (local times, to the second):

    <time> START <id> <repo> <suite> eta <time>
    <time> END <id> <repo> <suite> rc <exit status, or interrupted / failed> <seconds>s

`id` is the run's start (Unix time) and its process id; `repo` is `cart` here
(`diag` there); `suite` `sim`, `altirra`, `all` or `ghdl`. A run is open from its
START until its END, or until it is stale: past its eta by as long again as
the eta was from its start. Before its copy a run waits while any run is open,
either repository's ("bench: waiting for diag suites (started 07:29, ETA
07:35)", a line when that changes, checked every 30 s); then it logs its
START, the eta from this suite's last END here that ran through (its rc a
number; none yet: sim 6 min, altirra and all 40, ghdl 20), and its END whatever way it
ends (Ctrl-C: `interrupted`; an error, no host to run on, or a job left
without its result: `failed`). Two runs of this bench wait for each other the
same way.

**A run:**
1. the wait and the START above; each host is asked to take its old copy
   away. A host that doesn't answer is left out with a line.
2. the jobs: `BENCH_LIST=1 bash tests/sim/run_all.sh ../../fw/fw.uf2` prints
   each run's script and arguments (`\x1f` between) instead of running it;
   the Altirra parts are `run_all.py --part K/N` (every N-th case from the
   K-th; `--list` prints the case names and runs nothing).
3. the copy: `source/`, `tests/` (without `node_modules`, `__pycache__` and
   `altirra/roms`), `build/rom/` (for Altirra only) and the firmware as `fw/fw.uf2` and
   `fw/fw.elf.map`, one tar.gz unpacked by each host's tar; the old copy is
   removed first.
4. `tests/bench_worker.mjs` on each host: jobs as JSON lines in, results out,
   no shell, each job's output capped at 1 MB. The jobs go out the longest
   first (`build/bench-times.json`: each job's last time; unknown ones first
   of all), never more on a host than its slots.

**What you see:** a line per job as it ends (its time, host, number and
arguments, `ok` or `UNEXPECTED`), an unexpected one with its output in full;
every job's output in `build/bench/<suite>/<n>.txt` (sim: its place in
`run_all.sh`; Altirra: its part); at the end each suite's total in its own
words (`N unexpected result(s)`, `N failure(s)`), the time and each host's job
count. A worker that dies has its jobs reported as unexpected ("no result"),
and the run goes on on the others. The exit status is the number of
unexpected results.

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
- **bank 3 RAM** (branch `bank3`; `docs/superpowers/specs/2026-11-29-bank3-design.md`):
  - `ramprobe=48|48v|32|24|16`: the menu's RAM probe as the 6502 runs it
    (each access after an opcode and operand from the menu's ROM and two
    zero page reads) on a machine with that much RAM. With 48K a RAM card
    answers the reads at $8000 (`48v`: and its bytes are on the cart's
    pins); an address nothing answers shows its high byte. The cart's
    verdict and line must be that machine's (`want=` expects another
    machine's: a control), also after the bus timing scan (`scan
    ramprobe=`), where `w16` in the line means the probe's writes were
    latched right at the sample point the scan chose. Each write comes
    after the read of its address that `STA (zp),Y` makes (`nodummy`
    leaves those out: the verdict must then be "odd"; `hidew` keeps the
    RD4 pass's writes off the cart's pins: not "free"); `ramprobe=rom` is
    a 32K machine with a right slot cartridge, which the verdict can't
    tell from an empty bank ("free"), and K on it is **the contention
    control**: the cart then drives reads the ROM answers and the run must
    fail; the script writes
    $D51E for the pass with RD4 high and checks the pin before, during and
    after;
  - **the contention check.** A read a RAM card answers (`bus:` in the
    script) and every write in $8000-$BFFF (`nodrive`) are checked at all
    three points of the cycle: the cart must not drive D0-D7 at any of
    them. (The older "never drives the bus on other cycles" check looks
    only 40ns into PHI2, before a 400/800 loop starts to drive a read: it
    catches a cart that is still driving, not one that starts to.)
    `cardreads` appends RAM card reads at $8000 to a loop's script: the
    32K cartridge loop and the bank 3 loop, which serve them, must fail,
    the 8K loop passes;
  - the loops that serve bank 3, white box (`engine=emulate_bank3:0`,
    `:1`, `emulate_atr400_b3`), at the timing margins: reads give the
    model's RAM, writes are latched (all 16K compared with the model at
    the end), a write cycle is never driven, RD4 and RD5 are high
    throughout; read-modify-write, a write read straight back, runs of
    reads, an 8K cartridge's ROM at $A000 (`:2`), Williams' bank register
    with the cartridge switched off and on again (`:3`; the cartridge's
    own loop and the 8K mode fail its script), the XEX feed's pages, the
    trap's window with a register written
    and read straight back and `AW_GO` followed at once by a RAM read, the
    boot ROM and the 400/800's BASIC image (`AW_SHOW` 1 and 2: its writes
    change nothing) shown and hidden (`nobasic`, no image: must fail). The
    loops without bank 3 fail the same scripts. Also at the user's 800's
    timing (`td=148 delay=49|53|57`), where the trap's read after its
    `AW_GO` write came too late on 54a2e4f (`lead` shows why);
  - end to end (`b3launch=on|off|start`, with `fs=`): scan, probe, key
    K's command (`on`) or the menu's start-up step (`start`: REMEMBER's
    bit 4, BANK3 with $D500 = 3), the directory, RETURN on the XEX,
    ACTIVATE: on a 32K machine with the switch on the cart is the RAM
    (written, read back, at the scan's sample point, RD4/RD5 high), also
    after a second bus timing scan (`rescan`; on `bank3` K was refused
    there); with the switch off, or on a 48K, 24K or 16K machine, with a
    right slot cartridge, at a point over 57 (`late=58`) or after a failed
    self-test, it never drives a cycle there. Each BANK3 answer is checked
    whole (`menu-48k`): the mark's mask at $D501 (0 none where it isn't
    "free", $7F normal, $FF inverse) and the RAM line's tail at $D502+33
    (` t16/16`, ` t9/16`, ` t0/16`, ` s58>57`; blank otherwise), the rest
    of the 40 blank; the start-up step only on "free". `koff`:
    K switches it off after the start-up, then RESET in the menu (the
    probe and the step again): it stays off. `b3rem=on|old|off|k`:
    Remember's record (K's off in flags bit 4; `old`, bank3's bit 3) and
    RESUME. Controls: `b3want=on` (K's off taken as not there) and
    `oldmark` (`merge-all`'s answer, 1 on and 0 off) must fail.
- the ten-disk drive list served (`disktest`, `fs=flashfs-m.img`, whose
  disks hold their numbers in every sector; `menu-48k`): the menu's list
  of ten mounted, then core 0's own command path (`atr400_run`,
  `atr_dev.c`, `atr_sio.c`, FatFs) given 22 passes as mkdisktest.py's set
  reads them, core 1's part played in the Pico's RAM (the DCB, AW_GO's
  byte, the count, the SEV): D1:'s filler and marker, SELECT held at every
  other pass, then D2:-D4:; D1: must go through the ten disks, D2:-D4:
  keep disks 2-4. Control: `d2moves` (D2: expected to move with D1:) must
  fail. `diskwrite`: one pass, then a sector written to D1: and read back,
  `flash_range_erase` and `_program` done by the script: one map block through
  the drive's journal; the same bytes again must program nothing.
- the cartridge loops (standard 8K, XEGS, Atarimax, MegaCart, XEX loader),
  white box: `cart_ram` is filled with a pattern and the CPU is pointed at
  the loop (from v0.0.7 the loop's set is copied into its slot from its
  load address first, as the command that picks its state would:
  `memmap_custom.ld`'s RAM code by state)
- the 400/800 ATR mode's bus loop (`emulate_atr400`, core 1's), white box,
  also at the timing margins: the boot ROM while visible and nothing while
  hidden (RD5 low), the $D5xx window (code $00-$E9, not writable) and its
  registers ($EA-$F7), the data port, and `AW_GO` (the sequence number and
  the byte written, `atr_go_arg`, as core 0 gets them), with the script
  playing core 0 through the firmware's RAM
- (branch `printer-reader`) the text reader's bus loop (`emulate_reader`, core 1's while a text
  file is open), white box, on both buses and at the timing margins
  (RASTIME low 70 and 130 ns, PAL, a slow address, the 800's late CCTL):
  the menu's ROM and the page in it (filled with a pattern), `cart_d5xx`
  at `$D5xx` and the menu's writes kept there, a read of the page's last
  byte counted in `rd_frames` and no other read (the bytes around it, the
  rest of the page), ANTIC's last row as 40 fetches in a row with the
  6502's next cart cycle right behind, moves written to `$D5E0` added up
  in `rd_moves` with their signs and not kept in the window, followed by
  RAM cycles as the 6502 makes them or by a cart cycle at once, and at
  the end a command as the menu's wait code writes it: `rd_cmd`,
  `rd_closed`, the window as written, and from then on the bus left alone
  (the loop returns to a parking loop here: the simulation runs a second
  core only for `bigcart=`, so `reader_run`, the two cores' hand-over,
  isn't run). Checked by
  breaking the loop three ways (the frame's count one byte early, the end
  at `$D5DE`, moves unsigned): each fails
- (branch `printer-reader`) the text reader opening a file (`fs=sim/flashfs-t.img readertest
  page=sim/reader-page.bin`, both made by `run_tests.sh`: a text file of
  40 CR LF lines with a blank line, a line that wraps and tabs, and the
  page `reader.c` gives for it on the PC): the menu must list it, and
  OPEN_ITEM on it must answer 7 and leave exactly that page at `$B400` in
  the firmware's copy of the menu's ROM, the ROM around it and the menu's
  directory list as they were: the file read through FatFs and the flash
  layer, and wrapped by the ARM build. With another page it fails (a
  control). The answer and the moves need core 1, which the simulation
  runs only for `bigcart=`: the page and the window are read from the
  Pico's RAM
- (branch `printer-reader`) no reboot while the reader serves (the 6502 runs from the cart's ROM
  then): `readertest` also wants the watchdog off and `diag_in_menu`
  clear with the file open, and `engine=emulate_reader fn=reader_core1
  wdcheck` runs core 1's whole routine on both buses: the watchdog off at
  every check while it serves, armed with "a command stalled" after the
  `$D5DF` write. The loop alone arms nothing: that run is the control.
  (The moves' own code is core 0's, past `multicore_launch_core1`, which
  needs a core 1: not run here)
- controls that must fail: upstream firmware, and the XL/XE loops, on a
  400/800 bus (the reader's too, branch `printer-reader`)

- the menu's real first commands (READ_CUR_DIR, GET_DIR_ENTRY) against a
  real flash file system (`fs=sim/flashfs.img dirtest=N:NAME`; the image is
  built by `run_tests.sh` with `mkflashfs.c`, from the repo's own FatFs)
- (the video player: vsim's `key=fire2` is port 2's fire, TRIG1, from v0.2.13)
- (the menu's diagnostic line: rom.h's `A8PicoCart_rom_diag_text` says where
  the firmware writes it; those 22 bytes of the ROM aren't checked)
- the menu's banner (`bannertest`): CART_CMD_BANNER chunk by chunk, each
  byte read through the bus against banner.h with the version drawn in, on
  both buses; the control (`bannertest=ctl`) expects one byte wrong
- names and drives on that file system (`fs=sim/flashfs.img drivetest`; one
  of the image's two ATRs has a name of 60 characters): the name as listed
  and what goes left of it (GET_DIR_ENTRY's $D526; $D522 on `main`), the whole name
  (GET_LONG_NAME), ADD_DRIVE and REMOVE_DRIVE (a CAR, a duplicate and a
  missing entry refused; the list kept over READ_CUR_DIR), and
  MOUNT_ATR_400 with two drives, one, and an empty list (`num_drives` and
  the paths `mountedATRs`' entries point at, read from the firmware's RAM);
  the BASIC switch
  (command $09: off at power-on, switched over with $D500 = 1, kept over
  READ_CUR_DIR); X=Boot (NO_CART answers 3, no drive mounted); and the
  printer switch (command $0C: on at power-on, switched over with $D500 =
  1, left alone by another parameter and by the BASIC switch), with X=Boot
  while it's off: the image has no `/BASIC-ROM`, so on a 400/800 bus
  NO_CART must answer 0 (the cart goes off) and on an XL/XE bus 3, and 3
  again on both once the printer is back on. With `activate=on|off` the
  run then sets the printer so, mounts `SHORT.ATR` as D1: and sends
  ACTIVATE_CART: in ATR mode the firmware's own patch of the trap
  (`atr400_run`) must be in `atr_win`, read from the Pico's RAM (no core
  1 runs here to serve it): `pprn`'s operand $FF with the printer off,
  $40 with it on, `pdrv`'s 1 (the offsets from the boot ROM's routines'
  table, checked against the two `CMP #` there). With the two values
  swapped both runs fail
- the search (`fs=flashfs-s.img searchtest`, both buses; the image, made by `run_tests.sh`: ALPHA.CAR, and GAMES/ with
  PACMAN.CAR, DISK1.ATR and a disk with a long name): SEARCH "disk" from the root gives two results, both in /GAMES,
  DISK1.ATR first; GET_LONG_NAME of the long one reads its whole name in /GAMES; RETURN on it with an empty drive list
  mounts `/GAMES/LONGNA~1.ATR`; ADD_DRIVE of DISK1.ATR puts `/GAMES/DISK1.ATR` in the list, `D1:` by its name; "zzz"
  finds none. The control `searchtest=ctl` (the long name expected missing, as if looked for in the root) must fail
- (branch `menu-disks`) ten disks (`fs=sim/flashfs-m.img`: eleven small disk images, built by
  `run_tests.sh`). `rtest=tenwrite`, on both buses: Remember on, then
  ADD_DRIVE on ten entries (each is written to flash with the list so far,
  as a version 2 record), an eleventh refused; GET_DIR_ENTRY's tags are
  `D1:` to `D4:`, ` 5:` to ` 9:`, ` 0:`, and none for the eleventh; RETURN
  mounts all ten (`num_drives` 10, ten files open, each `mountedATRs` entry
  pointing at its path); REMOVE_DRIVE takes the tenth and its tag.
  `rtest=ten` (`reset=por`): a ten-disk record in flash is pending,
  "Starting" has disk 1's name, RESUME and MOUNT_ATR_400 mount the ten, and
  nothing is written; after the cart's button it must fail. **Version 1
  records** (`v1`: the records placed are as the older firmware wrote
  them): `rtest=disks v1` and `rtest=cart v1` start what they started,
  `rtest=button v1` strikes them out, and `rtest=oldrec v1`: an old
  two-drive record reads, nothing is written until a drive is removed, and
  that goes to the other sector as version 2 with the old record left
  alone (without `v1` it must fail)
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
  everything with Remember off to neither. The type picked from the list
  (v0.3.5, `rtest=pickwrite`, `fs=flashfs-pick.img`, both buses): R008.BIN,
  8K without a header, picked as OSS 8K writes 44 in the record's byte 15,
  the same pick again writes nothing, the guess picked writes 1, and
  H45.BIN (a CAR header) writes 0 there; the control (`pickrec=0`: 0
  expected after each pick, as before v0.3.5) must fail. rp2040js can't write flash, so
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
- Flash MegaCart 4 MB (`fs=flashfs-4m.img bigcart=63`: BIG63.CAR alone, made by `run_tests.sh`): the
  engine's runs with a 4 MB image; OPEN_ITEM's answer time is printed and must be 2 s at most; `bcbad`
  with `b3on`: the failed check and the menu after it.
- (v0.3.5) the type list (the runs' options: `bus_sim.mjs`; what they must
  show: the design, `docs/superpowers/specs/2026-12-18-cart-type-pick-design.md`):
  a `.BIN` and a `.ROM` with a CAR header open at once as their header's
  type; a headerless file answers 9 with the count at $D502, and
  GET_DIR_ENTRY then gives the types' names in order, the guess first; a
  pick of a type other than the guess (OPEN_ITEM n) is served as that type,
  the model's banking, on both buses; ESC (READ_CUR_DIR) after the list,
  then ACTIVATE refused, and another entry opened then is itself
  (F01.CAR: answer 1, its 8K's preflight; a pick flag left set would give
  the list's file again); Remember starts the file after a power-on as the
  type picked (byte 15 of the record), with no list; the folder lists a
  `.BIN`. `load_file`'s other ways (`flashfs-pick.img`): a headerless 2K
  (one type, 57) lists it and `Atari 2600`, the last line of every list up
  to 512K (v0.3.23); a headerless 40K with a
  right-slot cartridge (its one type refused there) gets `Cart needs right
  slot empty`, a 3K `Unsupported ROM size `, a file that starts with
  `CART` but doesn't fit (type 2's header in 16K) `CAR file is wrong
  size`, each with nothing read at the fast divider; a headerless 16K
  named `.CAR` gets the list. A headerless 256K with a right-slot cartridge
  (`bigcart=rom256`: J(atari)Cart 256K its one type allowed there, not the
  guess) lists that and `Atari 2600` (to v0.3.22 the guess's refusal).
  Remember's type refused there (`bigcart=rom16
  rightslot resume pickrec=2`: Standard 16K; from v0.3.9 a member of 26's
  group) gets the guess's refusal too,
  nothing started, nothing written (a build that starts the first allowed
  type instead, OSS 16K 034M, fails). Controls that
  must fail.
  `pick=T` picks type T's line from the list (OPEN_ITEM of its group's first line): 15 and 40 for a 16K, 53 (Low bank
  8K) for an 8K `.BIN`, 8 (Williams) for a 64K. The controls by name: `nolist` (the image expected to open at once),
  `pickmark` (every `$D501` mark expected 0), `pickcar` (the CAR numbers' order expected), `nostart` (the size's guess
  expected first whatever the file's bytes), `bcas=T` (the script's model type T whatever was picked) and `pickrec=0`
  (no type expected in Remember's record)
- (branch `bigcart1`) carts over 128K (`fs=sim/flashfs-big.img bigcart=30|31|32|42|61|64|75`; the
  image has seven made-up CARs of those types (8 MB), made by `run_tests.sh`, each payload
  byte a function of its place, so no cartridge of anyone's is needed). The
  simulation first scatters the file system's flash sectors (and rewrites
  the map), and puts a model of the flash interface in place of rp2040js's
  stub (the SSI's registers; an uncached XIP read takes 20 flash clocks
  times the divider and 13 cycles; `bcbad`: a wrong bit now and then at the
  fast divider). Then the menu's READ_CUR_DIR and OPEN_ITEM on the CAR, as
  RETURN does:
  - on both buses the one engine (`bc800.S`): OPEN_ITEM answers 1 after the preflight at the fast divider, ACTIVATE
    starts the engine, and its two cores are held against `cartModel`, a model of the cartridge in JavaScript: the
    power-on view from the buffer, the type's own switches, the cart off and on, 4K banks, Bounty Bob's bank reads;
    on a 400/800 bus the `$9FFC` patch, on an XL/XE's the image's own byte. Every other type the same way
    (`bigcart=<type> famfs fs=flashfs-fam.img`; the image, made by `run_tests.sh`: a CAR of every type up to 128K and
    of the larger ones that came later, F01.CAR to F111.CAR, and four files without a header: `bigcart=rom16`,
    `rom32`, `rom64`, `rom128`). Bounty Bob's script (type 18) switches as the game does, by writes too (`STA $8FF6`
    .. `STA $9FF9` from the game's table at $A001, each with its `RTS`), then reads the 4K just switched a few cycles on; and
    400 switches right after cycles that aren't the cart's (the game's `LDA $9FF9` run from RAM), so that the
    buffer's fill is at every kind of step there. `b3on` sets bank 3 on for the launch (its RAM read and written
    under the cartridge and while it is off); `oscold` plays the 400/800 OS's cold start on the cartridge's side
    cycle for cycle after ACTIVATE (the RAM-or-ROM test of $BFFC, the RAM sizing at its real time, $9FFC, the init
    vector, a copy loop run from the cartridge); `c1delay=<us>` holds the second core that long at its entry (a real
    one's reset and start are not instant); `launchprobe launchby=<cycles>` reports when $BFFC is first answered
    right after ACTIVATE; `ref4=r|w` (with `oscold b3on`) puts a cycle of ANTIC's at $8000-$9FFF, a read or one with
    R/W low, before each cycle of the cold start's copy loop in turn: bank 3's RAM answers or takes it, and every
    read of the cartridge after it is still right;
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
  - a 400/800 bus (branch `bigcart-800c`: `bc800.S`, the read loop
    `bc_read` on core 0 and the bank side `bc8_bank` (an XL/XE's `bc8_bankx`) on
    core 1, **a real one** since `sim-core1-spike`: rp2040js's own second
    core (`sim/vendor/rp2040js`), in the boot ROM from power-on, started by
    the firmware's own launch (`bigcart.c`'s `bc8_word`: the inter-core
    FIFO, SEV and WFE) and reset by the PSM (`multicore_reset_core1`); each
    core has its own time in the simulation, the earlier one steps; the
    report says when core 1 reached its entry. `echoc1`, to compare only:
    the hand-played core 1 of before (the boot ROM's side of the start
    echoed by the script, a core of the script's own); `ppbsystick`: core
    1 on rp2040js's one SysTick (shared, counting with core 0's time)
    instead of the script's per-core one; `c1trace`: core 1's FIFO
    writes): the same run at the user's 800's timing
    (`td=148 delay=53` at the menu's 250 MHz, `s5clean settle=20`): types 42, 30, 61 at 100 and
    140 ns, 30, 31, 32, 64 and 75 at 140 and 180 ns, the control at 260 ns;
    with `rightslot` 4 with `Big carts: right slot empty` and no SSI
    access. `xip=7`: the flash byte's time as phase 0 measured it on the
    user's board (48-49 cycles); the default, 13, is that measurement
    loop's 55, and the runs at 140 and 180 ns pass with it too. `buf16`
    was for the build with the buffer (`BIGCART_BUF16=1 ./build.sh`): every build has it now, and neither the option nor the switch is looked at.
    Checked in every run: the menu at 250 MHz, the preflight and the loops at
    214.3 (v0.3.30), 1.15 V (the regulator's register); that both loops **run alone**: each PC in its own code,
    interrupts off, core 0 reading GPIO_IN, RAM and the uncached XIP
    window and writing GPIO_OUT only, core 1 reading GPIO_IN, its SysTick
    and RAM and writing GPIO_OE_SET/CLR, the shared pointer, its SysTick,
    its own bank and RD4's and RD5's pad control (`buf16`: the flash
    window read too, the buffer and its row written); that the flash is
    one interface: a read that finds the other core's in progress waits,
    and core 0 must never wait; that a write to the cart's addresses is
    never driven; when core 1 takes each pin S fall (one it saw: its last
    look at GPIO_IN had pin S low), and apart from those when it set its
    time without the fall, after a step whose flash read ran past it (a
    400/800's limit 48 cycles, an XL/XE's 40); where D0-D7 are let go after
    PHI2's fall, where core 0's flash loads start and core 1's start and
    end, and (`bcrun=`, both buses) RD4's and RD5's edges, timed at core
    1's writes. Every bank of the
    tour has three pairs of cycles on one address (the 6502's one-byte
    instructions): the byte must stay. An address that leaves the cart
    after the scan's sample point (no 6502 does it) keeps D0-D7 driven to
    the cycle's end: those cycles aren't checked, the cycle after them is;
  - `b3rows` (a type with 16K banks): the read loop's RAM path, which no
    cart over 128K has in this build: the simulation makes one bank's row
    of $8000-$9FFF RAM's (its 17 words and word 17 an 8K of `cart_ram`'s
    address). That bank must then have RAM there beside its ROM at $A000: read
    through the same lookup, written with the 6502's byte (back to back,
    INC's two writes to one place, over a row word's end), never driven
    in a write; a write to the ROM stores nothing, the other banks keep
    their ROM, the RAM keeps its bytes over bank switches; the report has
    the RAM reads' leads from the cycle's start;
  - `bcrun=N bcimg=BIGRANDnn.CAR` (with `bigcart=nn` and `fs=` an image
    with that file): after ACTIVATE the cartridge's own program runs on
    the bus: a 6502 (documented opcodes, every bus cycle as the chip
    makes it, the dummy ones too) started at the cartridge's start
    vector, 64K of RAM around the cart, ANTIC's fetches of BIGRAND's
    eight lines from $B800 and its refresh cycles in the 6502's way. The
    6502 and ANTIC get what the firmware has on D0-D7 70 ns before each
    cycle's end, right or wrong, and each read is checked against the
    image and the bank the program has set. The run ends when the
    program's pass count reaches N: its three error counts must be 0 and
    no read wrong. 13.2 million bus cycles a pass: a quarter of an hour
    of simulation for one run alone, and its memory grows (400 MB after
    three passes); `bcmax=N` stops after N cycles. Run by hand, not in a
    suite: BIGRAND30, 31, 32, 64 and 75 at 140 and 180 ns on both builds,
    3 passes each so far, of the 10 wanted (2026-12-02,
    [docs/TEST-LOG.md](../docs/TEST-LOG.md)).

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
- (branch `bigcart1`) the engine's counters on the menu's row 6 (`scan bigstats` on an XL/XE
  bus): placed in `bigcart_stats` before the firmware starts, they must be
  the bus timing scan's map after the cart's button (`Big42 s1 r22 l3 t4
  b55` as first built; now `Big42 m6 s1 l3 t4 r22 b55`), and after a power-on the map must be the usual `XL/XE: PHI2
  timing, no scan`
- an XEX from flash (`fs=flashfs-x.img bigcart=xex`, both buses; the image, made by `run_tests.sh`: BIGXEX.XEX alone,
  135,468 bytes, its last page part of one): the cartridge harness with the feed's loop as core 0's code and
  `xex_ahead` as core 1's, whose reads through the cached window fill the cache model a word a miss. OPEN_ITEM's
  preflight and answer (2, the size), ACTIVATE, then the loader's pages as it reads them (each page's bytes in a
  burst, RAM cycles between): every byte the file's, core 0's every load a cache hit, none while core 1's read holds
  the XIP port. `xexpages=N`: so many pages (6); `xexall`: all 530; with `b3on` on a 400/800 bus too. The controls
  `xexjump` (page 2, then 7: never read ahead) and `cachemiss` (every read a miss) must fail
- the 800's slower CCTL decode (`cctl=ns`) and an Atari clock that starts
  late or settles (`clockstart=ms`, `wobble=ms`), or never starts
- power-up: RD5 rises first thing in `main()` (`rd5by=ms`) and stays high
  until the menu is served (`readyby=ms`), even with no Atari clock
  (`readyonly`: stop there). `reset=por` makes it a power-on (the firmware
  then measures the bus until 200ms after boot); the default, `reset=run`,
  looks like the RUN pin (rp2040js doesn't model CHIP_RESET); `reset=wd` a
  watchdog reboot after a power-on
- `badcmd`: ACTIVATE_CART ($FF) with nothing chosen, as a misread command
  byte would be, must be refused with a message, not switch the cart off;
  `badcmd=atr` (`fs=flashfs.img`): the same after a disk's OPEN_ITEM with no
  MOUNT_ATR_400 (cartType ATR)
- the reset sled: after the RUN pin (the cart's reset button; `reset=run`,
  the default) on a 400/800 bus, RD5 must stay low until the cart serves
  (it rises with core 0 in the sled's loop, `emulate_reset_sled_ras`: no
  time bound since v0.0.6, whose shorter crt0 copy gets there before 1 ms;
  from v0.0.7, whose sets share their slot's addresses, with the menu's set
  in its slot too: a pc in a slot names a function only with its set there,
  as the engine's guard and the cartridge checks ask too),
  the sled's bytes must be read at $A000-$BFFF and
  $D5xx, other CCTL writes change nothing, and after the write to $D5DF the
  menu must be served within 20 bus cycles. Every 400/800 run without
  `reset=por` starts that way; `sled` reads more of it (also at the timing
  margins) and forces it, so `sled reset=por` must fail: after a power-on
  the menu is served at once. An XL/XE bus gets the menu at once

Each run's script starts once the menu loop has started (`cart_d5xx[0]` =
$11, found through the map file); without a map file (the upstream
control), once RD5 goes high.

Needs Node 18+, nothing else: rp2040js (1.4.3 with a second core, PR #112,
and the fixes `sim/vendor/rp2040js/README.md` lists) and the RP2040 B1 boot
ROM are kept in `sim/vendor/rp2040js`, so there is no `npm install` and no
download.
Put an upstream build at `build/baseline/a8_pico_cart.uf2` to include the
upstream control (checked against upstream's own `rom.h`, from git).
`node sim/bus_sim.mjs <uf2> <xl|ras> <expect-pass|expect-fail> <map>` also
takes `tads=` (address settle, ns), `td=` (RASTIME low, ns), `period=`,
`setup=` (when data must be on the bus), `cctl=`, `clockstart=`, `wobble=`,
`readyby=`, `rd5by=`, `readyonly`, `reset=`, `badcmd`, `prnkeep=`, `activate=`, `maxms=` (simulated time limit), `rom=`
(another `rom.h`), and on branch `bank3` `delay=` (an engine run's sample point, as a real
machine's scan chose it), `lead` (an engine run: per kind of read, and the
cycle before it, how early its byte was on the bus; relative, as
rp2040js isn't cycle-exact) and `nobasic`; `fs=`, `dirtest=`, `engine=NAME[:arg]` and `fn=`; and for
big carts (branch `bigcart1`) `bigcart=`, `bcbad`, `bcwant=`, `bcreuse`, `s5clean` and
`settle=` (and for the engine `xip=`, `bcrun=`, `bcimg=`, `bcmax=`, `nodma`, `famfs`, `b3on`, `oscold`, `c1delay=`, `launchprobe`,
and to compare with the hand-played core 1 of before, `echoc1`, `ppbsystick`, `c1trace`), to probe margins and reproduce problems.
Each run's report ends with the Pico's time simulated and how long that took.
(`bchot`, `bcacct`, `bigstats`, `b3rows` and `buf16`, described above as they were, went with the XL/XE's own engines in v0.2.19.)

**The consoles' games in the menu: `nestest`** (`fs=flashfs-n.img`, on both
buses). Made-up files, a good and a bad one of `.NES`, `.GB`, `.GBC`, `.A26` and `.SMS`:
listed; a good one opened answers 6 (the player's launch), a bad one 4 with its
core's own message; `.FDS` and `.NSF` are not listed. A 2600's (v0.3.25): the
`.A26` starts at once (6), the core's state says on which board; an 8K `.ROM` and
`.BIN` get the Atari cartridges' type list, and its `Atari 2600` starts the game,
no list after it; after the list the folder read again (ESC) is itself.
`nestest=ctl` expects one entry more, `nestest=board` another board (14,
CommaVid's): both must fail.

What the simulation can't do: rp2040js isn't cycle-exact and models no
analogue effects or flash timing; it can't emulate flash writes (only
`usb_sim.mjs` below does the firmware's writes itself); and it only knows
the bus timing you give it. A bus where CCTL settled with the address
passed here while a real 800 hung, until `cctl=` existed.

**The replay:** `bus_sim.mjs ... replay=TRACE` plays a cycle trace of the diag repo's Atari simulator (`tools/sim.py
--cycles --cycletrace FILE`; `sim/trace.mjs` reads it) to the firmware in place of a script, cycle by cycle, with no
feedback: the Atari's cycles are the trace's whatever the cart drives. Every read of the cartridge's must have the
trace's byte on D0-D7 in the check window, no other cycle be driven, RD4 and RD5 be as the cartridge holds them. The
menu ROM from power-on (`reset=por`, to its first `$D5DF` write, which the firmware must have taken), or a cartridge
(`bigcart=T bcimg=FILE coldstart=HEX`, from the OS's cold start on). The control `replaypoke=CLOCK` flips the trace's
byte at that clock and must fail. By hand, not in a suite: the options are in `bus_sim.mjs`, at "replay=".

**The lockstep** (from the `cosim` branch, merged for v0.3.19):
`bus_sim.mjs ... lockstep` is driven by the diag repo's `tools/sim.py
--cycles --pico UF2 --picofs IMG --picosim bus_sim.mjs` (the real OS, the
menu's 6502 code and a cartridge's or an XEX's own program on a simulated
Atari, every bus cycle answered by the firmware: see that repo's
`docs/design/cycle-trace-format.md`). With `bigcart=xex xexcheck=FILE`
(the XEX alone in `fs=`) it checks every byte the feed serves at $D5xx
from ACTIVATE on against the file (the page as the loader's $D500/$D501
writes set it) and reports core 0's cache hits and misses. `sim.py` takes
a `.xex` with `--pico` only with a change of its own (in this session a
scratch copy: skip its own XEX loading, pass `bigcart=xex xexcheck=` for
`bigcart=`/`bcimg=`). About 50-140 wall seconds an Atari second.

## On USB: `sim/usb_sim.mjs` (in `sim/run_all.sh`)

Runs the firmware on USB (no Atari clock) in rp2040js, sends it `F`, the
flash read test, and checks the report. rp2040js's SSI is a stub, so the
script has a small model of the flash interface (the SSI's registers,
direct transfers, memory-mapped reads through the uncached window, boot2's
and the boot ROM's standard SPI, the firmware's flash writes at its start
on USB). The run checks: the report to its end; no flash code while the
SSI is off its normal setup; the SSI, `clk_sys`, the watchdog and the pins
back afterwards and the main loop going on; no bus pin driven; and the
test's own lines (`second pass differs in 0 of 1024 blocks`, `delay 3: no
bad blocks in 3 passes`). Until the merge of `bank3` and `bigcart1` it also
ran `M`, the flash read measurement (big carts phase 0), in 18 runs with
their controls: the measurement was removed then for RAM, and `cmd=M` is
refused now. What it can't show: anything about the real flash chip or
SSI.

`cmd=T` sends `T`, the flash byte test (`flash_test.c`'s
`flash_byte_test`, from v0.2.2), instead: its logic only. On the cart `T`
measures how one byte is read from flash at the cart's clock and the big
carts' divider 2, RX delays 1 and 2: the read's time in clk_sys cycles and
the wrong bytes, by `a` today's XIP read (32-bit frames), `b` the same
with 8-bit frames, `c` a direct 8-bit read, polled and with a fixed wait
([../docs/DEVELOPMENT.md](../docs/DEVELOPMENT.md), "Flash and diagnose").
Here the model answers a memory-mapped read in 8-bit frames with the right
byte after 14 flash clocks, so the run says nothing of what the chip does
there, which is what `T` is for. It checks the report to its last line,
`flash byte test done`, a memory-mapped read only in 32-bit frames or
`T`'s 8-bit ones, and the same as for `F`: the SSI, `clk_sys` and the pins
back afterwards, the main loop going on, no bus pin driven. One of `run_all.sh`'s runs since
v0.0.23, after `cmd=F` (alone: `node sim/usb_sim.mjs <uf2> <map> cmd=T`). `bus_sim.mjs`'s `fault0`
(v0.0.23): core 0's fault in the XEX feed (`engine=feed_XEX_loader`, `_ras`, or `emulate_bank3:1`), a stale word past
a short list (the old CAS feed's) sending the page past SRAM, the bus error modelled (rp2040js raises none): D0-D7 inputs after it and
nothing driven, core 0 ending in `hardfault_report`. On the real
cart `T` can hang at step `b`, with interrupts off: the line before it
says so (`... the XIP waits for ever with 8-bit frames: unplug it`). Eject
the drive first, as for `B`: the drive's sector map is written by a 250 ms
alarm after the last write (`msc_disk.c`).

`cmd=?` and `cmd=B` (both in `run_all.sh`) send `?` and `B` as a terminal
does: rp2040js's host model of a CDC port (`USBCDC`) enumerates the cart's
device and sends the key, so TinyUSB's RAM code runs (its interrupt, the
endpoints). `?` must answer its boot line and the main loop go on; `B` its
line, then the boot ROM's `reset_usb_boot`: the watchdog's reboot with the
vectored-boot mark (scratch 4 `0xb007c0d3`) and an entry in the ROM
(scratch 7), the ROM's USB boot (RPI-RP2). `B` is how a cart with its case
closed is flashed: a USB boot without it means BOOTSEL and the case open.
rp2040js has no frequency counter, which `?` times the ring oscillator
with: the script answers FC0 at once. Their control (not in the suite): a
UF2 whose `dcd_rp2040_irq` is `0xde` bytes in its load image fails both,
nothing enumerates.

## The bus timing scan after RESET (branch `scan-drift`)

In `sim/run_all.sh` on branches `scan-drift` and `reader-scan-drift`
(finding 11): `scan rescans=N` presses RESET in the menu N times after the
first scan, the Pico not restarted (the menu's RESET routine's ROOT_DIR,
then the scan again); each scan must start where the first did, at the
measurement's starting point (`ras_first_delay`), and choose what the
first chose. Run with N = 3, also at `td=130`. The control `drift` sets
`ras_first_delay` to the point in use before each scan, as before the fix,
and must fail (`main`'s firmware chooses 56, 62, 66, 68 and misreads at 68).

## Test cartridges over 128K: `mkbigtest.py` (branch `bigcart1`)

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

A good run: `PASS` counts up (about 5 s a pass for 256K, 18 s for 1 MB, 35 s for 2 MB), and `ERRORS`, `WRONG BANK` and
`BAD SUM` stay 0000:

      BIG CART BANK TEST    CAR TYPE 42
      PASS 0003   BANK 5A
      ERRORS 0000  FIRST BANK -- AT ----
      WRONG BANK 0000   BAD SUM 0000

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
`tads=180`. `altirra/bigrand.py` runs the BIGRAND cartridges in Altirra's
own cartridge emulation until each has done 10 passes with its three
error counts 0: a check of the test (the images, the routines, what the
program expects) on an emulated 800, with nothing of the firmware in it.
About 8 s a pass for every type. With `--rand`, `--types` takes 45 types: the seven over 128K, and Williams, Express,
Diamond, SpartaDOS X, Atarimax 128K, Turbosoft, Atrax, MegaCart 32K-128K, SIC!, XEGS and switchable XEGS 32K-1 MB, XEGS
64K's banks 8-15, Flash MegaCart 4 MB and the J(atari)Carts. Not OSS, Bounty Bob, Microcalc, Phoenix, Blizzard and the
images without banks: the test's banks are 8K or 16K, switched to a number.

`--off` makes `BIGOFF<type>.CAR` (`bigtest/bigoff.asm`; 16K banks switched
by a written byte: 63, 27-32, 64): what sf2 (Street Fighter II, CAR 63)
does and BIGRAND never: the cart switched on and off again for every
byte, by sf2's own copy loop, and the computer's RAM under the cartridge
written, read back and read in turn with the cartridge. Its counts: RAM
BAD, CART BAD. `--antic` makes `BIGANTIC63.CAR` and `BIGANTIC28.CAR` (the
same on a MegaCart 64K; `bigtest/bigantic.asm`): ANTIC fetches a screen's
rows and its character set from the cartridge's $8000-$9FFF in mode 4, as
sf2's text screens do, and GTIA's collisions count what it read wrong.
Four blocks show the same five bars (red, green, blue, red, green) with
gaps between: 1 rows and set from the cartridge, 2 rows from the
cartridge and set from RAM, 3 rows from RAM and set from the cartridge, 4
both from RAM (the control: its count must stay 0000). Black players and
missiles stand over the gaps, whose characters are empty while every
other character of the set but the bars' is solid: a wrong row byte in a
gap, or a wrong byte of the set for a gap's character, is a collision,
and a block with one in a frame counts 1 (half the cells are watched; a
wrong byte in a bar is a hole or a wrong colour for the eye). The top
four lines are the four modes with their four blocks' counts (hex), the
running one marked `>`, 8.5 s each: BUFFER (the bank never changes: from
the cart's RAM buffer) or FLASH (the bank switched away and back in every
vertical blank and before every block, as sf2 does: every byte from
flash), the 6502 in RAM or calling into the cartridge (CRT). A count in
block 2 and not 3: the rows; in 3 and not 2: the character set; only in
FLASH modes: the bytes from flash come too late for ANTIC. Checked in
Altirra: both images 0000 in all modes over 2200 frames, and with one row
byte or one set byte spoilt (`--spoil 28:0:8104`, `28:0:9200`) the counts
run in every block (the RAM's copies are made from the cartridge). The
bus simulation has no GTIA and no interrupts: not there. In it, `bcrun=` on an
XL/XE has the MMU: S4 and S5 go low only while RD4 or RD5 is high, the
RAM under a cartridge that is off is the 6502's, and the report says
where in the cycle RD4/RD5 change; `anticcart` makes ANTIC's fetches a
screen that is all the cartridge's (display list, rows, character set,
players, both 8Ks in turn), `anticads=ns` gives ANTIC's cycles their
address that long after PHI2's fall (v0.2.22, BIGRAND63, `anticcart`:
right at 140 and 180 ns, bytes late at 220). `noref` leaves
ANTIC's refresh cycles out (the 6502 has them: a machine where they are
no free cycles for the cart's buffer), `anticfrom=N` shows no screen in the
first N frames (the time a new bank's fill may take). `mkbigtest.py --vbi
8:e7::e0:2` is sf2's text screen as its code has it: the screen's bank
($E0) is not the power-on one, the music's ($E7) is away once a frame, and
the wait leaves 1 cycle in 19 that isn't the cart's (sf2: `CMP $01 / BEQ`
at $B84B, 1 in 6, but 144 of its 240 display lines are held by WSYNC in
the bank's DLI code). `--vbi 8:e7::e0:2:e1:2`
changes the screen's bank ($E0, $E1) every 2 frames (`:1`: every frame):
sf2's menu clicked fast, its animations: the new bank has to be in the
cart's buffer before the next screen. The simulation has the RP2040's XIP
cache for the read loop's bytes (the views' words in the cached window):
16 KB, 2 ways, 8-byte lines; a hit as from RAM, a miss the uncached
read's time and 3 cycles; `cachemiss` makes every such read a miss (the
worst case), `warm=N` counts what ANTIC reads wrong or late in the first
N frames and fails on none of it (the frames in which the cache gets a
screen's bytes).

Checked by hand on 2026-11-30, not in a suite (Altirra with its own
cartridge emulation is not part of `run_all.py`, which models our cart):
every type in Altirra 4.40 on a 64K 800XL ran its passes with all three
error counts 0, and the spoilt image counted one error a pass at bank $1B,
$9234; and each image through the firmware's engines in the bus simulation
(`bus_sim.mjs bigcart=T bcimg=build/bigtest/BIGTESTT.CAR fs=` an image
made by `mkflashfs` from that CAR): every byte right.

## Quick test disks for the drive list: `mkdisktest.py` (branch `menu-disks`)

    python tests/mkdisktest.py DIR --count N

Writes `DTnn-01.ATR` ... `DTnn-NN.ATR` (a set of N = 2-10; 18 sectors each,
no DOS; never in git) from `tests/disktest.asm` (MADS). Put a set in the
drive list in order (01 first) and boot any of them: the screen shows in
big letters which disk D1: has (`D1: DISK 03 OF 05`), which disks D2:-D4:
have, and a read count; any key reads again, and SELECT held at a key
gives D1: the next disk. `NO DRIVE` for a drive past the list, `OTHER
DISK` for a drive with a disk of another set. The Altirra "test disks"
runs above use the same program; on the real machines it is the quick way
to try the drive list instead of a long game.

## RAM-only check: `ram_only.sh`

WSL/Linux, after `./build.sh`. The big carts' code changes the SSI's setup
and reads flash at clk_sys/2 from RAM; a call or a literal into flash there
would hang the Pico or run garbage (USB `F` once did, docs/TEST-LOG.md,
`370fd65`). In the build's disassembly every `bc_*` function in RAM, and
the 7 that must be there, may call only RAM (`bl`, and not through a linker
veneer, which may jump on to flash), call through a register only in
`bc_leave` (the boot ROM and boot2's RAM copy), and hold no flash address
but the uncached window's base: `bc_ssi`, `bc_leave` and `bc_preflight` for
the check before a big cart starts, `bc_enter` and the engines `bc_run_s5`,
`bc_run_s4s5` and `bc_run_16k` (assembly: their local labels aren't
symbols, so each is one body in the disassembly) while it runs. The
control: `bigcart_load`, flash code, must fail the same check.

**The 400/800 engines** (`bc800.S`: the read loop `bc_read` on
core 0, the bank side `bc8_bank` and an XL/XE's `bc8_bankx` on core 1) are held to
more, since nothing may run or touch the flash beside them from a cart's
start to the cart's button: no call or return of any kind, no stack (sp
is a pointer, set once), every branch inside the function. The read
loop: every load one of GPIO_IN, the shared pointer, INTERP0's result, the view's
word, its RAM words, the byte itself (the uncached XIP window, or RAM the view names)
or a literal; every store GPIO_OUT, D0-D7's direction off, INTERP0's inputs, or a written
byte to the RAM the view names. The bank side: loads GPIO_IN, its parameters, SysTick's value
and literals, stores GPIO_OE_SET and _CLR, the shared pointer, the
bank's number, SysTick's registers and RD4's and RD5's pad control (the
build with a buffer: the row's words and four bytes of flash through
them read, the buffer and its own row written). Their control: the XL/XE
engine `bc_run_16k`, which counts through a literal's pointer, must fail
both. (The bus
simulation checks the same while the engine runs: above.) (Until the
merge of `bank3` and `bigcart1` the flash read measurement's 14 `fm_*`
functions were checked too, with `fm_sweep_line` as the control: removed
then, for RAM.)

## Stack room: `stack_room.sh`

WSL/Linux, after `./build.sh`. Core 0's stack starts at the top of
SCRATCH_Y and grows down into SCRATCH_X, where core 1's stack is; deeper
than the room between them, it overwrites core 1's frames (the bus loop's
pointers: the Atari crashed after a print file's sync, docs/400-800-PORT.md,
"Lessons"). From the build's disassembly: each function's frame (its
prologue's `push`, `sub sp` and `add sp` of a literal) and calls (`bl`, a
veneer to its target; not through a pointer); the deepest path from `main`
must fit between `__StackTop` and core 1's stack (`__StackOneBottom` plus
`core1_stack`'s size), and core 1's deepest (its entries, a HardFault's
frame and report) in its own. The control: `flash_fs_write_FAT_sector`
must show its 4K buffer. Fails on `main` `e59962e` (7432 bytes deep, 4096
of room).

## No personal paths: `check_private.py`

    python3 tests/check_private.py [repo]

Run by `run_tests.sh`. Every tracked text file is checked for a home folder
(as Windows, WSL, Git Bash or Linux write it), a network share, and e-mail
addresses other than GitHub's noreply ones; and no game file may be tracked
(`.nes`, `.fds`, `.nsf`, `.gb`, `.gbc`, `.a26`, `.sms`). It lists the lines and exits 1
if it finds any. Binary files, the generated ROM headers and FatFs are
skipped, and so are its own patterns. The rule (the user's): no personal
paths or details in the repository; the docs say "a backup on the user's
PC", not its path.

## Flash file system images: `mkflashfs.c`

`mkflashfs out.img file...` builds the cart's flash file system (flash_fs's
sector map at 1MB plus a FAT volume made by the repo's FatFs, of the cart's
size, `SECTOR_NUM`) on a PC, for
`bus_sim.mjs fs=`. An argument ending in `/` makes a folder for the files
after it. `run_tests.sh` builds it and makes `sim/flashfs.img` and, with a
folder, `sim/flashfs-r.img`.

The emulator is instruction-accurate, not cycle-exact, and doesn't model the
analogue side (bus capacitance, buffer delays beyond the fixed setup
allowance), so a pass here is evidence, not proof: the real test is an
Atari 400 or 800.

## The timed code against the cart's: `engine_identity.py`

`python3 tests/engine_identity.py REF.elf NEW.elf [name...]` (WSL, the ARM
tools on PATH; `REF` is the previous build, and with no name the list is the
script's own, 36 names) says one of four things for each function. **`same`**:
every instruction, literal and caller as the reference's (addresses in
flash or RAM compared as symbol+offset). **`literals`**: the same
instructions in the same order with the same pc-relative offsets, and only
literal-pool words differ, each printed `old -> new` (as symbol+offset when
the word is an address in flash or RAM, as the numbers otherwise: an offset
from a base held in a register is a number); a place moved, the code that
reads it did not. **`callers`**: the body the same, a `bl` to it from other
functions, both sets printed (`literals, callers` when both). **`DIFF`**:
an instruction differs, a clone of the name exists or the name is missing
(the whole diff; literals or callers that also differ never
turn it into anything else). The exit code counts `DIFF`s only, so
`literals` and `callers` are never accepted by the script: a task that
moves a place or a call lists the names it accepts for each, and whoever
reads the output checks the names and the printed words against that list
(any literal counts, a mask as much as an address). `test_engine_identity.py`
(in `run_tests.sh`) checks the four on made-up disassembly, no ELF needed.
From v0.0.7 the RAM code is in sets that share a slot's addresses
(`memmap_custom.ld`), and objdump names a place after the nearest symbol
below it, maybe another set's: a branch target, an `ldr`'s word or a literal
inside a function of the section being read is named from that section's
functions, and a function's body ends at its `nm` size (the fill before a
set's linker stubs is not its code). On builds without sets that names the
same places as before: v0.0.6 against v0.3.19 prints A3's lines exactly.
`ram_only.sh` checks the engine's branches by address for the same reason.

## Static timing: `critical_path.py`

Reads `arm-none-eabi-objdump -d` output and reports, for each emulation loop,
the worst-case cycles from seeing PHI2 (or, for the 400/800 loops, sampling
the bus) to driving the data bus: `python3 tests/critical_path.py PREVIOUS.dis NEW.dis`
(`arm-none-eabi-objdump -d --no-show-raw-insn` of each ELF). With no name it takes
`engine_identity.py`'s 19 loops; it ends with 1 if a loop's worst path is longer than
the base's (`SLOW`; a loop the base has not got prints `SLOW` with 0 as its base), or if NEW has no count for a loop (`NONE`: not measured).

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
- **bank 3 RAM** (branch `bank3`; `altirra/bank3.py`): the menu's real RAM probe under OS
  rev. A and B on an 800 with 16K, 24K, 32K, 40K and 48K and on the 800XL
  (the compares passed per region, RAMSIZ, the verdict, the line on row 6
  after `?` twice; the test disk then boots as before: the probe changes
  no RAM). From `menu-48k` the line is on row 5 with, on a 32K 800, the
  start-up self-test's tail (` t16/16`; a 32K case whose self-test fails,
  the model's RAM taking no writes: ` t0/16`), and row 0 has bank 3's mark:
  "K=48K" in inverse on a 32K 800, normal after the failed self-test, none
  on the 16K, 24K, 40K and 48K 800 and the 800XL. Then key K and the launches on a 32K 800: the test disk finds a
  48K machine (RAMTOP and RAMSIZ $C0, RAM at $A000); X=Boot; X=Boot with
  the printer off, where the cart is nothing but the RAM and the OS's own
  power-on test counts 48K; an XEX whose only segment is at $9000 runs
  there and reads back what it writes. Controls: without K that XEX never
  starts, K twice is off, and on a 48K or 16K 800 K is refused (no mark).
  After K, row 0's mark (inverse on, normal off, none where refused) and
  row 5 blank are checked. With the firmware's `BANK3_AUTO` (`run_altirra.BANK3_AUTO`, on
from `merge-bank3-bigcart`'s build 2) the cases press K as often as the
state they want takes, the start-up's mark is checked, and: with
Remember (the default, K's off in the record, a 48K 800, a failed
self-test, which still starts the disk with 32K); RESET in the menu
(`.warmreset`) with bank 3 on (on again, a second self-test) and after K's
off (still off); the flash reset on a 32K 800 (the start-up step runs
after its prompt, on). With `BANK3_CARTS` Remember starts its 8K cartridge
at power-on with the cart as the RAM at $8000 (RAMSIZ $A0; $40 on a 16K
800). The model's bank 3 is two RAM layers; it has no bus and no RD
  lines, so it shows the 6502 side only;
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
  inverse and the credit, and row 5 nothing; then the banner as the ROM had it at the menu's
  start, and the scan's map on row 5; then as at first. The logo, the
  list (rows 6-21: the file's name on row 6), the help line (row 22) and the switch line (row 23)
  (rows as on branch `menu-disks`; on `main` the map is on row 6, the
  list's header on row 5, the switch line on row 22 and the help line on
  row 23)
  must not change, and RETURN must then boot the disk;
- (branch `menu-disks`) the list ("menu list 16 rows ten disks", on an 800; the model's directory
  has 20 files, the first with a name of 34 characters). Keys go in one at
  a time, each when the menu is where the last should have left it, and
  seventeen screens are saved with the cursor's player/missile data: `>` on
  ten entries (tags `D1:` to `D4:`, ` 5:` to ` 9:`, ` 0:` in inverse left of
  rows 6-15, the names from column 4, the long one in columns 4-37), `>` on
  an eleventh (not taken); down to the page's sixteenth row (21), on to the
  second page (entries 17-20 on rows 6-9, the rest blank), to its end, and
  back up to the first page with the highlight on row 21; `<` (the tenth
  disk's tag goes); `?` (the scan's map on row 5, the list as it was) and
  `?` again; ESC, a letter and RETURN: the search box on rows 8-10, then
  the search's list with "[Search results]" in inverse on row 5 and no rest
  of the box; `?` there (the map, then the search line again); B: the
  directory, row 5 blank. Then the page keys: `*` (the second page, the
  highlight on the same row), `*` on the last page (the highlight to the
  last entry), `+` (back a page, the same row), `+` on the first page (to
  the first entry), CTRL and `*`, CTRL and `+`, and the stick right and
  left (a copy of the ROM whose menu reads a RAM byte for the joystick).
  In each screen rows 0-4, 22 and 23 must be the
  logo, the title, the help line and the switch line, and the cursor must
  be four scan lines of players 0-3 and missile 0 on the highlighted row
  and nothing else. The model's menu must have had 11 ADD_DRIVE, 1
  REMOVE_DRIVE and 1 SEARCH. **Its control:** the same with a copy of the
  ROM that reads the tags from $D522, where they were: it must fail. (That
  the bar reaches column 37 on the screen was looked at once in a picture:
  the missile's position and width are write-only registers.);
- the menu's fixed rows, in every run that saves a screen
  (`run_altirra.fixed_rows`): row 0 is the logo's first line and nothing
  else, row 23 the switch line, ` Option=BASIC   P=PRINTER   R=REMEMBER  `,
  with exactly the words of the switches that are on in inverse, row 22
  the help line, `Ret=Run < >=Drive B=Back X=Boot Esc=Find`, in inverse
  (as on branch `menu-disks`; on `main` the switch line is row 22 and the
  help line row 23, `Ret=Run </>=Drive B=Back X=Boot Esc=Find`);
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
- (branch `printer-reader`) a file per print. The model has the firmware's rule (a record starts a
  new print file if it's the first since ATR mode started, or comes 10 s
  or more after the last one) and reports where each file starts in the
  text and the pauses between records. Every run that prints must have
  the files the pauses call for, none empty, together the whole text. The
  test disk's two passes print about half a second apart: one file. Two
  runs ("a new file after 0.3 s", OS rev. B and the XL OS) set the
  model's pause to 0.3 s, and each pass's text must then be a file of its
  own. The firmware's side (the numbers, the 10 s, the files on a FAT
  volume) is in the unit tests: Altirra has no clock that runs 10 s for
  nothing;
- (branch `menu-disks`) the quick test disks for the drive list ("test disks", on an 800 and an
  800XL; `tests/mkdisktest.py` and `disktest.asm`, which are also what the
  user runs on the real machines: `python tests/mkdisktest.py DIR --count
  N` writes `DTnn-01.ATR` ... for a set of N = 2-10; 18 sectors each, no
  DOS, never in git). A disk shows in GRAPHICS 2 which disk D1: has
  (`D1: DISK 03 OF 10`) and which D2:-D4: have, from a marker sector read
  through SIOV, `NO DRIVE` for a drive that doesn't answer, and reads again
  at any key (each time a filler sector first, another one each time, so
  that auto-flip never takes a key for a retry: `test_atr_dev` has that
  read pattern too). The model has a list of five, ten or three of them
  (`multi=`: one image, the disk's number put into the marker as the
  drive's disk says), and the trap reads a RAM byte for CONSOL: for each
  disk of the list a key with SELECT up (D1: as it was), then one with
  SELECT held (the next disk, disk 1 after the last), and one more held
  (no second swap). At every read the disk's results and its screen must
  say D1:'s disk, D2:-D4: disks 2-4 (with three: D4: `NO DRIVE`, through
  the real SIO bus), and the count; the trap passes min(disks, 4) drives
  on. The control: a list of nine with the set of ten must fail;
- from the menu with two files ("menu two drives", on an 800): `>` on the
  second (the test disk), `>` on the first (a data disk) and RETURN on the
  first; on the way `+` must do nothing, `-` move the highlight up, and `<`
  remove the last drive. The drive list must be what ATR mode serves, as in the firmware
  (`mount_drives`, `atr400_run`): the model's menu directory is its images,
  and its ATR mode has the list's drives in the list's order, so the test
  disk must boot as D1:, find the data disk in D2:, and the trap pass two
  drives on (`pdrv` = 2). (Branch `menu-disks`: the model has two images: its swap key and
  auto-flip give D1: the other one, and D2: keeps the list's second, as
  the firmware does; lists of more than two are the firmware's own tests',
  above.);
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
- (branch `bigcart1`) cartridges over 128K ("big cart" runs; the model's `BIG`: the menu's one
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
- (v0.3.5) the type list (the case names: `run_all.py`): the model's
  OPEN_ITEM on a headerless entry answers 9 with a list, as the firmware's
  `load_file` does. The list screen must show the header `Select ROM/BIN
  type` (row 5, inverse) and the types from row 6 (the guess first,
  highlighted) and ` X=Boot Esc=Back` at the help line's right (v0.3.5 to
  v0.3.8: no header, the list from row 5, `[Pick cart type]`), and RETURN
  must start the highlighted type (the guess), down and fire the second
  (type 3); ESC, B and the stick's left on the list's first row must bring
  the folder back, the highlight on its first entry, the directory read
  again without UP_DIR, with nothing started. Each on OS-B and the XL OS.
  The model's picks are lines, a line a type, a group's lines under one bar (`run_altirra.bigcart_groups` reads
  `bigcart.h`'s `as`): with the 16K file's list (`PICK_16K`: 2, 26, 40, 15, 3, 45, 105 and `Atari 2600`) the bar must
  cover rows 6-7, after down row 8 alone, and after down and up rows 6-7 again, where RETURN starts the guess;
  `Atari 2600`, the last line, is barred alone, and RETURN on it starts type 200. Besides the control below, a model
  that marks no line (the bar one row) must fail.
  The control, a model that lists the guess second, must fail. With the
  new menu ROM the "menu stick left" cases (the stick's left on a list's
  first entry) still pass;
- (branch `printer-reader`) the text reader ("text reader" runs, `altirra/reader.py`; an 800 with OS
  rev. B and an 800XL). The model's first file is a text file
  (`README.TXT`): OPEN_ITEM answers 7, and until the next command the
  model keeps a page in the ROM as it serves it (`$B400`: 23 rows of a
  made-up file of 60 rows from the top row on, and that row's status
  row), which a write to `$D5E0` moves. Each run saves the menu's screen
  and the start of the OS's display list (`$9C20`) in the menu, and the
  page as ANTIC gets it (`$B400` in the cartridge's window) with the
  display list each time the reader's loop comes round, a key put in
  between. "open, keys, leave, again": RETURN; `=`, CTRL-`=`, `=`, `-`,
  X, SPACE, CTRL-`-`, `-`, `-`, `=`; then the pages: `*`, CTRL-`*` (it
  stops at the file's end), `+`, CTRL-`+` (it stops at the start), `*`,
  `-`; ESC; RETURN, `=`, ESC (the moves the model must get: 1 1 1 -1 -1 -1
  -1 1 23 23 -23 -23 23 -1, then 1; the stick run adds right and left: 23,
  -23). The display
  list's screen address must be the menu's (`$9C40`) in the menu and
  `$B400` while the file is open; the page must show the rows each move
  leads to (X and SPACE: none; up at the top stays); the model must have
  got exactly the moves 1 1 1 -1 -1 -1 -1 1 and 1, two opens, READER_CLOSE
  ($0D) twice and no write to `$D5E0` with no file open; and the menu's
  screen after each ESC must be what it was before, to the byte. "RESET
  while open": after three moves the debugger presses RESET; the reader
  must be ended by the menu's ROOT_DIR ($04) and the menu's list be back.
  "the stick and the trigger", with a copy of the ROM whose
  `read_joystick` reads two RAM bytes for STICK0 and TRIG0: the trigger
  opens; the stick held down for 30 frames gives 4 or 5 moves down (one
  at once, then one every 8 frames), a push up one move up; the trigger
  leaves. Checked by breaking the ROM (the address not put back on
  leaving, up sending 1): the runs fail. What the page holds, and which
  core serves it when, is the firmware's: the unit tests and the bus
  simulation;
- (branch `printer-reader`) the hand-over after a menu command, in every run that starts in the
  menu: the firmware serves nothing from a command's `$D5DF` write until
  it has done it (for the text reader: until the other core has the bus),
  so the 6502 must be in RAM. For 400 cycles after such a write the model
  answers `$D5xx` as an undriven bus, and the run fails if the 6502's PC
  is in `$A000-$BFFF` meanwhile (the model's `$D7FC`). Three reader
  controls must fail (OS rev. B): the model answering at once, so the
  menu is back in its ROM too soon; a ROM whose cursor up sends a line
  down; a ROM that doesn't put the screen address back on leaving;
- with a byte of one sector's data spoiled in the model, on its way to the
  6502 (reads of sector 100) or from it (the test disk's write), once per
  command or every time: the trap's sums must catch it. Once: the test disk
  passes and the data went over the bus a second time; every time: those
  commands end with $8F (SIO's checksum error) after three tries, and the
  test disk reports exactly those. On an 800 (OS rev. B, SD and DD) and an
  800XL.

- the deferred VBI during a fast load (`altirra/vbitest.asm`, "deferred VBI"
  runs): 160 reads of one sector back to back, with a deferred VBI routine that
  counts. The OS skips a VBI's deferred part for the whole of an SIO call, so
  through the trap such a load got it in 0 to 6 of its 38 to 48 frames, and Mr.
  Robot, whose title needs one while its second part loads, crashed. The trap's
  exit waits for one in every 8th frame: the routine must have run that often.
  Then 8 reads with the VBI off and 8 with a VBI routine of the program's own,
  both with RTCLOK stopped at 0: the wait must end by itself. Last, 160 reads of
  a sector the disk hasn't, with a deferred routine that calls SIO itself: every
  outer call must come back with its own status (the wait of branch `xl-robot`,
  inside SIO, failed that in 1 to 40 calls). An 800 with OS rev. A and B and an
  800XL, each with three answer times of the model's.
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

**Tapes** (`docs/atr-400-800.md`, "Tapes") never run in Altirra (the user,
2026-12-01: it loads tapes the real 800 never does); the tape cases still in
`formats.py` and `resetbutton.py` are the first way's, not run. `test_cas.c`
covers `cas.c` on tapes made in the test: SIO's checksum, part 1's NREC + 1
records and the next request getting part 2's first, records past `baud` and
unknown chunks, a wrong checksum, short records and a program's own lengths up
to 512, the tape's end, and the refusals. `test_tape.c` runs the boot ROM's own
tape code (`CasBoot`, the window's pieces, the copy routine `atr_tpl.c` makes) and
the real OS ROMs (`altirra/roms`: OS A, OS B, XL rev. 2; left out where they
aren't) in a 6502 on the PC, a VBI a frame, the cart's side by `cas.c`: a tape in
two parts, its part 1 loaded over page 6, whose program reads "C:" to its end,
then through SIOV a record of 40 bytes, one with a wrong sum, and past the end;
status, stack, CRITIC, the motor, BOOT?, CASINI and VVBLKI are checked, and that
CRITIC set by the program takes no record, that a key's IRQ under the VBI ends,
that the VBI's second stage runs while records load, that C:'s open doesn't wait
for a leader, and that the program's own CDTMF3 ($FF, 1) is left alone. Controls,
each must fail: no `TapeVbi`; without its I test, its `sty CASFLG`, its `sty
Critic`, its end of the leader's wait. The record
after part 1 is compared with what the OS's own RBLOKV makes of it. Real tapes by
hand:

    test_tape ROMDIR -secs 60 TAPE.CAS

The bus simulation's `tapetest` (`flashfs-f.img`: a CAR, `mkatx.py`'s ATX, an
ATR, `mkcas.py`'s tape, that tape with an `fsk ` chunk, one with no boot file)
runs the firmware's own path on both buses: the refusals, the window with the
pieces in it, part 1 to LOAD and its $88, the program's reads, and VVBLKI's way
out 5 s after the last record (the Pico's timer put on; `tapetest=early`, a
control, expects it after 4). No core 1 runs there: the
test plays its part.
None of this is a POKEY, an ANTIC or a real bus: the 800 and the 800XL decide.

**Image formats: `altirra/formats.py`** (branch `formats`; its made-up cases run in
`run_all.py`). ATX: the made-up protected disk (`mkatx.py`) with
`altirra/atxtest.asm` in its boot sectors boots through the trap on OS
rev. A, rev. B and the XL OS, and the program must get what a protected
disk's loader asks for: `$90` with the data and the FDC status for the CRC
error, the missing, the long and the deleted sector; the two copies of the
duplicate taking turns over eight reads back to back; weak bytes that
change; eight reads of one sector in 100 frames (a turn of the disk each);
a write refused. The model (`a8pc400.atdevice.in`, `ATX`) serves the file
as the firmware's `atx.c` does, with Altirra's cycle count for the clock.
Two controls must fail, and do: the same ATX answered without the drive's
timing (one copy of the duplicate eight times), and the disk as a plain
ATR (no error status).

With real images, which aren't in git:

    python tests/altirra/formats.py --rom build/rom/A8PicoCart.rom --images DIR [--secs 90]

Each `.atx` in DIR runs on an 800 (OS rev. B) and an 800XL three times:
through the trap; in Altirra's own drive without the cartridge (`/diskemu:810
/accuratedisk`: without the second switch Altirra answers as fast as it
can, and a timing check fails there too); and through the trap without the
timing. A pass: the trap run and the reference asked for the same sectors
in the same order and got the same statuses, nothing went past the trap,
the run didn't stop, and at most 2% of the RAM at $0700-$BFFF differs at
the end. The run without timing is reported, not judged. Each trap run's
reads are saved as `.trace` for `atx_replay` (above). 2026-11-29, the
user's `Necromancer.atx`: 147 sector reads, one of them the CRC error,
identical to Altirra's 810 on both machines; RAM 0.19% and 0.20% apart
(the title's animation); the title on screen; without the timing the
loader jams (a KIL at $09B6, its "copy" branch). Replayed through `atx.c`:
all 147 the same.

`altirra/launchdl.py` (by hand; `--rom build/rom/A8PicoCart.rom [--os OSB.rom] [--car IMAGE.car]`): a cartridge's start
from the real menu ROM on an 800 with OS rev. B, with bank 3 under it and without. The menu must turn ANTIC's display
list DMA off itself in scan lines 8-23 before the cold start, so that ANTIC repeats a blank line and not the menu's JVB
as a jump ([../docs/cart-survey.md](../docs/cart-survey.md), "v0.2.20"), and the cartridge's display list must run; it
reports the scan line and cycle of the cartridge's own write to DMACTL. Altirra doesn't show the lost display itself.

Altirra runs minimised, in portable mode with its own settings file, and is
stopped if an error box appears. `build/rom/A8PicoCart.rom` and `.lab` come
from MADS (`mads A8PicoCart.asm -o:... -t:...`); `$ALTIRRA` and `$MADS`
locate the tools. Altirra checks the 6502 and OS side only: it knows nothing
of the cartridge's real bus timing.

## What changed, by version (history)

Each as it was written then, newest first; where one disagrees with a section above, the section is
right. From v0.3.22 on the sections above are kept current instead.

- **v0.3.S1** (branch `sms`): Master System games: [a section of their
  own](#the-master-systems-core-smsrun_smssh), `source=sms` in `vsim`, a `.SMS` in `video_sim.mjs`, three files more in `nestest`.
- **v0.3.25:** `Atari 2600` starts the game, no list after it: `PICK_16K` is 2, 26, 40, 15, 3, 45, 105,
  200 (the most common first), and Altirra's two "Atari 2600" cases see type 200 started. In the bus
  simulation the control `pickcar` (the CAR numbers' order expected) and the control `nostart` (now on
  `rom64`: the size's guess expected where a start block leads) fail; `nestest` as below. `video_run.sh`
  has `LIST=` for the bench's `video`.

**From v0.3.23: Game Boy and Atari 2600 games.** Their tests are a section
of their own: [The Game Boy's and the 2600's
cores](#the-game-boys-and-the-2600s-cores-coresrunsh). Their sessions on the
simulated Atari (`source=gb`, `source=a26`): at the end of
[vsim's](#the-video-player-on-a-simulated-atari-videovsimc). The menu's
part: `nestest`, at the end of [the bus simulation's](#bus-simulation-simrun_allsh)
section.

**From v0.3.19: the XIP cache fills a word a miss.** `sim/bus_sim.mjs`'s
cache model (core 0's loads through the cached window, core 1's reads
ahead) fills only the 4-byte word read, not its 8-byte line, as measured
on the user's 800XL (v0.3.18): a line's other word is a miss of its own.
With the read-ahead of v0.3.14-v0.3.18 (a word a line) `bigcart=xex` on
the XL bus has 192 misses (one a line) and fails, as the 800XL did.

**From v0.3.15: Bounty Bob as the game switches.** `sim/bus_sim.mjs`'s
cartridge script for type 18 switches by writes too (`STA $8FF6` .. `STA
$9FF9` from the game's table at $A001, each with its `RTS`: the fourth
cycle of the STA, then the RAM cycles of the stack), then reads the 4K
just switched a few cycles on; and 400 switches right after cycles that
aren't the cart's (the game's `LDA $9FF9` run from RAM at $0DF0), with
1-12 RAM cycles before most and hundreds before some, so that the fill
is at every kind of step there. v0.3.14 on the XL bus: 200 bytes wrong
(core 1's late path took the switch's sample and skipped `.L_sel`); the
400/800 bus and v0.3.15: none.

**From v0.3.14: an XEX from flash** (the RAM design's step 3).
`run_tests.sh` makes `sim/flashfs-x.img` (BIGXEX.XEX: 135,468 bytes of
BIGPAT, over the old 128K limit, its last page part of one).
`sim/bus_sim.mjs` `bigcart=xex`: the cartridge harness with the feed's
loop as core 0's code (`emulate_bank3` with `b3on`), `xex_ahead` as core
1's, core 1's reads through the cached window putting lines into the
cache model (`fill1`): OPEN_ITEM's preflight and answer (2, the size),
ACTIVATE, then the loader's pages as ReadBuffer reads them (SetSegment
from RAM, $FFFF first; each page's bytes in a burst with 13 RAM cycles
each): every byte the file's, core 0's every load a cache hit, none while
core 1's read holds the XIP port (`hitWaits`); `xexpages=N` (6), `xexall`
(all 530 pages). Controls: `xexjump` (page 2 then 7: never read ahead) and
`cachemiss` (every read a miss) fail. The XEX runs elsewhere: `rtest=xex`
and the bank 3 launches (`b3launch`) take the size from the answer and
page 0 as the file's first bytes; `engine=feed_XEX_loader` and
`emulate_bank3:1` get a list (k = k, in `atr_buf`) and base (`cart_ram`);
both keep their pages inside `cart_ram` (its length from the map: arena.h's
`ARENA_SIZE`; `boot_rom` after it), and the bank 3 feed script after a feed
write reads bank 3's RAM in the next cycle now and then (ANTIC's DMA);
XL runs answer core 1's start with `tapetest` too. `ram_only.sh`: the rule
for `xex_ahead` (GPIO, the FIFO, its SysTick, its parameters, the list and
its line). `altirra/`: `xex.bin` is the file alone (filled to whole
pages); the model answers 2 with the size at $D502-$D505 (`xex_size`), its
page register 16 bits.

**From v0.3.12: the engine's views packed, the sector list 2 bytes a
sector** (the RAM design's step 2). `test_bigcart.c`: the layout (rows of
20 words; the table 257 x 160; the engine's area to 68,928; the list over
the buffer and core 1's view alone); the views of every type built with
the list in the model's RAM where the firmware has it (`sec16`: the map
entries, `base` the window), then preloaded over it; core 1's own view
within its 40 words; Bounty Bob's 16 states' views where `bc8_view_at`
puts them (v0.3.13: packed alike, as core 1's table has them).
`sim/bus_sim.mjs`: core 1 may write the buffer and its own view, 16,384 +
160 bytes (was + 256). `ram_only.sh`: core 1 may load its Bounty Bob
table's word (`ldr r1, [r1, r3]`); the `$FF6` literal is gone.

**From v0.3.11: the menu's list entries 54 bytes, a search's folders in a
table** (the RAM design's step 1). What changed: `run_tests.sh` makes
`sim/flashfs-s.img` (ALPHA.CAR; GAMES/ with PACMAN.CAR, DISK1.ATR and the
long-named disk, there only); `sim/bus_sim.mjs` `searchtest`: SEARCH "disk"
from the root gives two results in /GAMES, DISK1.ATR first; GET_LONG_NAME
of the long one reads its whole name in /GAMES; RETURN on it with an empty
drive list mounts `/GAMES/LONGNA~1.ATR`; ADD_DRIVE of DISK1.ATR puts
`/GAMES/DISK1.ATR` in the list and its margin says `D1:`; "zzz" finds
none. `run_all.sh`: on both buses, and the control `searchtest=ctl` (the
long name expected missing, as if looked for in the root) fails.

**From v0.3.10: every type on its own line, a group under one bar**
([../docs/400-800-PORT.md](../docs/400-800-PORT.md), "Cart files by
content", its v0.3.10 note). What changed:
- `test_bigcart.c` (`test_pick`): every row has a name, at most 36
  characters, its own CAR number last as ` (N)`, each once; for every size
  on the three machines `bigcart_lines` gives each choice's group, every
  member once, in ascending CAR numbers, nothing past the count;
  `BIGCART_LINES_MAX` 11 (64K's) and at most 16 (rows 6-21); the 13 sizes'
  lines on a 400/800 by hand (16K: 2, 26, 3, 45, 15, 40, 105; 64K: 13,
  34, 67, 8, 9, 10, 11, 28, 50, 70, 107). It prints `64 rows named ... (the
  longest 9 choices, 11 lines)`. Two breaks in a copy of `bigcart.h` each
  fail: 67's row before 13's (the order), the lines without `as` (the
  members missing).
- `sim/bus_sim.mjs`: `pickLines` (each choice's members, the table's
  order), `pickLine` (a group's first line, OPEN_ITEM's n); `pickList`
  checks the lines' count, each line's name and its `$D501` mark (1 on a
  group's line after its first). `run_all.sh`: `bigcart=rom64 pick=8`
  (Williams, the line after XEGS 64K's three); the control `pickmark`
  (every mark expected 0) fails on lines 1 and 2.
- `altirra/`: the model's picks are lines (40 bytes: the group's type, the
  name, the mark at byte 39; `run_altirra.bigcart_groups` reads `as`);
  `PICK_16K` is 2, 26, 3, 45, 15, 40, 105; the bar must cover rows 6-7
  (`bar_on`'s rows), after down row 8 alone (fire starts 3), and a new
  case, down then up then RETURN: rows 6-7 again, the guess (26) started.
  A new control, a model with no marks: the bar one row, it fails.
  From v0.3.23 `Atari 2600` is the last line (200), and three cases open its
  list from there: its five lines, then RETURN (204 started) or ESC.

**From v0.3.9 (from `video-pal`'s 9bbd037): the type list's groups and
its header** ([../docs/400-800-PORT.md](../docs/400-800-PORT.md), "Cart
files by content", its v0.3.9 note: types that run alike share a row, the
fuller one served; `Select ROM/BIN type` on row 5). What changed:
- `test_bigcart.c` (`test_pick`): an oracle by engine settings (`serves`:
  the same size, layout, banks, power-on state and fixed bank, the
  member's trigger at the same addresses or none, and from every state the
  member can reach every trigger value 0-255 leaves both alike, but that
  the served row may switch off on a data write with D7 set) proves every
  `as` link and that none is missing (every pair it relates is in one
  group), and must not relate eight pairs (104/1, 40/2, 2/26, 75/42,
  106/22, 61/64, 69/52, 52/69); the guess for each size is a group's row;
  the candidates are the groups of the size (each at its first row, the
  refusal the group's row's); all 13 sizes' lists on a 400/800, an 800
  with a right-slot cartridge and an XL/XE by hand (16K: 26, 3, 45, 15,
  40, 105; 64K: 34, 8, 9, 10, 11, 28, 50, 70, 107); the names: a group's
  row has one, 36 characters at most (`MENU_NAME_WIDTH`), its own and each
  member's number once in its `(a, b)`, a member none; `BIGCART_PICK_MAX`
  9. It prints `the pick: 64 types' headers, 13 sizes' guesses, 54 groups'
  rows named, 27 lists of two or more on three machines (the longest 9)`.
  Ten breaks, each in a copy of `bigcart.h` compiled against the real
  test: a wrong link (45 as 3), a missing one (67 alone), the candidates
  not through `as`, not once each, the guess a member (16K: 2), a name over
  36, a member's number left out of a name, a member named,
  `BIGCART_PICK_MAX` 11: each fails. The tenth, the refusal tested on the
  member's row, changes no list (each group's row is itself a row of its
  size and comes in on its own): an equivalent change, which no test can
  see. The copies aren't kept.
- `test_remember.c`: unchanged (the record keeps the row picked).
- `sim/bus_sim.mjs`: `BC_TYPES` reads each row's `.as` (and rows with no
  name); `pickCands` lists each row as its group's row, once, the guess
  (`BC_GUESS`, by size, as before) through its group (`bcGuess`).
  `run_all.sh`: the picks other than the guess are 15 and 40 (26 is the
  guess now); the controls `pick=40 bcas=26`, `pick=26 bcas=40`;
  Remember's runs and their control pick 40; a new run, `bigcart=rom64
  resume pickrec=13` (an older record's member type: the guess, 34).
- `altirra/run_all.py`: `PICK_16K` is 26, 3, 45, 15, 40, 105; the list's
  screen must have the header `Select ROM/BIN type` in inverse on row 5
  from column 4, the names from row 6, the bar on row 6 (7 after down),
  and ` X=Boot Esc=Back` at the help line's end. Three broken ROMs (the
  header blank; the list on row 5; the old `[Pick cart type]`) each fail
  "type list down and fire start the second OS-B" for their reason.

**From v0.3.5 (branch `video-pal`): a cartridge file is what its bytes
say, and a file without a header gets a type list** (OPEN_ITEM answers 9:
[../docs/400-800-PORT.md](../docs/400-800-PORT.md), "Cart files by
content"). What changed in the tests:
- `test_bigcart.c` (`test_pick`): the header rule on made-up headers of
  all 64 types (right; the checksum random or 0, not looked at; the file
  one byte over or under, or without its 16 bytes; each of bytes 0-6
  wrong; 16 types the cart doesn't have); the guess for each of the 13
  sizes, a type of that size, a guess for every row's size and none for
  15 other sizes; the candidates for every size on a 400/800, an 800 with
  a right-slot cartridge and an XL/XE (as many as the rows served there,
  the guess first, the rest in the table's order, each once, nothing
  written past the count, none for other sizes), and six lists by hand
  (16K with a right-slot cartridge: 3, 45, 15, 105; 64K: 13, 8, 9, 10, 11,
  67, 34, 28, 50, 70, 107; 40K with a right-slot cartridge: none); the
  refusal messages; the names (30 characters at most, plain ASCII, their
  own number last, no two alike). "Type 67 is type 13's row" ignores the
  name too. It prints `the pick: 64 types' headers, 13 sizes' guesses, 27
  lists of two or more on three machines (the longest 11), 64 names`.
- `test_remember.c`: the record's byte 15, the type picked: a round trip
  for every kind with types 0-255 in steps of 15, nonzero for a cartridge
  only, the CRC right; a record from before reads 0; Remember off writes
  0; another type is a new write, the same type none. `same_state`
  compares the type, so every round trip and version 1 record checks it
  too.
- Both checked by 21 breaks, each made in a copy of `bigcart.h` or
  `remember.c` and compiled against the real tests (the header, the
  guess, the candidates, the messages, the names; byte 15 not written, not
  read, written for every kind, an old record not 0, the type at byte 11):
  every one fails. The copies aren't kept.
- `sim/bus_sim.mjs`: the runs that open a headerless image (`famfs`
  `bigcart=rom16`, `rom32`, `rom64`, `rom128`; `cart16`, `launch16`) get
  the list first, answer 9 where it was 1 (on v0.3.5's UF2 as built,
  `bigcart=rom16` failed with `OPEN_ITEM: a cartridge, ready to start:
  data $9, want $1`), and must pick from it; with a right-slot cartridge
  a headerless 16K now gets the list 3, 45, 15, 105 where it got `Cart
  needs right slot empty`. The new runs: "the type list" under [Bus
  simulation](#bus-simulation-simrun_allsh); Altirra's under [The ATR mode
  in Altirra](#the-atr-mode-in-altirra-altirrarun_allpy).

**From v0.2.19 (branch `bigcart-all`): an XL/XE's cartridges run on the
same engine as a 400/800's** (`bc800.S`), and upstream's cartridge loops
and the XL/XE's own big-cart engines, hot sectors and counters are not in
the build. What changed in the tests:
- `xl_identity.sh` is **cut down**: it used to compare every bus loop
  upstream has (20, the cartridge loops among them); those loops are gone,
  so it now checks that the two that stay, the menu's `emulate_boot_rom`
  and the XEX feed's `feed_XEX_loader`, are instruction-identical to
  upstream's, and that the 19 cartridge loops are **not** in the build
  (one still there fails it). The disks', the video player's, the sled's
  and the reader's loops are this fork's own and were never in it.
- `test_bigcart.c`: the XL/XE engines' tests (bank arithmetic, the hot
  sectors, the table, the counters' line) are gone with what they tested;
  every type's views are now built three ways: a 400/800's, one with bank
  3's RAM, and an XL/XE's (no bank 3, no $9FFC patch: the image's own
  byte).
- `ram_only.sh`: the bank side is checked twice, `bc8_bank` (a 400/800's)
  and `bc8_bankx` (an XL/XE's), where they are in flash (`bigcart_park`
  copies this machine's one to core 1's RAM bank); the engines' control is
  `bc_leave` (the XL/XE engine it used is gone).
- `sim/bus_sim.mjs`: `bigcart=` on an **`xl` bus** runs the same two-core
  script against `cartModel` as on a 400/800 bus (core 1 rp2040js's own on
  both: see the 400/800 bus under "carts over 128K" below; the
  power-on view from the buffer, the type's switches, off and on, Bounty
  Bob's bank reads; the image's own 0 at $9FFC: no patch there; no `b3on`
  and no `delay=`: the sample point is the firmware's fixed one). The old
  XL/XE script and its options are gone: `bchot`, `bcacct`, `b3rows`,
  `bigstats`. The XL/XE bus for it: `settle=20 s5clean` (the MMU's selects
  follow the address; the address lines change together), `tads=100` and
  `140`, `xip=7`. Without `settle=` the simulation's address is a new
  random value every 10 ns for up to 120 ns, and now and then shows the
  same wrong address at two samples 36 ns apart, which the read loop (as
  the old engine) takes for a settled one: that bus is the control that
  must fail. `cart16 launch16` and `rtest=cart` have no second core on
  either bus: they check that core 0 is in the engine with RD4/RD5 right
  (the bytes are `bigcart=`'s to read). Core 1's fall is reported on both
  buses (an XL/XE's limit: 40 cycles; PHI2 is low for 70).
- `sim/run_all.sh`: the XL/XE's cartridge runs rewritten for the engine
  (every type at 100 and 140 ns), the white-box runs of upstream's
  cartridge loops removed; it was not run whole on this build.

**From v0.2.16: a 400/800's cartridges are all served
by one engine** (`bc800.S`, fed by the type descriptions in `bigcart.h`),
not by upstream's loops, and no cartridge image is loaded into `cart_ram`
there. What checks it:
- `test_bigcart.c`: every type's description against a model of the
  cartridge written apart from it (from upstream's loops), through the
  views and the switch table `bc8_build` makes; with and without a
  header, with and without bank 3's RAM; the $9FFC patch; a control (a
  wrong rule must fail).
- `sim/bus_sim.mjs`: `bigcart=<type>` runs the engine's two cores against
  `cartModel` (the same model in JavaScript). `famfs` with
  `fs=flashfs-fam.img` (made by `run_tests.sh`: a CAR of each type up to
  128K and of the new larger ones (v0.2.21: 21, 53, 59, 67, 69, 70,
  104-111 too; the directory's index is by sorted name), and files without a header:
  `bigcart=rom16`, `rom32`, `rom64`, `rom128`); `b3on` sets bank 3 on for
  the launch (the RAM read and written under the cartridge and while it
  is off); `bcimg=` with `bcrun=` and `bcmax=` runs a `BIGRAND` image's
  own program for any type. The old option `buf16` is gone: there is one
  build. A cartridge started any other way on a 400/800 bus (`rtest=cart`)
  has no second core in the simulation: that run checks that core 0 is at
  the engine's start with the right file's view.
- `bus_sim.mjs`, from v0.2.18: `oscold` plays the 400/800 OS's cold start
  on the cartridge's side cycle for cycle after ACTIVATE (the RAM-or-ROM
  test of $BFFC, the RAM sizing at its real time, $9FFC, the init
  vector, a copy loop run from the cartridge), `c1delay=<us>` makes the
  second core take that long to start (a real one's reset and start are
  not instant; since core 1 is rp2040js's own, it is held that long at
  its entry), `launchprobe launchby=<cycles>` reports when $BFFC is
  first answered right after ACTIVATE. On a 400/800 bus without
  `bigcart=` the second core's start sequence is answered, and no core
  runs.
- `bus_sim.mjs`, from v0.2.20: `ref4=r|w` (with `oscold b3on`) puts a cycle of
  ANTIC's at $8000-$9FFF, a read or one with R/W low, before each cycle of
  the cold start's copy loop in turn: bank 3's RAM answers or takes it, and
  every read of the cartridge after it is still right.
- `altirra/launchdl.py`, from v0.2.20: a cartridge's start from the real menu
  ROM on an 800 (OS rev. B), with bank 3 under it and without: the menu
  must turn ANTIC's display list DMA off itself in scan lines 8-23 before
  the cold start (so that ANTIC repeats a blank line and not the menu's JVB
  as a jump: [../docs/cart-survey.md](../docs/cart-survey.md), "v0.2.20"),
  and the cartridge's display list must run; it reports the scan line and
  cycle of the cartridge's write to DMACTL. `--car` takes an image of
  yours (TheCart's test images: cycle 3 with bank 3, 101 without). It
  fails on v0.2.18's menu ROM. Altirra doesn't show the lost display
  itself.
- `ram_only.sh`: the rules for the two loops' loads and stores, with the
  switch table, the views' flags and Bounty Bob's copy.
- `mkbigtest.py --rand`: `BIGRAND<type>.CAR` for 35 types (the seven over
  128K, and Williams, Express, Diamond, SpartaDOS X, XEGS and switchable
  XEGS 32K-1 MB, MegaCart 32K-128K, Atarimax 128K, Atrax, Turbosoft,
  SIC!). Not for OSS, Bounty Bob, Microcalc, Phoenix, Blizzard and the
  images without banks: the test's banks are 8K or 16K, switched to a
  number.
- (v0.2.16 to v0.2.18: `xl_identity.sh` unchanged, the XL/XE's cartridge
  loops upstream's; from v0.2.19 see above.)

**The merge of 2026-12-01** (`merge-all`). What the merge changed in the tests: the diagnostics are on **row 5**
(the ten-disk menu's list starts on row 6), so where this file says row 6
for them, `merge-all` has row 5. On `menu-48k` bank 3's line there is gone
(its mark, "K=48K" in the logo's top line, and the RAM line's tail are
checked instead) and **the list starts on row 5, 17 rows a page**: `?`
draws over its first row, "[Search results]" is on row 4 in the credit's
place, and the list run pages at 17 (`LIST_ROW` 5); the formats' flash image
is **`flashfs-f.img`** (`flashfs-t.img` is the text reader's); `drivetest`
expects a mounted disk's entry to be small (an open file has no sector
buffer: `FF_FS_TINY`); `tapetest` reads the list's tag at $D526; and
`check_private.py` must be run with the git that made the checkout (under
WSL `run_tests.sh` skips it for a Windows worktree).
