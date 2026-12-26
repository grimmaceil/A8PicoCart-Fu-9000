/**
 * music.c on the PC: the session's part of a music session (FW/music.h) with a made-up core and made-up pictures, over the firmware's own
 * FatFs and a volume in memory. The levels, the names, the folder's order, the changes of tune, PAL. Run by tests/run_tests.sh.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "atari_cart.h"
#undef ov_load
#define ov_load(s)	((void)0)
#include "music.c"
#include "mp3/mp3.h"
#include "diskio.h"

// the arena's symbols (memmap_custom.ld's): a core's statics, then what is left
uint8_t blk[80000] __asm__("__mu_trk_start") __attribute__((aligned(8)));
__asm__(".globl __mu_trk_end, __arena_end, __mu_mos_start, __mu_mos_end, __mu_gbs_start, __mu_gbs_end, __mu_vgm_start, __mu_vgm_end, __mu_ay_start, __mu_ay_end, __mu_mp3_start, __mu_mp3_end, __mu_spc_start, __mu_spc_end\n.set __mu_spc_start, __mu_trk_start\n.set __mu_spc_end, __mu_trk_start + 4096\n.set __mu_mp3_start, __mu_trk_start\n.set __mu_mp3_end, __mu_trk_start + 4096\n.set __mu_vgm_start, __mu_trk_start\n.set __mu_vgm_end, __mu_trk_start + 4096\n.set __mu_ay_start, __mu_trk_start\n.set __mu_ay_end, __mu_trk_start + 4096\n.set __mu_gbs_start, __mu_trk_start\n.set __mu_gbs_end, __mu_trk_start + 4096\n.set __mu_mos_start, __mu_trk_start\n.set __mu_mos_end, __mu_trk_start + 4096\n.set __mu_trk_end, __mu_trk_start + 4096\n.set __arena_end, __mu_trk_start + 80000");
FILINFO fno;
int is_valid_file(char *f) { char *e = strrchr(f, '.'); return e && (!strcasecmp(e, ".TXT") || !strcasecmp(e, ".XEX")); }

static int bad;
#define CHECK(c, ...)	((c) ? (void)0 : (bad++, printf("FAIL %s:%d ", __func__, __LINE__), printf(__VA_ARGS__), puts("")))

// ---- the volume
#define N 30715
static BYTE disk[N][512];
uint16_t fs_map[4 + N];			// the drive's map: each sector where its number says
uint32_t flash_fs_sector_offset(uint32_t s) { return HW_FLASH_STORAGE_BASE + s * 512; }
DSTATUS disk_initialize(BYTE p) { (void)p; return 0; }
DSTATUS disk_status(BYTE p) { (void)p; return 0; }
DRESULT disk_read(BYTE p, BYTE *b, LBA_t s, UINT c) { (void)p; memcpy(b, disk[s], c * 512); return RES_OK; }
DRESULT disk_write(BYTE p, const BYTE *b, LBA_t s, UINT c) { (void)p; memcpy(disk[s], b, c * 512); return RES_OK; }
DRESULT disk_ioctl(BYTE p, BYTE c, void *b)
{
	(void)p;
	if (c == GET_SECTOR_COUNT) *(LBA_t *)b = N;
	if (c == GET_SECTOR_SIZE) *(WORD *)b = 512;
	if (c == GET_BLOCK_SIZE) *(DWORD *)b = 1;
	return RES_OK;
}
static void file(const char *path, const char *text)
{
	FIL f;
	UINT n;
	f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE), f_write(&f, text, strlen(text), &n), f_close(&f);
}

// ---- the made-up core: the file says what it does: S silent, E over in its first field, X refused, 2 two songs, else a sine of 440 Hz
static char does;
static int opens, songs, amp = 20000, starts;
static double ph;
const char *trk_open(uint8_t *ram, uint32_t n)
{
	CHECK(ram == blk + 4096 && n == 80000 - 4096 && !blk[0] && !blk[4095], "a core's memory");
	does = *mu_at(0);
	blk[0] = blk[4095] = 1;		// (a static left set: cleared before the next open)
	if (does == 'X')
		return "No";
	opens++, mu.songs = does == '2' ? 2 : 1, mu.len = 0xFFFF;
	return NULL;
}
void trk_song(int k) { starts++, songs = k, ph = 0; }
void trk_play(int32_t *out, int n)
{
	for (int i = 0; i < n; i++, ph += 440 * 2 * M_PI / mu.rate)
		out[i] = does == 'S' ? 1000 : 1000 + amp * sin(ph);
	mu.end = does == 'E';
}
const char *hvl_open(uint8_t *ram, uint32_t n) { return trk_open(ram, n); }
const char *mos_open(uint8_t *ram, uint32_t n) { return trk_open(ram, n); }
void mos_song(int k) { trk_song(k); }
void mos_play(int32_t *o, int n) { trk_play(o, n); }
const char *vgm_open(uint8_t *ram, uint32_t n) { return trk_open(ram, n); }
void vgm_song(int k) { trk_song(k); }
void vgm_play(int32_t *o, int n) { trk_play(o, n); }
const char *ay_open(uint8_t *ram, uint32_t n) { return trk_open(ram, n); }
void ay_song(int k) { trk_song(k); }
void ay_play(int32_t *o, int n) { trk_play(o, n); }
const char *spc_open(uint8_t *ram, uint32_t n) { return trk_open(ram, n); }
void spc_song(int k) { trk_song(k); }
void spc_play(int32_t *o, int n) { trk_play(o, n); }
const char *mp3_open(uint8_t *ram, uint32_t n) { return trk_open(ram, n); }
void mp3_song(int k) { trk_song(k); }
void mp3_play(int32_t *o, int n) { trk_play(o, n); }
const char *gbs_open(uint8_t *ram, uint32_t n) { return trk_open(ram, n); }
void gbs_song(int k) { trk_song(k); }
void gbs_play(int32_t *o, int n) { trk_play(o, n); }
void hvl_song(int k) { trk_song(k); }
void hvl_play(int32_t *out, int n) { trk_play(out, n); }

// ---- the pictures and the field: fields fr on, what the pads and the keys do in each
static int nexts, colours, fr, last, pal;
static uint8_t win[3][8192] __attribute__((aligned(4)));
static uint8_t (*pads)(int f), (*keys)(int f);
static uint8_t at_change;
void vis_open(void) { CHECK(cv.mach, "the machine is known to the pictures"); }
void vis_frame(void) { }
void vis_next(void) { nexts++; }
void vis_colour(void) { colours++; }
int cv_frame(void)
{
	CHECK(cv.k == (pal ? 312 : 262) && mu.lines == cv.k && mu.rate == (pal ? 15557 : 15700), "field %d has %d outputs at %d", fr, cv.k, mu.rate);
	for (int i = 0; i < cv.k; i++)
		CHECK(cv.snd[0][i] <= 60, "level %d", cv.snd[0][i]);
	CHECK(mu_line[MU_ROWS] == MU_TEXT && mu_line[MU_ROWS + MU_TROWS - 1] == MU_TEXT && cv.y0 == 24 && cv.ny == 192, "the text's lines");
	if (at_change && cv.snd[0][0] | cv.snd[0][cv.k - 1])		// (the field after the silent one: up from 0)
		CHECK(cv.snd[0][0] <= 1, "a tune starts at level %d", cv.snd[0][0]), at_change = 0;
	if (!(cv.snd[0][0] | cv.snd[0][99] | cv.snd[0][cv.k - 1]))
		at_change = 1;
	fr++;
	cv.pad = pads ? pads(fr) : 0, cv.key = keys ? keys(fr) : 0xFF;
	cv.top = win[fr % 3], cv.k = 0, memset(cv.col, 0, sizeof cv.col);
	return fr >= last;
}
static void run(const char *path, int fields, int is_pal)		// a session on path
{
	memset(&mu, 0, sizeof mu), memset(&cv, 0, sizeof cv);
	mu.base = (uintptr_t)disk, strcpy(mu.path, path);
	opens = starts = nexts = colours = fr = at_change = 0, last = fields, pal = is_pal;
	cv.top = win[0], cv.mach = pal ? VID_M_PAL_ANTIC : VID_M_NTSC_GTIA, cv.key = 0xFF;
	const char *m = mus_open();
	CHECK(!m, "%s: %s", path, m);
	mus_main();
}

static void level_quiet(void)			// -34 dB still fills the scale within a second
{
	int lo = 60, hi = 0;
	mu.lines = 262, mu.mean = 0, mu.peak = 0;
	for (int f = 0; f < 60; f++) {
		for (int i = 0; i < 262; i++)
			mu.mix[i] = 5000 + 655 * sin((f * 262 + i) * 0.176);
		mus_level();
		for (int i = 0; f == 59 && i < 262; i++)
			lo = cv.snd[0][i] < lo ? cv.snd[0][i] : lo, hi = cv.snd[0][i] > hi ? cv.snd[0][i] : hi;
	}
	CHECK(lo < 5 && hi > 55, "%d to %d", lo, hi);
}
static void level_never_clips(void)		// from silence to full scale and to the interface's most, 2^21: 0 to 60, the ends reached
{
	for (int a = 32767; a <= 1 << 21; a = a == 32767 ? 1 << 21 : a + 1) {
		int lo = 60, hi = 0;
		mu.lines = 312, mu.mean = 0, mu.peak = 0;
		for (int f = 0; f < 20; f++) {
			for (int i = 0; i < 312; i++)
				mu.mix[i] = f < 10 ? 0 : i / 20 & 1 ? a : -a;
			mus_level();
			for (int i = 0; i < 312; i++) {
				CHECK(f >= 10 || cv.snd[0][i] == 30, "silence is level %d", cv.snd[0][i]);
				lo = cv.snd[0][i] < lo ? cv.snd[0][i] : lo, hi = cv.snd[0][i] > hi ? cv.snd[0][i] : hi;
			}
		}
		CHECK(lo < 4 && hi == 60, "%d: %d to %d", a, lo, hi);		// (a square leans in a high-pass: one side reaches its end)
	}
}
static void names(void)
{
	static const struct { const char *n; int core; } t[] = {{"a.mod", C_TRK}, {"A.MOD", C_TRK}, {"mod.echoing", C_TRK}, {"MOD.a.b", C_TRK}, {"x.med", C_TRK},
		{"x.mmd1", C_TRK}, {"x.s3m", C_TRK}, {"x.xm", C_TRK}, {"x.it", C_TRK}, {"x.ahx", C_HVL}, {"thx.y", C_HVL}, {"x.hvl", C_HVL}, {"x.sid", C_MOS}, {"x.nsfe", C_MOS}, {"X.FC", C_MOS}, {"fc.x", 0}, {"sap.txt", 0}, {"mod.txt", 0}, {"mod.xex", 0},
		{"mod", 0}, {"MODERN.TX", 0}, {"model.dat", 0}, {"x.modx", 0}, {"nosuffix", 0}, {".mod", C_TRK}};
	for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
		CHECK(is_music_file(t[i].n) == t[i].core, "%s: %d", t[i].n, is_music_file(t[i].n));
}
typedef struct { char show[MENU_NAME_WIDTH + 1], alt[13]; } ent;
static int cmp(const void *a, const void *b) { int c = strcasecmp(((ent *)a)->show, ((ent *)b)->show); return c ? c : strcasecmp(((ent *)a)->alt, ((ent *)b)->alt); }
static void step_order(void)			// all the way round the folder, both ways, in the menu's order
{
	static ent e[400];
	char p[300];
	unsigned seed = 7;
	int c = 0;
	DIR d;
	f_mkdir("/ORDER");
	for (int i = 0; i < 305; i++) {
		seed = seed * 1103515245 + 12345;
		snprintf(p, sizeof p, "/ORDER/%s %u.%s", i & 1 ? "A quite long name, the same for many of them" : "tune", seed >> 22, i % 7 ? i & 2 ? "ahx" : "mod" : "txt");
		file(p, "A");
	}
	file("/ORDER/mod.hello", "A");
	f_opendir(&d, "/ORDER");
	while (f_readdir(&d, &fno) == FR_OK && fno.fname[0])
		if (is_music_file(fno.fname))
			menu_short_name(fno.fname, e[c].show), strcpy(e[c].alt, fno.altname[0] ? fno.altname : fno.fname), c++;
	f_closedir(&d);
	qsort(e, c, sizeof *e, cmp);
	for (int dir = 1; dir >= -1; dir -= 2) {
		snprintf(mu.path, sizeof mu.path, "/ORDER/%s", e[0].alt);
		for (int i = 1; i <= c; i++) {
			int want = ((dir * i) % c + c) % c;
			mus_step(dir);
			CHECK(!strcmp(mu.path + 7, e[want].alt), "step %d of %d: %s, not %s", i, dir, mu.path, e[want].alt);
		}
	}
}
static uint8_t right_held(int f) { return f >= 10 && f < 200 ? 0x10 : 0; }
static uint8_t up_once(int f) { return f == 10 ? 0x40 : 0; }
static uint8_t some_keys(int f) { return f == 5 ? 0x21 : f == 9 ? 0x12 : f == 12 ? 0x0C : f == 20 ? 0x07 : 0xFF; }
static void changes(void)
{
	f_mkdir("/A"), file("/A/a.mod", "A"), file("/A/b.mod", "X"), file("/A/c.mod", "X"), file("/A/d.ahx", "D");
	pads = right_held;					// a right held for 190 fields: one change, over the two refused
	run("/A/a.mod", 250, 0);
	CHECK(opens == 2 && does == 'D' && !strcmp(mu.path, "/A/D.AHX"), "held key: %d opens, %s", opens, mu.path);
	pads = NULL, keys = some_keys;		// SPACE and RETURN the picture, C the palette, * the next tune
	run("/A/a.mod", 60, 0);
	CHECK(nexts == 2 && colours == 1 && opens == 2, "keys: %d %d %d", nexts, colours, opens);
	keys = NULL;
	f_mkdir("/B"), file("/B/a.mod", "A"), file("/B/b.mod", "X"), pads = right_held;
	run("/B/a.mod", 100, 0);			// every other one refused: round to this one, once
	CHECK(opens == 2 && does == 'A', "all others refused: %d opens", opens);
	pads = NULL;
	f_mkdir("/C"), file("/C/a.mod", "S"), file("/C/b.mod", "B");
	run("/C/a.mod", 178, 0);			// silence: 3 seconds of it, then on
	CHECK(opens == 1, "silent: changed early");
	run("/C/a.mod", 190, 0);
	CHECK(opens == 2 && does == 'B', "silent: %d opens", opens);
	run("/C/a.mod", 160, 1);			// (PAL: 150 fields)
	CHECK(opens == 2 && does == 'B', "silent, PAL: %d opens", opens);
	f_mkdir("/D"), file("/D/a.mod", "E"), file("/D/b.mod", "E");
	run("/D/a.mod", 600, 0);			// over in the first field: 3 seconds each all the same (10 seconds: 4 tunes)
	CHECK(opens == 4, "short tunes: %d opens", opens);
	f_mkdir("/E"), file("/E/a.mod", "2"), pads = up_once;
	run("/E/a.mod", 30, 0);
	CHECK(opens == 1 && starts == 2 && songs == 1 && mu.song == 1, "the file's next song: %d %d", starts, songs);
	pads = NULL;
}
static void pal_first_field(void) { run("/A/a.mod", 5, 1), CHECK(mu.sec == 0 && mu.at == 5 * 312, "time %u", (unsigned)mu.at); }		// (the rest: cv_frame's checks)
static void file_list(void)				// a file in pieces: written in turn with another
{
	static BYTE buf[512];
	FIL f, g;
	UINT n;
	f_open(&f, "/BIG.MOD", FA_CREATE_ALWAYS | FA_WRITE), f_open(&g, "/OTHER", FA_CREATE_ALWAYS | FA_WRITE);
	for (int i = 0; i < 4096; i++) {
		memset(buf, i, 512), memcpy(buf, &i, 4), f_write(&f, buf, i == 4095 ? 300 : 512, &n);
		if (i % 3 == 0) f_write(&g, buf, 512, &n);
	}
	f_close(&f), f_close(&g);
	strcpy(mu.path, "/BIG.MOD"), mu.base = (uintptr_t)disk;
	CHECK(!mus_open() && mu.size == 4095 * 512 + 300, "a 2 MB file: %u", (unsigned)mu.size);
	for (int i = 0; i < 4096; i++)
		CHECK(!memcmp(mu_at(i * 512), &i, 4), "sector %d", i);
	uint8_t a[700];
	mu_read(a, 1000, 700);
	for (int i = 0; i < 700; i++)
		CHECK(a[i] == *mu_at(1000 + i), "mu_read at %d", i);
	CHECK(!strcmp(mu.title, "BIG.MOD"), "a file without a title: %s", mu.title);
	f_open(&f, "/BIG.MOD", FA_WRITE | FA_OPEN_APPEND), f_write(&f, buf, 512, &n), f_close(&f);
	CHECK(mus_open(), "over 2 MB taken");
	// an MP3 over 2 MB, by pieces of 2 KB: every sector of it, then one too many
	f_open(&f, "/BIG.MP3", FA_CREATE_ALWAYS | FA_WRITE), f_open(&g, "/OTHER2", FA_CREATE_ALWAYS | FA_WRITE);
	for (int i = 0; i < 16384; i++) {
		memcpy(buf, &i, 4), f_write(&f, buf, i == 16383 ? 300 : 512, &n);
		if (i % 9 == 0) f_write(&g, buf, 512, &n);
	}
	f_close(&f), f_close(&g);
	for (int i = 0; i < N; i++) fs_map[4 + i] = i;
	strcpy(mu.path, "/BIG.MP3");
	const char *m = mus_open();
	CHECK(!m && mu.size == 16383 * 512 + 300, "an 8 MB MP3: %s, %u", m, (unsigned)mu.size);
	for (int i = 0; i < 16384; i++)
		CHECK(!memcmp(mp3_at(i * 512), &i, 4), "an MP3's sector %d", i);
	f_open(&f, "/BIG.MP3", FA_WRITE | FA_OPEN_APPEND), f_write(&f, buf, 512, &n), f_close(&f);
	CHECK((m = mus_open()) && !strcmp(m, "Music: over 8 MB"), "over 8 MB: %s", m);
}
// opened as the menu does, by the 8.3 name: the core is the long name's, which also stands for a title
static void by_alias(void)
{
	static const struct { const char *n; int core; } t[] = {{"mod.echoing", C_TRK}, {"A long name.psid", C_MOS}, {"b.rsid", C_MOS}, {"thx.y and z", C_HVL}, {"Another long name.mod", C_TRK}, {"small.spc", C_SPC}};
	f_mkdir("/N");
	for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
		char p[40];
		FILINFO a;
		DIR d;
		sprintf(p, "/N/%s", t[i].n), file(p, "S");
		for (f_opendir(&d, "/N"); f_readdir(&d, &a) == FR_OK && a.fname[0] && strcmp(a.fname, t[i].n); ) ;
		f_closedir(&d);
		strcpy(mu.path, "/N/"), strcat(mu.path, a.altname[0] ? a.altname : a.fname), mu.base = (uintptr_t)disk;
		const char *m = mus_open();
		CHECK(!m && mu.core == t[i].core && !strcmp(mu.title, t[i].n), "%s by %s: %s, core %d, title %s", t[i].n, mu.path, m ? m : "opened", mu.core, mu.title);
	}
}
static void notes(void)
{
	CHECK(mu_note(440 * 16) == 69 && mu_note(4186) == 60 && mu_note(16 * 4186) == 108 && !mu_note(100), "%d %d %d", mu_note(440 * 16), mu_note(4186), mu_note(16 * 4186));
}

int main(void)
{
	static BYTE work[512];
	static FATFS fs;
	f_mkfs("", 0, work, sizeof work), f_mount(&fs, "", 1);
	cv.top = win[0];
	level_quiet(), level_never_clips(), names(), notes(), by_alias(), file_list(), step_order(), changes(), pal_first_field();
	puts(bad ? "test_music: FAIL" : "test_music (levels, names, notes, a file's list, the folder's order both ways, changes of tune, PAL): PASS");
	return !!bad;
}
