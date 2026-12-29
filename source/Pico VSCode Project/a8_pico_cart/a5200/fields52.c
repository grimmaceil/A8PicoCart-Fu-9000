/* fields52.c - the two fields of a session whose picture the Atari's own chips make (a5200.h; the 5200's and the 7800's): core 1's, whichever machine makes
   them. First in the arena (memmap_custom.ld), the machine's own variables behind them */
#include <string.h>
#include "types52.h"
#include "../vpad.h"
#include "../a5player.h"
fld_t fl[2], *volatile a52_f; volatile u8 a52_raw[16];

void fields_open(void)
{
	static const u8 stub[8] = { 0xAD,0x0B,0xD4, 0xF0,0xFB, 0x4C,0xEE,0xBF };	/* no field yet: past line 0, then its wait again */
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
