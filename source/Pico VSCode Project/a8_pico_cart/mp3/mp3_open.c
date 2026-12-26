/**
 * The core mp3's files (mp3.h), in flash: the tags' text, the first frame, one rate or many. It runs once a file. The length isn't looked for: the tune plays
 * until its last frame has (mu.end), whatever a header at its start says or doesn't
 */
#include <string.h>
#include "mp3.h"

static int byte(uint32_t p) { return p < mu.size ? *mp3_at(p) : 0; }
static uint32_t number(uint32_t p, int n, int shift)		// n bytes, the highest first; shift 7: a tag's size, whose bytes have 7 bits
{
	uint32_t v = 0;
	while (n--)
		v = v << shift | byte(p++);
	return v;
}
uint32_t mp3_tag(uint32_t p)
{
	return number(p, 3, 8) == 0x494433 ? 10 + number(p + 6, 4, 7) + (byte(p + 5) & 16 ? 10 : 0) : 0;		// "ID3"; (16: its header once more at its end)
}
// The n bytes at p, coded as enc says (ID3v2: 0 Latin 1, 1 UTF-16, its byte order first, 2 the same, high byte first, 3 UTF-8), in the font's letters:
// without their accents, what isn't one is a ?
static void text(char *to, uint32_t p, uint32_t n, int enc)
{
	static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"		// U+00C0, U+0100
		"AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
	int i = 0, high = 0;
	if (enc == 1 && byte(p) == 0xFF && !byte(p + 1))		// (FF 00 FE: a zero was put in, so that no player takes it for a frame)
		p += 3, n -= 3;
	for (uint32_t e = p + n; p < e && i < 39; ) {
		unsigned c = byte(p++);
		if (enc == 1 || enc == 2)
			c = enc == 2 || high ? c << 8 | byte(p) : c | byte(p) << 8, p++;
		else if (enc == 3 && c >= 0xC0) {
			int more = c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
			for (c &= 63 >> more; more--; p++)
				c = c << 6 | (byte(p) & 63);
		}
		if (c == 0xFFFE)
			high = 1;
		if (c == 0xFFFE || c == 0xFEFF)
			continue;
		if (!c)
			break;
		to[i++] = c < 127 ? (int)c : c - 0xC0 < 192 ? latin[c - 0xC0] : c - 0x2010 < 16 ? "------|_''''\"\"\"\""[c - 0x2010] : '?';
	}
	to[i] = 0;
}
// The title and the author of the ID3v2 tag at p: version 2 has names of 3 letters and sizes of 3 bytes, version 4 sizes of 7-bit bytes
static void tag(uint32_t p)
{
	int v = byte(p + 3), w = v == 2 ? 3 : 4, shift = v == 4 ? 7 : 8;
	uint32_t e = p + 10 + number(p + 6, 4, 7), n;
	if (e > mu.size)
		e = mu.size;
	n = byte(p + 5) & 64 && v > 2 ? number(p + 10, 4, shift) + (v == 3 ? 4 : 0) : 0;		// a header more
	for (p += 10; n < e - p; ) {
		p += n;
		uint32_t id = number(p, w, 8), at = p + (w == 3 ? 6 : 10);
		n = number(p + w, w, shift);
		if (!n || at >= e)				// (zeros up to its end)
			break;
		char *to = id == 0x545432 || id == 0x54495432 ? mu.title : id == 0x545031 || id == 0x54504531 ? mu.author : 0;		// TT2, TIT2; TP1, TPE1
		if (to && !*to && n <= e - at)
			text(to, at + 1, n - 1, byte(at));
		p = at;
	}
}

const char *mp3_open(uint8_t *ram, uint32_t n)
{
	uint32_t p = 0, h, k;
	(void)ram, (void)n;
	for (; (k = mp3_tag(p)); p += k)
		tag(p);
	if (number(mu.size - 128, 3, 8) == 0x544147) {		// ID3v1: "TAG", 30 bytes each
		if (!mu.title[0])
			text(mu.title, mu.size - 125, 30, 0);
		if (!mu.author[0])
			text(mu.author, mu.size - 95, 30, 0);
	}
	mp3.pos = p;
	if (!mp3_sync(256 << 10)) {			// (more junk than that before the first frame: none)
		h = number(p, 4, 8);
		return h >> 21 != 0x7FF ? "Not an MP3 file" : (h >> 17 & 3) != 1 ? "MP3: not Layer III" : h >> 12 & 15 ? "Not an MP3 file" : "MP3: free format";
	}
	mp3.first = p = mp3.pos;
	// One rate? The first frame doesn't count: it may be there for an encoder's notes, in a size of its own. 4,096 frames: 107 seconds, 11 ms
	h = mp3.head, k = 0;
	for (int i = 0; i < 4096 && k < 1000; i++) {
		p += mp3_len(h);
		uint32_t next = number(p, 4, 8), kbit = mp3_kbit(next);
		if (!kbit || (next ^ h) & 0xFFFE0C00)
			break;
		h = next, k = !i || kbit == k ? kbit : 1000;
	}
	k = k ? k : mp3_kbit(h);
	char *to = mu.kind + 4;
	strcpy(mu.kind, "MP3 VBR");
	if (k < 1000) {
		if (k > 99)
			*to++ = '0' + k / 100;
		if (k > 9)
			*to++ = '0' + k / 10 % 10;
		*to++ = '0' + k % 10, strcpy(to, " kbit");
	}
	mu.len = 0xFFFF;
	return 0;
}
