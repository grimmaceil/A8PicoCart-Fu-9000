/**
 * The arena: cart_ram (atari_cart.c), one array for every session. Each session's places in it are here and
 * nowhere else, each session's proof beside them (docs/superpowers/specs/2026-12-19-cart-ram-shrink-design.md §6,
 * with the NES's row; the Game Boy's and the 2600's: 2026-12-23-gb-2600-design.md §7). A session is what the cart
 * is doing; one session's pointers never reach into the next. Offsets in bytes from cart_ram's start.
 *
 * Two places are fixed by the Atari side alone: timed loops hold them as literal words (tests/engine_identity.py
 * prints any such word that moves): bank 3's RAM right after the cartridge engine (emulate_bank3,
 * emulate_atr400_b3, bank3_selftest_loop) and the video trace right after the video's file (emulate_video,
 * emulate_video_ras, video_core1, vt_irq). The NES fits around them: a NES layout change moves neither.
 *
 * Needs before it: ff.h, bigcart.h, bank3.h, reset_sled.h, video.h, atari_cart.h (vtrace_t, A8_LOG), nes_video.h
 * (the NES's sizes stay there: the emulator's files and the host tests include it without ff.h). The menu's and
 * the disks' places and AR_ASSERTS need atr_dev.h, atx.h, basic_rom.h and atari_cart.c's DIR_ENTRY, DIR_ENTRIES,
 * SEARCH_DIRS_SIZE, MountedATR, reader_state_t, atr_run_t: used there only.
 */
#ifndef __ARENA_H__
#define __ARENA_H__

// start: the trace (AR_VT) dumped if a reset in mid-session left it, cart_ram cleared, then the reset sled at 0
// until the 6502 writes $D5DF; the menu's first list writes over it
#define AR_SLED			0u
// menu: the list at 0 (DIR_ENTRIES), a search's folders, the RAM probe's log (bank3_log); the reader's state from
// AR_MENU_END and its line index to the arena's end, never with K's self-test, which takes bank 3's RAM
#define AR_DIRS			(DIR_ENTRIES * sizeof(DIR_ENTRY))					// 13,770: search_dirs
#define AR_PROBE		((AR_DIRS + SEARCH_DIRS_SIZE + 3) & ~3u)			// 17,868: 2 x BANK3_LOG_SIZE words
#define AR_MENU_END		(AR_PROBE + 2 * BANK3_LOG_SIZE * 4)					// 18,380: rd_state (reader_state_t, 1,752)
#define AR_RD_INDEX		(AR_MENU_END + sizeof(reader_state_t))				// 20,132: a line start a word
// disks (ATR, ATX, X=Boot): prn_scan at 0 over the dead list; the rest above the list (a failed mount keeps it)
#define AR_ATRS			AR_MENU_END											// mountedATRs, 600
#define AR_ATX			(AR_ATRS + ATR_MAX_DISKS * sizeof(MountedATR))		// 18,980: an atx_t a disk; a tape's cas_t (no disks then, its file the first's)
#define AR_TAPE_LOG		(AR_ATX + sizeof(cas_t))							// 19,020: tape_log_t (bus_sim.mjs's TAPE_LOG holds a copy)
#define AR_ATX_CACHE	(AR_ATX + ATR_MAX_DISKS * sizeof(atx_t))			// 20,820: the one track kept
#define AR_ATX_SEC		(AR_ATX_CACHE + sizeof(atx_cache_t))				// 21,604: 256
#define AR_BASIC		(AR_ATX_SEC + 256)									// 21,860: BASIC's 8K, to 30,052
#define AR_ATR_RUN		((AR_BASIC + BASIC_ROM_SIZE + 7) & ~7u)				// 30,056: atr400_run's own (atr_run_t), 296
// cartridge: the engine from 0 (bigcart.h's BC8_*_AT, the load's sector list at BC8_SEC_AT); the feed: an XEX's
// list at 0
#define AR_CART_END		BC8_END												// 68,928
#define AR_BANK3		AR_CART_END											// bank 3's RAM (16K) in every session that has it: to 85,312
// video: four windows from 0, the ring, the 6502 player's image (core 1 reads it as it serves: RAM, not flash),
// the stream, the file; the trace after them. Only emulate_video and vt_irq write the trace: it may lie over
// bank 3's RAM, which no session with a trace has
#define AR_VID_RING		(4 * VID_WIN_SIZE)									// 32,768
#define AR_VID_IMG		(AR_VID_RING + VID_RING * sizeof(vid_field_t))		// 43,840
#define AR_VID_STREAM	((AR_VID_IMG + 2 * VID_BLOCK + 3) & ~3u)			// 44,352 (tests/sim/video_sim.mjs's AR_VID_STREAM holds a copy)
#define AR_VID_FIL		((AR_VID_STREAM + sizeof(vid_stream_t) + 7) & ~7u)	// 71,752
#define AR_VID_END		(AR_VID_FIL + sizeof(FIL))							// 71,792
#define AR_VT			AR_VID_END											// the trace (A8_LOG), 16,580: to 88,372 (tests/sim/usb_sim.mjs's VT_AT and video_sim.mjs's VTA hold copies)
// a video's own above the trace (with A8_LOG; else above bank 3's RAM: above every row's fixed places), core 0's
// (video_open, video_run): the picture's COLBKs on the other standard's GTIA, the fade's start
#define AR_VID_COLBK	(A8_LOG ? AR_VT + sizeof(vtrace_t) : AR_BANK3 + BANK3_SIZE)	// 88,372: VID_ROWS
#define AR_VID_LAST		(AR_VID_COLBK + VID_ROWS)							// 88,564: 1
// the menu's work area at the arena's end (memmap_custom.ld's .arena_work, its size there too: atari_cart.c's
// atr_buf, fno, namePath, errorBuf, real objects, bigcart.c writes errorBuf, the disks' bus loops atr_buf): made
// and used inside one command, at start (main()'s strike of Remember, before vtrace_dump: above the trace), in the
// menu (Remember's record after load_file: above a cartridge's bank 3 RAM) or in ATR mode (with bank 3's RAM),
// never read across a state change. A Game Boy cartridge's RAM lies over it (its last 3,664 bytes) from the core's
// open, after the feed's last errorBuf, to the session's end: nothing reads the
// work area after the open, nothing writes it in a session. The reader's index lies over it while it is open (every
// command closes the reader first)
#define AR_WORK_SIZE	3664
#define AR_WORK			(ARENA_SIZE - AR_WORK_SIZE)							// 124,604 (without the logs 85,508)
// NES (A8_LOG only: its inputs come through the trace): the windows (the views' tops), the ring and nplayer's
// image as the video's; the emulator's RAM and the flash clock's way back (bc_env_t: read while the SSI changes,
// so RAM) where a video has its stream and file; above the trace the four bottoms' blocks (Task P2, nes_video.h:
// NES_BOT_SIZE each, a bottom view's $B6B8-$BFFF, its NES lines 192-238 and the player's part; the view itself
// starts NES_BOT_AT before its block, over the block before or the trace, inside cart_ram, never written
// through), the file's sector list (2 bytes a 512-byte sector, the slot bigcart_feed's list has: its place fixed
// for every step of the cartridge engine, read all session), over a video's own. The program and the graphics are
// read in place in flash (nes_video.c's views: Task D2 took the 8K graphics copy out). At OPEN_ITEM the cart's feed makes the list at 0 and checks the file with its
// bc_env_t at BC8_ENV_AT (bigcart.h): in the windows and the emulator's heap, both written only after it (game_open:
// the list copied here, nes_start, the windows). /NESTIME.TXT's text at 0 after the session, the windows dead
// Master System (sms/sms.h; A8_LOG only): the NES's row, since its picture is the NES's, HIP. The core's state at AR_NES_HEAP (CV_HEAP bytes, to the
// trace), the list at AR_NES_SEC (a 1 MB game's 2,048 sectors, a smaller odd size filled up to a power of two in it), and past it, from AR_NES_END,
// the cartridge's RAM (SMS_RAM, 16K: to 118,360, below the menu's work area)
#define AR_NES_HEAP		(AR_VID_IMG + 2 * VID_BLOCK)						// 44,352: nes_alloc's NES_HEAP
#define AR_NES_BOT		(AR_VT + sizeof(vtrace_t))							// 88,372: 4 x NES_BOT_SIZE, 9,504
#define AR_NES_SEC		(AR_NES_BOT + 4 * NES_BOT_SIZE)						// 97,876: NES_SECTORS x 2, 4,098
#define AR_NES_END		((AR_NES_SEC + NES_SECTORS * 2 + 3) & ~3u)			// 101,976
// Game Boy, 2600 (cvideo.h; A8_LOG only, as the NES): the NES's places but these. Three pictures, in turn, not four:
// core 1 can show the last two while the next is drawn. So the windows' fourth 8K holds the file's sector list, read
// all session (2 bytes a 512-byte sector: a 2 MB game's 4,096 fill it), and the bottoms' blocks are three, the Game
// Boy cartridge's RAM (32K; more is refused) right after them. The core's state lies at AR_NES_HEAP, CV_HEAP bytes
// (cvideo.h), up to the trace. The feed makes the list at 0 and vid_session_open clears the windows, so it waits at
// AR_GB_RAM in between, below the menu's work area
#define AR_CV_SEC		(3 * VID_WIN_SIZE)									// 24,576: 8,192
#define AR_CV_BOT		AR_NES_BOT											// 88,372: 3 x NES_BOT_SIZE, 7,128
#define AR_GB_RAM		(AR_CV_BOT + 3 * NES_BOT_SIZE)						// 95,500: 32,768
#define AR_CV_END		(AR_GB_RAM + 32768)									// 128,268
// cart_ram's size, the largest row: a Game Boy session's with the logs (128,268), the menu's work area after a
// video's own without (89,172); every other row's end is asserted below it
#define ARENA_SIZE		(A8_LOG ? AR_CV_END : ((AR_VID_LAST + 4) & ~3u) + AR_WORK_SIZE)
_Static_assert(AR_CART_END % 4 == 0 && AR_BANK3 + BANK3_SIZE <= ARENA_SIZE, "a cartridge, bank 3's RAM after it");
_Static_assert(BIGCART_MAX_SECTORS * 2 <= AR_BANK3, "the feed below bank 3's RAM: an XEX's list");
_Static_assert(AR_VT % 4 == 0 && AR_VT + A8_LOG * sizeof(vtrace_t) <= ARENA_SIZE, "the video, its trace after its file");
_Static_assert(AR_VID_COLBK >= AR_VT + A8_LOG * sizeof(vtrace_t) && AR_VID_COLBK >= AR_BANK3 + BANK3_SIZE && AR_VID_LAST < ARENA_SIZE,
	"a video's own above its trace and bank 3's RAM");
_Static_assert(AR_WORK > AR_VID_LAST && AR_WORK % 4 == 0, "the menu's work area above a video's own (so above the trace and bank 3's RAM)");
_Static_assert(AR_NES_HEAP % 4 == 0 && AR_NES_HEAP + NES_HEAP <= AR_VT && AR_NES_SEC % 4 == 0 && AR_NES_END <= AR_CV_END
	&& NES_TIME_TEXT <= AR_VID_RING, "a NES session around the trace; /NESTIME.TXT's text over the windows");
_Static_assert((!A8_LOG || AR_NES_END + 16384 <= AR_WORK) && (1 << 20) / 512 <= NES_SECTORS,
	"a Master System cartridge's RAM (sms.h's SMS_RAM, 16,384) below the menu's work area, a 1 MB game's list in the NES's place");
_Static_assert(BC8_SEC_AT + NES_SECTORS * 2 <= AR_VID_RING && BC8_ENV_AT >= AR_NES_HEAP && BC8_ENV_AT + sizeof(bc_env_t) <= AR_NES_HEAP + NES_HEAP,
	"the feed's list for a NES file in the windows, its read check's bc_env_t in the emulator's heap: both after the check");
_Static_assert(AR_NES_BOT % 4 == 0 && NES_BOT_SIZE % 4 == 0 && AR_NES_BOT >= NES_BOT_AT, "the bottoms' blocks in words, their views inside cart_ram");
_Static_assert(AR_CV_END == 128268 && (!A8_LOG || ARENA_SIZE == AR_CV_END), "the Game Boy's row ends the arena (the release build's stays its own)");
_Static_assert(AR_CV_SEC + (2 << 20) / 512 * 2 <= AR_VID_RING && AR_NES_HEAP + 27440 <= AR_VT && (!A8_LOG || AR_GB_RAM + (2 << 20) / 512 * 2 <= AR_WORK),
	"a 2 MB game's list below the ring, on its way below the menu's work area; the core's state (cvideo.h's CV_HEAP, 27,440) below the trace");
_Static_assert(AR_BANK3 == 68928 && AR_VT == 71792, "words in pinned loops (tests/engine_identity.py): bank 3's RAM and the trace stay put");
// the sled and USB from 0: USB's make_text_file's copy, the flash test's hashes and its bc_env_t, its words
// 16K-32K (flash_test.c); TinyUSB's .bss at 80K (memmap_custom.ld's .usb_bss, the number there, asserted against
// the arena's end there; zeroed before tud_init, main.c)
_Static_assert(AR_SLED + RESET_SLED_SIZE <= ARENA_SIZE && 32768 <= ARENA_SIZE, "the reset sled; USB's flash test");
#define AR_ASSERTS \
	_Static_assert(AR_MENU_END <= AR_BANK3 && AR_RD_INDEX % 4 == 0 && AR_RD_INDEX + 4 <= ARENA_SIZE, \
		"the menu: the list, its folders and the probe's log below K's RAM; the reader above them, its index in words"); \
	_Static_assert(AR_ATRS % 4 == 0 && sizeof(atx_t) % 4 == 0 && sizeof(cas_t) + sizeof(tape_log_t) <= ATR_MAX_DISKS * sizeof(atx_t) && AR_ATR_RUN + sizeof(atr_run_t) <= AR_BANK3 && sizeof(atr_prn_scan_t) <= AR_ATRS, \
		"the disks: drives, ATX, BASIC, ATR mode's own above the list, below bank 3's RAM; the print numbers over the list")

#endif
