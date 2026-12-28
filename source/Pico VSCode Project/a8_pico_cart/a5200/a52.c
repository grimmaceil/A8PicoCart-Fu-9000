/* a52.c - see a52.h. Cycles as atari800's NEW_CYCLE_EXACT counts them (antic.c, pokey.c, gtia.c, commit c85992c7), so that the PC can compare. */
#include "a52.h"
#include <string.h>
#define NOINL	__attribute__((noinline))
a52_t S; u8 mem[0xC000], bios[0x800], fixed[64];
static lmap_t ident;	/* the lines without a display: every cycle is the CPU's */
static void go(int lim);
#include "cpu52.h"

#define XPOS(x)	(S.m->c[x])		/* the beam's cycle */
/* the first free cycle at or after the beam's cycle v */
static int a_of(int v) { int i = v; while (i && S.m->c[i - 1] >= v) i--; return i; }

/* ---- the stream ----
   T runs on over the lines in the CPU's free cycles: the real ANTIC steals the same cycles as the emulated one, for it fetches the same list. S.sx: where the stream is, in
   free cycles of this line. A write takes LDA # / STA abs = 6 cycles; closer ones (the game had its values in A, X, Y) load two or three registers first. */
#define EM(b)	(*S.o++ = (b))
#define REGA(r)	((r) + ((r) < 32 ? 0xD000 : (r) < 48 ? 0xD400 - 32 : 0xD200 - 48))		/* ev_t's register at the computer's address */
static void NOINL hop(void)			/* on to the other page: 3 cycles. Its first byte's fetch lets core 1 fill the page just left */
{
	EM(0x4C); EM(0); EM(0xBF - (S.oc & 1));
	if (S.oc < NPIECE - 1) S.oc++;		/* (full: the last piece again; the most a game took was 40) */
	S.o = S.f->str + S.oc * 256; S.oe = S.o + (S.oc & 1 ? 192 : 256); S.sx += 3;
}
static const u8 pads[12][5] = { {0}, {0}, {1,0xEA}, {2,0xC5,0}, {2,0xEA,0xEA}, {2,0x06,0}, {4,0xC5,0,0xC5,0}, {2,0x48,0x68}, {4,0x06,0,0xC5,0}, {3,0x48,0x68,0xEA}, {4,0x48,0x68,0xC5,0}, {4,0x48,0x68,0xEA,0xEA} };
static void NOINL pad(int g)		/* g cycles of nothing, not 1. From 12 on: JSR into the slide at $BFC0 (12 + 0, 2, 3 ... 45) */
{
	S.sx += g;
	while (g >= 12 && g != 13) { int n = g - 12; if (n > 45) n = g - 57 == 1 ? 40 : 45; EM(0x20); EM(0xC0 + 45 - (n ? n - 1 : 0)); EM(0xBF); g -= 12 + n; }
	if (g == 13) { EM(0x48); EM(0x68); g = 6; }
	const u8 *p = pads[g]; for (int n = *p; n; n--) EM(*++p);
}
static void NOINL emit_line(void)
{
	const lmap_t *m = S.m; ev_t *e = S.ev, *z = e + S.en; int w = m->a106 - S.xj, wd = 0;
	S.sx += S.x0p; for (int i = 0; i < S.car; i++) e[i].x += S.x0p;
	do {
		int k = 1, ld = 0, i; u8 rg[3], ldr = 0, use = 0;
		if (e < z) {
			while (e + k < z && k < 3 && e[k].x - e[k - 1].x < 6) k++;	/* these have no time to load between them */
			for (i = 0; i < k; i++) if (&e[i].v != S.chp) for (int r = 0; r < 3; r++) if (S.rv[r] == e[i].v) { rg[i] = r; use |= 1 << r; ldr |= 16 << i; break; }
			for (i = 0; i < k; i++) if (!(ldr & 16 << i)) {
				int r, j; for (j = 0; j < i; j++) if (e[j].v == e[i].v && &e[i].v != S.chp && &e[j].v != S.chp) break;
				if (j < i) { rg[i] = rg[j]; ldr |= 16 << i; continue; }
				r = !(use & 1) ? 0 : !(use & 4) ? 2 : 1; use |= 1 << r; rg[i] = r; ld++; }
		}
		if (e < z && e + k == z && z[-1].x > m->a114 - S.xj - 6) break;		/* these may go on in the next line: with it */
		int g = e < z ? e->x - 4 - 2 * ld - S.sx : 999;
		if (!wd && S.sx + 4 <= w - 2) {		/* WSYNC where nothing is due before cycle 106: idle time for 3 bytes, and the beam sets the clock */
			if (g + S.sx >= m->a107 - S.xj) {
				if (S.oe - S.o < 45 && S.sx + 7 <= w - 2) hop(), g -= 3;
				if (S.sx + 4 < S.wm) { int q = S.wm - S.sx - 4; if (q < 2) q = 2; pad(q); g -= q; }		/* not into the line before: that one's cycle 106 is surely over */
				int q = S.sx + 4 + S.xj, rel = S.sx < S.x0p ? w : m->a107 - S.xj - (m->c[q + 1] == m->c[q] + 1);	/* begun in the line before: held, and let go at 106 */
				EM(0x8D); EM(0x0A); EM(0xD4); g -= rel - S.sx; S.sx = rel; wd = 2;
				}
		} else wd = 1;
		if (e == z) break;
		if (S.oe - S.o < 45 && (g == 3 || g > 4) || S.oe - S.o < 24) hop(), g -= 3;
		if (g > 1) pad(g), g = 0;
		for (i = 0; i < k; i++) if (!(ldr & 16 << i)) { static const u8 li[3] = { 0xA9, 0xA2, 0xA0 };
			EM(li[rg[i]]); EM(e[i].v); S.sx += 2; S.rv[rg[i]] = e[i].v; if (&e[i].v == S.chp) S.chp = S.o - 1, S.rv[rg[i]] = -1; }
		for (i = 0; i < k; i++, e++) { static const u8 st[3] = { 0x8D, 0x8E, 0x8C }; int a = REGA(e->r), d = e->x - 4 - S.sx;
			if (d == 1 && !rg[i] && S.rv[1] >= 0) { a -= S.rv[1]; EM(0x9D); S.sx++, d = 0; } else EM(st[rg[i]]);	/* STA abs,X: one cycle more */
			EM(a); EM(a >> 8); S.sx += 4;
			}
	} while (1);
	/* once a field, in idle lines after the display: ANTIC's list and players' page, and what the Atari has for us */
	S.wm = (wd == 2 ? -99 : w + 2) - m->a114 + S.xj + 9; S.sx -= m->a114 - S.xj;
	for (S.en = 0; e < z; e++) { ev_t *t = &S.ev[S.en++]; if (S.chp == &e->v) S.chp = &t->v; *t = *e; t->x -= m->a114 - S.xj; }
	S.car = S.en;	/* + 9: at least; a line's front takes 0-9 */
}
static const u16 chores[NCHORE][2] = { {0,0xD402}, {0x80,0xD403}, {0x80,0xD407}, {0xD300,0xD5E0}, {0xD010,0xD5E1}, {0xD011,0xD5E2}, {0xD01F,0xD5E3}, {0xD20F,0xD5E4}, {0xD209,0xD5E5}, {0xD200,0xD5E6}, {0xD201,0xD5E7}, {0xD202,0xD5E8}, {0xD203,0xD5E9}, {0,0xD20B} };	/* ... and the pots' next scan: 228 lines, over before the next read */
static void NOINL idle_line(void)	/* a line of the blank without a write: do them here */
{
	int t = S.sx + S.x0p;
	if (S.oe - S.o < 90 && S.chore < NCHORE) hop(), t += 3;
	for (; S.chore < NCHORE && t + 12 <= 106; S.chore++) { const u16 *c = chores[S.chore]; int im = c[0] < 0x100;
		EM(im ? 0xA9 : 0xAD); EM(c[0]); if (!im) EM(c[0] >> 8); EM(0x8D); EM(c[1]); EM(c[1] >> 8); t += im ? 6 : 8; S.rv[0] = -1; }
	S.sx = t - S.x0p;
}

static inline void add(u32 r, u32 v) { ev_t *e = &S.ev[S.en++]; e->x = S.x - S.xj; e->r = r; e->v = v; }
/* ---- the window ---- */
static void NOINL chuse(void)			/* a line takes characters: the set must be in the window. 1K pieces from the top down, once a field */
{
	u32 p = S.chbase >> 2, w = S.chs[p];
	if (p < 0x10 && w && S.dirty[p]) { S.dirty[p] = 0;		/* written to since the copy: from this line on a new one, if there is room (the lines above keep the old) */
		if (S.chtop - 0x1000 > S.sp - S.f->win && memcmp(S.f->win + ((w - 0x80) << 8), mem + (p << 10), 0x400)) { w = 0; if (!S.chp) add(41, 0xE0), S.chp = &S.ev[S.en - 1].v; } }
	if (!w) {
		if (p == 0x3E) w = 0xE0;		/* the 5200's own set is the OS's */
		else if (S.chtop - 0x400 < S.sp - S.f->win) w = 0xE0;
		else { S.chtop -= 0x400; w = 0x80 + (S.chtop >> 8);
			if (p < 0x30) memcpy(S.f->win + S.chtop, mem + (p << 10), 0x400); else memset(S.f->win + S.chtop, 0, 0x400); }
		S.chs[p] = w; if (p < 0x10) S.dirty[p] = 0;
	}
	if (S.chp) *S.chp = w + (S.chbase & 3), S.chp = 0;
}
static const u8 per[16] = { 0,0,0,0,0,0,1,1,2,2,1,1,1,0,0,0 };	/* bytes of a line: 32/40/48 >> this */
static int linelen(void) { int w = S.dmactl & 3; if ((S.ir & 0x10) && w && w < 3) w++; return w ? (24 + 8 * w) >> per[S.mode] : 0; }
static void NOINL load(void)			/* the screen bytes of a mode line, as ANTIC counts: within 4K */
{
	int n = linelen(), a = S.sa, k = 0x1000 - (a & 0xFFF); u8 *d = S.sp; S.need_load = 0; S.ln = d;
	if (!n) return;
	if (d + n > S.f->win + S.chtop) { S.sa = (a & 0xF000) | ((a + n) & 0xFFF); return; }
	S.sp = d + n;
	if (n < k) { S.sa = a + n; k = n; } else S.sa = (a & 0xF000) | ((a + n) & 0xFFF);
	const u8 *s = a < 0xC000 ? mem + a : a >= 0xF800 ? bios + a - 0xF800 : 0; if (a >= 0xC000) { memset(d, 0, n); if (!s) return; n = k; }	/* the BIOS is 2K: where a line of it runs past $FFFF the rest is $F000's, zeros (io_rd, atari800), not what lies 2K below bios[] */
	memcpy(d, s, k); if (n > k) memcpy(d + k, s + k - 0x1000, n - k);
}

/* ---- collisions, a line at a time ---- */
static u8 e01[256], e10[256], e11[256], hr4[256]; static u16 x2[256];	/* four 2-bit points: which are 1, 2, 3; 8 fine points -> 4 clocks; each bit twice */
static void orbits(u32 *P, int x, u32 v)	/* v: left-justified bits from clock x (0 = HPOS 32) */
{
	if (x < 0) v <<= -x, x = 0;
	int w = x >> 5, s = x & 31; if (w > 6) return; P[w] |= v >> s; if (s) P[w + 1] |= v << (32 - s);
}
static void NOINL playfield(int lo, int hi)	/* the clocks lo..hi of this line as four bit rows */
{
	int w = S.dmactl & 3, sh = 2 + per[S.mode], b0, i0, i1, m = S.mode, sc = S.ir & 0x10; memset(S.P, 0, sizeof S.P); S.pfok = 1;
	if (m < 2 || !w || !S.ln) return;
	int cl = w == 1 ? 32 : w == 2 ? 16 : 12, cr = w == 1 ? 160 : w == 2 ? 176 : 180;
	if (sc && w < 3) w++; b0 = (3 - w) * 16 + (sc ? S.hscrol : 0);
	if (lo < cl) lo = cl; if (hi >= cr) hi = cr - 1; if (lo > hi) return;
	i0 = (lo - b0) >> sh; if (i0 < 0) i0 = 0; i1 = (hi - b0) >> sh;
	int n = linelen(); if (i1 >= n) i1 = n - 1;
	const u8 *cs = 0; int row = 0;
	if (m < 8) { u32 p = S.chbase; row = (m == 5 || m == 7) ? S.dctr >> 1 : S.dctr & (m == 3 ? 15 : 7); if (S.chactl & 4) row ^= 7; p &= m < 6 ? 0xFC : 0xFE; p <<= 8; if (p < 0xC000) cs = mem + p; else if (p >= 0xF800) cs = bios + p - 0xF800; else return; }
	for (int i = i0, x = b0 + (i0 << sh); i <= i1; i++, x += 1 << sh) { u32 b = S.ln[i], d; switch (m) {
		case 2: case 3: { int r = row; d = cs[((b & 0x7F) << 3) + (r & 7)]; if (m == 3) { if ((b & 0x60) == 0x60) { if (r < 2) d = 0; else if (r > 7) d = cs[((b & 0x7F) << 3) + (r & 7)]; } else if (r > 7) d = 0; }
			if (b & 0x80) { if (S.chactl & 1) d = 0; if (S.chactl & 2) d ^= 0xFF; } orbits(S.P[2], x, (u32)hr4[d] << 28); break; }
		case 4: case 5: d = cs[((b & 0x7F) << 3) + row]; orbits(S.P[0], x, (u32)e01[d] << 28); orbits(S.P[1], x, (u32)e10[d] << 28); orbits(S.P[2 + (b >> 7)], x, (u32)e11[d] << 28); break;
		case 6: case 7: d = cs[((b & 0x3F) << 3) + row]; orbits(S.P[b >> 6], x, d << 24); break;
		case 8: orbits(S.P[0], x, (u32)x2[x2[e01[b]]] << 16); orbits(S.P[1], x, (u32)x2[x2[e10[b]]] << 16); orbits(S.P[2], x, (u32)x2[x2[e11[b]]] << 16); break;
		case 9: orbits(S.P[0], x, (u32)x2[b] << 16); break;
		case 10: orbits(S.P[0], x, (u32)x2[e01[b]] << 24); orbits(S.P[1], x, (u32)x2[e10[b]] << 24); orbits(S.P[2], x, (u32)x2[e11[b]] << 24); break;
		case 11: case 12: orbits(S.P[0], x, b << 24); break;
		case 13: case 14: orbits(S.P[0], x, (u32)e01[b] << 28); orbits(S.P[1], x, (u32)e10[b] << 28); orbits(S.P[2], x, (u32)e11[b] << 28); break;
		case 15: orbits(S.P[2], x, (u32)hr4[b] << 28); } }
	u32 L = ~0u >> cl, R = ~0u << (31 - ((cr - 1) & 31)); int rw = (cr - 1) >> 5; if (cl == 32) L = 0;
	for (int k = 0; k < 4; k++) { S.P[k][0] &= L; S.P[k][rw] &= R; for (int q = rw + 1; q < 7; q++) S.P[k][q] = 0; }
}
static u32 wide(u32 b, int sz) { return sz == 1 ? x2[b] : sz == 3 ? (u32)x2[x2[b] >> 8] << 16 | x2[x2[b] & 255] : b; }
/* GTIA starts an object when the beam meets its position and then shifts it out: a change of position, size or shape in a line leaves alone what has begun. latch: what
   began before clock t is kept as it is; meet: what those have touched between two clocks. Clocks from HPOS 32. */
static void NOINL latch(int t)
{
	if (S.line < 8 || S.line > 247 || t <= S.colx) return;
	for (int i = 0; i < 8; i++) { int sz, n, x; u32 g;
		if (i < 4) { g = S.graf[4] >> (2 * i) & 3; sz = S.size[4] >> (2 * i) & 3; n = 2; x = S.hpos[4 + i] - 32; } else { g = S.graf[i - 4]; sz = S.size[i - 4] & 3; n = 8; x = S.hpos[i - 4] - 32; }
		if (!g || x >= t || x < S.colx || S.nob == 16) continue;
		if (sz == 2) sz = 0; n <<= sz == 3 ? 2 : sz; if (x + n <= 0) continue; g = wide(g, sz) << (32 - n);
		if (x < 0) { g <<= -x; n += x; x = 0; } if (x > 160) g = x > 191 ? 0 : g & ~0u << (x - 160);	/* (a shift by 32 or more is not C's: the M0+ makes 0 of it, a PC takes the count's low 5 bits) */
		if (g) S.ob[S.nob].b = g, S.ob[S.nob].x = x, S.ob[S.nob].n = n, S.ob[S.nob++].id = i; }
	S.colx = t;
}
static void NOINL meet(int from, int to)
{
	int lo = 999, hi = -1, i, j, k = S.nob; if (!k) return;
	for (i = 0; i < k; i++) { int x = S.ob[i].x; if (x < lo) lo = x; if (x + S.ob[i].n > hi) hi = x + S.ob[i].n - 1; }
	int gm = S.prior >> 6; if (gm == 0 || gm == 2) playfield(lo, hi); else memset(S.P, 0, sizeof S.P);
	for (i = 0; i < k; i++) { int x = S.ob[i].x, w = x >> 5, s = x & 31, id = S.ob[i].id; u32 b = S.ob[i].b;
		if (x < from) b = from - x > 31 ? 0 : b & ~0u >> (from - x); if (to < x + 32) b = to <= x ? 0 : b & ~0u << (32 - (to - x)); if (!b) continue;
		for (j = 0; j < 4; j++) if ((S.P[j][w] << s | (s ? S.P[j][w + 1] >> (32 - s) : 0)) & b) S.pf[id] |= 1 << j;
		for (j = 0; j < k; j++) if (S.ob[j].id > 3 && S.ob[j].id != id) { int d = S.ob[j].x - x; if (d < 32 && d > -32 && ((d >= 0 ? S.ob[j].b >> d : S.ob[j].b << -d) & b)) S.pl[id] |= 1 << (S.ob[j].id - 4); } }
}
#define CLK()	(XPOS(S.x) * 2 - 37)
#define COL()	do { if (S.colon) { int t_ = CLK(); if (t_ > 0) latch(t_); } } while (0)

/* ---- the chips as the program sees them ---- */
static void counters(void)
{
	int b = S.audctl & 1 ? 114 : 28; S.dmax[0] = S.audctl & 0x40 ? S.audf[0] + 4 : (S.audf[0] + 1) * b;
	S.dmax[1] = S.audctl & 0x10 ? S.audctl & 0x40 ? S.audf[1] * 256 + S.audf[0] + 7 : (S.audf[1] * 256 + S.audf[0] + 1) * b : (S.audf[1] + 1) * b;
	S.dmax[3] = S.audctl & 8 ? S.audctl & 0x20 ? S.audf[3] * 256 + S.audf[2] + 7 : (S.audf[3] * 256 + S.audf[2] + 1) * b : (S.audf[3] + 1) * b;
	for (b = 0; b < 4; b++) if (S.dmax[b] < 114) S.dmax[b] = 114;
}
static void banks(u32 a)	/* Bounty Bob Strikes Back!: two 4K windows of four banks each */
{
	u32 n = (a & 15) - 6; if (n > 3) return;
	if (!(a & 0x1000)) { if ((S.state & 3) != n) { S.state = (S.state & 12) | n; a52_bank(mem + 0x4000, n * 0x1000); } }
	else if (S.state >> 2 != n) { S.state = (S.state & 3) | n << 2; a52_bank(mem + 0x5000, 0x4000 + n * 0x1000); }
}
static u32 NOINL io_rd(u32 a)
{
	if (a >= 0xF800) return bios[a - 0xF800];
	if (a < 0xC000) { u32 v = mem[a]; banks(a); return v; }
	if (a < 0xD000) { a &= 31;
		if (a < 16) { S.colon = 1; COL(); if (S.line > 7 && S.line < 248) meet(S.hitx, CLK()); return a < 8 ? S.pf[a] : S.pl[a - 8]; }
		return a < 20 ? S.trig[a - 16] & S.tlatch[a - 16] : a == 31 ? S.consol & S.conmask : 15; }
	if (a - 0xD400 < 0x100) { a &= 15; if (a == 11) { int l = S.line + (XPOS(S.x) >= 114); return l == 262 ? 0 : l >> 1; } return a == 15 ? S.nmist : a == 12 ? 0 : 255; }
	if (a - 0xE800 >= 0x800) return 0;
	a &= 15;
	/* CONSOL's bit 2 is the pots' power: off, a stick's line never charges (228) and a trak-ball, on a supply of its own, stays at 114. 13 games ask that way which it is */
	if (a < 8) return S.pot[a] < S.potl && !(S.conmask & 4) ? S.pot[a] : S.potl;
	switch (a) {
	case 8: { u32 v = 255; for (int i = 0; i < 8; i++) if ((S.conmask & 4 ? 228 : S.pot[i]) <= S.potl) v &= ~(1 << i); return v; }
	case 9: return S.kbcode;
	case 10: { if (!(S.skctl & 3)) return 255; u32 i = S.rnd + XPOS(S.x);
		if (S.audctl & 0x80) { while (i >= 511) i = (i & 511) + (i >> 9); if (i == 511) i = 0; return poly9[i]; }
		i = (i & 0x1FFFF) + (i >> 17); if (i >= 0x1FFFF) i -= 0x1FFFF; return (u8)(poly17[i >> 3] >> (i & 7) | poly17[(i >> 3) + 1] << (8 - (i & 7))); }
	case 13: return 0;
	case 14: return S.irqst;
	case 15: return S.skstat | 0x10; }
	return 255;
}
static void NOINL io_wr(u32 a, u32 v)
{
	u32 r;
	if (a < 0xD000) {
		if (a < 0xC000) { if (S.banked && (a & 0xEFF0) == 0x4FF0) banks(a); return; }
		r = a & 31;
		if (r < 18 || r == 30) COL();
		if (r < 8) S.hpos[r] = v; else if (r < 13) S.size[r - 8] = v;
		else if (r < 18) { u32 o = S.graf[r - 13]; S.graf[r - 13] = v; if (o != v || (S.gractl & (r == 17 ? 1 : 2))) add(r, v); return; }
		else if (r > 26) switch (r) {
			case 27: S.prior = v; break;
			case 28: S.vdelay = v; break;
			case 29: S.gractl = v; if (!(v & 4)) memset(S.tlatch, 1, 4); v &= 3; break;		/* the trigger latch is ours */
			case 30: memset(S.pf, 0, 16); S.hitx = CLK() > 0 ? CLK() : 0; return;
			case 31: S.conmask = ~v & 15; return; }
	} else if (a - 0xD400 < 0x100) { r = 32 + (a & 15);
		switch (r) {
		case 32: { int w = v & 3, ow = S.dmactl & 3, x = XPOS(S.x); S.dmad = 0;
			if (w != ow) {
				if (S.need_load && S.m != &ident && x > 20) load();
				if (!w && S.m != &ident) { int nl = S.m->c[S.wl], o = S.x, one = S.lim < S.wl; S.m = &lmaps[0]; S.x = a_of(x); S.wl = a_of(nl); S.lim = one ? S.x : S.wl; S.xj += S.x - o; }
				else if (w > ow && ow && !(S.ir & 0x10) && x > (ow == 2 ? 18 : w == 3 ? 26 : 27)) { S.dmad = 1; S.dmav = v; }
			}
			if (!S.dmad) S.dmactl = v; v |= 0x10; break; }		/* the players' bytes are laid out a line each */
		case 33: S.chactl = v; break;
		case 34: S.dl = (S.dl & 0xFF00) | v; return;
		case 35: S.dl = (S.dl & 0xFF) | v << 8; return;
		case 36: S.hscrol = v &= 15; break;
		case 37: S.vscrol = v &= 15; if (S.voff) { S.last = v; if (XPOS(S.x) < 112) S.need_dl = S.dctr == v; } break;
		case 39: S.pmbase = v; return;
		case 41: if (S.chbase == v) return; S.chbase = v; if (S.line > 259) return; add(r, 0xE0); S.chp = &S.ev[S.en - 1].v; if (S.mode >= 2 && S.mode < 8 && S.m != &ident) chuse(); return;	/* lines 260, 261: no write. Carried over the field's end it would keep its $E0 and come after the next field's own, which has the set */
		case 42: { const u8 *c = S.m->c; int d = c[S.x + 1] != c[S.x] + 1;
			if (S.x <= S.m->a106 && S.wl >= S.m->a106) S.x = S.m->a107 - 1 + d;
			else { S.halt = 1; S.x = S.wl; S.dlyw = c[S.x + 1] != c[S.x] + 1; } return; }
		case 46: S.nmien = v; return;
		case 47: S.nmist = 0x1F; return;
		default: return; }
	} else { if (a - 0xE800 >= 0x800) return;
		r = 48 + (a & 15);
		switch (r) {
		case 48: case 50: case 52: case 54: S.audf[(r - 48) >> 1] = v; counters(); break;
		case 49: case 51: case 53: case 55: if (S.mute) { S.last_[r] = v; add(r, v & 0xF0); return; } break;
		case 56: S.audctl = v; counters(); break;
		case 57: memcpy(S.div, S.dmax, sizeof S.div); add(r, v); return;
		case 58: S.skstat |= 0xE0; return;
		case 59: if (!(S.skctl & 4)) S.potl = 0; return;
		case 62: S.irqen = v; S.irqst |= ~v & 0xF7; S.pend &= v; S.irq = (~S.irqst & v) != 0; return;
		case 63: if (!(S.skctl & 3) && (v & 3)) S.ph15 = (XPOS(S.x) + 80) % 114; S.skctl = v; if (v & 4) S.potl = 228; v = (v & 0xF8) | 3; break;
		default: return; }
	}
	if (S.last_[r] != v) S.last_[r] = v, add(r, v);
}
/* every register once, in the lines before the picture (264 cycles; the game's own writes there come late): at the start and after a RESET the chips have the OS's
   values, and the stream carries only what changes. A pause's field, shown again and again, is whole by it: it needs nothing of the field before. VDELAY with them: the window's players have no delay in them, the Atari's GTIA makes it. Not here: what START sets for good (CONSOL, NMIEN, the list, the players' page), CHBASE (each field's) */
static void NOINL all(void)
{
	static const u32 regs[2] = { 0x3FFFFFFF, 0x81FF0033 };
	for (int r = 0; r < 64; r++) if (regs[r >> 5] >> (r & 31) & 1) { int a = REGA(r); if (S.oe - S.o < 24) hop();
		EM(0xA9); EM(r - 13u < 5 ? S.graf[r - 13] : S.mute && (r & 57) == 49 ? S.last_[r] & 0xF0 : S.last_[r]); EM(0x8D); EM(a); EM(a >> 8); S.sx += 6; }
	S.rv[0] = -1; S.all = 0;
}
/* ---- a field ---- */
static void go(int lim)
{
	if (S.pend) { int t = S.at >= 114 ? 9999 : a_of(S.at) + 2;	/* a timer's interrupt is due: it falls in the instruction whose last cycle but one reaches it */
		while (S.pend && !S.halt && S.x < lim) { const u8 *b = BASE(S.pc); if (S.x + cyc[b[S.pc]] >= t) S.irq = 1, S.pend = 0; run(S.x + 1, lim); } }
	run(lim, lim);
}
static void pokey_line(void)
{
	if (!(S.skctl & 3)) return;
	if (S.potl < 228) S.potl++;
	S.rnd += 114; if (S.rnd >= 0xFF000000u) S.rnd -= 131071u * 511 * 60;
	S.at = S.pend ? 0 : 114;
	static const u8 ch[3] = { 0, 1, 3 };
	for (int i = 0; i < 3; i++) { int k = ch[i], o = S.div[k]; if ((S.div[k] = o - 114) < 0) { S.div[k] += S.dmax[k];
		if (S.irqen & 1 << i) { int at = S.audctl & 1 ? (o + S.ph15 + 3) % 114 : o; S.irqst &= ~(1 << i); S.pend |= 1 << i; if (at < S.at) S.at = at; } } }
}
static inline u32 dlb(void) { u32 v = S.dl < 0xC000 ? mem[S.dl] : S.dl >= 0xF800 ? bios[S.dl - 0xF800] : 0; S.dl = (S.dl & 0xFC00) | ((S.dl + 1) & 0x3FF); return v; }
static inline u32 dlw(void) { u32 l = dlb(); return l | dlb() << 8; }
static void eol(void)	/* the rest of a line, then the stream for it */
{
	go(S.m->a114);
	S.x -= S.m->a114;
	if (S.need_load) load();
	if (S.colon) { latch(192); if (S.hitx < 192) meet(S.hitx, 192); S.nob = 0; S.colx = -32; S.hitx = 0; }
	if (S.line < 261) { if (S.line >= 249 && !S.en && S.chore < NCHORE) idle_line(); emit_line(); }		/* the last line's writes: the next field's first */
	if (S.dmad) S.dmad = 0, S.dmactl = S.dmav;
	S.line++; S.m = &ident; S.xj = 0;
}
static void blank(void) { pokey_line(); S.x += 9; S.x0p = 9; eol(); }
static void NOINL drawn(void)
{
	static const u8 ll[16] = { 0,0,7,9,7,15,7,15,7,3,3,1,0,1,0,0 }; fld_t *f = S.f; int x0 = 0, ly = S.line;
	pokey_line();
	if (S.dmactl & 0x0C) { u32 b = (S.pmbase & (S.dmactl & 16 ? 0xF8 : 0xFC)) << 8, st = S.dmactl & 16 ? 0x100 : 0x80; const u8 *p = b < 0xC000 ? mem + b : b >= 0xF800 ? bios + b - 0xF800 : bios; u8 *d = f->win + 0x300 + ly, v;
		p += 3 * st + (S.dmactl & 16 ? ly : ly >> 1);
		if (S.dmactl & 8) { for (int i = 0; i < 4; i++) { d[0x100 + i * 0x100] = v = p[(i + 1) * st]; if ((S.gractl & 2) && ((ly & 1) || !(S.vdelay & 16 << i))) S.graf[i] = v; } x0 = 4; }
		d[0] = v = *p; if (S.gractl & 1) { u32 h = S.vdelay & 15; if (ly & 1) h = 0; h = x2[h]; S.graf[4] = (S.graf[4] & h) | (v & ~h); } x0++; }
	int ov = S.x; S.x += x0; S.x0p = x0; S.need_load = 0;
	if (S.need_dl) { u8 *l = S.lp; int ir = S.ir, md, n;
		if (S.dmactl & 0x20) { S.ir = ir = dlb(); S.mode = ir & 15; S.x++; S.x0p++; *l++ = ir & 0x7F; } else S.ir = ir &= 0x7F;
		md = S.mode; S.dctr = 0; S.need_dl = 0; S.voff = 0;
		if (md < 2) {
			S.last = md ? 0 : ir >> 4 & 7;
			if (md && (ir & 0x40) && (S.dmactl & 0x20)) { S.dl = dlw(); S.x += 2; S.x0p += 2; S.nojvb = 0; *l++ = 0; *l++ = 0x80; }
			else if (S.vflag) S.last = S.vscrol, S.vflag = 0, S.voff = 1;
			S.ln = 0;
		} else {
			S.last = ll[md];
			if (ir & 0x20) { if (!S.vflag) { go(1); S.dctr = S.vscrol; S.vflag = 1; } }
			else if (S.vflag) S.last = S.vscrol, S.vflag = 0, S.voff = 1;
			n = linelen(); int o = S.sp - f->win, x = n && (((o - 1) ^ (o + n + 3)) & 0xF000);	/* ANTIC's screen counter keeps to 4K: start on the next. 4 bytes early: no screen byte on $9FFC (a52_field()'s end), but where DMACTL makes the line longer by its cycle 20 (io_wr: load() takes the length again, after this rule) */
			if (x) S.sp = f->win + ((o + n + 3) & 0xF000), o = S.sp - f->win;
			if (S.dmactl & 0x20) {
				if (ir & 0x40) { S.sa = dlw(); S.x += 2; S.x0p += 2; } else if (x || !S.lmsok) { l[-1] |= 0x40; S.x0p += 2; x = 1; } else x = 0;	/* our own LMS: two cycles more than the game's list takes */
				if ((ir & 0x40) || x) *l++ = o, *l++ = 0x80 + (o >> 8), S.lmsok = 1; }
			S.need_load = 1;
		}
		if ((ir & 0x4F) == 1 && (S.dmactl & 0x20)) { S.dl = dlw(); S.x += 2; S.x0p += 2; int o = l + 2 - f->win; *l++ = o; *l++ = 0x80 + (o >> 8); }
		S.lp = l;
	}
	int i = 0, w = S.dmactl & 3, md = S.mode, sc = S.ir & 0x10;
	if (md >= 2 && w && !(md >= 8 && !S.need_load)) {
		i = !sc && w == 1 ? 1 : (sc ? w == 1 : w == 2) ? 2 : 10; if (sc) i += S.hscrol >> 1; if (md < 8 && !S.need_load) i += 17;
		i += md < 6 ? 0 : md < 8 ? 34 : md < 10 ? 17 * 6 : md < 13 ? 17 * 5 : 17 * 4; }
	S.m = &lmaps[i];
	S.x = a_of(S.x - ov) + ov; S.x0p = a_of(S.x0p);
	if (md >= 2 && md < 8 && w) chuse();
	if (S.voff && (S.ir & 0x80)) go(S.m->a4);
	if (S.dctr == S.last) { if (S.nojvb) S.need_dl = 1;
		if (S.ir & 0x80) { go(S.m->a6); S.nmist = 0x9F; if (S.nmien & 0x80) { go(S.m->a12); nmi(); } } }
	eol();
	if (S.nojvb || (md >= 2 && (S.dmactl & 3))) S.dctr = (S.dctr + 1) & 15;
}
void NOINL a52_field(fld_t *f)
{
	S.f = f; S.lp = f->win; S.sp = f->win + 0x800; S.chtop = WINSZ; memset(S.chs, 0, 64); S.lmsok = 0; S.chore = 0; S.oc = 0; S.o = f->str; S.oe = S.o + 256;
	S.line = 0; S.m = &ident; S.xj = 0; S.nojvb = 1; S.vflag = 0; S.car = 0; if (S.all) S.en = 0;
	for (int i = S.en++; i; i--) S.ev[i] = S.ev[i - 1], S.ev[i].x = 9 + 6;
	S.ev[0].x = 9 + 6; S.ev[0].r = 41; S.ev[0].v = 0xE0; S.chp = &S.ev[0].v;		/* the new window's CHBASE */
	EM(0xA2); EM(0); S.sx += 2; S.rv[1] = 0; S.rv[0] = S.rv[2] = -1;	/* X known: STA abs,X is the one way to a single cycle more. Y not: this field may come twice. A not: the wait for line 0 (LDA VCOUNT / BNE) leaves 0 in it, not what the field before loaded last */
	if (S.all) all();
	do blank(); while (S.line < 8);
	S.need_dl = 1;
	do drawn(); while (S.line < 248);
	pokey_line(); S.x0p = 9; go(6); S.nmist = 0x5F; if (S.nmien & 0x40) { go(12); nmi(); } S.x += 9; eol();
	do blank(); while (S.line < 261);
	if (!(S.oc & 1)) hop();						/* the last piece is an odd one, so that a field begins at $BE00 */
	/* the fixed page waits for line 0 and its cycle 106: from the start of line 261 on, for VCOUNT's 0 is line 1 too. A line lost on the way (a WSYNC the
	   real ANTIC took for the next line's) is made good here; begun at line 0 it stayed, and the second one cost a whole field without its writes */
	EM(0x4C); EM(0xC0 + 46); EM(0xBF); blank(); S.sx = 109 - 9; S.wm = -99; S.line = 0;
	/* $9FFC: a 400/800's OS takes a 0 there for a right slot cartridge (LDA $9FFC / BNE, its one test) and jumps through ($9FFE): RESET never comes back.
	   A field's eighth set ($1C00) has its character 127's row 4 there (20 columns: 63's, of the set's upper half): where the game's byte is 0 it gets one dot,
	   bit 0 (in modes 4 and 5 PF0's: the dimmest in the two games that show it). A screen byte lies there only where DMACTL made a line longer by its cycle 20
	   (drawn()'s rule saw the old length; shown with a made-up game): its 0 becomes 1 as well. Here is soon enough: core 1 shows a field only once it is made; and not sooner: chuse() compares a set's copy with the game's */
	if (!f->win[0x1FFC]) f->win[0x1FFC] = 1;
}
void a52_init(void)
{
	for (int i = 0; i < 128; i++) ident.c[i] = i; ident.a4 = 4; ident.a6 = 6; ident.a12 = 12; ident.a106 = 106; ident.a107 = 107; ident.a114 = 114;
	for (int b = 0; b < 256; b++) { int a = 0, c = 0, d = 0, h = 0, t = 0; for (int i = 0; i < 4; i++) { int q = b >> (6 - 2 * i) & 3; a = a << 1 | (q == 1); c = c << 1 | (q == 2); d = d << 1 | (q == 3); h = h << 1 | (q != 0); }
		for (int i = 0; i < 8; i++) if (b >> i & 1) t |= 3 << (2 * i); e01[b] = a; e10[b] = c; e11[b] = d; hr4[b] = h; x2[b] = t; }
	memset(fixed, 0xC9, 44); fixed[43] = 0xC5; fixed[44] = 0xEA; fixed[45] = 0x60; { static const u8 sy[11] = { 0xAD,0x0B,0xD4, 0xD0,0xFB, 0x8D,0x0A,0xD4, 0x4C,0,0xBE }; memcpy(fixed + 46, sy, 11); }	/* the slide: n bytes before RTS last n + 1 cycles */
	S.rv[0] = S.rv[1] = S.rv[2] = -1; S.sx = 100; S.last_[63] = 3; S.all = 1;
}
