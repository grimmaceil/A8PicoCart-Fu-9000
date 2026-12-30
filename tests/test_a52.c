/* The Atari 5200's session (a5200/a52_open.c, a52.c) on the PC, with a made-up game (own code, below): the sizes taken and refused, the .CAR's
   header, where 8K lands, the game's colour writes in the field's stream at their lines, a button, a key, S, SHIFT and SPACE,
   ESC's way out; P: one field, whole in itself and silent, for as long as the pause lasts, then the game goes on; ESC and S in a pause.
   Last, the Atari's side: a 6502 runs the stream as core 1 serves it, field after field, into a register file: a write carried over a field's end, CHBASE in
   the last line, every register after a RESET, $9FFC, a screen line past $FFFF, players right of the screen.
   Core 1 is played by core1(), called where core 0 would wait. Against atari800 with real games: the maintainer's, not in the repository */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "a52.h"
#include "vpad.h"
#include "../a5player.h"
#include "hardware/sync.h"
#include "menu.h"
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
/* The sound on at 6; P down at 10, up at 14: the game's own field stays, without its volume; S at 20; M at 26: the menu, one field, the same again and again; P at 30: on; M at 50, up at 53, with ESC at 60 */
static void core1p(void)
{
	static fld_t *h; static int held; fld_t *f = a52_f = a52_f->next; int same = f->next == f && f == h; h = f; a52_raw[RAW_POT0 + 3] = 228;	/* (the field's last word to core 0) */
	if (!n) a52_raw[10] = 1;
	if (n == 6) S.last_[49] = 0xAF;
	if (n == 10) CHECK(!same), key(0x0A, 0xFB);
	if (n == 14) key(0x0A, 0xFF);
	if (n >= 15 && n <= 26) { held += same; CHECK(same); CHECK(store(f, 0xD201, 0xA0)); CHECK(!store(f, 0xD201, 0xAF)); CHECK(store(f, 0xD400, S.last_[32])); CHECK(has(f, 0x46)); }
	if (n == 26) key(0x25, 0xFB);
	if (n == 28) key(0x25, 0xFF);
	if (n >= 29 && n <= 30 || n >= 55 && n <= 60) { held += same; CHECK(same); CHECK(store(f, 0xD201, 0)); CHECK(!store(f, 0xD201, 0xAF)); CHECK(store(f, 0xD400, 0x22)); CHECK(menu_ok(f, 3, 0)); }
	if (n == 20) key(0x3E, 0xFB);
	if (n == 24) key(0x3E, 0xFF);
	if (n == 30) CHECK(held == 14), key(0x0A, 0xFB);
	if (n == 32) a52_raw[RAW_TRIG1] = 0;
	if (n == 36) CHECK(!S.trig[0]), a52_raw[RAW_TRIG1] = 1;		/* the S of the pause */
	if (n > 30 && n < 36) held |= store(f, 0xD201, 0xAF) << 8;		/* on again: the game's own volume */
	if (n == 36) CHECK(held >> 8);
	if (n >= 36 && n < 50) CHECK(!same);
	if (n == 40) key(0x0A, 0xFF);
	if (n == 50) key(0x25, 0xFB);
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
/* $BF00, for the 6502 below. Once: VDELAY $F0, a list of one text line whose 40 bytes begin at $FFF8, players 0 and 1 at 224 (right of the screen), c = $E0.
   A field: P0PL read all the way to line 34 (some reads end past a line's cycle 114, the beam's clock over 192); there eight character sets, $A0 to $BC; line 260: COLBK = c; line 261: COLPF0 = c (A still has it), CHBASE = $A0; c + 1 */
static const u8 g65[] = { 0x78, 0xD8, 0xA9,0xF0, 0x8D,0x1C,0xC0, 0xA9,0x5D, 0x8D,0x02,0xD4, 0xA9,0xBF, 0x8D,0x03,0xD4, 0xA9,0x22, 0x8D,0x00,0xD4,
	0xA9,224, 0x8D,0x00,0xC0, 0x8D,0x01,0xC0, 0x8D,0x0D,0xC0, 0x8D,0x0E,0xC0, 0x85,0x80,
	/* $BF26 */ 0xAD,0x0C,0xC0, 0xAD,0x0B,0xD4, 0xC9,17, 0xD0,0xF6, 0xA9,0xA0, 0x8D,0x09,0xD4, 0x18, 0x69,4, 0xC9,0xC0, 0xD0,0xF6,
	/* $BF3C */ 0xAD,0x0B,0xD4, 0xC9,130, 0xD0,0xF9, 0xA5,0x80, 0x8D,0x1A,0xC0, 0x8D,0x0A,0xD4, 0xEA,0xEA,0xEA,0xEA,0xEA, 0x8D,0x16,0xC0, 0xA2,0xA0, 0x8E,0x09,0xD4, 0xE6,0x80, 0x4C,0x26,0xBF,
	/* $BF5D */ 0x70,0x70,0x70, 0x42,0xF8,0xFF, 0x41,0x5D,0xBF };
/* The Atari: its 6502 on the bytes as core 1 serves them (cart_engines.h, emulate_a52: a read of $BE00 or $BF00 puts the next piece into the other page, a
   read of $BFF6 takes the next field), from the wait at $BFEE on; only what a52.c's stream may hold. reg: $D000-$D4FF as written; ch0: CHBASE at a field's first WSYNC */
static fld_t *cf; static int pc = 0xBFEE, ra, rx, ry, rz, rts, vc, ws, ch0, m65, kc, t1, took; static u8 reg[0x500];
static int rb(int a)
{
	u8 **pg = cf->pg; int v = pg[a >> 8 & 31][a & 255];
	if (a == 0xBE00) pg[31] = pg[30] + 256; else if (a == 0xBF00) pg[30] = pg[31] + 256;
	else if (a == 0xBFF6) { took++; a52_f = cf = cf->next; cf->pg[30] = cf->str; cf->pg[31] = cf->str + 256; }
	return v;
}
static void wr(int a, int v)
{
	if (a == 0xD40A && !ws++) ch0 = reg[0x409];
	if (a - 0xD000u < 0x500u) reg[a - 0xD000] = v; else if (a >> 8 == 0xD5) a52_raw[a & 15] = v;
}
static void step(void)
{
	int op = rb(pc++), ad;
	switch (op) {
	case 0xA9: ra = rb(pc++); return; case 0xA2: rx = rb(pc++); return; case 0xA0: ry = rb(pc++); return;
	case 0xEA: case 0x48: case 0x68: return;		/* (PHA and PLA come as a pair) */
	case 0xC5: case 0xC9: case 0x06: pc++; return;
	case 0xD0: case 0xF0: ad = (s8)rb(pc++); if (rz == (op == 0xF0)) pc += ad; return;
	case 0x60: pc = rts; return; }
	ad = rb(pc) | rb(pc + 1) << 8; pc += 2;
	switch (op) {
	case 0xAD: ra = ad == 0xD40B ? (vc ^= 5) : ad == 0xD20F && kc ? 0xFB : ad == 0xD209 ? kc : ad == 0xD011 ? !t1 : ad >> 2 == 0xD200 >> 2 ? 228 : 0xFF; rz = !ra; return;	/* VCOUNT: not 0, then 0; an input: at rest, but for the key kc and port 2's button t1 */
	case 0x20: rts = pc; pc = ad; return; case 0x4C: pc = ad; return;
	case 0x9D: ad += rx; /* fall through */
	case 0x8D: wr(ad, ra); return; case 0x8E: wr(ad, rx); return; case 0x8C: wr(ad, ry); return; }
	printf("FAIL: opcode $%02X before $%04X in the stream\n", op, pc); exit(1);
}
/* a field: its stream run to the end; RESET after field 12 (the OS clears the chips, the player's go asks for every register). M at 16: the menu's field from 19 on, whole in
   itself after a RESET too; the ports changed over in it by the stick's keys and fire's; P at 28: the game's registers, all of them, are back */
static void core1m(void)
{
	static const u8 z[32]; int k = took;
	while (took == k) step();					/* the wait's end and the JMP at $BFF6: the next field is in */
	for (ws = 0; pc != 0xBFF6; ) step();
	if (n >= 19 && n <= 28) {
		CHECK(menu_ok(cf, 3, n > 23)); CHECK(reg[0x400] == 0x22 && !reg[0x402] && reg[0x403] == 0x80); CHECK(reg[0x18] == 0x0E && !reg[0x1A] && reg[0x1B] == 1 && !reg[0x1D]);
		for (int i = 0; i < 5; i++) CHECK(!reg[0x0D + i]);
		for (int i = 1; i < 8; i += 2) CHECK(!reg[0x200 + i]);
		CHECK(cf->win[0x1FFC] == 1); }
	if (n >= 16 && n <= 36) { static const u8 k[21] = { [0] = 0x25, [6] = 0x0F, [8] = 0x0C, [12] = 0x0A, [18] = 0x3E }; kc = k[n - 16]; }		/* down at 22, RETURN at 24, S at 34 */
	if (n == 20) memset(reg, 0xFF, sizeof reg), reg[0x402] = 0, reg[0x403] = 0x80, a52_raw[10] = 1;
	if (n == 9 || n == 30) CHECK(S.trig[0] && S.trig[1]), t1 = 1;		/* port 2's button: controller 1's (the pause test left them changed over), and controller 2's after the menu's Ports */
	if (n == 13) CHECK(!S.trig[0] && S.trig[1]), t1 = 0;
	if (n == 34) CHECK(S.trig[0] && !S.trig[1]), t1 = 0;
	if (n > 8 && n < 17 || n > 31) {
		CHECK((u8)(reg[0x16] + 1) == reg[0x1A]);	/* COLPF0, from the last line of the field before: its c, not the 0 the wait for line 0 left in A */
		CHECK(ch0 == 0xB8);							/* the last line's CHBASE: this window's first set, not the $E0 it was carried with */
		CHECK(cf->win[0x1FFC] == 1 && cf->win[0x1FFB] == mem[0xBFFB] && cf->win[0x1FFD] == mem[0xBFFD]);	/* $9FFC with eight sets in the window: 1, not the set's 0 (a 400/800's RESET takes a 0 for a right slot cartridge); the bytes beside it the game's */
		CHECK(!memcmp(cf->win + 0x800, bios + 0x7F8, 8) && !memcmp(cf->win + 0x808, z, 32)); }	/* the text line: $FFF8-$FFFF, then $F000 on: zeros */
	if (n == 12) memset(reg, 0, sizeof reg), a52_raw[10] = 1;
	if (++n > 36) { CHECK(reg[0x1C] == 0xF0); CHECK(reg[0x400] == S.last_[32]); CHECK(!S.pl[4]); vid_quit_req = 1; }	/* VDELAY came again after the RESET; no player met the other at 224: no clock there */
}
void core1(void)
{
	if (m65) { core1m(); return; }
	if (pot) { core1t(); return; }
	if (pausing) { core1p(); return; }
	if (a52_f->next == a52_f && n) { puts("FAIL: no field ready"); exit(1); }
	fld_t *f = a52_f = a52_f->next;
	if (!n) { CHECK(f->code[A5_GO - A5_START - 3] == 0x4C && f->code[A5_GO - A5_START - 1] == 6); a52_raw[10] = 1; }	/* start ends in JMP fill (page 6) until the first A5_GO; */
	if (n == 6 || n == 7) CHECK(f->code[A5_GO - A5_START - 2] == (A5_GO & 255) && f->code[A5_GO - A5_START - 1] == A5_GO >> 8);	/* then in JMP go, in both fields: the RAM is filled once a session */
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
	int o = A5_GO - A5_START - 3, go = a52_f->code[o + 1] | a52_f->code[o + 2] << 8;	/* a second session. The first one's A5_GO left start's JMP at go; */
	CHECK(!a52_open(list, (uintptr_t)file, 0x2010)); pausing = 1; n = 0;
	for (int i = 0; i < 2; i++) CHECK(go == A5_GO && a52_f[i].code[o] == 0x4C && a52_f[i].code[o + 2] == 6);	/* a52_open copies the player afresh: JMP fill (page 6) again in both fields, or this session's start would fill no RAM */
	a52_main(); CHECK(vid_quit_req);
	pot = 1; pausing = n = 0; memset(&S, 0, sizeof S); memset(mem, 0, sizeof mem); made(0, 0x2000);	/* (the cart clears its arena itself) */
	 CHECK(!a52_open(list, (uintptr_t)file, 0x2000)); a52_main(); CHECK(n == 13);
	m65 = 1; pot = n = 0; memset(&S, 0, sizeof S); memset(mem, 0, sizeof mem); memset(file, 0x55, sizeof file);	/* ($55: no zeros 2K below bios[], here file[] or the cartridge's $B800, for the line past $FFFF) */
	 memcpy(file + 0x1F00, g65, sizeof g65); memcpy(file + 0x1FFC, "\0\377\0\277", 4); CHECK(!a52_open(list, (uintptr_t)file, 0x2000)); cf = a52_f; a52_main(); CHECK(n == 37);
	printf("test_a52: %s\n", bad ? "FAIL" : "PASS"); return bad != 0;
}
