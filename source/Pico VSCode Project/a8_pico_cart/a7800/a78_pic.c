/* a78_pic.c - a line of the 7800's 160 cells on the Atari (a78.h). The 7800 has 25 colours a line, ANTIC mode E four: COLBK is always the 7800's background (so
   the border is right), COLPF0-2 and four players take the rest, and all of them are written again inside the line where time is: a sprite multiplexer. A write is
   6 cycles (LDA #, STA); four fit in the blank, about five more while the line is drawn. One pass from left to right decides: a colour that isn't there takes a
   player if the line wants it in few words, else the playfield register whose next use is farthest; with no time for either, the nearest colour there is.
   Measured on 59 games: 0.3 % of the pixels have another colour than on the 7800 (four fixed colours a line: 1.4 %).
   The 320-pixel modes: ANTIC mode F, where they need it (hires). Licence: GPL-3, as a78.c. */
#include "a78.h"
#include <string.h>
u8 col7[32], preg[16], pic_ir;
#define NOINL	__attribute__((noinline))
static u8 fx[164], hx[164], gx[164];			/* pixel -> the last free cycle whose write of a colour is there in time; of a player's place; the first whose write leaves the pixels before it alone. Both + 8: the blank before the line counts from -1 on */
static const u8 rr[16] = { 26, 22, 23, 24, 18, 19, 20, 21, 0, 1, 2, 3, 8, 9, 10, 11 };	/* preg's registers in GTIA */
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
/* the players, each once in a line (ANTIC loads its shape once; a second place with a second shape would be three writes more, and gains nothing over the games).
   player(): the one that shows colour c from pixel x on with the fewest writes (its colour, place, size; what it has from the line above costs nothing), or -1;
   w: 1 or 4 pixels a bit */
static u8 pu[4];
static int at(int p, int x, int w) { int d = x - (preg[8 + p] - 48); return d >= 0 && d < 8 * w && !(d & (w - 1)) && (preg[12 + p] ? 4 : 1) == w; }
static int player(int c, int x, int w, int *n)
{
	int bp = -1; *n = 99;
	for (int p = 0; p < 4; p++) { if (pu[p]) continue;
		int k = (preg[4 + p] != c) + (at(p, x, w) ? 0 : 1 + ((preg[12 + p] ? 4 : 1) != w)), s = -6, i;
		if (k >= *n) continue; for (i = 0; i < k; i++) { s = slot(s + 6, hx[x], 0); if (s < 0) break; }
		if (i == k) *n = k, bp = p; }
	return bp;
}
static void take(int p, int c, int x, int w)
{
	int z = w == 4 ? 3 : 0, b = hx[x]; pu[p] = 1; if (preg[4 + p] != c) put(slot(0, b, 1), 4 + p, c);
	if (!at(p, x, w)) { if (preg[12 + p] != z) put(slot(0, b, 1), 12 + p, z); put(slot(0, b, 1), 8 + p, x + 48); }
}
static int next(int c, int i) { u32 m = 1u << c; for (; i < 40; i++) if (ws[i] & m) return i; return 99; }
static int dist(int a, int b)		/* two colours: the luminances' difference counts most */
{
	static const u8 H[16] = { 0,1,2,5,7,9,11,12,12,11,9,7,5,2,1,1 };
	int l = (a & 14) - (b & 14), h = a >> 4, k = b >> 4; return l * l / 2 + (h == k ? 0 : !h || !k ? 3 : H[(h - k) & 15]);
}

static int NOINL lores(const u32 *cells, const u8 *col, u8 *out, u8 *pl)
{
	u8 id[32], cv[33], code[33], own[4] = { 0, 255, 255, 255 }, pc[4], gr[4] = { 0 }; s16 lu[4] = { 0 }; int nc = 1; u32 seen = 0, pw = ~cells[0], set = 0;
	/* the line's colours, each once; 0 the background */
	cv[0] = col[0];
	for (int i = 0; i < 40; i++) { u32 w = cells[i];
		if (w != pw) { pw = w; set = 0; for (int q = 0; q < 4; q++, w >>= 8) { u32 c = w & 31; if (!(seen >> c & 1)) { seen |= 1u << c; int v = col[c], j = 0; while (j < nc && cv[j] != v) j++; if (j == nc) cv[nc++] = v; id[c] = j; } set |= 1u << id[c]; } }
		ws[i] = set; }
	if (preg[0] != cv[0]) { int s = slot(0, 99, 1); if (s >= 0) put(s, 0, cv[0]); }
	/* what the registers have already */
	memset(code, 255, nc); code[0] = 0; memset(pc, 255, 4); u32 have = 1;
	for (int j = 1; j < 4; j++) for (int c = 1; c < nc; c++) if (cv[c] == preg[j] && code[c] == 255) code[c] = j, own[j] = c, have |= 1u << c;
	for (int i = 0; i < 40; i++) {
		u32 miss = ws[i] & ~have, w = cells[i], o = 0;
		if (miss) for (int q = 0; q < 4; q++) { int c = id[w >> (8 * q) & 31], x = i * 4 + q, p, bj = 0, bn = -1, far = 0, bp, bc; if (!(miss >> c & 1)) continue;
			for (p = 0; p < 4; p++) if (pu[p] && pc[p] == c && x >= preg[8 + p] - 48 && x < preg[8 + p] - 40) break;		/* under a player that has it */
			if (p < 4) continue;
			int dl = fx[x];
			for (int j = 1; j < 4; j++) { if (own[j] < 255 && ws[i] >> own[j] & 1) continue; if (slot(lu[j] ? gx[lu[j]] : 0, dl, 0) < 0) continue; int n = own[j] == 255 ? 100 : next(own[j], i + 1); if (n > bn) bn = n, bj = j; }
			for (int k = i; k < 40; k++) far += ws[k] >> c & 1;
			bp = player(cv[c], x, 1, &bc);
			if (bp >= 0 && (bc == 0 || bn < 99) && (far < 4 || bn < 0)) { take(bp, cv[c], x, 1); pc[bp] = c; continue; }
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
/* A line of 320 pixels in ANTIC mode F: a 0 is COLPF2, the ground; a 1 has COLPF1's luminance in the ground's hue. Another hue comes from a player four times as wide
   that lies on the ink, on a black ground: it has the ink's hue and luminance 0, a bit of it for each byte of the line. Both registers are written again in the line's gaps.
   l, r: the colours of a cell's two halves */
static u8 cv[33], ia[32], ib[32];
static u8 nb[33];				/* in how many of the bytes a colour is */
static int lum(int j, int k, int g)		/* colour j as ink k on ground g. In another hue: tinted black; what players can mend (four lie on 32 bytes); what they can't */
{
	int c = cv[j], d = (c & 14) - (k & 14); d *= d; if ((c ^ g) < 16) return d;
	return d + (!(c & 14) ? 2 : !(g & 14) && nb[j] <= 32 ? 1 : (c & 14) > 4 ? 4 : 1 + (c & 14) / 2);
}
static int NOINL hires(const u32 *cells, const u8 *l, const u8 *r, u8 *out, u8 *pl)
{
	const u8 *p = (const u8 *)cells; int nc = 1, g = preg[3], k = preg[2] & 14; u32 seen = 0, ok = 0, on = 0; u8 tb[32], hue[40], gr[4] = { 0 };
	cv[0] = l[0]; memset(ws, 0, sizeof ws);
	for (int x = 0; x < 160; x++) { int v = p[x]; if (!(seen >> v & 1)) { seen |= 1u << v; for (int h = 0; h < 2; h++) { int c = h ? r[v] : l[v], j = 0; while (j < nc && cv[j] != c) j++; if (j == nc) cv[nc++] = c; if (h) ib[v] = j; else ia[v] = j; } } ws[x >> 2] |= 1u << ia[v] | 1u << ib[v]; }
	if (preg[0] != cv[0]) { int s = slot(0, 99, 1); if (s >= 0) put(s, 0, cv[0]); }
	for (int i = 0; i < 40; i++) {
		if (!i || ws[i] & ~ok) {
			/* the two colours it is about, until a third one comes */
			u32 t = ws[i]; int j = i + 1, late, n[33], a = -1, b = -1, x0 = i * 4;
			while (j < 40 && __builtin_popcount(t | ws[j]) < 3) t |= ws[j++];
			late = i ? x0 + 2 * (j - i) : 0;		/* no gap for the write: up to half of what it is for may go by */
			memset(n, 0, nc * sizeof *n); for (int x = x0; x < j * 4; x++) n[ia[p[x]]]++, n[ib[p[x]]]++;
			memset(nb, 0, nc); for (int y = i; y < j; y++) for (int c = 0; c < nc; c++) nb[c] += ws[y] >> c & 1;
			for (int c = 0; c < nc; c++) if (n[c]) { if (a < 0 || n[c] > n[a]) b = a, a = c; else if (b < 0 || n[c] > n[b]) b = c; }
			if (b < 0) b = a;
			const u8 cg[5] = { g, g, g, cv[a], cv[b] }, ck[5] = { k, cv[a], cv[b], cv[b], cv[a] }; int e[5];
			for (int q = 0; q < 5; q++) { e[q] = 2 * (cg[q] != g) + ((ck[q] & 14) != k); for (int c = 0; c < nc; c++) if (n[c]) { int d = 2 * dist(cg[q], cv[c]), f = lum(c, ck[q], cg[q]); e[q] += n[c] * (d < f ? d : f); } }
			for (int m = 0; m < 5; m++) {		/* the best of them that there is time for: both registers or none */
				int q = 0; for (int c = 1; c < 5; c++) if (e[c] < e[q]) q = c;
				int G = cg[q], K = ck[q] & 14; if (G == g && K == k) break;
				typeof(fr[0]) was[8]; int wn = nf, s1 = 0, s2 = 0; memcpy(was, fr, sizeof fr);
				if (G != g) {		/* the ground: from the last pixel that isn't of its colour to the first that isn't */
					int w = G == cv[a] ? a : b, y = x0, d = x0; while (y && ia[p[y - 1]] == w && ib[p[y - 1]] == w) y--;
					if (g == G) while (d < 159 && ia[p[d]] == w && ib[p[d]] == w) d++;
					s1 = slot(y ? gx[y] : 0, fx[d + 1 > late ? d + 1 : late], 1); }
				if (K != k && s1 >= 0) {		/* the ink: from the last 1 to the next */
					int y = x0, d = x0; u32 is = 0; if (i) while (y && !tb[p[y - 1]]) y--;
					for (int c = 0; c < nc; c++) if (lum(c, K, G) < 2 * dist(G, cv[c])) is |= 1u << c;
					while (d < 159 && !((1u << ia[p[d]] | 1u << ib[p[d]]) & is)) d++;
					s2 = slot(y ? gx[y] : 0, fx[d + 1 > late ? d + 1 : late], 1); }
				if (s1 >= 0 && s2 >= 0) { if (G != g) put(s1, 3, g = G); if (K != k) put(s2, 2, k = K); break; }
				memcpy(fr, was, sizeof fr); nf = wn; e[q] = 1 << 30; }
			on = ok = 0;
			for (int c = 0; c < nc; c++) { int d = 2 * dist(g, cv[c]), f = lum(c, k, g); if (f < d) on |= 1u << c; if (!d || f < 5) ok |= 1u << c; }
			for (int v = 0; v < 32; v++) if (seen >> v & 1) tb[v] = (on >> ia[v] & 1) << 1 | (on >> ib[v] & 1); }
		out[i] = tb[p[i * 4]] << 6 | tb[p[i * 4 + 1]] << 4 | tb[p[i * 4 + 2]] << 2 | tb[p[i * 4 + 3]];
		hue[i] = g; if (ws[i] & on && !(g & 14)) for (int c = 0; c < nc; c++) if (ws[i] & on & 1u << c && (cv[c] ^ g) > 15 && cv[c] & 14) { hue[i] = (cv[c] & 0xF0) | (g & 14); break; }
		if (hue[i] == g) hue[i] = 255; }
	for (int i = 0; i < 40; i++) if (hue[i] != 255) { int q, n; for (q = 0; q < 4; q++) if (pu[q] && preg[4 + q] == hue[i] && i * 4 < preg[8 + q] - 48 + 32) break;
		if (q == 4) { q = player(hue[i], i * 4, 4, &n); if (q < 0) continue; take(q, hue[i], i * 4, 4); }
		gr[q] |= 0x80 >> (i * 4 - (preg[8 + q] - 48)) / 4; }
	for (int q = 0; q < 4; q++) pl[q << 8] = gr[q];
	return 0x0F;
}
int NOINL pic_line(const u32 *cells, int mode, u8 *out, u8 *pl, ev_t *ev, int t0)
{
	pe = ev; pn = 0; memset(pu, 0, sizeof pu); fr[0].a = t0 + 1; fr[0].b = 200; nf = 1;
	if (mode < 2) pic_ir = lores(cells, col7, out, pl);
	else {	/* a cell's two pixels: 320A/C each a colour 2 of its palette or the background; 320B/D two bits of one or the other palette */
		static u8 l[32], r[32]; u32 two = 0; const u8 *p = (const u8 *)cells;
		for (int v = 0; v < 32; v++) { int a = v & 0x1E, b = (v & 0x1C) | (v & 1) << 1; if (mode == 2) a = (v & 18) | (v >> 3 & 1), b = (v & 16) | (v >> 2 & 1) | (v & 1) << 1; l[v] = col7[a]; r[v] = col7[b]; if (l[v] != r[v]) two |= 1u << v; }
		/* pairs that differ: none, or few in a line of many colours (a map's coast): 160 pixels show it better */
		int n = 0, k = 0; u8 a[32] = { 0 }; for (int x = 0; x < 160; x++) n += two >> p[x] & 1, a[p[x]]++;
		if (n && n <= 64) for (int q = 0; q < 32; q++) if (a[q]) { for (int y = q + 1; y < 32; y++) if (l[y] == l[q]) a[q] += a[y], a[y] = 0; k += a[q] > 9; }
		pic_ir = n && k < 4 ? hires(cells, l, r, out, pl) : lores(cells, l, out, pl); }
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
