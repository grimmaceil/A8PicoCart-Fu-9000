# The Pico's RAM: one arena, sessions, and the three shrinks

2026-12-19, branch `video-pal`. Built so far: step 1 (v0.3.11, the folder
entries: §5, as written, the folder path limit 242); step 2 (v0.3.12, the
packed views and the 2-byte sector list: §3; the disassembly came out as
its table says; v0.3.13, the user: one engine, so Bounty Bob's views are
packed alike too, its 16 states' views whole addresses in a table, its
copy 71 cycles from the sample, was 72: §3's "stay 256 apart" is gone);
step 3 (v0.3.14, the XEX from flash: §4, as written; core 1's read-ahead
`xex_ahead` is one routine for both machines, in `bc800.S`, parked as a
cartridge's bank side; the CAS's copy keeps the feed's list, k = k, at
32K; v0.3.19: core 1 reads every 4-byte word ahead, not each
8-byte line's first: the user's chip fills only the word a miss reads). The rest is design. The user: "128kb buffer has to be way bigger than needed!
shrink it to the necessary size!"; "do all 3!" (the XEX from flash, the
packed big-cart maps, the small folder entries); "be careful to not add
more cycles to the code, some engines are very close!"; "we use the basic
cart, the bank 3 ram and load disks with basic programs"; "xex and cas
should stream from flash without a ram buffer"; "recover memory and shrink
any buffers we can and share them without making a mess of memory. the
goal is to gain back wasted space on the pico ram for more features".

**As built in A8PicoNES (added 2026-12-22):** steps 4-7 and §13's sets were built there with a
NES session as one of the arena's layouts (its plan `docs/superpowers/plans/2026-12-21-ram-then-nes-cartridges.md`,
Tasks A1-A5). `ARENA_SIZE` is not this design's 88,216: 97,252 (A1), 106,756 (P2: the picture
one to one), 110,020 (D1), 101,820 (D2, today's: `arena.h`), the NES row the largest; 89,172 without
the logs. Free RAM 53,384 at v0.0.23. `fs_map` from flash (step 8) is not built (its Task F1).

The code rule holds for every step: the fewest lines and layers, smallest
types, constants in flash, one path, no defensive checks the hardware can't
produce, dense comments.

Numbers: committed HEAD `9bbd037` (v0.3.7) built in WSL (`A8_LOG=1`, the
default), `arm-none-eabi-nm`/`objdump`; sizes of the working tree's new
video structures (`vid_field_t` 2,768, `vid_stream_t` 27,400, `vtrace_t`
16,424) and of the new folder entry (54) from `arm-none-eabi-gcc`.
Cycles: 4 ns at 250 MHz; M0+: an IOPORT (SIO) load or store 1, a RAM load
2, ALU 1, a branch 1 untaken / 2 taken. X: a flash byte (49 uncached at
125 MHz; a cached line's miss 56-57; a hit 2, as from RAM: bigcart.c,
measured 2026-12-12).

## 1. The RAM today (264K)

| Region | Bytes | What | Lives | Plan |
|---|---|---|---|---|
| vector table | 192 | | always | stays |
| `.data` | 16,476 | RAM code: `atari_cart_main` 6,420, `dcd_rp2040_irq` 1,296, `measure_bus_timing` 716, `bus_scan_loop` 636 (+340 XL), `scan_xl_cycles` 764, the menu loops 528, `vt_irq` 184, TinyUSB's 2,602, the SDK's flash and mutex code, ~90 linker veneers (RAM to flash calls, 16 each); `__malloc_av_` 1,032, `_impure_data` 288 | always | malloc out (step 5); `atari_cart_main` to flash (step 6); the rest by state (step 7, §13) |
| **`cart_ram`** | **131,072** | every session's data (below) | per session | **the arena, 88,216** (§6) |
| `fs_map` | 61,440 | the flash FS's map, FAT sector to flash slot (`flash_fs.c`), a copy of flash's first 15 blocks | always | §7: read from flash, 2 dirty blocks in RAM (step 8) |
| `boot_rom` | 8,192 | the menu ROM's RAM copy | always | stays (§7) |
| `mountedATRs` | 600 | the drive list's open disks | ATR mode | into the arena (step 4) |
| `.ram_deferred` | 8,264 | the bus loops (`emulate_*`, `feed_XEX_loader*`, `bc_read8/16`, bank 3's loops, `bc_leave`, `ft_bytes`); copied from flash by `atari_cart_main` (and USB's `F`) after the clock is raised | always | by state (step 7, §13) |
| `.bss` | 17,036 | `used_bitmap` 3,840, `atr_buf` 3,072, `remember_state` 2,824, TinyUSB (`hw_endpoints` 1,024, `_mscd_buf` 512, `_cdcd_itf` 328, `_usbd_qdef_buf` 192), `FatFs` 564, `LfnBuf` 512, `__sf` 312, `fno` 280, `namePath` 272, `cart_d5xx`, `atr_win`, `boot2_copyout`, the alarm pool, `sd_table`/`sf_table` (the SDK's soft float/double tables, 512), `disks` 240, `vid_colbk` 192, `scan_ok` 128 | always | stays (each used, or a library's) |
| heap | 2,048 | newlib malloc: only `stristr`'s `strdup` | the search | step 5: 0 |
| **free** | **16,812** | above the heap to 0x20040000 | | |
| SCRATCH_X 4K | | core 1's stack (bottom 256); core 0's stack below SCRATCH_Y; a cartridge: `bc8_bank`'s copy at 0x20040000 | | stays |
| SCRATCH_Y 4K | | core 0's stack (7,936 of room to 0x20040100, 7,456 deepest: `stack_room.sh`); a cartridge's shared pointer at 0x20041000 | | stays |

`cart_ram`'s users today (every `*_AT` and every `cart_ram[` in the tree):
the folder list (`DIR_ENTRY` 256 x 255, 0-64K) and the type list in its
place; the reader's state and index (64K up to the sled); the RAM probe's
log (64K); ATX (64K: `atx_t` x10, the cache, `atx_sec`); the print files'
numbers (`prn_scan`, at 0); bank 3's RAM (`BANK3_RAM_AT`, 104K-120K); the
BASIC image (the last 8K); the reset sled (the last 8K); a big cart's
buffer, view, switch table, views (65,792), work area, `$FF` block, pieces
and, during the load, its sector list (to `BC8_END` 126,468); an XEX (up
to 128K) or a CAS's boot file (up to 32K) for the feed; the video's
windows, ring, image, stream, file and trace (A8_LOG, at the end); USB's
flash test (`ref` 4K at 0, `fb_want` 16K at 16K) and `make_text_file`.

## 2. Decisions

1. **One path, sized for 4 MB.** Every cartridge image, 2K to 4 MB, uses
   the same structures at the same places, sized for the Flash MegaCart
   4 MB (257 views of two rows); the XEX/CAS feed uses the same sector
   list, flash setup and check, in the same area. Nothing is sized per
   cart. The RAM comes back from packing and from what stops being held
   (the whole XEX, 205-byte paths), not from smaller structures for
   smaller carts.
2. **Zero added cycles in every hot path**, counted in the disassembly
   before and after (§3, §4). Where a path gets shorter it is said.
3. **XEX straight from flash**: no copy of its bytes in RAM; RAM holds
   only where its sectors are (2 bytes a 512-byte sector).
4. **One arena** (`arena.h`): a layout per session, its asserts beside it,
   no `*_AT` scattered through the files; bank 3's RAM at one fixed place.

## 3. Change A: the big cart's views packed (bigcart.h, bigcart.c, bc800.S)

**Row 20 words, not 32.** Words 0-16 the pieces, 17 RAM (`ROW_RAM` 68), 18
the flags (`ROW_FLAGS` 72), 19 unused (so a view is a multiple of 4 words:
core 1 copies 4 a step). A view: one row (80 bytes) or two (160, the
$A000 row 80 bytes on). The table: 257 x 2 x 20 x 4 = **41,120** (was
65,792). Core 1's own view 160 (was 256).

**Bounty Bob's 16 views stay 256 bytes apart** (4,096 of the table): its
copy indexes them with `lsls r3, r3, #8`, the 400/800's tightest path (72
cycles from the sample, of 78). A view's place is `tab + view * stride`,
stride `vw` words, 64 for Bounty Bob (one ternary in `bigcart.h`, used by
`bc8_build`, the switch table, `bc8_preload`, `bigcart_park`, `bc8_run`).
Every other type indexes nothing in assembly: the switch table holds whole
addresses.

**The load's sector list: 2 bytes a sector, over the buffer.** A sector's
place is its flash map entry (`fs_map.sectors[]`: block << 3 | slot), the
XIP address `XIP base + 1 MB + entry * 512`. 8,193 entries (4 MB + a CAR
header) = 16,386 bytes, over the buffer and core 1's view (16,544), dead
before they are written: the order becomes list, `bc8_build`, the
preflight, then `bc8_preload` (the preflight needs only the list and the
work area). `bc8_img` and the preflight shift the entry (`<< 9`) and add
the base: RAM code that isn't a bus loop (the preflight's per-byte cost
grows by a shift and an add against X = 49). Bank 3's RAM is then never
under the list (the clear after the check goes; `bank3_prepare` clears it).

**The disassembly** (`bc800.S` assembled before and after, objdump
compared):

| Path | Before | After |
|---|---|---|
| core 0, `bc_read8` | | instruction-identical |
| core 0, `bc_read16` (16K, bank 3): `adds r2,#128` (x2), `adds r7,#128`, `movs r2,#196` | | `#80`, `#80`, `#80`, `#148`: the same encodings (imm8); every path the same cycles: first read 20/21 + X, after a read 26 + X, from RAM 22-23/28, the write's |
| core 1, Bounty Bob's copy | 72 from the sample | 72 (unchanged) |
| core 1, a switch by address / data | 42 / 15 | 42 / 15 |
| core 1, fill state 7 (the view copied: `ldr; lsrs #8; lsls #7` for the $A000 row) | 4 | `ldr; subs #80`: 3 (1 fewer, a step that reads no flash) |
| core 1, `.L_whole` (two rows?) | `lsrs r3,#8` | `lsrs r3,#7`: the same |
| core 1, the view's copy after a switch (`BC8_REFILL`, 4 words a step) | 8 / 16 steps | 5 / 10: the fill starts 3-6 free cycles sooner |

Both machines: `bc8_bank` and `bc8_bankx` are the same macro.

**Files:** `bigcart.h` (`BC8_ROW_WORDS` 20, `BC8_LIVE_WORDS` 40, the
stride, `BC8_TAB_BYTES`, the list's type and place), `bigcart.c` (the list,
the order, the asserts: `BC8_ROW_WORDS * 4 == 80`), `bc800.S` (the six
lines above), `tests/test_bigcart.c` (views built three ways with the new
rows, Bounty Bob's stride, `bc8_addr`).

## 4. Change B: the XEX feed from flash (and the CAS's boot file)

**Today.** The menu copies the loader to $0700 (`copy_XEX_loader`);
`InitLoader` writes ACTIVATE ($D5DF), and core 0 enters `feed_XEX_loader`
(or `emulate_bank3(BANK3_XEX)` with bank 3 RAM). The loader writes a page
number to $D500 (low) then $D501 (high) (`SetSegment`, from RAM) and reads
the page at $D500-$D5FF (`lda $D500,y` 15 cycles a byte in a burst, or one
at a time); the feed serves `cart_ram + 256 * (page & $1FF)` with page 0's
first 4 bytes the file's size. Core 1 is idle. Pages only go up: the same
page again (each `ReadBuffer`) or the next. CasBoot ($0100) writes $D500
only (record / 2) and reads halves.

**The design.**
- **The file's pieces**: at OPEN_ITEM the XEX's sector list (as a cart's,
  2 bytes a sector, at the arena's start) and the cart's preflight (4
  passes, 1 over 2 MB) at the engines' flash setup. Up to 4 MB (8,193
  sectors), was 128K: "XEX too big (>4MB)".
- **No size in the stream**: page n = the file's bytes 256n..256n+255, half
  `n & 1` of file sector `n >> 1`, one flash place. OPEN_ITEM and RESUME
  answer 2 with the size at $D502-$D505; `launch_xex` copies it into the
  loader's block (`LoaderSize`, 4 bytes at $07xx: ClearRAM and the zero
  page clear leave it); `InitLoader` takes `FileSize` from there (the same
  `lda abs,y`) and sets `BufIndex`, `SegmentLo`, `SegmentHi` to $FF, so its
  first read wraps to page 0. About 11 bytes of menu ROM (139 free) and 6
  of loader.
- **Core 0's loop is today's**, its byte load `ldrb` from the page pointer.
  The pointer names the page in the XIP **cached** window. Only the write
  path changes, after the fall: `ptr = base + (list[page >> 1] << 9) +
  ((page & 1) << 8)`, and on the $D501 write one store of the page into
  the inter-core FIFO (SIO: 1 cycle).
- **Core 1 keeps the next page in the XIP cache** (`xex_ahead`, RAM code,
  parked at OPEN_ITEM as a cart's bank side is, `go` at ACTIVATE): at each
  pin S fall it waits to the sample point (`ras_sample_delay`; an XL/XE
  `BC8_XL_SAMPLE`, as `bigcart_park`), samples, and if this cycle's
  address isn't $x5xx (A8-A12 != $15: then core 0 loads nothing from flash
  in it, CCTL or not) reads one 8-byte line of page `p + 1` through the
  cached window (p: the FIFO's latest; page 0 at the start: the 6502's
  first read is milliseconds after ACTIVATE, after OpenEditor and
  ClearRAM). 32 lines a page.
- **ACTIVATE** (a RAM function, `xex_enter`, as `bc8_enter`): interrupts
  off, bus priority to core 0, the flash at 125 MHz (`bc_ssi`), the cache
  flushed, `go`, the feed loop; never back to flash code.

**Why every read is a hit (any replacement policy).** Pages are 256-aligned
halves of 512-aligned flash slots; two pages share cache sets only if their
addresses are equal modulo a way (8K), so the two halves of a sector never
do, nor page 2k+1 and page 2k+2 (that needs S(k+1) - S(k) = 256 mod 8K,
and both are multiples of 512). Core 1 fetches page p+1 only while the
6502 is on p, and p+2 only after it has moved to p+1: no fetch ever lands
in a set the page being read uses, and nothing else touches XIP (both
cores' code and data are RAM). A page takes the 6502 at least 256 reads,
each with three or more cycles not the cart's (an opcode and two operand
bytes): the next page's 32 lines are in long before.

**Why core 1's fetch never delays core 0** (a hit waits behind a miss on
the XIP port):

| | 400/800 (the user's 800: sample 53) | XL/XE |
|---|---|---|
| core 1 sees the fall | +0-5 | +0-5 |
| its sample, this cycle's address | +53-58 | +53-58 |
| the line (56-57, measured at 125 MHz) in by | +115 | +115 |
| core 0's earliest flash load in the next cycle | +139 + 53 + 8 = +200 | +139 + 70 + 12 = +221 |
| margin | 85 cycles | 106 cycles |

In the sampled cycle itself core 0 loads nothing (not $D5xx). Core 1 is
back before the next fall (+139), so it can fetch in every such cycle.

**The disassembly** (`feed_XEX_loader*` and `emulate_bank3` built with the
write path changed, compared with v0.3.7's):

| Loop | Path | Before | After |
|---|---|---|---|
| `feed_XEX_loader_ras` (400/800) | a read, sample to byte | | instruction-identical (a stack slot's offset only) |
| `emulate_bank3` (400/800, bank 3) | bank 3's reads and writes, the feed's read | | instruction-identical |
| `feed_XEX_loader` (XL/XE) | a read, PHI2-high sample to the byte's store | 21 | **19** (the page pointer now in a register, not on the stack) |
| all three | the byte's load | RAM, 2 | the XIP cache, a hit, 2 |
| all three | a page write, after the fall | 18 | ~30, and +3 at $D501 (the FIFO) |

The write path ends ~41 cycles after the fall, before the next sample (44
or more on any scan, 53 on the user's 800; an XL/XE: PHI2's low half, 70);
and the cycle after a page write is the 6502's next opcode from RAM ($07xx,
CasBoot's $01xx), not the cart's, either way. `xl_identity.sh`'s KEEP loses
`feed_XEX_loader` (changed on purpose; `emulate_boot_rom` stays upstream's).

**A miss**, if one came: 57 cycles late. An XL/XE: after PHI2's fall, the
6502 takes the old bus: a wrong byte in the program. A 400/800: on the
bus ~56 ns before the fall (the mark is 70). By the argument above none
comes from the loader; only a program that writes $D501 itself (it gets
another page from flash, as it gets another from RAM today).

**CAS: can't stream as asked; its boot file keeps a copy.** A boot file is
the 128 data bytes of each of its first records, each inside a 'data'
chunk (8 header bytes, $55 $55, the control byte, the data, the sum: 140
bytes apart, or more with other chunks between): one record in four
crosses a 512-byte file sector, whose two flash slots needn't be adjacent,
and the feed serves a page from one pointer. Serving it from flash needs
the 6502 to take the data out of the chunks itself: CasBoot must run at
$0100-$017F (boot files load over $0700), is ~119 bytes now, and a chunk
reader with page crossing doesn't fit. So `cas_boot` copies it (NREC x 128,
32K at most) to the arena's start, as now; the same feed loop serves it
(list entry k = k, base = the copy); core 1's fetches read that RAM. It
costs no RAM at the peak (the cartridge's area, which a CAS session
doesn't use).

**Files:** `A8PicoCart.asm` (`launch_xex`, `InitLoader`, `LoaderSize`),
`atari_cart.c` (`load_file`'s XEX and CAS paths, the answer's size,
`xex_enter`, `xex_ahead`, the park), `cart_engines.h` and
`bank3_engines.h` (the two write paths), `bigcart.c`/`.h` (the list and
the preflight shared: `bigcart_list`), tests (§10).

## 5. Change C: the folder list's entries (atari_cart.c)

```c
typedef struct {
	uint8_t isDir;			// a folder (a search's score while it sorts)
	char filename[13];		// 8.3 (the type list: the CAR type in [0])
	char long_filename[MENU_NAME_WIDTH + 1];	// as the menu lists it
	uint16_t at;			// a search result's folder: its offset in search_dirs (0: "", the current folder)
} DIR_ENTRY;	// 54 bytes, was 256: 255 = 13,770
```

`search_dirs` (4,096, after the list): a search's folders, packed
NUL-ended, the first "" (the current folder). `scan_files` appends `path`
when a match is in another folder than the last appended one; full, the
search stops (as at 255 results). The path limit becomes `pathBuf`'s 256
(today a folder deeper than 205 characters is skipped). The one place that
names a folder: `entry_path` (`at ? search_dirs + at : curPath`), and
GET_LONG_NAME's `read_long_name` the same. Users: READ_CUR_DIR
(`read_directory`: `at` 0), SEARCH, GET_DIR_ENTRY, GET_LONG_NAME,
OPEN_ITEM's path, ADD_DRIVE, the drive marks, the type list
(`load_file`: `filename[0]`, the name). Remember's paths
(`remember_state`) are the record's layout in flash: unchanged.
`menu_names.c`: unchanged.

## 6. The arena (arena.h): sessions, layout, asserts

A session is what the cart is doing; what lives at once is in one row.
Bank 3's RAM is the arena's last 16K whenever it can be there; the video
(no bank 3) has its trace there.

| Session | Lives at once (offsets from the arena's start) | Bytes used |
|---|---|---|
| start | the video trace (read and dumped first, at the end), then the arena cleared; the reset sled 0-8K until the 6502 writes $D5DF | 8,192 |
| menu | folder list 0-13,770; `search_dirs` -17,868; the RAM probe's log -18,380; K's self-test: bank 3's RAM (the end); or the reader: its state and index from 18,380 to the end (never with the self-test) | 18,380 + 16,384 |
| disks (ATR, ATX, X=Boot) | over the dead list: `prn_scan` 0-1,254; above the list (a failed mount keeps it): `mountedATRs` 18,380 (600), ATX (10 x 184, the cache 784, `atx_sec` 256) -21,860, BASIC's image -30,052 (8K: AW_SHOW 2); bank 3's RAM at the end. A BASIC program on disk that LPRINTs, with auto-flip, on a 32K 800 with K on: all of it at once | 30,052 + 16,384 |
| cartridge | the engine 0-68,928 (buffer 16,384, view 160, switch table 1,024, views 41,120, work area 512, `$FF` 512, pieces 9,216; the load's list over the buffer); bank 3's RAM at the end | **85,312** |
| XEX | its list 0-16,386; bank 3's RAM at the end | 32,770 |
| CAS | its boot file 0-32,768, its list (64 x 2); bank 3's RAM at the end | 49,280 |
| video | windows 0-32,768, ring (4 x 2,768) -43,840, image (2 pages) -44,352, stream (27,400) -71,752, file (40) -71,792; the trace (A8_LOG, 16,424) at the end | **88,216** (71,792 without A8_LOG) |
| USB | `make_text_file`'s copy at 0; the flash test: hashes 0-4K, words 16K-32K | 32,768 |

**ARENA_SIZE = max(cartridge, video) = 88,216** (A8_LOG=1, the default;
85,312 without): **42,856 bytes less than `cart_ram`**. The video's trace
sets the peak by 2,904; nothing needs a smaller video (its four 8K windows
stay). (Sizes from the ARM compiler: `FIL` 40, `reader_state_t` 1,752,
`atr_prn_scan_t` 1,254, `atx_t` 184, `atx_cache_t` 784, `bc_env_t` 348 of
its 512.)

```c
// arena.h (sketch): every session's places and its proof
extern uint8_t arena[ARENA_SIZE];	// __uninitialized_ram; cleared at each start after the trace's dump
#define AR_CART_END		(BC8_PIECE_AT + BC8_PIECES * 512u)	// the engine (bigcart.h), from 0
#define AR_VID_RING		(4 * VID_WIN_SIZE)
#define AR_VID_IMG		(AR_VID_RING + VID_RING * sizeof(vid_field_t))
#define AR_VID_STREAM	((AR_VID_IMG + 2 * VID_BLOCK + 3) & ~3u)
#define AR_VID_FIL		((AR_VID_STREAM + sizeof(vid_stream_t) + 7) & ~7u)
#define AR_VID_END		(AR_VID_FIL + sizeof(FIL))
#define ARENA_SIZE		MAX(AR_CART_END + BANK3_SIZE, AR_VID_END + A8_LOG * sizeof(vtrace_t))
#define AR_BANK3		(ARENA_SIZE - BANK3_SIZE)		// bank 3's RAM: every session that can have it
#define AR_VT			(ARENA_SIZE - sizeof(vtrace_t))	// the video's trace, over it
#define AR_DIRS			(DIR_ENTRIES * sizeof(DIR_ENTRY))	// the menu: the list at 0, a search's folders
#define AR_PROBE		((AR_DIRS + SEARCH_DIRS_BYTES + 3) & ~3u)
#define AR_MENU_END		(AR_PROBE + 2 * BANK3_LOG_SIZE * 4)	// the reader from here to the end
#define AR_ATRS			AR_MENU_END						// the disks: above the list
#define AR_ATX			(AR_ATRS + ATR_MAX_DISKS * sizeof(MountedATR))
#define AR_ATX_CACHE	(AR_ATX + ATR_MAX_DISKS * sizeof(atx_t))
#define AR_ATX_SEC		(AR_ATX_CACHE + sizeof(atx_cache_t))
#define AR_BASIC		(AR_ATX_SEC + 256)
#define AR_CAS_LIST		CAS_BOOT_MAX					// the feed: an XEX's list at 0; a CAS's file at 0, its list after
_Static_assert(AR_MENU_END <= AR_BANK3 && AR_MENU_END + sizeof(reader_state_t) + 4 <= ARENA_SIZE, "the menu: the list and the probe below K's RAM; the reader has room");
_Static_assert(AR_BASIC + BASIC_ROM_SIZE <= AR_BANK3 && sizeof(atr_prn_scan_t) <= AR_ATRS, "the disks: drives, ATX and BASIC below bank 3's RAM, above the list; the print numbers over the list");
_Static_assert(AR_CART_END <= AR_BANK3 && BIGCART_MAX_SECTORS * 2 <= BC8_LUT_AT, "a cartridge below bank 3's RAM; the load's list in the buffer and core 1's view");
_Static_assert(BIGCART_MAX_SECTORS * 2 <= AR_BANK3 && AR_CAS_LIST + 64 * 2 <= AR_BANK3, "the feed below bank 3's RAM");
_Static_assert(AR_VID_END <= AR_VT, "the video below its trace");
_Static_assert(RESET_SLED_SIZE <= AR_VT && 32768 <= ARENA_SIZE, "the sled; USB's flash test");
```

Rules that keep it clean: every user takes its place from `arena.h` and
nowhere else; one session's pointers never reach into the next: the disks
are forgotten, not closed (`num_drives = 0`: every write is synced at once
by `write_atr_sector` and the format, so `f_close` has nothing to do; a
cart loaded after an unstarted mount would otherwise leave `f_close` on
FILs it overwrote); `bank3_prepare` loses its size argument
(`loaded_size`, `bank3_image_size` go: bank 3 never overlaps a session).

## 7. The rest of the RAM

- **malloc out** (step 5): `stristr`'s `strdup`/`free` become an in-place
  case-blind compare. The SDK's `pico_time`/`pheap` also reference malloc;
  if the map then has no `__malloc_av_`, `PICO_HEAP_SIZE` 0: **3,080**
  (else the 1,032 stay and only the heap's 2,048 can go if nothing calls
  it).
- **`fs_map` from flash** (step 8): reads through XIP (the map is flash's
  first 15 blocks already), writes into 2 RAM copies of dirty map blocks
  (8K, `.bss`: the flash FS writes in the menu, the disks, USB), the older
  flushed (erase + program 4K, as `write_fs_map` does now) when a third
  block is written; `used_bitmap` as now. **53,248**. Risk: a write
  pattern over three map blocks within one sync costs an extra 4K erase
  per write (USB speed, map wear); an ATR write dirties at most two (data,
  directory).
- **`atari_cart_main` to flash** (step 6): nothing of it runs with core 1
  in flash code or with the flash busy (flash writes are the SDK's RAM
  functions; core 1 is reset or in RAM between commands); ACTIVATE's path
  to a loop is a few dozen instructions (~7 us of cache misses at the
  menu's flash clock, against the 0.18 ms a 400/800's OS gives bank 3).
  **6,420**, and the ~90 linker veneers its calls from RAM into flash need
  (16 bytes each in `.data`, ~1,440; the build's count decides). Its frame
  (1,320) stays on the stack: `stack_room.sh`.
- **Stays**: `boot_rom` (the menu loop's ROM byte is a 2-cycle RAM load;
  from flash the cache is cold after every command's flash code, and the
  reader and the status line write into it; it lives through every
  session's preparation: OPEN_ITEM to ACTIVATE); `atr_buf` (Remember's
  record, ATR mode's sector, the print text); `remember_state` (the record's
  layout); `used_bitmap` (already a bit a slot); TinyUSB's and FatFs's
  statics (the libraries'); the soft float tables (512: only if nothing
  links float; a check, not a step).

## 8. The result

| | Free main RAM (contiguous, below 0x20040000) |
|---|---|
| today | 16,812 |
| steps 1-4 (the three changes, the arena, `mountedATRs`) | 60,268 |
| + step 5 (malloc) | 63,348 |
| + step 6 (`atari_cart_main` and its veneers to flash) | ~71,200 |
| + step 7 (code overlays by state, §13) | ~78,900 |
| + step 8 (`fs_map`) | **~132,100** |

The linker packs `.uninitialized`, the slots, `.bss` and the heap down;
the freed bytes end up in one piece at the top, under SCRATCH_X, the same
in every state (§13).

## 9. Order of work (each built, flashed for the user first, then the simulation)

1. **The folder entries** (§5). Menu code only; no bus loop.
2. **The packed views** (§3). Check the six `bc800.S` lines in the
   disassembly; `cart_ram` keeps its size.
3. **The XEX from flash** (§4), with the loader and the CAS path.
4. **The arena** (§6): `arena.h`, every user moved, `mountedATRs` in,
   `cart_ram` gone. After the video player's 8-byte records land (its
   sizes are taken from there). The check: every bus loop not changed is
   instruction-identical with addresses normalised.
5. malloc out. 6. `atari_cart_main` to flash. 7. Code overlays by state
   (§13). 8. `fs_map` from flash (the riskiest, last).

## 10. Tests

- **Host** (`run_tests.sh`): `test_bigcart` (views of every type built
  three ways with 20-word rows; Bounty Bob's stride; the list's
  entry-to-address; the preflight's sums over a uint16 list); `test_cas`
  (unchanged); `test_flash_fs` for step 8 (reads through a flash image,
  writes over 1, 2 and 3 map blocks, a flush, a remount).
- **Disassembly**: `ram_only.sh` (`xex_enter`, `xex_ahead` RAM only; the
  read loops as now); a loop identity script (`xl_identity.sh`'s `dis()`)
  against v0.3.7: `bc_read8`, `bc_read16` the same instructions, the
  immediates aside; `feed_XEX_loader_ras`, `emulate_bank3`, every other
  `emulate_*`, `ram_probe_loop`, `bank3_selftest_loop`, `bc8_bank(x)` but
  its fill state 7: identical; `stack_room.sh` (core 0's room, core 1's
  with the fetcher).
- **Bus simulation** (`sim/run_all.sh`): the famfs runs of every type and
  `b3on`, Bounty Bob (18) at `tads=100/180/260`, the 4 MB runs (63, `bcbad`,
  `b3on`), the big images (42, 75, 30, 61, 64), BIGRAND short; the feed's
  white box (`engine=feed_XEX_loader`, both buses: its pattern now in the
  flash image through the list), `emulate_bank3:1`, `b3launch=on`,
  `rtest=xex`; **new**: an XEX over 128K (the old limit's control fails),
  the fetcher off (the control: a miss must fail the XL run), a page
  written out of order (its control); `tapetest` (CAS from the copy); the
  menu (`dirtest`, the type list runs), **new `search`** (results in nested
  folders: OPEN_ITEM, GET_LONG_NAME, ADD_DRIVE of one; a full folder table
  stops the search), `disktest`, the Remember runs; `video_sim.mjs` (the
  video's places, RESET mid-video: the trace at the arena's end dumped);
  `usb_sim.mjs` (the flash test, the text files).
- **Altirra** (`altirra/run_all.py`): the ATR set (the disks' places
  moved), bank 3's launches; its cart model's XEX feed without the 4-byte
  size (the loader changed).

## 11. Risks

- The XEX at 125 MHz: the cart's flash clock (the user's choice for
  cartridges) now for XEX too, guarded the same way (the preflight).
- The fetch's margin rests on the measured 56-57-cycle line; a slower chip
  still has 85 cycles.
- The loader's protocol changes: the menu ROM, the loader, the sim's 6502
  scripts and Altirra's model move together (one UF2 carries ROM and
  firmware).
- A search over many deep folders stops at 4K of folder paths.
- Step 8 touches upstream's flash FS (wear, USB speed); step 6 the command
  loop's timing; step 7's risks are in §13. Each alone.

## 12. What can't be done as asked

- **CAS without a RAM copy** (§4): its records aren't in one piece in the
  file and CasBoot has no room to take them out; the copy costs nothing at
  the peak.
- **The XEX limit "to the file's size"**: the list is sized with the
  cart's, 4 MB (16K of RAM); the whole flash would take a 61K list.
- **A flash byte as fast as a RAM byte on a miss**: impossible; the design
  makes every byte the loader reads a cache hit (2 cycles, as RAM), by
  construction.

## 13. Code overlays by state (step 7)

The user: "the text and video editor are only needed in memory for those
functions whereas the cart engines and print cassette and disk all do not
need the menu video, text reader on the pico anymore, smarter management
of memory without fragmentation for maybe two states plus setup states".

**Today.** RAM code is 23,266 bytes: `.data` (crt0 copies it at power-on,
at the ring oscillator's 6.5 MHz) holds 15,002 of code, and
`.ram_deferred` (8,264, `__ram_deferred_func`: placed in RAM, loaded from
flash, copied by `atari_cart_main` once the clock is up, and by USB's `F`)
holds every bus loop of every state, all the time. Sizes below are the
v0.3.7 map's.

**The design: two slots, each a GNU ld `OVERLAY`** (its sections share the
slot's address and load from their own place in flash; `NOCROSSREFS`
fails the link if one set calls into another). One set is copied into a
slot before any of it runs; the slots and the arena are fixed: nothing is
allocated at run time, nothing fragments.

| Slot | Set | Its code (bytes) | Size |
|---|---|---|---|
| resident (crt0's `.data`) | what any state calls, or what runs with the flash being written or at 125 MHz | the SDK's flash writes (`flash_range_erase/program`, `flash_do_cmd`, the boot2 copy) 496, its mutexes 410, `hardfault_report` and `diag_reboot` 172, `bc_ssi` 48, `bc_leave` 268, `bc8_preflight` 100 (a cart's and an XEX's load, USB's flash test), small SDK code and the veneers left ~200 | **~1,700** |
| menu | menu | `emulate_boot_rom` (+`_ras`) 528, the scan (`bus_scan_loop` 636 + XL 340, `scan_xl_cycles` 764), `ram_probe_loop` 524, `bank3_selftest_loop` 508, the reader (`emulate_reader` 264 + `_ras` 400, `reader_core1` 108), `emulate_reset_sled_ras` 288 | **4,360** |
| | USB (instead) | TinyUSB's RAM code (`dcd_rp2040_irq` 1,296, `dcd_event_handler` 444, the endpoint helpers 862: the linker script takes `dcd_rp2040.c` and `rp2040_usb.c`'s `.time_critical*` by file name), the flash test (`ft_bytes` 532, `ft_dr` 168, `hash_blocks` 136) | 3,438 |
| run | setup | `measure_bus_timing` | 716 |
| | cartridge | `bc_read8` 424, `bc_read16` 532, `bc8_enter` 48 (core 1's `bc8_bank` is already copied to SCRATCH_X by `bigcart_park`) | 1,004 |
| | disks, X=Boot | `emulate_atr400` 396, `_ras` 564, `_b3` 584, `atr400_core1` 64 | 1,608 |
| | feed (XEX, CAS, X=Boot with bank 3 alone) | `feed_XEX_loader` 180, `_ras` 320, `emulate_bank3` 432, `xex_enter` and `xex_ahead` (new, ~200) | ~1,130 |
| | video | `emulate_video` 656, `_ras` 756, `video_core1` 84, `vt_irq` 184 (A8_LOG) | **1,680** |

RAM code: 1,700 + 4,360 + 1,680 = **~7,740**, was 23,266 (15,406 after
step 6). Both machines' versions of a loop stay in one set: one per
machine would save ~1.1K more for twice the sets. Source: the sets by
section name, e.g. `#define __ov(set, name) __attribute__((section(".ov_"
#set "." __STRING(name)))) name` in place of `__ram_deferred_func`/
`__not_in_flash_func` on those functions, `.section .ov_cart.\name` in
`bc800.S`; `memmap_custom.ld`:

```
/* RAM code by state (cart-ram-shrink-design §13): two slots; ov_load copies a set in before it runs */
OVERLAY : NOCROSSREFS {
    .ov_menu  { *(.ov_menu.*) }      /* copied at atari_cart_main's start, never over in the Atari's run */
    .ov_usb   { *dcd_rp2040.c.obj(.time_critical*) *rp2040_usb.c.obj(.time_critical*) *(.ov_usb.*) }
} > RAM AT > FLASH
OVERLAY : NOCROSSREFS {
    .ov_setup { *(.ov_setup.*) }     .ov_cart  { *(.ov_cart.*) }     .ov_disk  { *(.ov_disk.*) }
    .ov_feed  { *(.ov_feed.*) }      .ov_video { *(.ov_video.*) }
} > RAM AT > FLASH
```

`ov_load(set)` is one `memcpy` from ld's `__load_start_<set>` to the
slot (4,360 bytes: ~0.1 ms at 250 MHz).

**Transitions: no copy while its code runs on either core.**

| When | Copied | Why nothing is running from it |
|---|---|---|
| power-on, the cart's button, a watchdog reboot | crt0: resident; `atari_cart_main`'s start, after the clock is up (where `.ram_deferred` is copied now): setup into the run slot, menu into the menu slot; then `measure_bus_timing`, the sled, the menu | nothing has run from either slot since the reset (`measure_bus_timing` moves from crt0's copy to this one) |
| USB mode (main) | USB into the menu slot, before `tusb_init` | that boot never runs the Atari's states |
| menu -> a run state | the run set, by the command that decides it, after its checks pass: OPEN_ITEM and RESUME (cart, feed, video), MOUNT_ATR_400 and NO_CART (disks; the feed set for bank 3 alone) | core 0 is in the command; core 1 is reset at every command's start (`bigcart_unpark`'s rule, the reader closed by any command, the video and ATR mode never come back with core 1 running); the setup set ran only before the first command; `bigcart_park` and the XEX's park start core 1 after the copy |
| ACTIVATE | nothing: the set is in place (the 400/800's 0.18 ms with bank 3: `bigcart_park`'s rule kept) | |
| video -> menu | nothing: the menu slot was never written | `video_run` resets core 1; `atari_cart_main` (flash, step 6) runs on; its frame was on core 0's stack all along |
| the reader | nothing: it is the menu's set | |

A failed mount copies nothing (the menu's list stays); a second OPEN_ITEM
before ACTIVATE (RESET in between) copies over a set nothing runs.

**Cycles.** The overlaid loops are the same object code; only their link
address moves (their literals hold the arena's and SIO's addresses, as
now). Every function starts on a word, as today (every `.ram_deferred`
address in v0.3.7's map is a multiple of 4), so every instruction keeps
its address mod 4 and the M0+ fetches the same halfword pairs; from
zero-wait SRAM its instruction timings don't depend on alignment, and no
loop's hot path has a 32-bit instruction or a call. The SRAM bank a fetch
hits changes with the address, but the serving core has the bus's
priority in every state (a cart: PROC0, `bc8_run`; the XEX: PROC0,
`xex_enter`; ATR mode, the video, the reader: PROC1, today), and the
menu's loops run with core 1 reset: a different bank can't stall it. The
check: the identity script (§10) on every overlaid loop against v0.3.7's:
identical instructions, addresses normalised.

**Per state, with steps 1-8** (main RAM 262,144; the slots and the arena
fixed):

| State | Resident | Menu slot | Run slot | Arena (88,216) | Arena spare then |
|---|---|---|---|---|---|
| setup | 1.7K | menu (loaded) | setup 716 | the trace's dump, then the sled 8K | 80K |
| USB | 1.7K | USB 3,438 | none | the flash test 32K | 55K |
| menu | 1.7K | menu 4,360 | dead (setup, or the last run set) | 18,380; 16K at K's self-test; the reader's index to the end | ~53K with no text open (bank 3's 16K kept for K) |
| cartridge | 1.7K | menu: dead after ACTIVATE | cart 1,004 | 85,312 | 2.9K |
| disks, X=Boot | 1.7K | dead after ACTIVATE | disks 1,608 | 46,436 | 41.8K |
| XEX / CAS | 1.7K | dead after ACTIVATE | feed ~1,130 | 32,770 / 49,280 | 55.4K / 38.9K |
| video (the peak) | 1.7K | menu (kept: the menu comes back) | video 1,680 | 88,216 | 0 |

**The free block** every state leaves: **~132,100 bytes**, contiguous,
under SCRATCH_X: today's 16,812 + the arena's 42,856 + `mountedATRs` 600 +
malloc 3,080 + `atari_cart_main` and its veneers ~7,860 + the overlays
~7,670 + `fs_map` 53,248. A new feature:
- **of any state**: that block.
- **of the menu** (code in the menu set): its code raises the menu slot
  only past 4,360; its data, the arena's ~53K the menu leaves when no text
  is open (or the block).
- **of a run state** (code in its set): its code raises the run slot only
  past the largest set (the video's 1,680); its data, that state's arena
  spare (the disks 41.8K, the XEX 55.4K, the CAS 38.9K, a cartridge 2.9K,
  the video none), and after ACTIVATE in the states that never come back
  (cart, disks, feed) the menu slot's 4,360.
- **a new state**: a set of its own in the run slot and a row of its own in
  `arena.h`.

**What the overlays save beyond steps 1-6: ~7,670 bytes** (15,406 of RAM
code to ~7,740). Beyond the whole of steps 1-8 as first planned (without
overlays, with `atari_cart_main`'s 6,420 alone): ~9,100 (the overlays
and the ~1,440 of veneers counted now). Also: crt0 copies ~8K less code
at the 6.5 MHz ring oscillator, so the Pico reaches `main` sooner after
power-on (the 400/800's RD5 deadline gains).

**Risks.**
- A function in the wrong set: `NOCROSSREFS` fails the link for a call
  from one set into another; a call from resident code into a set isn't
  caught by ld: `ram_only.sh` gets a check that each set's functions are
  called only from their state's code and from flash code.
- A copy while core 1 runs the set: structurally excluded by the reset at
  every command's start (the rule big carts already rely on); the bus
  simulation's command sequences cover OPEN_ITEM, RESET, OPEN_ITEM.
- TinyUSB's code taken by file name in the linker script: an SDK that
  renames those files puts them back in `.data` (bigger, not broken; the
  map shows it).
- Code that runs before its set is copied: `measure_bus_timing` now runs
  after `ov_load` (`atari_cart_main`'s first lines), the fault handler is
  resident.

**Order.** Step 7, after `atari_cart_main` moves to flash (step 6: else
6,420 more would sit in the menu slot, and its ~90 veneers in `.data`),
before `fs_map` (step 8, the riskiest). Its tests: `ram_only.sh` (the set
check), `stack_room.sh`, the identity script, the whole bus simulation
(every state's loops, the command sequences between them, RESET in the
menu after OPEN_ITEM), `video_sim.mjs` (the video's set and the return to
the menu), `usb_sim.mjs` (TinyUSB from its set, the flash test).
