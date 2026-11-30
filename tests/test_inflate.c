// Host tests of inflate.c, the video player's raw deflate decoder: zlib's own
// streams (tests/video/mkinflate.py) decode to their bytes, every stream cut
// short says so, a buffer one byte short is never written past, and streams
// made bit by bit here: the farthest distance (32,768), and the invalid
// things zlib never makes (a distance before the start, length and distance
// symbols that don't exist, block type 3, a stored block's damaged length,
// a bad code length code).
//   test_inflate CASES.bin
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "inflate.h"

static int failures, cases;
static inflate_work_t work;		// shared, as the firmware keeps one

#define CHECK(c, ...) do { cases++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t out[200000];

// inflate src into out with cap bytes room; out[cap] is a guard that must survive
static int run(const uint8_t *src, size_t n, size_t cap, size_t *got, inflate_work_t *w)
{
	out[cap] = 0xA5;
	int r = inflate_raw(src, n, out, cap, got, w);
	if (out[cap] != 0xA5)
		r = 99;		// written past the buffer
	return r;
}

static uint8_t *slurp(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); exit(2); }
	fseek(f, 0, SEEK_END);
	*n = (size_t)ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(*n);
	if (fread(b, 1, *n, f) != *n) { perror(path); exit(2); }
	fclose(f);
	return b;
}

static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void zlib_cases(const char *path)
{
	size_t len;
	uint8_t *d = slurp(path, &len), *p = d + 4;
	uint32_t count = u32(d);
	CHECK(count > 50, "%u zlib cases", count);
	for (uint32_t c = 0; c < count; c++) {
		char name[64];
		memcpy(name, p + 1, p[0]);
		name[p[0]] = 0;
		p += 1 + p[0];
		uint32_t rn = u32(p);
		const uint8_t *raw = p + 4;
		p += 4 + rn;
		uint32_t zn = u32(p);
		const uint8_t *z = p + 4;
		p += 4 + zn;
		size_t got;
		// whole: the bytes, with the shared tables and with new ones
		int r = run(z, zn, rn, &got, &work);
		CHECK(r == INFLATE_OK && got == rn && memcmp(out, raw, rn) == 0,
			"%s: %d, %zu bytes of %u%s", name, r, got, rn, r == 0 && got == rn ? ", wrong bytes" : "");
		inflate_work_t fresh = { 0 };
		r = run(z, zn, rn, &got, &fresh);
		CHECK(r == INFLATE_OK && got == rn && memcmp(out, raw, rn) == 0, "%s (new tables): %d", name, r);
		// cut short: every length under 600 bytes, then 300 of them and the last 30
		for (uint32_t k = 0; k < zn; k++) {
			if (k >= 600 && k < zn - 30 && k % (zn / 300 + 1))
				continue;
			r = run(z, k, rn, &got, &work);
			CHECK(r == INFLATE_ERR_INPUT, "%s cut to %u of %u bytes: %d, not INFLATE_ERR_INPUT", name, k, zn, r);
		}
		// a byte too little room: refused, nothing written past it
		if (rn) {
			r = run(z, zn, rn - 1, &got, &work);
			CHECK(r == INFLATE_ERR_OUTPUT && got <= rn - 1, "%s with %u bytes of room: %d", name, rn - 1, r);
		}
	}
	CHECK(p == d + len, "the cases file read to its end");
	free(d);
}

// ---- streams made bit by bit (RFC 1951: values LSB first, Huffman codes MSB first)
typedef struct { uint8_t b[40000]; size_t n; int bit; } bw_t;
static void put(bw_t *w, uint32_t v, int n)
{
	for (int i = 0; i < n; i++) {
		if (w->bit == 0)
			w->b[w->n++] = 0;
		w->b[w->n - 1] |= ((v >> i) & 1) << w->bit;
		w->bit = (w->bit + 1) & 7;
	}
}
static void code(bw_t *w, uint32_t c, int len)
{
	for (int i = len - 1; i >= 0; i--)
		put(w, (c >> i) & 1, 1);
}
static void fixed_sym(bw_t *w, int sym)	// the fixed literal/length code
{
	if (sym < 144) code(w, 0x30 + sym, 8);
	else if (sym < 256) code(w, 0x190 + sym - 144, 9);
	else if (sym < 280) code(w, sym - 256, 7);
	else code(w, 0xC0 + sym - 280, 8);
}
static void byte(bw_t *w, uint8_t v) { w->bit = 0; w->b[w->n++] = v; }	// (after a stored header)

static void made_cases(void)
{
	size_t got;
	int r;
	bw_t w;

	// a fixed block: 'a', then length 3 at distance 1, end: "aaaa"
	memset(&w, 0, sizeof w);
	put(&w, 1, 1); put(&w, 1, 2);
	fixed_sym(&w, 'a'); fixed_sym(&w, 257); code(&w, 0, 5); fixed_sym(&w, 256);
	r = run(w.b, w.n, 100, &got, &work);
	CHECK(r == INFLATE_OK && got == 4 && memcmp(out, "aaaa", 4) == 0, "fixed 'a' + copy: %d, %zu bytes", r, got);

	// the same at distance 2: before the output's start
	memset(&w, 0, sizeof w);
	put(&w, 1, 1); put(&w, 1, 2);
	fixed_sym(&w, 'a'); fixed_sym(&w, 257); code(&w, 1, 5); fixed_sym(&w, 256);
	r = run(w.b, w.n, 100, &got, &work);
	CHECK(r == INFLATE_ERR_DATA, "a distance before the start: %d", r);

	// length symbols 286 and 287 don't exist
	for (int sym = 286; sym <= 287; sym++) {
		memset(&w, 0, sizeof w);
		put(&w, 1, 1); put(&w, 1, 2);
		fixed_sym(&w, 'a'); fixed_sym(&w, sym); code(&w, 0, 5); fixed_sym(&w, 256);
		put(&w, 0, 16);
		r = run(w.b, w.n, 100, &got, &work);
		CHECK(r == INFLATE_ERR_DATA, "length symbol %d: %d", sym, r);
	}

	// distance symbols 30 and 31 don't exist
	for (int d = 30; d <= 31; d++) {
		memset(&w, 0, sizeof w);
		put(&w, 1, 1); put(&w, 1, 2);
		fixed_sym(&w, 'a'); fixed_sym(&w, 'b'); fixed_sym(&w, 257); code(&w, d, 5); fixed_sym(&w, 256);
		put(&w, 0, 16);
		r = run(w.b, w.n, 100, &got, &work);
		CHECK(r == INFLATE_ERR_DATA, "distance symbol %d: %d", d, r);
	}

	// block type 3
	static const uint8_t bt3[] = { 0x07, 0, 0, 0 };
	r = run(bt3, sizeof bt3, 100, &got, &work);
	CHECK(r == INFLATE_ERR_DATA, "block type 3: %d", r);

	// a stored block whose NLEN isn't LEN's complement
	static const uint8_t st[] = { 0x01, 5, 0, 0xFA, 0xFE, 'h', 'e', 'l', 'l', 'o' };
	r = run(st, sizeof st, 100, &got, &work);
	CHECK(r == INFLATE_ERR_DATA, "stored, NLEN wrong: %d", r);
	static const uint8_t st_ok[] = { 0x01, 5, 0, 0xFA, 0xFF, 'h', 'e', 'l', 'l', 'o' };
	r = run(st_ok, sizeof st_ok, 100, &got, &work);
	CHECK(r == INFLATE_OK && got == 5 && memcmp(out, "hello", 5) == 0, "stored, right (the control): %d", r);
	// a stored block's header byte padded with ones (zlib pads with zeros;
	// they're skipped either way), then a final stored block
	static const uint8_t st_pad[] = { 0xF8, 2, 0, 0xFD, 0xFF, 'h', 'e', 0x01, 3, 0, 0xFC, 0xFF, 'l', 'l', 'o' };
	r = run(st_pad, sizeof st_pad, 100, &got, &work);
	CHECK(r == INFLATE_OK && got == 5 && memcmp(out, "hello", 5) == 0, "stored, its padding bits set: %d", r);

	// dynamic: code length codes 16, 17, 18 and 0, all of length 1 (too many)
	memset(&w, 0, sizeof w);
	put(&w, 1, 1); put(&w, 2, 2);
	put(&w, 0, 5); put(&w, 0, 5); put(&w, 0, 4);
	for (int i = 0; i < 4; i++) put(&w, 1, 3);
	put(&w, 0, 32);
	r = run(w.b, w.n, 100, &got, &work);
	CHECK(r == INFLATE_ERR_DATA, "an over-subscribed code length code: %d", r);

	// dynamic: the four of length 2 (complete), then 16 (repeat the last) first
	memset(&w, 0, sizeof w);
	put(&w, 1, 1); put(&w, 2, 2);
	put(&w, 0, 5); put(&w, 0, 5); put(&w, 0, 4);
	for (int i = 0; i < 4; i++) put(&w, 2, 3);
	code(&w, 1, 2);		// symbols 0, 16, 17, 18 get codes 00, 01, 10, 11
	put(&w, 0, 2);
	put(&w, 0, 32);
	r = run(w.b, w.n, 100, &got, &work);
	CHECK(r == INFLATE_ERR_DATA, "a repeat with nothing before it: %d", r);

	// the farthest distance: 32,768 stored bytes, then 258 from 32,768 back
	memset(&w, 0, sizeof w);
	put(&w, 0, 1); put(&w, 0, 2);
	byte(&w, 0x00); byte(&w, 0x80); byte(&w, 0xFF); byte(&w, 0x7F);
	srand(5);
	for (int i = 0; i < 32768; i++)
		byte(&w, (uint8_t)(rand() >> 4));
	w.bit = 0;
	put(&w, 1, 1); put(&w, 1, 2);
	fixed_sym(&w, 285); code(&w, 29, 5); put(&w, 8191, 13); fixed_sym(&w, 256);
	r = run(w.b, w.n, 40000, &got, &work);
	CHECK(r == INFLATE_OK && got == 32768 + 258 && memcmp(out + 32768, out, 258) == 0
		&& memcmp(out, w.b + 5, 32768) == 0, "258 bytes from 32,768 back: %d, %zu bytes", r, got);

	// nothing at all
	r = run(w.b, 0, 100, &got, &work);
	CHECK(r == INFLATE_ERR_INPUT && got == 0, "no input: %d", r);
}

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: test_inflate CASES.bin\n"); return 2; }
	zlib_cases(argv[1]);
	made_cases();
	printf("test_inflate: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
