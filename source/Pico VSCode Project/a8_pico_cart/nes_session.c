/**
 * A NES session on the cart, core 0's side (nes_video.h, nes_session.h): the menu's test for a NES file
 * (is_nes_file), OPEN_ITEM's open (nes_open), ACTIVATE's run (nes_run), the emulator's ends over nes_session.h's
 * field loop. The emulator on core 0, the video player's transport. A file of its own, out of atari_cart.c (Task
 * MOVE): GCC numbers a file's constant labels (.LCn) in the order it makes them, the numbers of emulate_atr400's six
 * order its spill slots (D2's report), and every NES edit there moved them (tests/engine_identity.py). From
 * atari_cart.c: the arena, the volume, errorBuf, the transport (the vid_* state, vid_session_open, video_core1,
 * vt_irq) and the two flags a session sets (vid_active, scan_keep); atari_cart.h has this file's three entries
 */
#include <string.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/sync.h"
#include "hardware/irq.h"
#include "hardware/structs/timer.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/xip_ctrl.h"

#include "atari_cart.h"
#include "ff.h"
#include "flash_fs.h"
#include "bigcart.h"
#include "bank3.h"
#include "reset_sled.h"
#include "video.h"
#include "nes_video.h"
#include "arena.h"
#include "vpad.h"

// atari_cart.c's (vsim.c has its own of the vid_* set: no header has them). cart_ram is a word as defined (GCC aligns
// an ARM global array to 4, arena.h's places are words); an extern of chars alone, and the M0+ (no unaligned access)
// would get every word of the trace this file writes (ready, underruns, t, magic) by four byte stores
extern unsigned char cart_ram[] __attribute__((aligned(4)));
extern FATFS FatFs;
extern int doneFatFsInit;
extern char errorBuf[40];
extern uint8_t *vid_win[4];
extern vid_field_t *vid_ring;
extern volatile uint32_t vid_seq, vid_ready, vid_underruns;
extern volatile uint8_t vid_stop_req, vid_quit_req, vid_mstd;
extern int vid_cur;
extern volatile bool vid_active;
extern bool scan_keep;
char *get_filename_ext(char *filename);
#define vt	((vtrace_t *)(void *)&cart_ram[AR_VT])	// the video trace (atari_cart.h), atari_cart.c's name for it
static uint8_t vid_in[RAW_REGS];	// the session's inputs, the record: a snapshot of vpad_irq.raw a frame (ns_frame)

#include "nes_session.h"

// a NES game: the iNES cartridge file, .NES and nothing else (nes_open wants its NES\x1A too); an Atari file
// is never one, whatever its bytes
int is_nes_file(char *filename) {
	return strcasecmp(get_filename_ext(filename), "NES") == 0;
}

// the emulator's ends (nes_video.h): its RAM from AR_NES_HEAP on (arena.h: the session's places), never freed
// (nes_open sets nes_heap); the rest nes_session.h's. The three a line calls in the picture, sound and line set
// (NES_RAM: RAM in a session), as their callers
static uint8_t *nes_heap;
void *nes_alloc(unsigned n) { void *p = nes_heap; nes_heap += n; return p; }
void NES_RAM(nes_line)(int y, const uint16_t *px) { ns_line(y, px); }
void NES_RAM(nes_sound)(int raw) { ns_sound(raw); }
void NES_RAM(nes_mark)(int part) { ns_mark(part); }
int nes_frame(uint8_t pad[2], int drawn)
{
	int r = ns_frame(pad, drawn);
	if (A8_LOG)		// core 0's side of the trace, as video_run's loop: a RESET's /VIDTRACE.TXT tells a stuck emulator from a stuck transport
		vt->ready = ns_n, vt->underruns = ns_reps(), vt->t = timer_hw->timerawl;
	return r;
}

// OPEN_ITEM on a .NES: the file checked (nes_check), the cart's own sector list and read check (bigcart_feed:
// FatFs's one-byte read a sector, FF_FS_TINY's fil.sect its place, 2 bytes a sector at cart_ram's start, the sums at
// the menu's setup, then the cart's passes at 125 MHz through the uncached window: "Flash check failed" and the
// rest are the cart's messages; its places, the list and bc_env_t, arena.h's assert), the list to the NES row's
// place, the feed forgotten (no read-ahead for it), the emulator's RAM code copied in (ov_load(nes): .nes_ram, at the
// menu's flash clock, before nes_start, the emulator's first code), the emulator reset on the list (nes_start: the
// program's and the graphics' views, both read in place), then the transport (vid_session_open) and the NES's part
// of it (ns_open: the bottoms, two slots a field, nes_session.h). The file isn't written while a session runs (no
// flash write until core 1 is stopped), so the list holds. 0, or -1 with a message in msg (31 characters). Another
// file's, so never inlined (as load_file, noinline): its FIL stays out of atari_cart_main's frame
int nes_open(const char *path, char *msg)
{
	uint16_t *list = (uint16_t *)(void *)&cart_ram[AR_NES_SEC];
	uint8_t hdr[16];
	FIL fil;
	UINT br;
	if (!A8_LOG) {		// the inputs come through the trace (nes_session.h): without it, a game nobody can control
		strcpy(msg, "NES needs a build with logs");
		return -1;
	}
	doneFatFsInit = 0;	// the menu's directory reads unmount the volume
	if (f_mount(&FatFs, "", 1) != FR_OK) {
		strcpy(msg, "Can't read flash memory");
		return -1;
	}
	doneFatFsInit = 1;
	if (f_open(&fil, path, FA_READ) != FR_OK) {
		strcpy(msg, "Can't open file");
		return -1;
	}
	const char *m = f_size(&fil) > NES_FILE_MAX ? "NES: file too big for the cart"
		: (f_read(&fil, hdr, 16, &br), nes_check(hdr, f_size(&fil)));
	if (!m && !bigcart_feed(&fil))
		m = errorBuf;		// (the arena's last 40 bytes: nothing below writes there before the copy to msg)
	bigcart_forget();
	f_close(&fil);
	if (!m) {
		memcpy(list, cart_ram, NES_SECTORS * 2);	// (before the windows go over it)
		nes_heap = &cart_ram[AR_NES_HEAP];
		ov_load(nes);		// the picture, sound and line set (nes_video.h's NES_RAM) into RAM before the emulator runs any of it
		if (nes_start(hdr, list, XIP_BASE + HW_FLASH_STORAGE_BASE))	// (the cached window: the emulator reads its program
			m = "NES: mapper not supported";							// and graphics again and again)
	}
	if (m) {
		strcpy(msg, m);
		return -1;
	}
	vid_session_open(nplayer_img, nplayer_bin);		// the NES player (nplayer.asm: HIP's registers, the inputs, no key stop, the split)
	ns_open(&cart_ram[AR_NES_BOT]);
	return 0;
}

// ACTIVATE after nes_open: the flash at 125 MHz (bigcart.h's divider: the emulator reads its code and the
// game's program from flash all the time), core 1 serves the player, core 0 runs the emulator until the
// session's QUIT; then the menu's setup again, and /NESTIME.TXT. Nothing may read flash while the SSI changes,
// and core 1 enters its RAM loop through the SDK's flash trampoline: the clock changes while core 1 is still
// in reset, with interrupts off (bigcart.c's bc8_preflight's way). In flash, as nes_open
void nes_run(void)
{
	bc_env_t *env = (bc_env_t *)(void *)&cart_ram[AR_NES_ENV];
	bc_env_init(env);
	uint32_t irq = save_and_disable_interrupts();
	bc_ssi(BIGCART_FLASH_DIV, BIGCART_RX_DELAY);
	restore_interrupts(irq);
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC1_BITS;	// core 1 first
	vid_active = true;
	multicore_launch_core1(video_core1);
	if (A8_LOG) {		// the trace: core 1's pushes (after the launch's own use of the FIFO)
		irq_set_exclusive_handler(SIO_IRQ_PROC0, vt_irq);
		irq_set_enabled(SIO_IRQ_PROC0, true);
	}
	nes_main();
	if (A8_LOG) {		// the normal end: no trace for the next start, the FIFO the SDK's again
		irq_set_enabled(SIO_IRQ_PROC0, false);
		irq_remove_handler(SIO_IRQ_PROC0, vt_irq);
		vt->magic = 0;
	}
	vid_active = false;
	multicore_reset_core1();
	cmd_watch(0xFF);	// ACTIVATE's (CART_CMD_ACTIVATE_CART), off at the loop's top after /NESTIME.TXT (cmd_done): a bc_leave
						// that can't read flash again waits for it, a reboot and "Pico stalled", not a black screen for ever
	irq = save_and_disable_interrupts();
	bc_leave(env);		// the menu's 62.5 MHz, and its read check
	restore_interrupts(irq);
	bus_ctrl_hw->priority = 0;
	scan_keep = true;	// the menu that comes back: keep the sample point
	if (A8_LOG) {		// on nes_open's volume; the text in cart_ram, free now (the 6502 waits in RAM, polling once a field)
		FIL f;
		UINT n;
		char *t = (char *)cart_ram;
		f_open(&f, "/NESTIME.TXT", FA_WRITE | FA_CREATE_ALWAYS);	// (if it fails f_write and f_close do nothing)
		f_write(&f, t, nes_time_text(&ns_time, vid_ready, vid_underruns, t, NES_TIME_TEXT), &n);	// (ns_frame's ns_n, ns_reps() at QUIT)
		f_close(&f);
	}
}
