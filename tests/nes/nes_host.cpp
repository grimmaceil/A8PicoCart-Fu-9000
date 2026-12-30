// The NES emulator on the host (run_nes_host.sh): the firmware's core and nes_port.cpp driven through
// nes_video.h's C interface, as session.c drives them. The pads are let go but for Start at frames 310-319, and
// again every 300 frames (610-619, 910-919, ...: past a menu or a title into play, then a pause and play again; Task
// D3): a title screen is silent, so the game starts and plays its tune (the sound's peak). The game's file sectors are
// put at scattered places, read only, as the cart's flash file system may have them: a read that takes the file for
// one piece shows as a wrong picture or a fault, a store into them (the graphics ROM's, Task D2) a fault. The machine's lines (Task P2, nes_dlist: NTSC NES 8-231, 224; with pal,
// PAL's 0-238, 239), one to one, no blend. The checks: nes_frame called N times, a picture on every other one
// (FrameSkip 1); each picture's lines nes_y0 to nes_y0 + nes_ny - 1 once each and in order, none in a frame without
// one; 262 sound samples between two frames (one a scan line: ApuQual's third row). Printed: the peak sound value
// (nes_level's full scale, NES_RAW_FULL). Pictures at frames 120, every 300th (300: the title) and N - 1 (the game;
// each the last picture drawn; a run of 600 frames: 120, 300, 599), PGM, nes_ny rows: fNNN-a (field A, GTIA 9:
// luminance x 17), fNNN-b (field B, GTIA 10: code x 34), fNNN-hip (160 colour clocks: the two mixed as the eye sees
// HIP). And all of it, to compare two builds byte for byte (Task B3: a change meant to keep the picture and sound):
// pic.raw, every picture's A then B (nes_ny x 40 bytes each, in order), and snd.raw, every sample (int16, the host's
// byte order), and with SETTINGS=a cart's /SETTINGS.SAV lev.raw, the levels of them through its filters (0-60, session.h's: nes_level, tone_frame).
// aspect: the aspect view (nes_aspect, the session's key Z) from the first picture on: 256 columns to 128 (nes_line2, nes_pack2).
// Usage: nes_host game.nes N OUTDIR [pal] [aspect]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "nes_video.h"
#include "cvideo.h"
#include "save.h"

static uint8_t A[240][40], B[240][40];	// the latest picture's two fields by NES line, as nes_pack makes them for the Atari
static int N, frames, pictures, next, badline, snd, badsnd, peak;
static const char *dir;
static FILE *pics, *snds, *levs;			// pic.raw, snd.raw, lev.raw
static int32_t mean;					// (nes_level's)
static tone_t tone;

void *nes_alloc(unsigned n) { return calloc(1, n); }

// next: the line due (nes_y0 at a frame's start)
static void row(int y) { badline += y != next, next = y + 1; }
void nes_line(int y, const uint16_t *px) { row(y), nes_pack(px, A[y], B[y]); }
void nes_line2(int y, const uint16_t *px) { row(y), nes_pack2(px, A[y], B[y]); }

void nes_sound(int raw)
{
	snd++;
	if (raw > peak)
		peak = raw;
	int16_t s = raw;					// (at most 9,375: nes_video.h)
	fwrite(&s, 2, 1, snds);
	if (cv.k < VID_LINES)
		cv.smp[cv.k++] = nes_level(&mean, raw);
}

// pixel i of a field's row: two a byte, high nibble left
static int nib(const uint8_t *row, int i) { return row[i >> 1] >> (i & 1 ? 0 : 4) & 15; }

static void pgm(const char *what, int w, const uint8_t *p)
{
	char name[1024];
	snprintf(name, sizeof name, "%s/f%03d-%s.pgm", dir, frames, what);
	FILE *f = fopen(name, "wb");
	fprintf(f, "P5\n%d %d\n255\n", w, nes_ny);
	fwrite(p, w, nes_ny, f);
	fclose(f);
}

int nes_frame(uint8_t pad[2], int drawn)
{
	pad[0] = frames >= 310 && (frames - 310) % 300 < 10 ? 8 : 0;	// Start (bit 3)
	pad[1] = 0;
	badline += next != (drawn ? nes_y0 + nes_ny : nes_y0);	// a picture ends with its last line; a frame without one has none
	next = nes_y0;
	badsnd += frames && abs(snd - 262) > 1;	// the first frame comes 242 lines in
	snd = 0;
	tone_frame(&tone);
	if (levs)
		fwrite(cv.snd[0], 1, cv.k, levs);
	cv.k = 0;
	pictures += drawn;
	if (drawn)
		fwrite(A[nes_y0], 40, nes_ny, pics), fwrite(B[nes_y0], 40, nes_ny, pics);
	if (frames == 120 || (frames && frames % 300 == 0) || frames == N - 1) {
		static uint8_t a[240][80], b[240][80], h[240][160];
		for (int r = 0; r < nes_ny; r++)
			for (int x = 0; x < 160; x++) {
				const uint8_t *ra = A[nes_y0 + r], *rb = B[nes_y0 + r];
				if (x < 80)
					a[r][x] = nib(ra, x) * 17, b[r][x] = nib(rb, x) * 34;
				// colour clock x: field A's pixel x >> 1 and field B's (x - 1) >> 1 (GTIA 10 shows its pixels a clock
				// to the right: its first clock is border), a code c luminance 2c
				h[r][x] = (nib(ra, x >> 1) + (x ? 2 * nib(rb, (x - 1) >> 1) : 0)) * 17 / 2;
			}
		pgm("a", 80, a[0]);
		pgm("b", 80, b[0]);
		pgm("hip", 160, h[0]);
	}
	return ++frames == N;
}

int main(int argc, char **argv)
{
	static uint8_t file[NES_FILE_MAX + 1];
	FILE *f = fopen(argv[1], "rb");
	unsigned len = fread(file, 1, sizeof file, f);
	fclose(f);
	N = atoi(argv[2]);
	dir = argv[3];
	char name[1024];
	snprintf(name, sizeof name, "%s/pic.raw", dir);
	pics = fopen(name, "wb");
	snprintf(name, sizeof name, "%s/snd.raw", dir);
	snds = fopen(name, "wb");
	if (const char *s = getenv("SETTINGS")) {
		snprintf(name, sizeof name, "%s/lev.raw", dir);
		levs = fopen(name, "wb");
		FILE *g = fopen(s, "rb");
		if (!g || fread(&set, sizeof set, 1, g) != 1)
			return perror(s), 2;
		fclose(g), tone_set(tone.f);
	}
	if (const char *m = nes_check(file, len))
		return printf("nes_host: %s\n", m), 1;
	uint8_t d[NES_DL_MAX];
	bool pal = false;
	for (int i = 4; i < argc; i++)
		pal |= !strcmp(argv[i], "pal"), nes_aspect |= !strcmp(argv[i], "aspect");
	nes_dlist(d, pal);		// (the machine's lines: InfoNES draws them, frame 0 too)
	next = nes_y0;
	// sector k (512 bytes, the last holds 16) at slot 2 (ns - 1 - k) of one block (the list's form, the cart's: a
	// slot a 512-byte step from base): reverse order, a slot of zeros after each; then read only, as the cart's flash
	// (the program and the graphics are read in place: a store through a ROM word faults)
	unsigned ns = (len + 511) / 512;
	uint8_t *at = (uint8_t *)mmap(NULL, ns * 1024, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	static uint16_t list[NES_SECTORS];
	for (unsigned k = 0; k < ns; k++) {
		list[k] = 2 * (ns - 1 - k);
		memcpy(at + 512 * list[k], file + 512 * k, len - 512 * k < 512 ? len - 512 * k : 512);
	}
	mprotect(at, ns * 1024, PROT_READ);
	memset(file + 16, 0, len - 16);		// the file in one piece is gone but its header: a read past it shows
	if (nes_start(file, list, (uintptr_t)at))
		return puts("nes_host: nes_start failed"), 1;
	nes_main();
	int ok = frames == N && pictures == N / 2 && !badline && !badsnd;
	printf("nes_host: %d frames, %d pictures; line faults %d, sound count faults %d; peak sound %d\n"
		"nes_host: pictures %s/f120-*.pgm, f300-*.pgm (every 300th), f%03d-*.pgm\nnes_host: %s\n",
		frames, pictures, badline, badsnd, peak, dir, N - 1, ok ? "PASS" : "FAIL");
	return !ok;
}
