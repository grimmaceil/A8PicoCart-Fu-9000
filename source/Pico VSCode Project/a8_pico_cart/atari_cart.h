/**
 *    _   ___ ___ _       ___          _   
 *   /_\ ( _ ) _ (_)__ _ / __|__ _ _ _| |_ 
 *  / _ \/ _ \  _/ / _/_\ (__/ _` | '_|  _|
 * /_/ \_\___/_| |_\__\_/\___\__,_|_|  \__|
 *                                         
 * 
 * Atari 8-bit cartridge for Raspberry Pi Pico
 *
 * Robin Edwards 2023
 *
 * Needs to be a release NOT debug build for the cartridge emulation to work
 */

#ifndef __ATARI_CART_H__
#define __ATARI_CART_H__

#include <stdbool.h>
#include <stdint.h>

#define ATARI_PHI2_PIN        22    // used on boot to check if we are plugged into an atari or usb

void atari_cart_power_on(void);	// first thing in main(): RD5 high, unless it was the reset button (see atari_cart.c)
bool atari_cart_button_reset(void);	// the last reset was the cart's reset button (the RUN pin)
void atari_cart_button_forget(void);	// after the button, before anything else: Remember is forgotten (see atari_cart.c)
void atari_cart_usb_mode(void);		// not on an Atari after all: RD4/RD5 let go
void cart_files_init(void);		// /BASIC-ROM, its README and /PRINTER, if missing: at a USB start and after a fresh format
// The cart's one system clock: 12 MHz * 125 = 1500 MHz (VCO) / 6 / 1 = 250 MHz,
// the core at 1.15 V (atari_cart_clock): a bus cycle is 139.68 core cycles of
// 4 ns. clk_usb stays 48 MHz; the flash at clk_sys/4 = 62.5 MHz, big carts /2 =
// 125 MHz: the fastest this board's Boya flash read clean with D0-D7 switching
// (docs/measurements/2026-11-29-flash-M.txt: 133 and 140 MHz failed). Every
// cycle-counted time in the firmware is in these cycles
#define CART_CLK_VCO_MHZ	1500
#define CART_CLK_DIV1		6
#define CART_CLK_DIV2		1
void atari_cart_clock(void);	// ... set (atari_cart_main; USB 'F' for its test)
// RAM code by state (memmap_custom.ld, the RAM design §13): a set's copy in flash into its slot, one memcpy. Never
// while code of that slot runs on either core: setup, then the menu over it, at atari_cart_main's start; USB before
// tud_init (main.c: a USB boot runs no Atari state); a run state's set by the command that picks it (core 1 is reset
// at every command's start); never between bc_ssi and a loop (the copy reads flash). Past .bss, game_open's: hip, the
// line, sound and clock of HIP's picture (the NES's, the Master System's), alone in its slot; nes, gb, vcs, sms: a
// game's set (the rest of the NES's picture, sound and line set; the other three's cores), the slot after it
#define OV_SET(s)	extern uint8_t __slot_ov_##s[], __load_start_ov_##s[], __load_stop_ov_##s[]
OV_SET(setup); OV_SET(menu); OV_SET(usb); OV_SET(cart); OV_SET(feed); OV_SET(disks); OV_SET(video);
OV_SET(hip); OV_SET(nes); OV_SET(gb); OV_SET(vcs); OV_SET(sms);
#define ov_load(s)	memcpy(__slot_ov_##s, __load_start_ov_##s, (size_t)(__load_stop_ov_##s - __load_start_ov_##s))
#ifndef A8_LOG
#define A8_LOG 1	// the logs written to the cart's flash: CMake's A8_LOG, on by default
#endif
/*
 The video trace (A8_LOG; v0.3.6): what the 6502 did at the cart while a video played, for RESET
 in a video, which went black for good on the user's 800 and 800XL (a power cycle only) and not in
 the simulation. In cart_ram after the video's file (arena.h's AR_VT; atari_cart.c, vt), RAM that
 crt0 and the boot ROM leave alone, so the cart's button keeps it: vid_session_open sets magic and video_run's
 or game_run's end clears it, so only a reset in mid-video leaves it, and the next start (atari_cart_main, before
 cart_ram is cleared) writes it to /VIDTRACE.TXT (vtrace_dump, timing_log.c) and clears it.
 Core 1 (emulate_video) passes an access on once its cycle's work is done, in PHI2's low half
 (into the inter-core FIFO; core 0 keeps the ring: atari_cart.c, vt_irq): a $D5xx read only of
 the marker (a record's +7, every second line, as $D507 with the field played, vid_seq & 31, in
 A8-A12, and the byte: $A8 while a video plays, the sign-in page's $8A, 0 at the fade's end: a
 field is one entry), every $D5xx write but VID_REG_FIELD's (the next marker's entry shows the
 field): VID_REG_IMG, START, STOP, QUIT, the hand-back's (core 0 keeps nplayer's $D5E0-$D5E9
 apart: vt_irq, vpad.h's vpad_irq; the sticks a line); every window write, and window reads
 only at $BFF0-$BFFF (the OS's reads of the cart's header, an XL's checksum). Not every access:
 a field is ~2,000 (7 a line), which would push RESET out of the ring in a few ms; this way a
 field played is one entry and the ring holds ~1,000 (17-20 s). (v0.3.8: the 6502 runs from its
 RAM, so the window holds only ANTIC's reads and the player's start.) An access the same as
 the newest entry's is counted there (a field's lines, a poll):
   e[i][0]  the 1 MHz timer at its first access
   e[i][1]  bit 31 the window (else $D5xx), 30 a write, 22-29 the byte (the 6502's, or what the
            cart drove: a window write is driven as a read, as every engine does), 9-21 A0-A12,
            0-8 the repeats (511: and more)
 And the raw ring (v0.3.7; v0.3.6's trace on an 800XL ended mid-field with nothing after RESET:
 the XL died before it read the cart): every bus cycle core 1 sees, the 6502's and ANTIC's, the
 cart's or not, the last RAW_N, as GPIO_IN's word: A0-A12, D0-D7 (a cycle not the cart's: as it
 was just before PHI2 fell, CAPTURE_WRITE's sample; the cart's read: the byte it drove), CCTL
 bit 21, PHI2 22 (1), R/W 23, S4 24, S5 25 (low: selected), RD4/RD5 26-27. The newest is followed
 by RAW_MARK (a GPIO word has bits 30-31 clear); seen: the timer at each turn of the ring, so the
 dump can say how long the bus ran after the newest event. RAW_N 2,048 (1.1 ms), not 4,096: the
 NES's places lie after the trace (arena.h), so its every byte is a byte of the arena's size
*/
#define VT_N		1024		// entries, a power of 2
#define VT_MAGIC	0x56545243u	// 'VTRC'
#define RAW_N		2048		// bus cycles, a power of 2
#define RAW_MARK	0xD0000000u	// after the newest (SIO's address: the bus loop has it in a register)
typedef struct {
	uint32_t magic, head;		// the newest entry is e[head % VT_N] (e[0] is none until the ring wraps)
	uint32_t bus;				// video_open: ras_mode << 31 | ras_sample_delay
	uint32_t seq, mstd;			// core 1: vid_seq at each VID_REG_FIELD, vid_mstd at each VID_REG_START
	uint32_t ready, underruns, t;	// core 0, each field it makes: vid_ready, vid_underruns, the timer
	uint32_t seen;				// core 1: the timer at each turn of raw
	uint32_t e[VT_N][2];
	uint32_t raw[RAW_N + 1];	// core 1: every bus cycle, the newest followed by RAW_MARK (raw[RAW_N]: past the last)
	uint32_t fault;				// hardfault_report's, in a session: 0 none, else the core + 1, then ...
	uint32_t reg[13];			// r4-r7; the frame: r0-r3, r12, lr, pc, psr; its address (the sp before it, less 32)
	uint32_t nbad, bad[8][3];	// firmware words the flash cache held otherwise than a fresh read: how many, the first 8 (address, cache, flash)
} vtrace_t;
// A tape's session in numbers (A8_LOG), for a tape that doesn't start on the real machine: in cart_ram after the tape
// (arena.h's AR_TAPE_LOG), which the cart's button keeps; the next start (atari_cart_main) adds a line to /TAPE.TXT.
// asked over nrec + 1: the program's own reads came to the cart; 0: the 6502 never asked
#define TAPE_MAGIC	0x54415045u	// 'EPAT'
typedef struct {
	uint32_t magic;
	uint16_t asked, served, records;	// requests; the records read, of the file's
	uint8_t nrec, status, dcb[12];		// part 1's (0: 256); the last request's status, and $0300-$030B at it
} tape_log_t;
#if A8_LOG
void timing_log(const char *map, const char *ram);	// timing_log.c: this menu start's line to /TIMING.TXT
void vtrace_dump(vtrace_t *t);	// ... and the video trace to /VIDTRACE.TXT
void tape_dump(const tape_log_t *t);	// ... and a tape's numbers to /TAPE.TXT
#else
#define timing_log(map, ram) ((void)0)	// (A8_LOG=0: no /TIMING.TXT)
#define vtrace_dump(t) ((void)0)		// (nor a video trace)
#define tape_dump(t) ((void)0)		// (nor a tape's numbers)
#endif
void banner_chunk(unsigned char *d5);	// banner.c: the menu's banner, chunk d5[0] (CART_CMD_BANNER)
int is_game_file(char *filename);			// session.c: a console's game, by its name (the menu's list, OPEN_ITEM)
int game_open(const char *path, char *msg);	// ... OPEN_ITEM on it: 0, or -1 with the menu's message in msg
void game_run(void);						// ... ACTIVATE after it: the session, back at its QUIT
void cmd_watch(int cmd);					// atari_cart.c: the command watchdog on (CMD_WATCHDOG_MS, then "Pico stalled")
void vid_session_open(const uint8_t *img, const uint8_t *bin);	// atari_cart.c, a session's transport (video_open, game_open):
void video_core1(void);						// its open's tail, core 1's loop (emulate_video), the trace's core 0 half (A8_LOG)
void vt_irq(void);
void atari_cart_main();

#endif