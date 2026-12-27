/* The Atari 5200's session (a5200/a52_open.c, a52.c) on the PC, with a made-up game (own code, below): the sizes taken and refused, the .CAR's
   header, where 8K lands, the game's colour writes in the field's stream at their lines, a button, a key, a pause of the game's, ESC's way out.
   Core 1 is played by core1(), called where core 0 would wait. Against atari800 with real games: the maintainer's, not in the repository */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "a52.h"
#include "vpad.h"
#include "../a5player.h"
#include "hardware/sync.h"
volatile u8 vid_quit_req; u8 __a52_start[1]; extern u8 __a52_end[1] __attribute__((alias("__a52_start")));
static u8 file[70000]; static u16 list[140]; static int n, bad, count[256];
#define CHECK(x) ((x) ? 0 : (bad++, printf("FAIL line %d: %s\n", __LINE__, #x)))

/* $BF00: SEI, CLD; then for ever: $C01A (the background) $46 from line 64 on, from line 128 on $84 with the button up, $1A with it down, $C8 when a key is down */
static const u8 game[] = { 0x78, 0xD8, 0xA9,0x20, 0xCD,0x0B,0xD4, 0xD0,0xFB, 0xA9,0x46, 0x8D,0x1A,0xC0, 0xA9,0x40, 0xCD,0x0B,0xD4, 0xD0,0xFB,
	0xA2,0x84, 0xAD,0x10,0xC0, 0xD0,0x02, 0xA2,0x1A, 0xAD,0x0F,0xE8, 0x29,0x04, 0xD0,0x02, 0xA2,0xC8, 0x8E,0x1A,0xC0, 0x4C,0x02,0xBF };

static void made(int at, int size)	/* the game at the end of its size */
{
	memset(file, 0, sizeof file); memcpy(file + at + size - 0x100, game, sizeof game);
	u8 *h = file + at + size - 4; h[0] = 0; h[1] = 0xFF; h[2] = 0; h[3] = 0xBF;	/* $BFFD = $FF: started at once, no title */
}
/* a colour's store in a field: LDA/LDX/LDY #v and a store to $D01A, both in the stream */
static int has(const fld_t *f, u8 v)
{
	int imm = 0, sta = 0;
	for (int p = 0; p < NPIECE; p++) for (int i = 0; i < (p & 1 ? 192 : 254); i++) { const u8 *s = f->str + p * 256 + i;
		imm |= (s[0] == 0xA9 || s[0] == 0xA2 || s[0] == 0xA0) && s[1] == v; sta |= (s[0] & 0xFC) == 0x8C && s[1] == 0x1A && s[2] == 0xD0; }
	return imm && sta;
}
void core1(void)
{
	if (a52_f->next == a52_f && n) { puts("FAIL: no field ready"); exit(1); }
	fld_t *f = a52_f = a52_f->next;
	if (!n) a52_raw[10] = 1;
	for (int v = 0; v < 256; v++) count[v] = has(f, v);
	if (n == 6) { CHECK(count[0x46]); CHECK(count[0x84]); CHECK(!count[0x1A]); CHECK(!count[0xC8]); a52_raw[RAW_TRIG0] = 0; }	/* the trigger down */
	if (n == 12) { CHECK(count[0x46]); CHECK(count[0x1A]); CHECK(!count[0x84]); a52_raw[RAW_TRIG0] = 1; a52_raw[RAW_CONSOL] = 6; }		/* START down */
	if (n == 18) { CHECK(count[0xC8]); a52_raw[RAW_CONSOL] = 7; a52_raw[RAW_KBCODE] = 0x1C; a52_raw[RAW_SKSTAT] = 0xFB; }						/* ESC */
	if (n > 18 && f->str[0] == 0x4C && f->str[1] == (A5_GONE & 255) && f->str[2] == A5_GONE >> 8) vid_quit_req = 1;
	if (++n > 24) { puts("FAIL: ESC doesn't end it"); exit(1); }
}
int main(void)
{
	for (int i = 0; i < 140; i++) list[i] = i;
	static const int ok[] = { 0x1000, 0x2000, 0x4000, 0x8000, 0xA000 };
	for (int i = 0; i < 5; i++) { made(0, ok[i]); CHECK(!a52_open(list, (uintptr_t)file, ok[i])); }
	CHECK(a52_open(list, (uintptr_t)file, 0x3000)); CHECK(a52_open(list, (uintptr_t)file, 0x10000));
	made(16, 0x2000); memcpy(file, "CART\0\0\0\23", 8);
	CHECK(!a52_open(list, (uintptr_t)file, 0x2010)); CHECK(!memcmp(mem + 0xBF00, game, sizeof game)); CHECK(!memcmp(mem + 0x9F00, game, sizeof game));
	a52_main();
	CHECK(vid_quit_req);
	printf("test_a52: %s\n", bad ? "FAIL" : "PASS"); return bad != 0;
}
