/* fields52.c - the two fields of a session whose picture the Atari's own chips make (a5200.h; the 5200's and the 7800's): core 1's, whichever machine makes
   them. First in the arena (memmap_custom.ld), the machine's own variables behind them */
#include <string.h>
#include "types52.h"
#include "../vpad.h"
#include "../a5player.h"
#include "../cvideo.h"
fld_t fl[2], *volatile a52_f; volatile u8 a52_raw[16];

/* ANTIC's list and players' page, the inputs to core 0, POT3 the last of them, and the pots' next scan: 228 lines, over before the next read. (In flash: 14 reads a field) */
const u16 chores[NCHORE][2] = { {0,0xD402}, {0x80,0xD403}, {0x80,0xD407}, {0xD300,0xD5E0}, {0xD010,0xD5E1}, {0xD011,0xD5E2}, {0xD01F,0xD5E3}, {0xD20F,0xD5E4}, {0xD209,0xD5E5}, {0xD200,0xD5E6}, {0xD201,0xD5E7}, {0xD202,0xD5E8}, {0xD203,0xD5E9}, {0,0xD20B} };
static const u8 stub[8] = { 0xAD,0x0B,0xD4, 0xF0,0xFB, 0x4C,0xEE,0xBF };	/* past line 0, then its wait again: a field that is over */

/* The text's rows alone, by a list of their own, in 158 bytes of stream: every register that shows or sounds, then what any field reads. Whole in itself, after a RESET too */
void fields_menu(fld_t *f, int y, int n)
{
	static const u16 still[14][2] = { {0x22,0xD400}, {0x0E,0xD018}, {1,0xD01B}, {0,0xD01A}, {0,0xD01D}, {0,0xD00D}, {0,0xD00E}, {0,0xD00F}, {0,0xD010}, {0,0xD011}, {0,0xD201}, {0,0xD203}, {0,0xD205}, {0,0xD207} };
	u8 *o = f->str, *d = f->win; int k = cv_dlist(d, y, n);
	for (int i = 0; i < k; i++) if (d[i] == 0x4E) d[i += 2] -= 0x20;		/* (the window's at $8000 here, the list at its start) */
	d[k - 2] = 0; d[k - 1] = 0x80; f->win[0x1FFC] = 1;
	for (int i = 0; i < 14 + NCHORE; i++) { const u16 *c = i < 14 ? still[i] : chores[i - 14];
		*o++ = c[0] < 0x100 ? 0xA9 : 0xAD; *o++ = c[0]; if (c[0] >= 0x100) *o++ = c[0] >> 8;
		*o++ = 0x8D; *o++ = c[1]; *o++ = c[1] >> 8; }
	memcpy(o, stub, 8);
}

void fields_open(void)
{
	/* $BFC0-$BFFF, the end of every odd piece: the slide (n bytes before its RTS last n + 1 cycles), the wait for line 0, the header: a cartridge, started; both vectors */
	static const u8 end[21] = { 0xC5, 0xEA, 0x60, 0xAD,0x0B,0xD4, 0xD0,0xFB, 0x8D,0x0A,0xD4, 0x4C,0,0xBE, 0, A5_START & 255, A5_START >> 8, 0, 4, A5_START & 255, A5_START >> 8 };
	for (int i = 0; i < 2; i++) { fld_t *f = &fl[i];
		f->next = f; f->win[0x1FFC] = 0xFF;		/* $9FFC not 0 (a52_field()'s end) before the field's first making too */
		for (int j = 0; j < 32; j++) f->pg[j] = f->win + 0x2000 + j * 256;	/* (win, code, str lie in a row) */
		memcpy(f->code, a5player_bin, 512); memcpy(f->str, stub, 8);
		for (int j = 1; j < NPIECE; j += 2) memset(f->str + j * 256 + 192, 0xC9, 43), memcpy(f->str + j * 256 + 235, end, 21); }
	a52_f = fl;
	for (int i = 0; i < RAW_REGS; i++) a52_raw[i] = i < RAW_POT0 ? 0xFF : 228;
}
