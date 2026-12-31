/* nes.c - the NES of a .NES session (nes.h): the 6502 on the boards' views, the picture chip by lines, the frame, the pads.
   The time: a line is 341 dots, 113 2/3 cycles of the 6502, which runs a whole line at once, up to the next interrupt. What the picture chip did meanwhile is worked out when somebody
   looks (beam, io_rd): so a write in the middle of a line shows from the tile the chip fetches next. */
#include "nes.h"
#include "../vpad.h"
#include "../save.h"
#include <string.h>
#define S		NS
#define mem		nes_ram
#define SP_SPEED	_Pragma("GCC push_options") _Pragma("GCC optimize(\"O2\")")
nes_core_t NS; u32 nes_pad[2]; u8 nes_ram[0x800], nes_wram[0x2000], nes_vram[0x3000] __attribute__((aligned(4))), nes_oam[256];
static u32 lb[144];						/* the line's pixels, two a word: 8 to the left of the screen, 256, 24 to its right: bits 0-3 the grey, 15 the backdrop, 14 a sprite was here */
#define LPX		((u16 *)lb + 8)
static u32 pair[4][16];					/* palette p's two pixels of colours i & 3, i >> 2 */
static u16 spc[16], sp2[256];			/* the sprites' greys; a byte's 8 bits, the left one first, two apart */
static u8 cnt[240], on[240][8];			/* a line's sprites, the first 8 of them (oams) */
static u8 bb[4];						/* an instruction across two pieces */

/* the 6502's cycle x of the line as a dot of it: a read or write is done at the end of its instruction's last cycle */
#define DOT		(S.x * 3 - 1 - S.fr)

/* ---- memory ---- */
#define ROM(a)	(*(const u8 *)(nes_prg[(((a) - 0x7FF0) >> 9) + ((a) >> 13)] + (a)))
u32 NOINL nes_fb(u32 a) { return a >= 0x8000 ? ROM(a) : a < 0x2000 ? mem[a & 0x7FF] : a >= 0x6000 ? nes_wram[a & 0x1FFF] : a >> 8; }
/* the piece the program is in: a file's sector (its 16 bytes of header put each 8K bank 16 bytes into one), the RAM. An instruction that may leave it comes from bb, and the next one looks again */
static void NOINL view(void)
{
	u32 a = S.pc, from, to; const u8 *r;
	if (a >= 0x8000) { from = (a & ~15u) - ((a + 16) & 0x1F0); to = from + 512; if (from < (a & 0xE000)) from = a & 0xE000; if (to > (a | 0x1FFF) + 1) to = (a | 0x1FFF) + 1; r = &ROM(a) - a; }
	else if (a < 0x2000) from = a & 0x1800, to = from + 0x800, r = mem - from;
	else if (a >= 0x6000) from = 0x6000, to = 0x8000, r = nes_wram - 0x6000;
	else from = to = 0, r = 0;
	S.b = r; S.vs = r + from; S.ve = r + to - 2;
	if (a + 3 > to) { for (int i = 0; i < 3; i++) bb[i] = nes_fb((a + i) & 0xFFFF); S.b = bb - a; S.ve = 0; }
}

/* ---- the 6502 ---- its accesses are calls, as the 7800's */
#define CPU_MEM
#define DECIMAL	0
static u32 io_rd(u32 a); static void io_wr(u32 a, u32 v);
static u32 NOINL rdm(u32 a, int x) { if (a >= 0x8000) return ROM(a); if (a < 0x2000) return mem[a & 0x7FF]; if (a >= 0x6000) return nes_wram[a & 0x1FFF]; S.x = x; return io_rd(a); }
static int NOINL wrm(u32 a, u32 v, int x) { if (a < 0x2000) { mem[a & 0x7FF] = v; return x; } S.x = x; io_wr(a, v); return S.x; }
static int NOINL wrx(u32 a, u32 v, int x) { if (a < 0x2000) { mem[a & 0x7FF] = v; return x; } if (a == 0x4015) S.irq &= ~1; return wrm(a, v, x); }	/* STA a,X reads there first: $4015's read acknowledges the frame counter */
#define JUMP(t)	do { u32 t_ = (t) & 0xFFFF; b = S.b; p = b + t_; if (p < S.vs || p >= S.ve) { S.pc = t_; view(); b = S.b; p = b + t_; } } while (0)
#define ZR(a)	mem[a]
#define ZW(a, v)	mem[a] = (v)
#define EDGE	if (p >= S.ve) goto edge;
#define OLDW(ad, d)	if (ad >= 0x8000) S.old = 0x100 | (d);
#define TAKEN	{ const u8 *q = p + 1; p = q + (s8)*p; x++; if (((p - b) ^ (q - b)) & ~255) x++; if (x >= S.lim) goto out; if (p < S.vs) goto edge; } NEXT;
#define VEC(v)	(nes_fb(v) | nes_fb((v) + 1) << 8)
#define IRQCHK()	do { if (S.irq && !(S.p & P_I) && x < S.wl) { u32 q_ = PC(); PUSH(q_ >> 8); PUSH(q_ & 255); PUSH(FLAGS(0x20)); S.p |= P_I; JUMP(VEC(0xFFFE)); x += 7; } } while (0)
#define IRQLATE()	do { if (S.irq) S.lim = x + 1; } while (0)	/* (the next instruction, then run looks as it starts) */
#define RD(a)	rdm(a, x)
#define WR(a, v)	x = wrm(a, v, x)
#define WRX(a, v)	x = wrx(a, v, x)
#include "../a5200/cpu52.h"

/* ---- the picture ---- PPU rendering, PPU scrolling, PPU OAM */
static inline u32 across(u32 v, int n) { n += v & 31; if (n > 31) v ^= 0x400; return (v & ~31u) | (n & 31); }		/* n tiles to the right (32 at most) */
static void NOINL colours(void)			/* the palette as greys */
{
	u32 m = S.r1 & 1 ? 0x30 : 0x3F; S.pd = 0;
	for (int p = 0; p < 4; p++) {
		u32 c[4]; c[0] = nes_grey[S.pal[0] & m] | 0x8000;
		for (int i = 1; i < 4; i++) c[i] = nes_grey[S.pal[4 * p + i] & m], spc[4 * p + i] = nes_grey[S.pal[16 + 4 * p + i] & m];
		for (int j = 0; j < 16; j++) pair[p][j] = c[j & 3] | c[j >> 2] << 16;
	}
}
static void NOINL oams(void)			/* the 64 sprites sorted into the lines, 8 a line */
{
	int h = S.h = S.r0 & 0x20 ? 16 : 8; S.od = 0; S.ov = 999; memset(cnt, 0, sizeof cnt);
	for (int i = 0; i < 64; i++) {
		int y = nes_oam[4 * i] + 1, e = y + h; if (e > 240) e = 240;
		for (; y < e; y++) { int c = cnt[y]; if (c < 8) on[y][c] = i, cnt[y] = c + 1; else if (y < S.ov) S.ov = y; }
	}
}
/* sprite o's row on line y: its two bytes 8 apart. The board's latches see the fetch of tiles $FD and $FE */
static inline __attribute__((always_inline)) const u8 *srow(const u8 *o, int y, int see)
{
	u32 r = y - 1 - o[0], c = o[1], t = S.r0 & 8 ? 12 : 0; r &= S.h - 1; if (o[2] & 0x80) r ^= S.h - 1;
	if (S.h > 8) t = c & 1 ? 12 : 0, c = (c & 0xFE) | r >> 3, r &= 7;
	const u8 *q = NES_TILE(c, t) + r;
	if (see && nes_f & NES_LAT && c - 0xFD < 2) nes_fetch(t ? 0x1008 | c << 4 | r : 8 | c << 4 | r);
	return q;
}
SP_SPEED
/* tiles S.k to to - 1 of the line, 8 pixels each, from S.v on. An odd fine x puts the pairs across two tiles: the last pixel of each waits in S.lf */
static inline __attribute__((always_inline)) void row(int k, int to, const int odd, const int lat)
{
	u32 v = S.v, *d = S.dp, lf = S.lf, y = v >> 12 & 7; const int t = S.r0 & 0x10 ? 12 : 0; const uintptr_t *w = nes_chr + t;
	while (k < to) {
		u32 x = v & 31, n = 32 - x, ay = v >> 4 & 4; if (n > (u32)(to - k)) n = to - k;
		const u8 *m = S.nt[v >> 10 & 3], *at = m + 0x3C0 + (v >> 4 & 0x38); m += v & 0x3FF; k += n; v = across(v, n);
		for (; n; n--, x++, d += 4) {
			u32 c = *m++; const u32 *pt = pair[at[x >> 2] >> (ay | (x & 2)) & 3];
			const u8 *q = (const u8 *)(w[((c + 1) >> 5) + (c >> 6)] + (c << 4)) + y;
			u32 b = sp2[q[0]] | sp2[q[8]] << 1;
			if (odd) {
				d[0] = lf | (pt[b & 3] & 0xFFFF) << 16; d[1] = pt[b >> 2 & 15]; d[2] = pt[b >> 6 & 15]; d[3] = pt[b >> 10 & 15]; lf = pt[b >> 14] & 0xFFFF;
			} else
				d[0] = pt[b & 15], d[1] = pt[b >> 4 & 15], d[2] = pt[b >> 8 & 15], d[3] = pt[b >> 12];
			if (lat && c - 0xFD < 2) nes_fetch((t ? 0x1008 : 8) | c << 4 | y);
		}
	}
	S.v = v; S.dp = d; S.lf = lf;
}
static void NOINL tiles(int to)
{
	int k = S.k; if (S.pd) colours();
	if (!k) S.odd = S.fine & 1, S.dp = lb + ((8 - S.fine) >> 1), S.lf = 0;
	S.k = to;
	if (!(S.r1 & 8)) { u32 b = pair[0][0]; if (S.r1 & 0x10) S.v = across(S.v, to - k); for (k = (to - k) * 4; k; k--) *S.dp++ = b; S.lf = b & 0xFFFF; }
	else if (nes_f & NES_LAT) { if (S.odd) row(k, to, 1, 1); else row(k, to, 0, 1); }
	else if (S.odd) row(k, to, 1, 0); else row(k, to, 0, 0);
}
static void NOINL fetch(int y)			/* line y's sprites, at the end of the line before */
{
	int n = S.ns = cnt[y];
	for (int i = 0; i < n; i++) { const u8 *o = nes_oam + 4 * on[y][i], *q = srow(o, y, 1); S.sp[i] = sp2[q[0]] | sp2[q[8]] << 1 | o[2] << 16 | (u32)o[3] << 24; }
}
static void NOINL sprites(void)			/* over the line: the first one that has a pixel there has it, even where it then lies behind the background */
{
	for (int i = 0; i < S.ns; i++) {
		u32 s = S.sp[i], w = s & 0xFFFF, x = s >> 24; if (!w) continue;
		const u16 *c = spc + (s >> 14 & 12); u16 *d = LPX + x; int go = 1; const u32 back = s & 0x200000;
		if (s & 0x400000) d += 7, go = -1;
		if (x < 8 && !(S.r1 & 4)) w = go > 0 ? w & 0xFFFF << 2 * (8 - x) : w & 0xFFFF >> 2 * (8 - x);
		for (; w; w >>= 2, d += go) if (w & 3) { u32 o = *d; if (!(o & 0x4000)) { if (!back || o & 0x8000) o = c[w & 3]; *d = o | 0x4000; } }
	}
}
_Pragma("GCC pop_options")
/* the line's end, dot 257: it goes to the Atari; v to the next line, its x from t again; that line's sprites. The line before the picture's (304): all of v from t */
static void NOINL hblank(void)
{
	int y = S.sl, show = S.r1 & 0x18; S.hb = 1;
	if (S.dl) {
		if ((S.r1 & 0x0A) == 8) { u32 b = pair[0][0]; for (int i = 4; i < 8; i++) lb[i] = b; }		/* (the left 8 pixels hidden) */
		if (S.r1 & 0x10) sprites();
		if ((unsigned)(y - nes_y0) < nes_ny) { if (nes_aspect) nes_line2(y, LPX); else nes_line(y, LPX); }
	}
	S.ns = 0; if (!show) return;
	if (y == 261) { S.v = S.t; return; }
	u32 v = S.v;
	if ((v & 0x7000) != 0x7000) v += 0x1000;
	else { v &= 0xFFF; u32 r = v & 0x3E0; if (r == 29 << 5) v = (v ^ 0x800) & ~0x3E0u; else if (r == 31 << 5) v &= ~0x3E0u; else v += 32; }
	S.v = (v & ~0x41Fu) | (S.t & 0x41F);
	if (S.draw && y < 239) fetch(y + 1);
}
/* the picture chip up to now: the tiles it has fetched (tile k's 8 dots end with 8k - 8), the line's end */
static void NOINL beam(void)
{
	int d = DOT;
	if (S.dl && !S.hb) { int k = (d >> 3) + 2; if (k > S.kn) k = S.kn; if (k > S.k) tiles(k); }
	if (d >= S.hd && !S.hb) hblank();
}
void nes_beam(void) { if (S.vis) beam(); }
/* the dot of sprite 0's hit on this line: the first pixel of it that isn't clear over one of the background that isn't, but in column 255 or a hidden left edge */
static int NOINL hit0(void)
{
	const u8 *o = nes_oam, *q = srow(o, S.sl, 0); u32 x = o[3], m = q[0] | q[8], b = 0, v = across(S.v, (x + S.fine) >> 3), t = S.r0 & 0x10 ? 12 : 0;
	if (o[2] & 0x40) { u32 r = 0; for (int i = 0; i < 8; i++) r = r << 1 | (m >> i & 1); m = r; }
	for (int i = 0; i < 2; i++, v = across(v, 1)) { q = NES_TILE(S.nt[v >> 10 & 3][v & 0x3FF], t) + (v >> 12 & 7); b = b << 8 | q[0] | q[8]; }
	m &= b >> (8 - ((x + S.fine) & 7));
	if (x < 8 && (S.r1 & 6) != 6) m &= 255 >> (8 - x);
	if (x > 247) m &= ~(0x80u >> (255 - x));
	if (!m) return NOHIT;
	while (!(m & 0x80)) m <<= 1, x++;
	return x + 2;
}

/* ---- the chips as the 6502 sees them ---- PPU registers, Controller reading */
static u8 *vaddr(u32 a) { return a < 0x2000 ? NES_PPU(a) : (u8 *)S.nt[a >> 10 & 3] + (a & 0x3FF); }
static inline u32 pali(u32 a) { return a & 3 ? a & 31 : a & 15; }		/* $3F10, 14, 18, 1C are $3F00, 04, 08, 0C */
static u32 NOINL io_rd(u32 a)
{
	if (a < 0x4000) {
		u32 v = S.io;
		if ((a &= 7) == 2) {
			int d = DOT; if (S.hit <= d) S.st |= 0x40;
			/* an instruction over the end of line 240 reads the blank's flag, set at line 241's dot 1, before its NMI is taken. A dot too soon: neither comes; as it comes or a dot on: no NMI (PPU frame timing) */
			if (S.sl == 240 && (d -= 341) >= 0) S.vb = d < 3 ? 2 : 1, S.st |= d ? 0x80 : 0;
			v = S.st | (v & 31); S.st &= 0x7F; S.w = 0;
		}
		else if (a == 4) v = nes_oam[S.oa];
		else if (a == 7) { u32 p = S.v & 0x3FFF; v = p < 0x3F00 ? S.rb : (S.pal[pali(p)] & (S.r1 & 1 ? 0x30 : 0x3F)) | (v & 0xC0); S.rb = *vaddr(p); S.v += S.r0 & 4 ? 32 : 1; }
		return S.io = v;
	}
	if (a == 0x4015) return apu_rd();
	if (a >> 1 != 0x4016 >> 1) return a >> 8;
	a &= 1; u32 k = S.strobe ? 0 : S.rd[a], p = S.sh[a] >> k; if (k > 7) return 0x41;		/* (past its 8 buttons a pad gives ones) */
	S.rd[a] = k + 1;
	return 0x40 | (p & 1) | (a ? (p >> 8 & 1) << 4 | (p >> 16 & 1) << 3 | (p >> 24 & 1) << 1 : p >> 7 & 2);
}
static void NOINL due(void)				/* what the interrupts' sources did up to now, and when the next one comes */
{
	apu_run(); int e = apu_due(), k = nes_f & NES_CNT ? nes_cycles() : NEVER;
	S.ev = S.x + (e < k ? e : k); if (S.ev < S.lim) S.lim = S.ev;
	if (S.irq && !(S.p & P_I)) S.lim = 0;		/* (one is there: run looks as it starts) */
}
static void NOINL board(u32 a, u32 v)	/* a write the cartridge sees. A read-modify-write writes twice, the old value first; MMC1 takes no second write in the next cycle, but its reset */
{
	u32 o = S.old; S.old = 0; S.ve = 0; if (AP.dm.left) apu_run();		/* (the samples up to now are the old bank's) */
	if (o && nes_f & NES_MMC1) { S.wr(a, o); if (~o & v & 0x80) S.wr(a, v); } else S.wr(a, v);
	if (nes_f & NES_CNT) due();
}
static void NOINL io_wr(u32 a, u32 v)
{
	if (a >= 0x8000) { board(a, v); return; }
	if (a >= 0x4018) { if (a >= 0x6000) nes_wram[a & 0x1FFF] = v; if (nes_f & NES_LOW) board(a, v); return; }
	if (a >= 0x4000) {
		if (a == 0x4014) { for (int i = 0; i < 256; i++) nes_oam[(S.oa + i) & 255] = nes_fb(v << 8 | i); S.od = 1; S.x += 513 + ((S.t0 + S.x) & 1); }		/* DMA */
		else if (a == 0x4016) { S.strobe = v & 1; if (v & 1) S.rd[0] = S.rd[1] = 0, memcpy(S.sh, nes_pad, sizeof S.sh); }
		else { apu_wr(a & 31, v); if (a >= 0x4010 && a != 0x4011) due(); }
		return;
	}
	S.io = v; a &= 7; if (S.vis && a != 3 && a != 4) beam();
	switch (a) {
	case 0: if (v & ~S.r0 & S.st & 0x80) S.nmi = 2, S.lim = 0;		/* (switched on in the blank: after the next instruction) */
		if ((v ^ S.r0) & 0x20) S.od = 1;
		S.r0 = v; S.t = (S.t & ~0xC00) | (v & 3) << 10; break;
	case 1: if ((v ^ S.r1) & 1) S.pd = 1;
		S.r1 = v; break;
	case 3: S.oa = v; break;
	case 4: nes_oam[S.oa++] = v; S.od = 1; break;
	case 5: if (!S.w) S.fine = v & 7, S.t = (S.t & ~31) | v >> 3; else S.t = (S.t & 0xC1F) | (v & 7) << 12 | (v & 0xF8) << 2;
		S.w ^= 1; break;
	case 6: if (!S.w) S.t = (S.t & 255) | (v & 63) << 8; else S.v = S.t = (S.t & 0xFF00) | v;
		S.w ^= 1; break;
	case 7: { u32 p = S.v & 0x3FFF;
		if (p >= 0x3F00) { p = pali(p); if (S.pal[p] != (v & 63)) S.pal[p] = v & 63, S.pd = 1; }
		else if (p >= 0x2000 || nes_wr >> (p >> 10) & 1) *vaddr(p) = v;
		S.v += S.r0 & 4 ? 32 : 1; }
	}
}

/* ---- the time ---- */
static void NOINL cpu(int to)			/* the 6502 to its cycle to of the line */
{
	while (S.x < to) {
		if (S.nmi) { if (S.nmi > 1) run(S.x + 1, S.x + 1); S.nmi = 0; nmi(); }
		int l = S.ev < to ? S.ev : to; run(l, l);
		S.x += S.stall; S.stall = 0;
		if (S.x >= S.ev) S.lim = 0, due();
	}
}
/* Arkanoid's knob (nes_f's NES_KNOB, by the game's CRC; NESdev's Arkanoid controller page) from the Atari's paddles, either port's: its pots the places, its stick's left
   and right their buttons. A paddle as the port's reads give it: bits 8-15 its place, the highest bit first, inverted: 228, all the way left, $62 (Arkanoid II $4D), 1, right,
   $F2: the ship's last places in both (the knob itself turns on to $102); bits 16-23 its button, in every read */
static u32 paddle(int pot, int fire)
{
	int l = nes_f & NES_KNOB_2 ? 0x4D : 0x62, v = ~(l + (VPAD_POT_OPEN - pot) * (0xF2 - l) / 227); u32 r = fire ? 0xFF0000 : 0;
	for (int i = 0; i < 8; i++) r |= (v >> (7 - i) & 1) << (8 + i);
	return r;
}
static int NOINL frame(void)			/* the blank begins: the frame's end for the firmware, the pads. 1: quit */
{
	u8 pad[2]; int q = nes_frame(pad, S.draw); S.draw ^= 1;
	nes_pad[0] = pad[0], nes_pad[1] = pad[1];
	if (!(nes_f & (NES_KNOB | NES_KNOB_FC))) return q;
	int i = vpad_paddles(&S.knob, nes_pot); if (!i) return q;
	i = i == 2; u32 a = paddle(nes_pot[2 * i], pad[i] & 0x40), b = paddle(nes_pot[2 * i + 1], pad[i] & 0x80);
	nes_pad[i] &= 15;						/* (no pad's left and right) */
	if (nes_f & NES_KNOB) nes_pad[1] |= mem[0x19] & 1 ? b : a;		/* one knob, for whose turn it is ($19: 1 player 2's): each player a paddle */
	else nes_pad[0] |= a >> 8 & 0xFF00, nes_pad[1] |= b | a << 16;		/* two chained, as Arkanoid II's two players have them at once */
	return q;
}
/* a line. PPU frame timing: 0-239 the picture, 241-260 the blank, 261 the line before the picture's, a dot shorter every other frame */
static int NOINL line(void)
{
	int y = S.sl, show = S.r1 & 0x18, len = y == 261 && S.bus & 1 && show ? 340 : 341;
	S.n = (S.fr + len) * 171 >> 9; S.vis = y < 240 || y == 261;
	if (y == 241) { if (!S.vb) S.st |= 0x80; if (S.r0 & 0x80 && S.vb < 2) S.nmi = 1; S.vb = 0; if (frame()) return 1; }
	if (S.vis) {
		S.hb = 0; S.hd = 257; S.hit = NOHIT; S.dl = 0;
		if (y == 261) S.st = 0, S.hd = 304, S.bus ^= 1;
		else {
			if (S.od && show) oams();
			S.k = 0; S.dl = S.draw && ((unsigned)(y - nes_y0) < nes_ny || nes_f & NES_LAT);
			if (show == 0x18 && !(S.st & 0x40) && (unsigned)(y - 1 - nes_oam[0]) < S.h) S.hit = hit0();
		}
		/* MMC3's clock, a rise of the graphics' address line 12: with the sprites' tiles at $1000 as they are fetched, with the background's there at the next line's first; both in one table: none. RAMBO-1's interrupt comes 4 cycles later */
		if (nes_f & (NES_MMC3 | NES_A12) && show && (S.r0 & 0x20 || (S.r0 ^ S.r0 >> 1) & 8)) { cpu((((S.r0 & 0x10 ? 324 : 260) + S.fr + 2) * 171 >> 9) + (nes_f & NES_A12 ? 4 : 0)); nes_hsync(); }
	}
	cpu(S.n);
	if (y == 240 && S.x < S.n + 3) run(S.n + 3, S.n + 3);	/* the blank's NMI is taken after the first instruction that ends 2 cycles or more after its flag was set (CPU interrupts); what comes due here waits for the next line, as the voices do */
	if (S.vis) { beam(); if (S.hit != NOHIT) S.st |= 0x40; if (S.r1 & 0x18) { S.oa = 0; if (y == S.ov) S.st |= 0x20; } }		/* ($2003 is 0 as the sprites are fetched) */
	apu_line();
	S.x -= S.n; S.ev -= S.n; S.t0 += S.n; S.fr += len - 3 * S.n;
	return 0;
}
void nes_main(void) { while (!line()) if (++S.sl > 261) S.sl = 0; }		/* returns when nes_frame said quit */

void nes_nt(unsigned m) { nes_beam(); for (int i = 0; i < 4; i++) S.nt[i] = nes_vram + 0x2000 + 1024 * (m >> 2 * i & 3); }
uint32_t nes_now(void) { return S.t0 + S.x; }
int NES_START(nes_start)(const uint8_t hdr[16], const uint16_t *list, uintptr_t base)
{
	memset(&S, 0, sizeof S); memset(nes_pad, 0, sizeof nes_pad); memset(mem, 0, sizeof nes_ram); memset(nes_wram, 0, sizeof nes_wram); memset(nes_vram, 0, sizeof nes_vram); memset(nes_oam, 0, sizeof nes_oam);
	for (int i = 0; i < 256; i++) { u32 w = 0; for (int k = 0; k < 8; k++) w |= (i >> (7 - k) & 1) << 2 * k; sp2[i] = w; }
	nes_map(hdr, list, base);
	nes_nt(hdr[6] & 8 ? NT_4 : hdr[6] & 1 ? NT_V : NT_H);
	S.wr = nes_on();
	S.draw = 1; S.kn = nes_f & NES_LAT ? 34 : 33; S.od = S.pd = 1; S.h = 8; S.ov = 999; S.ev = NEVER;		/* (the chip fetches a 34th tile and doesn't show it: MMC2 sees it) */
	memset(S.pal, 0x0F, sizeof S.pal);		/* (a real one's differ: black) */
	apu_init();
	S.s = 0xFD; S.p = P_I; S.nz = 1; S.x = 7; S.pc = VEC(0xFFFC);
	return 0;
}
