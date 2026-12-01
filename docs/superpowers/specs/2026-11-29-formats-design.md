# More image formats: ATX and CAS (design, 2026-11-29)

Track 3 of [400-800-PORT.md](../../400-800-PORT.md), "Start here": the
user's "I asked for more disk formats, not less". Two formats, two commits,
two builds, so each can be tried alone on the 800 and the 800XL. Written
before the code; where the code ended up different, this note was updated.

Neither touches the bus loops (`cart_engines.h`) or the reset path.

## What the two have in common

Both go through what ATR mode already has: core 1 serves the `$D5xx` window
(`emulate_atr400`, unchanged), the 6502 hands the DCB over with `AW_GO` and
waits in the window's `wait` loop, core 0 does the command and writes the
routine and the status. The firmware decides by the file's extension:
`.ATX` is a disk image like `.ATR` and `.XFD`; `.CAS` is a tape.

## ATX (VAPI): a disk with its timing

### The format, as far as the cart reads it

From the public descriptions (the VAPI/ATX file format notes, Altirra's
Hardware Reference Manual on the 810/1050 and its ATX notes); behaviour
only, no code taken.

- File header, 48 bytes: `AT8X`, version, ..., density at 18 (0 single:
  18 sectors of 128 bytes a track; 1 enhanced: 26 of 128; 2 double: 18 of
  256), the first track record's offset at 28.
- Track records, one after the other: length (4 bytes), type (2; 0 = a
  track), the track number at 8, the number of sectors at 10, the offset of
  the record's first chunk at 20.
- Chunks in a track record: length (4), type (1), sector index (1), a
  value (2). Type 1 is the sector list, 8 bytes a sector: its number, its
  FDC status, its position on the track (0-26041, 8 µs each: one turn is
  26042), and its data's offset in the record. Type $10 says a sector
  (by index) has weak data from byte `value` on; type $11 that it's a long
  sector. Type 0 is the data itself. A chunk of length 0 ends the list.
- The sector status is the FDC's: $08 CRC error, $10 record not found (the
  header is there, the data isn't), $20 deleted data mark, $04 lost data
  and $02 DRQ (a long sector); $40 only says the image has extended data.

### What the drive does (`atx.c`, on the Pico, no SDK: host-tested)

`atx_mount` reads the header and walks the track records once, keeping
each track's file offset (40 words). A read loads that track's sector list
(8 bytes a sector, 64 at most) and its weak/long chunks into a one-track
cache; the image itself stays in the file.

`atx_command(image, command frame, buffer, now)` answers a command at time
`now` (µs, the Pico's clock at the moment the 6502 handed the command over)
and says **when the OS's SIO routine would have returned** from a real
drive; `atr400_run` holds the status back until then (below). A read:

1. The command frame and the drive's ACK: 3.2 ms.
2. The seek, if the track changes: 5.3 ms a track, then 10 ms to settle
   (an 810).
3. The disk turns once in 208,333 µs (288 RPM), and its angle is the Pico's
   clock: `now mod 208,333`. The sector read is the next one **with that
   number** to come under the head; a number that is on the track twice
   (a duplicate) gives the copy that comes first, so which one a program
   gets depends on when it asks, as on a real drive.
4. Its data field has passed 9.6 ms later (6 ms on an enhanced or double
   density track). A sector with weak data gets new random bytes from the
   weak offset on at every read. A long sector gives its first 128 (256)
   bytes.
5. A sector with a status other than 0, or none with that number (the FDC
   gives up after two turns): the drive tries again, four tries in all (an
   810); the last try's data and status are what the Atari gets.
6. Then 'C' or 'E' and the data frame at 19,200 baud: 130 bytes, 67.7 ms
   (258 bytes on double density), and SIO returns.

The answer: status 1, or `$90` (SIO's "device error") **with the data** (a
real drive sends the data frame after an 'E' too, and SIO stores it; some
checks read a bad sector's bytes). The FDC status of the last read is kept
for the status command ('S'): byte 0 has bit 4 (motor on), bit 3 (write
protected) and bit 2 after a failed read, byte 1 is the FDC status
inverted (`$FF` good, `$F7` CRC error, `$EF` not found, ...).

Writes ('P', 'W') and format are answered `$90` with the write-protect bit:
**an ATX is read-only**. Writing would mean rewriting a track record in
place with the right status; not trivial, so not done. PERCOM ('N', 'O') is
refused (`$8B`) on single and enhanced density, as an 810/1050 does.

Not modelled: the motor's spin-up (the disk always turns), the 1050's
different step and retry times, track 40 and above, half tracks.

### Holding the 6502 for the drive's time

The 6502 already waits for core 0 in the window's `wait` loop
(`LDA AW_GO / BEQ wait`, at `$D550`), served by core 1, with IRQs masked
(the trap is an IRQ handler) and the VBI running. A flash write holds it
there for tens of ms today. For an ATX, core 0 simply doesn't store the
status until `time_us_64()` reaches the time `atx_command` gave (a busy
wait on core 0; a newer `AW_GO`, after a RESET, ends it). No bus loop
changes, no Atari RAM, nothing new on the 6502: the trap's code is the
same. What changes is how long the wait lasts: ~100 ms a sector, ~2 s for
a bad one, against under 1 ms for an ATR. See Risks.

A program can time a read with the VBI's clock (RTCLOK), VCOUNT or its own
loop counts: all of those keep running. POKEY timer IRQs don't (masked for
the length of the command, as for ATR).

### The drive list, SELECT, auto-flip

An ATX can be any of D1:-D4:. `atr_disk_t` gets a `read_page` for it that
returns a sector's first good copy without any timing; the swap key and the
three auto-flip rules use that, unchanged.

### The menu

`.ATX` is listed and started like `.ATR`. No menu ROM change.

## CAS: a tape through C:

### What the OS does with a cassette

Checked in the user's three OS ROMs (rev. A, rev. B, XL rev. 2):

- SIO sends **no command frame** for the cassette (`DDEVIC` = `$60`): it
  jumps to its cassette code, which for a read sets `CASFLG` (`$030F`) =
  `$FF`, starts timer 1 for the gap before the record, switches the motor
  on, waits, measures the baud rate from POKEY's `SKSTAT`, and receives
  bytes. So the "serial output needed" IRQ the disk trap waits for never
  comes, and no other IRQ does either.
- What does come is the **VBI**, 60 times a second, through the RAM vector
  `VVBLKI` (`$0222`). SIO sets `STACKP` and `CRITIC` before `CASFLG`, in
  all three ROMs (the XL OS's wrapper sets `CRITIC` first, so `CRITIC`
  alone isn't enough; `CASFLG` is the last of the three).
- SIO never clears `CASFLG` on its way out (only a non-cassette SIO call
  does).
- The cassette boot: rev. A/B call the cartridge's init (`$F1BA`), open E:
  (which sets `CH` = `$FF`), and then boot the cassette if `CKEY` (`$4A`)
  isn't 0 (`$F3C0`), whatever cartridge is there; the XL OS does the same
  with `CKEY` at `$03E9` (`$C67B`). Both set it from the START key early in
  the cold start. After the cassette boot the OS tries the disk boot too
  (no cartridge, or one with the boot flag).
- The boot goes through `CSOPIV` (`$E47D`): one beep, **then it waits for
  a key**, as with a real recorder ("press PLAY, then RETURN"); then the
  motor runs ~10 s (the leader) before the first record is read. Both are
  in ROM, before SIO is called.

### The trap

A tape gets the window with two pieces replaced (the boot ROM's `CasPatch`
table at ROM offset `$1C00`: 'C', version, then {window offset, length,
bytes} pieces, a length of 0 at the end; the firmware lays them over its
copy of the window, and the Altirra model does the same):

- **the head** (`$D500`; as first designed: the VBI routine has since
  moved to RAM, see "As built"): `CasVbi`, in `VVBLKI`. `CASFLG` = 0 or `CRITIC`
  = 0: `JMP (saved VVBLKI)`, 12 cycles a frame. Else it's a cassette read
  inside SIO: `CASFLG` = 0 (so the next VBI, and any later one outside SIO,
  passes), the motor off as SIO leaves it (`PACTL` = `$3C` unless `DAUX2`
  bit 7, the short-gap mode, is set), the DOSINI hook as for disks, and on
  into the disk trap's `hooked`: the DCB to the cartridge, the wait, the
  work area's routine (TplRead for `DBYT` bytes to `DBUF`), SIO's exit.
  The exit unwinds to `STACKP` and returns to SIO's caller, out of the
  NMI: that one frame's VBI is skipped (the OS's clock loses 1/60 s a
  record).
- **the install** (`AtrInstall`'s place): `VVBLKI` instead of `VIMIRQ`,
  set with the OS's `SETVBV` (an NMI can't be masked while the two bytes
  change).

So a tape has no IRQ trap: **with a tape, D1:-D4: and P: are the real SIO
bus's**. The window has room for one head.

Core 0, for device `$60` with a read (`DSTATS` bit 6): the next `data`
chunk of the file. Its length must be `DBYT` + 1 (the record and its
checksum) and the checksum right (the sum with end-around carry of the
record's bytes): status 1 and the record's `DBYT` bytes (`$55 $55`, the
control byte, 128 data bytes for the OS's records). A wrong checksum is
`$8F`, a wrong length `$8A` (a real SIO would time out or see a framing
error), the end of the tape `$8A`. The tape only goes forward; choosing it
again in the menu rewinds it. Writes to C: aren't trapped (`CASFLG` stays
0): CSAVE goes to a real recorder, if there is one.

`fsk ` and `pwm*` chunks: the mount fails with "Tape needs a turbo
loader" (they hold what the OS's SIO can't read). `baud` chunks are read
past: the trap delivers whole records, so the rate doesn't matter.

### Starting a tape

The menu's BASIC switch decides, as START does on a real machine:

- **BASIC off: the tape boots.** The start-up stub sets `CKEY` (`$4A`; on
  an XL OS `$03E9`), and the OS boots the cassette after the cartridge's
  init: a beep, **press a key** (the OS's own wait, kept: it's what a tape
  user expects, and the cart can't press it without a hook the OS doesn't
  offer), ~10 s of "leader", then the records as fast as the 6502 copies
  them.
- **BASIC on** (and BASIC there: the XL/XE's own, or `/BASIC-ROM`): no
  boot. BASIC starts; `CLOAD`, `ENTER "C:"`, `RUN "C:"` and `LOAD "C:"`
  read the tape.

After RESET the OS puts its own `VVBLKI` back. The trap is hooked again
through DOSINI where the OS calls it: after a cassette boot it does (the
OS copies DOSINI to CASINI and calls that at every RESET). In BASIC
without a boot it doesn't: **after RESET in BASIC the tape is gone until
it's chosen again in the menu** (C: then waits for a real recorder).
`CAS_RESET_BOOT` in the asm (off) would set the OS's "disk booted" flag so
DOSINI is called; left to the user, as it changes an OS flag a program can
read.

### What can't work

Turbo loaders, and any program that reads POKEY or the cassette port
itself instead of calling SIO: the cartridge isn't on the SIO bus and can't
see POKEY. A program that takes `VVBLKI` for itself and then loads through
C: loses the trap too (most use the deferred vector, `VVBLKD`, or
`SETVBV`'s timers, which are fine).

## Tests

- Host: `test_atx.c` (the parser and the turning disk on the made-up
  image `tests/mkatx.py` writes: duplicates, a missing sector, a CRC
  error, weak data, a long sector; times against hand-worked values; the
  status command; write protection), `atx_replay.c` (the reads of an
  Altirra run given to `atx.c`: the same copy and status for each),
  `test_cas.c` (chunks, records, checksums, the refusals).
- Altirra: the model learns both (`run_altirra.py`, `formats.py`); test
  programs on a made-up ATX and a made-up tape against the real OS ROMs;
  the user's Necromancer images (from a folder given on the command line,
  never committed) against Altirra's own 810 and recorder on OS-B and the
  XL OS; controls that must fail (the ATX without timing and as a plain
  ATR; the tape without its trap).

## As built (2026-11-29)

- ATX: one track cache shared by all drives (the Pico's RAM is nearly
  full). Altirra's own drive is only a reference with `/accuratedisk`.
  Necromancer's check, read from its boot sectors: sector 108 must read
  and 98 fail, then ten reads of sector 94, which is on track 5 eight
  times, must take 48 to 100 frames; the model gives about 57.
- CAS, after the review of its first build (`838eb7a`): the VBI routine
  can't be in the window. Every VBI ran it there, and the cart's reset
  button then jammed the 6502 within a frame. It is now 22 bytes in RAM
  (`CasStub` at `$0100`, the bottom of the stack page: the one use of
  Atari RAM, the user's decision), which enters the window (`CasTake`)
  only inside a cassette read and otherwise goes on to `SYSVBV`. It also
  wants `DDEVIC` = `$60`. Stub and take fill the head's 61 bytes exactly;
  `CasInstall` is 26 of 34.
- CAS: the tape's file is D1:'s `FIL` (a tape has no drives; RAM is short).
  The stub's tape check runs at every ATR start (four instructions, from
  RAM). A boot program must return from its first entry (load address +
  6) for RESET to be a warm start: the OS's rule, found with the test
  program, nothing of the cart's. Necromancer's tape is read through
  SIOV from start to end (133 of its 134 records; the last end-of-file
  record isn't asked for), with one key press, the boot's.

## Later

DCM (DiskComm, unpacked on the Pico at mount) and PRO (APE's protected
format: per-sector status and phantom sectors, simpler than ATX).
