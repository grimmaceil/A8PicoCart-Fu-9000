/* The Atari 5200's session (a5200/a52_open.c, a52.c) on the PC, with a made-up game (own code, below): the sizes taken and refused, the .CAR's
   header, where 8K lands, the game's colour writes in the field's stream at their lines, a button, a key, S, SHIFT and SPACE,
   ESC's way out; P: one field, whole in itself and silent, for as long as the pause lasts, then the game goes on; ESC and S in a pause.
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

/* $BF00: SEI, CLD, SKCTL 3; then for ever: from line 64 on the background is POT0 with the pots' power on (CONSOL's bit 2), from line 128 on POT0 with it off */
static const u8 pots[] = { 0x78, 0xD8, 0xA9,0x03, 0x8D,0x0F,0xE8, 0xA9,0x20, 0xCD,0x0B,0xD4, 0xD0,0xFB, 0xA9,0x04, 0x8D,0x1F,0xC0, 0xAE,0x00,0xE8, 0x8E,0x1A,0xC0, 0xA9,0x40, 0xCD,0x0B,0xD4, 0xD0,0xFB,
	0xA9,0x00, 0x8D,0x1F,0xC0, 0xAE,0x00,0xE8, 0x8E,0x1A,0xC0, 0x4C,0x07,0xBF };
static int pot;
static void made(int at, int size)	/* the game at the end of its size */
{
	memset(file, 0, sizeof file); if (pot) memcpy(file + at + size - 0x100, pots, sizeof pots); else memcpy(file + at + size - 0x100, game, sizeof game);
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
/* LDA #v, STA a in the field */
static int store(const fld_t *f, int a, u8 v)
{
	for (int p = 0; p < NPIECE; p++) for (int i = 0; i < 188; i++) { const u8 *s = f->str + p * 256 + i; if (s[0] == 0xA9 && s[1] == v && s[2] == 0x8D && s[3] == (a & 255) && s[4] == a >> 8) return 1; }
	return 0;
}
static void key(u8 code, u8 sk) { a52_raw[RAW_KBCODE] = code; a52_raw[RAW_SKSTAT] = sk; }
static void leave(const fld_t *f) { if (f->str[0] == 0x4C && f->str[1] == (A5_GONE & 255) && f->str[2] == A5_GONE >> 8) vid_quit_req = 1; }
/* P: the sound on at 6; P down at 10, up at 14, S at 20, P again at 30; and at 50 with ESC at 60 */
static void core1p(void)
{
	static fld_t *h; static int held; fld_t *f = a52_f = a52_f->next; int same = f->next == f && f == h; h = f; a52_raw[RAW_POT0 + 3] = 228;	/* (the field's last word to core 0) */
	if (!n) a52_raw[10] = 1;
	if (n == 6) S.last_[49] = 0xAF;
	if (n == 10) CHECK(!same), key(0x0A, 0xFB);
	if (n == 14) key(0x0A, 0xFF);
	if (n >= 15 && n <= 30 || n >= 55 && n <= 60) { held += same; CHECK(same); CHECK(store(f, 0xD201, 0xA0)); CHECK(!store(f, 0xD201, 0xAF)); CHECK(store(f, 0xD400, S.last_[32])); CHECK(has(f, 0x46)); }
	if (n == 20) key(0x3E, 0xFB);
	if (n == 24) key(0x3E, 0xFF);
	if (n == 30) CHECK(held == 16), key(0x0A, 0xFB);
	if (n == 32) a52_raw[RAW_TRIG1] = 0;
	if (n == 36) CHECK(!S.trig[0]), a52_raw[RAW_TRIG1] = 1;		/* the S of the pause */
	if (n > 30 && n < 36) held |= store(f, 0xD201, 0xAF) << 8;		/* on again: the game's own volume */
	if (n == 36) CHECK(held >> 8);
	if (n >= 36 && n < 50) CHECK(!same);
	if (n == 40) key(0x0A, 0xFF);
	if (n == 50) key(0x0A, 0xFB);
	if (n == 60) key(0x1C, 0xFB);
	if (n > 60) leave(f);
	if (++n > 66) { puts("FAIL: ESC doesn't end a pause"); exit(1); }
}
static int pausing;
/* a stick: 114 at rest and 6 to the left, and 228 with the power off (13 games ask so whether it is a trak-ball, which stays at 114) */
static void core1t(void)
{
	fld_t *f = a52_f = a52_f->next; a52_raw[RAW_POT0 + 3] = 228;
	if (!n) a52_raw[10] = 1;
	if (n == 6) { CHECK(has(f, 114)); CHECK(has(f, 228)); CHECK(!has(f, 6)); a52_raw[RAW_PORTA] = 0xBB; }		/* (both ports: the pause test left them changed over) */
	if (n == 12) { CHECK(has(f, 6)); CHECK(has(f, 228)); CHECK(!has(f, 114)); vid_quit_req = 1; }
	n++;
}
void core1(void)
{
	if (pot) { core1t(); return; }
	if (pausing) { core1p(); return; }
	if (a52_f->next == a52_f && n) { puts("FAIL: no field ready"); exit(1); }
	fld_t *f = a52_f = a52_f->next;
	if (!n) a52_raw[10] = 1;
	for (int v = 0; v < 256; v++) count[v] = has(f, v);
	if (n == 6) { CHECK(count[0x46]); CHECK(count[0x84]); CHECK(!count[0x1A]); CHECK(!count[0xC8]); a52_raw[RAW_TRIG0] = 0; }	/* the trigger down */
	if (n == 12) { CHECK(count[0x46]); CHECK(count[0x1A]); CHECK(!count[0x84]); a52_raw[RAW_TRIG0] = 1; a52_raw[RAW_CONSOL] = 6; }		/* START down */
	if (n == 18) { CHECK(count[0xC8]); CHECK((S.kbcode | 0x20) == 0x39); a52_raw[RAW_CONSOL] = 7; }
	if (n == 24) { CHECK(count[0x84]); a52_raw[RAW_TRIG1] = 0; key(0x3E, 0xFB); }				/* S, held: port 2's trigger is controller 1's, once changed over */
	if (n == 30) { CHECK(count[0x1A]); CHECK(!S.trig[0]); CHECK(S.trig[1]); key(0x3E, 0xFF); }
	if (n == 36) { CHECK(!S.trig[0]); key(0x3E, 0xFB); }															/* S again: back */
	if (n == 42) { CHECK(S.trig[0]); CHECK(!S.trig[1]); a52_raw[RAW_TRIG1] = 1; CHECK(S.skstat & 8); key(0x3E, 0xF7); }		/* SHIFT: controller 1's top button, */
	if (n == 48) { CHECK(!(S.skstat & 8)); S.conmask = 14; }														/* not controller 2's */
	if (n == 54) { CHECK(S.skstat & 8); key(0x21, 0xFB); }															/* SPACE: controller 2's, */
	if (n == 60) { CHECK(!(S.skstat & 8)); S.conmask = 15; }
	if (n == 66) { CHECK(S.skstat & 8); key(0x1C, 0xFB); }															/* not controller 1's. ESC */
	if (n > 66) leave(f);
	if (++n > 72) { puts("FAIL: ESC doesn't end it"); exit(1); }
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
	CHECK(!a52_open(list, (uintptr_t)file, 0x2010)); pausing = 1; n = 0; a52_main(); CHECK(vid_quit_req);
	pot = 1; pausing = n = 0; memset(&S, 0, sizeof S); memset(mem, 0, sizeof mem); made(0, 0x2000);	/* (the cart clears its arena itself) */
	 CHECK(!a52_open(list, (uintptr_t)file, 0x2000)); a52_main(); CHECK(n == 13);
	printf("test_a52: %s\n", bad ? "FAIL" : "PASS"); return bad != 0;
}
