/**
 * The folder's list and the text reader on the screen's 192 lines, drawn by the Pico, a tune going on: the menu's list, order and keys. In flash. A
 * directory is read in slices, 64 entries a field (1 to 3 ms), so that no field is late. What is kept lies in the pictures' place (mu.vis: a picture or
 * a list, never both), but the path of the entry in hand, lst_at: it finds the page again after a text or the screen saver.
 * Design: docs/superpowers/specs/2026-12-29-screen-layer-design.md
 */
#include <string.h>
#include <strings.h>

#include "atari_cart.h"
#include "list.h"
#include "reader.h"

extern FILINFO fno;			// atari_cart.c's: in the arena's last bytes, a core's while one plays, free between two
#define LAST	255
#define LST_FILE	"/PLAYLIST.M3U"
#define LST_N	18						// entries a page, rows 1 to 18 of 21, 9 lines each
typedef struct {
	uint8_t fresh, text;				// fields to draw all in (three buffers); 1: a text, 0: the list
	union {
		struct {
			uint8_t n, cur, scan, with;	// entries on the page, the one in hand (LAST: of a page back); a scan: 1 for lst_at's own entry, 2 for the page; 1: key's own too
			uint8_t up, dn;				// 1: entries before the page, after it
			int8_t way;					// 1 the entries from key on, -1 those before it
			DIR d;
			FILINFO f;					// (fno is a core's memory while a tune plays)
			mus_name_t key, e[LST_N];
		};
		struct {
			rdr_t r;
			FIL fil;
			uint32_t index[268];		// 8,576 lines
		};
	};
} lst_t;
_Static_assert(sizeof(lst_t) <= sizeof mu.vis, "the pictures' place");
static lst_t *const l = (lst_t *)(void *)mu.vis;

static void scan(int stage, int way)
{
	char *base = lst_base;
	base[-1] = 0, f_opendir(&l->d, lst_at), base[-1] = '/';
	l->scan = stage, l->way = way;
	if (stage == 2)
		l->n = l->up = l->dn = 0;
}
void lst_open(void)						// the page that begins with lst_at's entry; with no name in it, or one that is gone, the folder's first
{
	memset(l, 0, sizeof *l);
	l->fresh = 3, l->with = 1;
	scan(*lst_base ? 1 : 2, 1);
}
static void at(int cur) { l->cur = cur, l->fresh = 3, strcpy(lst_base, l->n ? l->e[cur].alt : ""); }		// the bar there
static void slice(void)
{
	mus_name_t e;
	for (int i = 64; i--; ) {
		if (!mus_next(&l->d, &l->f, &e)) {		// the end
			if (l->scan == 1)
				scan(2, 1);
			else if (l->way < 0 && l->n < LST_N)		// (less than a page before: the first page)
				l->cur = l->cur == LAST ? l->n - 1 : l->cur, l->with = 1, memset(&l->key, 0, sizeof l->key), scan(2, 1);
			else {
				for (int a = 0, b = l->n - 1; l->way < 0 && a < b; a++, b--)
					e = l->e[a], l->e[a] = l->e[b], l->e[b] = e;
				l->scan = 0, at(l->cur < l->n ? l->cur : l->n - !!l->n);
			}
			return;
		}
		if (l->scan == 1) {
			if (!strcasecmp(e.alt, lst_base)) {
				l->key = e, scan(2, 1);
				return;
			}
			continue;
		}
		int c = mus_before(&e, &l->key) * l->way, k = LST_N;
		if (c > 0 || (!c && l->with)) {
			*(l->way > 0 ? &l->dn : &l->up) |= l->n == LST_N;
			for (k = l->n < LST_N ? l->n++ : LST_N; k && mus_before(&e, l->e + k - 1) * l->way < 0; k--)
				if (k < LST_N)
					l->e[k] = l->e[k - 1];
			if (k < LST_N)
				l->e[k] = e;
		} else
			*(l->way > 0 ? &l->up : &l->dn) = 1;
	}
}
static void turn(int way, int cur)		// a page on or back, the bar in row cur
{
	l->key = l->e[way > 0 ? l->n - 1 : 0], l->with = 0, l->cur = cur;
	scan(2, way);
}

// A field: the page, where it is new, or the scan's next slice (in that order: a scan writes over what is shown); the tune's row
void lst_field(void)
{
	for (int y = 0; y < MU_ROWS; y++)
		mu_line[y] = MU_TEXT;
	if (l->fresh) {
		l->fresh--;
		if (l->text) {
			uint8_t page[RDR_PAGE_SIZE], *q = (uint8_t *)mu_row(0);
			rdr_draw(&l->r, page);
			for (int i = 0; i < RDR_PAGE_SIZE; i++, q += i % 40 ? 1 : 281) {
				int c = page[i] & 0x7F, x = -(page[i] >> 7);		// (a screen code; the Atari's graphics, 64 to 95: a blank)
				for (int k = 0; k < 8; k++)
					q[40 * k] = font8[c < 64 ? c : c < 96 ? 0 : c - 32][k] ^ x;
			}
			return;
		}
		memset(mu_row(0), 0, MU_ROWS * 40);
		const char *from = mus_from();
		char *base = lst_base, was = *base;
		*base = 0, mu_put(2, 0, 36, mu_walk(lst_at), 0);
		for (int i = 0; i < l->n && !l->scan; i++) {
			int y = 11 + 9 * i;
			mu_put(y, 0, 36, l->e[i].show, i == l->cur);
			if (!l->e[i].file)
				mu_put(y, -2, 1, "/", 0);
			else if (mu.core && !strcasecmp(strrchr(from, '/') + 1, l->e[i].alt) && !strncasecmp(from, lst_at, base - lst_at))
				mu_put(y, -2, 1, "*", 0);
		}
		*base = was;
		mu_put(182, 0, 36, "Esc menu   B back   P pause", 0);
	} else if (!l->text && l->scan)
		slice();
	if (!l->text) {
		char t[12];
		memset(t, ' ', 11), t[11] = 0;
		if (mu.core)
			mus_time(t + 10, mu.sec);
		mu_put(173, 0, 29, mu.core ? mu.name : mu.title, 0), mu_put(173, 29, 7, t + 4, 0);
	}
}
void lst_new(void) { l->fresh = 3; }

// The keys, down as mus_main has them: 1: lst_at is a tune, to be played; 2: to the menu, which opens lst_at if mu.go
int lst_key(uint8_t down, uint8_t k)
{
	int lr = (down >> 4 & 1) - (down >> 5 & 1), ud = (down >> 6 & 1) - (down >> 7);
	char *base = lst_base;
	if (l->text) {
		if (rdr_jump(&l->r, -ud + (RDR_TEXT_ROWS - 1) * lr))
			l->fresh = 3;
		if (down & 1 || k == 0x1C)
			lst_open();
		return 0;
	}
	if (k == 0x1C)
		return mu.go = 0, 2;
	if (l->scan)
		return 0;
	if (k == 0x15 || (lr < 0 && !l->up && !l->cur)) {		// B, left on the first entry: the folder above, on this one
		if (base > lst_at + 1)
			base[-1] = 0, lst_open();
		return 0;
	}
	if (!l->n)
		return 0;
	if (lr < 0)							// a page back, on the first to its first entry; on, on the last to its last
		l->up ? turn(-1, l->cur) : at(0);
	else if (lr > 0)
		l->dn ? turn(1, l->cur) : at(l->n - 1);
	else if (ud > 0)
		l->cur ? at(l->cur - 1) : l->up ? turn(-1, LAST) : (void)0;
	else if (ud < 0)
		l->cur < l->n - 1 ? at(l->cur + 1) : l->dn ? turn(1, 0) : (void)0;
	if (lr || ud)
		return 0;
	if (!(down & 1))
		return 0;
	if (!l->e[l->cur].file) {
		if (strlen(lst_at) < 240)
			strcat(lst_at, "/"), lst_open();
	} else if (is_music_file(l->e[l->cur].show) || is_music_file(base))
		return 1;
	else if (is_text_file(base)) {
		if (f_open(&l->fil, lst_at, FA_READ) == FR_OK)		// (over the list's part of the place: nothing of it is used from here on)
			l->text = 1, l->fresh = 3, rdr_open(&l->r, rd_file_read, &l->fil, f_size(&l->fil), l->index, 268, base);
		else
			lst_open();
	} else
		return mu.go = 1, 2;
	return 0;
}

// atari_cart.c's, in the menu: /PLAYLIST.M3U with path as one line more or, path NULL, its last off (the file with the last one); its entries then
int lst_add(char *path)
{
	FIL f;
	char s[256];
	int n = 0;
	bool ended = 1;
	uint32_t at, last = 0;
	if (f_open(&f, LST_FILE, FA_READ | FA_WRITE | FA_OPEN_ALWAYS) != FR_OK)
		return 0;
	for (; at = f_tell(&f), f_gets(s, sizeof s, &f); ended = strchr(s, '\n') != NULL)
		if (*s != '#' && (uint8_t)*s > ' ')
			last = at, n++;
	if (path)
		mus_entry(path), strrchr(path, '/')[1] = 0,		// (by its long name, for a PC)
		f_puts(ended ? "" : "\r\n", &f), f_puts(path, &f), f_puts(fno.fname, &f), n += f_puts("\r\n", &f) > 0;		// (a PC's last line may have no end)
	else if (n)
		n--, f_lseek(&f, last), f_truncate(&f);
	f_close(&f);
	if (!n)
		f_unlink(LST_FILE);
	return n;
}

// atari_cart.c's, after any session: 0: not one that was left from the list; 3: the menu's screen saver; else its folder to dir, the entry's names to alt
// and show, 1: the menu shows the folder, 2: and opens the entry
int mus_end(char *dir, char *alt, char *show)
{
	if (cv.own != 2)
		return 0;
	cv.own = 0;							// (a 5200 game's session doesn't clear it)
	if (mu.page > 2)
		return 3;
	char *base = lst_base;
	base[-1] = 0, strcpy(dir, lst_at), strcpy(alt, base), strcpy(show, l->e[l->cur].show);
	return 1 + mu.go;
}
