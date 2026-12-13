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

#define ATARI_PHI2_PIN        22    // used on boot to check if we are plugged into an atari or usb

void atari_cart_power_on(void);	// first thing in main(): RD5 high, unless it was the reset button (see atari_cart.c)
bool atari_cart_button_reset(void);	// the last reset was the cart's reset button (the RUN pin)
void atari_cart_button_forget(void);	// after the button, before anything else: Remember is forgotten (see atari_cart.c)
void atari_cart_usb_mode(void);		// not on an Atari after all: RD4/RD5 let go
void cart_files_init(void);		// /BASIC-ROM, its README and /PRINTER, if missing: at a USB start and after a fresh format
// The cart's one system clock: 12 MHz * 125 = 1500 MHz (VCO) / 6 / 1 = 250 MHz,
// the core at the regulator's own 1.10 V: a bus cycle is 139.68 core cycles of
// 4 ns. clk_usb stays 48 MHz; the flash at clk_sys/4 = 62.5 MHz, big carts /2 =
// 125 MHz: the fastest this board's Boya flash read clean with D0-D7 switching
// (docs/measurements/2026-11-29-flash-M.txt: 133 and 140 MHz failed). Every
// cycle-counted time in the firmware is in these cycles
#define CART_CLK_VCO_MHZ	1500
#define CART_CLK_DIV1		6
#define CART_CLK_DIV2		1
void atari_cart_clock(void);	// ... set (atari_cart_main; USB 'F' for its test)
#ifndef A8_LOG
#define A8_LOG 1	// the logs written to the cart's flash: CMake's A8_LOG, on by default
#endif
#if A8_LOG
void timing_log(const char *map, const char *ram);	// timing_log.c: this menu start's line to /TIMING.TXT
#else
#define timing_log(map, ram) ((void)0)	// (A8_LOG=0: no /TIMING.TXT)
#endif
void banner_chunk(unsigned char *d5);	// banner.c: the menu's banner, chunk d5[0] (CART_CMD_BANNER)
void atari_cart_main();

#endif