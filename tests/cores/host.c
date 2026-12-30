/**
 * The Game Boy's and the 2600's cores outside the cart (cvideo.h's interface; run.sh has the use). Three parts:
 *   DUMMY     the self-test's core (run.sh self), built as a core file of its own
 *   shared    the harness of both ways (arm.c includes this file): the ROM's sectors scattered behind a list, the cart's
 *             three pictures, a frame's checks and hashes, the inputs of the next
 *   the rest  the PC's side: the sectors read-only, the chosen frames as pictures
 * On the PC the address sanitizer watches heap, ram, list and pictures, and unaligned loads (a HardFault on the M0+) stop it.
 */
#include <stdlib.h>
#include <string.h>
#include "cvideo.h"
#include "save.h"

#ifdef DUMMY
// Row y of frame n: the ROM's 40 bytes from n * 16K + y * 40, its colours the first four (the Game Boy's greys the second and
// third); the first row starts with the inputs; row 20 is drawn in frame 0 only. So an 8K file is all in the cache after a frame, of
// a 64K one every word is a miss again.
// POT3 burns time: 0.2 ms a count under 228 (4 cycles a turn at 250 MHz). A key breaks one rule of the harness
static const uint16_t *list;
static uintptr_t base;
static uint32_t size;
static uint32_t rom(uint32_t a) { a &= size - 1; return *(const uint8_t *)(base + list[a >> 9] * 512 + (a & 511)); }
#if VCS
const char *vcs_open(void *heap, uint8_t *ram, const uint16_t *l, uintptr_t b, uint32_t s)
#else
const char *gb_open(void *heap, uint8_t *ram, const uint16_t *l, uintptr_t b, uint32_t s)
#endif
{
	memset(heap, 0, CV_HEAP);
	memset(ram, 0xFF, 32768);
	list = l, base = b, size = s;
	return s & (s - 1) ? "Not a power of 2" : NULL;
}
#if VCS
void vcs_main(void)
#else
uint32_t gb_battery(void) { return 0; }
void gb_main(void)
#endif
{
	uint32_t n = 0;
	do {
		int pal = cv.mach & VID_M_PAL_ANTIC;
		cv.y0 = !VCS ? 12 : pal ? 0 : 8, cv.ny = !VCS ? 216 : pal ? 239 : 224;
		for (uint32_t y = cv.y0, a; y < (uint32_t)cv.y0 + cv.ny; y++) {
			if (y == 20 && n)
				continue;
			a = (n << 14) + y * 40;
			for (int x = 0; x < 40; x++)
				cv_row(y)[x] = rom(a + x);
			cv.col[y] = VCS ? (rom(a) | rom(a + 1) << 8 | rom(a + 2) << 16 | rom(a + 3) << 24) & 0xFEFEFEFE :
				0x0E000000 | (rom(a + 1) & 14) << 8 | (rom(a + 2) & 14) << 16;
		}
		memcpy(cv_row(cv.y0), cv.raw, RAW_REGS);
		cv_row(cv.y0)[10] = cv.pad, cv_row(cv.y0)[11] = cv.key, cv_row(cv.y0)[12] = cv.mach;
		for (; cv.k < 262; cv.k++)
			if (VCS)
				cv.snd[0][cv.k] = rom((n << 14) + 1000 + cv.k) & 15, cv.snd[1][cv.k] = rom((n << 14) + 2000 + cv.k) & 15;
			else
				cv.smp[cv.k] = ((rom((n << 14) + 1000 + cv.k) & 15) - 30) * 128;
		for (uint32_t i = (228 - cv.raw[RAW_POT0 + 3]) * 12500; i; i--)
			__asm volatile("");
		switch (cv.key) {
		case 1: cv.k = VID_LINES + 1; break;
		case 2: cv.ny--; break;
		case 3: cv.snd[0][261] = 16; break;				// (2600: the Game Boy's samples are capped)
		case 9: cv.snd[1][261] = 16; break;				// (2600)
		case 4: *(uint8_t *)base = 0; break;			// the ROM
		case 5: cv.top[NES_DL_AT] = 0; break;			// the display list's place
		case 6: for (;;) __asm volatile("");
		case 7: return;									// before a quit
		case 8: *(volatile uint32_t *)(cv.top + 2); break;	// unaligned
		}
		n++;
	} while (!cv_frame());
	if (cv.pad == 0xEE)
		cv_frame();										// after its quit
}
#else

// 4 MB of 512-byte slots, and file sector k's (arm.mjs has the same): far from sector k - 1's, but two sectors share the
// cache's sets only when they are a multiple of 16 (8K) apart, as in a file written in one piece: the same misses
#define SLOTS		8192
#ifndef SLOT
#define SLOT(k)		(((k) * 2657 + 11) & (SLOTS - 1))
#endif
static uint8_t tops[3][VID_WIN_SIZE] __attribute__((aligned(8))), bots[3][NES_BOT_SIZE] __attribute__((aligned(8)));
#define BOT(i)		((uint8_t *)((uintptr_t)bots[i] - NES_BOT_AT))	// a bottom view's start, as ns_bot's: before its block
static uint8_t heap[CV_HEAP] __attribute__((aligned(8)));		// (the arena's, at a multiple of 4)
static uint16_t list[SLOTS];
static uint8_t ram[32768] __attribute__((aligned(8)));		// the Game Boy cartridge's; the 2600's memory card (a new one)
static int fr, frames, over;		// the frame being drawn, from 0; how many; cv_frame has returned 1
static uint32_t mach;				// VID_M_*
static const char *script;
#define FNV			0x811C9DC5
static uint32_t hash[2][2] = {{FNV, FNV}};		// FNV-1a of [every frame so far, this frame], each [picture, sound]
static void fnv(int i, const void *p, int n)
{
	for (const uint8_t *b = p; n--; b++)
		hash[0][i] = (hash[0][i] ^ *b) * 0x01000193, hash[1][i] = (hash[1][i] ^ *b) * 0x01000193;
}

// a picture's rows $A5 before it is drawn: a row the core leaves out shows as stripes (on the cart: what it showed
// three frames ago, which a still picture would hide)
static void stripes(void)
{
	for (int y = 0; y < CV_ROWS; y++)
		memset(cv_row(y), 0xA5, 40);
}

// the core opened as game_open will: heap, ram and cv full of what was there before; then picture 1. NULL, or its refusal
static const char *start(uintptr_t base, uint32_t size)
{
	memset(heap, 0xA5, sizeof heap), memset(&cv, 0xA5, sizeof cv);
	memset(list, 0xFF, sizeof list);	// (past the file: far outside the slots)
	for (uint32_t k = 0; k * 512 < size; k++)
		list[k] = SLOT(k);
	memset(ram, VCS ? 0xFF : 0xA5, sizeof ram);
	const char *e = (VCS ? vcs_open : gb_open)(heap, ram, list, base, size);
	cv_start(tops[1], BOT(1));
	stripes();
	return e;
}

// the Game Boy's samples to levels (session.h), no filter on but by SETTINGS (below)
static tone_t tone;
static void levels(void)
{
	if (!VCS && cv.k <= VID_LINES)		// (more: drawn says so)
		tone_frame(&tone);
}

// the frame the core has drawn: NULL, or the rule of cvideo.h it breaks; and into the hashes (a row whose four colours
// are 0 is black whatever its pixels: they don't count)
static const char *drawn(void)
{
	int pal = cv.mach & VID_M_PAL_ANTIC;
	if (over)
		return "cv_frame called after it returned 1";
	if (VCS ? cv.y0 != (pal ? 0 : 8) || cv.ny != (pal ? 239 : 224) : (cv.y0 != 12 || cv.ny != 216) && (cv.y0 != 48 || cv.ny != 144))
		return "cv.y0, cv.ny aren't a picture of the design's";
	if (!cv.k || cv.k > VID_LINES)
		return "cv.k isn't 1 to 312";
	for (int i = 0; i < cv.k; i++)
		if (cv.snd[0][i] > (VCS ? 15 : 60) || (VCS && cv.snd[1][i] > 15))
			return "a sound level is over 60 (2600: 15)";
	hash[1][0] = hash[1][1] = FNV;
	for (int y = cv.y0; y < cv.y0 + cv.ny; y++) {
		fnv(0, &cv.col[y], 4);
		if (cv.col[y])
			fnv(0, cv_row(y), 40);
	}
	for (int i = 0; i <= VCS; i++)
		fnv(1, cv.snd[i], cv.k);
	return NULL;
}

// the next frame's cv, as session.c fills it: the next of three pictures, colours and lines 0, the machine, the inputs. Random
// play (r=1) is the study's, its numbers at its frames: RESET (START; the Game Boy's Start) down at 100-109 and 200-204, from
// 210 another stick, fire, B and paddle every 16 frames. SCRIPT's for this frame after it. 1: quit
static int next(void)
{
	static const uint8_t dir[9] = {15, 7, 11, 14, 13, 7, 11, 6, 9};		// PORTA's nibble: up, down, left, right, 0 down
	static uint32_t seed = 12345u * 1103515245 + 12345;		// (frame 0's, whose inputs are cv_start's)
	static bool play;
	uint32_t q = (seed = seed * 1103515245 + 12345) >> 16;
	int i = (++fr + 1) % 3;
	cv.top = tops[i], cv.bot = BOT(i);
	stripes();
	memset(cv.col, 0, sizeof cv.col);
	cv.k = 0, cv.key = 0xFF, cv.mach = 0x80 | mach;
	over = fr == frames;
	if (play) {
		bool down = fr == 100 || fr == 200;
		if (down || fr == 110 || fr == 205)
			cv.raw[RAW_CONSOL] = 7 - down, cv.pad = (cv.pad & ~8) | down << 3;
		if (fr >= 210 && !(fr & 15)) {
			unsigned d = dir[q % 9], n = ~d;
			cv.raw[RAW_PORTA] = dir[(q >> 5) % 9] << 4 | d;
			cv.raw[RAW_TRIG0] = !(q >> 9 & 3), cv.raw[RAW_TRIG1] = !(q >> 11 & 1);
			cv.raw[RAW_POT0 + 1] = 12 + (q >> 3) % 108;
			cv.pad = (cv.raw[RAW_TRIG0] ^ 1) | (cv.raw[RAW_TRIG1] ^ 1) << 1 | (n & 8) << 1 | (n & 4) << 3 | (n & 3) << 6;
		}
	}
	for (char *s = (char *)script; *s; s += strspn(s, " ")) {
		int f = strtol(s, &s, 10), what = s[1], v = strtol(s + 3, &s, 16);		// (s at ':', then past the value)
		if (f != fr)
			continue;
		if (what == 'r')
			play = v;
		else if (what == 'q')
			over = 1;
		else
			*(what == 'k' ? &cv.key : what == 'p' ? &cv.pad : &cv.raw[what - '0']) = v;
	}
	return over;
}

#ifndef __arm__
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>
#include <sanitizer/asan_interface.h>

static const char *shots, *out;		// frames to write, "10 20"; where ("": nowhere)
static FILE *flog, *fsnd;			// out/host.txt: frame, both hashes so far, lines, the frame's own two; out/sound.bin: its levels
static uint8_t act[768];			// the GTIA's palette, entry hue * 16 + luminance (tools/a8video's)

static FILE *make(const char *name)
{
	char s[1000];
	snprintf(s, sizeof s, "%s/%s", out, name);
	FILE *f = fopen(s, "wb");
	if (!f)
		perror(s), exit(2);
	return f;
}

// Game Boy: a PGM of 160 x ny, a pixel its GTIA luminance (0, its row's two greys, 14). 2600: a PPM, its colour in the palette;
// the low nibbles of red and green are the colour byte's own (hue, luminance), for a test to read back exactly
static void picture(void)
{
	char s[20];
	snprintf(s, sizeof s, "%05d.%s", fr, VCS ? "ppm" : "pgm");
	FILE *f = make(s);
	fprintf(f, VCS ? "P6\n160 %d\n255\n" : "P5\n160 %d\n14\n", cv.ny);
	for (int y = cv.y0; y < cv.y0 + cv.ny; y++)
		for (int x = 0; x < 160; x++) {
			int code = cv_row(y)[x >> 2] >> (6 - 2 * (x & 3)) & 3, c = ((uint8_t *)&cv.col[y])[code];
			if (VCS)
				fputc((act[3 * c] & 0xF0) | c >> 4, f), fputc((act[3 * c + 1] & 0xF0) | (c & 15), f), fputc(act[3 * c + 2], f);
			else
				fputc(c, f);
		}
	fclose(f);
}

int cv_frame(void)
{
	levels();
	const char *e = drawn();
	if (e)
		printf("FAIL frame %d: %s\n", fr, e), exit(1);
	if (*out) {
		fprintf(flog, "%d %08x %08x %d %08x %08x\n", fr, hash[0][0], hash[0][1], cv.k, hash[1][0], hash[1][1]);
		for (int i = 0; i <= VCS; i++)
			fwrite(cv.snd[i], 1, cv.k, fsnd);
		for (char *s = (char *)shots; *s; s += strspn(s, " "))
			if (strtol(s, &s, 10) == fr)
				picture();
	}
	alarm(5);		// (a core that stops making frames)
	return next();
}

int main(int c, char **v)		// ROM FRAMES MACH SCRIPT SHOTS OUTDIR PALETTE (run.sh)
{
	(void)c;
	uint32_t size = 0, n;
	uint8_t *flash = mmap(NULL, SLOTS * 512, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	FILE *f = fopen(v[1], "rb"), *p = fopen(v[7], "rb");
	if (!f || !p || fread(act, 1, 768, p) != 768)
		perror(v[1]), exit(2);
	memset(flash, 0xA5, SLOTS * 512);
	while (size < SLOTS * 512 && (n = fread(flash + SLOT(size >> 9) * 512, 1, 512, f)))
		size += n;
	mprotect(flash, SLOTS * 512, PROT_READ);		// a write to the ROM: SIGSEGV
	for (int i = 0; i < 3; i++) {		// a view's other bytes: past $B000's gap, the display list and the 6502's player from $BE10
		ASAN_POISON_MEMORY_REGION(tops[i] + 102 * 40, 4096 - 102 * 40);
		ASAN_POISON_MEMORY_REGION(tops[i] + NES_DL_AT, VID_WIN_SIZE - NES_DL_AT);
		ASAN_POISON_MEMORY_REGION(bots[i] + 47 * 40, NES_BOT_SIZE - 47 * 40);
	}
	frames = atoi(v[2]), mach = strtol(v[3], NULL, 16), script = v[4], shots = v[5], out = v[6];
	if (*out)
		flog = make("host.txt"), fsnd = make("sound.bin");
	if (getenv("SETTINGS") && *getenv("SETTINGS")) {		// (the cart's /SETTINGS.SAV: the filters)
		FILE *s = fopen(getenv("SETTINGS"), "rb");
		if (!s || fread(&set, sizeof set, 1, s) != 1)
			perror("SETTINGS"), exit(2);
		tone_set(tone.f);
	}
	alarm(5);
	const char *e = start((uintptr_t)flash, size);
	if (e) {
		printf("refused: %s\n", e);
		exit(strlen(e) > 30 ? 1 : 3);
	}
#if VCS
	const char *card = getenv("CARD");		// (a file that is the memory card, made if it isn't there)
	if (card && (f = fopen(card, "rb")))
		n = fread(ram, 1, sizeof ram, f), fclose(f);
	vcs_main();
	if (card && (f = fopen(card, "wb")))
		fwrite(ram, 1, sizeof ram, f), fclose(f);
#else
	if (getenv("BATTERY"))		// (the header alone, no frame)
		return printf("battery %u\n", (unsigned)gb_battery()), 0;
	gb_main();
#endif
	printf("%d frames, pictures %08x, sound %08x\n", fr, hash[0][0], hash[0][1]);
	if (!over)
		printf("FAIL: the core came back before a quit\n");
	return !over;
}
#endif
#endif
