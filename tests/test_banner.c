// The menu's banner as the cart sends it (banner.c, CART_CMD_BANNER), with
// the version A8_VERSION as built (-DA8_VERSION=...): every chunk in turn
// from BANNER_ADDR up, its length and address as the menu's banner_load
// copies them (Y from the length down to 1, the address less 1), banner.h's
// bytes but the version's pixels, and length 0 after the last chunk. The
// version is drawn here again from banner.h's glyphs and compared pixel by
// pixel; the box must be black in banner.h, and nothing outside it may
// change. A version wider than the box (run_tests.sh builds this a second
// time with one) is cut at the box's end.
#include <stdio.h>
#include <string.h>
#include "atari_cart.h"
#include "banner.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static unsigned px(const unsigned char *bm, unsigned y, unsigned x)
{
	return bm[y * 40 + x / 4] >> (6 - 2 * (x & 3)) & 3;
}

int main(void)
{
	static unsigned char ram[0x10000], d5[256];
	unsigned n = 0, top = BANNER_ADDR;
	for (;; n++) {
		memset(d5, 0xEE, sizeof d5);
		d5[0] = n;
		banner_chunk(d5);
		unsigned len = d5[1], at = d5[2] | d5[3] << 8;
		if (!len)
			break;
		CHECK(at + 1 == top, "chunk %u at $%04X, want $%04X", n, at + 1, top);
		CHECK(len <= 216 && 4 + len <= 0xDC, "chunk %u: %u bytes, past the handshake's $D5DC", n, len);
		CHECK(d5[4 + len] == 0xEE, "chunk %u: a byte written after its end", n);
		for (unsigned y = len; y; y--)		// as banner_load: (tmp_ptr),y from $D503,y
			ram[(at + y) & 0xFFFF] = d5[3 + y];
		top += len;
		if (n > 255)
			break;
	}
	CHECK(top == BANNER_ADDR + BANNER_LEN, "%u chunks, up to $%04X, want $%04X", n, top, BANNER_ADDR + BANNER_LEN);
	const unsigned char *bm = &ram[BANNER_ADDR];
	// the version again: banner.h's glyphs, 1 pixel apart, from BANNER_VER_X, cut at the box's end
	static unsigned char want[5][160];
	unsigned x = BANNER_VER_X, chars = 0;
	for (const char *s = A8_VERSION; *s; s++) {
		const char *g = strchr(BANNER_GLYPHS, *s >= 'a' ? *s - 32 : *s);
		if (!g) {
			CHECK(0, "no glyph for the version's '%c'", *s);
			continue;
		}
		const unsigned char *f = banner_glyph[g - BANNER_GLYPHS];
		for (unsigned i = 0; i < f[0]; i++, x++)
			for (unsigned y = 0; y < 5; y++)
				if (f[1 + y] >> (f[0] - 1 - i) & 1 && x < BANNER_VER_X + BANNER_VER_W)
					want[y][x] = BANNER_VER_VALUE;
		x++;
		chars++;
	}
	unsigned set = 0;
	for (unsigned y = 0; y < 40; y++)
		for (unsigned i = 0; i < 160; i++) {
			bool box = y < 5 && i >= BANNER_VER_X && i < BANNER_VER_X + BANNER_VER_W;
			if (box) {
				CHECK(px(banner_bin, y, i) == 0, "the version's box isn't black in banner.h at line %u, pixel %u", y, i);
				CHECK(px(bm, y, i) == want[y][i], "the version: line %u, pixel %u is %u, want %u", y, i, px(bm, y, i), want[y][i]);
				set += want[y][i] != 0;
			} else
				CHECK(px(bm, y, i) == px(banner_bin, y, i), "line %u, pixel %u changed outside the version's box", y, i);
		}
	CHECK(!memcmp(&ram[BANNER_ADDR + 1600], &banner_bin[1600], BANNER_LEN - 1600), "the bytes after the bitmap changed");
	CHECK(chars && set, "nothing of the version \"%s\" drawn", A8_VERSION);
	printf("test_banner \"%s\": %s (%u chunks, %u bytes from $%04X, %u of the version's pixels)\n", A8_VERSION,
		fails ? "FAIL" : "PASS", n, BANNER_LEN, BANNER_ADDR, set);
	return fails != 0;
}
