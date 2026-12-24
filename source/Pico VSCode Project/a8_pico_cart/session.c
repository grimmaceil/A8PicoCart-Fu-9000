/**
 * A console's game on the cart, core 0's side (session.h; the NES's nes_video.h, the Game Boy's and the 2600's
 * cvideo.h, the Master System's sms/sms.h): the menu's test for its file (is_game_file), OPEN_ITEM's open
 * (game_open), ACTIVATE's run (game_run), the cores' ends over session.h's field loop. The core on core 0, the video player's transport. A file of its own, out of atari_cart.c (Task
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
#include "cvideo.h"
#include "cplayer.h"
#include "arena.h"
#include "vpad.h"
#include "sms/sms.h"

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

#include "session.h"

_Static_assert(AR_NES_HEAP + CV_HEAP <= AR_VT && SMS_RAM == 16384,
	"a core's state below the trace, a Master System cartridge's RAM below the menu's work area (arena.h has only copies of the numbers)");

// The machines, in CV_*'s order: their files' extension (a fifth: the Game Boy's other), in the time file their name;
// that file; the biggest game, and what the menu says of a bigger one (the other refusals: nes_check, gb_open, vcs_open, sms_open)
static const char ext[5][4] = {"NES", "GB", "A26", "SMS", "GBC"};
static const struct { const char *time; uint32_t max; const char *big; } mc[4] = {{"/NESTIME.TXT", NES_FILE_MAX, "NES: file too big for the cart"},
	{"/GBTIME.TXT", 2 << 20, "GB: over 2 MB"}, {"/A26TIME.TXT", 512 << 10, "A26: over 512K"}, {"/SMSTIME.TXT", 1 << 20, "SMS: over 1 MB"}};
static uint8_t mach;	// the session's, CV_*

// a console's game, by its name alone: its machine + 1, else 0. A .BIN or .ROM is the Atari computer's, though most 2600 files are named so (nearly
// all their sizes are its cartridges' too): its type list has a line for them (bigcart.h's PICK_VCS)
int is_game_file(char *filename) {
	for (int i = 0; i < 5; i++)
		if (strcasecmp(get_filename_ext(filename), ext[i]) == 0)
			return i < 4 ? i + 1 : CV_GB + 1;
	return 0;
}

// ... a file of another name, by its bytes (v0.3.24): "NES", $1A, a Game Boy's logo at $104, its first eight, or a Master System's
// "TMR SEGA" at $7FF0 (a shorter file: nothing is read there, b stays as it was); at the file's start again after it
int game_magic(FIL *f)
{
	uint8_t b[8] = {0};
	UINT br;
	f_rewind(f);
	f_read(f, b, 4, &br);
	int m = !memcmp(b, "NES\x1A", 4) ? CV_NES + 1 : 0;
	f_lseek(f, 0x104);
	f_read(f, b, 8, &br);
	m = m ? m : !memcmp(b, "\xCE\xED\x66\x66\xCC\x0D\x00\x0B", 8) ? CV_GB + 1 : 0;
	f_lseek(f, 0x7FF0);
	f_read(f, b, 8, &br);
	f_rewind(f);
	return m ? m : !memcmp(b, "TMR SEGA", 8) ? CV_SMS + 1 : 0;
}

// the emulator's ends (nes_video.h): its RAM from AR_NES_HEAP on (arena.h: the session's places), never freed
// (game_open sets nes_heap); the rest session.h's. The four a line calls in the picture, sound and line set
// (NES_RAM: RAM in a session), as their callers. The Master System's core calls the same (.ov_hip, memmap_custom.ld): to the field loop it is a NES
static uint8_t *nes_heap;
void *nes_alloc(unsigned n) { void *p = nes_heap; nes_heap += n; return p; }
void NES_RAM(nes_line)(int y, const uint16_t *px) { ns_line(y, px, nes_pack); }
void NES_RAM(nes_line2)(int y, const uint16_t *px) { ns_line(y, px, nes_pack2); }
void NES_RAM(nes_sound)(int raw) { ns_sound(raw); }
void NES_RAM(nes_mark)(int part) { ns_mark(part); }
// a frame's end, every machine's
static int frame(int m, uint8_t pad[2], int drawn)
{
	int r = ns_frame(m, pad, drawn);
	if (A8_LOG)		// core 0's side of the trace, as video_run's loop: a RESET's /VIDTRACE.TXT tells a stuck emulator from a stuck transport
		vt->ready = ns_n, vt->underruns = ns_reps(), vt->t = timer_hw->timerawl;
	return r;
}
int nes_frame(uint8_t pad[2], int drawn) { return frame(CV_NES, pad, drawn); }
int cv_frame(void) { return frame(mach, NULL, 1); }

// OPEN_ITEM on a .NES: the file checked (nes_check), the cart's own sector list and read check (bigcart_feed:
// FatFs's one-byte read a sector, FF_FS_TINY's fil.sect its place, 2 bytes a sector at cart_ram's start, the sums at
// the menu's setup, then the cart's passes at 125 MHz through the uncached window: "Flash check failed" and the
// rest are the cart's messages; its places, the list and bc_env_t, arena.h's assert), the list to the NES row's
// place, the feed forgotten (no read-ahead for it), the emulator's RAM code copied in (ov_load: .ov_hip, .ov_nes, at the
// menu's flash clock, before nes_start, the emulator's first code), the emulator reset on the list (nes_start: the
// program's and the graphics' views, both read in place), then the transport (vid_session_open) and the NES's part
// of it (ns_open: the bottoms, two slots a field, session.h). The file isn't written while a session runs (no
// flash write until core 1 is stopped), so the list holds. 0, or -1 with a message in msg (31 characters).
// A .SMS: the same way, places and player; for .ov_nes its core whole in RAM (.ov_sms), for nes_start sms_open, which refuses a file with only the
// list written; the cartridge's RAM behind the list.
// A .GB, .GBC, .A26: the same feed; its list at AR_GB_RAM while the windows are cleared, then in the fourth window's
// place (arena.h); the core whole in RAM (.ov_gb, .ov_vcs) before its open, which checks the file first and refuses it
// with nothing written: then no session, so no trace. The menu's work area (errorBuf's message; path is on the
// menu's stack) lies under the Game Boy cartridge's RAM: done with before gb_open. ns_open last: it clears cv, which a core's open doesn't write.
// Another file's, so never inlined (as load_file, noinline): its FIL stays out of atari_cart_main's frame
int game_open(const char *path, char *msg)
{
	const uintptr_t base = XIP_BASE + HW_FLASH_STORAGE_BASE;	// (the cached window: a core reads its program and graphics again and again)
	uint8_t hdr[16];
	FIL fil;
	UINT br;
	if (!A8_LOG) {		// the inputs come through the trace (session.h): without it, a game nobody can control
		strcpy(msg, "Games need a build with logs");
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
	mach = is_game_file((char *)path);
	mach = mach ? mach : game_magic(&fil);
	mach = mach ? mach - 1 : CV_VCS;	// (another name and no header: the menu's pick)
	uint32_t size = f_size(&fil);
	const char *m = size > mc[mach].max ? mc[mach].big : mach != CV_NES ? NULL : (f_read(&fil, hdr, 16, &br), nes_check(hdr, size));
	if (!m && !bigcart_feed(&fil))
		m = errorBuf;		// (the arena's last 40 bytes: nothing below writes there before the copy to msg)
	bigcart_forget();
	f_close(&fil);
	uint8_t *heap = &cart_ram[AR_NES_HEAP];
	if (!m && (mach == CV_NES || mach == CV_SMS)) {
		uint16_t *list = (uint16_t *)(void *)&cart_ram[AR_NES_SEC];
		memcpy(list, cart_ram, NES_SECTORS * 2);	// (before the windows go over it)
		ov_load(hip);		// the picture, sound and line set (nes_video.h's NES_RAM) into RAM before the emulator runs any of it
		if (mach == CV_SMS) {
			ov_load(sms);
			m = sms_open(heap, &cart_ram[AR_NES_END], list, base, size);
		} else {
			nes_heap = heap;
			ov_load(nes);
			if (nes_start(hdr, list, base))
				m = "NES: mapper not supported";
		}
		if (!m) {
			vid_session_open(nplayer_img, nplayer_bin);		// the NES player (nplayer.asm: HIP's registers, the inputs, no key stop, the split)
			ns_open(&cart_ram[AR_NES_BOT], nplayer_bin, 4);
		}
	} else if (!m) {
		uint16_t *list = (uint16_t *)(void *)&cart_ram[AR_CV_SEC];
		uint8_t *ram = &cart_ram[AR_GB_RAM];
		const uint8_t *bin = mach == CV_GB ? gplayer_bin : aplayer_bin;
		memcpy(ram, cart_ram, VID_WIN_SIZE);		// (the list whole, a 2 MB game's)
		if (mach == CV_GB)
			ov_load(gb);
		else
			ov_load(vcs);
		vid_session_open(mach == CV_GB ? gplayer_img : aplayer_img, bin);	// the colour player (cplayer.asm)
		memcpy(list, ram, VID_WIN_SIZE);
		m = mach == CV_GB ? gb_open(heap, ram, list, base, size) : vcs_open(heap, list, base, size);
		if (m)
			vt->magic = 0;
		else
			ns_open(&cart_ram[AR_CV_BOT], bin, 3);
	}
	if (m)
		strcpy(msg, m);
	return m ? -1 : 0;
}

// ACTIVATE after game_open: core 1 serves the player, core 0 runs the game's core until the session's QUIT; then
// /NESTIME.TXT, /GBTIME.TXT, /A26TIME.TXT or /SMSTIME.TXT. The flash stays at the menu's 62.5 MHz: at 125 (to v0.0.25; the chip is rated 108) it stopped
// answering minutes into a game on the user's 800, every read 0, and core 0 ran into a fault (/VIDTRACE.TXT,
// 2026-12-23). An 8-byte cache miss is 28 flash clocks: ~0.22 us more each, ~1.2 ms a frame in Super Mario Bros 3
// (5,000 misses; INFERRED). In flash, as game_open
void game_run(void)
{
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC1_BITS;	// core 1 first
	vid_active = true;
	multicore_launch_core1(video_core1);
	if (A8_LOG) {		// the trace: core 1's pushes (after the launch's own use of the FIFO)
		irq_set_exclusive_handler(SIO_IRQ_PROC0, vt_irq);
		irq_set_enabled(SIO_IRQ_PROC0, true);
	}
	switch (mach) {			// (called by name: tests/stack_room.sh follows no pointer)
	case CV_NES: nes_main(); break;
	case CV_GB: gb_main(); break;
	case CV_VCS: vcs_main(); break;
	case CV_SMS: sms_main(); break;
	}
	if (A8_LOG) {		// the normal end: no trace for the next start, the FIFO the SDK's again
		irq_set_enabled(SIO_IRQ_PROC0, false);
		irq_remove_handler(SIO_IRQ_PROC0, vt_irq);
		vt->magic = 0;
	}
	vid_active = false;
	multicore_reset_core1();
	bus_ctrl_hw->priority = 0;
	scan_keep = true;	// the menu that comes back: keep the sample point
	if (A8_LOG) {		// on game_open's volume; the text in cart_ram, free now (the 6502 waits in RAM, polling once a field)
		FIL f;
		UINT n;
		char *t = (char *)cart_ram;
		f_open(&f, mc[mach].time, FA_WRITE | FA_CREATE_ALWAYS);	// (if it fails f_write and f_close do nothing)
		f_write(&f, t, nes_time_text(ext[mach], &ns_time, vid_ready, vid_underruns, t, NES_TIME_TEXT), &n);	// (ns_frame's ns_n, ns_reps() at QUIT)
		f_close(&f);
	}
}
