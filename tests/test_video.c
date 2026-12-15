// Host tests of video.c, the video player's file reader and sound: the
// header's checks; the made-up clip (tests/video/mkclip.py, written by the
// converter's a8v.py) read field by field, twice round, against what it
// must give (STEM.expect, made without the .A8V); files that are cut short
// or damaged, streams that inflate to too little or too much, the stream
// length's limits; the four voices' levels for every sample; the fade; the
// block the 6502 runs before VID_START. (The line blocks, the screen's
// layout and the field order are checked by running them: tests/video/vsim.c.)
//   test_video STEM
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "video.h"

static int failures, cases;
#define CHECK(c, ...) do { cases++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define REC (1 + VID_LINES_NTSC + VID_PAYLOAD)	// a field in STEM.expect

static uint8_t *slurp(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); exit(2); }
	fseek(f, 0, SEEK_END);
	*n = (size_t)ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(*n + 1);
	if (fread(b, 1, *n, f) != *n) { perror(path); exit(2); }
	fclose(f);
	return b;
}

// ---- a file in memory, as vid_stream_t reads it
typedef struct { const uint8_t *b; size_t n, pos; int seek_fails; } mem_t;
static int mem_read(void *c, void *buf, uint32_t n)
{
	mem_t *m = c;
	size_t k = m->pos + n <= m->n ? n : m->n - m->pos;
	memcpy(buf, m->b + m->pos, k);
	m->pos += k;
	return (int)k;
}
static int mem_seek(void *c, uint32_t off)
{
	mem_t *m = c;
	if (m->seek_fails || off > m->n)
		return -1;
	m->pos = off;
	return 0;
}
static vid_stream_t vs;
static mem_t mem;
static int open_mem(const uint8_t *b, size_t n)
{
	memset(&vs, 0, sizeof vs);
	mem = (mem_t){ .b = b, .n = n };
	vs.read = mem_read;
	vs.seek = mem_seek;
	vs.ctx = &mem;
	return vid_stream_open(&vs);
}

static void header_cases(void)
{
	uint8_t h[VID_HDR_SIZE] = { 'A', '8', 'V', '1', 1, 0, 1, 0, 0x2F, 0x01, 0, 0, 0x19, 0, 0, 0x01 };
	vid_header_t hd;
	CHECK(vid_parse_header(h, &hd) == VID_OK && hd.fields == 0x12F && hd.pictures == 0x01000019,
		"a good header: %u fields, %u pictures", hd.fields, hd.pictures);
	static const struct { int at, v, want; const char *what; } bad[] = {
		{ 3, '2', VID_ERR_MAGIC, "magic A8V2" },
		{ 0, 'a', VID_ERR_MAGIC, "magic a8V1" },
		{ 4, 2, VID_ERR_VERSION, "version 2" },
		{ 4, 0, VID_ERR_VERSION, "version 0" },
		{ 5, 2, VID_ERR_FORMAT, "standard 2" },
		{ 6, 0, VID_ERR_FORMAT, "mode 0" },
		{ 6, 2, VID_ERR_FORMAT, "mode 2" },
	};
	for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
		uint8_t b[VID_HDR_SIZE];
		memcpy(b, h, sizeof b);
		b[bad[i].at] = (uint8_t)bad[i].v;
		int r = vid_parse_header(b, &hd);
		CHECK(r == bad[i].want, "%s: %d, not %d", bad[i].what, r, bad[i].want);
	}
	uint8_t z[VID_HDR_SIZE];
	memcpy(z, h, sizeof z);
	memset(z + 8, 0, 4);
	CHECK(vid_parse_header(z, &hd) == VID_ERR_FORMAT, "no fields");
	memcpy(z, h, sizeof z);
	memset(z + 12, 0, 4);
	CHECK(vid_parse_header(z, &hd) == VID_ERR_FORMAT, "no pictures");
	CHECK(open_mem(h, 40) == VID_ERR_READ, "a file shorter than its header");
}

// the clip: every field, twice round (field 0 again after the last, its
// picture XORed with zeros again), as STEM.expect says
static void clip_cases(const uint8_t *a8v, size_t an, const uint8_t *ex, size_t en)
{
	uint32_t fields = (uint32_t)(en / REC), pics = 0;
	CHECK(en % REC == 0 && fields > 10, "STEM.expect: %zu bytes", en);
	for (uint32_t f = 0; f < fields; f++)
		pics += ex[f * REC];
	int r = open_mem(a8v, an);
	CHECK(r == VID_OK && vs.hdr.fields == fields && vs.hdr.pictures == pics,
		"open: %d, %u fields, %u pictures (want %u, %u)", r, vs.hdr.fields, vs.hdr.pictures, fields, pics);
	for (uint32_t i = 0; i < 2 * fields + 3; i++) {
		const uint8_t *e = ex + (i % fields) * REC;
		uint8_t audio[VID_LINES_NTSC];
		r = vid_stream_next(&vs, audio, VID_LINES_NTSC);
		CHECK(r == e[0], "field %u (%u of the file): %d, want %d", i, i % fields, r, e[0]);
		CHECK(memcmp(audio, e + 1, VID_LINES_NTSC) == 0, "field %u: its sound", i);
		CHECK(memcmp(vs.payload, e + 1 + VID_LINES_NTSC, VID_PAYLOAD) == 0, "field %u: its picture", i);
	}
}

// a file of either standard on a machine of either: the sound is one stream,
// n samples a field from where the last field ended, round and round the
// file; the picture is the latest to have come in (every one is decoded)
static void stream_cases(const char *what, const uint8_t *a8v, size_t an, const uint8_t *ex, size_t en, int lf, int n)
{
	size_t rec = 1 + lf + VID_PAYLOAD;
	uint32_t fields = (uint32_t)(en / rec);
	int r = open_mem(a8v, an);
	CHECK(r == VID_OK && vs.hdr.pal == (lf == VID_LINES_PAL), "%s: open: %d", what, r);
	for (uint32_t i = 0; i < 2 * fields + 5; i++) {
		uint8_t audio[VID_LINES];
		r = vid_stream_next(&vs, audio, n);
		int want_pic = 0;
		for (unsigned long c = ((unsigned long)i * n + lf - 1) / lf; c * lf < (unsigned long)(i + 1) * n; c++)
			want_pic |= ex[(c % fields) * rec];
		CHECK(r == want_pic, "%s: field %u: %d, want %d", what, i, r, want_pic);
		int bad = 0;
		for (int k = 0; k < n; k++) {
			unsigned long p = ((unsigned long)i * n + k) % ((unsigned long)fields * lf);
			bad += audio[k] != ex[(p / lf) * rec + 1 + p % lf];
		}
		CHECK(!bad, "%s: field %u: %d wrong samples", what, i, bad);
		unsigned long c = (((unsigned long)i + 1) * n - 1) / lf % fields;
		CHECK(memcmp(vs.payload, ex + c * rec + 1 + lf, VID_PAYLOAD) == 0, "%s: field %u: its picture (file field %lu)", what, i, c);
	}
}

static size_t chunk_at(const uint8_t *a8v, uint32_t field)	// where a field's chunk starts
{
	size_t at = VID_HDR_SIZE;
	for (uint32_t f = 0; f < field; f++)
		at += 2 + VID_LINES_NTSC + (a8v[at] | a8v[at + 1] << 8);
	return at;
}

// the clip cut short or damaged at field k: the fields before it play, k gives `want`
static void broken(const char *what, const uint8_t *b, size_t n, uint32_t k, int want, const uint8_t *ex)
{
	int r = open_mem(b, n);
	CHECK(r == VID_OK, "%s: open %d", what, r);
	for (uint32_t f = 0; f < k; f++) {
		uint8_t audio[VID_LINES_NTSC];
		r = vid_stream_next(&vs, audio, VID_LINES_NTSC);
		CHECK(r == ex[f * REC], "%s: field %u: %d", what, f, r);
	}
	uint8_t audio[VID_LINES_NTSC];
	r = vid_stream_next(&vs, audio, VID_LINES_NTSC);
	CHECK(r == want, "%s: field %u: %d, want %d", what, k, r, want);
}

static void damage_cases(const uint8_t *a8v, size_t an, const uint8_t *ex)
{
	uint8_t *b = malloc(an + 20000);
	uint32_t k = 7;		// a field with a picture
	CHECK(ex[k * REC] == 1, "field %u has a picture", k);
	size_t at = chunk_at(a8v, k);
	unsigned zn = a8v[at] | a8v[at + 1] << 8;
	broken("cut in a stream", a8v, at + 2 + VID_LINES_NTSC + zn / 2, k, VID_ERR_READ, ex);
	broken("cut in the sound", a8v, at + 2 + 100, k, VID_ERR_READ, ex);
	broken("cut in a length", a8v, at + 1, k, VID_ERR_READ, ex);
	memcpy(b, a8v, an);
	b[at + 2 + VID_LINES_NTSC] = 0x07;		// block type 3
	broken("a damaged stream", b, an, k, VID_ERR_DATA, ex);
	memcpy(b, a8v, an);
	b[at] = 0x01; b[at + 1] = 0x20;	// 8,193
	broken("a stream over 8,192 bytes", b, an, k, VID_ERR_FORMAT, ex);

	// field 0 without a picture
	memcpy(b, a8v, an);
	b[VID_HDR_SIZE] = b[VID_HDR_SIZE + 1] = 0;
	broken("field 0 with no picture", b, an, 0, VID_ERR_FORMAT, ex);

	// field 0's picture made by hand: stored blocks of `len` bytes, the chunk
	// pic_len bytes long (junk after the stream's end)
	static const size_t lens[] = { 5, VID_PAYLOAD - 1, VID_PAYLOAD, VID_PAYLOAD + 1 };
	for (unsigned t = 0; t < 4; t++)
		for (int padded = 0; padded < 2; padded++) {
			size_t len = lens[t], n = VID_HDR_SIZE, z0;
			memcpy(b, a8v, VID_HDR_SIZE);
			z0 = n + 2 + VID_LINES_NTSC;
			memset(b + VID_HDR_SIZE + 2, 0x80, VID_LINES_NTSC);
			n = z0;
			b[n++] = 0x01;			// final, stored
			b[n++] = len & 0xFF; b[n++] = (uint8_t)(len >> 8);
			b[n++] = ~len & 0xFF; b[n++] = (uint8_t)(~len >> 8);
			for (size_t i = 0; i < len; i++)
				b[n++] = (uint8_t)(i * 7);
			if (padded)
				while (n - z0 < VID_PIC_MAX)
					b[n++] = 0xEE;
			b[VID_HDR_SIZE] = (n - z0) & 0xFF;
			b[VID_HDR_SIZE + 1] = (uint8_t)((n - z0) >> 8);
			int r = open_mem(b, n);
			uint8_t audio[VID_LINES_NTSC];
			if (r == VID_OK)
				r = vid_stream_next(&vs, audio, VID_LINES_NTSC);
			int want = len == VID_PAYLOAD ? 1 : VID_ERR_DATA;
			CHECK(r == want, "a picture of %zu bytes%s: %d, want %d", len,
				padded ? " in a stream of 8,192" : "", r, want);
			if (want == 1)
				CHECK(vs.payload[100] == (uint8_t)700 && vs.payload[VID_PAYLOAD - 1] == (uint8_t)((VID_PAYLOAD - 1) * 7),
					"a picture of %zu bytes: its bytes", len);
		}

	// the end: going back to the start fails
	open_mem(a8v, an);
	uint32_t fields = vs.hdr.fields;
	for (uint32_t f = 0; f < fields; f++) {
		uint8_t audio[VID_LINES_NTSC];
		vid_stream_next(&vs, audio, VID_LINES_NTSC);
	}
	mem.seek_fails = 1;
	uint8_t audio[VID_LINES_NTSC];
	int r = vid_stream_next(&vs, audio, VID_LINES_NTSC);
	CHECK(r == VID_ERR_READ, "back to the start fails: %d", r);
	free(b);
}

static void sound_cases(void)
{
	for (int s = 0; s < 256; s++) {
		uint8_t audc[4];
		vid_audio_voices((uint8_t)s, audc);
		int sum = 0, lo = 15, hi = 0, dist = 1;
		for (int i = 0; i < 4; i++) {
			int v = audc[i] & 15;
			dist &= (audc[i] & 0xF0) == 0x10;		// volume only (AUDC bit 4)
			sum += v;
			lo = v < lo ? v : lo;
			hi = v > hi ? v : hi;
		}
		int level = (int)floor(s * 60.0 / 255.0 + 0.5);
		CHECK(dist && sum == level && hi - lo <= 1, "sample %d: voices %02X %02X %02X %02X, want level %d",
			s, audc[0], audc[1], audc[2], audc[3], level);
	}
	uint8_t a[VID_LINES_NTSC];
	vid_fade_audio(a, 200, VID_LINES_NTSC);
	int down = 1;
	for (int k = 1; k < VID_LINES_NTSC; k++)
		down &= a[k] <= a[k - 1];
	CHECK(a[0] == 200 && a[VID_LINES_NTSC - 1] == 0 && down && a[VID_LINES_NTSC / 2] > 90 && a[VID_LINES_NTSC / 2] < 110,
		"the fade from 200: %d ... %d ... %d", a[0], a[VID_LINES_NTSC / 2], a[VID_LINES_NTSC - 1]);
	vid_fade_audio(a, 0, VID_LINES_NTSC);
	int silent = 1;
	for (int k = 0; k < VID_LINES_NTSC; k++)
		silent &= a[k] == 0;
	CHECK(silent, "the fade from 0");
}

static void sig_cases(void)
{
	uint8_t blk[VID_BLOCK];
	memset(blk, 0x55, sizeof blk);
	vid_sig_block(blk, 0xBF3E);
	// JMP resync at $D500; the menu's reboot stub waits for 'A8' at $D5FC
	CHECK(blk[0] == 0x4C && blk[1] == 0x3E && blk[2] == 0xBF, "JMP resync: %02X %02X %02X", blk[0], blk[1], blk[2]);
	CHECK(memcmp(blk + 0x3C, "A8PC", 4) == 0, "'A8PC' at $D5FC");
}

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: test_video STEM [PALSTEM]\n"); return 2; }
	char path[512];
	size_t an, en;
	snprintf(path, sizeof path, "%s.A8V", argv[1]);
	uint8_t *a8v = slurp(path, &an);
	snprintf(path, sizeof path, "%s.expect", argv[1]);
	uint8_t *ex = slurp(path, &en);
	header_cases();
	clip_cases(a8v, an, ex, en);
	if (argc > 2) {		// the PAL clip too (STEM2): both files on both machines
		snprintf(path, sizeof path, "%s.A8V", argv[2]);
		size_t pn, pen;
		uint8_t *pa = slurp(path, &pn);
		snprintf(path, sizeof path, "%s.expect", argv[2]);
		uint8_t *pe = slurp(path, &pen);
		stream_cases("NTSC file, NTSC machine", a8v, an, ex, en, VID_LINES_NTSC, VID_LINES_NTSC);
		stream_cases("NTSC file, PAL machine", a8v, an, ex, en, VID_LINES_NTSC, VID_LINES_PAL);
		stream_cases("PAL file, PAL machine", pa, pn, pe, pen, VID_LINES_PAL, VID_LINES_PAL);
		stream_cases("PAL file, NTSC machine", pa, pn, pe, pen, VID_LINES_PAL, VID_LINES_NTSC);
	}
	damage_cases(a8v, an, ex);
	sound_cases();
	sig_cases();
	printf("test_video: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
