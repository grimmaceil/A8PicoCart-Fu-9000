/**
 * The Game Boy's and the 2600's picture and sound as the Atari side takes them, pure C, no SDK: see cvideo.h.
 */
#include <string.h>
#include "cvideo.h"
#include "save.h"

cv_t cv;
set_t set = SET_FIRST;

void cv_start(uint8_t *top, uint8_t *bot)
{
	static const uint8_t up[RAW_REGS] = {0xFF, 1, 1, 7, 0xFF, 0xFF, VPAD_POT_OPEN, VPAD_POT_OPEN, VPAD_POT_OPEN, VPAD_POT_OPEN};
	memset(&cv, 0, sizeof cv);
	cv.top = top, cv.bot = bot, cv.key = 0xFF;
	memcpy(cv.raw, up, sizeof up);
}

// ANTIC starts the list at scan line 8, row 0's: y0 blank lines ($70 is 8, $n0 n + 1), then mode E lines ($0E), each
// with its address ($4E) where the counter can't just go on: the first, $B000's (102) and the bottom view's (192)
int cv_dlist(uint8_t d[NES_DL_MAX], int y0, int ny)
{
	uint8_t *p = d;
	for (int b = y0; b > 0; b -= 8)
		*p++ = b < 8 ? (b - 1) << 4 : 0x70;
	for (int y = y0; y < y0 + ny; y++)
		if (y == y0 || y == 102 || y == 192) {
			unsigned a = 0xA000 + NES_AT(y);
			*p++ = 0x4E, *p++ = a, *p++ = a >> 8;
		} else
			*p++ = 0x0E;
	*p++ = 0x41, *p++ = 0x10, *p++ = 0xBE;		// JVB to the list itself
	return p - d;
}

// record k: line k's writes 1-3, line k - 1's 4-6 (cvideo.h's table). Beside the picture every colour is 0, the TIA's black.
// The Game Boy's black, code 0, isn't sent (the 6502 set it once); its white, code 3, is in the +0 of the lines beside the picture. +6, the session's tag (top, bottom), stays.
// The NES's: no rows (cv.ny 0), the field's PRIOR as that white
void cv_build_field(vid_field_t *f, int lines, int vcs, bool end)
{
	uint8_t *r = f->code, a[4];
	f->lines = lines;
	for (int k = 0; k < lines; k++, r += VID_STRIDE) {
		unsigned y = k - 8;
		uint32_t c = y - cv.y0 < cv.ny ? cv.col[y] : vcs ? 0 : cv.col[cv.y0] >> 24 << 8;	// (unsigned: above the picture is far past ny)
		r[0] = c >> 8, r[1] = c >> 16;
		if (vcs) {
			r[2] = c >> 24, r[VID_STRIDE + 3] = c;		// (COLUBK in the low byte)
			r[VID_STRIDE + 4] = 0x10 | cv.snd[0][k];	// AUDC: volume only
			r[VID_STRIDE + 5] = 0x10 | cv.snd[1][k];
		} else {
			vid_audio_voices(cv.snd[0][k], a);
			r[2] = a[0], r[VID_STRIDE + 3] = a[1], r[VID_STRIDE + 4] = a[2], r[VID_STRIDE + 5] = a[3];
		}
		r[7] = VID_MARK;
	}
	r[7] = end ? 0 : VID_MARK;		// record `lines`: the last line's writes 4-6, and the end
}
