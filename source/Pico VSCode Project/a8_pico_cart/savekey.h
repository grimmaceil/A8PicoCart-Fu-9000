/**
 * The memory card of a 2600 or 7800: a SaveKey (AtariVox has the same memory), a 24LC256 EEPROM on two lines of port 2, SWCHA's bits 2, SDA, and 3, SCL (savekey.c;
 * docs/superpowers/specs/2026-12-29-console-menu-design.md). One card for all games: 32K, /SAVEKEY.SAV
 */
#ifndef __SAVEKEY_H__
#define __SAVEKEY_H__

#include "save.h"

#define SKEY_SIZE	32768
typedef struct {		// (in the console's own state)
	uint8_t *m;			// the card's bytes; 0: none
	uint16_t a;			// the byte in hand
	uint8_t pin, n, bit, sh, out;	// the lines as last driven; what the byte on them is (0: nobody spoke to it); its bit; its bits; SWCHA & out is what the console reads
} skey_t;
void skey_pins(skey_t *k, uint32_t v);		// the console's side changed: v is SWCHA as it drives it, an input 1

#endif
