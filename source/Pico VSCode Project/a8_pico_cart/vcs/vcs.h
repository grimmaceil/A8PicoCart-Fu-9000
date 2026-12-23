/**
 * The Atari 2600 of a .A26 session: its cartridge, its RIOT and its TIA (the 6507, the open and the loop: vcs_core.cpp).
 * Our own code in Pi2600's shape, sized for the cart: the design's section 5. What came from where: UPSTREAM.md.
 *
 * This file is part of A8PicoCart's 2600 core and follows Pi2600, an Atari 2600 emulator for the Raspberry Pi Pico:
 *     Copyright (C) 2026 Ivan Vettori, https://github.com/ivanvddr/Pi2600 (74ed86f), GNU General Public License v3.0
 * Modified 2026 for A8PicoCart; what differs from Pi2600:
 *   - no tick: a bus cycle is T++, the line's end is looked for once an instruction, WSYNC is one assignment
 *   - the ROM stays in flash, read through eight 512-byte views into the cart's sector list; more bank schemes
 *   - the picture is ANTIC mode E's bytes, made once a line of two bit planes; a colour changed inside a line takes a
 *     register that line isn't using; the colour bytes go to the GTIA as they are
 *   - the sound is a level a scan line and channel, at the line's end, for POKEY
 *   - a write takes effect at its bus cycle's end, a playfield's at its next pixel; HMOVE by its pulses; RESPx leaves the
 *     main copy out of its line
 * What the TIA, the RIOT and the boards do, down to the cycle, is as Stella has it (its bank schemes' byte patterns are used):
 *     Copyright (c) 1995-2024 Bradford W. Mott, Stephen Anthony and the Stella Team, https://github.com/stella-emu/stella, GPL v2
 * This program is free software under the GNU General Public License v3.0 (LICENSE, beside this file), without any warranty.
 */
#ifndef __VCS_H__
#define __VCS_H__

#include <string.h>
#include "cvideo.h"

#define INL		inline __attribute__((always_inline))
#define NOINL	__attribute__((noinline))

// the boards: how a cartridge's banks come into its 4K window ($1000-$1FFF). The last two switch by addresses outside it
enum { K_2K, K_4K, K_F8, K_F6, K_F4, K_FA, K_EF, K_DPC, K_E0, K_E7, K_FE, K_CV, K_3F, K_UA, K_0840 };
static const struct { uint8_t at, n; } spots[K_0840 + 1] = {			// their hotspots in the window: $1F00 + at, how many. A bank each
	{0, 0}, {0, 0}, {0xF8, 2}, {0xF6, 4}, {0xF4, 8}, {0xF8, 3}, {0xE0, 16}, {0xF8, 2}, {0xE0, 24}, {0xE0, 12} };	// (E0, E7: hot())
// what needs drawing again (dirty, skip): a mask each
enum { P0 = 1, P1 = 2, M0 = 4, M1 = 8, BL = 16, PF = 32 };
// the TIA's registers, written
enum { VSYNC, VBLANK, WSYNC, RSYNC, NUSIZ0, NUSIZ1, COLUP0, COLUP1, COLUPF, COLUBK, CTRLPF, REFP0, REFP1, PF0, PF1, PF2,
	RESP0, RESP1, RESM0, RESM1, RESBL, AUDC0, AUDC1, AUDF0, AUDF1, AUDV0, AUDV1, GRP0, GRP1, ENAM0, ENAM1, ENABL,
	HMP0, HMP1, HMM0, HMM1, HMBL, VDELP0, VDELP1, VDELBL, RESMP0, RESMP1, HMOVE, HMCLR, CXCLR };

static const uint8_t rev4[16] = {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15};		// four bits, mirrored
static const uint16_t x4[16] = {0, 0xF, 0xF0, 0xFF, 0xF00, 0xF0F, 0xFF0, 0xFFF, 0xF000, 0xF00F, 0xF0F0, 0xF0FF, 0xFF00, 0xFF0F, 0xFFF0, 0xFFFF};	// each four times
// 8 pixels' bits (bit 7 the leftmost) to the low bits of mode E's 8 pairs, as a little-endian halfword: the first byte low
static constexpr struct spread_t {
	uint16_t t[256];
	constexpr spread_t() : t() {
		for (int i = 0; i < 256; i++)
			for (int b = 0; b < 8; b++)
				t[i] |= (i >> b & 1) << ((b * 2) ^ 8);
	}
} spread;

struct vcs_t {
	// Bytes within 31 of the start and words within 124 load in one instruction: what every bus cycle or line uses is here
	uint8_t kind, sc, bank, bus;		// the board; its 128 bytes of RAM; the bank; the last byte written
	uint8_t vblank, vsync, ctrl;		// VBLANK, VSYNC, CTRLPF as written
	uint8_t dirty, skip;				// masks to make again; objects strobed inside this line, whose main copy waits for the next
	uint8_t rm, used, map[4];			// a colour changed inside this line: the registers taken, code -> register
	uint8_t col[4] __attribute__((aligned(4)));	// COLUBK, COLUPF, COLUP0, COLUP1: a pixel's code, and cv.col's bytes
	uint8_t reg[4] __attribute__((aligned(4)));	// ... with rm: the four registers' colours
	uint8_t fell, frame;				// VSYNC's fall: the frame ends with this line; it has
	const uint8_t *v[8];				// the window in 512-byte views: address a's byte is v[a >> 9 & 7][a & 511]. NULL: slow()
	int T;								// CPU cycles into the line; inside a bus access: that cycle's end
	uint32_t t0;						// the cycle count at the line's start
	int done, line;						// the line's pixels drawn; the line, from VSYNC's end
	uint32_t hi[5], lo[5];				// the line's codes, two planes, bit 31 of word 0 the leftmost pixel
	uint8_t ram[128];					// the RIOT's
	uint32_t obj[5][5], pf[5];			// the pixels of player 0, 1, missile 0, 1, ball; the playfield's
	// the TIA's other registers: [0], [1] the two players'
	uint8_t nus[2], refp[2], grp[2], old[2], en[2], enb, enbo, vd[3], resmp[2], hm[5], pos[5], pfr[3], lat[2];
	uint8_t cx[8];						// the collision latches, as read
	uint32_t dump;						// when VBLANK let the paddles' capacitors go
	struct snd_t { uint8_t c, f, v, n, b, p4, p5, d3, d31; uint16_t p9; } ch[2];	// AUDCx, Fx, Vx; the divider, the output, the shift registers
	// the RIOT: ports A and B (output, direction), port B's switches, the timer (its write, its shift, when, read since)
	uint8_t oa, da, ob, db, sw, tval, tsh, tclr;
	uint32_t tst;
	// the 6507 between frames
	uint8_t a, x, y, sp, p;
	uint16_t pc;
	// the session's: the first line shown, the hue table (NULL: the colours as they are), PAL and the frames that say otherwise
	int first;
	const uint8_t *hue;
	uint8_t pal, npal;
	// the cartridge
	const uint16_t *list;
	uintptr_t base;
	uint32_t size;
	const uint8_t *v7;					// $1E00-$1FFF's view while v[7] is NULL, for the hotspots there
	uint8_t e0[3], e7;					// E0's three banks, E7's RAM bank
	uint8_t dtop[8], dbot[8], dflag[8], dmus[8], drnd;	// the DPC's eight data fetchers, its random number
	uint16_t dcnt[8];
	uint32_t dclk;
	uint8_t cram[2048];					// the cartridge's RAM: E7 2K, CV 1K, FA 256, the F's extra 128

	// ---- the cartridge
	uint32_t rom(uint32_t o) { return *(const uint8_t *)(base + list[o >> 9] * 512 + (o & 511)); }
	void views(int i, int n, uint32_t o) { for (; n--; i++, o += 512) v[i] = (const uint8_t *)(base + list[o >> 9] * 512); }

	// the views for the banks as they are now
	NOINL void remap()
	{
		uint32_t b = bank * 4096u;
		switch (kind) {
		case K_2K: views(0, 4, 0), views(4, 4, 0); return;
		case K_4K: b = 0;							// fall through
		case K_UA: case K_0840: views(0, 8, b); return;
		case K_CV: v[0] = v[2] = cram, v[1] = v[3] = cram + 512, views(4, 4, size - 2048); return;	// (a 4K file: its last 2K)
		case K_FE: memset(v, 0, sizeof v); return;	// each read by its address (slow)
		case K_3F: views(0, 4, bank * 2048u), views(4, 4, size - 2048); return;
		case K_E0:									// three 1K banks and the last
			for (int i = 0; i < 3; i++)
				views(2 * i, 2, e0[i] * 1024u);
			views(6, 2, 7 * 1024);
			break;
		case K_E7:									// a 2K bank, the last its 1K RAM; 256 bytes of RAM; the last 1.5K
			if (bank == 7)
				v[0] = v[2] = cram, v[1] = v[3] = cram + 512;
			else
				views(0, 4, (bank & (size / 2048 - 1)) * 2048u);
			views(4, 4, size - 2048), v[4] = cram + 768 + 256 * e7;		// (read at $1900-$19FF)
			break;
		default:									// the F's, FA, EF, DPC: 4K banks
			views(0, 8, b);
			if (sc || kind == K_FA || kind == K_DPC)
				v[0] = NULL;						// RAM or the DPC in its first bytes
		}
		v7 = v[7], v[7] = NULL;						// the hotspots
	}

	// an access at o ($000-$FFF of the window): a hotspot changes a bank
	void hot(uint32_t o)
	{
		uint32_t k = o - 0xF00 - spots[kind].at;
		if (k >= spots[kind].n)
			return;
		if (kind == K_E0)
			e0[k >> 3] = k & 7;
		else if (kind == K_E7 && k >= 8)
			e7 = k - 8;
		else
			bank = k;
		remap();
	}

	uint32_t dpc(uint32_t o);

	// a read the views don't answer: a hotspot's 512 bytes, cartridge RAM, the DPC, FE
	NOINL uint32_t slow(uint32_t a)
	{
		uint32_t o = a & 0xFFF, n = kind == K_FA ? 256 : 128;
		if (kind == K_FE)							// Activision's: the bank is the address's bit 13 ($Fxxx, $Dxxx)
			return rom((a & 0x2000 ? 0 : 4096) + o);
		if (o < 512) {
			if (kind == K_DPC)
				return o < 128 ? dpc(o) : rom(bank * 4096u + o);
			if (o < n)
				return cram[o] = bus;				// the write port, read: written with what the bus has
			return o < 2 * n ? cram[o - n] : rom(bank * 4096u + o);
		}
		hot(o);
		return v7[o & 511];
	}

	// a write into the window
	NOINL void cwr(uint32_t a, uint32_t d)
	{
		uint32_t o = a & 0xFFF, i = o & 7;
		if (kind == K_DPC && o - 64 < 64)
			switch (o >> 3 & 7) {
			case 0: dtop[i] = d, dflag[i] = 0; return;
			case 1: dbot[i] = d; return;
			case 2: dcnt[i] = (dcnt[i] & 0x700) | (dmus[i] ? dtop[i] : d); return;		// (a voice's starts at its top)
			case 3: dcnt[i] = (d & 7) << 8 | (dcnt[i] & 255); if (i > 4) dmus[i] = d & 16; return;
			case 6: drnd = 1; return;
			default: return;
			}
		if (kind == K_CV) {
			if (o - 1024 < 1024) cram[o - 1024] = d;
		} else if (kind == K_E7) {
			if (o < 1024 && bank == 7) cram[o] = d;
			if (o - 2048 < 256) cram[1024 + 256 * e7 + (o & 255)] = d;
		} else if (o < (kind == K_FA ? 256 : sc))	// (sc: 128)
			cram[o] = d;
		hot(o);
	}

	// UA and 0840: any access below the window switches by some of its address lines
	NOINL void outside(uint32_t a)
	{
		uint32_t b = kind == K_UA ? ((a & 0x1260) >> 5) - 0x11 : ((a & 0x1840) >> 6) - 0x20;	// $220, $240; $0800, $0840
		if (b < 2)
			bank = b, remap();
	}

	// ---- the RIOT (the 6532): two ports and a timer
	NOINL uint32_t riot_rd(uint32_t a)
	{
		if (a & 4) {				// the timer: down one every 2^tsh cycles, the first one a cycle after the write; past 0 every cycle
			int r = (tval << tsh) - (int)(t0 + T - 1 - tst);
			if (a & 1)
				return r < 0 && !tclr ? 0x80 : 0;
			if (r < 0)
				tclr = 1;
			return (r < 0 ? r : r >> tsh) & 255;
		}
		uint32_t in = cv.raw[RAW_PORTA];
		switch (a & 3) {
		case 0: return (oa & da) | ((in << 4 | in >> 4) & 255 & ~da);		// SWCHA: the sticks, player 1's in the high half
		case 1: return da;
		case 2: return (ob & db) | (((sw & 0xFC) | (cv.raw[RAW_CONSOL] & 3)) & ~db);	// SWCHB: START is RESET, SELECT SELECT: the same bits
		default: return db;
		}
	}
	NOINL void riot_wr(uint32_t a, uint32_t d)
	{
		static const uint8_t sh[4] = {0, 3, 6, 10};
		if (a & 4) {
			if (a & 16)
				tsh = sh[a & 3], tval = d, tst = t0 + T - 1, tclr = 0;
			return;
		}
		switch (a & 3) {
		case 0: oa = d; return;
		case 1: da = d; return;
		case 2: ob = d; return;			// (games keep flags in the bits without a switch)
		default: db = d;
		}
	}

	// ---- the TIA's masks: an object's pixels in a line, made when it changed
	static INL void clear(uint32_t *m) { m[0] = m[1] = m[2] = m[3] = m[4] = 0; }		// (memset is in flash)
	static INL void put(uint32_t *m, uint32_t pat, uint32_t x)		// pat (bit 31 its first pixel) at pixel x, round the line's end
	{
		uint32_t s = x & 31, i = x >> 5;
		m[i] |= pat >> s;
		if (s)
			m[i == 4 ? 0 : i + 1] |= pat << (32 - s);
	}
	void copies(int i, uint32_t pat, uint32_t x, uint32_t n)		// NUSIZ's copies; the main one not in its strobe's line
	{
		static const uint8_t at[8] = {0, 1, 2, 3, 4, 0, 6, 0};		// bits: 16, 32, 64 pixels on
		uint32_t *m = obj[i];
		if (!(skip >> i & 1))
			put(m, pat, x);
		for (uint32_t c = at[n], d = 16; c; c >>= 1, d <<= 1)
			if (c & 1)
				put(m, pat, x + d >= 160 ? x + d - 160 : x + d);
	}
	NOINL void player(int i)
	{
		uint32_t g = vd[i] ? old[i] : grp[i], n = nus[i] & 7, x = pos[i];
		clear(obj[i]);
		if (!g)
			return;
		if (refp[i])
			g = rev4[g & 15] << 4 | rev4[g >> 4];
		if (n == 5)
			g = spread.t[g] * 3, g = (g & 255) << 24 | (g >> 8) << 16;		// double width
		else if (n == 7)
			g = x4[g >> 4] << 16 | x4[g & 15];			// four times
		else
			g <<= 24;
		if (n == 5 || n == 7)
			x = x == 159 ? 0 : x + 1;					// the wide ones start a pixel late
		copies(i, g, x, n);
	}
	NOINL void missile(int i)
	{
		clear(obj[2 + i]);
		if ((en[i] & 2) && !(resmp[i] & 2))
			copies(2 + i, ~(0xFFFFFFFFu >> (1 << (nus[i] >> 4 & 3))), pos[2 + i], nus[i] & 7);
	}
	NOINL void rebuild()
	{
		uint32_t d = dirty;
		dirty = 0;
		if (d & P0) player(0);
		if (d & P1) player(1);
		if (d & M0) missile(0);
		if (d & M1) missile(1);
		if (d & BL) {
			clear(obj[4]);
			if ((vd[2] ? enbo : enb) & 2)
				put(obj[4], ~(0xFFFFFFFFu >> (1 << (ctrl >> 4 & 3))), pos[4]);
		}
		if (d & PF) {		// PF0's high half from bit 4, PF1 from bit 7, PF2 from bit 0, four pixels a bit; then again, or mirrored
			uint32_t a = x4[rev4[pfr[0] >> 4]], b = x4[pfr[1] >> 4], c = x4[pfr[1] & 15], e = x4[rev4[pfr[2] & 15]], f = x4[rev4[pfr[2] >> 4]];
			pf[0] = a << 16 | b, pf[1] = c << 16 | e;
			if (ctrl & 1) {
				pf[2] = f << 16 | x4[pfr[2] >> 4], pf[3] = x4[pfr[2] & 15] << 16 | x4[rev4[pfr[1] & 15]];
				pf[4] = x4[rev4[pfr[1] >> 4]] << 16 | x4[pfr[0] >> 4];
			} else
				pf[2] = f << 16 | a, pf[3] = b << 16 | c, pf[4] = e << 16 | f;
		}
	}

	// ---- the TIA's pixels
	// More than four colours in a line, or one changed inside it: each code takes the register that has its colour, else one
	// no pixel uses yet, else its own (only then are pixels wrong: a fifth colour). h, l: the new pixels' codes, val which
	NOINL void take(uint32_t &h, uint32_t &l, uint32_t val)
	{
		uint32_t e[4] = {val & ~(h | l), l & ~h, h & ~l, h & l};
		h = l = 0;
		for (int k = 0; k < 4; k++) {
			if (!e[k])
				continue;
			int j = map[k], q;
			uint32_t c = col[k] & 0xFE;
			if ((used >> j & 1) && reg[j] != c) {
				for (q = 0; q < 4 && !((used >> q & 1) && reg[q] == c); q++);
				if (q == 4)
					for (q = 0; q < 4 && (used >> q & 1); q++);
				if (q < 4)
					map[k] = j = q;
				else
					c = reg[j];
			}
			reg[j] = c, used |= 1 << j;
			if (j & 2) h |= e[k];
			if (j & 1) l |= e[k];
		}
	}
	// a colour register written: if the line has pixels of its old colour, the registers are shared out from here on
	void colour(int c, uint32_t d)
	{
		if (!rm && done > 0 && done < 160 && ((col[c] ^ d) & 0xFE)) {
			uint32_t o[4] = {0, 0, 0, 0};
			for (int w = 0, n = done; n > 0; w++, n -= 32) {
				uint32_t h = hi[w], l = lo[w], val = n < 32 ? ~(0xFFFFFFFFu >> n) : 0xFFFFFFFFu;
				o[0] |= val & ~(h | l), o[1] |= l & ~h, o[2] |= h & ~l, o[3] |= h & l;
			}
			if (o[c]) {
				rm = 1, used = 0;
				for (int k = 0; k < 4; k++) {
					map[k] = k, reg[k] = col[k] & 0xFE;
					if (o[k])
						used |= 1 << k;
				}
			}
		}
		col[c] = d;
	}

	// The pixels from done to x - 1, as the registers are now: the collisions, and their codes into the two planes
	NOINL void span(int x)
	{
		int x0 = done;
		if (x > 160)
			x = 160;
		if (x <= x0)
			return;
		done = x;
		if (vblank & 2)
			return;							// (the planes stay 0; a line that ends blanked is black)
		if (dirty)
			rebuild();
		uint32_t w = x0 >> 5, we = (x - 1) >> 5, val = 0xFFFFFFFFu >> (x0 & 31);
		do {
			if (w == we)
				val &= 0xFFFFFFFFu << (31 - ((x - 1) & 31));
			uint32_t p0 = obj[0][w], p1 = obj[1][w], m0 = obj[2][w], m1 = obj[3][w], bl = obj[4][w], f = pf[w] & val, h, l;
			uint32_t left = w < 2 ? 0xFFFFFFFFu : w > 2 ? 0 : 0xFFFF0000;		// the picture's left half
			if ((p0 | p1 | m0 | m1 | bl) & val) {
				p0 &= val, p1 &= val, m0 &= val, m1 &= val, bl &= val;
				if (p0 & p1) cx[7] |= 0x80;
				if (p0) {
					if (p0 & f) cx[2] |= 0x80;
					if (p0 & bl) cx[2] |= 0x40;
				}
				if (p1) {
					if (p1 & f) cx[3] |= 0x80;
					if (p1 & bl) cx[3] |= 0x40;
				}
				if (m0) {
					if (m0 & p1) cx[0] |= 0x80;
					if (m0 & p0) cx[0] |= 0x40;
					if (m0 & f) cx[4] |= 0x80;
					if (m0 & bl) cx[4] |= 0x40;
					if (m0 & m1) cx[7] |= 0x40;
				}
				if (m1) {
					if (m1 & p0) cx[1] |= 0x80;
					if (m1 & p1) cx[1] |= 0x40;
					if (m1 & f) cx[5] |= 0x80;
					if (m1 & bl) cx[5] |= 0x40;
				}
				if (bl & f) cx[6] |= 0x80;
				p0 |= m0, p1 = (p1 | m1) & ~p0, h = p0 | p1;
				if (ctrl & 4)						// the field and the ball over the players
					f |= bl, h &= ~f, l = f | p1;
				else if (ctrl & 2)					// score: the field in player 0's colour on the left, player 1's on the right
					f &= ~h, h |= f, l = p1 | (f & ~left) | (bl & ~h);
				else
					l = p1 | ((f | bl) & ~h);
			} else if ((ctrl & 6) == 2)
				h = f, l = f & ~left;
			else
				h = 0, l = f;
			if (rm)
				take(h, l, val);
			hi[w] |= h, lo[w] |= l;
			val = 0xFFFFFFFFu;
		} while (w++ < we);
	}
	// the pixels before this bus cycle's end and d colour clocks more: a line is 68 of blank and 160 pixels, three a cycle
	INL void upto(int d) { int x = 3 * T - 68 + d; if (x > done) span(x); }

	// ---- the TIA's sound: a channel's divider, then what AUDC makes of its 4, 5 and 9 bit shift registers
	static INL int poly4(snd_t &c) { c.p4 = (c.p4 << 1 | ((c.p4 >> 3 ^ c.p4 >> 2) & 1)) & 15; return c.p4 & 1; }
	static INL int poly5(snd_t &c) { c.p5 = (c.p5 << 1 | ((c.p5 >> 4 ^ c.p5 >> 2) & 1)) & 31; return c.p5 & 1; }
	NOINL static void tick(snd_t &c)
	{
		if (c.n < c.f) {
			c.n++;
			return;
		}
		c.n = 0;
		if (c.c >= 12) {						// the last four at a third
			if (++c.d3 < 3)
				return;
			c.d3 = 0;
		}
		switch (c.c) {
		case 0: case 11: c.b = 1; return;
		case 1: c.b = poly4(c); return;
		case 2: if (++c.d31 == 31) c.d31 = 0, c.b = poly4(c); return;
		case 3: if (poly5(c)) c.b = poly4(c); return;
		case 4: case 5: case 12: case 13: c.b ^= 1; return;
		case 6: case 10: case 14: if (++c.d31 >= 31) c.d31 = 0; c.b = c.d31 >= 18; return;
		case 7: case 9: case 15: c.b = poly5(c); return;
		default: c.p9 = (c.p9 << 1 | ((c.p9 >> 8 ^ c.p9 >> 4) & 1)) & 511, c.b = c.p9 & 1;		// 8
		}
	}

	// ---- the line's end (T at 76 or a few past it)
	NOINL void eol()
	{
		span(160);
		done = 0;
		uint32_t y = line - first;						// this line's row of the picture; a blanked one stays black
		if (y < cv.ny && !(vblank & 2)) {
			y += cv.y0;
			uint32_t *o = (uint32_t *)cv_row(y), c = *(uint32_t *)(rm ? reg : col) & 0xFEFEFEFE;
			for (int w = 0; w < 5; w++, o += 2) {		// a word's 32 pixels: two words of mode E's
				uint32_t h = hi[w], l = lo[w];
				o[0] = (spread.t[h >> 24] << 1 | spread.t[l >> 24]) | (spread.t[h >> 16 & 255] << 1 | spread.t[l >> 16 & 255]) << 16;
				o[1] = (spread.t[h >> 8 & 255] << 1 | spread.t[l >> 8 & 255]) | (spread.t[h & 255] << 1 | spread.t[l & 255]) << 16;
			}
			if (hue)
				c = (c & 0x0E0E0E0E) | (hue[c >> 4 & 15] | hue[c >> 12 & 15] << 8 | hue[c >> 20 & 15] << 16 | hue[c >> 28] << 24) << 4;
			cv.col[y] = c;
		}
		clear(hi), clear(lo);
		rm = 0;
		dirty |= skip, skip = 0;
		for (int i = 0; i < 2; i++) {					// a channel ticks twice a line: its level the mean of the two halves
			snd_t &c = ch[i];
			int b = c.b;
			tick(c), b += c.b, tick(c);
			if (cv.k < VID_LINES)
				cv.snd[i][cv.k] = (b * c.v + 1) >> 1;
		}
		if (cv.k < VID_LINES)
			cv.k++;
		t0 += 76, T -= 76;
		if (fell || ++line >= 400)						// (no VSYNC: a frame all the same, for ESC and the sound)
			fell = line = 0, frame = 1;
	}

	// ---- the TIA's registers
	NOINL uint32_t tia_rd(uint32_t a)
	{
		uint32_t r = a & 15, n = a & 63;				// bits 0-5 aren't driven: the bus's last byte, the operand
		if (r < 8) {
			upto(0);
			return cx[r] | n;
		}
		if (r < 12)			// INPT0-3, a paddle charging since VBLANK let it go: 228 counts of POKEY's (a line each) are 380 lines here.
			return (!(vblank & 0x80) && t0 + T - dump > cv.raw[RAW_POT0 + ((r & 3) ^ 1)] * 127u ? 0x80 : 0) | n;		// (the pair swapped: the design)
		if (r < 14)			// INPT4-5, the fire buttons, latched if VBLANK bit 6 says so
			return ((vblank & 0x40) ? lat[r - 12] : cv.raw[RAW_TRIG0 + r - 12] << 7) | n;
		return n;
	}
	// HMOVE: up to 15 pulses four clocks apart, each a pixel left, only those in the blank (which it makes 8 pixels longer when early)
	NOINL void hmove()
	{
		int first = 3 * T + 4;
		bool comb = T <= 22;
		for (int i = 0; i < 5; i++) {
			int n = hm[i] >> 4 ^ 8, k = n;
			if (T > 3) {
				k = 0;
				for (int q = 1; q <= n; q++)
					if (first + 4 * q < (comb ? 76 : 68) || first + 4 * q >= 228)
						k++;
			}
			int x = pos[i] - k + (comb ? 8 : 0);
			pos[i] = x < 0 ? x + 160 : x >= 160 ? x - 160 : x;
		}
		dirty |= P0 | P1 | M0 | M1 | BL;
	}
	// a write, at its bus cycle's end: the pixels before it with the registers as they were, then the register
	NOINL void tia_wr(uint32_t r, uint32_t d)
	{
		if (r == WSYNC) {								// the 6507 stops until the line's end
			if (T < 76)
				T = 76;
			return;
		}
		if (r - AUDC0 < 6) {
			snd_t &c = ch[(r - AUDC0) & 1];
			switch ((r - AUDC0) >> 1) {
			case 0: c.c = d & 15; return;
			case 1: c.f = d & 31; return;
			default: c.v = d & 15; return;
			}
		}
		if (T >= 76)
			eol();										// (an instruction across the line's end)
		static const uint8_t pfd[4] = {4, 5, 2, 3};		// the playfield's next pixel, for the write's phase
		upto(r - PF0 < 3 ? pfd[T & 3] : 0);
		int x = 3 * T - 68, i = r & 1, j = i ^ 1;		// the pixel the beam is at; the player: REFP0, ENAM0, VDELP0 have odd numbers
		switch (r) {
		case VSYNC:
			if ((vsync & 2) && !(d & 2))
				fell = 1;
			vsync = d;
			return;
		case VBLANK:
			if (!(d & 0x40))
				lat[0] = cv.raw[RAW_TRIG0] << 7, lat[1] = cv.raw[RAW_TRIG1] << 7;
			if ((vblank & 0x80) && !(d & 0x80))
				dump = t0 + T;
			vblank = d;
			return;
		case NUSIZ0: case NUSIZ1: nus[i] = d, dirty |= (P0 | M0) << i; return;
		case COLUP0: case COLUP1: colour(2 + i, d); return;
		case COLUPF: colour(1, d); return;
		case COLUBK: colour(0, d); return;
		case CTRLPF:
			if ((ctrl ^ d) & 1) dirty |= PF;
			if ((ctrl ^ d) & 0x30) dirty |= BL;
			ctrl = d;
			return;
		case REFP0: case REFP1:
			if ((refp[j] ^ d) & 8) dirty |= P0 << j;
			refp[j] = d & 8;
			return;
		case PF0: case PF1: case PF2:
			if (pfr[r - PF0] != d) pfr[r - PF0] = d, dirty |= PF;
			return;
		case RESP0: case RESP1: case RESM0: case RESM1: case RESBL: {
			int k = r - RESP0, q = x <= 0 ? 3 : (x > 160 ? 160 : x) + 5;		// a player's first pixel comes 5 after; in the blank 3
			if (k > 1)
				q--;														// the others' one earlier
			pos[k] = q >= 160 ? q - 160 : q, dirty |= 1 << k;
			if (x > 0 && k < 4)
				skip |= 1 << k;												// not the ball: it starts at its strobe
			return;
		}
		case GRP0:									// a player's old graphics follow the other's write
			if (grp[0] != d) { grp[0] = d; if (!vd[0]) dirty |= P0; }
			if (old[1] != grp[1]) { old[1] = grp[1]; if (vd[1]) dirty |= P1; }
			return;
		case GRP1:
			if (grp[1] != d) { grp[1] = d; if (!vd[1]) dirty |= P1; }
			if (old[0] != grp[0]) { old[0] = grp[0]; if (vd[0]) dirty |= P0; }
			if (enbo != enb) { enbo = enb; if (vd[2]) dirty |= BL; }
			return;
		case ENAM0: case ENAM1:
			if ((en[j] ^ d) & 2) dirty |= M0 << j;
			en[j] = d;
			return;
		case ENABL:
			if ((enb ^ d) & 2) dirty |= BL;
			enb = d;
			return;
		case HMP0: case HMP1: case HMM0: case HMM1: case HMBL: hm[r - HMP0] = d; return;
		case VDELP0: case VDELP1: vd[j] = d & 1, dirty |= P0 << j; return;
		case VDELBL: vd[2] = d & 1, dirty |= BL; return;
		case RESMP0: case RESMP1:					// let go, the missile stands in its player's middle
			if ((resmp[i] & 2) && !(d & 2)) {
				uint32_t n = nus[i] & 7, q = pos[i] + (n == 5 ? 8 : n == 7 ? 11 : 4);
				pos[2 + i] = q >= 160 ? q - 160 : q;
			}
			resmp[i] = d, dirty |= M0 << i;
			return;
		case HMOVE: hmove(); return;
		case HMCLR: memset(hm, 0, sizeof hm); return;
		case CXCLR: memset(cx, 0, sizeof cx); return;
		}
	}

	// ---- the bus: 13 address lines; bit 12 the cartridge, bit 7 the RIOT (bit 9 its RAM or not), else the TIA
	INL uint32_t rd(uint32_t a)
	{
		T++;
		if (a & 0x1000) {
			const uint8_t *q = v[a << 20 >> 29];
			return q ? q[a & 511] : slow(a);
		}
		if ((a & 0x280) == 0x80)
			return ram[a & 127];
		if (kind >= K_UA)
			outside(a);
		return a & 0x80 ? riot_rd(a) : tia_rd(a);
	}
	NOINL uint32_t read(uint32_t a) { return rd(a); }
	NOINL void write(uint32_t a, uint32_t d)
	{
		T++, bus = d;
		if (a & 0x1000) {
			cwr(a, d);
			return;
		}
		if ((a & 0x280) == 0x80) {
			ram[a & 127] = d;
			return;
		}
		if (kind >= K_3F) {
			if (kind == K_3F && (a & 0x1FFF) < 0x40) {	// Tigervision's: any write to $00-$3F is a bank's number
				uint32_t n = size >> 11;
				bank = d;
				while (bank >= n)
					bank -= n;
				remap();
			}
			if (kind >= K_UA)
				outside(a);
		}
		if (a & 0x80)
			riot_wr(a, d);
		else
			tia_wr(a & 63, d);
	}

	// the 6507 (vcs_core.cpp)
	INL uint32_t fetch(uint32_t a)
	{
		const uint8_t *q = v[a << 20 >> 29];
		if (!q || !(a & 0x1000))
			return read(a);
		T++;
		return q[a & 511];
	}
	uint32_t abs16(uint32_t a), absi(uint32_t a, uint32_t r, uint32_t w), zp16(uint32_t z), indy(uint32_t z, uint32_t r, uint32_t w);
	void run();
};

#endif
