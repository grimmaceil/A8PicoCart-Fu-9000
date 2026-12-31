/**
 * music.c on the PC: the session's part of a music session (FW/music.h) with a made-up core and made-up pictures, over the firmware's own
 * FatFs and a volume in memory. The levels, the filters, the names, the folder's order, the controls, the screen saver, PAL. Run by tests/run_tests.sh.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "atari_cart.h"
#undef ov_load
#define ov_load(s)	((void)0)
#include "music.c"
#include "list.c"
#include "reader.c"
#include "mp3/mp3.h"
#include "diskio.h"

// the arena's symbols (memmap_custom.ld's): a core's statics, then what is left
uint8_t blk[80000] __asm__("__mu_trk_start") __attribute__((aligned(8)));
__asm__(".globl __mu_trk_end, __arena_end, __mu_mos_start, __mu_mos_end, __mu_gbs_start, __mu_gbs_end, __mu_vgm_start, __mu_vgm_end, __mu_ay_start, __mu_ay_end, __mu_mp3_start, __mu_mp3_end, __mu_spc_start, __mu_spc_end\n.set __mu_spc_start, __mu_trk_start\n.set __mu_spc_end, __mu_trk_start + 4096\n.set __mu_mp3_start, __mu_trk_start\n.set __mu_mp3_end, __mu_trk_start + 4096\n.set __mu_vgm_start, __mu_trk_start\n.set __mu_vgm_end, __mu_trk_start + 4096\n.set __mu_ay_start, __mu_trk_start\n.set __mu_ay_end, __mu_trk_start + 4096\n.set __mu_gbs_start, __mu_trk_start\n.set __mu_gbs_end, __mu_trk_start + 4096\n.set __mu_mos_start, __mu_trk_start\n.set __mu_mos_end, __mu_trk_start + 4096\n.set __mu_trk_end, __mu_trk_start + 4096\n.set __arena_end, __mu_trk_start + 80000");
FILINFO fno;
int is_valid_file(char *f) { char *e = strrchr(f, '.'); return e && (!strcasecmp(e, ".TXT") || !strcasecmp(e, ".XEX")); }
int is_text_file(char *f) { char *e = strrchr(f, '.'); return e && !strcasecmp(e, ".TXT"); }
int rd_file_read(void *f, uint32_t off, uint8_t *buf, uint32_t n) { UINT br; f_lseek(f, off); return f_read(f, buf, n, &br) == FR_OK ? (int)br : -1; }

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
static int opens, songs, amp = 20000, starts, skips, ending = 0x7FFFFFFF;	// (skips: calls unheard; ending: outputs after which the tune is over and silent)
static uint32_t made;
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
void trk_song(int k) { starts++, songs = k, ph = 0, made = 0; }
void trk_play(int32_t *out, int n)
{
	CHECK(out == mu.mix && n == mu.lines, "a field");
	skips += mu.skip, made += n;
	for (int i = 0; i < n && !mu.skip; i++, ph += 440 * 2 * M_PI / mu.rate)
		out[i] = does == 'S' || (int)made > ending ? 1000 : 1000 + amp * sin(ph);
	mu.end = does == 'E' || (int)made > ending;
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

// ---- the pictures and the field. SCRIPT, as host.c's: "FIELD:p=XX" cv.pad from it on, "FIELD:k=XX" cv.key in it alone, "FIELD:h=XX" a key held from it on (FF: up)
static int nexts, colours, fr, last, pal, eqs, fields;
static uint8_t win[3][8192] __attribute__((aligned(4)));
static const char *script = "";
static void (*look)(int f);			// a field as the Atari gets it
static uint8_t at_change;
static unsigned looks;
static int anys;
void vis_open(unsigned n) { looks = n, memset(mu.vis, 0, sizeof mu.vis); CHECK(cv.mach, "the machine is known to the pictures"); }
void vis_any(unsigned r) { looks = 0x10000 | (r & 0xFFFF), anys++, memset(mu.vis, 0x5A, sizeof mu.vis); }
unsigned vis_look(void) { return 0x203; }
void vis_frame(void) { fields++; if (fr & 1) mu_line[0] = mu_line[5] = mu_line[102] = MU_FINE(0x9A, 0x94); }	// (three fine lines in every other field)
void vis_eq(void) { eqs++; CHECK(mu.rows == MU_ROWS - MU_PANEL, "sliders in the screen saver"); }
void vis_next(int dir) { nexts += dir; }
void vis_colour(int dir) { colours += dir; }
const char *vis_name(int c) { return c ? "Rainbow" : "Equalizer"; }
int cv_frame(void)
{
	CHECK(cv.k == (pal ? 312 : 262) && mu.lines == cv.k && mu.rate == (pal ? 15557 : 15700), "field %d has %d outputs at %d", fr, cv.k, mu.rate);
	for (int i = 0; i < cv.k; i++)
		CHECK(cv.snd[0][i] <= 60, "level %d", cv.snd[0][i]);
	CHECK(cv.y0 == 24 && cv.ny == 192 && (mu.rows == MU_ROWS ? !mu_line[MU_ROWS - 1] : mu_line[mu.rows] == MU_TEXT && mu_line[MU_ROWS - 1] == MU_TEXT), "the text's lines");
	for (int i = 0; i < MU_ROWS; i++) {		// each line's ANTIC mode in the list: 32 lines down, addresses at lines 0 and 102
		int m = ((uint8_t *)cv.top)[NES_DL_AT + 3 + i + 2 * (i > 0) + 2 * (i > 102)] & 15;
		CHECK(m == (mu_line[i] >> 12 & 1 ? 14 : 15), "field %d line %d is of mode %d", fr, i, m);
	}
	if (at_change && cv.snd[0][0] | cv.snd[0][cv.k - 1])		// (the field after the silent one: up from 0)
		CHECK(cv.snd[0][0] <= 1, "a tune starts at level %d", cv.snd[0][0]), at_change = 0;
	if (!(cv.snd[0][0] | cv.snd[0][99] | cv.snd[0][cv.k - 1]))
		at_change = 1;
	if (look)
		look(fr);
	fr++;
	cv.key = 0xFF;
	for (char *s = (char *)script; *s; s += strspn(s, " ")) {
		int f = strtol(s, &s, 10), what = s[1], v = strtol(s + 3, &s, 16);
		if (f == fr) {
			if (what == 'p') cv.pad = v;
			else cv.key = v;
			if (what == 'h') cv.raw[RAW_KBCODE] = v, cv.raw[RAW_SKSTAT] = v == 0xFF ? 0xFF : 0xFB;
		}
	}
	cv.top = win[fr % 3];
	if (mu.page < 2)					// (a list is drawn into each of the three once)
		memset(cv.top, 0, 8192);
	cv.k = 0, memset(cv.col, 0, sizeof cv.col);
	return fr >= last || cv.own == 2;
}
static void start(const char *path, int most, int is_pal, const char *s)
{
	memset(&mu, 0, sizeof mu), memset(&cv, 0, sizeof cv);
	mu.base = (uintptr_t)disk, strcpy(mu.path, path), script = s;
	opens = starts = nexts = colours = fr = at_change = eqs = fields = skips = anys = 0, last = most, pal = is_pal;
	cv.top = win[0], cv.mach = pal ? VID_M_PAL_ANTIC : VID_M_NTSC_GTIA, cv.key = cv.raw[RAW_SKSTAT] = 0xFF;
}
static void run(const char *path, int most, int is_pal, const char *s)		// a session on path
{
	start(path, most, is_pal, s);
	const char *m = mus_open();
	CHECK(!m, "%s: %s", path, m);
	mus_main();
}
static const char *text_at(int y, int inv)		// 36 characters from line y on as text; inv: their inverse part alone
{
	static char t[37];
	const uint8_t *q = (uint8_t *)mu_row(y) + 2;
	for (int i = 0; i < 36; i++) {
		int x = -(q[i - 40] & 1), c = 94;
		while (c && ({ int d = 0; for (int y = 0; y < 8; y++) d |= (q[i + 40 * y] ^ x ^ font8[c][y]) & 255; d; }))
			c--;
		t[i] = inv && !x ? ' ' : c + 32;
	}
	int n = 36;
	while (n && t[n - 1] == ' ') n--;
	t[n] = 0;
	return t;
}
static const char *text(int r, int inv) { return text_at(MU_ROWS - MU_PANEL + 1 + 9 * r, inv); }		// the panel's row r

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
// what the levels were before there were filters (v0.4.2.12's mus_level): with everything off or flat they still are, to the bit
static void old_level(const int32_t *in, uint8_t *out, int n, int32_t *mean, int32_t *peak)
{
	int32_t m = *peak ? *mean : in[0] << 8, top = 0, p = *peak - (*peak >> 10), x[VID_LINES];
	for (int i = 0; i < n; i++) {
		x[i] = in[i] - (m >> 8), m += x[i];
		top = abs(x[i]) > top ? abs(x[i]) : top;
	}
	*mean = m, p = p < 512 ? 512 : p, *peak = p = top > p ? top : p;
	int s = p >> 15 ? 17 - __builtin_clz(p) : 0, g = (30 << 16) / (p >> s);
	for (int i = 0; i < n; i++)
		out[i] = 30 + (((x[i] >> s) * g + 0x8000) >> 16);
}
static void baseline(void)
{
	unsigned seed = 5;
	for (int on = 0; on < 2; on++) {			// (the equalizer off with its sliders up; on and flat)
		int32_t mean = 0, peak = 0;
		uint8_t want[VID_LINES];
		memset(&mus_set, 0, sizeof mus_set), mus_set.on = on, mus_set.eq[2] = on ? 0 : 6;
		memset(&mu, 0, sizeof mu), mu.lines = 262, mus_filters(), mu.fast = 0;
		for (int f = 0; f < 200; f++) {
			for (int i = 0; i < 262; i++)
				seed = seed * 1103515245 + 12345, mu.mix[i] = 3000 + (int)(seed >> 16 & 0x7FFF) * (f / 20 % 5) - 900 * (f & 3);
			old_level(mu.mix, want, 262, &mean, &peak), mus_level();
			CHECK(!memcmp(want, cv.snd[0], 262), "field %d: other levels than before", f);
		}
	}
	memset(&mus_set, 0, sizeof mus_set);
}
static double gain(double hz, double a)		// a sine through mus_level's filters: dB, after they have settled
{
	double e = 0, q = 0;
	memset(&mu, 0, sizeof mu), mu.lines = 262, mu.rate = 15700, mus_filters();
	for (int f = 0; f < 90; f++) {
		for (int i = 0; i < 262; i++)
			mu.mix[i] = lrint(a * sin((f * 262. + i) * 2 * M_PI * hz / 15700));
		mus_level();
		for (int i = 0; f >= 30 && i < 262; i++)
			e += (double)mu.mix[i] * mu.mix[i], q += a * a / 2;
	}
	return 10 * log10(e / q + 1e-12);
}
static void filters(void)
{
	static const double at[7] = {40, 125, 250, 500, 1000, 2000, 6000};
	double worst = 0, g;
#define NEAR(what, want, by) (g = what, worst = fmax(worst, fabs(g - (want))), CHECK(fabs(g - (want)) <= by, "%s: %.1f dB, not %.1f", #what, g, (double)(want)))
	memset(&mus_set, 0, sizeof mus_set), mus_set.on = 1;
	for (int b = 0; b < 7; b++)
		for (int l = -6; l <= 6; l += 3) {
			mus_set.eq[b] = l;
			NEAR(gain(at[b], 20000), 2 * l, 1.3);
			NEAR(gain(at[b], 300), 2 * l, 1.5);				// (-40 dB: the integers' noise doesn't fill it)
			for (int k = 0; k < 7; k++)						// two octaves away and more: next to nothing
				if (abs(k - b) > 2)
					NEAR(gain(at[k], 20000), 0, 1.3);
			mus_set.eq[b] = 0;
		}
	mus_set.high = 8;										// 500 Hz, 12 dB an octave
	NEAR(gain(500, 20000), -3, .5), NEAR(gain(3000, 20000), 0, .5), NEAR(gain(125, 20000), -24, 1.5);
	mus_set.high = 1;
	NEAR(gain(40, 20000), -3.3, .7), NEAR(gain(200, 20000), 0, .5);
	mus_set.high = 0, mus_set.low = 7;						// 1 kHz
	NEAR(gain(1000, 20000), -3, .5), NEAR(gain(200, 20000), 0, .5), CHECK(gain(4000, 20000) < -23, "low pass");
	mus_set.low = 1;
	NEAR(gain(6000, 20000), -3, .5), NEAR(gain(2000, 20000), 0, .5);
	// everything up, from the interface's loudest: the levels stay in their 60, both ends are reached, no number runs over (it would leave the sine's shape)
	memset(mus_set.eq, 6, 7), mus_set.low = 0, mus_set.high = 0;
	for (int k = 0; k < 7; k++) {
		int lo = 60, hi = 0;
		g = gain(at[k], 1 << 21);
		for (int i = 0; i < 262; i++)
			CHECK(cv.snd[0][i] <= 60, "level %d", cv.snd[0][i]), lo = cv.snd[0][i] < lo ? cv.snd[0][i] : lo, hi = cv.snd[0][i] > hi ? cv.snd[0][i] : hi;
		CHECK(at[k] < 100 || (lo < 3 && hi > 57), "%g Hz at its loudest: %d to %d", at[k], lo, hi);
		CHECK(g > -9 && g < 8, "%g Hz at its loudest: %.1f dB", at[k], g);
	}
	memset(&mus_set, 0, sizeof mus_set);
	printf("  filters: at most %.1f dB off\n", worst);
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
static void changes(void)
{
	f_mkdir("/A"), file("/A/a.mod", "A"), file("/A/b.mod", "X"), file("/A/c.mod", "X"), file("/A/d.ahx", "D");
	run("/A/a.mod", 250, 0, "10:p=10 200:p=0");		// a right held for 190 fields: one change, over the two refused
	CHECK(opens == 2 && does == 'D' && !strcmp(mu.path, "/A/D.AHX"), "held: %d opens, %s", opens, mu.path);
	run("/A/a.mod", 60, 0, "5:k=21 9:k=12 12:k=C 20:k=7");	// SPACE and RETURN the picture, C the palette, * the next tune
	CHECK(nexts == 2 && colours == 1 && opens == 2, "keys: %d %d %d", nexts, colours, opens);
	f_mkdir("/B"), file("/B/a.mod", "A"), file("/B/b.mod", "X");
	run("/B/a.mod", 100, 0, "10:p=10");	// every other one refused: round to this one, once
	CHECK(opens == 2 && does == 'A', "all others refused: %d opens", opens);
	f_mkdir("/C"), file("/C/a.mod", "S"), file("/C/b.mod", "B");
	run("/C/a.mod", 178, 0, "");		// silence: 3 seconds of it, then on
	CHECK(opens == 1, "silent: changed early");
	run("/C/a.mod", 190, 0, "");
	CHECK(opens == 2 && does == 'B', "silent: %d opens", opens);
	run("/C/a.mod", 160, 1, "");		// (PAL: 150 fields)
	CHECK(opens == 2 && does == 'B', "silent, PAL: %d opens", opens);
	f_mkdir("/D"), file("/D/a.mod", "E"), file("/D/b.mod", "E");
	run("/D/a.mod", 600, 0, "");		// over in the first field: 3 seconds each all the same (10 seconds: 4 tunes)
	CHECK(opens == 4, "short tunes: %d opens", opens);
	f_mkdir("/E"), file("/E/a.mod", "2");
	run("/E/a.mod", 30, 0, "3:p=80 4:p=0 5:p=80 6:p=0 7:p=80 8:p=0 10:p=10");		// down to the time, to the loop, to the file's tune, right
	CHECK(opens == 1 && starts == 2 && songs == 1 && mu.song == 1 && mu.sel == K_TUNE, "the file's next song: %d %d", starts, songs);
}
static void pal_first_field(void) { run("/A/a.mod", 5, 1, ""), CHECK(mu.sec == 0 && mu.at == 5 * 312, "time %u", (unsigned)mu.at); }		// (the rest: cv_frame's checks)

// down goes through the controls and round, the tune's left out where the file has one, up comes back; the one in hand is inverse; left and right change it
static char seen[12][37], whole[7][37];
static void marks(int f)
{
	if (f % 4 == 3 && f / 4 < 12)
		for (int r = 0; r < 7; r++)
			if (strspn(text(r, 1), " ") < strlen(text(r, 1)))
				strcpy(seen[f / 4], text(r, 1) + strspn(text(r, 1), " "));
	for (int r = 0; r < 7; r++)
		strcpy(whole[r], text(r, 0));
}
static void panel(void)
{
	static const char *want[] = {"a.mod", "0:00", "Loop Off", "Phosphor saver 10m", "EQ Off", "High pass Off", "Low pass Off", "Picture Equalizer", "Colors Rainbow", "a.mod"};
	look = marks;
	run("/A/a.mod", 48, 0, "4:p=80 5:p=0 8:p=80 9:p=0 12:h=F 13:h=FF 16:p=80 17:p=0 20:p=80 21:p=0 24:p=80 25:p=0 28:p=80 29:p=0 32:p=80 33:p=0 36:p=80 37:p=0 40:p=40 41:p=0 44:h=8E 45:h=FF");	// (h=8E: the up key with CTRL)
	for (int i = 0; i < 10; i++)
		CHECK(!strcmp(seen[i], want[i]), "control %d: \"%s\"", i, seen[i]);
	CHECK(!strcmp(seen[10], "Colors Rainbow") && !strcmp(seen[11], "Picture Equalizer"), "up: \"%s\", \"%s\"", seen[10], seen[11]);
	CHECK(opens == 1 && !nexts && !colours, "a control picked is not a change");
	run("/E/a.mod", 72, 0, "4:p=40 5:p=0 8:p=20 9:p=0 12:p=40 13:p=0 16:p=10 17:p=0 20:p=40 21:p=0 24:p=10 25:p=0 28:p=10 29:p=0 32:p=40 33:p=0 36:p=20 37:p=0 40:p=40 41:p=0 44:p=10 45:p=0 48:p=40 49:p=0 52:p=10 53:p=0 56:p=40 57:p=0 60:p=40 61:p=0 64:p=10 65:p=0");
	CHECK(colours == -1 && nexts == 1 && mus_set.low == 2 && !mus_set.high && mus_set.on && mus_set.saver == 3 && mus_set.loop, "from below: %d %d %d %d %d %d %d", colours, nexts, mus_set.low, mus_set.high, mus_set.on, mus_set.saver, mus_set.loop);
	CHECK(strstr(whole[3], "       0:01 Loop On"), "the time's row: \"%s\"", whole[3]);
	CHECK(!strcmp(whole[4], "Tune 1/2          Phosphor saver 15m") && !strcmp(whole[5], "EQ On  High pass Off   Low pass 5kHz") && !strcmp(whole[6], "Picture Equalizer     Colors Rainbow"), "\"%s\" \"%s\" \"%s\"", whole[4], whole[5], whole[6]);
	memset(&mus_set, 0, sizeof mus_set);
	f_mkdir("/L"), file("/L/A name of a good many more characters than a line has.mod", "A");
	strcpy(mu.path, "/L/x"), mu.path[3] = 0;
	DIR d;
	f_opendir(&d, "/L"), f_readdir(&d, &fno), f_closedir(&d);
	char p[20];
	sprintf(p, "/L/%s", fno.altname);
	run(p, 60, 0, "");
	CHECK(!strcmp(whole[0], "A name of a good many more character"), "a long name's start: \"%s\"", whole[0]);
	run(p, 300, 0, "");
	CHECK(!strcmp(whole[0], "any more characters than a line has.mod" + 3), "a long name's end: \"%s\"", whole[0]);
	look = NULL;
}
// ten seconds after the last control the text goes; fire is the next picture there and no more; anything else wakes and does nothing else, held or not; ten
// minutes on the picture is turned; ESC too only wakes
static int slept, woke;
static void sleeps(int f)
{
	if (mu.rows == MU_ROWS && !slept) slept = f;
	if (mu.rows < MU_ROWS && slept && !woke) woke = f;
}
static void saver(void)
{
	look = sleeps, mus_set.loop = 1;
	slept = woke = 0, run("/A/a.mod", 1400, 0, "100:p=80 101:p=0 760:p=1 770:p=0 780:k=21 900:p=10 1100:p=0");
	CHECK(slept == 700, "asleep in field %d", slept);
	CHECK(nexts == 2 && woke == 900, "fire in the screen saver: %d pictures, awake in %d", nexts, woke);
	CHECK(opens == 1 && !mu.seek && mu.sel == K_TIME, "waking changed something: %d opens, control %d", opens, mu.sel);
	slept = woke = 0, run("/A/a.mod", 700, 1, "600:k=1C");
	CHECK(slept == 500 && woke == 600 && fr == 700, "PAL: asleep %d, ESC wakes %d, ends %d", slept, woke, fr);
	slept = woke = 0, run("/A/a.mod", 610 * 60 + 91, 0, "");
	CHECK(mu.roll == 3, "ten minutes on: %d lines up", mu.roll);
	run("/A/a.mod", 610 * 60 + 91, 0, "36650:k=12");
	CHECK(!mu.roll && !colours && mu.rows < MU_ROWS, "awake again: %d lines up, %d colours", mu.roll, colours);
	mus_set.saver = 2, run("/A/a.mod", 310 * 60 + 91, 0, "");
	CHECK(mu.roll == 3, "5 minutes: %d lines up", mu.roll);
	mus_set.saver = 7, run("/A/a.mod", 3610 * 60 - 60, 0, "");
	CHECK(!mu.roll && mu.rows == MU_ROWS, "60 minutes, not yet: %d lines up", mu.roll);
	run("/A/a.mod", 3610 * 60 + 91, 0, "");
	CHECK(mu.roll == 3 || mu.roll == 4, "60 minutes: %d lines up", mu.roll);	// (mu.tick, 16 bits, comes round in it: a step half a second early)
	mus_set.saver = 1;			// the phosphor saver off: 20 minutes on nothing has moved and all sleeps on
	run("/A/a.mod", 1200 * 60, 0, "");
	CHECK(!mu.roll && mu.rows == MU_ROWS, "switched off: %d lines up, %d rows", mu.roll, mu.rows);
	look = NULL, mus_set.loop = 0;
	mus_set.saver = 0, run("/A/a.mod", 30, 0, "4:p=80 5:p=0 7:p=80 8:p=0 10:p=80 11:p=0 14:p=10 15:p=0 17:p=10 18:p=0 20:p=10 21:p=0");		// (kept with the power off: test_save's)
	CHECK(mus_set.saver == 5, "10, 15, 20, 30 minutes: %d", mus_set.saver);
	mus_set.saver = 0;
}
// the time: right and left 10 seconds each, held ever more, nothing before both are let go; on the way nothing is heard and most of it is only skipped
static int heard;
static void hears(int f) { (void)f; heard += cv.snd[0][0] != cv.snd[0][131]; }
static void seek(void)
{
	run("/A/a.mod", 40, 0, "4:p=80 5:p=0 10:p=10 13:p=0");
	CHECK(mu.sec == 10 && starts == 1 && skips > 500 && skips < 545, "on: %d s, %d starts, %d skipped", mu.sec, starts, skips);
	run("/A/a.mod", 80, 0, "4:p=80 5:p=0 10:p=10 13:p=0 40:p=20 42:p=0");
	CHECK(mu.sec == 0 && starts == 2 && !mu.seek, "back: %d s, %d starts", mu.sec, starts);
	run("/A/a.mod", 280, 0, "4:p=80 5:p=0 10:h=7 100:h=FF 160:p=20 161:p=0");		// at once, after 36 fields, then every 6: 1 + 9 steps; then back by one
	CHECK(starts == 2 && mu.to == 90 && mu.sec >= 90 && mu.sec <= 93, "held: %d s, %d starts", mu.sec, starts);
	look = hears, heard = 0;
	run("/A/a.mod", 60, 0, "4:p=80 5:p=0 10:p=10 13:p=0");
	CHECK(heard == 60 - 4, "heard in %d of 60 fields", heard);		// (10 seconds: 5 fields, the first goes down to silence)
	look = NULL;
}
static void loops(void)
{
	mus_set.loop = 1, ending = 15700 * 5;		// over and silent after 5 seconds: again at once
	run("/D/a.mod", 60 * 11, 0, "");
	CHECK(opens == 1 && starts == 3, "a tune that stops: %d opens, %d starts", opens, starts);
	ending = 0x7FFFFFFF;
	run("/D/a.mod", 60 * 200, 0, "");			// over from its first field and never silent: on and on, past 3 minutes
	CHECK(opens == 1 && starts == 1 && mu.sec == 200, "a tune that goes on: %d opens, %d starts, %d s", opens, starts, mu.sec);
	mus_set.loop = 0;
}
static uint8_t still;
static void silent(int f) { still = f >= 12 && f < 700 ? still | cv.snd[0][0] | cv.snd[0][200] : still; }
static void pause_and_esc(void)
{
	look = silent, still = 0;
	run("/A/a.mod", 800, 0, "10:k=A 700:k=12 701:k=A");
	CHECK(!still && fields == 800 && opens == 1 && mu.sec == 1, "a pause: level %d, %d fields, %d s", still, fields, mu.sec);	// (P after the screen saver: C wakes it)
	look = NULL;
	run("/A/a.mod", 99, 0, "10:k=1C 20:k=1C");
	CHECK(fr == 21 && cv.own == 2 && !cv.snd[0][261] , "ESC: %d fields", fr);
}
static void sliders(void)
{
	look = marks;		// down to the EQ, fire: the sliders; right twice, up three times, left, down (held: 1 + 1 + 1), ESC back, ESC the end
	run("/A/a.mod", 200, 0, "3:p=80 4:p=0 5:p=80 6:p=0 7:p=80 8:p=0 9:p=80 10:p=0 12:p=1 13:p=0 15:p=10 16:p=0 18:p=10 19:p=0 21:p=40 22:p=0 24:p=40 25:p=0 27:p=40 28:p=0 30:p=20 31:p=0 33:p=80 76:p=0 80:k=1C 97:k=1C 99:k=1C");
	CHECK(mus_set.on && mus_set.eq[2] == 3 && mus_set.eq[1] == -3 && !mus_set.eq[0] && mu.band == 1, "on %d: %d %d %d", mus_set.on, mus_set.eq[0], mus_set.eq[1], mus_set.eq[2]);
	CHECK(fr == 100 && eqs == 68 && !nexts && mu.sel == K_EQ, "%d fields, %d of them the sliders, %d pictures", fr, eqs, nexts);
	run("/A/a.mod", 40, 0, "3:p=80 4:p=0 5:p=80 6:p=0 7:p=80 8:p=0 9:p=80 10:p=0 12:p=1 13:p=0");
	CHECK(!strcmp(whole[4], "62  Hz   0   dB") && strstr(whole[6], "Fire"), "\"%s\" \"%s\"", whole[4], whole[6]);
	memset(&mus_set, 0, sizeof mus_set), look = NULL;
}
// the list (ESC): the folder in the menu's order, the tune going on. A row is 9 lines, 0 the folder, 1 to 18 its entries, 19 the tune
static char page[21][37], bar[37];
static int bars, quiet_at;
static void rows(int f)
{
	bars = 0, bar[0] = 0;
	if (mu.page != 2 || mu.rows == MU_ROWS)
		return;
	for (int r = 0; r < 21; r++) {
		strcpy(page[r], text_at(2 + 9 * r, 0));
		if (r && r < 19 && *text_at(2 + 9 * r, 1)) bars++, strcpy(bar, text_at(2 + 9 * r, 1));
	}
	if (cv.snd[0][0] == cv.snd[0][100] && cv.snd[0][0] == cv.snd[0][7]) quiet_at = f;
}
static void list(const char *keys, int most, const char *want, const char *why)	// a session on /LIST/a.mod: ESC in field 5, the keys: the bar on want
{
	look = rows, quiet_at = 0;
	char s[400];
	snprintf(s, sizeof s, "5:k=1C %s", keys);
	run("/LIST/a.mod", most, 0, s);
	CHECK(bars == (want != NULL) && (!want || !strcmp(bar, want)), "%s: %d bars, on \"%s\", not \"%s\"", why, bars, bar, want ? want : "");
	look = NULL;
}
static void lists(void)
{
	char p[40], dir[256], alt[13], show[37];
	f_mkdir("/LIST"), f_mkdir("/LIST/Zed"), f_mkdir("/LIST/Abc"), f_mkdir("/LIST/Abc/Deep"), f_mkdir("/EMPTY");
	file("/LIST/a.mod", "A"), file("/LIST/b.txt", "Hello\nworld"), file("/LIST/c.xex", "A"), file("/LIST/d.xyz", "A"), file("/LIST/x.mod", "X"), file("/LIST/Abc/one.mod", "A");
	for (int i = 0; i < 30; i++)
		sprintf(p, "/LIST/tune number %02d.mod", i), file(p, "A");
	list("", 30, "a.mod", "the list opens on the tune");
	CHECK(opens == 1 && !quiet_at && !strcmp(page[0], "/LIST/") && !strcmp(page[2], "b.txt") && !strcmp(page[3], "c.xex") && !strcmp(page[4], "tune number 00.mod") && !strcmp(page[18], "tune number 14.mod") && strstr(page[19], "a.mod"),
		"%d opens, silent in %d: %s|%s|%s|%s|%s|%s", opens, quiet_at, page[0], page[2], page[3], page[4], page[18], page[19]);
	list("20:p=40 21:p=0", 50, "Zed", "up from the first file: the folders");
	CHECK(!strcmp(page[1], "Abc") && !strcmp(page[3], "a.mod"), "%s|%s", page[1], page[3]);
	list("20:p=40 21:p=0 40:p=40 41:p=0 50:p=40 51:p=0", 90, "Abc", "the first stays");
	list("20:p=10 21:p=0", 50, "tune number 15.mod", "right: the next page");
	list("20:p=10 21:p=0 40:p=20 41:p=0", 80, "a.mod", "left: a page back");
	list("20:p=20 21:p=0", 50, "Abc", "left near the start: the first page");
	list("20:p=80 21:p=0 30:p=20 31:p=0 50:p=80 51:p=0 60:p=20 61:p=0", 90, "Abc", "left on the first page: its first entry");
	list("20:p=10 21:p=0 40:p=10 41:p=0 60:p=80 61:p=0", 90, "x.mod", "the last stays");
	list("20:p=10 21:p=0 40:p=10 41:p=0", 80, "x.mod", "right on the last: its end");
	list("20:p=10 21:p=0 40:p=40 41:p=0", 80, "tune number 14.mod", "up from a page's first");
	list("20:p=80 100:p=0", 120, "tune number 06.mod", "held: again and again");
	list("20:p=40 21:p=0 40:p=40 41:p=0 50:p=1 51:p=0", 90, "Deep", "into a folder");
	CHECK(!strcmp(page[0], "/LIST/ABC/") && !strcmp(page[2], "one.mod") && opens == 1, "%s %s", page[0], page[2]);
	list("20:p=40 21:p=0 40:p=40 41:p=0 50:p=1 51:p=0 70:k=15", 110, "Abc", "B: out of it, on it");
	list("20:p=40 21:p=0 40:p=40 41:p=0 50:p=1 51:p=0 70:p=20 71:p=0", 110, "Abc", "left: the same");
	list("20:p=20 21:p=0 40:p=20 41:p=0", 80, "LIST", "up from the folder of the tune");
	CHECK(!strcmp(page[0], "/"), "%s", page[0]);

	list("20:p=10 21:p=0 40:p=1 41:p=0", 80, NULL, "a tune");
	CHECK(opens == 2 && !mu.page && strstr(mu.path, "/LIST/TUNE") && looks == 0x203, "a tune: %d opens, page %d, %s, look %x", opens, mu.page, mu.path, looks);
	list("20:p=10 21:p=0 40:p=10 41:p=0 60:p=1 61:p=0", 99, "x.mod", "a tune that is refused");
	CHECK(opens == 1 && !mu.core && !strcmp(page[19], "No") && !cv.snd[0][5], "refused: %d opens, core %d, \"%s\"", opens, mu.core, page[19]);
	CHECK(!mus_end(dir, alt, show), "a session that goes on isn't one that ended");

	look = rows, run("/LIST/a.mod", 60, 0, "5:k=1C 20:p=80 21:p=0 30:p=1 31:p=0");		// the text: rows of 8 lines
	CHECK(!strncmp(text_at(0, 0), "llo", 3) && !strncmp(text_at(8, 0), "rld", 3) && opens == 1 && fr == 60, "a text: \"%s\"", text_at(0, 0));
	list("20:p=80 21:p=0 30:p=1 31:p=0 60:k=1C", 90, "b.txt", "back from a text");

	run("/LIST/a.mod", 200, 0, "5:k=1C 20:p=80 21:p=0 30:p=80 31:p=0 40:p=1 70:p=0");		// a program: the session ends once fire is up, its path stays
	CHECK(fr > 70 && fr < 75 && cv.own == 2 && !cv.snd[0][261] && mus_end(dir, alt, show) == 2 && !strcmp(dir, "/LIST") && !strcmp(alt, "C.XEX") && !strcmp(show, "c.xex") && !mus_end(dir, alt, show), "a program: %d fields, %s %s %s", fr, dir, alt, show);
	run("/LIST/a.mod", 200, 0, "5:k=1C 40:k=1C");
	CHECK(fr == 41 && mus_end(dir, alt, show) == 1 && !strcmp(dir, "/LIST"), "ESC: %d fields, %s", fr, dir);

	list("20:p=80 21:p=0 3800:p=1 3802:p=0", 3860, "b.txt", "the screen saver: fire only wakes");
	CHECK(opens == 1 && !nexts && fields > 150 && looks != 0x203, "asleep: %d opens, %d pictures on, %d fields of it", opens, nexts, fields);
	ending = 15700 * 4;
	list("", 60 * 6, "a.mod", "the next tune by itself");
	CHECK(opens == 2 && mu.page == 2 && strstr(page[19], "tune number 00"), "%d opens, page %d, \"%s\"", opens, mu.page, page[19]);
	ending = 0x7FFFFFFF;
}
// the menu's screen saver (mu.page 3), no tune: a picture for silence, by chance, at once; any key, fire too, ends the session and does nothing else
static void menus_saver(void)
{
	static const char *const keys[] = {"50:k=1C", "50:p=1 60:p=0", "50:p=40 52:p=0", "50:k=21"};
	char dir[256], alt[13], show[37];
	look = NULL;
	for (int i = 0; i < 4; i++) {
		start("", 300, i & 1, keys[i]), mu.page = 3, strcpy(dir, "/A"), strcpy(alt, "B"), strcpy(show, "c");
		mus_main();
		CHECK(fr == (i == 1 ? 61 : 51) && fields >= 51 && anys == 1 && !opens && !starts && !nexts && !cv.snd[0][5] && !cv.snd[0][261], "\"%s\": %d fields, %d of them pictures, %d by chance, %d on, %d opens, levels %d %d", keys[i], fr, fields, anys, nexts, opens, cv.snd[0][5], cv.snd[0][261]);
		CHECK(cv.own == 2 && mus_end(dir, alt, show) == 3 && !strcmp(dir, "/A") && !strcmp(alt, "B") && !strcmp(show, "c") && !mus_end(dir, alt, show), "to the menu as it was: %s %s %s", dir, alt, show);
	}
	start("", 600 * 60 + 91, 0, ""), mu.page = 3, mus_main();
	CHECK(mu.roll == 3 && anys == 1 && fr == last, "ten minutes on: %d lines up, %d pictures", mu.roll, anys);
}
static int add(const char *path) { char s[300]; return lst_add(strcpy(s, path)); }
static const char *bytes(const char *path)
{
	static char t[600];
	FIL f;
	UINT n = 0;
	f_open(&f, path, FA_READ), f_read(&f, t, sizeof t - 1, &n), t[n] = 0, f_close(&f);
	return t;
}
// a playlist: its lines in turn, both ways and round, over what isn't there, is refused or is no tune; the list (ESC) is on it
static void playlists(void)
{
	static const char *const want[] = {"/PL/one.mod", "/PL/Sub/A long tune name.mod", "/A/a.mod", "/LIST/ABC/ONE.MOD"};
	char dir[256], alt[13], show[37];
	f_mkdir("/PL"), f_mkdir("/PL/Sub"), file("/PL/one.mod", "A"), file("/PL/Sub/A long tune name.mod", "A"), file("/PL/bad.mod", "X"), file("/PL/b.txt", "A"), file("/PL/z.mod", "A");
	file("/PL/MIX.M3U", "#EXTM3U\r\n#EXTINF:1,One\r\none.mod\r\n\r\nSub\\A long tune name.mod\r\nmissing.mod\r\nNoFolder/x.mod\r\nbad.mod\r\nb.txt\r\nMIX.M3U\r\nE:\\A\\a.mod\n../LIST/ABC/ONE.MOD");
	strcpy(mu.path, "/PL/MIX.M3U"), mu.base = (uintptr_t)disk;
	const char *m = mus_open();
	CHECK(!m && !strcasecmp(mu.path, want[0]) && !strcmp(mu.name, "one.mod"), "opened: %s, %s", m, mu.path);
	for (int dir = 1; dir >= -1; dir -= 2)
		for (int i = 1; i < 9; i++) {
			do mus_step(dir); while (tune_open());
			CHECK(!strcasecmp(mu.path, want[(40 + dir * i) % 4]), "step %d of %d: %s", i, dir, mu.path);
		}
	run("/PL/MIX.M3U", 60, 0, "10:p=20 20:p=0 30:p=20 40:p=0");		// two back from the first
	CHECK(opens == 3 && !strcasecmp(mu.path, want[2]), "in the player: %d opens, %s", opens, mu.path);
	look = rows, run("/PL/MIX.M3U", 60, 0, "10:p=10 20:p=0 30:k=1C");
	CHECK(!strcmp(bar, "MIX.M3U") && !strcmp(page[0], "/PL/") && strstr(page[19], "A long tune name.mod") && opens == 2, "the list: on \"%s\" in %s, plays \"%s\"", bar, page[0], page[19]);
	look = NULL, run("/PL/MIX.M3U", 60, 0, "30:k=1C 50:k=1C");
	CHECK(mus_end(dir, alt, show) == 1 && !strcmp(dir, "/PL") && !strcmp(alt, "MIX.M3U"), "to the menu: %s %s", dir, alt);
	look = rows, run("/PL/MIX.M3U", 200, 0, "10:k=1C 30:p=80 31:p=0 40:p=80 41:p=0 50:p=1 51:p=0 80:p=10 81:p=0");		// a tune of the folder picked: the folder's order again
	CHECK(!mu.page && opens == 3 && !strcasecmp(mu.path, "/PL/one.mod"), "a tune instead: %d opens, page %d, %s", opens, mu.page, mu.path);
	look = NULL;
	run("/PL/z.mod", 40, 0, "10:p=10 20:p=0");
	CHECK(opens == 2 && !strcasecmp(mu.path, "/PL/one.mod"), "a folder's order has no playlist in it: %s", mu.path);

	for (int i = 0; i < 3; i++) {		// none that plays: an answer, no endless round
		file("/PL/NONE.M3U", i ? i > 1 ? "missing.mod\r\nbad.mod\r\n" : "#EXTM3U\r\n" : "");
		strcpy(mu.path, "/PL/NONE.M3U"), m = mus_open();
		CHECK(m && !strcmp(m, "No tune of this playlist plays"), "playlist %d: %s", i, m);
	}
	// '>' in the menu: a line more; '<': the last off, the file with its last. A line that wasn't ended is
	f_unlink("/PLAYLIST.M3U");
	CHECK(lst_add(NULL) == 0 && add("/A/a.mod") == 1 && add("/PL/one.mod") == 2 && add("/PL/Sub/ALONGT~1.MOD") == 3 && lst_add(NULL) == 2, "lines");
	CHECK(!strcmp(bytes("/PLAYLIST.M3U"), "/A/a.mod\r\n/PL/one.mod\r\n"), "\"%s\"", bytes("/PLAYLIST.M3U"));
	strcpy(mu.path, "/PLAYLIST.M3U"), m = mus_open(), mus_step(-1);
	CHECK(!m && !strcasecmp(mu.path, "/PL/one.mod"), "its last: %s, %s", m, mu.path);
	add("/PL/Sub/ALONGT~1.MOD");		// (by its long name, for a PC)
	CHECK(!strcmp(bytes("/PLAYLIST.M3U"), "/A/a.mod\r\n/PL/one.mod\r\n/PL/Sub/A long tune name.mod\r\n"), "\"%s\"", bytes("/PLAYLIST.M3U"));
	CHECK(lst_add(NULL) == 2 && lst_add(NULL) == 1 && lst_add(NULL) == 0 && f_stat("/PLAYLIST.M3U", &fno) == FR_NO_FILE, "the last off");
	file("/PLAYLIST.M3U", "#EXTM3U\r\n/A/a.mod");
	CHECK(add("/PL/one.mod") == 2, "after a line without an end");
	CHECK(!strcmp(bytes("/PLAYLIST.M3U"), "#EXTM3U\r\n/A/a.mod\r\n/PL/one.mod\r\n"), "\"%s\"", bytes("/PLAYLIST.M3U"));
}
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
	CHECK(!strcmp(mu.name, "BIG.MOD") && !mu.title[0], "a file without a title: %s, %s", mu.name, mu.title);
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
// opened as the menu does, by the 8.3 name: the core is the long name's, which the panel shows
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
		CHECK(!m && mu.core == t[i].core && !strcmp(mu.name, t[i].n), "%s by %s: %s, core %d, name %s", t[i].n, mu.path, m ? m : "opened", mu.core, mu.name);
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
	level_quiet(), level_never_clips(), baseline(), filters(), names(), notes(), by_alias(), file_list(), step_order(), changes(), pal_first_field();
	panel(), saver(), seek(), loops(), pause_and_esc(), sliders(), lists(), menus_saver(), playlists();
	puts(bad ? "test_music: FAIL" : "test_music (levels, filters, names, notes, a file's list, the folder's order both ways, changes of tune, the panel, the screen saver, the time, the loop, the list, the menu's screen saver, playlists, a text, a pause, the sliders, PAL): PASS");
	return !!bad;
}
