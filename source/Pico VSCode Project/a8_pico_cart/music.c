/**
 * Music, the session's part (music.h): which names are music, a file's sector list, the folder's next tune, the outputs as levels, the
 * voices' loudness, the text, the keys. In flash: about 0.3 ms a field, the core's code stays in RAM. No SDK call: tests/test_music.c
 * runs it on the PC over the firmware's own FatFs.
 */
#include <string.h>
#include <strings.h>

#include "atari_cart.h"
#include "ff.h"
#include "flash_fs.h"
#include "menu_names.h"
#include "music.h"
#include "font8.h"

mu_t __attribute__((section(".mu_state"))) mu;						// (memmap_custom.ld: AR_NES_HEAP)
uint16_t __attribute__((section(".mu_list"))) mu_list[MU_SECTORS];	// (AR_CV_SEC)
extern FILINFO fno;			// atari_cart.c's: in the arena's last bytes, a core's while one plays, free between two
int is_valid_file(char *filename);

// The cores, and the names that are theirs. AMI: an Amiga's file, whose format may stand first ("mod.echoing"). Names are long ones, or as the
// menu shows them (head and extension whole); an alias's extension has three characters
enum { C_TRK = 1, C_HVL, C_MOS, C_GBS, C_VGM, C_AY, AMI = 0x80 };
static const struct { char e[5]; uint8_t core; } mus_ext[] = {
	{"MOD", C_TRK | AMI}, {"NST", C_TRK}, {"MED", C_TRK | AMI}, {"MMD", C_TRK}, {"MMD0", C_TRK}, {"MMD1", C_TRK}, {"MMD2", C_TRK}, {"MMD3", C_TRK},
	{"S3M", C_TRK}, {"XM", C_TRK}, {"IT", C_TRK}, {"AHX", C_HVL | AMI}, {"THX", C_HVL | AMI}, {"HVL", C_HVL | AMI},
	{"SID", C_MOS}, {"PSID", C_MOS}, {"RSID", C_MOS}, {"SAP", C_MOS}, {"NSF", C_MOS}, {"NSFE", C_MOS},
	{"CMC", C_MOS}, {"CM3", C_MOS}, {"CMR", C_MOS}, {"CMS", C_MOS}, {"DMC", C_MOS}, {"DLT", C_MOS}, {"MPT", C_MOS}, {"MPD", C_MOS}, {"MD1", C_MOS}, {"MD2", C_MOS}, {"RMT", C_MOS}, {"TMC", C_MOS}, {"TM8", C_MOS}, {"TM2", C_MOS}, {"FC", C_MOS},
	{"VGM", C_VGM}, {"VGZ", C_VGM}, {"YM", C_AY}, {"VTX", C_AY}, {"PT3", C_AY}, {"AY", C_AY},
	{"GBS", C_GBS},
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
static const char *core_open(void)
{
	extern uint8_t __mu_trk_start[], __mu_trk_end[], __mu_mos_start[], __mu_mos_end[], __mu_gbs_start[], __mu_gbs_end[], __mu_vgm_start[], __mu_vgm_end[], __mu_ay_start[], __mu_ay_end[], __arena_end[];
	if (mu.core == C_MOS) {
		ov_load(mos);
		memset(__mu_mos_start, 0, __mu_mos_end - __mu_mos_start);
		return mos_open(__mu_mos_end, __arena_end - __mu_mos_end);
	}
	if (mu.core == C_VGM) {
		ov_load(vgm);
		memset(__mu_vgm_start, 0, __mu_vgm_end - __mu_vgm_start);
		return vgm_open(__mu_vgm_end, __arena_end - __mu_vgm_end);
	}
	if (mu.core == C_AY) {
		ov_load(ay);
		memset(__mu_ay_start, 0, __mu_ay_end - __mu_ay_start);
		return ay_open(__mu_ay_end, __arena_end - __mu_ay_end);
	}
	if (mu.core == C_GBS) {
		ov_load(gbs);
		memset(__mu_gbs_start, 0, __mu_gbs_end - __mu_gbs_start);
		return gbs_open(__mu_gbs_end, __arena_end - __mu_gbs_end);
	}
	ov_load(trk);
	memset(__mu_trk_start, 0, __mu_trk_end - __mu_trk_start);
	uint32_t n = __arena_end - __mu_trk_end;
	return mu.core == C_TRK ? trk_open(__mu_trk_end, n) : hvl_open(__mu_trk_end, n);
}
static void core_song(void)
{
	mu.sec = mu.at = mu.mean = mu.peak = mu.end = mu.beat = mu.quiet = 0;
	memset(mu.note, 0, sizeof mu.note), memset(mu.wave, 0, sizeof mu.wave);
	if (mu.core == C_TRK)
		trk_song(mu.song);
	else if (mu.core == C_MOS)
		mos_song(mu.song);
	else if (mu.core == C_VGM)
		vgm_song(mu.song);
	else if (mu.core == C_AY)
		ay_song(mu.song);
	else if (mu.core == C_GBS)
		gbs_song(mu.song);
	else
		hvl_song(mu.song);
}
static void core_play(void)
{
	if (mu.core == C_TRK)
		trk_play(mu.mix, mu.lines);
	else if (mu.core == C_MOS)
		mos_play(mu.mix, mu.lines);
	else if (mu.core == C_VGM)
		vgm_play(mu.mix, mu.lines);
	else if (mu.core == C_AY)
		ay_play(mu.mix, mu.lines);
	else if (mu.core == C_GBS)
		gbs_play(mu.mix, mu.lines);
	else
		hvl_play(mu.mix, mu.lines);
}

// mu.path's file: its list, its core, its fields. The volume is mounted since OPEN_ITEM (game_open's FatFs); the file is open only in here.
// Sector k by a seek one byte into it, which with FF_FS_TINY only follows the cluster chain (the volume's window reads the FAT, not the
// file) and leaves its place in f.sect
const char *mus_open(void)
{
	FIL f;
	char name[sizeof mu.title] = {0};		// (fno goes under the core)
	f_stat(mu.path, &fno);
	strncpy(name, fno.fname, sizeof name - 1);
	mu.core = is_music_file(fno.fname);
	if (f_open(&f, mu.path, FA_READ) != FR_OK)
		return "Can't open file";
	mu.size = f_size(&f);
	if (mu.size > MU_SECTORS * 512)
		return "Music: over 2 MB";
	for (unsigned k = 0; k * 512 < mu.size; k++) {
		f_lseek(&f, k * 512 + 1);
		mu_list[k] = (flash_fs_sector_offset(f.sect) - HW_FLASH_STORAGE_BASE) >> 9;
	}
	f_close(&f);
	mu.title[0] = mu.author[0] = mu.kind[0] = mu.song = mu.voices = mu.len = 0, mu.songs = 1;
	const char *m = core_open(), *t = mu.title;
	mu.whole = !mu.voices, mu.voices += mu.whole;
	while (*t == ' ')
		t++;
	if (!*t)
		memcpy(mu.title, name, sizeof name);
	return m;
}

// The next (dir 1) or previous (-1) tune of mu.path's folder in the menu's order (the shown name, A-Z in any case; names that show the same:
// their 8.3 names), round its ends, into mu.path. One pass finds this one's shown name, one the nearest beyond it and, for the way
// round, the first of all from the other end. 132 sector reads for 300 files, about 8 ms
typedef struct { char show[MENU_NAME_WIDTH + 1], alt[13]; } mus_name_t;
static int mus_before(const mus_name_t *a, const mus_name_t *b)
{
	int c = strcasecmp(a->show, b->show);
	return c ? c : strcasecmp(a->alt, b->alt);
}
static void mus_step(int dir)
{
	mus_name_t me, near, far, f;
	DIR d;
	char *base = strrchr(mu.path, '/');
	near.alt[0] = far.alt[0] = 0;
	for (int pass = 0; pass < 2; pass++) {
		*base = 0;
		f_opendir(&d, mu.path);
		*base = '/';
		while (f_readdir(&d, &fno) == FR_OK && fno.fname[0]) {
			if (fno.fattrib & (AM_DIR | AM_HID | AM_SYS) || !is_music_file(fno.fname))
				continue;
			menu_short_name(fno.fname, f.show);
			strcpy(f.alt, fno.altname[0] ? fno.altname : fno.fname);
			if (!pass) {
				if (strcasecmp(f.alt, base + 1))
					continue;
				me = f;
				break;
			}
			if (dir * mus_before(&f, &me) > 0 && (!near.alt[0] || dir * mus_before(&f, &near) < 0))
				near = f;
			if (!far.alt[0] || dir * mus_before(&f, &far) < 0)
				far = f;
		}
		f_closedir(&d);
	}
	strcpy(base + 1, near.alt[0] ? near.alt : far.alt);
}

// mu.mix to levels 0-60: less its running mean (a high-pass at 10 Hz: a chip's output has an offset, and rest must be level 30), then by the
// loudest output so far, which sinks by 1/1024 a field, so a quiet tune fills the 60 levels too. Never louder than 60 levels: the peak is
// the field's own before it is used. (No error carried on to the next: it costs 3 dB of noise.) quiet: fields 54 dB down
static void mus_level(void)
{
	int32_t m = mu.peak ? mu.mean : mu.mix[0] << 8, top = 0, p = mu.peak - (mu.peak >> 10);	// (a tune's first: no step from 0 to its offset)
	for (int i = 0; i < mu.lines; i++) {
		int32_t x = mu.mix[i] - (m >> 8);
		m += x;
		mu.mix[i] = x;
		x = x < 0 ? -x : x;
		top = x > top ? x : top;
	}
	mu.mean = m;
	mu.quiet = top < 64 ? mu.quiet + 1 : 0;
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

// Three lines of text, 36 characters from column 2 (the OS's left margin), at the picture's lines 162, 172, 182: drawn every field.
// The third: the kind, the song of the file's (more than one), the time
static void mus_text(void)
{
	char t[37] = "                                    ", *p;
	memcpy(t, mu.kind, strlen(mu.kind));
	if (mu.songs > 1) {
		p = mus_num(t + 24, mu.songs), *p = '/';
		mus_num(p - 1, mu.song + 1);
	}
	t[34] = '0' + mu.sec % 60 / 10, t[35] = '0' + mu.sec % 10, t[33] = ':';
	mus_num(t + 32, mu.sec / 60);
	memset(mu_row(MU_ROWS), 0, MU_TROWS * 40);
	for (int i = MU_ROWS; i < MU_ROWS + MU_TROWS; i++)
		mu_line[i] = MU_TEXT;
	for (int r = 0; r < 3; r++) {
		const char *s = r == 2 ? t : r ? mu.author : mu.title;
		uint8_t *q = (uint8_t *)mu_row(MU_ROWS + 2 + 10 * r) + 2;
		for (int i = 0; i < 36 && s[i]; i++, q++) {
			int c = (s[i] & 0x7F) - 32;
			for (int y = 0; y < 8; y++)
				q[40 * y] = font8[c < 0 ? 0 : c][y];
		}
	}
}

static int mus_shown(void)		// this field: its picture and text, to the Atari; 1: quit
{
	vis_frame(), mus_text();
	return cv_frame();
}

// The session (game_run, once cv.mach is known). ESC, P and QUIT are cv_frame's. A change of tune: the sound down to 0 over a field, a silent
// one, which core 1 shows again and again while the next is opened, then up from 0
void mus_main(void)
{
	bool pal = cv.mach & VID_M_PAL_ANTIC, in = false;
	mu.lines = pal ? VID_LINES_PAL : VID_LINES_NTSC, mu.rate = pal ? 15557 : 15700;
	cv.y0 = 24, cv.ny = 192;
	vis_open();
	for (core_song(); ; ) {
		core_play(), mus_level(), mus_voices();
		if (in)
			vid_fade_in(cv.snd[0], mu.lines), in = false;
		mu.at += mu.lines;
		if (mu.at >= mu.rate)
			mu.at -= mu.rate, mu.sec++;
		uint8_t last = cv.snd[0][mu.lines - 1];
		if (mus_shown())
			return;
		// dir: a tune of the folder; step: one of the file. The end: the file's next, after its last the folder's. A tune gets 3 seconds
		// at least (a file of short sounds would run through the folder)
		int dir = 0, step = 0, down = cv.pad & ~mu.held;
		mu.held = cv.pad;
		if (down & 0x10 || cv.key == 0x07) dir = 1;				// right, *
		if (down & 0x20 || cv.key == 0x06) dir = -1;			// left, +
		if (down & 0x40 || cv.key == 0x0E) step = 1;			// up, -
		if (down & 0x80 || cv.key == 0x0F) step = -1;			// down, =
		if (down & 1 || cv.key == 0x21 || cv.key == 0x0C) vis_next();	// fire, SPACE, RETURN
		if (cv.key == 0x12) vis_colour();						// C
		if ((mu.end && mu.sec > 2) || mu.quiet == (pal ? 150 : 180) || mu.sec == (mu.len ? mu.len : 180)) {
			if (mu.song + 1 < mu.songs)
				step = 1;
			else
				dir = 1;
		}
		if (!dir && !step)
			continue;
		cv.k = mu.lines, vid_fade_audio(cv.snd[0], last, mu.lines);
		if (mus_shown())
			return;
		cv.k = mu.lines, memset(cv.snd[0], 0, mu.lines);
		if (mus_shown())
			return;
		if (dir)
			do			// (a refused file: the one after it; this one, which played, at the latest)
				mus_step(dir);
			while (mus_open());
		else
			mu.song = (mu.song + step + mu.songs) % mu.songs;
		core_song();
		in = true;
	}
}
