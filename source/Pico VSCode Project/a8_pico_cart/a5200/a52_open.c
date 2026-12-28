/* a52_open.c - a 5200 game's session, core 0's side (a5200.h): the file into the 5200's memory, its BIOS, power-on, the controllers, and the fields,
   two in turn: one shown, one made. All variables of a5200/ lie in the arena (memmap_custom.ld's .a52_ram), dead outside a session. */
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "ff.h"
#include "remember.h"
#include "vpad.h"
#include "a52.h"
#include "a52_bios.h"
#include "../a5player.h"

extern volatile uint8_t vid_quit_req;	/* atari_cart.c's: the 6502 is back in its RAM, the menu next */
extern u8 __a52_start[], __a52_end[];
static fld_t fl[2];
fld_t *volatile a52_f; volatile u8 a52_raw[16];
static u16 list[(40960 + 16) / 512 + 1]; static uintptr_t base; static u32 bank0;
static vpad_t pad[2]; static int key0; static u8 kd, flip, top0, posn, pdl; static int px, py;

static void rd(u8 *d, u32 at, u32 n)	/* the file's bytes, straight from flash */
{
	while (n) { u32 k = 512 - (at & 511); if (k > n) k = n; memcpy(d, (const u8 *)(base + ((u32)list[at >> 9] << 9) + (at & 511)), k); d += k, at += k, n -= k; }
}
void a52_bank(u8 *d, u32 at) { rd(d, bank0 + at, 0x1000); }

/* 16K: one chip at $8000, or two of 8K at $4000 and $8000, each seen twice. The file doesn't say (a .CAR does): one, if it starts at $8000 or
   above and its first half jumps more within $80-$9F than within $40-$7F (right for all 40 of the user's) */
static int one_chip(const u8 *b)
{
	int n = 0;
	for (int i = 0; i < 0x2000; i++) if (b[i] == 0x20 || b[i] == 0x4C) n += (b[i + 2] >> 5 == 4) - (b[i + 2] >> 6 == 1);
	return b[0x3FFF] >= 0x80 && n > 0;
}

/* /5200-ROM: the first file of 2,048 bytes there, the user's own BIOS, in place of Altirra's (two homebrews need Atari's) */
static void own_bios(void)
{
	DIR d; FILINFO i; FIL f; UINT n;
	if (f_opendir(&d, "/5200-ROM")) return;
	while (!f_readdir(&d, &i) && i.fname[0]) if (i.fsize == 2048) { char p[32] = "/5200-ROM/";
		strcat(p, i.altname[0] ? i.altname : i.fname); if (!f_open(&f, p, FA_READ)) f_read(&f, bios, 2048, &n), f_close(&f); break; }
	f_closedir(&d);
}

const char *a52_open(const uint16_t *l, uintptr_t b, uint32_t size)
{
	u16 t[sizeof list / 2]; u8 h[16]; u8 *c = mem + 0x4000; int o = 0, k = 0;
	memcpy(t, l, sizeof t);				/* (it lies where the fields will) */
	memset(__a52_start, 0, __a52_end - __a52_start);
	memcpy(list, t, sizeof t); base = b;
	rd(h, 0, 16);
	if (!memcmp(h, "CART", 4)) o = 16, k = h[7], size -= 16;
	if (size != 0x1000 && size != 0x2000 && size != 0x4000 && size != 0x8000 && size != 0xA000) return "5200: wrong file size";
	if (size == 0xA000) {				/* Bounty Bob: 8K fixed, two windows of four 4K banks (.CAR type 7: the banks first) */
		bank0 = o + (k == 7 ? 0 : 0x2000); S.banked = 1; rd(c + 0x4000, k == 7 ? o + 0x8000 : o, 0x2000); a52_bank(c, 0); a52_bank(c + 0x1000, 0x4000);
	} else {
		u8 *p = c + (size == 0x8000 ? 0 : 0x4000); rd(p, o, size);
		switch (remember_crc32(p, size)) {
		case 0xE955DB74: case 0x420F5D0B: case 0xD50E4061: case 0x75F566DF: case 0xA0642110: posn = 4; break;	/* Gorf, Kaboom!, Castle Crisis, Star Wars Arcade, Super Breakout: a pot is a place, which a stick walks: counts a field */
		case 0x44D3FF6F: posn = 3; break;		/* Missile Command: it aims */
		case 0xD6F7DDFD: flip = 1; }			/* Wizard of Wor: its one player has controller 2 */
	}
	if (size == 0x4000 && k != 16 && (k == 6 || !one_chip(c + 0x4000))) memcpy(c, c + 0x4000, 0x2000), memcpy(c + 0x2000, c, 0x2000), memcpy(c + 0x4000, c + 0x6000, 0x2000);
	if (size == 0x1000) memcpy(c + 0x5000, c + 0x4000, 0x1000);
	if (size == 0xA000 || size <= 0x2000) memcpy(c + 0x6000, c + 0x4000, 0x2000);
	memcpy(bios, a52_bios, 2048); own_bios();

	a52_init();							/* power-on, as atari800 has it before its first field */
	S.pc = bios[0x7FC] | bios[0x7FD] << 8; S.s = 0xFF; S.nz = 2; S.p = 4;
	S.irqst = S.kbcode = 0xFF; S.skstat = 0xEF; S.nmist = 0x1F; S.consol = S.conmask = 15;
	memset(S.trig, 1, 4); memset(S.tlatch, 1, 4); memset(S.pot, 114, 8); px = py = 114; key0 = -1;

	static const u8 stub[8] = { 0xAD,0x0B,0xD4, 0xF0,0xFB, 0x4C,0xEE,0xBF };	/* no field yet: past line 0, then its wait again */
	fixed[58] = fixed[62] = A5_START & 255; fixed[59] = fixed[63] = A5_START >> 8; fixed[60] = 0; fixed[61] = 4;	/* the header: a cartridge, started; both vectors */
	for (int i = 0; i < 2; i++) { fld_t *f = &fl[i];
		f->next = f; f->win[0x1FFC] = 0xFF;		/* $9FFC not 0 (a52_field()'s end) before the field's first making too */
		for (int j = 0; j < 32; j++) f->pg[j] = f->win + 0x2000 + j * 256;	/* (win, code, str lie in a row) */
		memcpy(f->code, a5player_bin, 512); memcpy(f->str, stub, 8);
		for (int j = 1; j < NPIECE; j += 2) memcpy(f->str + j * 256 + 192, fixed, 64); }
	a52_f = fl; vid_quit_req = 0;
	for (int i = 0; i < RAW_REGS; i++) a52_raw[i] = i < RAW_POT0 ? 0xFF : 228;
	return 0;
}

/* a key newly down (0xFF: none), and what every console's keys do at once: S changes the two ports over, P is the pause's */
static int key(void)
{
	int q = a52_raw[RAW_SKSTAT] & 4 ? 0xFF : a52_raw[RAW_KBCODE] & 0x3F, k = q != kd ? q : 0xFF;
	kd = q;
	if (k == 0x3E) vpad_set(k, pad), pdl = 0;		/* (the other port may have a stick) */
	if (k == 0x0A) S.mute ^= 1;
	return k;
}

/* The Atari's controllers as the 5200's, once a field; 1: ESC. A stick is one of three places of a pot (6, 114, 220); six games take the pots as a
   place to go to: there a paddle goes straight through and a stick walks. The keypad and the top button are those of the controller the game has selected (CONSOL's bits 0-1,
   set in its VBI for the field to come): SHIFT is controller 1's, SPACE 2's */
static int inputs(void)
{
	static const u8 keys[12][2] = { {0x1F,0x3F}, {0x1E,0x3D}, {0x1A,0x3B}, {0x18,0x37}, {0x1D,0x35}, {0x1B,0x33}, {0x33,0x2F}, {0x35,0x2D}, {0x30,0x2B}, {0x32,0x25}, {0x07,0x27}, {0x06,0x23} };	/* 1-9, 0, *, + for # */
	static const u8 way[4] = { 114, 6, 220, 114 }; static const int16_t none[4];
	u8 r[RAW_REGS]; int k = -1;
	for (int i = 0; i < RAW_REGS; i++) r[i] = a52_raw[i];
	if (key() == 0x1C) return 1;
	if (pad[0].sw) vpad_ports(r);
	vpad_scan(r, none, pad);
	for (int i = 0; i < 2; i++) { int b = pad[i].b, j = i ^ flip; S.trig[j] = !(b & 1); S.pot[2 * j] = way[b >> 6]; S.pot[2 * j + 1] = way[b >> 4 & 3]; }
	int b = pad[0].b, sel = ~S.conmask & 3, top = sel < 2 && pad[sel ^ flip].b & 2;
	if (posn) {
		if (r[RAW_POT0] > 8 && r[RAW_POT0] < 220) pdl = 1;		/* (a Joy2B+ reads 0-2 or 228) */
		if (pdl) px = 228 - r[RAW_POT0], S.trig[0] = !(b >> 6), top &= sel;	/* a paddle's button is a stick's left or right */
		else px += ((b >> 7) - (b >> 6 & 1)) * posn, py += ((b >> 5 & 1) - (b >> 4 & 1)) * posn;
		px = px < 6 ? 6 : px > 220 ? 220 : px; py = py < 6 ? 6 : py > 220 ? 220 : py; S.pot[0] = px; S.pot[1] = py; }
	int c = r[RAW_CONSOL];
	if (!(c & 1)) k = 0x39; else if (!(c & 2)) k = 0x31; else if (!(c & 4)) k = 0x29;	/* START, SELECT = PAUSE, OPTION = RESET */
	else if (kd != 0xFF) {
		for (int i = 0; i < 12; i++) if (keys[i][0] == kd) k = keys[i][1];
		if ((r[RAW_KBCODE] & 0x7F) == 0x5A) k = 0x23, top = 0; }		/* SHIFT 3 */
	/* the keypad and the top button, POKEY's side (atari800's input.c is the model): a key held is a new one every field, its bit 5 (a line that
	   isn't connected) in turn 1 and 0 */
	S.skstat = (S.skstat | 0x0C) & ~(top << 3);
	if (top && !top0 && S.irqen & 0x80) S.irqst &= ~0x80, S.irq = 1;
	top0 = top;
	if (k < 0) { key0 = -1; return 0; }
	static u8 b5; k &= ~b5; b5 ^= 0x20;
	S.skstat &= ~4;
	if (k == key0) return 0;
	key0 = k; S.kbcode = k | (top ? 0xC0 : 0);
	if (S.irqen & 0x40) { if (S.irqst & 0x40) S.irqst &= ~0x40, S.irq = 1; else S.skstat &= ~0x40; }
	return 0;
}

/* until the menu has the 6502 again. A field is made while core 1 shows the other, and handed over by the other's next; core 1's take of it (a52_f)
   frees that one. Late: the old field is shown again, whole. That is the pause too (P, as in every console: a quarter of the games
   do nothing on the controller's PAUSE, SELECT here): one more field, with every register and no volume, stays until P or ESC. It must be one that reads
   the Atari's inputs, or the P would never be seen (a game's own writes may take those lines: then the next); the last of them, POT3, ends a field */
void a52_main(void)
{
	for (u32 n = 1; ; n++) {
		fld_t *f = &fl[n & 1]; int end = 0;
		while (a52_f == f && !vid_quit_req) __wfe();
		if (S.mute) { S.all = 1;						/* (the game's volumes again, if it goes on) */
			while (S.mute && S.chore == NCHORE && !end && !vid_quit_req) {
				a52_raw[RAW_POT0 + 3] = 0xFF; while (a52_raw[RAW_POT0 + 3] == 0xFF && !vid_quit_req) __wfe();
				end = key() == 0x1C; } }
		if (vid_quit_req) return;
		if (a52_raw[10]) {				/* A5_GO: the player is at go, so the RAM under the window is filled (a5player.asm, fill). Nothing writes that RAM while the cartridge is on,
			and it stays on from here to the session's end: start's JMP fill, the 3 bytes before go, becomes JMP go in both fields. A RESET then finds the cartridge on the bus
			all through (a second RESET in a fill's 110 ms left it off for good: Memo Pad until the cart's button), and its picture is back 110 ms sooner */
			a52_raw[10] = 0; S.all = 1;
			for (int i = 0; i < 2; i++) fl[i].code[A5_GO - A5_START - 2] = A5_GO & 255, fl[i].code[A5_GO - A5_START - 1] = A5_GO >> 8; }
		end |= inputs(); S.all |= S.mute;
		f->next = f; a52_field(f);
		if (end) f->str[0] = 0x4C, f->str[1] = A5_GONE & 255, f->str[2] = A5_GONE >> 8;
		__dmb(); fl[~n & 1].next = f;
	}
}
