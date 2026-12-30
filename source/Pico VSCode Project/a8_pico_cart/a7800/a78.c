/* a78.c - the Atari 7800 of an .A78 session (a78.h): the 6502 on the cart's sectors, MARIA by lines, the RIOT, the TIA's two voices, the boards, and a
   field of it for the Atari's chips.
 *
 * It follows Pi7800, an Atari 7800 emulator for the Raspberry Pi Pico:
 *     Copyright (C) 2026 Ivan Vettori, https://github.com/ivanvddr/Pi7800 (97ee64f), GNU General Public License v3.0
 * Our own code in its shape, sized for the cart; what differs from Pi7800:
 *   - the 6502 is the cart's own (a5200/cpu52.h); the ROM stays in flash, read in place through 512 views of 128 bytes
 *   - MARIA's cells are written a byte's four or two at once, by words; objects off the screen only cost their time
 *   - the picture goes to ANTIC mode E's bytes, players and register writes inside the line (a78_pic.c), the sound to POKEY, a level a line and voice
 *   - the blank begins at scan line 258, a line earlier, and the 6502 has 7 cycles of a line before MARIA's DMA, a line's colours being those of then (MAME, ProSystem)
 *   - a sprite's position is 8 bits, as the chip has it; the RIOT's interrupt isn't wired; a timer is read at the instruction's end
 * This program is free software under the GNU General Public License v3.0 (LICENSE, beside this file), without any warranty. */
#include "a78.h"
#include "save.h"
#include <string.h>
#define NOINL	__attribute__((noinline))
#define S		S7
#define mem		(ram7 + 0x800)		/* the zero page and the stack: $2000-$21FF's bytes, by cpu52.h's name */
a78_t S7; u8 ram7[0x1000], cram7[0x4000];
static const u8 *rp[512];			/* address a's byte is rp[a >> 7][a]; 0: the chips, io_rd. 128 bytes, for a file's header puts its 512-byte sectors that much out of step with the banks */
static u8 none[128], bb[4];			/* an open bus; an instruction across two views' border */
static const u16 *secs; static uintptr_t flash;

/* ---- memory ---- */
static void NOINL map(int at, u32 o, int n)		/* n bytes of the ROM from o on, seen at at */
{
	o += S.hdr; const u8 **r = rp + (at >> 7);
	for (n >>= 7; n; n--, at += 128, o += 128) *r++ = (const u8 *)(flash + (secs[o >> 9] << 9) + (o & 511)) - at;
	S.vs = 0;		/* the program may stand in it */
}
static inline u32 fb(u32 a) { const u8 *r = rp[a >> 7]; return r ? r[a] : a < 0x200 && a & 0xC0 ? mem[a] : 0; }
static void NOINL board(u32 a, u32 v)			/* a write to the cartridge: its banks, 16K each */
{
	if (S.type & B_ACT) { if (a - 0xFF80 < 8) map(0xA000, (a & 7) << 14, 0x4000); }			/* (fixed: 6 and 7, their halves changed over) */
	else if (S.type & B_ABS) { if (a == 0x8000) map(0x4000, v & 1 ? 0 : 0x4000, 0x4000); }
	else if (S.type & B_SG && a - 0x8000 < 0x4000) { int more = (S.type & B_ROM4) != 0; v = v % (S.banks - more) + more; if (v != S.bank) S.bank = v, map(0x8000, v << 14, 0x4000); }
}
static void NOINL view(void)		/* the 128 bytes the program is in. An instruction that may leave them (its last two bytes) comes from bb, and the next one looks again */
{
	u32 a = S.pc, o = a & 127; const u8 *r = rp[a >> 7]; if (!r) r = mem;		/* (page 0-1; nothing runs in the chips) */
	S.b = r; S.vs = r + (a - o);
	if (o >= 126) { for (o = 0; o < 3; o++) bb[o] = fb((a + o) & 0xFFFF); S.b = bb - a; S.vs = 0; }
}

/* ---- the 6502 ---- its accesses are calls: written out at every opcode they were 15K more, for 0.4 ms a field */
#define CPU_MEM
static u32 io_rd(u32 a); static void io_wr(u32 a, u32 v);
static u32 NOINL rdm(u32 a, int x) { const u8 *r = rp[a >> 7]; if (r) return r[a]; S.x = x; return io_rd(a); }
static int NOINL wrm(u32 a, u32 v, int x) { if (a - 0x1800 < 0x1000) { ram7[a - 0x1800] = v; return x; } S.x = x; io_wr(a, v); return S.x; }
#define JUMP(t)	do { S.pc = (t) & 0xFFFF; view(); b = S.b; p = b + S.pc; } while (0)
#define ZR(a)	((a) >= 0x40 ? mem[a] : rdm(a, x))
#define ZW(a, v)	do { if ((a) >= 0x40) mem[a] = (v); else x = wrm(a, v, x); } while (0)
#define EDGE	if ((u32)(p - S.vs) >= 126) goto edge;
#define OLDW(ad, d)
#define TAKEN	{ const u8 *q = p + 1; p = q + (s8)*p; x++; if (((p - b) ^ (q - b)) & ~255) x++; } NEXT;
#define VEC(v)	(fb(v) | fb((v) + 1) << 8)
#define IRQCHK()
#define RD(a)	rdm(a, x)
#define WR(a, v)	x = wrm(a, v, x)
#include "../a5200/cpu52.h"

/* seldom read, so from flash, the RAM set is full: a paddle's INPT, high 380 lines after VBLANK let it go at 228 counts, as the 2600's; and (i 10) POKEY's RANDOM, its table there too */
static u32 AT_START a78_far(u32 i)
{
	if (i > 15) { i -= 24; return S.pot[i] ? !S.dump && NOW() - S.tp > S.pot[i] * 190u ? 0x80 : 0 : S.in[8 + i]; }
	i = NOW(); i = (i & 0x1FFFF) + (i >> 17); i = (i & 0x1FFFF) + (i >> 17); if (i >= 0x1FFFF) i -= 0x1FFFF; return (u8)(poly17[i >> 3] >> (i & 7) | poly17[(i >> 3) + 1] << (8 - (i & 7)));
}
static u32 NOINL io_rd(u32 a)
{
	if (a < 0x200) { u32 l = a & 255; if (l >= 0x40) return mem[a]; if (l >= 0x20) return l == 0x28 ? S.vb : S.reg[l - 32];
		return (l & 12) == 8 ? a78_far(l | 16) : S.in[l & 15]; }
	if (a < 0x400) {
		if ((a & 0x280) != 0x280) return 0xFF;
		if (!(a & 4)) return a & 1 ? 0 : a & 2 ? S.swchb : S.swcha;
		u32 e = (NOW() - S.tt) & 0x3FFFFFFF, k = e >> S.tsh;
		if (a & 1) return k > S.tv && !S.tread ? 0x80 : 0;
		S.tread = 1; return k <= S.tv ? S.tv - k : (u8)(0xFF - (e - ((S.tv + 1) << S.tsh)));		/* past 0 it counts cycles */
	}
	a &= 15; return a < 8 ? 228 : a == 10 ? a78_far(a) : a == 8 || a == 13 ? 0 : 0xFF;		/* the cartridge's POKEY */
}
static void NOINL io_wr(u32 a, u32 v)
{
	if (a < 0x200) { u32 l = a & 255;
		if (l >= 0x40) { mem[a] = v; return; }
		if (l >= 0x20) { S.reg[l - 32] = v; S.newcol = 1; if (l == 0x24) S.ws = 1, S.lim = 0; return; }		/* WSYNC: to the line's end */
		if (l == 1) a78_port(a, v);
		if (l >= 0x15 && l <= 0x1A) { u8 *r = &S.ch[~l & 1].c; r[l < 0x17 ? 0 : l < 0x19 ? 1 : 2] = v & (l < 0x17 || l > 0x18 ? 15 : 31); }
		return; }
	if (a < 0x400) { static const u8 sh[4] = { 0, 3, 6, 10 }; if ((a & 0x294) == 0x294) S.tsh = sh[a & 3], S.tv = v, S.tt = NOW(), S.tread = 0; else if ((a & 0x286) == 0x280) a78_port(a, v); return; }
	if (a >= 0x4000 ? S.type & B_P4000 && a < 0x8000 : S.type & B_P450 && a >> 4 == 0x45) { a &= 15; S.pk[a] = v; S.pkn |= 1 << a; return; }
	if (a < 0x4000) return;
	if (S.type & B_RAM && a < 0x8000) cram7[a - 0x4000] = v; else board(a, v);
}

/* ---- MARIA ---- */
static u32 cells[65];				/* a line: 160 cells of a byte, palette * 4 + colour, 0 the background; a position is 8 bits, so 256, and a word more */
#define CELL	((u8 *)cells)
static u32 sp4[256];				/* a byte's four pixels as four cells */
static void NOINL entry(void)		/* the zone S.dll is at. Its DLI comes now: with the last line of the zone before, the first one's with its own first line */
{
	u32 f = fb(S.dll); S.hole = f & 0x60; S.off = f & 15; S.left = S.off + 1; S.dli = f >> 7;
}
static inline int holey(u32 a) { return a & 0x8000 && ((S.hole & 0x40 && a & 0x1000) || (S.hole & 0x20 && a & 0x800)); }
#define PUT(at, m, v)	do { u32 h_ = (at), w_ = h_ >> 2, s_ = (h_ & 3) * 8; cells[w_] = (cells[w_] & ~((m) << s_)) | (v) << s_; if (s_) { s_ = 32 - s_; w_ = (w_ + 1) & 63; cells[w_] = (cells[w_] & ~((m) >> s_)) | (v) >> s_; } } while (0)
/* the same where nothing wraps: t the word, s the shift in it. d's cells that aren't 0 */
#define MASK4(d, pal)	u32 d_ = (d), m_ = (d_ | d_ >> 1) & 0x01010101; m_ = (m_ << 8) - m_; d_ = (d_ | (pal)) & m_
#define PUT0(t, d, pal)	do { MASK4(d, pal); (t)[0] = ((t)[0] & ~m_) | d_; } while (0)
#define PUT4(t, s, d, pal)	do { MASK4(d, pal); (t)[0] = ((t)[0] & ~(m_ << (s))) | d_ << (s); (t)[1] = ((t)[1] & ~(m_ >> (32 - (s)))) | d_ >> (32 - (s)); } while (0)
#pragma GCC push_options
#pragma GCC optimize("O2")		/* (the file is built for size: the 6502 is 9K more at -O2, and no faster to speak of) */
/* a line's list: what it costs in MARIA's clocks (the Software Guide's appendix 3), and, if it is to be seen, its cells */
static int NOINL list(int draw)
{
	int cost = 0, k = S.reg[0x1C]; u32 p = fb((S.dll + 1) & 0xFFFF) << 8 | fb((S.dll + 2) & 0xFFFF), full = k & 4 ? ~0u : 0; k &= 16;		/* kangaroo: colour 0 is the background, not a hole; k: characters of two bytes */
	for (int n = 128; n; n--) {
		u8 t[5]; const u8 *q = rp[p >> 7]; if (q && (p & 127) < 123) q += p; else { for (int i = 0; i < 5; i++) t[i] = fb((p + i) & 0xFFFF); q = t; }
		u32 f = q[1], a = q[0] | q[2] << 8, h, w, pal, chr = 0;
		if (!(f & 0x5F)) break;
		if (f & 31) cost += 8, pal = f >> 5, w = 32 - (f & 31), h = q[3], p += 4;
		else cost += 10, pal = q[3] >> 5, w = 32 - (q[3] & 31), h = q[4], S.wmode = f >> 7, chr = f & 32, p += 5;
		p &= 0xFFFF;
		int see = draw && (h < 160 || h + (w << (S.wmode ? 1 : 2) << (chr && k ? 1 : 0)) > 256);
		pal *= 0x04040404; if (S.wmode) pal &= 0x1010;
		if (chr) {
			u32 g = ((S.reg[0x14] + S.off) & 255) << 8; int c = k ? 9 : 6;
			if (holey(g)) { cost += c; continue; }
			cost += c * w; if (!see) continue;
			for (; w; w--, a++) { u32 at = g | fb(a & 0xFFFF);
				for (int i = 0; i < (k ? 2 : 1); i++, at++) { u32 d = fb(at & 0xFFFF);
					if (S.wmode) { d = (d & 0x0C) | d >> 6 | (d & 3) << 10 | (d & 0x30) << 4; u32 m = d | d >> 1; m = ((m | m >> 2) & 0x101) * 255; d = (d | pal) & m; m |= full & 0xFFFF; PUT(h, m, d); h = (h + 2) & 255; }
					else if (!full && h < 249) { if (d) { u32 *t = cells + (h >> 2); int s = (h & 3) * 8; if (s) PUT4(t, s, sp4[d], pal); else PUT0(t, sp4[d], pal); } h += 4; }
					else { d = sp4[d]; u32 m = ((d | d >> 1) & 0x01010101) * 255; d = (d | pal) & m; m |= full; PUT(h, m, d); h = (h + 4) & 255; } } }
			continue;
		}
		a = (a + (S.off << 8)) & 0xFFFF;
		while (w) {			/* 128 bytes at most lie together */
			u32 c = 128 - (a & 127); if (c > w) c = w;
			w -= c;
			if (holey(a)) { cost += 3; if (w && !holey((a + c) & 0xFFFF)) { a = (a + c) & 0xFFFF; continue; } break; }		/* (what is left lies in the hole too) */
			cost += 3 * c; q = rp[a >> 7]; if (!q) q = a < 0x200 && a & 0xC0 ? mem : 0; if (q) q += a; a = (a + c) & 0xFFFF;
			if (!see || !q) { h += c << (S.wmode ? 1 : 2); h &= 255; continue; }
			if (S.wmode && !full && h + 2 * c < 257) { u8 *t = CELL + h; h = (h + 2 * c) & 255; u32 l = pal & 255;		/* two cells a byte: palette bits 3-2 and 1-0, colour bits 7-6 and 5-4; colour 0 of a palette hides too, as the background */
				for (; c; c--, t += 2) { u32 d = *q++; if (d & 0xCC) t[0] = (d & 12) | d >> 6 | l; if (d & 0x33) t[1] = (d & 3) << 2 | (d >> 4 & 3) | l; } }
			else if (S.wmode) for (; c; c--, h = (h + 2) & 255) { u32 d = *q++; if (!(d | full)) continue; d = (d & 0x0C) | d >> 6 | (d & 3) << 10 | (d & 0x30) << 4; u32 m = d | d >> 1; m = ((m | m >> 2) & 0x101) * 255; d = (d | pal) & m; m |= full & 0xFFFF; PUT(h, m, d); }
			else if (!full && h + 4 * c < 253) { u32 *t = cells + (h >> 2); int s = (h & 3) * 8; h += 4 * c;		/* (most of what is drawn) */
				if (!s) { for (; c; c--, t++) { u32 d = *q++; if (d) PUT0(t, sp4[d], pal); } }
				else for (; c; c--, t++) { u32 d = *q++; if (d) PUT4(t, s, sp4[d], pal); } }
			else for (; c; c--, h = (h + 4) & 255) { u32 d = *q++; if (!(d | full)) continue; d = sp4[d]; u32 m = ((d | d >> 1) & 0x01010101) * 255; d = (d | pal) & m; m |= full; PUT(h, m, d); }
		}
	}
	return cost;
}
#pragma GCC pop_options
/* a line of the display. The clocks its DMA takes from the 6502 */
static int maria(int draw)
{
	S.dli = 0;
	if (draw) memset(cells, 0, 160);
	if ((S.reg[0x1C] & 0x60) != 0x40) return 0;		/* the DMA off: the background, and the zones wait */
	int cost = 16;
	if (S.pend) S.pend = 0, S.dll = S.reg[0x0C] << 8 | S.reg[0x10], entry();
	if (S.first) S.first = 0, cost += 8;
	if (S.left == 1) cost += 8;
	cost += list(draw);
	if (--S.left == 0) S.dll += 3, entry(); else S.off--;
	return cost;
}

/* ---- the TIA's sound: a voice's divider, then what AUDC makes of its 4, 5 and 9 bit shift registers. As the 2600's (vcs/vcs.h) */
static int poly4(int i) { u32 r = S.ch[i].p4; r = (r << 1 | ((r >> 3 ^ r >> 2) & 1)) & 15; S.ch[i].p4 = r; return r & 1; }
static int poly5(int i) { u32 r = S.ch[i].p5; r = (r << 1 | ((r >> 4 ^ r >> 2) & 1)) & 31; S.ch[i].p5 = r; return r & 1; }
static void NOINL tick(int i)
{
	__typeof__(S.ch[0]) *c = &S.ch[i]; int k = c->c;
	if (c->n < c->f) { c->n++; return; }
	c->n = 0;
	if ((k & 3) == 2) { if (++c->d31 > 30) c->d31 = 0; if (c->d31 && c->d31 != 18) return; }		/* clocked twice in 31, 18 and 13 apart */
	else if ((k == 3 || k == 15) && !poly5(i)) return;
	if (k >= 12) { if (++c->d3 < 3) return; c->d3 = 0; }
	switch (k) {
	case 0: case 11: c->b = 1; return;
	case 1: case 2: case 3: c->b = poly4(i); return;
	case 6: case 10: c->b = c->d31 < 18; return;
	case 7: c->b = !poly5(i); return;
	case 8: c->p9 = (c->p9 << 1 | ((c->p9 >> 8 ^ c->p9 >> 4) & 1)) & 511; c->b = c->p9 & 1; return;
	case 9: c->b = poly5(i); return;
	default: c->b ^= 1; }
}

/* ---- a line of the machine: MARIA's DMA for it, the 6502 to its end, then the 7 cycles that has of the next one before that one's DMA. A colour written in those is the one of the line built
   here: the TV shows it one line later. And between the end of the blank and the first line's interrupt a program gets a few instructions done: Xenophobe counts on it (as MAME and ProSystem) ---- */
static void NOINL mline(int draw)
{
	int r = S.sl - 16, end = S.nl - 20, dma = 0;		/* scan lines 16-257: from 258 on it is the blank (as they have it too; Robotron looks for it there) */
	if (r >= 0 && r < end) { if (!r) S.first = S.pend = 1; dma = maria(draw); if (S.dli) S.nmi = 1; }
	else if (draw) memset(cells, 0, 160);
	int lim = 454 - (dma > 414 ? 414 : dma) - S.carry, n = (lim + 3) >> 2;
	if (!S.ws && lim > S.x * 4) { if (S.nmi) S.nmi = 0, nmi(); run(n, n); }
	S.carry = S.ws ? 0 : S.x * 4 - lim; S.x = S.ws = 0; S.lt += 454; S.t0 = S.lt + S.carry;
	if (++S.sl == S.nl) S.sl = 0;
	r = S.sl - 16; S.vb = r >= 0 && r < end ? 0 : 0x80;
	if (S.nmi) S.nmi = 0, nmi();		/* (one that came while WSYNC held the 6502) */
	n = (31 - S.carry) >> 2; if (n > 0) run(n, n);
}

/* ---- a field ---- */
#define ROOM	S.room
#define ROOMZ	((int)(z - e) * 5 + 14)
#define IDLEW	S.m->a106
#include "../a5200/stream52.h"
#define SCREEN	0x800			/* the screen bytes: 40 a line, from $8800 on; a line that would cross 4K starts there (ANTIC's counter stays in them): lines 0, 51, 153. None on $9FFC */
static struct { ev_t ev[NEV]; int en, x0p; const lmap_t *m; } N;		/* the next line's part of S */
/* POKEY's writes of this line, at one place in it: the blank's start. A TIA voice's level is that of POKEY's voice vo, volume only (its game leaves it silent:
   voices() picks it); then one of the cartridge's own POKEY's registers. A pause: no volume */
static void NOINL sound(int t0)
{
	int n = 0;
	for (int i = 0; i < 2; i++) { int b = S.ch[i].b; tick(i); b += S.ch[i].b; tick(i);		/* a voice ticks twice a line: its level the mean of the two halves */
		int v = S.mute ? 0 : (b * S.ch[i].v + 1) >> 1; if (v != S.lv[i] && S.vo[i] < 4) { S.lv[i] = v; ev_t *e = &N.ev[N.en++]; e->x = t0 + 6 * ++n; e->r = 49 + 2 * S.vo[i]; e->v = 0x10 | v; } }
	if (S.pkn && !n) { int r = 0; while (!(S.pkn >> r & 1)) r++; S.pkn &= ~(1 << r); int v = S.pk[r]; if (r < 8 && r & 1) { if (S.mute) v &= 0xF0; if (S.vo[0] * 2 + 1 == r || S.vo[1] * 2 + 1 == r) { if (!(v & 15)) return; if (S.vo[0] * 2 + 1 == r) S.vo[0] = 9; else S.vo[1] = 9; } }
		if (r < 9) { ev_t *e = &N.ev[N.en++]; e->x = t0 + 6; e->r = 48 + r; e->v = v; } }
}
/* the TIA's voices on POKEY: two that the cartridge's POKEY (if there is one) leaves silent; once a field */
static void voices(void)
{
	for (int i = 0; i < 2; i++) if (S.vo[i] > 3) for (int k = 0; k < 4; k++) if (!(S.pk[2 * k + 1] & 15) && S.vo[!i] != k) { S.vo[i] = k; S.lv[i] = 255; break; }
}
/* a line y of ANTIC's (its 7800 line is S.sl) is planned in N, then the one before it goes into the stream: the wait at its end is the place for the stream's
   way to its next page (3 cycles, which a line full of writes hasn't got), and must know what this one needs */
static void flush(void)
{
	S.room = N.en * 5 + 14; if (S.line >= 0) emit_line();
	S.en = N.en; memcpy(S.ev, N.ev, N.en * sizeof(ev_t)); S.m = N.m; S.x0p = N.x0p; S.line++;
}
static void NOINL put(int r, int v) { int a = REGA(r); if (S.oe - S.o < 24) hop(); EM(0xA9); EM(v); EM(0x8D); EM(a); EM(a >> 8); S.sx += 6; }
static void NOINL sets(ev_t *e, int n) { for (; n; n--, e++) put(e->r, e->v); S.rv[0] = -1; }		/* the stream is where they belong */
static void line(int y)
{
	N.en = 0;
	if (y >= 8 && y < 248) {
		int k = y - 8, o = SCREEN + k * 40 + (k >= 51 ? 8 : 0) + (k >= 153 ? 16 : 0), lms = k == 0 || k == 51 || k == 153; N.m = &mpic; N.x0p = lms ? 8 : 6;
		mline(1); int md = S.reg[0x1C] & 3;
		if (S.newcol) { S.newcol = 0; u8 d = 0; for (int i = 0; i < 32; i++) { u8 c = S.reg[i & 3 ? i : 0] & (set.grey ? 0x0E : 0xFE); d |= c ^ col7[i]; col7[i] = c; } if (d) pic_gen++; }
		sound(N.x0p - 10);
		int t = N.en ? N.ev[N.en - 1].x + 7 : N.x0p - 3; if (S.oc > NPIECE - 6) t = 200;		/* (the stream is nearly full: no more writes, the colours as they are) */
		N.en += pic_line(cells, md, S.f->win + o, S.f->win + 0x400 + y, N.ev + N.en, t);
		u8 *l = S.lp; *l++ = pic_ir | (lms ? 0x40 : 0); if (lms) *l++ = o, *l++ = 0x80 + (o >> 8); S.lp = l;
		flush();
	} else {
		N.m = &mblk; N.x0p = 0; mline(0); if (y > 1) sound(-10);
		flush(); if (y >= 249 && S.chore < NCHORE) sets(S.ev, S.en), S.en = 0, idle_line();		/* the voices first, then the chores */
	}
}
void NOINL a78_field(fld_t *f)
{
	static const u8 rr[16] = { 26, 22, 23, 24, 18, 19, 20, 21, 0, 1, 2, 3, 8, 9, 10, 11 }, once[][2] = { {32,0x3E}, {33,0}, {36,0}, {37,0}, {27,1}, {29,2}, {12,0}, {17,0}, {4,0}, {5,0}, {6,0}, {7,0}, {56,0}, {63,3} };
	S.f = f; N.en = 0; S.lp = f->win; S.chore = 0; S.oc = 0; S.o = f->str; S.oe = S.o + 256; S.line = -1; S.en = 0; S.xj = 0; S.car = 0; S.chp = 0;
	EM(0xA2); EM(0); S.sx += 2; S.rv[1] = 0; S.rv[0] = S.rv[2] = -1;		/* (stream52.h: X is 0, for STA abs,X) */
	/* a field starts at the end of line 0: line 1's levels, whole as all here: this field may come twice, or after another one than was thought. (The voices step
	   in every line of the 262: line 0's levels are the last writes of the field before. A PAL game's other 50 lines are never heard: its tones are right, its music is 6/5 as fast) */
	S.lv[0] = S.lv[1] = 255;
	if (!S.all) sound(0), sets(N.ev, N.en);
	/* the colours and places the lines count on */
	for (int i = 0; i < 16; i++) put(rr[i], preg[i]);
	if (S.all) { S.all = 0; for (u32 i = 0; i < sizeof once / 2; i++) put(once[i][0], once[i][1]); S.lv[0] = S.lv[1] = 255; S.vo[0] = S.vo[1] = 9; S.pkn = S.type & (B_P4000 | B_P450) ? 0x1FF : 0xAA; }		/* the start, a RESET, a pause's field: everything */
	voices();
	S.rv[0] = -1;
	for (int y = 0; y < 262; y++) line(y);
	N.en = 0; sound(0); S.room = 24; emit_line(); sets(N.ev, N.en);
	*S.lp++ = 0x41; *S.lp++ = 0; *S.lp++ = 0x80;
	if (S.nl > 262) for (int i = 262; i < S.nl; i++) mline(0);			/* a PAL game's 50 lines more: nothing is shown of them */
	if (!(S.oc & 1)) hop();												/* (the end as a52.c's a52_field: the last piece an odd one, then the wait for line 0) */
	EM(0x4C); EM(0xC0 + 46); EM(0xBF); S.sx = 97; S.wm = -99; S.car = 0;
	f->win[0x1FFC] = 1;													/* $9FFC: a 400/800's OS takes a 0 there for a right slot cartridge */
}
void AT_START a78_init(const u16 *l, uintptr_t b, u32 size)
{
	pic_init(); S.sx = 90; S.newcol = S.all = 1;
	secs = l; flash = b; S.banks = size >> 14; memset(none, 0xFF, 128); int t = S.type;
	for (int i = 0; i < 256; i++) sp4[i] = i >> 6 | (i >> 4 & 3) << 8 | (i >> 2 & 3) << 16 | (i & 3) << 24;
	for (int i = 8; i < 512; i++) rp[i] = none - i * 128;
	rp[1] = rp[3] = mem; for (int i = 0x30; i < 0x50; i++) rp[i] = ram7 - 0x1800;		/* (page 0's and the stack's upper halves are RAM all through) */
	if (t & B_P450) rp[8] = 0;
	if (t & B_ACT) map(0x4000, 0x1A000, 0x2000), map(0x6000, 0x18000, 0x2000), map(0x8000, 0x1E000, 0x2000), map(0xA000, 0, 0x4000), map(0xE000, 0x1C000, 0x2000);
	else if (t & B_ABS) map(0x4000, 0, 0x4000), map(0x8000, 0x8000, 0x8000);
	else if (t & B_SG) { S.bank = t & B_ROM4 ? 1 : 0; map(0xC000, size - 0x4000, 0x4000); map(0x8000, S.bank << 14, 0x4000);
		if (!(t & (B_RAM | B_P4000))) map(0x4000, t & B_ROM4 ? 0 : size - 0x8000, 0x4000); }		/* nothing said: the last bank but one */
	else map(0x10000 - size, 0, size);
	if (t & B_RAM) for (int i = 0x80; i < 0x100; i++) rp[i] = cram7 - 0x4000;
	if (t & B_P4000) for (int i = 0x80; i < 0x100; i++) rp[i] = 0;
	for (int i = 0; i < 16; i++) S.in[i] = i >= 8 && i < 12 ? 0 : 0x80;
	S.sl = 9; S.swcha = S.swchb = 255; S.s = 0xFD; S.p = P_I; S.nz = 1; S.pc = VEC(0xFFFC); for (int i = 0; i < 2; i++) S.ch[i].p4 = 15, S.ch[i].p5 = 31, S.ch[i].p9 = 511;
}
/* a frame of the machine's with no picture made of it: core 0 is late (a78_open.c) */
void a78_skip(void) { for (int i = S.nl; i; i--) mline(0); }
