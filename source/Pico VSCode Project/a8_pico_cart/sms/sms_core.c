/**
 * The Master System around its Z80 (sms.h: sms_open, sms_main, and what sms_z80.c calls): memory and mappers, ports, VDP, PSG, the order of a line.
 * Own code, written after reading
 *     PiSMS, Ivan Vettori, https://github.com/ivanvddr/PiSMS (e4e6f8a), GNU General Public License v3.0: a tile's bytes spread by a table
 *     Gearsystem, Copyright (C) 2013 Ignacio Sanchez, https://github.com/drhelius/Gearsystem (113f02e), GNU GPL v3.0 or later: the order of a
 *     line, the 4PAK's mapper, what the cartridge's RAM holds at first, RESET, PAUSE
 *     MAME, its developers, https://github.com/mamedev/mame, BSD-3-Clause: the VDP (315_5124.cpp), the mappers (bus/sega8)
 * and with the facts of Charles MacDonald's VDP document and display timing (https://www.smspower.org/forums/8161-SMSDisplayTiming), SMS Power!
 * (https://www.smspower.org/Development/: PSG, ports, headers) and Maxim's smsbioses (https://github.com/maxim-zhao/smsbioses: the start state).
 * UPSTREAM.md has all of them. This program is free software under the GNU General Public License v3.0 (../vcs/LICENSE), without any warranty.
 *
 * This file and sms_z80.c run wholly from RAM, their constants with them (.ov_sms, memmap_custom.ld): the flash's cache is the game's. So no library
 * call in a frame: no division, and no loop that GCC would make a memset (gb_core.c's pragma against that makes the background a tenth slower here)
 */
#include <string.h>
#include "nes_video.h"
#include "sms.h"
#include "vpad.h"

static sms_t *sms;							// the heap: the one variable outside it

// ---- memory

// Slot n shows its bank, 32 sectors wherever they lie in the flash. The list is a power of two long (sms_open): a number past the game's end wraps.
// The 4PAK's third slot adds bits 4 and 5 of the first's number
static void bank(sms_t *s, uint32_t n)
{
	const uint8_t **p = &s->map[n * 32];
	uint32_t at = n << 14, k = (s->slot[n] + (n == 2 && s->mapper == 2 ? s->slot[0] & 0x30 : 0)) * 32;
	for (int i = 0; i < 32; i++, at += 512)
		p[i] = n == 2 && s->ctl & 8 ? s->cram - 0x8000 : (const uint8_t *)(s->base + s->list[(k + i) & s->sm] * 512) - at;
	if (n)
		return;
	for (int i = 0; !s->mapper && i < 2; i++)		// Sega's first 1K is bank 0's always: the interrupts' code
		p[i] = (const uint8_t *)(s->base + s->list[i] * 512) - i * 512;
	s->map[128] = p[0] - 0x10000;					// a PC past $FFFF is at 0 again
}

// A mapper's registers: Sega's $FFFD-$FFFF lie in the RAM, which keeps what is written (games read it there), $FFFC turns the cartridge's RAM on;
// Codemasters' are $0000, $4000, $8000; the 4PAK's $3FFE, $7FFF, $BFFF
void sms_wr(sms_t *s, uint32_t a, uint32_t v)
{
	uint32_t n = a >> 14;
	if (n == 3) {
		s->ram[a & 0x1FFF] = v;
		if (a < 0xFFFC || s->mapper)
			return;
		if (a == 0xFFFC)
			s->ctl = v, bank(s, 2);
		else if (s->slot[n = a - 0xFFFD] != v)		// (a third of all writes put in what is there)
			s->slot[n] = v, bank(s, n);
	} else if (!s->mapper) {
		if (n == 2 && s->ctl & 8)
			s->cram[a - 0x8000] = v;
	} else if (a == (s->mapper == 1 ? n << 14 : (n << 14 | 0x3FFF) - !n)) {
		s->slot[n] = v, bank(s, n);
		if (!n)
			bank(s, 2);								// (the 4PAK's moves with the first; Codemasters' stays as it was)
	}
}

// ---- the ports: the machine decodes A7, A6 and A0 alone. $3E, $3F; $7E, $7F: V and H, or the PSG; $BE, $BF: the VDP; $DC, $DD: the pads

// A CRAM byte, --BBGGRR, as a grey: 5 (0.299 R + 0.587 G + 0.114 B) rounded, R, G, B 0-3, as the NES's colours became theirs (nes_grey)
static const uint8_t grey[64] = {
	 0,  1,  3,  4,  3,  4,  6,  7,  6,  7,  9, 10,  9, 10, 12, 13,
	 1,  2,  4,  5,  4,  5,  6,  8,  6,  8,  9, 11,  9, 11, 12, 14,
	 1,  3,  4,  6,  4,  6,  7,  9,  7,  9, 10, 11, 10, 11, 13, 14,
	 2,  3,  5,  6,  5,  6,  8,  9,  8,  9, 11, 12, 11, 12, 14, 15,
};

uint32_t sms_in(sms_t *s, uint32_t port, int left)
{
	uint32_t v, o = s->io3f;
	switch ((port >> 5 & 6) | (port & 1)) {
	case 2:
		return s->v;
	case 4:
		v = s->buf, s->buf = s->vram[s->va++ & 0x3FFF], s->latch = 0;
		return v;
	case 5:			// The status, gone once read. An IN that ends past the frame event has its flag, and no interrupt follows: A8061AEF polls for it with
					// interrupts on and hangs without this
		if (left < 0 && s->v == s->h)
			s->st |= 0x80, s->early = 1;
		v = s->st | 0x1F, s->st = 0, s->lirq = 0, s->latch = 0;
		return v;
	case 6: case 7:	// A pin that $3F makes an output (bits 0-3 low: TR and TH of pad 1, of pad 2) reads as its level there (bits 4-7), as an export console's
					// do: so games tell the region. $3E bit 2: the pads' chip is off, as in the test for the FM chip, which then isn't there
		if (s->io3e & 4)
			break;
		v = s->pad[(port & 1) | ((o & 15) == 13 ? 4 | (o >> 4 & 2) : s->v << 1 & 2)];		// ($DD, $FD: only a game that takes a paddle)
		if (!(port & 1))
			return o & 1 ? v : (v & ~0x20) | (o & 0x10) << 1;
		if (!(o & 2))
			v = (v & ~0x40) | (o & 0x20) << 1;
		if (!(o & 4))
			v = (v & ~0x08) | (o & 0x40) >> 3;
		if (!(o & 8))
			v = (v & ~0x80) | (o & 0x80);
		return v;
	}
	return 0xFF;	// ($7F too, H at a light gun's last flash: there is none)
}

int sms_out(sms_t *s, uint32_t port, uint32_t v)
{
	switch ((port >> 5 & 6) | (port & 1)) {
	case 0: s->io3e = v; break;
	case 1: s->io3f = v; break;
	case 2: case 3: {		// the PSG. $80 | register << 4 | its low 4 bits; then a tone's high 6, or a volume or the noise once more
		if (v & 0x80)
			s->psgl = v >> 4 & 7;
		uint32_t c = s->psgl >> 1;
		if (s->psgl & 1)
			s->vol[c] = v & 15;
		else if (c == 3)
			s->noise = v & 7, s->lfsr = 0x8000;
		else
			s->per[c] = v & 0x80 ? (s->per[c] & 0x3F0) | (v & 15) : (s->per[c] & 15) | (v & 0x3F) << 4;
		break;
	}
	case 4:
		s->latch = 0, s->buf = v;
		if (s->code == 3)
			s->lum[s->va++ & 31] = grey[v & 63];
		else
			s->vram[s->va++ & 0x3FFF] = v;
		break;
	case 5:					// two bytes: the address's low 8 bits, at once; its high 6 and the code. 0 reads ahead, 2 is a register's write: the low byte into it
		if (!s->latch) {
			s->latch = 1, s->va = (s->va & 0x3F00) | v;
			break;
		}
		s->latch = 0, s->code = v >> 6, s->va = (s->va & 0xFF) | (v & 0x3F) << 8;
		if (!s->code)
			s->buf = s->vram[s->va++ & 0x3FFF];
		else if (s->code == 2) {
			s->reg[v & 15] = s->va;
			return (v & 15) < 2 && sms_irq(s);		// (R0 and R1 have the interrupts' enables: a flag that is up already asks at once)
		}
	}
	return 0;
}

// ---- the picture, a line at a time. A pixel is its grey, 0-15; bit 15: a tile's that sprites go behind (nes_pack masks it)

// A bit plane's byte, i, a bit a nibble, the leftmost pixel's (bit 7) the lowest; [1] turned round. A tile's row is its four planes' bytes, each a bit further up
#define FWD(i)		((i & 1) << 28 | (i & 2) << 23 | (i & 4) << 18 | (i & 8) << 13 | (i & 16) << 8 | (i & 32) << 3 | (i & 64u) >> 2 | (i & 128u) >> 7)
#define REV(i)		((i & 1) | (i & 2) << 3 | (i & 4) << 6 | (i & 8) << 9 | (i & 16) << 12 | (i & 32) << 15 | (i & 64) << 18 | (i & 128) << 21)
#define S4(F, i)	F((i)), F((i + 1)), F((i + 2)), F((i + 3))
#define S16(F, i)	S4(F, i), S4(F, i + 4), S4(F, i + 8), S4(F, i + 12)
#define S64(F, i)	S16(F, i), S16(F, i + 16), S16(F, i + 32), S16(F, i + 48)
#define S256(F)		S64(F, 0), S64(F, 64), S64(F, 128), S64(F, 192)
static const uint32_t spread[2][256] = {{S256(FWD)}, {S256(REV)}};
#define PIXELS(q, w)	((q)[(uint8_t)(w)] | (q)[(uint8_t)((w) >> 8)] << 1 | (q)[(uint8_t)((w) >> 16)] << 2 | (q)[(w) >> 24] << 3)

// (background, sprites, psg: noinline, so each has the registers to itself)
static __attribute__((noinline)) void background(sms_t *s, uint32_t y)
{
	const uint8_t *vram = s->vram, *lum = s->lum;
	uint32_t r0 = s->reg[0], sx = r0 & 0x40 && y < 16 ? 0 : s->reg[8];		// R0 bit 6: rows 0-1 keep still
	uint32_t row = y + s->vs, nb = (s->reg[2] & 0x0E) << 10;				// the name table: 32 x 28, or 32 x 32 from $700 on with 224 lines
	if (s->h == 192)
		row -= row < 224 ? 0 : 224;
	else
		row &= 255, nb = (nb & 0x3000) | 0x700;
	const uint16_t *nt = (const uint16_t *)(vram + nb), *line = nt + (row >> 3) * 32;
	uint32_t fine = (row & 7) * 4, col = -(sx >> 3) & 31;
	uint16_t *d = s->line + (sx & 7);
	for (int i = 0; i < 32; i++, col = (col + 1) & 31, d += 8) {
		if (i == 24 && r0 & 0x80)											// R0 bit 7: columns 24-31 have no Y scroll
			line = nt + (y >> 3) * 32, fine = (y & 7) * 4;
		uint32_t e = line[col];		// bits 0-8 the tile, 9 turned round, 10 upside down, 11 the sprites' colours, 12 before the sprites
		const uint8_t *l = lum + (e >> 7 & 16);
		uint32_t w = *(const uint32_t *)(vram + (e & 0x1FF) * 32 + (e & 0x400 ? 28 - fine : fine));
		if (!w) {					// (all colour 0, which is never before a sprite: over a third of all tiles)
			w = l[0];
			d[0] = w, d[1] = w, d[2] = w, d[3] = w, d[4] = w, d[5] = w, d[6] = w, d[7] = w;
			continue;
		}
		const uint32_t *q = spread[e >> 9 & 1];
		w = PIXELS(q, w);
		if (e & 0x1000)
			for (int x = 0; x < 8; x++, w >>= 4)
				d[x] = l[w & 15] | (w & 15 ? 0x8000 : 0);
		else {
			d[0] = l[w & 15], d[1] = l[w >> 4 & 15], d[2] = l[w >> 8 & 15], d[3] = l[w >> 12 & 15];
			d[4] = l[w >> 16 & 15], d[5] = l[w >> 20 & 15], d[6] = l[w >> 24 & 15], d[7] = l[w >> 28];
		}
	}
	for (uint32_t x = 0; x < (sx & 7); x++)									// what the scroll leaves open at the left: the backdrop
		s->line[x] = lum[16 + (s->reg[7] & 15)];
}

// The first eight sprites of the table on the line; a ninth sets the overflow. The first one's pixel is on top, a second one there is the collision: in a
// frame that isn't drawn too, since games read both
static __attribute__((noinline)) void sprites(sms_t *s, uint32_t y)
{
	const uint8_t *sat = s->vram + ((s->reg[5] & 0x7E) << 7), *gen = s->vram + ((s->reg[6] & 4) << 11), *l = s->lum + 16;
	uint32_t r1 = s->reg[1], z = r1 & 1, h = (r1 & 2 ? 16 : 8) << z;		// z: twice the size
	uint32_t left = s->reg[0] >> 2 & 8;									// 8 where the left column is blank: no sprite there, nor a collision (MAME)
	uint32_t taken[8];
	uint8_t hit[8];
	int n = 0;
	for (uint32_t i = 0; i < 64; i++) {
		uint32_t sy = sat[i];
		if (sy == 0xD0 && s->h == 192)										// the table's end; with 224 lines a Y like any other
			break;
		if ((uint8_t)(y - sy - 1) < h) {
			if (n == 8) {
				s->st |= 0x40;
				break;
			}
			hit[n++] = i;
		}
	}
	taken[0] = taken[1] = taken[2] = taken[3] = taken[4] = taken[5] = taken[6] = taken[7] = 0;		// (a loop is a memset: in flash)
	for (int k = 0; k < n; k++) {
		const uint8_t *e = sat + 128 + hit[k] * 2;							// X, the tile
		uint32_t x = e[0] - (s->reg[0] & 8), w = *(const uint32_t *)(gen + (e[1] & (r1 & 2 ? 0xFE : 0xFF)) * 32 + ((uint8_t)(y - sat[hit[k]] - 1) >> z) * 4);
		for (w = PIXELS(spread[0], w); w; w >>= 4, x += 1 + z)
			for (uint32_t X = x, q = w & 15 ? 1 + z : 0; q; q--, X++) {
				uint32_t b = 1u << (X & 31);
				if (X - left > 255 - left)									// (left of 0 too: R0 bit 3 has them all 8 further left)
					continue;
				if (taken[X >> 5] & b) {
					s->st |= 0x20;
					continue;
				}
				taken[X >> 5] |= b;
				if (!(s->line[X] & 0x8000))
					s->line[X] = l[w & 15];
			}
	}
}

// ---- the sound: the PSG's four outputs over a line, each the part of it that it was high x its volume. A tick is 16 clocks, so 57 in 4 lines: 14, 14, 14, 15.
// A channel's step comes after its period in ticks; the noise's after two of them, one of the 16-bit register whose lowest bit it plays. A tone of period 0 or 1
// is high for good: samples are played by its volume; the noise it clocks is the fastest there is: hi-hats. Full volume is 2,048, a third of nes_level's scale (NES_RAW_FULL); 2 dB a step
static const uint16_t att[16] = {2048, 1627, 1292, 1026, 815, 648, 514, 409, 325, 258, 205, 163, 129, 103, 82, 0};

static __attribute__((noinline)) int psg(sms_t *s)
{
	int ticks = 14 + !(++s->tick & 3);
	uint32_t sum = 0;
	for (int c = 0; c < 4; c++) {
		uint32_t v = att[s->vol[c]], bit = 1 << c, hi = 0;
		uint32_t p = c < 3 ? s->per[c] : (s->noise & 3) == 3 ? s->per[2] : 16u << (s->noise & 3);		// (the noise's 3: the third tone's)
		int n = ticks, x = s->cnt[c];		// left of the line; to the next step
		if (p < 2) {
			if (c < 3) {
				sum += v * n;
				continue;
			}
			p = 1;
		}
		while (x <= n) {
			n -= x;
			if (s->out & bit)
				hi += x;
			x = p;
			if (c < 3)
				s->out ^= bit;
			else {
				uint32_t r = s->lfsr, in = s->noise & 4 ? (r ^ r >> 3) & 1 : r & 1;		// white, or a 1 going round
				s->lfsr = r = r >> 1 | in << 15;
				s->out = (s->out & 7) | (r & 1) << 3;
				x = p * 2;
			}
		}
		if (s->out & bit)
			hi += n;
		s->cnt[c] = x - n;
		sum += hi * v;
	}
	return sum * (ticks == 14 ? 4681 : 4369) >> 16;		// / ticks
}

// ---- the session

const char *sms_open(void *heap, uint8_t *ram, uint16_t *list, uintptr_t base, uint32_t size)
{
	uint32_t n = size / 512, sm = 15;
	if (!n || size & 8191)
		return "SMS: not a cartridge's size";
	while (sm < n - 1)
		sm = sm * 2 + 1;
	for (uint32_t i = n; i <= sm; i++)					// 48K, 800K: the sectors again from the first on, to a power of two
		list[i] = list[i - n];

	// The mapper, by what the ROM has in $7E00-$7FFF, as words: Codemasters' sum at $7FE6 and what makes it 65,536 at $7FE8; or over 512K without Sega's
	// "TMR SEGA" at $7FF0, the 4PAK
	const uint32_t *h = (const uint32_t *)(base + list[0x7E00 / 512 & sm] * 512);
	uint32_t c = h[0x79] >> 16;
	uint8_t m = c && c + (uint16_t)h[0x7A] == 0x10000 ? 1 : size > 1 << 19 && (h[0x7C] != 0x20524D54 || h[0x7D] != 0x41474553) ? 2 : 0;

	// The machine as the 1.3 and 2.0 BIOS leave it: the stack, $AB at $C000, R0-R10, a silent PSG. The line counter: 0 would ask for an interrupt at once
	static const uint8_t reg[11] = {0x36, 0xA0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFB, 0, 0, 0, 0xFF};
	sms_t *s = sms = heap;
	memset(s, 0, sizeof *s), memset(ram, 0xFF, SMS_RAM);			// (the cartridge's: all 0 passes for a saved game in 69538469, which then hangs)
	memcpy(s->reg, reg, sizeof reg), memset(s->vol, 15, sizeof s->vol);
	s->cram = ram, s->list = list, s->base = base, s->sm = sm, s->mapper = m;
	s->sp = 0xDFF0, s->ram[0] = 0xAB, s->h = 192, s->lc = 255, s->lfsr = 0x8000;		// (seven games play noise before they write its register)
	memset(s->pad, 0xFF, sizeof s->pad), s->io3f = 0xFF;
	s->slot[1] = 1, s->slot[2] = m == 1 ? 0 : 2;
	for (int i = 0; i < 3; i++)
		bank(s, i);
	for (int i = 96; i < 128; i++)						// $C000 and its mirror at $E000
		s->map[i] = s->ram - (i < 112 ? 0xC000 : 0xE000);
	return NULL;
}

// 262 lines of 228 clocks. What the VDP does comes at a line's start, then the picture's line, then the Z80 runs: so a line interrupt's writes show from the next
// line on, as on the machine
void sms_main(void)
{
	sms_t *const s = sms;
	int t = 0, drawn = 0, nmi = 0;						// the Z80's clocks left, 0 or below at a line's end; this frame is drawn; PAUSE is to come
	int boot = 4 * 262 + 1;								// lines till the game starts: the Atari's inputs are there from the third frame on, and OutRun looks for a paddle at once
	uint8_t start = 0, tall = 0;						// PAUSE was down; pictures of 192 lines to come that go over one of 224
	for (;;)
		for (int v = 0; v < 262; v++) {
			if (!v)										// the Y scroll and the height hold for a frame. 224 lines: R0 bits 2 and 1, R1 bit 4 without 3
				s->vs = s->reg[9], s->h = (s->reg[0] & 6) == 6 && (s->reg[1] & 0x18) == 0x10 ? 224 : 192;
			s->v = v > (s->h == 192 ? 218 : 234) ? v - 6 : v;		// as it is read: 00-DA, D5-FF, or 00-EA, E5-FF
			if (v > s->h)								// the line counter runs from line 0 to the first below the picture
				s->lc = s->reg[10];
			else if (!s->lc--)
				s->lc = s->reg[10], s->lirq = 0x10;
			if (v == s->h + 1 && !s->early)				// the frame's flag, but where a status read has had it
				s->st |= 0x80;
			s->early = 0;

			if (v < s->h) {
				uint32_t on = s->reg[1] & 0x40 && s->reg[0] & 4, back = s->lum[16 + (s->reg[7] & 15)];		// the display on, and mode 4
				if (on && drawn)
					background(s, v);
				if (on)
					sprites(s, v);
				if (drawn) {
					for (int x = 0, n = !on ? 256 : s->reg[0] & 0x20 ? 8 : 0; x < n; x++)		// all backdrop, or the left 8 (R0 bit 5)
						s->line[x] = back;
					if (!nes_aspect)		// (the view, key Z: it turns in nes_frame alone, so a picture is whole in one; no pointer: stack_room.sh follows bl)
						nes_line(v + 120 - s->h / 2, s->line);									// in the middle of the NES's 240
					else
						nes_line2(v + 120 - s->h / 2, s->line);
				}
			} else if (v == s->h) {
				uint8_t p[2];
				// Two pairs of buffers take the drawn frames in turn: after 224 lines the next two pictures of 192 black the 16 rows above and below
				if (v == 224)
					tall = 2;
				else if (drawn && tall) {
					for (int x = 0; x < 256; x++)
						((volatile uint16_t *)s->line)[x] = 0;		// (volatile, or it is a memset: in flash)
					for (int y = 8; y < 232; y += y == 23 ? 193 : 1)
						nes_line(y, s->line);						// (0 is 0 in both views)
					tall--;
				}
				if (nes_frame(p, drawn))
					return;
				drawn ^= 1;
				// The NES's A B Select Start Up Down Left Right, its halves swapped, is $DC's order: up down left right, buttons 1 and 2; then SELECT,
				// RESET here, and START, PAUSE: pad 1's. 0 is down
				uint32_t a = p[0] >> 4 | p[0] << 4, b = p[1] >> 4 | p[1] << 4;
				nmi = a & ~start & 0x80, start = a;
				// The Atari's paddles, in either port, are the paddle of Japan (HPD-200): the first player 1's, the second player 2's, their buttons (a
				// stick's left, right) button 1. The place, 0 all the way left, 255 right, comes by halves on the directions' pins, the low one with TR low: as TH
				// asks, else line by line (the real one's clock) and only from the Atari's port 1: a stick there plays beside paddles in port 2
				int k = vpad_paddles(&s->knob, nes_pot);
				uint32_t *g = k == 2 ? &b : &a, f = k ? *g & 12 : 0;
				*g ^= f, a |= f << 2 & 16, b |= f << 1 & 16;
				for (int i = 0; i < 8; i += 2) {
					uint32_t c = a & 0x3F, d = b & 0x3F;
					const uint8_t *q = nes_pot + (k & 2 & ~k * 2);
					int h = i * 2 & 4, tr = h ? 0 : 32;
					if (k & 1 || (k && i > 3))
						c = (c & 16) | tr | (~((228 - q[0]) * 255 / 228) >> h & 15);
					if (k && i > 3)
						d = (d & 16) | tr | (~((228 - q[1]) * 255 / 228) >> h & 15);
					s->pad[i] = ~(c | d << 6), s->pad[i + 1] = ~((d >> 2 & 15) | (a >> 2 & 0x10));
				}
			}

			if (v == 261 && nmi)
				z80_int(s, 0x66), t -= 11, nmi = 0;
			if (boot && !--boot)
				s->st = 0;
			for (t += boot ? 0 : 228; t > 0; )						// the interrupt is a level: asked here, and by EI and OUT, which end the run where one waits
				if (sms_irq(s) && s->iff & 1)
					z80_int(s, 0x38), t -= 13;
				else
					t = z80_run(s, t);
			nes_sound(psg(s));
		}
}
