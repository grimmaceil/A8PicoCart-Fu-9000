/**
 * The memory card's chip (savekey.h), Microchip's 24LC256 as its data sheet has it: I2C's slave at $A0/$A1. In flash: a game without one hardly comes here
 */
#include "savekey.h"

// A line's fall and rise come one by one. SDA changes while SCL is up: a start, or a stop. Else a bit counts as SCL rises, and as it falls the card may change its side:
// bit 8 is the "I have it" of whoever got the byte. n: 1 the chip's address, 2, 3 the byte's, high and low, 4 a byte to write, 5 a byte read.
// A write is in the memory at once (the chip's 5 ms of silence after a stop are for its own sake)
void skey_pins(skey_t *k, uint32_t v)
{
	uint32_t was = k->pin, up = v & 8, sda = v & k->out & 4;
	k->pin = v & 12;
	if (!k->m || set.nocard)
		k->n = 0, k->out = 0xFF;
	else if (up & was) {
		if ((was ^ v) & 4)
			k->n = !(v & 4), k->bit = 255, k->out = 0xFF;		// (the fall to come begins bit 0)
	} else if (up) {
		if (k->bit < 8)
			k->sh = k->sh * 2 | sda >> 2;
		else if (k->n == 5 && sda)		// (nobody took it: the last one)
			k->n = 0;
	} else if (was & 8 && k->n) {
		k->bit = k->bit == 8 ? 0 : k->bit + 1;
		k->out = 0xFF;
		if (k->bit < 8) {
			if (k->n == 5 && !(k->m[k->a] << k->bit & 128))
				k->out = 0xFB;
			return;
		}
		if (k->n == 5) {
			k->a = (k->a + 1) & (SKEY_SIZE - 1);
			return;
		}
		k->out = 0xFB;
		switch (k->n) {
		case 1:
			k->n = k->sh == 0xA0 ? 2 : k->sh == 0xA1 ? 5 : 0;
			if (!k->n)
				k->out = 0xFF;
			break;
		case 2: k->a = k->sh << 8 & (SKEY_SIZE - 1), k->n = 3; break;
		case 3: k->a |= k->sh, k->n = 4; break;
		case 4: k->m[k->a] = k->sh, k->a = (k->a & ~63) | ((k->a + 1) & 63);	// (a page's 64 bytes, round)
		}
	}
}
