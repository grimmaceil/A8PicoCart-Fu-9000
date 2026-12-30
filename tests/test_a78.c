/* The Atari 7800's session (a7800/a78_open.c, a78.c, a78_pic.c) on the PC, with a made-up game (own code, below): the sizes and boards taken and refused, the header, a
   bank; MARIA's sprite in the field's window at its place, its colour and the background's in the stream; two sticks with two buttons, RESET, SELECT, PAUSE,
   the memory card on port 2,   S; G: grey; P: one silent field for as long as the pause lasts; a late core 0 leaves a picture out, not the game; ESC's way out.
   Core 1 is played by core1(), called where core 0 would wait. Against Pi7800 with real games, and in Altirra: the maintainer's, not in the repository */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "a78.h"
#include "save.h"
#include "a5200.h"
#include "vpad.h"
#include "../a5player.h"
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "menu.h"
const char *a78_open(u8 *ram, const uint16_t *l, uintptr_t b, uint32_t size); void a78_main(void);
volatile u8 vid_quit_req; u8 __a78_end[4096]; extern u8 __a52_start[4096] __attribute__((alias("__a78_end")));
static u8 file[600000]; static u16 list[1200]; static int n, bad, slow; static u32 us;
#define CHECK(x) ((x) ? 0 : (bad++, printf("FAIL line %d: %s\n", __LINE__, #x)))
uint32_t time_us_32(void) { return us; }

/* $FF00: SEI, CLD, the stack; palette 1's colour 2 $3A, the list of lists at $FE00, the DMA on; then a frame: past the display, its number to $1900, the inputs to
   $1901-$1908 (SWCHA, SWCHB, INPT0-5), the background $46, or what $C000 has with the left button down, or $2C with the right one; till the display again */
static const u8 game[] = { 0x78, 0xD8, 0xA2,0xFF, 0x9A, 0xA9,0x3A, 0x85,0x26, 0xA9,0xFE, 0x85,0x2C, 0xA9,0x00, 0x85,0x30, 0xA9,0x40, 0x85,0x3C,
	/* $FF15 */ 0x24,0x28, 0x10,0xFC, 0xEE,0x00,0x19, 0xAD,0x80,0x02, 0x8D,0x01,0x19, 0xAD,0x82,0x02, 0x8D,0x02,0x19, 0xA2,0x05, 0xB5,0x08, 0x9D,0x03,0x19, 0xCA, 0x10,0xF8,
	0xA9,0x46, 0x24,0x09, 0x10,0x03, 0xAD,0x00,0xC0, 0x24,0x08, 0x10,0x02, 0xA9,0x2C, 0x85,0x20, 0x24,0x28, 0x30,0xFC, 0x4C,0x15,0xFF };
/* $F000: tests/vcs/mka26.py's "card", which runs first: a byte of the memory card at $1234 to $83, $22 more written there, read again to $84; $82: $84, if all was acknowledged */
static const u8 cards[] = {
	0x78,0xD8,0xA2,0xFF,0x9A,0xE8,0x8A,0x95,0x00,0xE8,0xD0,0xFB,0x4C,0x93,0xF0,0xA9,0x0C,0x8D,0x80,0x02,0x8D,0x81,0x02,0xA9,0x08,0x8D,0x80,0x02,0xA9,0x00,0x8D,0x80,
	0x02,0x60,0xA9,0x08,0x8D,0x80,0x02,0xA9,0x0C,0x8D,0x80,0x02,0x60,0x85,0x80,0xA2,0x08,0xA9,0x00,0x06,0x80,0x90,0x02,0xA9,0x04,0x8D,0x80,0x02,0x09,0x08,0x8D,0x80,
	0x02,0x29,0x04,0x8D,0x80,0x02,0xCA,0xD0,0xE8,0xA9,0x08,0x8D,0x81,0x02,0x8D,0x80,0x02,0xAD,0x80,0x02,0x29,0x04,0x05,0x82,0x85,0x82,0xA9,0x00,0x8D,0x80,0x02,0xA9,
	0x0C,0x8D,0x81,0x02,0x60,0xA9,0x08,0x8D,0x81,0x02,0xA2,0x08,0xA9,0x08,0x8D,0x80,0x02,0xAD,0x80,0x02,0x4A,0x4A,0x4A,0x26,0x81,0xA9,0x00,0x8D,0x80,0x02,0xCA,0xD0,
	0xEB,0xA9,0x08,0x8D,0x80,0x02,0xA9,0x00,0x8D,0x80,0x02,0xA9,0x0C,0x8D,0x81,0x02,0xA5,0x81,0x60,0x20,0x0F,0xF0,0xA9,0xA0,0x20,0x2D,0xF0,0xA9,0x12,0x20,0x2D,0xF0,
	0xA9,0x34,0x20,0x2D,0xF0,0x20,0x0F,0xF0,0xA9,0xA1,0x20,0x2D,0xF0,0x20,0x65,0xF0,0x85,0x83,0x20,0x22,0xF0,0x20,0x0F,0xF0,0xA9,0xA0,0x20,0x2D,0xF0,0xA9,0x12,0x20,
	0x2D,0xF0,0xA9,0x34,0x20,0x2D,0xF0,0xA5,0x83,0x18,0x69,0x22,0x20,0x2D,0xF0,0x20,0x22,0xF0,0x20,0x0F,0xF0,0xA9,0xA0,0x20,0x2D,0xF0,0xA9,0x12,0x20,0x2D,0xF0,0xA9,
	0x34,0x20,0x2D,0xF0,0x20,0x0F,0xF0,0xA9,0xA1,0x20,0x2D,0xF0,0x20,0x65,0xF0,0x85,0x84,0x20,0x22,0xF0,0xA5,0x82,0x09,0x84,0x85,0x82,0xA9,0x00,0x8D,0x81,0x02,0x4C,
	0x00,0xFF };
static u8 card[32768];
static void made(int size, int type)
{
	memset(file, 0, sizeof file); u8 *e = file + 128 + size; memcpy(file + 1, "ATARI7800", 9); file[53] = type >> 8; file[54] = type;
	memcpy(e - 0x100, game, sizeof game); e[-0x100 + 0xF9] = 0xF7; e[-3] = 0xFF; e[-4] = 0; e[-0x4000] = 0x1A;	/* RESET $FF00; $C000 */
	if (type == 0x100) memcpy(e - 0x2100, e - 0x100, 0x100);		/* (Activision's last 16K come in halves changed over: $E000 is the first) */
	/* $FE00: zones of 16 lines: three empty ones (the list at $FE80), one with the sprite (its list at $FE90), empty ones; the sprite: palette 1, 2 bytes at $D000, at 40; its first row: colour 2 all over */
	u8 *z = e - 0x200; for (int i = 0; i < 16; i++) z[i * 3] = 15, z[i * 3 + 1] = 0xFE, z[i * 3 + 2] = i == 3 ? 0x90 : 0x80;
	static const u8 dl[] = { 0x00, 0x3E, 0xD0, 40, 0, 0 }; memcpy(z + 0x90, dl, 6); for (int i = 0; i < 16; i++) if (0xD000 + i * 256 < 0xFE00) memset(e - 0x3000 + i * 256, 0xAA, 2);
}
static int store(const fld_t *f, int a, u8 v)		/* LDA #v, STA a in the field, to its end, JMP $BFEE: behind that are an older one's bytes */
{
	for (int p = 0; p < NPIECE; p++) for (int i = 0; i < 188; i++) { const u8 *s = f->str + p * 256 + i; if (s[0] == 0x4C && s[1] == 0xEE && s[2] == 0xBF) return 0; if (s[0] == 0xA9 && s[1] == v && s[2] == 0x8D && s[3] == (a & 255) && s[4] == a >> 8) return 1; }
	return 0;
}
static int loud(const fld_t *f) { int k = 0; for (int i = 0; i < 4; i++) for (int v = 1; v < 16; v++) k |= store(f, 0xD201 + 2 * i, 0x10 | v); return k; }
static void key(u8 code, u8 sk) { a52_raw[RAW_KBCODE] = code; a52_raw[RAW_SKSTAT] = sk; }
#define RAM(a) ram7[(a) - 0x1800]
#define IN(a, b, c, d, e, f, g, h) CHECK(!memcmp(&RAM(0x1901), ((const u8 []){ a, b, c, d, e, f, g, h }), 8))
/* paddles: the test program for the carts (tests/pads/pad78.asm), each INPT's lines as its screen has them, the characters at $2200: 380 at 228 counts, as the 2600's (vcs_core.cpp). INPT0 is pin 5's, POT1.
   In both ports; one with nothing in it never comes, dashes. A paddle at its right end (1) is no Joy2B+; the buttons are the stick's right and left */
static int pads, row; static u8 pic[240][160];
static void paddles(void)
{
	static const u8 p[][5] = { {228, 228, 228, 228, 0xFF}, {20, 200, 228, 228, 0xF7}, {1, 114, 228, 228, 0xFB}, {60, 100, 150, 8, 0x7F}, {1, 1, 228, 90, 0xBF}, {113, 115, 200, 201, 0xFF} };
	int i = pads / 12; us += 16688; row = 0; a52_f = a52_f->next; a52_raw[10] = 1;
	if (pads % 12 == 11) CHECK(S7.in[12] & S7.in[13] & 0x80);		/* (all the way left, 228, is no Joy2B+'s button) */
	if (pads % 12 == 11) for (int l = 0; l < 4; l++) {
		int own = i > (l < 2 ? 0 : 2), v = own ? p[i][l ^ 1] : 240, w = v * 380 / 228, at = 0x2200 + 20 * ((const u8 []){ 4, 5, 7, 8 })[l], k = 0;
		for (int c = 3; c < 6; c++) k = k * 10 + RAM(at + c) - 16;
		CHECK(own ? k >= w - 2 && k <= w + 1 : RAM(at + 3) == '-' - 32);
		if (bad) printf("pots %d, INPT%d: %d lines, not %d\n", i, l, k, w);
		CHECK((RAM(at + 18) == '*' - 32) == !(p[i][4] & ((const u8 []){ 8, 4, 128, 64 })[l])); }
	if (pads == 2 || pads == 4) key(0x3E, pads == 2 ? 0xFB : 0xFF);		/* S: the ports as they were */
	if (++pads == 72) { key(0x1C, 0xFB); return; }
	if (pads > 72) { vid_quit_req = 1; return; }
	i = pads / 12; memcpy((void *)(a52_raw + RAW_POT0), p[i], 4); a52_raw[RAW_PORTA] = p[i][4];
}
void core1(void)
{
	if (pads) { paddles(); return; }
	static fld_t *was; static u8 frame; fld_t *f = a52_f = a52_f->next; int same = f->next == f && f == was; was = f; us += 16688 + slow; a52_raw[RAW_POT0 + 3] = 228;
	if (!n) a52_raw[10] = 1;		/* A5_GO */
	if (n == 5) {
		CHECK(RAM(0x2083) == 0xFF && RAM(0x2084) == 0x21 && RAM(0x2082) == 0x84 && card[0x1234] == 0x21);
		/* the zone of the sprite: MARIA's lines 48-63, its last row first; the row it has nothing in ends it. 40 bytes a line from $8800 on, no break before line 51 */
		const u8 *l = f->win + 0x800 + 49 * 40; for (int i = 0; i < 40; i++) CHECK(!l[i] == !(i == 10 || i == 11)); CHECK(l[10] == l[11] && (l[10] == 0x55 || l[10] == 0xAA || l[10] == 0xFF));
		CHECK(store(f, 0xD01A, 0x46)); CHECK(store(f, 0xD015 + l[10] / 0x55, 0x3A)); CHECK(f->win[0x1FFC] == 1);
		IN(0xFF, 0xFF, 0, 0, 0, 0, 0x80, 0x80);
		a52_raw[RAW_PORTA] = 0xD7; a52_raw[RAW_TRIG0] = 0; a52_raw[RAW_CONSOL] = 6; }		/* stick 1 right, stick 2 down; fire; START */
	if (n == 9) { IN(0x7D, 0xFE, 0, 0x80, 0, 0, 0, 0x80); CHECK(store(f, 0xD01A, 0x1A)); a52_raw[RAW_PORTA] = 0xEF; a52_raw[RAW_TRIG0] = 1; a52_raw[RAW_TRIG1] = 0; a52_raw[RAW_CONSOL] = 1; key(0, 0xF7); }	/* 2 up is 1's; SHIFT; SELECT, OPTION */
	if (n == 13) { IN(0xFF ^ 1, 0xF5, 0x80, 0, 0, 0x80, 0, 0); CHECK(store(f, 0xD01A, 0x2C)); a52_raw[RAW_PORTA] = 0xFF; a52_raw[RAW_TRIG1] = 1; a52_raw[RAW_CONSOL] = 7; key(0x21, 0xFB); }		/* SPACE: 2's second */
	if (n == 17) { IN(0xFF, 0xFF, 0, 0, 0x80, 0, 0x80, 0); key(0x3E, 0xFB); }		/* S: the ports changed over */
	if (n == 19) key(0x3E, 0xFF), a52_raw[RAW_TRIG1] = 0;
	if (n == 23) { IN(0xFF, 0xFF, 0, 0x80, 0, 0, 0, 0x80); a52_raw[RAW_TRIG1] = 1; }
	/* G: the colours' brightness alone, and the colours again. Held, it is one key */
	if (n == 45) key(0x3D, 0xFF);
	if (n == 46) CHECK(store(f, 0xD01A, 0x46) && !store(f, 0xD01A, 0x06)), key(0x3D, 0xFB);
	if (n == 48) CHECK(store(f, 0xD01A, 0x06) && !store(f, 0xD01A, 0x46)), key(0x3D, 0xFF);
	if (n == 49) CHECK(store(f, 0xD01A, 0x06)), key(0x3D, 0xFB);
	if (n == 51) CHECK(store(f, 0xD01A, 0x46) && !store(f, 0xD01A, 0x06)), key(0x3D, 0xFF);
	/* a voice of the TIA's: AUDC0 4, AUDF0 4, AUDV0 12, as a game would have written them. M at 30, up at 33, again at 40 */
	if (n == 24) S7.ch[0].c = 4, S7.ch[0].f = 4, S7.ch[0].v = 12;
	if (n == 28) CHECK(loud(f)), CHECK(!same);
	if (n == 30) key(0x25, 0xFB);
	if (n == 33) frame = RAM(0x1900), key(0x25, 0xFF);
	if (n >= 35 && n <= 40) { CHECK(same); CHECK(!loud(f)); CHECK(store(f, 0xD01A, 0) && !store(f, 0xD01A, 0x46)); CHECK(menu_ok(f, 6, n > 35));		/* (the key of field 35 is in the picture by 36) */ CHECK(RAM(0x1900) == frame); }
	if (n >= 35 && n <= 38) { static const u8 way[4] = { 0xFD, 0xFF, 0xF7, 0xFF }; a52_raw[RAW_PORTA] = way[n - 35]; }		/* in the menu: down, right: grey */
	if (n == 40) key(0x25, 0xFB);
	if (n == 43) CHECK(loud(f)), CHECK(store(f, 0xD01A, 0x06) && !store(f, 0xD01A, 0x46)), key(0x3D, 0xFB);		/* (and G: colour again) */
	/* a field takes core 0 a field's time too much: two of the game's frames a picture; in time again: one */
	if (n == 50) slow = 16688;
	if (n == 56) frame = RAM(0x1900);
	if (n == 60) CHECK((u8)(RAM(0x1900) - frame) == 8), slow = 0;
	if (n == 64) frame = RAM(0x1900);
	if (n == 68) CHECK((u8)(RAM(0x1900) - frame) == 4), key(0x1C, 0xFB);
	if (n > 68 && f->str[0] == 0x4C && f->str[1] == (A5_GONE & 255) && f->str[2] == A5_GONE >> 8) vid_quit_req = 1;
	if (++n > 74) { puts("FAIL: ESC doesn't end it"); exit(1); }
}
static const char *open_(int size, int type) { made(size, type); return a78_open(card, list, (uintptr_t)file, size + 128); }
/* the lines from the end of a blank to the next one, counted by a program: 242, PAL 292 (MSTAT's bit is up from scan line 258 on in MAME and ProSystem). Robotron looks at it in line 242, once a
   frame, by a chain of interrupts: a line later it waits for ever, on an empty screen */
static void blank(void)
{
	static const u8 count[] = { 0x78, 0xD8, 0xA2,0xFF, 0x9A, /* $FF05 */ 0x24,0x28, 0x10,0xFC, 0x24,0x28, 0x30,0xFC, 0xA2,0x00, /* $FF0F */ 0x85,0x24, 0xE8, 0x24,0x28, 0x10,0xF9, 0x8E,0x00,0x19, 0x4C,0x05,0xFF };
	for (int pal = 0; pal < 2; pal++) { made(0x4000, 0); memcpy(file + 128 + 0x3F00, count, sizeof count); file[57] = pal; CHECK(!a78_open(card, list, (uintptr_t)file, 0x4080)); for (int i = 0; i < 4; i++) a78_field(&fl[i & 1]);
		CHECK(RAM(0x1900) == (pal ? 292 & 255 : 242)); }
}
/* the colour of the sprite's pixel, a picture line each: what a78.c hands the planner (the linker's --wrap=pic_line) */
int __real_pic_line(const u32 *, int, u8 *, u8 *, ev_t *, int); static u8 seen[400];
int __wrap_pic_line(const u32 *c, int m, u8 *o, u8 *p, ev_t *e, int t) { if (pads && row < 240) memcpy(pic[row], c, 160); if (row < 400) seen[row++] = col7[((const u8 *)c)[40]]; return __real_pic_line(c, m, o, p, e, t); }
/* the zones' interrupts. A line that MARIA builds is on the TV in the next line, in the colours of then; and the 6502 has 7 cycles of a line before its DMA and its interrupt (MAME, ProSystem) */
static void zones(void)
{
	/* the sprite's zone, MARIA's lines 48-63, and the one after it: each interrupt waits for the line's end, then writes palette 1's colour 2: $46, the background's, then $3A. So lines 47-62 are in
	   the first one's. NMI $FF30: PHA; TXA; PHA; LDX $7E; LDA $FF50,X; STA WSYNC; STA $26; TXA; EOR #1; STA $7E; PLA; TAX; PLA; RTI */
	static const u8 nmi[] = { 0x48, 0x8A, 0x48, 0xA6,0x7E, 0xBD,0x50,0xFF, 0x85,0x24, 0x85,0x26, 0x8A, 0x49,0x01, 0x85,0x7E, 0x68, 0xAA, 0x68, 0x40 }, main_[] = { 0x78, 0xD8, 0xA2,0xFF, 0x9A,
		0xA9,0x46, 0x85,0x20, 0xA9,0x3A, 0x85,0x26, 0xA9,0x00, 0x85,0x7E, 0xA9,0xFE, 0x85,0x2C, 0xA9,0x00, 0x85,0x30, 0xA9,0x40, 0x85,0x3C, /* $FF1D */ 0x4C,0x1D,0xFF };
	made(0x4000, 0); u8 *e = file + 128 + 0x4000; memcpy(e - 0x100, main_, sizeof main_); memcpy(e - 0xD0, nmi, sizeof nmi); e[-0xB0] = 0x46; e[-0xAF] = 0x3A; e[-6] = 0x30; e[-5] = 0xFF; e[-0x200 + 9] |= 0x80; e[-0x200 + 12] |= 0x80;
	CHECK(!a78_open(card, list, (uintptr_t)file, 0x4080)); for (int i = 0; i < 4; i++) row = 0, a78_field(&fl[i & 1]);
	int k = 1; CHECK(row == 240); for (int y = 40; y < 47; y++) CHECK(seen[y - k] == 0x46); for (int y = 48; y < 63; y++) CHECK(seen[y - k] == 0x46); CHECK(seen[63 - k] == 0x3A);
	/* Xenophobe's way of waiting: two interrupts a picture, the first in its first line, count $7E; a full round counts $7C; the main loop makes $7E 0 while it sees the blank. The interrupt must never come
	   between its look and its 0. $FF05: LDA #0; BIT $28; BPL +2; STA $7E; LDA $7C; CMP $7D; BEQ $FF05; STA $7D; INC $1900; LDX #n; DEX; BNE; JMP $FF05. NMI: PHA; LDA $7E; EOR #1; STA $7E; BNE +2; INC $7C; PLA; RTI */
	static const u8 wait[] = { 0xA9,0x00, 0x24,0x28, 0x10,0x02, 0x85,0x7E, 0xA5,0x7C, 0xC5,0x7D, 0xF0,0xF2, 0x85,0x7D, 0xEE,0x00,0x19, 0xA2,0x01, 0xCA, 0xD0,0xFD, 0x4C,0x20,0xFF }, two[] = { 0x48, 0xA5,0x7E, 0x49,0x01, 0x85,0x7E, 0xD0,0x02, 0xE6,0x7C, 0x68, 0x40 };
	for (int d = 1; d < 40; d++) { made(0x4000, 0); memcpy(e - 0x100, main_, 0x1D); memcpy(e - 0xE0, wait, sizeof wait); e[-0xE0 + 20] = d; memset(e - 0xE3, 0xEA, 3); memcpy(e - 0xB0, two, sizeof two); e[-6] = 0x50; e[-5] = 0xFF; e[-0x200] |= 0x80; e[-0x200 + 9] |= 0x80;
		CHECK(!a78_open(card, list, (uintptr_t)file, 0x4080)); memset(ram7, 0, sizeof ram7); for (int i = 0; i < 30; i++) row = 0, a78_field(&fl[i & 1]); if (RAM(0x1900) < 28) { CHECK(!"an interrupt lost"); printf("     (delay %d: %d pictures of 30)\n", d, RAM(0x1900)); break; } }
}
/* the TIA's voices go on in every line of a field, 262 of them, two steps each: a line without them is a jump in every tone, 60 times a second (the user on v0.4.2.8: "7800 sound is rough").
   And a field starts with both volumes, whole, before all else: it may be shown twice */
static void steady(void)
{
	CHECK(!open_(0x4000, 0)); a78_field(&fl[0]); S7.ch[0].c = S7.ch[1].c = 4; S7.ch[0].f = 30; S7.ch[1].f = 28; S7.ch[0].v = 12; S7.ch[1].v = 7;
	for (int i = 1; i < 6; i++) { int a = S7.ch[0].n, b = S7.ch[1].n; fld_t *f = &fl[i & 1]; a78_field(f); CHECK(S7.ch[0].n == (a + 524) % 31); CHECK(S7.ch[1].n == (b + 524) % 29);
		const u8 *s = f->str + 2; for (int k = 0; k < 2; k++, s += 5) CHECK(s[0] == 0xA9 && s[1] >> 4 == 1 && s[2] == 0x8D && s[3] == 1 + 2 * S7.vo[k] && s[4] == 0xD2); }
}
/* lines for the planner alone */
static void lines(void)
{
	static u32 ce[40]; static u8 out[40], pl[1024]; ev_t ev[64]; u8 *c = (u8 *)ce;
	/* a small thing of a new colour at pixel 100, and all four players stand at pixel 20 from the line before: the first write there is time for comes later than
	   that, and a player that leaves its place then would show its new shape at the old one too */
	pic_init(); memset(col7, 0, 32); for (int i = 1; i < 6; i++) col7[i] = 0x12 * i + 6; pic_gen++;
	for (int i = 0; i < 16; i++) preg[i] = i < 4 ? col7[i] : i < 8 ? 0x0E : i < 12 ? 48 + 20 : 0;
	for (int i = 0; i < 160; i++) c[i] = i == 100 || i == 101 ? 5 : 1 + i % 3; int t = 0; while (2 * mpic.c[t] - 47 < 40) t++;
	int n = pic_line(ce, 0, out, pl, ev, t + 8); for (int i = 0; i < n; i++) CHECK(ev[i].r > 3);
	n = pic_line(ce, 0, out, pl, ev, 0); int k = 0; for (int i = 0; i < n; i++) k += ev[i].r < 4 && ev[i].v == 48 + 100; CHECK(k == 1);		/* with the blank to do it in: it moves */
	/* one colour in eight places on the background, all three playfield registers black like the background, which COLBK shows: they are free, one of them takes the colour */
	memset(col7, 0, 32); col7[1] = 0x4E; pic_gen++; for (int i = 0; i < 16; i++) preg[i] = i > 7 && i < 12 ? 0 : i > 3 && i < 8 ? 0x4E : 0; memset(c, 0, 160); for (int i = 0; i < 8; i++) c[22 + i * 16] = 1;
	n = pic_line(ce, 0, out, pl, ev, 0); k = 0; for (int i = 0; i < 8; i++) k += (out[(22 + i * 16) / 4] >> 2 & 3) != 0; CHECK(k == 8);
	/* a colour from pixel 48 to the end, and the first write there is time for comes behind its start: it is looked for again on the way, though every word is the same */
	memset(col7, 0, 32); for (int i = 1; i < 5; i++) col7[i] = 0x22 * i + 4; pic_gen++; for (int i = 0; i < 16; i++) preg[i] = i < 4 ? col7[i] : 0; for (int i = 0; i < 160; i++) c[i] = i < 48 ? 1 + i % 3 : 4;
	t = 0; while (2 * mpic.c[t] - 47 < 48) t++; n = pic_line(ce, 0, out, pl, ev, t + 8); k = out[39] & 3; CHECK(k && out[39] == 0x55 * k && preg[k] == col7[4]);
	/* 320 pixels, nearly all of them the black background; the line before was light with black ink. Black as ink there is the ground's hue, dark blue: not for a whole line */
	memset(col7, 0, 32); col7[2] = 0x8A; pic_gen++; preg[0] = 0; preg[2] = 0; preg[3] = 0x8A; memset(c, 0, 160); memset(c + 80, 2, 5);
	n = pic_line(ce, 3, out, pl, ev, 0); k = 0; for (int i = 0; i < n; i++) k += ev[i].r == 24 && !ev[i].v; CHECK(k == 1); CHECK(preg[3] == 0);
	/* 320 pixels, a floor of two shades and a man of six whole cells on it (One-on-One; the user on v0.4.2.10: "looks bad"): the man is a player's, over zeros, and the floor's two registers stay as they are */
	memset(col7, 0, 32); col7[0] = 0x24; col7[2] = 0x20; col7[6] = 0x9A; pic_gen++; memset(preg, 0, 16); preg[0] = preg[3] = 0x24; preg[2] = 0x20; for (int i = 0; i < 160; i++) c[i] = i > 79 && i < 86 ? 7 : i % 3 ? 0 : 2;
	n = pic_line(ce, 3, out, pl, ev, 0); k = 0; for (int i = 0; i < n; i++) k += ev[i].r == 23 || ev[i].r == 24; CHECK(!k); CHECK(!out[20] && !(out[21] >> 4));
	k = 0; for (int p = 0; p < 4; p++) if (preg[4 + p] == 0x9A) k = pl[p * 256] << 8 >> preg[8 + p] - 48 - 72; CHECK(k == 0xFC);
	/* white letters on black, then thin blue ones: a hue under those would be a dark blue box around them */
	memset(col7, 0, 32); col7[2] = 0x0E; col7[6] = 0x88; pic_gen++; memset(preg, 0, 16); preg[2] = 0x0E; for (int i = 0; i < 160; i++) c[i] = i < 80 ? i & 1 ? 2 : 0 : i & 3 ? 0 : 6;
	n = pic_line(ce, 3, out, pl, ev, 0); CHECK(pic_ir == 0x0F); CHECK(!(pl[0] | pl[256] | pl[512] | pl[768]));
	/* thick letters of two colours on black, a half cell at the edge of each: 160 pixels have both colours, 320 only one */
	memset(col7, 0, 32); col7[2] = 0x46; col7[6] = 0x88; pic_gen++; memset(preg, 0, 16); for (int i = 0; i < 160; i++) c[i] = i % 16 < 4 ? i & 16 ? 3 : 7 : i % 16 == 4 ? i & 16 ? 2 : 6 : 0;
	n = pic_line(ce, 3, out, pl, ev, 0); CHECK(pic_ir == 0x0E); CHECK(out[0] && out[4] && out[0] != out[4]);
	/* Commando's logo: a colour close to one that is there, a pixel of it in each word from the 10th on, and red from the 17th on. The register red has isn't given to that one: it would never come back */
	memset(col7, 0, 32); col7[1] = 0x4C; col7[2] = 0x14; col7[3] = 0x10; col7[4] = 0x16; pic_gen++; memcpy(preg, ((const u8 [16]){ 0, 0x4C, 0x14, 0x10 }), 16); for (int i = 0; i < 160; i++) c[i] = i & 3 ? (i & 3) == 3 ? i < 40 ? 0 : 4 : 1 + (i & 3) : i < 40 || i > 67;
	n = pic_line(ce, 0, out, pl, ev, 0); k = 0; for (int i = 17; i < 40; i++) k += out[i] >> 6 == 1; CHECK(k == 23); CHECK(preg[1] == 0x4C);
}
int main(void)
{
	for (int i = 0; i < 1200; i++) list[i] = i;
	static const int ok[][2] = { {0x4000, 0}, {0x8000, 0}, {0xC000, 0}, {0x8000, 1}, {0x20000, 2}, {0x20000, 6}, {0x24000, 10}, {0x20000, 0x100}, {0x10000, 0x200}, {0x80000, 2} };
	for (int i = 0; i < 10; i++) { CHECK(!open_(ok[i][0], ok[i][1])); CHECK(S7.pc == 0xFF00); CHECK(S7.type == ok[i][1]); CHECK(S7.nl == 262); }
	CHECK(open_(0x4100, 0)); made(0x4000, 0); CHECK(a78_open(card, list, (uintptr_t)file, 128)); CHECK(open_(0x84000, 2)); CHECK(open_(0x20000, 0x1002)); CHECK(open_(0x20000, 0x2002)); CHECK(open_(0x20000, 0x22));
	CHECK(!open_(0x20000, 0) && S7.type == 2); CHECK(!open_(0x24000, 0) && S7.type == 10);		/* a header that says nothing of the banks */
	CHECK(!open_(0x4000, 2) && !S7.type);
	made(0x8000, 0); file[57] = 1; CHECK(!a78_open(card, list, (uintptr_t)file, 0x8080) && S7.nl == 312);
	made(0x8000, 0); memmove(file, file + 128, 0x8000); memset(&S7, 0, sizeof S7);	/* (the cart clears its arena itself) */
	CHECK(!a78_open(card, list, (uintptr_t)file, 0x8000)); CHECK(!S7.hdr && S7.pc == 0xFF00);		/* no header */
	made(0x8000, 0); memcpy(file + 128 + 0x7000, cards, sizeof cards); file[128 + 0x7FFD] = 0xF0; memset(card, 0xFF, sizeof card);
	CHECK(!a78_open(card, list, (uintptr_t)file, 0x8080)); a78_main(); CHECK(vid_quit_req && n > 68);
	blank(); zones(); steady(); lines();
	{ FILE *h = fopen(PADS, "rb"); CHECK(h && fread(file, 1, sizeof file, h) == 16512); fclose(h); }
	CHECK(!a78_open(card, list, (uintptr_t)file, 16512)); pads = 1; memset((void *)a52_raw, 0xFF, RAW_REGS); for (int i = 0; i < 4; i++) a52_raw[RAW_POT0 + i] = 228;
	a52_raw[RAW_TRIG0] = a52_raw[RAW_TRIG1] = 1; a52_raw[RAW_CONSOL] = 7; a78_main(); CHECK(pads > 72);
	if (getenv("PIC")) { FILE *h = fopen(getenv("PIC"), "wb"); fprintf(h, "P5 160 240 255\n"); fwrite(pic, 1, sizeof pic, h); fclose(h); }
	printf("test_a78: %s\n", bad ? "FAIL" : "PASS"); return bad != 0;
}
