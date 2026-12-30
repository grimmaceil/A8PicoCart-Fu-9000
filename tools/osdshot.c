/**
 * A console game's menu (M) as the firmware's own osd.c draws it, for tools/mkshots.sh:  osdshot MACH SEL     (cvideo.h's CV_*; the line in hand)
 * The first line of the band and its height, then a row of 160 pixels' codes a line, as digits
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "osd.h"
#include "save.h"
#include "font8.h"
int cv_frame(void) { return 1; }
const char *save_close(void) { return 0; }
const char *set_save(void) { return 0; }
static uint8_t win[8192], bot[8192], in[RAW_REGS];
int main(int n, char **v)
{
	(void)n;
	int m = atoi(v[1]);
	osd_t o = {0};
	vpad_t p[2];
	memset(p, 0, sizeof p), memset(in, 0xFF, sizeof in);
	cv.top = win, cv.bot = bot, cv.sw = 0x3F, cv.key = 0xFF, set.gb_light = 3;		// (a session's start)
	osd_open(&o, m), osd_field(&o, m, p, in);
	for (int i = 0; i < 2 * atoi(v[2]); i++)
		in[RAW_PORTA] ^= 2, osd_field(&o, m, p, in);				// (the stick down, up)
	printf("%d %d\n", o.y, o.n);
	for (int y = o.y; y < o.y + o.n; y++, putchar('\n'))
		for (int x = 0; x < 160; x++)
			putchar('0' + (cv_row(y)[x >> 2] >> (6 - 2 * (x & 3)) & 3));
}
