# A8PicoCart Fu 9000: the printer's files and the text reader (design)

Date: 2026-11-29. Branch `printer-reader` (from `main` e05d46e), worktree
`C:\Users\grimm\source\A8PicoCart-printer-reader`. Status: built (see "As built" at the end); written before the
code. Not on hardware yet. Track 2 of [../../400-800-PORT.md](../../400-800-PORT.md),
"Start here".

## Intent

Two things the user asked for on 2026-11-29:

1. Each print in its own file, `/PRINTER/TEXTFILE0001.TXT`,
   `TEXTFILE0002.TXT`, ..., instead of one appended `/PRINTER.TXT`.
2. "A .TXT reader in the menu: RETURN/fire opens, ESC/fire leaves, up/down
   or the stick scroll one line. The Pico renders into one buffer in the
   cart window, redrawn after ANTIC's last fetch; the 6502 only reads
   keys."

**Success:** a program on a disk image prints; the user picks the new
`TEXTFILEnnnn.TXT` in the menu's `PRINTER` folder, reads it on the Atari,
scrolls, and leaves to the list where it was; on the 800 and the 800XL.

## Three steps, three builds

The user tests each build on the 800 alone, so what changes on the bus is
in one step only:

| Step | What | Bus, reset path |
|---|---|---|
| 1 | The printer's files | nothing changes |
| 2 | The reader's serving: core 1's loop, the hand-overs, the 6502's side, a test page | **new: core 1 serves the menu's ROM while the reader is open** |
| 3 | The reader: the text on the page | nothing changes (core 0's work only) |

Step 2 has the whole bus side and the whole 6502 side, with a page that
shows what the cart saw (frames, key presses). Step 3 replaces only what
core 0 puts on the page.

Anti-goals (failure even if it "works"): any change to the menu's command
loop on the bus (`emulate_boot_rom`, both passes), to the XL/XE loops, the
bus timing scan or the reset sled; new Atari RAM that a program could see
later; a write to flash from a place where today's code has none.

## Step 1: the printer's files

**Facts.** The printer is the P: device of the SIO trap in ATR mode
(`atr400_run`, core 0; core 1 serves the bus from RAM, `emulate_atr400`).
Text gathers in `prn_buf` (RAM) and is written when 4K have gathered or
after 2 s idle. The file is opened at the first record of an ATR start.
The file system has long names (FatFs, `FF_USE_LFN 1`), no clock
(`FF_FS_NORTC`).

**Design.**
- The folder `/PRINTER`, the files `TEXTFILEnnnn.TXT`, four digits, from
  0001.
- **The next number** is the highest in the folder + 1: the folder is read
  at each new file (names that aren't `TEXTFILE` + exactly four digits +
  `.TXT`, in any case, don't count; a folder of that name doesn't either).
- **A new file** starts at a record ('W') when there is no file yet since
  ATR mode started, or when the last record came 10 s or more before
  (`ATR_PRN_NEW_FILE_MS`). Status commands don't count as output. The old
  file's text is written first, then it's closed.
- **A full folder.** With `TEXTFILE9999.TXT` there, the next file takes the
  lowest free number (a bitmap of the numbers seen, 1250 bytes, in
  `cart_ram`'s first bytes: the menu's directory list, dead in ATR mode).
  With all 9999 there, or the flash full, the print fails as today: SIO's
  device error (CIO's 144) for each record.
- `/PRINTER` is made on USB at start-up, where `/PRINTER.TXT` was made
  (`cart_files_init`), and at the first print if it's missing (a cart
  never on USB since the flash). An existing `/PRINTER.TXT` is left alone:
  nothing reads, writes or removes it any more.
- No blank line between prints, no first line of explanation: a file is
  one print's text, EOL as CR LF (`atr_prn_text`, unchanged).
- The logic without the SDK or FatFs, in `atr_dev.c` (host tests):
  `atr_prn_file_number` (a name's number, or -1), `atr_prn_file_name`,
  `atr_prn_scan_*` (the folder's names in, the next number out),
  `atr_prn_gap` (the 10 s rule).

**Flash safety** (checked, as today's append): every flash write is FatFs
on core 0 in ATR mode (`f_mkdir`, `f_open` with `FA_CREATE_NEW`, `f_write`,
`f_sync`, `f_close`), while core 1 runs `emulate_atr400` from RAM and reads
only RAM (`atr_win`, `atr_buf`, `boot_rom`, the BASIC image in `cart_ram`).
The text is written from `prn_buf` (RAM), never from a const. Names are
built in a RAM buffer; FatFs builds directory entries in its own RAM
window. On USB the folder is made before `tud_init`, as the file was.
The bitmap is in `cart_ram` below the BASIC image (its last 8K) and the
reset sled's place. Nothing new runs on core 1.

**Unchanged:** the printer switch (P), its place in Remember's record, the
off path (P: to the real SIO bus), the menu ROM.

**Tests.** `test_atr_dev.c`: names and numbers (case, digits, wrong names),
the next number with gaps (highest + 1, not the first gap), an empty
folder, a full folder (9999 there: the lowest free; all there: none), the
10 s rule (the first record, 9.999 s, 10 s, the clock's wrap, status
commands). The Altirra model gets the same rule and reports each new file
(`A8PC_PRNFILE`); the printer runs check the files' count and which bytes
went to which.

## Step 2: the reader's serving

**Facts.**
- In the menu core 0 serves the bus (`emulate_boot_rom`) and stops serving
  while it works on a command; the menu waits in RAM (`WaitCode`, $0680)
  for `$D500` = $11 and its sequence number in `$D5DD`.
- ANTIC reads the cartridge like the 6502 does; the cart can tell them
  apart only by address.
- The 400/800 samples each cycle a fixed delay after pin S falls; work
  after a cycle's end eats into that. The video froze the 800 until the
  6502 made its cart writes from RAM (three bus cycles of slack).
- The menu's ROM has 3167 free bytes at `$B0A1-$BCFF`. `boot_rom`, what the
  menu loop serves, is a copy in RAM.
- Pico RAM: ~3.4K free. `cart_ram`: the menu's directory is its first 64K,
  the reset sled its last 8K; 56K between are free while the menu runs.

**Design: core 1 serves while the reader is open, and only then.**

- The page is 24 rows of 40 screen codes at **`$B400-$B7BF`** in the
  cartridge's window: 960 bytes of `boot_rom` in the ROM's free space
  (inside one 4K block, as ANTIC needs). The ROM has `TXT1` there; the
  firmware lists and opens `.TXT` files only if it finds that (a ROM
  without the reader's code).
- **Opening.** RETURN or fire on a `.TXT` is OPEN_ITEM, as for any file.
  Core 0 opens the file, draws the page, and answers **7**. Then, instead
  of going back to `emulate_boot_rom`, it starts core 1 on
  `emulate_reader` and sleeps. `emulate_reader` begins as
  `emulate_boot_rom` does (`$D500` = $11), so the menu's wait ends as after
  any command: the menu's command path, in the ROM and in the firmware's
  loop, is as it was.
- **`emulate_reader`** (in `cart_engines.h`, both passes; RAM):
  `emulate_boot_rom`'s loop (the ROM at `$A000-$BFFF`, `cart_d5xx` at
  `$D5xx`, writes kept, `$D5DF` ends it) with two additions:
  - a read of the page's last byte (`$B7BF`) is ANTIC's last screen fetch
    of the frame: count it (`rd_frames`) and wake core 0. Done **while the
    cycle runs**, after the data is on the bus and before the wait for the
    cycle's end, so the cycle's tail is as short as `emulate_boot_rom`'s;
  - a write to **`$D5E0`** is a move: the byte, signed, is added to
    `rd_moves` (lines down; core 1 is its only writer) and core 0 woken.
    The 6502 makes this write from RAM (below).
- **Core 0 while open** (`reader_run`): for each move still to do, work out
  the new row (step 3), wait for the next `rd_frames` count (at most 50 ms:
  then draw anyway), and change the page: about 1000 bytes moved, some
  tens of microseconds, in the ~4.9 ms between the last row's fetch and
  the next frame's first. One line a frame at most. No second buffer: the
  one new row is worked out on core 0's stack first.
- **Leaving** is an ordinary menu command, `READER_CLOSE` ($0D), sent with
  the menu's `wait_for_cart` from RAM. Any `$D5DF` write ends
  `emulate_reader`: core 1 keeps the command byte and stops; core 0 resets
  core 1, closes the file and takes the command into its normal loop, as
  if `emulate_boot_rom` had returned it. So RESET while reading (the menu's
  RESET routine sends ROOT_DIR) ends the reader the same way.
- Between the two cores nothing serves the bus for a moment, as during
  every menu command today; the 6502 is in `WaitCode` in RAM both times.
- Core 1 gets its own SysTick and bus priority while it serves, as in ATR
  mode and the video player; both are put back after.
- The sample point: the reader leaves by a command, not by a cold start,
  so the menu doesn't scan again and keeps its point. (A RESET scans as
  every RESET in the menu does today.)
- A fault or a stall on core 0 while open reboots the Pico with the
  menu's message, as in the menu (`diag_in_menu` stays true; each move is
  under the command watchdog).

**The 6502's side** (menu ROM, about 150 bytes; "the 6502 only reads
keys"):
- `.TXT` answers 7: hide the highlight (players off), wait for the
  vertical blank, and point the screen at the page: **the LMS address in
  the OS's own display list** (bytes 4 and 5 of the list at SDLSTL: `$70
  $70 $70 $42 lo hi` in every OS's GRAPHICS 0) becomes `$B400`. The
  display list stays the OS's, in RAM: only the 960 screen bytes come
  from the cart. The menu's own screen in RAM isn't touched, so leaving
  needs no redraw.
- Loop, once a frame: a key or the stick. Cursor up/down (`-`, `=`, with
  or without CTRL: the list's keys) or the stick: `lda #$FF` or `#1`,
  `jsr reader_move`. ESC or fire: leave.
- `reader_move` is **4 bytes in page 6** (`$0660`: `sta $D5E0`, `rts`),
  copied when the reader opens: after the write the 6502 is in RAM and on
  the stack for six cycles before it reads the cart again.
- Leave: the LMS back to the menu's screen (SAVMSC), READER_CLOSE, the
  highlighted line and the highlight drawn again, the main loop.
- Atari RAM: page 6 `$0660-$0663` (the menu's own page: its search
  string, reboot stubs and wait code are there) and two bytes of the OS's
  display list, put back on leaving and rebuilt by the OS at RESET.
  Nothing a program started later could see.

**Step 2's page** (the smallest thing to see): the file's name, "Frames
seen", "Moves", and whether the frame signal came; up/down change the
counts, ESC or fire leave. It shows that core 1 serves the ROM to the
6502 and the page to ANTIC, that both registers work, and both
hand-overs.

**What changes on the bus, for the user's test:** only while a `.TXT` is
open. Then core 1 serves instead of core 0, with `emulate_reader`. The
menu loop, the scan, the sled and every cartridge loop are the same
machine code (checked: `xl_identity`, and `emulate_boot_rom_ras`,
`emulate_atr400_ras`, `emulate_video_ras`, `emulate_reset_sled_ras`
compared with e05d46e's).

**Considered and dropped.**
- Core 1 serving during every command (branch `button-hold`, 5ffc8d9):
  it changes the path the 800 has proven, for every command.
- Core 0 alone, drawing in the vertical blank between two visits to the
  bus: the file read can take longer than the blank, and then ANTIC
  fetches an undriven bus.
- The reader's own display list in the cart: 32 more fetches a frame from
  the cart for nothing.
- The 6502 saying when the blank starts: the Pico sees ANTIC's reads (the
  user's words).

## Step 3: the reader

`reader.c`/`reader.h`: no SDK or FatFs headers, host-tested; the file
through a read callback.

- **Streaming.** A 512-byte cache of the file; nothing else of it in RAM.
  Each row on the screen is found by wrapping forward from a known line
  start. For going back: the offset of every 32nd line start is kept as
  the reader moves down (`uint32_t`, in `cart_ram`'s free 56K: 14,000
  entries, 448,000 lines; past that it doesn't go further down and the
  status row says so). One line up: from the nearest kept line start
  before it, wrap forward, 31 lines at most.
- **ASCII or ATASCII**, decided from the file's first 512 bytes: ATASCII
  if they have a `$9B` and no CR or LF.
  - ATASCII: `$9B` ends a line; `$7F` is a tab; every other byte is its
    screen code (graphics and inverse as on the Atari; control codes show
    their glyphs: the page is screen memory, nothing is "printed").
  - ASCII: LF, CR and CR LF each end a line; `$09` is a tab; `$20-$7E` as
    they are, but for the four the Atari has no glyph for: `` ` `` as `'`,
    `{` `}` as `[` `]`, `~` as `-`; anything else is `.` in inverse. A
    UTF-8 character's bytes show as one such dot, and a UTF-8 byte order
    mark at the start is skipped.
- **Tabs** go to the next column that is a multiple of 8.
- **Wrap** at 40 columns: at the last blank if the row has one (the blank
  isn't shown on the next row), else at column 40.
- **The screen:** rows 0-22 the text (23 rows), row 23 the status row in
  inverse, like the menu's help line: the file's name (17 characters),
  `L` and the top row's line number, how far the bottom row is through
  the file in percent, `Esc=Back`.
- **Scrolling** stops with the file's last line on the bottom row, and at
  the top.
- Core 0's file reads are flash reads (XIP) only; nothing is written.

**Tests.** `test_reader.c` (wrap, tabs, line ends, the two character
sets, the status row, down and up over thousands of lines against a
wrapped-in-one-go reference, the index's limit, a file without line
ends, an empty file, read errors); the bus simulation: `emulate_reader`
on both buses, white box (the ROM and the page read, `$D5xx`, the move
register, the frame count, `$D5DF`), and the XL/XE loop on a 400/800 bus
as the control; Altirra, OS-B and the XL OS: open, scroll, leave, RESET
while open, with the model's page checked through ANTIC's display list.

## Decisions for the user (defaults taken, easy to change)

- A full folder (9999 there): the lowest free number, rather than no
  more prints.
- `/PRINTER.TXT` stays on the cart untouched; `/PRINTER` gets no README.
- A new ATR start always starts a new file, whatever the time since the
  last print (the Pico's clock doesn't survive it).
- No page keys in the reader (the user asked for lines): the cart takes
  a count in `$D5E0`, so a key for 23 lines is a few bytes of 6502.
- Word wrap, not a hard cut at column 40.
- The four ASCII characters without an Atari glyph, and non-ASCII bytes,
  as above.
- `.TXT` files aren't remembered (Remember's record stays as it was), as
  videos.

## As built (2026-11-29)

Three builds, in the test log of [../../400-800-PORT.md](../../400-800-PORT.md)
(the three `printer-reader` rows), each with what to try on the 800 and
the 800XL. What differs from the design above, or was settled while
building:

- **Step 1.** The folder's FatFs side is its own file, `prn_files.c` (no
  SDK headers), so it is tested on a PC against the repo's FatFs with a
  volume in memory (`test_prn_files`), not only the names and numbers. The
  numbers' bitmap is in `cart_ram` just below the BASIC image, not at its
  start. A print that can't get a file is refused until the next file is
  due (10 s without a record), then tried again.
- **Step 2.** As designed. A re-sent OPEN_ITEM (the menu's wait code sends
  a command again after half a second) with the reader already serving
  ends `emulate_reader` like any command; the main loop sees the same
  sequence number and starts the serving again, the file still open. The
  frame's count costs five instructions on a read that isn't the page's
  last byte, between the data going onto the bus and the wait for the
  cycle's end. Compared with `e05d46e`, function by function: every bus
  loop is the same instructions but `emulate_atr400`, whose two passes
  differ in which stack slot holds which of three pointers, in step 1's
  build already (no instruction changes: the compiler's choice moves with
  unrelated code in the file).
- **Step 3.** The status row's percent field says `MAX` at the last line
  the kept line starts allow (over 450,000 lines) and `ERR` after a read
  error. A line that fills the row and then has one blank before its end
  gives an empty row after it (the blank is dropped, the line end is the
  next row's): left so, as rare. No page keys.
- **Tests added beyond the plan:** the bus simulation opens a text file on
  a flash file system image and compares the page in the firmware's RAM
  with the one `reader.c` gives on the PC (`readertest`): the ARM build,
  FatFs and the flash layer in one run.
- **Not testable here:** the two cores' hand-over (`reader_run`: rp2040js
  has no second core), ANTIC's fetches from core 1 with real bus timing,
  the frame signal on a real machine, and FatFs's writes for the print
  files on the real flash. Step 2's test page is there to show the first
  three on the 800.

## After the 800 (2026-11-30)

The reader works well on the user's 800 (the fixed step 3). The review
before it found that a reboot with a file open took the ROM from under the
6502: nothing reboots the Pico while core 1 serves now, and core 1 arms
the watchdog itself once a command has put the 6502 back in RAM. The
user's keys then: `-` and `=` (and CTRL: cursor up, down) and the stick
up/down a line; `+` and `*` (and CTRL: cursor left, right) and the stick
left/right a page back and on. A page is the 23 rows of text: the 6502
writes 23 or $E9 to `$D5E0`; core 0 moves as many lines as there are,
works the whole new page out beside the one on show (960 bytes in the
reader's state in `cart_ram`), and copies it in after ANTIC's last fetch.
