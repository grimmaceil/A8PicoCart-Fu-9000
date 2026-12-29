/* a78_pic.c - a line of the 7800's 160 cells on the Atari (a78.h). The 7800 has 25 colours a line, ANTIC mode E four: COLBK is always the 7800's background (so
   the border is right), COLPF0-2 and four players take the rest, and all of them are written again inside the line where time is: a sprite multiplexer. A write is
   6 cycles (LDA #, STA); four fit in the blank, about five more while the line is drawn. One pass from left to right decides: a colour that isn't there takes a
   player if the line wants it in few words, else the playfield register whose next use is farthest; with no time for either, the nearest colour there is.
   Measured on 59 games: 0.3 % of the pixels have another colour than on the 7800 (four fixed colours a line: 1.4 %).
   The 320-pixel modes: ANTIC mode F, where they need it (hires). Licence: GPL-3, as a78.c. */
#include "a78.h"
#include <string.h>
u8 col7[32], preg[12], pic_ir;
#define NOINL	__attribute__((noinline))
static u8 fx[164], hx[164], gx[164];			/* pixel -> the last free cycle whose write of a colour is there in time; of a player's place; the first whose write leaves the pixels before it alone. Both + 8: the blank before the line counts from -1 on */
static const u8 rr[12] = { 26, 22, 23, 24, 18, 19, 20, 21, 0, 1, 2, 3 };	/* preg's registers in GTIA */
static u32 ws[41];					/* a word's colours as a set of the line's */
static struct { s16 a, b; } fr[8]; static int nf;	/* the line's free time, in holes */
static ev_t *pe; static int pn;

/* a write that is done at a or later, at b or before: its cycle, or -1. take: it is made */
static int slot(int a, int b, int take)
{
	for (int i = 0; i < nf; i++) { int s = fr[i].a > a - 6 ? fr[i].a : a - 6; if (s + 6 > fr[i].b || s + 6 > b) continue;
		if (take) { int e = fr[i].b; fr[i].b = s; if (e - s >= 12 && nf < 8) { for (int k = nf++; k > i + 1; k--) fr[k] = fr[k - 1]; fr[i + 1].a = s + 6; fr[i + 1].b = e; } }
		return s + 6; }
	return -1;
}
static void put(int x, int r, int v) { preg[r] = v; x -= 8; int i = pn++; while (i && pe[i - 1].x > x) pe[i] = pe[i - 1], i--; pe[i].x = x; pe[i].r = rr[r]; pe[i].v = v; }
static int next(int c, int i) { u32 m = 1u << c; for (; i < 40; i++) if (ws[i] & m) return i; return 99; }
static int dist(int a, int b)		/* two colours: the luminances' difference counts most */
{
	static const u8 H[16] = { 0,1,2,5,7,9,11,12,12,11,9,7,5,2,1,1 };
	int l = (a & 14) - (b & 14), h = a >> 4, k = b >> 4; return l * l / 2 + (h == k ? 0 : !h || !k ? 3 : H[(h - k) & 15]);
}

static int NOINL lores(const u32 *cells, u8 *out, u8 *pl)
{
	u8 id[32], cv[33], code[33], own[4] = { 0, 255, 255, 255 }, pc[4], pu[4] = { 0 }, gr[4] = { 0 }; s16 lu[4] = { 0 }, pend[4] = { 0 }; int nc = 1; u32 seen = 0, pw = ~cells[0], set = 0;
	/* the line's colours, each once; 0 the background */
	cv[0] = col7[0];
	for (int i = 0; i < 40; i++) { u32 w = cells[i];
		if (w != pw) { pw = w; set = 0; for (int q = 0; q < 4; q++, w >>= 8) { u32 c = w & 31; if (!(seen >> c & 1)) { seen |= 1u << c; int v = col7[c], j = 0; while (j < nc && cv[j] != v) j++; if (j == nc) cv[nc++] = v; id[c] = j; } set |= 1u << id[c]; } }
		ws[i] = set; }
	if (preg[0] != cv[0]) { int s = slot(0, 99, 1); if (s >= 0) put(s, 0, cv[0]); }
	/* what the registers have already */
	memset(code, 255, nc); code[0] = 0; memset(pc, 255, 4); u32 have = 1;
	for (int j = 1; j < 4; j++) for (int c = 1; c < nc; c++) if (cv[c] == preg[j] && code[c] == 255) code[c] = j, own[j] = c, have |= 1u << c;
	for (int i = 0; i < 40; i++) {
		u32 miss = ws[i] & ~have, w = cells[i], o = 0;
		if (miss) for (int q = 0; q < 4; q++) { int c = id[w >> (8 * q) & 31], x = i * 4 + q, p, bj = 0, bn = -1, far = 0, bp = -1, bc = 99; if (!(miss >> c & 1)) continue;
			for (p = 0; p < 4; p++) if (pu[p] && pc[p] == c && x >= preg[8 + p] - 48 && x < preg[8 + p] - 40) break;		/* under a player that has it */
			if (p < 4) continue;
			int dl = fx[x], pd = hx[x];
			for (int j = 1; j < 4; j++) { if (own[j] < 255 && ws[i] >> own[j] & 1) continue; if (slot(lu[j] ? gx[lu[j]] : 0, dl, 0) < 0) continue; int n = own[j] == 255 ? 100 : next(own[j], i + 1); if (n > bn) bn = n, bj = j; }
			for (int k = i; k < 40; k++) far += ws[k] >> c & 1;
			for (p = 0; p < 4; p++) { if (pu[p] && pend[p] > x) continue;			/* a player: free of writes, one, two */
				int a = pu[p] ? gx[pend[p]] : 0, h = preg[8 + p] - 48, k = (preg[4 + p] != cv[c]) + !(!pu[p] && x >= h && x < h + 8);
				if (k) { int s = slot(a, pd, 0); if (s < 0 || (k == 2 && slot(s + 6, pd, 0) < 0)) continue; }
				if (k < bc) bc = k, bp = p; }
			if (bp >= 0 && (bc == 0 || bn < 99) && (far < 4 || bn < 0)) { p = bp; int a = pu[p] ? gx[pend[p]] : 0, h = preg[8 + p] - 48, at = !pu[p] && x >= h && x < h + 8;
				if (preg[4 + p] != cv[c]) put(slot(a, pd, 1), 4 + p, cv[c]);
				if (!at) put(slot(a, pd, 1), 8 + p, x + 48), h = x;
				pc[p] = c; pu[p] = 1; pend[p] = h + 8; continue; }
			if (bn >= 0) { put(slot(lu[bj] ? gx[lu[bj]] : 0, dl, 1), bj, cv[c]); if (own[bj] < 255) have &= ~(1u << own[bj]); own[bj] = c; code[c] = bj; have |= 1u << c; miss &= ~(1u << c);
				for (int k = 0; k < nc; k++) if (!(have >> k & 1)) code[k] = 255; }
			else if (code[c] == 255) { int b = 9999; for (int j = 0; j < 4; j++) { int d = dist(preg[j], cv[c]); if (d < b) b = d, code[c] = j; } } }
		for (int q = 0; q < 4; q++, w >>= 8) { int c = id[w & 31], x = i * 4 + q, k = code[c];
			if (!(have >> c & 1)) for (int p = 0; p < 4; p++) if (pu[p] && pc[p] == c && x >= preg[8 + p] - 48 && x < preg[8 + p] - 40) { gr[p] |= 0x80 >> (x - preg[8 + p] + 48); k = 0; break; }
			if (k == 255) k = 0;
			if (k) lu[k] = x + 1;
			o = o << 2 | k; }
		out[i] = o; }
	for (int p = 0; p < 4; p++) pl[p << 8] = gr[p];
	return 0x0E;
}
int NOINL pic_line(const u32 *cells, int mode, u8 *out, u8 *pl, ev_t *ev, int t0)
{
	pe = ev; pn = 0; fr[0].a = t0 + 1; fr[0].b = 200; nf = 1;
	pic_ir = lores(cells, out, pl);
	return pn;
}
/* ANTIC's own cycles, for no emulated one stands behind these writes: measured in Altirra, whose picture and whose cycle for each of 1,276 writes agree with this to
   the pixel. A drawn line: missile, list, players 0-5 (LMS 6, 7), the 40 bytes 20-98 every second cycle, refresh 25-57 every fourth; a blank one: the refresh.
   x of ev_t is the write's own cycle; WSYNC lets go so that 104 is the last cycle not ours. A colour written in cycle c shows from pixel 2c - 47 on, a place
   counts from 2c - 43 on */
lmap_t mpic, mblk;
static void lmap(lmap_t *m, int dma)
{
	int n = 0; for (int c = 0; c < 114; c++) { if (c == 104) m->a107 = n, m->a106 = n - 1; if (c >= 25 && c <= 57 && !(c - 25 & 3) || dma && c >= 20 && c <= 98 && !(c & 1)) continue; m->c[n++] = c; }
	m->a114 = n; for (; n < 128; n++) m->c[n] = 114 + n - m->a114;
}
void pic_init(void)
{
	lmap(&mpic, 1); lmap(&mblk, 0); const lmap_t *m = &mpic;
#define EFF(k, d)	((k) < 8 ? -99 : 2 * m->c[(k) - 8] - (d))
	int top = m->a114 - 7 + 8;			/* (a later one would go on in the next line) */
	for (int x = 0; x < 164; x++) { int k = 0; while (k < top && EFF(k + 1, 47) <= x) k++; fx[x] = k; while (k > 7 && EFF(k, 43) > x) k--; hx[x] = k; k = 0; while (k < 120 && EFF(k, 47) < x) k++; gx[x] = k; }
}
