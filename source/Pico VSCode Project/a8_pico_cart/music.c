/**
 * Music, the session's part (music.h): which names are music, a file's sector list, the folder's next tune, the filters, the outputs as
 * levels, the voices' loudness, the panel, the controls. In flash, the core's code stays in RAM. No SDK call: tests/test_music.c runs it on
 * the PC over the firmware's own FatFs. Design: docs/superpowers/specs/2026-12-29-music-controls-design.md
 */
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "atari_cart.h"
#include "flash_fs.h"
#include "list.h"
#include "save.h"
#include "font8.h"

mu_t __attribute__((section(".mu_state"))) mu;						// (memmap_custom.ld: AR_NES_HEAP)
uint16_t __attribute__((section(".mu_list"))) mu_list[MU_SECTORS];	// (AR_CV_SEC)
extern FILINFO fno;			// atari_cart.c's: in the arena's last bytes, a core's while one plays, free between two
mus_set_t mus_set;			// (.bss, not the arena: it outlives the session)

// The cores, and the names that are theirs. AMI: an Amiga's file, whose format may stand first ("mod.echoing"). Names are long ones, or as the
// menu shows them (head and extension whole); an alias's extension has three characters
enum { C_TRK = 1, C_HVL, C_MOS, C_GBS, C_VGM, C_AY, C_SPC, C_MP3, AMI = 0x80 };
static const struct { char e[5]; uint8_t core; } mus_ext[] = {
	{"MOD", C_TRK | AMI}, {"NST", C_TRK}, {"MED", C_TRK | AMI}, {"MMD", C_TRK}, {"MMD0", C_TRK}, {"MMD1", C_TRK}, {"MMD2", C_TRK}, {"MMD3", C_TRK},
	{"S3M", C_TRK}, {"XM", C_TRK}, {"IT", C_TRK}, {"AHX", C_HVL | AMI}, {"THX", C_HVL | AMI}, {"HVL", C_HVL | AMI},
	{"SID", C_MOS}, {"PSID", C_MOS}, {"RSID", C_MOS}, {"SAP", C_MOS}, {"NSF", C_MOS}, {"NSFE", C_MOS},
	{"CMC", C_MOS}, {"CM3", C_MOS}, {"CMR", C_MOS}, {"CMS", C_MOS}, {"DMC", C_MOS}, {"DLT", C_MOS}, {"MPT", C_MOS}, {"MPD", C_MOS}, {"MD1", C_MOS}, {"MD2", C_MOS}, {"RMT", C_MOS}, {"TMC", C_MOS}, {"TM8", C_MOS}, {"TM2", C_MOS}, {"FC", C_MOS},
	{"VGM", C_VGM}, {"VGZ", C_VGM}, {"YM", C_AY}, {"VTX", C_AY}, {"PT3", C_AY}, {"AY", C_AY},
	{"GBS", C_GBS}, {"SPC", C_SPC}, {"MP3", C_MP3}, {"M3U", MUS_LIST}, {"M3U8", MUS_LIST},
};
int is_music_file(const char *name)
{
	const char *e = strrchr(name, '.');
	for (unsigned i = 0; e && i < sizeof mus_ext / sizeof *mus_ext; i++)
		if (!strcasecmp(e + 1, mus_ext[i].e) || (mus_ext[i].core & AMI && !strncasecmp(name, mus_ext[i].e, 3) && name[3] == '.' && !is_valid_file((char *)name)))
			return mus_ext[i].core & ~AMI;		// (mod.xex is a program, mod.txt a text)
	return 0;
}

void mu_read(void *to, uint32_t pos, uint32_t n)
{
	for (uint32_t k; n; to = (uint8_t *)to + k, pos += k, n -= k) {
		k = 512 - (pos & 511);
		k = k < n ? k : n;
		memcpy(to, mu_at(pos), k);
	}
}

// 12 log2(hz16 / 16 / 440) + 69, to the nearest: the octave from the top bit, the semitone from a table of 130.8 x 2^((n + 1/2) / 12)
uint8_t mu_note(uint32_t hz16)
{
	static const uint8_t step[12] = {135, 143, 151, 160, 170, 180, 191, 202, 214, 227, 240, 254};
	if (hz16 < 128)
		return 0;
	int n = 31 - __builtin_clz(hz16), m = hz16 >> (n - 7), k = 0;		// (hz16 128-255: 8 Hz up, note 0; m 128-255)
	while (k < 12 && m >= step[k])
		k++;
	return 12 * (n - 7) + k;
}

// The core loaded (its overlay, its statics cleared) and its open, what is left of the arena behind its statics; its song; its field
#define OPEN(s, x) { \
	extern uint8_t __mu_##s##_start[], __mu_##s##_end[], __arena_end[]; \
	ov_load(s); \
	memset(__mu_##s##_start, 0, __mu_##s##_end - __mu_##s##_start); \
	return x##_open(__mu_##s##_end, __arena_end - __mu_##s##_end); }
static const char *core_open(void)
{
	switch (mu.core) {
	case C_TRK: OPEN(trk, trk)
	case C_HVL: OPEN(trk, hvl)
	case C_MOS: OPEN(mos, mos)
	case C_GBS: OPEN(gbs, gbs)
	case C_VGM: OPEN(vgm, vgm)
	case C_AY: OPEN(ay, ay)
	case C_SPC: OPEN(spc, spc)
	default: OPEN(mp3, mp3)
	}
}
#define CORE(f) switch (mu.core) { \
	case C_TRK: trk_##f; break; \
	case C_HVL: hvl_##f; break; \
	case C_MOS: mos_##f; break; \
	case C_GBS: gbs_##f; break; \
	case C_VGM: vgm_##f; break; \
	case C_AY: ay_##f; break; \
	case C_SPC: spc_##f; break; \
	default: mp3_##f; }
static void core_song(void)
{
	mu.sec = mu.at = mu.end = mu.beat = mu.quiet = 0;
	memset(mu.note, 0, sizeof mu.note), memset(mu.wave, 0, sizeof mu.wave);
	if (mu.core)
		CORE(song(mu.song))
}
static void core_play(void)
{
	CORE(play(mu.mix, mu.lines))
	mu.at += mu.lines;
	if (mu.at >= mu.rate)
		mu.at -= mu.rate, mu.sec++;
}

// fno: path's file as its folder has it, with its long name. The menu's paths are 8.3 names ("mod.echoing" is MOD~1.ECH), and f_stat gives the name
// it was asked for back
void mus_entry(char *path)
{
	DIR d;
	char *base = strrchr(path, '/');
	*base = 0;
	f_opendir(&d, path);
	*base = '/';
	while (f_readdir(&d, &fno) == FR_OK && fno.fname[0] && strcasecmp(fno.altname, base + 1) && strcasecmp(fno.fname, base + 1))
		;
	f_closedir(&d);
}

// mu.path's file: its list, its core, its fields. The volume is mounted since OPEN_ITEM (game_open's FatFs); the file is open only in here.
// Sector k by a seek one byte into it, which with FF_FS_TINY only follows the cluster chain (the volume's window reads the FAT, not the
// file) and leaves its place in f.sect
static const char *tune_open(void)
{
	FIL f;
	mus_entry(mu.path);
	memset(mu.name, 0, sizeof mu.name), strncpy(mu.name, fno.fname, sizeof mu.name - 1);		// (fno goes under the core)
	mu.core = is_music_file(fno.fname);
	if (f_open(&f, mu.path, FA_READ) != FR_OK)
		return "Can't open file";
	if (!mu.core || mu.core == MUS_LIST)		// (a playlist's line may name anything)
		return "Not a tune";
	mu.size = f_size(&f);
	// (an MP3 over 2 MB: a list of 2 KB pieces, each its FAT sector, the rest from the drive's map: mp3_at. A drive's clusters hold one, or it is refused)
	unsigned n = mu.core == C_MP3 && mu.size > MU_SECTORS * 512 && f.obj.fs->csize >= 4 ? 4 : 1;
	if (mu.size > MU_SECTORS * 512 * n)
		return n > 1 ? "Music: over 8 MB" : "Music: over 2 MB";
	for (unsigned k = 0; k * 512 * n < mu.size; k++) {
		f_lseek(&f, k * 512 * n + 1);
		mu_list[k] = n > 1 ? f.sect : (flash_fs_sector_offset(f.sect) - HW_FLASH_STORAGE_BASE) >> 9;
	}
	f_close(&f);
	mu.title[0] = mu.author[0] = mu.kind[0] = mu.song = mu.voices = mu.len = 0, mu.songs = 1;
	const char *m = core_open();
	mu.whole = !mu.voices, mu.voices += mu.whole;
	mu.mean = mu.peak = 0;
	return m;
}

// A folder's next entry as the menu shows it: folders, the files it knows, tunes. The order: folders first, the shown name, A-Z in any case, names
// that show the same by their 8.3 ones
bool mus_next(DIR *d, FILINFO *f, mus_name_t *e)
{
	while (f_readdir(d, f) == FR_OK && f->fname[0]) {
		e->file = !(f->fattrib & AM_DIR);
		if (f->fattrib & (AM_HID | AM_SYS) || (e->file && !is_valid_file(f->fname) && !is_music_file(f->fname)))
			continue;
		menu_short_name(f->fname, e->show), strcpy(e->alt, f->altname[0] ? f->altname : f->fname);
		return true;
	}
	f_closedir(d);
	return false;
}
int mus_before(const mus_name_t *a, const mus_name_t *b)
{
	int c = a->file - b->file;
	c = c ? c : strcasecmp(a->show, b->show);
	return c ? c : strcasecmp(a->alt, b->alt);
}
// A playlist's (mu.list's) next entry or the one before, round its ends, into mu.path: a line that isn't empty and no # one. Its path as PC programs write
// it: \ or /, from the playlist's folder, or from the root, with or without a drive's letter
static void m3u(int dir)
{
	FIL f;
	char s[256];
	f_open(&f, mu.list, FA_READ);
	for (int want = mu.line + dir, n = 0; ; want = n = 0, f_rewind(&f)) {
		while ((want < 0 || n <= want) && f_gets(s, sizeof s, &f)) {
			char *p = s;
			for (; (uint8_t)*p >= ' '; p++)
				if (*p == '\\')
					*p = '/';
			*p = 0, p = s;
			if (!*p || *p == '#')
				continue;
			mu.line = n++;
			char *e = strrchr(strcpy(mu.path, mu.list), '/');
			if (p[1] == ':')
				p += 2;
			if (*p == '/')
				p++, e = mu.path;
			for (; *p == '.' && (p[1] == '/' || !strncmp(p + 1, "./", 2)); p = strchr(p, '/') + 1)
				if (p[1] == '.')
					while (e > mu.path && *--e != '/')
						;
			snprintf(e, mu.path + sizeof mu.path - e, "/%s", p);
		}
		if (want < n || !want)			// (past its last: from the first)
			return;
	}
}
// The next (dir 1) or previous (-1) tune of mu.path's folder, round its ends, into mu.path. One pass (mus_entry) finds this one's shown name, one the
// nearest beyond it and, for the way round, the first of all from the other end. 132 sector reads for 300 files, about 8 ms
static void mus_step(int dir)
{
	mus_name_t me = {.file = 1}, near, far, f;
	DIR d;
	if (mu.list[0]) {
		m3u(dir);
		return;
	}
	char *base = strrchr(mu.path, '/');
	near.alt[0] = far.alt[0] = 0;
	mus_entry(mu.path);
	menu_short_name(fno.fname, me.show), strcpy(me.alt, fno.altname[0] ? fno.altname : fno.fname);
	*base = 0;
	f_opendir(&d, mu.path);
	*base = '/';
	while (mus_next(&d, &fno, &f)) {
		if (!f.file || !is_music_file(fno.fname) || is_music_file(fno.fname) == MUS_LIST)
			continue;
		if (dir * mus_before(&f, &me) > 0 && (!near.alt[0] || dir * mus_before(&f, &near) < 0))
			near = f;
		if (!far.alt[0] || dir * mus_before(&f, &far) < 0)
			far = f;
	}
	strcpy(base + 1, near.alt[0] ? near.alt : far.alt);
}
const char *mus_open(void)				// mu.path as it was picked: a tune, or a playlist: the first of it that plays
{
	mus_entry(mu.path);
	mu.list[0] = 0;
	if (is_music_file(fno.fname) != MUS_LIST)
		return tune_open();
	strcpy(mu.list, mu.path), mu.line = -1;
	int was;
	do {
		was = mu.line, m3u(1);
		if (mu.line <= was)
			return "No tune of this playlist plays";
	} while (tune_open());
	return NULL;
}

// The filters: the high pass, the equalizer's seven, the low pass, one kind: Andrew Simper's state variable filter (Cytomic, "SVF, trapezoidal"),
// stable at any corner and, in 32-bit integers, quiet at 62 Hz, where a biquad isn't. b is its band pass, l its low pass; m0-m2 mix the kind
// wanted. The samples have 4 bits of fraction in here. Off or flat: a1 0, not run, so the levels stay what they are without
#define MUL(a, c)	(((a) >> 15) * (c) * 2 + (((a) & 0x7FFF) * (c) >> 14))
static void svf_run(mus_svf_t *f, int32_t *p, int n)
{
	int a1 = f->a1, a2 = f->a2, g = f->g, s1 = f->s1, s2 = f->s2;
	for (; n--; p++) {
		int x = *p, d = x - s2, b = MUL(d, a2) + MUL(s1, a1), l = s2 + MUL(b, g);
		s1 = 2 * b - s1, s2 = 2 * l - s2;
		*p = MUL(x, f->m0) + MUL(b, f->m1) + MUL(l, f->m2);
	}
	f->s1 = s1, f->s2 = s2;
}
static void svf_set(mus_svf_t *f, float g, float k, float m0, float m1, float m2)
{
	float a = 16384 / (1 + g * (g + k));
	if (!f->a1)
		f->s1 = f->s2 = 0;
	f->a1 = a, f->a2 = a * g, f->g = g * 16384, f->m0 = m0 * 16384, f->m1 = m1 * 16384, f->m2 = m2 * 16384;
}
// the factors from mus_set. The corners as tan(pi f / rate), worked out by the compiler (NTSC's rate: on PAL they are 1% low); a level's
// A is 10^(dB / 40). The outer two bands are shelves, for all below and above
#define TAN(f)	((float)__builtin_tan(3.14159265 * (f) / 15700))
#define DB(d)	((float)__builtin_pow(10, (d) / 40.0))
static const char high_name[9][6] = {"Off", "40Hz", "60Hz", "90Hz", "130Hz", "180Hz", "250Hz", "350Hz", "500Hz"}, low_name[8][5] = {"Off", "6kHz", "5kHz", "4kHz", "3kHz", "2kHz", "1.5k", "1kHz"};
static void mus_filters(void)
{
	static const float high[9] = {0, TAN(40), TAN(60), TAN(90), TAN(130), TAN(180), TAN(250), TAN(350), TAN(500)},
		low[8] = {0, TAN(6000), TAN(5000), TAN(4000), TAN(3000), TAN(2000), TAN(1500), TAN(1000)},
		band[MU_BANDS] = {TAN(90), TAN(125), TAN(250), TAN(500), TAN(1000), TAN(2000), TAN(2800)},
		amp[13] = {DB(-12), DB(-10), DB(-8), DB(-6), DB(-4), DB(-2), 1, DB(2), DB(4), DB(6), DB(8), DB(10), DB(12)},
		root[13] = {DB(-6), DB(-5), DB(-4), DB(-3), DB(-2), DB(-1), 1, DB(1), DB(2), DB(3), DB(4), DB(5), DB(6)};
	mus_svf_t *f = mu.f;
	mus_set.high ? svf_set(f, high[mus_set.high], 1.4142f, 1, -1.4142f, -1) : (void)(f->a1 = 0);
	for (int i = 0; i < MU_BANDS; i++) {
		int e = mus_set.eq[i] + 6;
		float A = amp[e], g = band[i];
		f++;
		if (e == 6 || !mus_set.on)
			f->a1 = 0;
		else if (!i)
			svf_set(f, g / root[e], 1.4142f, 1, 1.4142f * (A - 1), A * A - 1);
		else if (i == MU_BANDS - 1)
			svf_set(f, g * root[e], 1.4142f, A * A, 1.4142f * (1 - A) * A, 1 - A * A);
		else
			svf_set(f, g, .7071f / A, 1, .7071f * (A - 1 / A), 0);
	}
	mus_set.low ? svf_set(f + 1, low[mus_set.low], 1.4142f, 0, 0, 1) : (void)(f[1].a1 = 0);
	mu.fast = 120;
}

// mu.mix to levels 0-60: less its running mean (a high-pass at 10 Hz: a chip's output has an offset, and rest must be level 30), through the
// filters, then by the loudest output so far, which sinks by 1/1024 a field (1/128 for two seconds after a filter is turned: what it takes
// away comes back as gain), so a quiet tune fills the 60 levels too. Never louder than 60 levels: the peak is the field's own before it is
// used. (No error carried on to the next: it costs 3 dB of noise.) quiet: fields 54 dB down
static __attribute__((noinline)) void mus_level(void)		// (a name of its own: run_trk.sh vis times it)
{
	int32_t m = mu.peak ? mu.mean : mu.mix[0] << 8, top = 0, p = mu.peak - (mu.peak >> (mu.fast ? 7 : 10));	// (a tune's first: no step from 0 to its offset)
	int on = 0;
	for (int i = 0; i < mu.lines; i++) {
		int32_t x = mu.mix[i] - (m >> 8);
		m += x;
		mu.mix[i] = x;
		x = x < 0 ? -x : x;
		top = x > top ? x : top;
	}
	mu.mean = m, mu.fast -= mu.fast > 0;
	mu.quiet = top < 64 ? mu.quiet + 1 : 0;
	for (int k = 0; k < MU_BANDS + 2; k++)
		if (mu.f[k].a1) {
			for (int i = 0; !on && i < mu.lines; i++) {		// (2^18: eight times full scale, room for the boosts)
				int32_t x = mu.mix[i];
				mu.mix[i] = (x > 1 << 18 ? 1 << 18 : x < -(1 << 18) ? -(1 << 18) : x) * 16;
			}
			on = 1, svf_run(mu.f + k, mu.mix, mu.lines);
		}
	if (on)
		top = 0;
	for (int i = 0; on && i < mu.lines; i++) {
		int32_t x = mu.mix[i] >>= 4;
		x = x < 0 ? -x : x;
		top = x > top ? x : top;
	}
	p = p < 512 ? 512 : p;		// (-36 dB: under it a tune's rest stays a rest)
	mu.peak = p = top > p ? top : p;
	int s = p >> 15 ? 17 - __builtin_clz(p) : 0, g = (30 << 16) / (p >> s);		// (p >> s: 15 bits at most, so x * g fits)
	for (int i = 0; i < mu.lines; i++)
		cv.snd[0][i] = 30 + (((mu.mix[i] >> s) * g + 0x8000) >> 16);
	cv.k = mu.lines;
}

// the voices' loudness and beginnings, for the pictures; the mix as a voice where the core has none
static void mus_voices(void)
{
	int n = mu.lines / 2;
	for (int i = 0; mu.whole && i < n; i++)
		mu.wave[0][i] = (cv.snd[0][2 * i] - 30) * 4;
	mu.hit = 0;
	for (int v = 0; v < mu.voices; v++) {
		int m = 0;
		for (int i = 0; i < n; i++) {
			int a = mu.wave[v][i];
			a = a < 0 ? -a : a;
			m = a > m ? a : m;
		}
		m = m > 127 ? 63 : m >> 1;
		mu.hit |= (m > mu.vol[v] + 7) << v;
		mu.vol[v] = m;
	}
}

static char *mus_num(char *p, unsigned v)		// v's digits, the last at p; the place before them
{
	do
		*p-- = '0' + v % 10;
	while (v /= 10);
	return p;
}

// w characters of s, then spaces, at line y from column c of the 36 (the OS's left margin before them) on; on: inverse, and the line above with them
void mu_put(int y, int c, int w, const char *s, bool on)
{
	uint8_t *q = (uint8_t *)mu_row(y) + 2 + c, x = -on;
	for (; w--; q++) {
		int k = *s ? (*s++ & 0x7F) - 32 : 0;
		q[-40] = x;
		for (int i = 0; i < 8; i++)
			q[40 * i] = font8[k < 0 ? 0 : k][i] ^ x;
	}
}
const char *mu_walk(const char *s)			// s from where a line of 36 shows it now: longer ones walk, 8 characters a second, and wait at both ends
{
	int n = strlen(s) - 36, k;
	n = n < 0 ? 0 : n, k = (mu.tick >> 3) % (n + 24) - 12;
	return s + (k < 0 ? 0 : k > n ? n : k);
}
char *mus_time(char *p, unsigned s)		// 1:05, its last digit at p; the place before it
{
	*p-- = '0' + s % 10, s /= 10;
	*p-- = '0' + s % 6, s /= 6;
	*p-- = ':';
	return mus_num(p, s);
}

// The panel: seven rows of 9 lines under the picture, the control in hand inverse. The file's name, its title, its author; the kind and the time; the
// rest. The equalizer has its own last three rows, and its bands' names under the sliders
enum { K_TRACK, K_TIME, K_LOOP, K_TUNE, K_STILL, K_EQ, K_HIGH, K_LOW, K_PIC, K_COL, K_N };	// up and down's order: the screen's
static void mus_panel(void)
{
	static const struct { uint8_t row, col, w; char s[16]; } it[K_N] = {{0, 0, 36, ""}, {3, 16, 11, ""}, {3, 28, 8, "Loop "}, {4, 0, 12, "Tune "}, {4, 18, 18, "Phosphor saver "}, {5, 0, 6, "EQ "},
		{5, 7, 15, "High pass "}, {5, 23, 13, "Low pass "}, {6, 0, 17, "Picture "}, {6, 22, 14, "Colors "}};
	static const char hz[MU_BANDS][4] = {"62", "125", "250", "500", "1k", "2k", "4k"};
	int y = MU_ROWS - MU_PANEL;
	memset(mu_row(y), 0, MU_PANEL * 40);
	for (int i = y; i < MU_ROWS; i++)
		mu_line[i] = MU_TEXT;
	mu_put(++y + 9, 0, 36, mu_walk(mu.title), 0), mu_put(y + 18, 0, 36, mu_walk(mu.author), 0), mu_put(y + 27, 0, 15, mu.kind, 0);
	for (int i = 0; i < K_N; i++) {
		char t[24] = "", *p = t + 10;
		const char *s = t;
		if (i == K_TRACK)
			s = mu_walk(mu.name);
		else if (i == K_TIME) {
			memset(t, ' ', 11);
			if (mu.len && mu.len != 0xFFFF && !mus_set.loop)
				p = mus_time(p, mu.len), *p-- = '/';
			mus_time(p, mu.seek && mu.held & 0x30 ? mu.to : mu.sec);
		} else if (mu.page || (i == K_TUNE && mu.songs < 2))
			continue;
		else {
			strcpy(t, it[i].s), p = t + strlen(t);
			if (i == K_TUNE) {
				mus_num(p + (mu.song > 98 ? 2 : mu.song > 8), mu.song + 1), p += strlen(p), *p = '/';
				mus_num(p + (mu.songs > 99 ? 3 : mu.songs > 9 ? 2 : 1), mu.songs);
			} else
				strcpy(p, i == K_HIGH ? high_name[mus_set.high] : i == K_LOW ? low_name[mus_set.low] : i >= K_PIC ? vis_name(i == K_COL) : (i == K_EQ ? mus_set.on : i == K_LOOP ? mus_set.loop : !mus_set.still) ? "On" : "Off");
		}
		mu_put(y + 9 * it[i].row, it[i].col, it[i].w, s, i == mu.sel && !mu.page);
	}
	if (!mu.page)
		return;
	for (int i = 0; i < MU_BANDS; i++)
		mu_put(y - 14, 5 * i + !hz[i][2], strlen(hz[i]), hz[i], i == mu.band);
	for (int i = y - 15; i < y - 5; i++)
		mu_line[i] = MU_TEXT;
	char t[8] = "", *p = t;
	int d = 2 * mus_set.eq[mu.band];
	if (d)
		*p++ = d < 0 ? '-' : '+';
	d = d < 0 ? -d : d, mus_num(p + (d > 9), d);
	mu_put(y + 36, 0, 3, hz[mu.band], 0), mu_put(y + 36, 4, 2, "Hz", 0), mu_put(y + 36, 9, 3, t, 0), mu_put(y + 36, 13, 2, "dB", 0);
	mu_put(y + 45, 0, 36, "Left, right: band   Up, down: level", 0), mu_put(y + 54, 0, 36, "Fire: done", 0);
}

// One field to the Atari: live, the tune's next; else silence, gone down to over the first, and the first live one comes up from it: the level's rest is
// 30, so nothing else is without a click. The pictures go on in it. 1: quit
static int mus_field(bool live)
{
	if (live)
		core_play(), mus_level();
	else
		memset(mu.note, 0, sizeof mu.note), memset(mu.wave, 0, sizeof mu.wave), mu.beat &= MU_BEATS, memset(cv.snd[0], 30, mu.lines), cv.k = mu.lines;
	mus_voices(), mu.tick++;
	if (mu.page > 1 && mu.rows < MU_ROWS)
		lst_field();
	else {
		mu.page && mu.rows < MU_ROWS ? vis_eq() : vis_frame();
		if (mu.rows < MU_ROWS)
			mus_panel();
	}
	uint8_t *d = (uint8_t *)cv.top + NES_DL_AT + 3;		// each line's ANTIC mode: E for a fine one, else F (lines 0 and 102 have an address)
	for (int y = 0; y < MU_ROWS; y++, d++) {
		*d = (*d & 0x40) | (mu_line[y] & 1u << 12 ? 0x0E : 0x0F);
		if (!y || y == 102)
			d += 2;
	}
	if (live && !mu.on)
		vid_fade_in(cv.snd[0], mu.lines);
	else if (!live && mu.on)
		vid_fade_audio(cv.snd[0], mu.last, mu.lines);
	else if (!live)
		memset(cv.snd[0], 0, mu.lines);
	mu.on = live, mu.last = cv.snd[0][mu.lines - 1];
	return cv_frame();
}

static void mus_turn(uint8_t *v, int d, int n)		// a list's next or one before, to its ends
{
	*v += d > 0 ? *v + 1 < n : -(*v > 0);
	mus_filters();
}
// The session (game_run, once cv.mach is known). A change of tune: two silent fields, of which core 1 shows the second again and again while the next
// is opened
void mus_main(void)
{
	bool pal = cv.mach & VID_M_PAL_ANTIC;
	mu.lines = pal ? VID_LINES_PAL : VID_LINES_NTSC, mu.rate = pal ? 15557 : 15700, mu.fps = pal ? 50 : 60;
	cv.y0 = 24, cv.ny = 192, cv.own = 1, mu.on = 1;
	save_open(strcpy(mu.save, "/"), "PLAYER", &mus_set.still, 1);		// (game_run's save_close writes it, if the switch was turned)
	vis_open(0), mus_filters();
	for (core_song(); ; ) {
		int wait = mu.page > 2 ? 0 : mu.page > 1 ? 60 : 10;		// (seconds to the screen saver: a list is read)
		bool asleep = mu.idle >= wait * mu.fps, live = mu.core && !mu.hold, out = 0;		// (no core: the menu's screen saver, or a picked file was refused)
		if (asleep && mu.page > 1 && mu.idle == wait * mu.fps)		// over a list, a picture by chance
			(live ? vis_open : vis_any)(mu.tick * 40503u >> 3);
		mu.rows = asleep ? MU_ROWS : MU_ROWS - MU_PANEL;
		if (mu.seek && !(mu.held & 0x30)) {		// left and right let go: back is the tune from its start, on two of its seconds a field, unheard; the
			live = 0;							// last of them whole, for voices that sound on
			if (mu.to < mu.sec)
				core_song();
			for (int i = 2 * mu.fps; i-- && mu.sec < mu.to && (!mu.end || mus_set.loop); )
				mu.skip = mu.sec + 1 < mu.to, core_play();
			mu.skip = 0, mu.seek = mu.sec < mu.to && (!mu.end || mus_set.loop);
		}
		if (mus_field(live))
			return;

		// the controls: a stick's direction or a cursor key (CTRL or not) is one, pressed or held; k: a key newly down
		uint8_t k = cv.raw[RAW_SKSTAT] & 4 ? cv.key : cv.raw[RAW_KBCODE] & 0x3F, now = cv.pad;
		now |= k == 0x07 ? 0x10 : k == 0x06 ? 0x20 : k == 0x0E ? 0x40 : k == 0x0F ? 0x80 : k == 0x21 || k == 0x0C;		// * + - =; SPACE, RETURN
		uint8_t down = now & ~mu.held;
		mu.held = now, k = cv.key;
		int dir = 0, step = 0;				// dir: a tune of the folder; step: one of the file
		if (!(now & 0xF0) || down & 0xF0)
			mu.rep = 0;
		else if (mu.rep != 255 && ++mu.rep == 36 && (mu.page || mu.sel == K_TIME))		// (held: again after 0.6 s, then ten times a second)
			mu.rep = 30, down |= now & 0xF0;
		else if (mu.rep == 36)
			mu.rep = 35;
		if (asleep) {
			bool next = down & 1 && mu.page < 2;		// (the list's: any key only wakes)
			if (next)
				vis_next(1);
			if (next ? down & ~1 : down || k != 0xFF) {
				mu.idle = mu.roll = 0, mu.rep = 255;
				if (mu.page > 2)
					out = 1;
				else if (mu.page > 1)
					lst_open();
			} else if (++mu.idle == (wait + 600) * mu.fps)		// ten minutes on: a line up every half second, the phosphor saver
				mu.idle -= mu.fps / 2, mu.roll = mus_set.still ? 0 : (mu.roll + 1) % MU_ROWS;
			down = 0, k = 0xFF;
		} else
			mu.idle = now || k != 0xFF ? 0 : mu.idle + 1;
		int lr = (down >> 4 & 1) - (down >> 5 & 1), ud = (down >> 6 & 1) - (down >> 7);
		bool pick = 0;						// lst_at's tune
		if (k == 0x12 && mu.page < 2) vis_colour(1);		// C
		if (k == 0x0A) mu.hold ^= 1;		// P
		if (mu.page == 2) {
			int to = lst_key(down, k);
			pick = to == 1, out = to == 2;
		}
		if (out) {							// once fire is up (held at the menu's start it asks for a new drive), a last field, down to silence
			while (cv.pad & 1)
				if (mus_field(0))
					return;
			cv.own = 2, mus_field(0);
			return;
		}
		if (mu.page > 1)
			;
		else if (mu.page) {
			mu.band = (mu.band + MU_BANDS + lr) % MU_BANDS;
			int e = mus_set.eq[mu.band] + ud;
			if (ud && e >= -6 && e <= 6)
				mus_set.eq[mu.band] = e, mus_filters();
			mu.page = !(down & 1) && k != 0x1C;
		} else {
			if (ud)
				do
					mu.sel = (mu.sel + K_N - ud) % K_N;
				while (mu.sel == K_TUNE && mu.songs < 2);
			if (lr)
				switch (mu.sel) {
				case K_TRACK: dir = lr; break;
				case K_TUNE: step = lr; break;
				case K_TIME: {
					int most = !mu.len ? 179 : mu.len == 0xFFFF || mus_set.loop ? 5999 : mu.len - 1, t = (mu.seek ? mu.to : mu.sec) + 10 * lr;
					mu.to = t < 0 ? 0 : t > most ? most : t, mu.seek = 1;
					break;
				}
				case K_LOOP: mus_set.loop ^= 1; break;
				case K_STILL: mus_set.still ^= 1; break;
				case K_EQ: mus_set.on ^= 1, mus_filters(); break;
				case K_HIGH: mus_turn(&mus_set.high, lr, 9); break;
				case K_LOW: mus_turn(&mus_set.low, lr, 8); break;
				case K_PIC: vis_next(lr); break;
				default: vis_colour(lr);
				}
			if (down & 1) {
				if (mu.sel == K_EQ)
					mu.page = 1, mus_set.on = 1, mus_filters();
				else
					vis_next(1);
			}
			if (k == 0x1C)					// ESC: the list, on this tune, which goes on
				mu.look = vis_look(), mu.page = 2, strcpy(lst_at, mus_from()), lst_open();
		}
		// The end: the file's next, after its last the folder's; looping, only a tune that fell silent begins again. A tune gets 3 seconds at least
		// (a file of short sounds would run through the folder)
		if (!mu.core)
			;
		else if (mus_set.loop) {
			if (mu.quiet >= (mu.end ? mu.fps / 4 : 3 * mu.fps))
				core_song();
		} else if ((mu.end && mu.sec > 2) || mu.quiet >= 3 * mu.fps || mu.sec >= (mu.len ? mu.len : 180)) {
			if (mu.song + 1 < mu.songs)
				step = 1;
			else
				dir = 1;
		}
		if (!dir && !step && !pick)
			continue;
		mu.seek = 0;
		if (mus_field(0) || mus_field(0))
			return;
		if (pick) {
			strcpy(mu.path, lst_at);
			const char *m = mus_open();
			if (m)
				mu.core = 0, strcpy(mu.title, m), lst_new();
			else
				mu.page = 0, vis_open(mu.look);
		} else if (dir) {
			do			// (a refused file: the one after it; this one, which played, at the latest)
				mus_step(dir);
			while (tune_open());
			if (mu.songs < 2 && mu.sel == K_TUNE)
				mu.sel = K_TRACK;
			if (mu.page > 1)
				lst_new();
		} else
			mu.song = (mu.song + step + mu.songs) % mu.songs, mu.peak = 0;
		core_song();
	}
}
