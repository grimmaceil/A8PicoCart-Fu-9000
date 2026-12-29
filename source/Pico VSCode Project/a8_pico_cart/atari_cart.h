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
// The cart's system clock: 12 MHz * 125 = 1500 MHz (VCO) / 6 / 1 = 250 MHz,
// the core at 1.15 V (atari_cart_clock): a bus cycle is 139.68 core cycles of
// 4 ns. clk_usb stays 48 MHz; the flash at clk_sys/4 = 62.5 MHz. A cartridge
// while it runs, and every read check (its own, an XEX's, a console game's: bigcart.c's bc_check), have the VCO / 7 = 214.3 MHz
// and the flash at clk_sys/2 = 107.1 MHz, rated 108 (bigcart.c's bc_clk; at
// 125 the flash loses reads: docs/measurements/2026-12-24-margin.txt). Every
// other cycle-counted time in the firmware is in cycles of 250 MHz (a
// cartridge's: bigcart.h's BC_CYC)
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
OV_SET(hip); OV_SET(c52); OV_SET(a52); OV_SET(a78); OV_SET(nes); OV_SET(gb); OV_SET(vcs); OV_SET(sms); OV_SET(trk); OV_SET(mos); OV_SET(vgm); OV_SET(ay); OV_SET(gbs); OV_SET(spc); OV_SET(mp3);
#define ov_load(s)	memcpy(__slot_ov_##s, __load_start_ov_##s, (size_t)(__load_stop_ov_##s - __load_start_ov_##s))
void banner_chunk(unsigned char *d5);	// banner.c: the menu's banner, chunk d5[0] (CART_CMD_BANNER)
int is_game_file(char *filename);			// session.c: a console's game, by its name (the menu's list, OPEN_ITEM)
int is_valid_file(char *name), is_text_file(char *name);		// by the name: shown in the menu; a text
int mus_end(char *dir, char *alt, char *show);		// list.c: after a session
#define MUS_LIST	9	// a playlist (.M3U)
int lst_add(char *path);		// list.c: /PLAYLIST.M3U with path (its 8.3 name; cut to its folder) as its last line, or (NULL) without its last; its entries then
int is_music_file(const char *name);		// music.c: a tune, by its long name or as the menu shows it: its core's number, from 1
int game_open(char *path, char *msg);	// ... OPEN_ITEM on it: 0, or -1 with the menu's message in msg
bool game_run(void);						// ... ACTIVATE after it: the session, back at its QUIT; false: not saved, errorBuf says why
void cmd_watch(int cmd);					// atari_cart.c: the command watchdog on (CMD_WATCHDOG_MS, then "Pico stalled")
void vid_session_open(const uint8_t *img, const uint8_t *bin);	// atari_cart.c, a session's transport (video_open, game_open):
void video_core1(void);						// its open's tail, core 1's loop (emulate_video), its writes' core 0 half
void vid_in_irq(void);
void a52_core1(void);						// ... core 1's loop for a 5200's or a 7800's game (emulate_a52)
void atari_cart_main();

#endif