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
 *   - a write takes effect at its bus cycle's end or a clock later, a playfield's at its next pixel; HMOVE by its pulses, also
 *     when HMxx or a strobe comes amid them; a strobe or NUSIZx lets the copy it finds begun go on, RESPx leaves the main copy out
 *     of its line; RSYNC; the collisions the blank hides; the bits of a read that nothing drives; the timer past 0
 * What the TIA, the RIOT and the boards do, down to the cycle, is as Stella 7.0 has it, compared game by game (its bank schemes' byte
 * patterns are used; UPSTREAM.md: what was compared, and what still differs):
 *     Copyright (c) 1995-2024 Bradford W. Mott, Stephen Anthony and the Stella Team, https://github.com/stella-emu/stella (release 7.0),
 *     GNU General Public License v2 or later
 * This program is free software under the GNU General Public License v3.0 (LICENSE, beside this file), without any warranty.
 */
#ifndef __VCS_H__
#define __VCS_H__

#include <string.h>
#include "cvideo.h"
extern "C" {
#include "savekey.h"
}

#define INL		inline __attribute__((always_inline))
#define NOINL	__attribute__((noinline))

// the boards: how a cartridge's banks come into its 4K window ($1000-$1FFF). The last three switch by addresses outside it
enum { K_2K, K_4K, K_F8, K_F6, K_F4, K_FA, K_EF, K_DPC, K_E0, K_E7, K_F0, K_JANE, K_FC, K_FE, K_CV, K_3F, K_UA, K_0840, K_0FA0 };
static const struct { uint8_t at, n, b; } spots[K_0FA0 + 1] = {			// their hotspots in the window: $1F00 + at, how many; the first bank
	{0, 0, 0}, {0, 0, 0}, {0xF8, 2, 1}, {0xF6, 4, 3}, {0xF4, 8, 7}, {0xF8, 3, 2}, {0xE0, 16, 15}, {0xF8, 2, 1},		// a bank each
	{0xE0, 24, 0}, {0xE0, 12, 0}, {0xF0, 1, 15}, {0xF0, 10, 1}, {0xF8, 5, 0} };			// E0, E7, F0, JANE, FC: hot()
// what needs drawing again (dirty, skip): a mask each
enum { P0 = 1, P1 = 2, M0 = 4, M1 = 8, BL = 16, PF = 32 };
static constexpr int NOW = 40;		// now[]'s 0: a copy can have begun in the line before
static constexpr int STAR = 0x7FFFFFFF;	// pulses of an object that never stops: motion()
// the TIA's registers, written
enum { VSYNC, VBLANK, WSYNC, RSYNC, NUSIZ0, NUSIZ1, COLUP0, COLUP1, COLUPF, COLUBK, CTRLPF, REFP0, REFP1, PF0, PF1, PF2,
	RESP0, RESP1, RESM0, RESM1, RESBL, AUDC0, AUDC1, AUDF0, AUDF1, AUDV0, AUDV1, GRP0, GRP1, ENAM0, ENAM1, ENABL,
	HMP0, HMP1, HMM0, HMM1, HMBL, VDELP0, VDELP1, VDELBL, RESMP0, RESMP1, HMOVE, HMCLR, CXCLR };

static const uint8_t more[8] = {1, 3, 5, 7, 9, 1, 13, 1};		// NUSIZ's copies: bit 0 the main one, then 16, 32, 64 pixels on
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
	uint8_t kind, sc, bank, bus;		// the board; its 128 bytes of RAM; the bank; the last byte written, or an operand's
	uint8_t vblank, vsync, ctrl, mirror;	// VBLANK, VSYNC, CTRLPF as written; its bit 0 for this line's right half
	uint8_t dirty, skip;				// masks to make again; those to make again for the next line
	uint8_t rm, used, map[4];			// a colour changed inside this line: the registers taken, code -> register
	uint8_t col[4] __attribute__((aligned(4)));	// COLUBK, COLUPF, COLUP0, COLUP1: a pixel's code, and cv.col's bytes
	uint8_t reg[4] __attribute__((aligned(4)));	// ... with rm: the four registers' colours
	uint8_t fell, frame;				// VSYNC's fall: the frame ends with this line; it has (2: without a VSYNC)
	uint8_t comb;						// an early HMOVE made this line's blank 8 pixels longer (bit 0), the next one's (1)
	uint8_t cut;						// a strobe near the line's end: its copy, not begun in that line, has no rest in the next one (bits 4-7,
										// in that one 0-3)
	uint8_t mov, stars;					// objects the last HMOVE may still move; those it won't stop moving (motion())
	const uint8_t *v[8];				// the window in 512-byte views: address a's byte is v[a >> 9 & 7][a & 511]. NULL: slow()
	int T;								// CPU cycles into the line; inside a bus access: that cycle's end
	uint32_t t0;						// the cycle count at the line's start
	int done, line;						// the line's pixels drawn; the line, from VSYNC's end
	uint32_t hi[5], lo[5];				// the line's codes, two planes, bit 31 of word 0 the leftmost pixel
	uint8_t ram[128];					// the RIOT's
	uint32_t obj[5][5], pf[5];			// the pixels of player 0, 1, missile 0, 1, ball; the playfield's
	// the TIA's other registers: [0], [1] the two players'
	uint8_t nus[2], refp[2], grp[2], old[2], en[2], enb, enbo, vd[3], resmp[2], hm[5], pos[5], pfr[3], lat[2];
	uint8_t cx[8] __attribute__((aligned(4)));	// the collision latches, as read
	uint8_t hold[5] __attribute__((aligned(4)));	// what an HMOVE past the blank moves pos by: at the line's end
	uint8_t now[4] __attribute__((aligned(4))), lim[4];	// after a strobe in this line: the copy begun (255: none), the first pixel for others
	uint32_t mt;						// the last HMOVE's cycle
	uint32_t dump;						// when VBLANK let the paddles' capacitors go
	struct snd_t { uint8_t c, f, v, n, b, p4, p5, d3, d31; uint16_t p9; } ch[2];	// AUDCx, Fx, Vx; the divider, the output, the shift registers
	// the RIOT: ports A and B (output, direction), port B's switches, the timer (its write, its shift, when)
	uint8_t oa, da, ob, db, tval, tsh, tq;		// (tq: by the cycle from the start)
	uint32_t tst;
	skey_t card;						// the memory card on port 2
	// the 6507 between frames
	uint8_t a, x, y, sp, p;
	uint16_t pc;
	// the session's: the first line shown, the hue table (NULL: the colours as they are), PAL and the frames that say otherwise
	int first;
	const uint8_t *hue;
	uint8_t pal, npal;
	uint8_t pot[4], own;				// INPT0-3's lines this frame, as POKEY's counts (vcs_main); own, bits 0-3: a line goes by its own count,
										// else it rests charged; bit 4: Omega Race's, the other way round
	// the cartridge
	const uint16_t *list;
	uintptr_t base;
	uint32_t size;
	const uint8_t *v7;					// $1E00-$1FFF's view while v[7] is NULL, for the hotspots there
	uint8_t e0[3], e7;					// E0's three banks, E7's RAM bank, FC's next bank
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
		case K_UA: case K_0840: case K_0FA0: views(0, 8, b); return;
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
		else if (kind == K_F0)
			bank = (bank + 1) & 15;					// MegaBoy: the next one
		else if (kind == K_JANE) {
			if (k & 6)
				return;
			bank = (k & 1) | k >> 2;				// Tarzan: 0, 1, 8, 9
		} else if (kind == K_FC) {
			if (k < 4)
				return;
			bank = e7 & ((size >> 12) - 1);			// Amiga's: the number cwr() has put together
		} else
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
		} else if (kind == K_FC) {					// $1FF8: a bank's low two bits, $1FF9: the rest (or all of it, too high for that)
			if (o == 0xFF8) e7 = d & 3;
			if (o == 0xFF9) e7 = d * 4 < size >> 12 ? e7 + d * 4 : d;
		} else if (o < (kind == K_FA ? 256 : sc))	// (sc: 128)
			cram[o] = d;
		hot(o);
	}

	// UA, 0840 and 0FA0: any access below the window switches by some of its address lines: $220, $240; $800, $840; $6A0, $6C0
	NOINL void outside(uint32_t a)
	{
		uint32_t b = kind == K_UA ? ((a & 0x1260) >> 5) - 0x11 : kind == K_0840 ? ((a & 0x1840) >> 6) - 0x20 : ((a & 0x16E0) >> 5) - 0x35;
		if (b < 2)
			bank = b, remap();
	}

	// ---- the RIOT (the 6532): two ports and a timer: down one every 2^tsh cycles, the first one a cycle after the write; past 0 every cycle
	int left(uint32_t now) { return (tq ? tval - 256 : tval << tsh) - (int)(now - tst); }
	NOINL uint32_t riot_rd(uint32_t a)
	{
		if (a & 4) {
			uint32_t now = t0 + T - 1;
			int r = left(now);
			if (a & 1)
				return r < 0 ? 0x80 : 0;
			if (r < 0 && (r & 255) != 255)	// ... until it is read (but not in a cycle it passes 0): then by 2^tsh again, its steps where they were
				tval = r, tst = now + ((tst - now) & ((1 << tsh) - 1)), tq = 0;
			return (r < 0 ? r : r >> tsh) & 255;
		}
		uint32_t in = cv.raw[RAW_PORTA];
		switch (a & 3) {
		case 0: return (in << 4 | in >> 4) & (oa | ~da) & card.out;		// SWCHA: the pins, so a stick, or the memory card, pulls an output low too; player 1's high
		case 1: return da;
		case 2: return (ob & db) | (((cv.sw & 0xFC) | (cv.raw[RAW_CONSOL] & 3)) & ~db);	// SWCHB: START is RESET, SELECT SELECT: CONSOL's own bits
		default: return db;
		}
	}
	NOINL void riot_wr(uint32_t a, uint32_t d)
	{
		static const uint8_t sh[4] = {0, 3, 6, 10};
		if (a & 4) {
			if (a & 16) {			// (written in a cycle that passes 0, again every 256: the new one goes by the cycle too, until it is read)
				uint32_t now = t0 + T - 1;
				int r = left(now);
				tq = r < 0 && (r & 255) == 255, tsh = sh[a & 3], tval = d, tst = now;
			}
			return;
		}
		switch (a & 3) {
		case 0: oa = d; break;
		case 1: da = d; break;
		case 2: ob = d; return;			// (games keep flags in the bits without a switch)
		default: db = d; return;
		}
		skey_pins(&card, oa | (uint8_t)~da);
	}

	// ---- the TIA's masks: an object's pixels in a line, made when it changed
	static INL void clear(uint32_t *m) { m[0] = m[1] = m[2] = m[3] = m[4] = 0; }		// (memset is in flash)
	static INL void put(uint32_t *m, uint32_t pat, uint32_t x, uint32_t end = 5)	// pat (bit 31 its first pixel) at pixel x, round the line's
	{																			// end (end 4: not round it)
		uint32_t s = x & 31, i = x >> 5;
		m[i] |= pat >> s;
		if (s && i < end)
			m[i == 4 ? 0 : i + 1] |= pat << (32 - s);
	}
	// NUSIZ's copies of object k (0-3), 0, 16, 32, 64 pixels on. In a line with a strobe: those from lim on, and the one it found begun
	static INL uint32_t wrap(uint32_t x) { return x >= 160 ? x - 160 : x; }
	void copies(int k, uint32_t pat, uint32_t late)
	{
		uint32_t *m = obj[k];
		clear(m);
		if (now[k] < 255) {
			int u = now[k] - NOW + late;
			u < 0 ? put(m, pat << -u, 0) : put(m, pat, wrap(u), 4);		// (-u can be 33: an M0+'s shift by that gives 0)
		}
		for (uint32_t c = more[nus[k & 1] & 7], d = 0; c; c >>= 1, d = d ? d * 2 : 16)
			if (c & 1) {
				uint32_t x = wrap(pos[k] + d);
				if (x >= lim[k] && (x + late < 160 || !lim[k]))
					put(m, pat, wrap(x + late), lim[k] || (!d && (cut >> k & 1)) ? 4 : 5);	// (round the end goes only what the last line began)
			}
	}
	// the first of object k's pixels still to come: the beam's; in the blank the line's first, less the pulses it has coming
	int at(int k) { int x = 3 * T - 68, e = comb & 1 ? 8 : 0; return x > e ? x : e - togo(k, 0); }
	// RESPx, RESMx (to: where that puts it) or NUSIZx (to: 0, d: its value). An object is a counter that starts a copy 5 clocks before
	// its first pixel (a missile's 4): one begun goes on, unless less than 4 clocks into that a strobe times it anew (a player's, less
	// than 2: unless NUSIZx has no such copy); the rest of the line is the new counter's, whose main copy comes round in the next
	NOINL void begun(int k, int to, uint32_t d)
	{
		int x = at(k), b = k > 1 || !to ? 4 : 5, n = nus[k & 1] & 7, w = k > 1 ? 1 << (nus[k & 1] >> 4 & 3) : n == 5 ? 17 : n == 7 ? 33 : 8;
		int u = now[k] < 255 && now[k] - NOW + w > x ? now[k] - NOW : 255;
		for (int c = more[n], o = to || k > 1 ? 15 : more[d & 7], g = 0; c; c >>= 1, o >>= 1, g = g ? g * 2 : 16) {
			int q = wrap(pos[k] + g);
			if (q + w > x + 160)
				q -= 160;							// (from the line before)
			if ((c & 1) && q >= lim[k] - (lim[k] ? 0 : NOW) && q <= x + b && q + w > x && ((o & 1) || q < x + b))
				u = q;
		}
		if (to && k > 1 && u <= x)					// (a missile's 8 or 4 pixels start again, at the half they are in; of 2 the second is lost)
			u = w > 2 ? x - (w == 8 ? (x - u) & 4 : 0) - (3 * T < 68 ? 2 : 0) : u == x ? u + 1 - w : u;
		now[k] = u == 255 ? u : (to && u > x + b - 4 ? to : u) + NOW;
		x += b + 1;
		lim[k] = x > 0 ? x : u != 255, skip |= 1 << k, dirty |= 1 << k;
	}
	// NUSIZx written: a copy of the player that is on its way keeps its size to the end of the pixel it shows (a narrow one's: of the
	// next), then its bits go on in the new one: u, where that size would have begun it; q, n: the clocks since its first pixel
	NOINL void resize(int i, uint32_t d)
	{
		static const uint8_t wide[8] = {0, 0, 0, 0, 0, 1, 0, 2};		// a bit's pixels: 1, 2, 4
		int a = wide[nus[i] & 7], b = wide[d & 7], hb = 3 * T - 68 <= (comb & 1 ? 8 : 0);
		begun(i, 0, d), begun(2 + i, 0, d);
		if (dirty)
			rebuild();
		int u = now[i] - NOW, q = at(i) - u, n = q + 2 - hb;
		nus[i] = d, dirty |= (P0 | M0) << i;
		if (now[i] == 255 || a == b || q < hb - 2)
			return;
		if (a && b)
			n = hb && (q & ((1 << a) - 1)) == 1 ? q : q + 1 + (1 << a) - ((q - 1) & ((1 << a) - 1));
		if (n < 1)
			n = 1;
		int s = (n - (a > 0)) >> a;							// the bit from there on
		if (!hb)
			dirty &= ~(P0 << i), span(u + n), dirty |= P0 << i;
		now[i] = s > 7 ? 255 : now[i] + (((n + (1 << b) - 1) >> b) << b) + 1 - ((s + 1) << b) - (b > 0);
	}
	NOINL void player(int i)
	{
		uint32_t g = vd[i] ? old[i] : grp[i], n = nus[i] & 7;
		if (!g) {
			clear(obj[i]);
			return;
		}
		if (refp[i])
			g = rev4[g & 15] << 4 | rev4[g >> 4];
		if (n == 5)
			g = spread.t[g] * 3, g = (g & 255) << 24 | (g >> 8) << 16;		// double width
		else if (n == 7)
			g = x4[g >> 4] << 16 | x4[g & 15];			// four times
		else
			g <<= 24;
		copies(i, g, n == 5 || n == 7);					// (the wide ones start a pixel late)
	}
	// a missile or the ball (k), 1, 2, 4, 8 pixels wide. A star has its clocks mixed with the pulses: one a pixel before every fourth
	// starts a pixel early and is 2 wide at least, one before that isn't seen
	NOINL void bar(int k, int on, int w)
	{
		int late = 0;
		w = 1 << (w >> 4 & 3);
		if (stars >> k & 1) {
			if ((pos[k] & 3) == 2)
				on = 0;
			if ((pos[k] & 3) == 3 && w < 4)
				late = 159, w = 2;
		}
		uint32_t pat = ~(0xFFFFFFFFu >> w);
		if (!(on & 2))
			clear(obj[k]);
		else if (k < 4)
			copies(k, pat, late);
		else
			clear(obj[4]), put(obj[4], pat, wrap(pos[4] + late));
	}
	NOINL void rebuild()
	{
		uint32_t d = dirty;
		dirty = 0;
		if (d & P0) player(0);
		if (d & P1) player(1);
		if (d & M0) bar(2, en[0] & ~resmp[0], nus[0]);
		if (d & M1) bar(3, en[1] & ~resmp[1], nus[1]);
		if (d & BL) bar(4, vd[2] ? enbo : enb, ctrl);
		if (d & PF) {		// PF0's high half from bit 4, PF1 from bit 7, PF2 from bit 0, four pixels a bit; then again, or mirrored
			uint32_t a = x4[rev4[pfr[0] >> 4]], b = x4[pfr[1] >> 4], c = x4[pfr[1] & 15], e = x4[rev4[pfr[2] & 15]], f = x4[rev4[pfr[2] >> 4]];
			pf[0] = a << 16 | b, pf[1] = c << 16 | e;
			if (mirror) {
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
	// if the line has pixels of code c so far (4: in any case), the registers are shared out from here on
	NOINL void share(int c)
	{
		uint32_t o[5] = {0, 0, 0, 0, 1};
		for (int w = 0, n = done; n > 0; w++, n -= 32) {
			uint32_t h = hi[w], l = lo[w], val = n < 32 ? ~(0xFFFFFFFFu >> n) : 0xFFFFFFFFu;
			o[0] |= val & ~(h | l), o[1] |= l & ~h, o[2] |= h & ~l, o[3] |= h & l;
		}
		if (!o[c])
			return;
		rm = 1, used = 0;
		for (int k = 0; k < 4; k++) {
			map[k] = k, reg[k] = col[k] & 0xFE;
			if (o[k])
				used |= 1 << k;
		}
	}
	void colour(int c, uint32_t d)					// a colour register written: the pixels before it keep the old one
	{
		if (!rm && done > 0 && done < 160 && ((col[c] ^ d) & 0xFE) && !(vblank & 2))
			share(c);
		col[c] = d;
	}
	NOINL void blank(uint32_t on)					// VBLANK's bit 1 changed amid the line: what it blanks is black
	{
		if (!on) {									// all so far (with rm it was on before that: then black to the end)
			if (!rm)
				share(4), reg[0] = 0;
			return;
		}
		if (!rm)
			share(4);
		uint32_t b = col[0], w = done >> 5, val = 0xFFFFFFFFu >> (done & 31);
		for (col[0] = 0; w < 5; w++, val = 0xFFFFFFFFu) {
			uint32_t h = 0, l = 0;
			take(h, l, val);
			hi[w] |= h, lo[w] |= l;
		}
		col[0] = b, done = 160;
	}

	// pixels of the objects and the field that fall together
	INL void hits(uint32_t p0, uint32_t p1, uint32_t m0, uint32_t m1, uint32_t bl, uint32_t f)
	{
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
			return;							// (the planes stay 0; a line blanked from end to end is black)
		if (dirty)
			rebuild();
		uint32_t w = x0 >> 5, we = (x - 1) >> 5, val = 0xFFFFFFFFu >> (x0 & 31);
		do {
			if (w == we)
				val &= 0xFFFFFFFFu << (31 - ((x - 1) & 31));
			uint32_t p0 = obj[0][w], p1 = obj[1][w], m0 = obj[2][w], m1 = obj[3][w], bl = obj[4][w], f = pf[w] & val, h, l;
			uint32_t left = w < 2 ? 0xFFFFFFFFu : w > 2 ? 0 : 0xFFFF0000;		// the picture's left half
			uint32_t see = comb & 1 && !w ? val & 0x00FFFFFF : val;					// no object in a longer blank's 8 pixels
			if ((p0 | p1 | m0 | m1 | bl) & see) {
				p0 &= see, p1 &= see, m0 &= see, m1 &= see, bl &= see;
				hits(p0, p1, m0, m1, bl, f);
				p0 |= m0, p1 = (p1 | m1) & ~p0, h = p0 | p1;
				if (ctrl & 4)						// the field and the ball over the players
					f |= bl, h &= ~f, l = f | p1;
				else if (ctrl & 2)					// score: the field in player 0's colour on the left, player 1's on the right, and as
					f &= ~p0, h |= f, l = (p1 & ~(f & left)) | (f & ~left) | (bl & ~h);		// high as that player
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
		switch (c.c) {
		case 2: case 6: case 10: case 14:		// clocked twice in 31, 18 and 13 apart
			if (++c.d31 > 30)
				c.d31 = 0;
			if (c.d31 && c.d31 != 18)
				return;
			break;
		case 3: case 15:						// by the 5 bits' ones
			if (!poly5(c))
				return;
		}
		if (c.c >= 12) {						// the last four at a third of that
			if (++c.d3 < 3)
				return;
			c.d3 = 0;
		}
		switch (c.c) {
		case 0: case 11: c.b = 1; return;
		case 1: case 2: case 3: c.b = poly4(c); return;
		case 6: case 10: c.b = c.d31 < 18; return;
		case 7: c.b = !poly5(c); return;
		case 8: c.p9 = (c.p9 << 1 | ((c.p9 >> 8 ^ c.p9 >> 4) & 1)) & 511, c.b = c.p9 & 1; return;
		case 9: c.b = poly5(c); return;
		default: c.b ^= 1;						// 4, 5, 12 to 15
		}
	}

	// ---- the line's end (T at 76 or a few past it)
	NOINL void eol()
	{
		span(160);
		done = 0;
		uint32_t y = line - first;						// this line's row of the picture; a blanked one stays black
		if (y < cv.ny && (!(vblank & 2) || rm)) {
			y += cv.y0;
			uint32_t *o = (uint32_t *)cv_row(y), c = *(uint32_t *)(rm ? reg : col) & 0xFEFEFEFE;
			if (comb & 1) {								// the longer blank's 8 pixels are black: the code of a black this line has, else of
				uint32_t e[4] = {0, 0, 0, 0}, v = 0x00FFFFFF, k = 0;		// a colour it doesn't show (all four shown: they stay as they are)
				for (int w = 0; w < 5; w++, v = 0xFFFFFFFF) {
					uint32_t h = hi[w], l = lo[w];
					e[0] |= v & ~(h | l), e[1] |= v & l & ~h, e[2] |= v & h & ~l, e[3] |= v & h & l;
				}
				while (k < 4 && (c >> 8 * k & 255)) k++;
				if (k == 4)
					for (k = 0; k < 4 && e[k]; k++);
				if (k < 4) {
					c &= ~(255u << 8 * k), hi[0] &= 0x00FFFFFF, lo[0] &= 0x00FFFFFF;
					if (k & 2) hi[0] |= 0xFF000000;
					if (k & 1) lo[0] |= 0xFF000000;
				}
			}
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
		if (skip | cut)
			dirty |= skip | (cut & 15), cut >>= 4, skip = 0, *(uint32_t *)now = 0xFFFFFFFF, *(uint32_t *)lim = 0;
		if ((mirror ^ ctrl) & 1)
			mirror ^= 1, dirty |= PF;
		comb >>= 1;
		for (int i = 0; stars >> i; i++)				// a blank's 17 pulses
			if (stars >> i & 1)
				move(i, -17);
		if (*(uint32_t *)hold | hold[4])
			for (int i = 0; i < 5; i++)
				if (hold[i])
					pos[i] = wrap(pos[i] + hold[i]), hold[i] = 0, dirty |= 1 << i;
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
		if (fell || ++line >= 330)						// (no VSYNC, as while RESET is held in many: a frame all the same, for ESC
			frame = 2 - fell, fell = line = 0;			// and the sound)
	}

	// ---- the TIA's registers
	NOINL uint32_t tia_rd(uint32_t a)
	{
		uint32_t r = a & 15, n = bus & 63;				// bits 0-5 aren't driven: the bus's last byte, mostly the operand's last
		if (r < 8) {
			upto(0);
			return cx[r] | n;
		}
		if (r < 12) {		// INPT0-3, a line charging since VBLANK let it go: 228 counts of POKEY's (a line each) are 380 lines here;
			uint32_t p = pot[r & 3];	// 228 itself, a line held to ground or with nothing on it: never
			return (p < VPAD_POT_OPEN && !(vblank & 0x80) && t0 + T - dump > p * 127 ? 0x80 : 0) | n;
		}
		if (r < 14)			// INPT4-5, the fire buttons, latched if VBLANK bit 6 says so
			return ((vblank & 0x40) ? lat[r - 12] : cv.raw[RAW_TRIG0 + r - 12] << 7) | n;
		return n;
	}
	// ---- HMOVE: 6 to 9 clocks after it a pulse every four, 0 to 15 an object (hm: HMxx >> 4 ^ 8), each moves it a pixel left, but only in
	// the blank: what is left of this line's, and the next line's. An early one makes the blank 8 pixels longer, so all stand 8
	// further right and HMxx 0 is no motion; from cycle 55 on an object moves without that, up to 15 left. No object is in the
	// 8 pixels, and they are black if a register is free for it (eol)
	int pulse0() { return (3 * (int)(mt - t0) + 9) & ~3; }				// the first one, in clocks from this line's start
	int pulses(int m, int n)											// of number m to n - 1 those that move
	{
		int at = pulse0(), b = ((comb & 1 ? 76 : 68) - at) / 4, a = (228 - at) / 4;
		if (n == STAR)
			n = a;														// (all to this line's end; the next line's: eol)
		return (n < b ? n : b) - (m < b ? m : b) + (n > a ? n : a) - (m > a ? m : a);
	}
	NOINL int togo(int i, int c)												// those still to come for object i, c clocks from now on
	{
		int m = (3 * T + 3 + c - pulse0()) >> 2, n = stars >> i & 1 ? STAR : hm[i];
		return (mov >> i & 1) && m < n ? pulses(m, n) : 0;
	}
	void move(int i, int d)													// (past the blank it is for the next line: hold)
	{
		int now = T <= (comb & 1 ? 25 : 22);
		uint8_t &p = now ? pos[i] : hold[i];
		int x = p + d;
		if (d)
			p = x < 0 ? x + 160 : x >= 160 ? x - 160 : x, dirty |= now << i;
	}
	NOINL void hmove()
	{
		int c = T <= 20 ? 1 : T == 75 ? 2 : 0, d = c & ~comb ? 8 : 0;	// (75: so late that it is an early one of the next line)
		if (stars || t0 + T - mt < 24)
			for (int i = 0; i < 5; i++)
				move(i, togo(i, 6));									// the last one's pulses end here
		comb |= c, mt = t0 + T, mov = 31, stars = 0;
		if (dirty)
			rebuild();
		uint32_t s[5], w = 0;		// A pulse is a clock like a pixel's: the first pixels of the line as it was go by in the blank, unseen, but they
		for (int i = 0; i < 5; i++) {							// collide (bit 31 what the last line ended with, then a bit a pulse); one that has
			int n = pulses(0, hm[i]);							// stopped stays as it is; the field is off
			uint32_t q = (obj[i][0] >> 1 | obj[i][4] << 31) >> (31 - n);
			s[i] = ((q + (q & 1)) << (31 - n)) - (q & 1), w |= 0x7FFFFFFF & ~(0x7FFFFFFFu >> n);
			move(i, d - n);
		}
		if (!(vblank & 2))
			hits(s[0] & w, s[1] & w, s[2] & w, s[3] & w, s[4] & w, 0);
	}
	// HMxx written, two clocks from now. An object stops at the pulse with its number: one still on its way gets the new number, and if
	// that has passed, it never stops: 17 pixels a line, Cosmic Ark's stars (the pulses are counted to 15, then all are number 0)
	NOINL void motion(int i, int n)
	{
		int m = (3 * T + 5 - pulse0()) >> 2, o = stars >> i & 1 ? STAR : hm[i], b = 1 << i;
		hm[i] = n;
		if (m > o)
			mov &= ~b;
		if (!(mov & b))
			return;
		stars = n < m && n ? stars | b : stars & ~b, dirty |= b;
		move(i, pulses(m, o) - pulses(m, n >= m ? n : n ? STAR : m > 16 ? m : 16));
	}
	// a write, at its bus cycle's end: the pixels before it with the registers as they were, then the register
	NOINL void tia_wr(uint32_t r, uint32_t d)
	{
		if (r == WSYNC) {								// the 6507 stops until the line's end: the next one's, if this instruction
			if (T > 76)									// already ran past it
				eol();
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
		static const uint8_t pfd[4] = {4, 5, 2, 3};		// the playfield's: at its next pixel, for the write's phase
		if (r - PF0 < 3)
			upto(pfd[T & 3]);
		else
			upto(r - GRP0 <= ENABL - GRP0 || r - REFP0 < 2 || r == VBLANK);		// these a clock later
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
			if (((vblank ^ d) & 2) && done > 0)
				blank(d & 2);
			vblank = d;
			return;
		case RSYNC:										// the line's counter to its end: a cycle later the next one starts, the rest of this
			upto(3);										// one is black, and the objects' counters haven't gone round
			for (int k = 0; x > 0 && k < 5; k++)
				move(k, -x - 3);
			if (!(vblank & 2))
				blank(1);
			done = 160, t0 += T - 75, T = 75;
			return;
		case NUSIZ0: case NUSIZ1:
			if (nus[i] != d)
				resize(i, d);
			return;
		case COLUP0: case COLUP1: colour(2 + i, d); return;
		case COLUPF: colour(1, d); return;
		case COLUBK: colour(0, d); return;
		case CTRLPF:
			if (done <= 80 && ((mirror ^ d) & 1)) mirror = d & 1, dirty |= PF;		// (mirrored or not: taken at the middle)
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
			int k = r - RESP0, blank = comb & 1 ? 8 : 0, q = x + 5 > blank + 3 ? x + 5 : blank + 3;		// a player's first pixel
			if (k > 1)
				q--;									// the others' one earlier
			q = wrap(q);
			if (k < 4)									// (the ball starts at its strobe)
				begun(k, q, 0);
			pos[k] = q, hold[k] = 0, dirty |= 1 << k;
			if (q > 126 && k < 4 && now[k] != q + NOW)
				cut |= 16 << k;
			move(k, -togo(k, 0));							// (HMOVE under way: it moves from there)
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
		case HMP0: case HMP1: case HMM0: case HMM1: case HMBL: motion(r - HMP0, d >> 4 ^ 8); return;
		case VDELP0: case VDELP1: vd[j] = d & 1, dirty |= P0 << j; return;
		case VDELBL: vd[2] = d & 1, dirty |= BL; return;
		case RESMP0: case RESMP1:					// let go, the missile stands in its player's middle
			if ((resmp[i] & 2) && !(d & 2)) {
				uint32_t n = nus[i] & 7;
				pos[2 + i] = wrap(pos[i] + (n == 5 ? 7 : n == 7 ? 11 : 4)), hold[2 + i] = hold[i], move(2 + i, togo(i, 0) - togo(2 + i, 0));
			}
			resmp[i] = d, dirty |= M0 << i;
			return;
		case HMOVE: hmove(); return;
		case HMCLR: for (int k = 0; k < 5; k++) motion(k, 8); return;
		case CXCLR: ((uint32_t *)cx)[0] = ((uint32_t *)cx)[1] = 0; return;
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
			return bus = read(a);
		T++;
		return q[a & 511];
	}
	uint32_t abs16(uint32_t a), absi(uint32_t a, uint32_t r, uint32_t w), zp16(uint32_t z), indy(uint32_t z, uint32_t r, uint32_t w);
	void run();
};

#endif
