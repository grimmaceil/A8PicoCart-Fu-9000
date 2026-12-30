/**
 * A music session's part of core 0 on the PC (run.sh): the firmware's own music.c, vis.c, the tunes' cores (trk/) and cvideo.c, its FatFs over a flash
 * image of mkflashfs.c's, given the inputs by the frame. A frame is a call of cv_frame: the rise from silence after the
 * start is session.h's, not in here (video_sim.mjs has it); a pause and ESC are the player's own (cv.own): ESC in SCRIPT the list, another the end.
 *   host IMG /TUNE.MOD FRAMES MACH SCRIPT OUT [N]		N: the menu's screen saver in its place, by the chance N
 * OUT, a record a frame: the picture as ANTIC reads it, 192 x 40 bytes; a word a line, mu_line's (PRIOR in bits 8-15, COLBK 16-23); mu.lines levels
 */
#include <stdio.h>
#include <stdlib.h>
#include "atari_cart.h"
#undef ov_load
#define ov_load(s)	((void)0)
#include "music.c"
#include "diskio.h"

// what is left of the arena behind the cores' static variables, which run.sh puts into the same section before it (.bss renamed): music.c clears
// those before an open, as on the cart. About the cart's size
uint8_t __mu_trk_end[76000] __attribute__((section("mu_trk"), aligned(8)));
void trk_steps(const uint8_t *b, uint32_t p, int step, int vol, int32_t *o, int n, uint32_t inv)
{
	for (; n--; ) { int i = p >> 16, x = (int8_t)b[i]; p += step; *o++ += (x + (p >> 16 == i ? 0 : ((int8_t)b[p >> 16] - x) * (int)((p & 0xffff) * inv >> 16) >> 16)) * vol; }
}
// trk_loop.S's work, the cores' mixing loop: o += the sample at p >> 16 (linear to the next) * vol, n times; kind: bit 0 of 16 bits, their high bytes, bit 1 unsigned
void trk_loop(const uint8_t *b, uint32_t p, int step, int vol, int32_t *o, int n, int kind)
{
	int s = kind & 1, u = kind & 2 ? 0x80 : 0;
	for (; n--; p += step) {
		uint32_t i = p >> 16 << s, j = i + 1 + s;
		int x = (int8_t)(b[i] ^ u), y = (int8_t)(b[j] ^ u);
		*o++ += (x + ((y - x) * (int)(p & 0xffff) >> 16)) * vol;
	}
}
FILINFO fno;
int is_valid_file(char *f) { char *e = strrchr(f, '.'); return e && (!strcasecmp(e, ".TXT") || !strcasecmp(e, ".XEX")); }	// (mod.txt is a text)
int is_text_file(char *f) { char *e = strrchr(f, '.'); return e && !strcasecmp(e, ".TXT"); }
int rd_file_read(void *f, uint32_t off, uint8_t *buf, uint32_t n) { UINT br; f_lseek(f, off); return f_read(f, buf, n, &br) == FR_OK ? (int)br : -1; }

uint8_t img[NUM_FLASH_SECTORS * 4096] __asm__("fs_map") __attribute__((aligned(8)));	// (mp3/mp3.h reads the map by its name) the flash from HW_FLASH_STORAGE_BASE on: the map, a sector's slot from byte 8 on (0: all zeros), then the slots
uint32_t flash_fs_sector_offset(uint32_t s) { return HW_FLASH_STORAGE_BASE + (img[8 + 2 * s] | img[9 + 2 * s] << 8) * 512; }
DSTATUS disk_initialize(BYTE p) { (void)p; return 0; }
DSTATUS disk_status(BYTE p) { (void)p; return 0; }
DRESULT disk_ioctl(BYTE p, BYTE c, void *b) { (void)p, (void)c, (void)b; return RES_OK; }
DRESULT disk_write(BYTE p, const BYTE *b, LBA_t s, UINT c) { (void)p, (void)b, (void)s, (void)c; return RES_WRPRT; }	// (no flash write in a session)
DRESULT disk_read(BYTE p, BYTE *b, LBA_t s, UINT c)
{
	(void)p;
	for (; c--; s++, b += 512) {
		uint32_t at = flash_fs_sector_offset(s) - HW_FLASH_STORAGE_BASE;
		at ? memcpy(b, img + at, 512) : memset(b, 0, 512);
	}
	return RES_OK;
}

static uint8_t win[3][VID_WIN_SIZE] __attribute__((aligned(8)));
static FILE *out;
static const char *script;
static int fr, frames;

int cv_frame(void)
{
	fwrite(mu_row(0), 40, 192, out), fwrite(mu_line, 4, 192, out), fwrite(cv.snd[0], 1, mu.lines, out);
	// the next frame's cv, as ns_frame fills it; SCRIPT's for it: "FRAME:p=XX" cv.pad from it on, "FRAME:k=XX" cv.key in it alone
	cv.top = win[(++fr + 1) % 3], cv.k = 0, cv.key = 0xFF;
	memset(cv.col, 0, sizeof cv.col);
	for (char *s = (char *)script; *s; s += strspn(s, " ")) {
		int f = strtol(s, &s, 10), what = s[1], v = strtol(s + 3, &s, 16);
		if (f == fr)
			*(what == 'k' ? &cv.key : &cv.pad) = v;
	}
	return fr == frames || cv.own > 1;
}

int main(int c, char **v)
{
	static FATFS fs;
	FILE *f = fopen(v[1], "rb");
	if (!f || !fread(img, 1, sizeof img, f) || !(out = fopen(v[6], "wb")))
		perror(v[1]), exit(2);
	f_mount(&fs, "", 1), set_load();		// (as game_open)
	mu.base = (uintptr_t)img, mu.rate = 15700, strcpy(mu.path, v[2]);		// (game_open)
	const char *m = NULL;
	if (c > 7)
		mu.page = 3, mu.tick = atoi(v[7]);
	else
		m = mus_open();
	if (m)
		printf("refused: %s\n", m), exit(3);
	printf("%s: \"%s\", \"%s\", %s, %d songs, %d voices\n", mu.path, mu.title, mu.author, mu.kind, mu.songs, mu.voices);
	cv_start(win[1], NULL), cv.raw[RAW_SKSTAT] = 0xFF, cv.mach = 0x80 | strtol(v[4], NULL, 16);		// (ns_open, game_run)
	frames = atoi(v[3]), script = v[5];
	mus_main();
	printf("%d frames, the last of %s, song %d\n", fr, mu.path, mu.song);
	return 0;
}
