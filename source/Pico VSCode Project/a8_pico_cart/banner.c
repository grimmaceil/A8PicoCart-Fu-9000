/**
 * The menu's banner (CART_CMD_BANNER: atari_cart.c calls it). Its own file,
 * so that atari_cart.c's bus loops compile as they did without it.
 *
 * banner.h, made by tools/mkbanner.py, has the banner as Atari RAM from
 * BANNER_ADDR: its art (ANTIC mode E), display list and the DLI's raster
 * kernel (source/Atari Boot ROM/banner.asm). The menu asks for it when it
 * starts, a chunk at a time ($D500 = the chunk: A8PicoCart.asm,
 * banner_load): $D501 its length (0: no more), $D502-$D503 its address less
 * 1 (the 6502 copies from the length down to 1), its bytes from $D504. The
 * version (A8_VERSION) is drawn into the art's bitmap as it goes out: lines
 * 0-4 from pixel BANNER_VER_X, in colour BANNER_VER_VALUE, with banner.h's
 * glyphs.
 */

#include <string.h>
#include "atari_cart.h"
#include "banner.h"

#define BANNER_CHUNK	216		// $D504-$D5DB: up to the handshake's bytes

void banner_chunk(unsigned char *d5)
{
	unsigned at = d5[0x00] * BANNER_CHUNK, n = at < BANNER_LEN ? BANNER_LEN - at : 0;
	if (n > BANNER_CHUNK)
		n = BANNER_CHUNK;
	d5[0x01] = n;
	d5[0x02] = (BANNER_ADDR + at - 1) & 0xFF;
	d5[0x03] = (BANNER_ADDR + at - 1) >> 8;
	memcpy(&d5[0x04], &banner_bin[at], n);
	for (unsigned y = 0; y < 5; y++) {
		unsigned x = BANNER_VER_X;
		for (const char *s = A8_VERSION; *s; s++) {
			const char *g = strchr(BANNER_GLYPHS, *s >= 'a' ? *s - 32 : *s);
			if (!g)
				continue;
			const unsigned char *f = banner_glyph[g - BANNER_GLYPHS];
			for (unsigned i = 0, o; i < f[0]; i++, x++)	// o: the pixel's byte in this chunk (before it: too big)
				if (f[1 + y] >> (f[0] - 1 - i) & 1 && x < BANNER_VER_X + BANNER_VER_W && (o = y * 40 + x / 4 - at) < n)
					d5[0x04 + o] |= BANNER_VER_VALUE << (6 - 2 * (x & 3));
			x++;
		}
	}
}
