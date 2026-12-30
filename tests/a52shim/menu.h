/* The settings menu (M) in a 5200's or 7800's field (test_a52.c, test_a78.c): its display list walked as ANTIC does, n lines of text round row 120 in mode E, each row
   where cv_row has it, line sel in hand (its first row all lit) and no other; the list again at its end. The text itself: test_osd.c */
#include "osd.h"
#include "font8.h"
static int saves;
const char *save_close(void) { saves++; return 0; }
const char *set_save(void) { return 0; }
int cv_frame(void) { return 1; }
static int menu_ok(const fld_t *f, int n, int sel)
{
	int a = 0, row = 0, at = 0, first = -1, lit = 0;
	for (;;) {
		u8 b = f->win[a++];
		if ((b & 15) == 1)
			return (f->win[a] | f->win[a + 1] << 8) == 0x8000 && first == 120 - OSD_LINE * n / 2 && lit == OSD_LINE * n;
		if (!(b & 15)) { row += (b >> 4 & 7) + 1; continue; }
		if (b & 0x40) at = f->win[a] | f->win[a + 1] << 8, a += 2;
		if ((b & 15) != 14 || at != 0x8000 + NES_AT(row)) return 0;
		if (first < 0) first = row;
		for (int i = 0; i < 40 && !(lit % OSD_LINE); i++) if (f->win[at - 0x8000 + i] != (lit == OSD_LINE * sel ? 0xFF : 0)) return 0;
		row++, lit++, at += 40;
	}
}
