/**
 * A console's game on the cart, core 0's side (session.h; the NES's nes_video.h, the Game Boy's and the 2600's
 * cvideo.h, the Master System's sms/sms.h): the menu's test for its file (is_game_file), OPEN_ITEM's open
 * (game_open), ACTIVATE's run (game_run), the cores' ends over session.h's field loop. The core on core 0, the video player's transport. A file of its own, out of atari_cart.c (Task
 * MOVE): GCC numbers a file's constant labels (.LCn) in the order it makes them, the numbers of emulate_atr400's six
 * order its spill slots (D2's report), and every NES edit there moved them (tests/engine_identity.py). From
 * atari_cart.c: the arena, the volume, errorBuf, the transport (the vid_* state, vid_session_open, video_core1,
 * vid_in_irq) and the two flags a session sets (vid_active, scan_keep); atari_cart.h has this file's three entries
 */
#include <string.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/sync.h"
#include "hardware/irq.h"
#include "hardware/structs/timer.h"
#include "hardware/structs/bus_ctrl.h"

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
#include "music.h"
#include "a5200/a5200.h"
#include "savekey.h"

// atari_cart.c's (vsim.c has its own of the vid_* set: no header has them). cart_ram is a word as defined (GCC aligns
// an ARM global array to 4, arena.h's places are words); an extern of chars alone, and the M0+ (no unaligned access)
// would get every word this file writes there by four byte stores
extern unsigned char cart_ram[] __attribute__((aligned(4)));
extern FATFS FatFs;
extern int doneFatFsInit;
extern char errorBuf[40];
extern uint8_t *vid_win[4], *vid_img;
extern vid_field_t *vid_ring;
extern volatile uint32_t vid_seq, vid_ready, vid_underruns;
extern volatile uint8_t vid_stop_req, vid_quit_req, vid_mstd;
extern int vid_cur;
extern volatile bool vid_active;
extern bool scan_keep;
extern bool right_slot_seen;	// a cartridge in an 800's right slot (its ROM at $8000-$9FFF, by S4): no 5200 game then, the one session that answers S4 (emulate_a52)
extern FILINFO fno;
int is_video_file(char *filename);
char *get_filename_ext(char *filename);
extern uint8_t *SRAM;		// InfoNES's: the NES cartridge's RAM, 8K at $6000
static uint8_t vid_in[RAW_REGS];	// the session's inputs, the record: a snapshot of vpad_irq.raw a frame (ns_frame)

#define ns_tone	((tone_t *)(void *)&cart_ram[AR_TONE])
#include "session.h"

_Static_assert(AR_NES_HEAP + CV_HEAP <= AR_NES_BOT && SMS_RAM == 16384 && AR_TONE % 4 == 0 && AR_TONE + sizeof(tone_t) <= AR_WORK,
	"a core's state below the bottoms, a Master System cartridge's RAM and the filters below the menu's work area (arena.h has only copies of the numbers)");

// The machines, in CV_*'s order: their files' extension (a seventh: the Game Boy's other); the biggest game, and what the menu says of a bigger one (the other refusals: nes_check, gb_open, vcs_open, sms_open)
static const char ext[7][4] = {"NES", "GB", "A26", "SMS", "A52", "A78", "GBC"};
static const struct { uint32_t max; const char *big; } mc[6] = {{NES_FILE_MAX, "NES: file too big for the cart"},
	{2 << 20, "GB: over 2 MB"}, {512 << 10, "A26: over 512K"}, {1 << 20, "SMS: over 1 MB"}, {40976, "5200: file too big"}, {(512 << 10) + 128, "7800: over 512K"}};
static uint8_t mach;	// the session's, CV_*

// a console's game, by its name alone: its machine + 1, else 0. A .BIN or .ROM is the Atari computer's, though most 2600 files are named so (nearly
// all their sizes are its cartridges' too): its type list has a line for them (bigcart.h's PICK_VCS)
int is_game_file(char *filename) {
	for (int i = 0; i < 7; i++)
		if (strcasecmp(get_filename_ext(filename), ext[i]) == 0)
			return i < 6 ? i + 1 : CV_GB + 1;
	return 0;
}

// ... a file of another name, by its bytes (v0.3.24): "NES", $1A, a Game Boy's logo at $104, its first eight, a .CAR of a 5200 type, a 7800's header, or a Master System's
// "TMR SEGA" at $7FF0 (a shorter file: nothing is read there, b stays as it was); at the file's start again after it
int game_magic(FIL *f)
{
	uint8_t b[8] = {0};
	UINT br;
	f_rewind(f);
	f_read(f, b, 8, &br);
	int m = !memcmp(b, "NES\x1A", 4) ? CV_NES + 1 : !memcmp(b, "CART\0\0", 7) && b[7] < 32 && 0x1900D0u >> b[7] & 1 ? CV_A52 + 1	// 4, 6, 7, 16, 19, 20
		: !memcmp(b + 1, "ATARI78", 7) ? CV_A78 + 1 : 0;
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
// a frame's end, every machine's
int nes_frame(uint8_t pad[2], int drawn) { return ns_frame(CV_NES, pad, drawn); }
int cv_frame(void) { return ns_frame(mach, NULL, 1); }

// A video: its stream and file in the arena, the first picture decoded, then from the start again. NULL, or the menu's message
#define vid_s	((vid_stream_t *)&cart_ram[AR_VID_STREAM])
static int vid_read(void *f, void *buf, uint32_t n) { UINT br; return f_read(f, buf, n, &br) == FR_OK ? (int)br : -1; }
static int vid_seek(void *f, uint32_t off) { return f_lseek(f, off) == FR_OK ? 0 : -1; }
static const char *vid_open(const char *path)
{
	FIL *f = (FIL *)&cart_ram[AR_VID_FIL];
	if (f_open(f, path, FA_READ) != FR_OK)
		return "Can't open file";
	memset(vid_s, 0, sizeof *vid_s);
	vid_s->read = vid_read, vid_s->seek = vid_seek, vid_s->ctx = f;
	int r = vid_stream_open(vid_s);
	r = r ? r : vid_stream_next(vid_s, cv.snd[0], 1);
	r = r == 1 ? vid_stream_open(vid_s) : r;
	return r == VID_OK ? NULL : r == VID_ERR_MAGIC ? "Not an A8V video" : r == VID_ERR_VERSION ? "A8V: a newer version" :
		r == VID_ERR_FORMAT ? "A8V: bad header or record" : "A8V: bad file";
}

// OPEN_ITEM on a .NES: the file checked (nes_check), the cart's own sector list and read check (bigcart_feed:
// FatFs's one-byte read a sector, FF_FS_TINY's fil.sect its place, 2 bytes a sector at cart_ram's start, the sums at
// the menu's setup, then the cart's passes at the cartridges' clock (214.3 MHz, the flash at 107.1) through the uncached window: "Flash check failed" and the
// rest are the cart's messages; its places, the list and bc_env_t, arena.h's assert), the list to the NES row's
// place, the feed forgotten (no read-ahead for it), the emulator's RAM code copied in (ov_load: .ov_hip, .ov_nes, at the
// menu's flash clock, before nes_start, the emulator's first code), the emulator reset on the list (nes_start: the
// program's and the graphics' views, both read in place), then the transport (vid_session_open) and the NES's part
// of it (ns_open: the bottoms, two slots a field, session.h). The file isn't written while a session runs (no
// flash write until core 1 is stopped), so the list holds. 0, or -1 with a message in msg (30 characters).
// A .SMS: the same way, places and player; for .ov_nes its core whole in RAM (.ov_sms), for nes_start sms_open, which refuses a file with only the
// list written; the cartridge's RAM behind the list.
// A .GB, .GBC, .A26: the same feed; its list at AR_GB_RAM while the windows are cleared, then in the fourth window's
// place (arena.h); the core whole in RAM (.ov_gb, .ov_vcs) before its open, which checks the file first and refuses it
// with nothing written: then no session. ns_open last: it clears cv, which a core's open doesn't write.
// A console's battery RAM: NAME.SAV over the core's fill (save_open), once all else is set up; path is the save's from there on.
// A tune: mus_open (music.c), its list and mu where the Game Boy's list and heap are, its core's memory to the arena's end. A video (vid_open): the same player.
// Another file's, so never inlined (as load_file, noinline): its FIL stays out of atari_cart_main's frame
int game_open(char *path, char *msg)
{
	const uintptr_t base = XIP_BASE + HW_FLASH_STORAGE_BASE;	// (the cached window: a core reads its program and graphics again and again)
	uint8_t hdr[16];
	FIL fil;
	UINT br;
	save_n = 0;			// (a game opened and never started has left its own)
	doneFatFsInit = 0;	// the menu's directory reads unmount the volume
	if (f_mount(&FatFs, "", 1) != FR_OK) {
		strcpy(msg, "Can't read flash memory");
		return -1;
	}
	doneFatFsInit = 1;
	set_load();
	if (path)
		mus_entry(path);		// (fno: its long name)
	bool vid = path && is_video_file(path);
	if (!path || vid || is_music_file(fno.fname)) {	// the menu's screen saver: a tune's session without one. A tune, a video: no feed, no read check; refused with nothing running yet, the arena gone
		mach = vid ? CV_VID : CV_MUS;
		vid_session_open(mplayer_img, mplayer_bin);
		const char *m = NULL;
		if (!vid)
			memset(&mu, 0, sizeof mu), mu.base = base, mu.rate = 15700;		// (a core sizes its memory by the rate: the higher one, till mus_main knows the machine's)
		if (vid)		// (the players over the picture's margin columns too, 0-1 and 77-79: a hue line's COLBK is a grey)
			memcpy(vid_img, (uint8_t[]){0, 20, 202, 226}, 4), m = vid_open(path);
		else if (path)
			strcpy(mu.path, path), m = mus_open();
		else
			mu.page = 3, mu.tick = (uint8_t)*msg;		// (the picture's chance comes in it)
		if (m) {
			strcpy(msg, m);
			return -1;
		}
		ns_open(NULL, mplayer_bin, 0);
		ns_pad[0].was = VPAD_MENU;		// (the player's controls and list: a trak-ball moves them)
		for (int i = 0; i < 3; i++)
			ns_bot[i] = vid_win[i];		// one view a picture (its list has all 192 lines)
		return 0;
	}
	if (f_open(&fil, path, FA_READ) != FR_OK) {
		strcpy(msg, "Can't open file");
		return -1;
	}
	mach = is_game_file(path);
	mach = mach ? mach : game_magic(&fil);
	mach = mach ? mach - 1 : CV_VCS;	// (another name and no header: the menu's pick)
	uint32_t size = f_size(&fil);
	const char *m = (mach == CV_A52 || mach == CV_A78) && right_slot_seen ? BIGCART_MSG_SLOT : size > mc[mach].max ? mc[mach].big : mach != CV_NES ? NULL : (f_read(&fil, hdr, 16, &br), nes_check(hdr, size));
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
	} else if (!m && mach == CV_A52) {		// a 5200 game: its own transport and memory, the arena from its start on
		ov_load(c52);
		ov_load(a52);
		m = a52_open((uint16_t *)(void *)cart_ram, base, size);
	} else if (!m && mach == CV_A78) {		// a 7800's: the same transport
		ov_load(c52);
		ov_load(a78);
		m = a78_open(&cart_ram[AR_CARD], (uint16_t *)(void *)cart_ram, base, size);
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
		m = mach == CV_GB ? gb_open(heap, ram, list, base, size) : vcs_open(heap, &cart_ram[AR_CARD], list, base, size);
		if (!m)
			ns_open(&cart_ram[AR_CV_BOT], bin, 3);
	}
	if (m) {
		strcpy(msg, m);
		return -1;
	}
	if (mach == CV_NES || mach == CV_GB || mach == CV_SMS)		// (the rest of the arena is another's in a 5200, 7800 game)
		memset(ns_tone, 0, sizeof *ns_tone), tone_set(ns_tone->f);
	// (a Master System game's header tells no battery: every one that writes its cartridge's RAM is saved)
	if (mach == CV_NES)
		save_open(path, fno.fname, SRAM, hdr[6] & 2 ? 8192 : 0);
	else if (mach == CV_GB)
		save_open(path, fno.fname, &cart_ram[AR_GB_RAM], gb_battery());
	else if (mach == CV_SMS)
		save_open(path, fno.fname, &cart_ram[AR_NES_END], SMS_RAM);
	else if (mach != CV_A52)	// the memory card, one for every game: a new one's bytes are all $FF
		memset(&cart_ram[AR_CARD], 0xFF, SKEY_SIZE), strcpy(path, "/"), save_open(path, "SAVEKEY", &cart_ram[AR_CARD], SKEY_SIZE);
	return 0;
}

// ACTIVATE after game_open: core 1 serves the player, core 0 runs the game's core until the session's QUIT.
// The flash stays at the menu's 62.5 MHz: at 125 (to v0.0.25; the chip is rated 108) it stopped
// answering minutes into a game on the user's 800, every read 0, and core 0 ran into a fault (the trace of
// 2026-12-23). An 8-byte cache miss is 28 flash clocks: ~0.22 us more each, ~1.2 ms a frame in Super Mario Bros 3
// (5,000 misses; INFERRED). In flash, as game_open. False: the game isn't saved (errorBuf: the menu's message)
bool game_run(void)
{
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC1_BITS;	// core 1 first
	vid_active = true;
	multicore_launch_core1(mach == CV_A52 || mach == CV_A78 ? a52_core1 : video_core1);
	irq_set_exclusive_handler(SIO_IRQ_PROC0, vid_in_irq);	// the inputs, core 1's pushes (after the launch's own use of the FIFO)
	irq_set_enabled(SIO_IRQ_PROC0, true);
	switch (mach) {			// (called by name: tests/stack_room.sh follows no pointer)
	case CV_NES: nes_main(); break;
	case CV_GB: gb_main(); break;
	case CV_VCS: vcs_main(); break;
	case CV_SMS: sms_main(); break;
	case CV_A52: a52_main(); vid_ready = vid_underruns = 0; break;	// (the Atari's own chips make its fields: nothing counts them)
	case CV_A78: a78_main(); vid_ready = vid_underruns = 0; break;
	case CV_MUS: case CV_VID:
		while (!vid_mstd && !vid_quit_req)		// the machine first: a field's lines, the pictures' hues
			__wfe();
		cv.mach = vid_mstd;
		if (mach == CV_MUS)
			mus_main();
		else
			vid_main(vid_s, vid_win[3]), cv.own = 0;		// (the fourth window's place is free. own: mus_end's sign)
		break;
	}
	irq_set_enabled(SIO_IRQ_PROC0, false);	// the FIFO the SDK's again
	irq_remove_handler(SIO_IRQ_PROC0, vid_in_irq);
	vid_active = false;
	multicore_reset_core1();
	bus_ctrl_hw->priority = 0;
	scan_keep = true;	// the menu that comes back: keep the sample point
	const char *no = save_close(), *set_no = set_save();	// (the 6502 waits in RAM, its screen off, for as long as this takes)
	no = no ? no : set_no;
	if (no)
		strcpy(errorBuf, no);
	return !no;
}
