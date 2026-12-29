/**
 * The Master System's core outside the cart, on the NES's hooks (nes_video.h): run_sms.sh has the use. One file:
 *   DUMMY     the self-test's core in place of the real one: it breaks the contract's rules, one a run
 *   SLOW=n    the speed gate's control: each line is packed n times (lines drawn twice would break the contract, not the clock)
 *   shared    the hooks, the contract (each rule told by name), the hashes, the pads
 *   __arm__   the Cortex-M0+'s end (tests/cores/arm.mjs runs it: BKPT 1 a frame starts, 2 ends, 3 done, 4 a broken rule, 5 refused)
 *   the rest  the PC's: the file's sectors read-only; list, heap and cartridge RAM of the session's sizes, each before a page
 *             that isn't there; the pictures
 * The contract: 262 nes_sound a frame, nes_frame as the blank starts (line 192, or 224); drawn 0, 1, 0, 1; in a drawn frame rows 24-215
 * or 8-231 once each and in order, in the others none; rows 8-23 and 216-231 black in the buffers that show 192 lines (they hold what an
 * earlier picture left: the core may draw them, after row 215); a picture's rows by the hook of the view (nes_line2 while nes_aspect is set, else nes_line),
 * so it is whole in one, those black ones by either (0 is 0 in both); px 4-aligned (nes_pack reads words); back after nes_frame's 1, not before
 */
#include <stdlib.h>
#include <string.h>
#include "sms/sms.h"

#ifndef SLOW
#define SLOW 1
#endif

#ifdef DUMMY
// Every rule kept, until pad 1 names the one the next frame breaks
static uint8_t *hp, *cr, *rom;
static uint16_t *ls;
const char *sms_open(void *heap, uint8_t *ram, uint16_t *list, uintptr_t base, uint32_t size)
{
	hp = heap, cr = ram, ls = list, rom = (uint8_t *)base;
	if (size == 1024)
		cr[5] = 0;
	return size == 512 ? NULL : size <= 1024 ? "SMS: refused" : "SMS: a message of 31 characters";
}
void sms_main(void)
{
	static uint16_t px[258] __attribute__((aligned(4)));
	static const uint16_t grey8[256] __attribute__((aligned(4))) = {[8] = 15};
	uint8_t p[2] = {0};
	for (int v = 0, d = 0; ; v = v == 261 ? 0 : v + 1) {
		int b = v == 100 ? p[0] : 0;
		if (v == 192) {
			for (int y = 8; d && p[0] == 15 && y < 232; y += y == 23 ? 193 : 1)
				nes_line(y, grey8);
			if (nes_frame(p, d) && p[0] != 13)
				return;
			d ^= p[0] != 4;
		} else if (v < 192 && (d ? b != 1 : b == 5))
			nes_line(v + 24, px + (b == 6));
		switch (b) {
		case 2: nes_line(v + 24, px); break;
		case 7: *(volatile uint8_t *)(rom + ls[0] * 512) = 0; break;
		case 8: cr[SMS_RAM] = 0; break;
		case 9: hp[CV_HEAP] = 0; break;
		case 10: ls[NES_SECTORS] = 0; break;
		case 11: return;
		case 12: for (;;) __asm volatile("");
		case 14: (void)*(volatile uint8_t *)(rom + ls[1] * 512); break;
		}
		if (b != 3)
			nes_sound(0);
	}
}
#endif

// 4 MB of 512-byte slots, and file sector k's (arm.mjs has the same): scattered, as the cart's file system may have them. The list's rest
// is NOWHERE: past those slots, no one's
#define SLOTS		8192
#ifndef SLOT
#define SLOT(k)		(((k) * 2657 + 11) & (SLOTS - 1))
#endif
#define NOWHERE		0x3FFF
#ifdef __arm__
static uint8_t heap[CV_HEAP] __attribute__((aligned(8))), ram[SMS_RAM] __attribute__((aligned(8)));
static uint16_t list[NES_SECTORS];
#else
static uint8_t *heap, *ram;
static uint16_t *list;
static uint8_t grey[240][256];			// the picture as the core gave it
static uint32_t used;					// its greys, a bit each
static long cut;						// the samples over nes_level's scale: it stops at level 0 and 60
#endif
static uint8_t view[2][2][240][40];		// two pairs of buffers, in turn (session.h's); a pair the picture's two fields, a row 40 bytes, as nes_pack makes them
#define VIEW	view[(fr - 1) >> 1 & 1]	// the last drawn frame's (they are the odd ones)
static uint8_t snd[VID_LINES];			// the levels since the last nes_frame
static int32_t mean;					// nes_level's
static int fr, frames, y0, n, k, v0;	// the frame, from 0; how many; its first row and its rows so far; its sounds, and the first one's line
static const char *script;				// the pads, "FRAME:P=XX ...": pad P (1, 2) is XX (hex: A B Select Start Up Down Left Right from bit 0)
										// from that frame (1 on) on. "": made-up presses. A Z in front (start takes it): the aspect view
static uint32_t hash[4] = {0x811C9DC5, 0x811C9DC5};		// FNV-1a of all pictures (rows 8-231, both fields) and of all sound; arm.mjs reads four

static void fnv(uint32_t *h, const uint8_t *p, int c)
{
	while (c--)
		*h = (*h ^ *p++) * 0x01000193;
}
static void fail(const char *e);		// NULL: nothing is wrong


static inline __attribute__((always_inline)) void line(int y, const uint16_t *px, int zoom)
{
	if (!n)
		y0 = y;
	int w = y0 != 24 || n < 192 ? y0 + n : n < 208 ? n - 184 : n + 8;		// (24-215, 8-23, 216-231)
	fail((uintptr_t)px & 3 ? "px isn't 4-aligned" : (unsigned)y > 231 ? "a line outside rows 8-231" : y < w ? "a line twice" : y > w ? "a line missing" :
		zoom != nes_aspect && (n < 192 || y0 != 24) ? "a line in the other view" : NULL);
	n++;
	for (int i = 0; i < SLOW; i++)
		(zoom ? nes_pack2 : nes_pack)(px, VIEW[0][y], VIEW[1][y]);
#ifndef __arm__
	for (int x = 0; x < 256; x++)
		used |= 1 << (grey[y][x] = px[x] & 15);
#endif
}
void nes_line(int y, const uint16_t *px) { line(y, px, 0); }
void nes_line2(int y, const uint16_t *px) { line(y, px, 1); }

void nes_sound(int raw)
{
#ifndef __arm__
	cut += abs(raw - (mean >> 6)) > NES_RAW_FULL / 2;
#endif
	int v = 30 + (nes_level(&mean, raw) >> 7);		// (the level tone_frame makes of it, cvideo.c)
	if (k < VID_LINES)
		snd[k] = v < 0 ? 0 : v > 60 ? 60 : v;
	k++;
}

// the frame just made against the contract, then its picture and sound into the hashes
static void check(int drawn)
{
	int v = v0 + k, left = 0;			// the line nes_frame comes at; what shows beside 192 lines
	for (int i = 0; drawn && y0 == 24 && i < 32 * 80; i++)
		left |= VIEW[i & 1][i / 80 + (i < 16 * 80 ? 8 : 200)][i / 2 % 40];
	fail(fr == frames ? "nes_frame called after it returned 1" :
		drawn != (fr & 1) ? "drawn isn't 0, 1 in turn" :
		!drawn && n ? "a line in a frame not drawn" :
		drawn && !(y0 == 24 && n == 192) && n != 224 ? "not rows 24-215 or 8-231" :
		left ? "a row beside 192 lines isn't black" :
		v != (drawn ? 240 - 2 * y0 : v < 208 ? 192 : 224) ? "not 262 sounds a frame, or nes_frame isn't at the blank's start" : NULL);
	if (drawn)
		fnv(hash, VIEW[0][8], 224 * 40), fnv(hash, VIEW[1][8], 224 * 40);
	fnv(hash + 1, snd, k);
	n = k = 0, v0 = v - 262;
}

// the next frame's pads. Made up: button 1 (START in most games) for 6 frames in 70, from frame 420 a direction and buttons for 12 frames,
// then nothing for 12: 8212B754 waits for everything to be let go
static void pads(uint8_t pad[2])
{
	static uint8_t held[2];
	static uint32_t seed = 12345;
	int f = fr++;
	if (!*script && (f < 420 || f % 24 == 12))
		held[0] = f < 420 && f % 70 >= 50 && f % 70 < 56;
	else if (!*script && f % 24 == 0) {
		uint32_t q = (seed = seed * 1103515245 + 12345) >> 16;
		held[0] = "\x80\x80\x80\x40\x20\x10\x90\xA0"[q & 7] | (q >> 3 & 3);
	}
	for (char *s = (char *)script; *s; s += strspn(s, " ")) {
		int at = strtol(s, &s, 10), p = s[1] - '1', x = strtol(s + 3, &s, 16);		// (s at ':', then past the value)
		if (at == fr)
			held[p] = x;
	}
	memcpy(pad, held, 2);
}

// the core opened as game_open will: heap and ram full of what was there before
static const char *start(uintptr_t base, uint32_t size)
{
	memset(heap, 0xA5, CV_HEAP), memset(ram, 0xA5, SMS_RAM);
	nes_aspect = *script == 'Z', script += nes_aspect;
	for (uint32_t i = 0; i < NES_SECTORS; i++)
		list[i] = i * 512 < size ? SLOT(i) : NOWHERE;
	return sms_open(heap, ram, list, base, size);
}

#ifdef __arm__
#ifndef TELL	// (tests/margin/play.h has its own, for the real Pico)
#define BASE	0x10400000
#define CFG		((const struct { uint32_t size, frames, mach; char script[]; } *)0x13000000)	// arm.mjs's, read past the cache
#define TELL(c, a) do { register uint32_t r0 __asm("r0") = (uint32_t)(a); __asm volatile("bkpt " #c : : "r"(r0) : "memory"); } while (0)
#endif
static vid_field_t field;

static void fail(const char *e)
{
	if (e)
		TELL(4, e);
}

// a frame's time ends after the field session.c makes of it: a field is late on that too
int nes_frame(uint8_t pad[2], int drawn)
{
	memcpy(cv.snd[0], snd, sizeof snd), cv.col[0] = VID_PRIOR_LUM << 24;
	cv_build_field(&field, VID_LINES_NTSC, 0, false);
	TELL(2, 0);
	check(drawn), pads(pad);
	TELL(1, hash);
	return fr == frames;
}

int main(void)
{
	frames = CFG->frames, script = CFG->script;
	const char *e = start(BASE, CFG->size);
	if (e)
		TELL(5, e);
	TELL(1, hash);
	sms_main();
	fail(fr < frames ? "the core came back before a quit" : NULL);
	TELL(3, hash);
	for (;;);
}

__attribute__((section(".start"), naked)) void entry(void)
{
	__asm volatile("ldr r0, =0x20042000\n mov sp, r0\n ldr r0, =main\n bx r0\n .ltorg");
}
#else
#include <signal.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

static uint32_t pixels = 0x811C9DC5;	// FNV-1a of all pictures' greys: the columns nes_pack leaves out too, and what its blend hides
static int greys, rows, every;			// the most greys of a picture; its rows; pictures are written every so many frames and at the last
static const char *out;					// ... here ("": nowhere)
static uint8_t *zone;					// address space, PART bytes a part, no page in it but: part 0 from its start the slots; 1 the list, 2 the
#define PART	(8 << 20)				// heap, 3 the cartridge's RAM, each up to its part's middle

static void fail(const char *e)
{
	if (e)
		printf("FAIL frame %d: %s\n", fr, e), exit(1);
}

static void fault(int sig, siginfo_t *i, void *u)
{
	(void)u;
	static const char *const past[] = {"a read outside the file", "past the sector list", "past the heap (CV_HEAP)", "past the cartridge's RAM (SMS_RAM)"};
	uintptr_t a = (uintptr_t)i->si_addr - (uintptr_t)zone;
	fail(sig == SIGALRM ? "no nes_frame in 5 s" : a < SLOTS * 512 ? "a write to the file" : a < 4 * PART ? past[a / PART] : "a wild address");
}

static void pgm(const char *what, int w, int max, const uint8_t *p)
{
	char s[1000];
	snprintf(s, sizeof s, "%s/f%03d%s.pgm", out, fr, what);
	FILE *f = fopen(s, "wb");
	if (!f)
		perror(s), exit(2);
	fprintf(f, "P5\n%d 224\n%d\n", w, max), fwrite(p, w, 224, f), fclose(f);
}

int nes_frame(uint8_t pad[2], int drawn)
{
	check(drawn);
	if (drawn) {
		int c = __builtin_popcount(used);
		greys = c > greys ? c : greys, rows = 240 - 2 * y0, used = 0;
		fnv(&pixels, grey[8], 224 * 256);
	}
	if (*out && ((fr && fr % every == 0) || fr == frames - 1)) {	// the last picture drawn: fNNN-a, -b as nes_host's (field A, GTIA 9: luminance
		static uint8_t f[2][224][80];								// x 17; B, GTIA 10: code x 34), fNNN its 256 greys a row, for the eye
		for (int b = 0; b < 2; b++)
			for (int y = 0; y < 224; y++)
				for (int x = 0; x < 80; x++)
					f[b][y][x] = (VIEW[b][y + 8][x >> 1] >> (x & 1 ? 0 : 4) & 15) * (b ? 34 : 17);
		pgm("-a", 80, 255, f[0][0]), pgm("-b", 80, 255, f[1][0]), pgm("", 256, 15, grey[8]);
	}
	pads(pad);
	alarm(5);
	return fr == frames;
}

// size bytes up to the middle of part p
static void *room(int p, uint32_t size)
{
	uint8_t *end = zone + p * PART + PART / 2;
	uint32_t pages = (size + 4095) & ~4095;
	mprotect(end - pages, pages, PROT_READ | PROT_WRITE);
	return end - size;
}

int main(int c, char **v)		// ROM FRAMES SCRIPT EVERY OUTDIR (run_sms.sh)
{
	(void)c;
	uint32_t size = 0, got;
	FILE *f = fopen(v[1], "rb");
	if (!f)
		perror(v[1]), exit(2);
	struct sigaction s = {.sa_sigaction = fault, .sa_flags = SA_SIGINFO};
	sigaction(SIGSEGV, &s, NULL), sigaction(SIGALRM, &s, NULL);
	zone = mmap(NULL, 4 * PART, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	list = room(1, NES_SECTORS * 2), heap = room(2, CV_HEAP), ram = room(3, SMS_RAM);
	mprotect(zone, SLOTS * 512, PROT_READ | PROT_WRITE);
	memset(zone, 0xA5, SLOTS * 512);		// (as arm.mjs's)
	while (size < SLOTS * 512 && (got = fread(zone + SLOT(size >> 9) * 512, 1, 512, f)))
		size += got;
	mprotect(zone, SLOTS * 512, PROT_READ);
	frames = atoi(v[2]), script = v[3], every = atoi(v[4]), out = v[5];
	alarm(5);
	const char *e = start((uintptr_t)zone, size);
	if (e) {
		printf("refused: %s\n", e);
		for (int i = 0; i < CV_HEAP; i++)
			fail(heap[i] != 0xA5 || ram[i % SMS_RAM] != 0xA5 ? "refused, but the heap or the cartridge's RAM was written" : NULL);
		fail(strlen(e) > 30 ? "a message of over 30 characters" : NULL);
		return 3;
	}
	sms_main();
	fail(fr < frames ? "the core came back before a quit" : NULL);
	printf("%d frames, pictures %08x, sound %08x\npixels %08x, %d greys, %d rows, %.2f%% of the samples cut\n", fr, hash[0], hash[1], pixels,
		greys, rows, 100. * cut / (262. * frames));
}
#endif
