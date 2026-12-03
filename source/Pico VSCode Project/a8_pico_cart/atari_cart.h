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
void cart_files_init(void);		// on USB: /BASIC-ROM, its README and /PRINTER, if missing
// The cart's one system clock: 12 MHz * 123 = 1476 MHz (VCO) / 5 / 1 = 295.2 MHz,
// the core at 1.20 V (the user, 2026-12-02: faster, about half of a 20% step
// first; 266.4 MHz at 1.15 V before). The nearest the crystal gives to 165
// times the Atari's 1.7897725 MHz (295.312 MHz): a bus cycle is 164.94 core
// cycles of 3.388 ns. clk_usb stays 48 MHz; the flash at clk_sys/4 = 73.8 MHz
// (big carts: /2 = 147.6 MHz). Every cycle-counted time in the firmware is in
// these cycles
#define CART_CLK_VCO_MHZ	1476
#define CART_CLK_DIV1		5
#define CART_CLK_DIV2		1
void atari_cart_clock(void);	// ... set (atari_cart_main; USB 'F' for its test)
void timing_log(const char *map, const char *ram);	// timing_log.c: this menu start's line to /TIMING.TXT
void atari_cart_main();

#endif