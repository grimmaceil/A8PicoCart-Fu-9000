/* a78_pic.c - a line of the 7800's 160 cells on the Atari (a78.h). The 7800 has 25 colours a line, ANTIC mode E four: COLBK is always the 7800's background (so
   the border is right), COLPF0-2 and four players take the rest, and all of them are written again inside the line where time is: a sprite multiplexer. A write is
   6 cycles (LDA #, STA); four fit in the blank, about five more while the line is drawn. One pass from left to right decides: a colour that isn't there takes a
   player if the line wants it in few words, else the playfield register whose change gains most (lack); with no time for either, or nothing gained, the nearest
   colour there is. Over 59 games 1.2 % of the pixels have another colour than on the 7800.
   The 320-pixel modes: ANTIC mode F, where they need it (hires). Licence: GPL-3, as a78.c. */
#include "a78.h"
#include <string.h>
u8 col7[32], preg[16] __attribute__((aligned(4))), pic_ir, pic_gen;
#define NOINL	__attribute__((noinline))
#define SMALL	__attribute__((noinline, optimize("Os")))	/* (RAM is short: what few lines need) */
static u8 fx[164], hx[164], gx[164];			/* pixel -> the last free cycle whose write of a colour is there in time; of a player's place; the first whose write leaves the pixels before it alone. Both + 8: the blank before the line counts from -1 on */
static const u8 rr[16] = { 26, 22, 23, 24, 18, 19, 20, 21, 0, 1, 2, 3, 8, 9, 10, 11 };	/* preg's registers in GTIA */
/* Most lines change nothing: a table says how each of the 32 cells is shown with the registers as they are, and lives from line to line. Only a word with a cell that
   isn't there is planned (0x80 in the table); the line's colours are counted then, from that word on */
static const u32 *cel; static u8 *pix, ready, gr[4];
static u8 id[32], ie[32], cv[33], many[33], again[33], fa[33]; static int nc;	/* the line's colours, each once; not a player's figure up to that word; a cell's (its left and right half's) */
static u32 ws[41];					/* a word's colours, as a set of them */
static struct { s16 a, b; } fr[8]; static int nf;	/* the line's free time, in holes */
static ev_t *pe; static int pn;

/* a write that is done at a or later, at b or before: its cycle, or -1. take: it is made */
static int slot(int a, int b, int take)
{
	a -= 6; b -= 6;
	for (int i = 0; i < nf; i++) { int s = fr[i].a, e = fr[i].b; if (s > b) break; if (s < a) s = a; if (s > b || s + 6 > e) continue;
		if (take) { int l = s - fr[i].a > 5, r = e - s > 11;		/* what is left of the hole, before and behind it, if a write fits there */
			if (l && r && nf < 8) { for (int k = nf++; k > i; k--) fr[k] = fr[k - 1]; fr[i].b = s; fr[i + 1].a = s + 6; }
			else if (l) fr[i].b = s; else if (r) fr[i].a = s + 6; else for (nf--; i < nf; i++) fr[i] = fr[i + 1]; }
		return s + 6; }
	return -1;
}
static void put(int x, int r, int v) { preg[r] = v; x -= 8; int i = pn++; while (i && pe[i - 1].x > x) pe[i] = pe[i - 1], i--; pe[i].x = x; pe[i].r = rr[r]; pe[i].v = v; }
/* the players, each once in a line (ANTIC loads its shape once; a second place with a second shape would be three writes more, and gains nothing over the games).
   player(): the one that shows colour c from pixel x on with the fewest writes (its colour, place, size; what it has from the line above costs nothing), or -1;
   w: 1 or 4 pixels a bit */
static u8 pu[4];
static int at(int p, int x, int w) { int d = x - (preg[8 + p] - 48); return d >= 0 && d < 8 * w && !(d & (w - 1)) && (preg[12 + p] ? 4 : 1) == w; }
/* the write of its new place: before the old one, if that lies to the left on the screen, or this line's shape shows there too */
static int move(int p, int x, int k) { int o = preg[8 + p] - 48; return slot(0, hx[o >= x || o <= (preg[12 + p] ? -32 : -8) ? x : o < 0 ? 0 : o], k); }
static int SMALL player(int c, int x, int w, int *n)
{
	int bp = -1; *n = 99;
	for (int p = 0; p < 4; p++) { if (pu[p]) continue;
		int go = !at(p, x, w), k = (preg[4 + p] != c) + (go ? 1 + ((preg[12 + p] ? 4 : 1) != w) : 0), s = -6, i;
		if (k >= *n) continue; for (i = 0; i < k; i++) { s = go && !i ? move(p, x, 0) : slot(s + 6, hx[x], 0); if (s < 0) break; }
		if (i == k) *n = k, bp = p; }
	return bp;
}
static void SMALL take(int p, int c, int x, int w)
{
	int z = w == 4 ? 3 : 0, b = hx[x]; pu[p] = 1;
	if (!at(p, x, w)) { put(move(p, x, 1), 8 + p, x + 48); if (preg[12 + p] != z) put(slot(0, b, 1), 12 + p, z); }
	if (preg[4 + p] != c) put(slot(0, b, 1), 4 + p, c);
}
static int next(int c, int i) { u32 m = 1u << c; for (; i < 40; i++) if (ws[i] & m) return i; return 99; }
static int dist(int a, int b)		/* two colours: the luminances' difference counts most */
{
	static const u8 H[16] = { 0,1,2,5,7,9,11,12,12,11,9,7,5,2,1,1 };
	int l = (a & 14) - (b & 14), h = a >> 4, k = b >> 4; return l * l / 2 + (h == k ? 0 : !h || !k ? 3 : H[(h - k) & 15]);
}

static int idof(int c) { int j = 0; while (j < nc && cv[j] != c) j++; if (j == nc) cv[nc++] = c; return j; }
static void NOINL count(int i, const u8 *l, const u8 *r)
{
	u32 of[32] = { 0 }, pw = ~cel[i], set = 0; ready = 1; nc = 0; memset(ws, 0, i * 4);
	for (; i < 40; i++) { u32 w = cel[i];
		if (w != pw) { const u8 *v = (const u8 *)(cel + i); pw = w; set = 0; for (int q = 0; q < 4; q++) { int c = v[q]; if (!of[c]) { of[c] = 1u << (id[c] = idof(l[c])); if (r) of[c] |= 1u << (ie[c] = idof(r[c])); } set |= of[c]; } }
		ws[i] = set; }
	memset(many, 0, nc); memset(again, 0, nc); memset(fa, 0, nc);
}

/* ---- 160 pixels ---- */
static u8 ct[32], ctg; static const u8 *ctc; static u32 ctk; static int own[4], nu[4];	/* a cell: its register, or 0x80 + the nearest one's, 0x90: not looked for; made for: pic_gen, col, COLBK-COLPF2. own: the colour a register has; nu: the word that uses it next */
static int last(int j, int i)			/* the pixel after the last one before word i that register j shows */
{
	while (i--) { int b = pix[i] ^ 0x55 * j, z = ~(b | b >> 1) & 0x55; if (z) return i * 4 + (z & 1 ? 4 : z & 4 ? 3 : z & 16 ? 2 : 1); }
	return 0;
}
static int cover(int c, int x) { for (int p = 0; p < 4; p++) if (pu[p] && preg[4 + p] == c && (u32)(x - preg[8 + p] + 48) < 8) return p; return -1; }
/* colour c: its pixels in words i to e; how wrong the nearest of the registers is for it, if register j had colour o (-1: as they are) */
static int px(int c, int i, int e) { int n = 0; for (; i < e; i++) if (ws[i] >> c & 1) { const u8 *v = (const u8 *)(cel + i); n += (id[v[0]] == c) + (id[v[1]] == c) + (id[v[2]] == c) + (id[v[3]] == c); } return n; }
static int off(int c, int j, int o) { int d = 9999; for (int q = 0; q < 4; q++) { int e = dist(q == j ? cv[o] : preg[q], cv[c]); if (e < d) d = e; } return d; }
static int NOINL lack(int i, const u8 *col, int *lost)	/* word i has a cell that isn't there; lost: nor can be */
{
	const u8 *v = (const u8 *)(cel + i); int o = 0; u32 no = 0;
	if (!ready) { count(i, col, 0); for (int j = 1; j < 4; j++) { own[j] = -1; nu[j] = 0; for (int c = 0; c < nc; c++) if (cv[c] == preg[j] && cv[c] != preg[0]) own[j] = c; } }	/* (the background's colour: COLBK shows it, the register is free) */
	for (int q = 0; q < 4; q++) if (ct[v[q]] & 0x80) { int x = i * 4 + q, k = col[v[q]], c = id[v[q]], bj = 0, ba = 0, bp = -1, bc, dl = fx[x], fr = 0, a[4];
		if (no >> c & 1) continue;
		if (i < again[c]) { no |= 1u << c; continue; }		/* (looked for in vain a few words ago) */
		if (cover(k, x) >= 0) continue;
		for (int j = 1; j < 4 && !fr; j++) { a[j] = -1; if (own[j] >= 0) { if (ws[i] >> own[j] & 1) continue; if (nu[j] <= i) nu[j] = next(own[j], i + 1); if (nu[j] == i + 1) continue; }
			int y = last(j, i); if (y) y = gx[y]; if (slot(y, dl, 0) < 0) continue;
			a[j] = y; if (own[j] < 0 || nu[j] > 98) fr = bj = j, ba = y; }		/* a register that isn't used again */
		if (!many[c]) { int n = 0; for (int y = i; y < 40 && n < 4; y++) n += ws[y] >> c & 1; many[c] = 1 + (n > 3); }
		if (!fr || many[c] < 2) { bp = player(k, x, 1, &bc); if (bp >= 0 && many[c] < 2 && (!bc || !fr)) { take(bp, k, x, 1); continue; } }
		if (!fr) { int best = 0, w = 3 * off(c, -1, 0);		/* the one whose change gains most: what c wins, less a quarter, against what its colour loses till there is time to give it back (word b: the more colours, the later) */
			for (int j = 1; j < 4; j++) if (a[j] >= 0) { int n = nu[j], b = n, s = slot(a[j], dl, 0), g; while (!(ws[b - 1] >> c & 1)) b--;
				b = gx[b * 4]; s = slot(b < s + 6 ? s + 6 : b, 127, 0); if (s >= 0 && nc > 5) s += (nc - 5) * 3; b = s < 0 || s > 127 ? 40 : (2 * mpic.c[s - 8] - 44) / 4; if (b < n) b = n; if (b > 40) b = 40;
				g = w * px(c, i, b) - 4 * px(own[j], n, b) * off(own[j], j, c) + n; if (g > best) best = g, bj = j, ba = a[j]; }
			if (!bj && bp >= 0) { take(bp, k, x, 1); continue; } }
		if (bj) { put(slot(ba, dl, 1), bj, k); own[bj] = c; nu[bj] = 0; for (int y = 0; y < 32; y++) if (col[y] == k) ct[y] = bj; else if (ct[y] == bj || ct[y] & 0x80) ct[y] = 0x90; }
		else no |= 1u << c, again[c] = i + 4; }
	*lost = no != 0;
	for (int q = 0; q < 4; q++) { int t = ct[v[q]], x = i * 4 + q, k = col[v[q]];
		if (t & 0x80) { int p = cover(k, x); if (p >= 0) gr[p] |= 0x80 >> (x - preg[8 + p] + 48), t = 0;
			else { if (t == 0x90) { int b = 9999; for (int j = 0; j < 4; j++) { int d = dist(preg[j], k); if (d < b) b = d, t = j; } ct[v[q]] = 0x80 | t; } t &= 3; } }
		o = o << 2 | t; }
	return o;
}
static int NOINL lores(const u8 *col)
{
	u32 pw = ~cel[0]; int o = 0, re = 99; u8 *out = pix;
	if (preg[0] != col[0]) put(slot(0, 99, 1), 0, col[0]);
	if (*(u32 *)preg != ctk || col != ctc || pic_gen != ctg) for (int v = 0; v < 32; v++) { int c = col[v]; ct[v] = c == preg[0] ? 0 : c == preg[1] ? 1 : c == preg[2] ? 2 : c == preg[3] ? 3 : 0x90; }
	for (int i = 0; i < 40; i++) { u32 w = cel[i];
		if (w != pw || i == re) { const u8 *v = (const u8 *)(cel + i); u32 a = ct[v[0]], b = ct[v[1]], c = ct[v[2]], d = ct[v[3]]; pw = w; o = a << 6 | b << 4 | c << 2 | d; if ((a | b | c | d) & 0x80) { int no; o = lack(i, col, &no); if (no) re = i + 4; else pw = ~cel[i + 1]; } }		/* (the same word again: looked for again when lack() does) */
		out[i] = o; }
	ctk = *(u32 *)preg; ctc = col; ctg = pic_gen; return 0x0E;
}

/* ---- 320 pixels: ANTIC mode F ---- */
/* A 0 is COLPF2, the ground; a 1 has COLPF1's luminance in the ground's hue. What the two can't show, a small figure of whole cells, is a player's, over zeros (figs). Another hue
   for ink comes from a player four times as wide that lies on it, on a black ground: it has the ink's hue and luminance 0, a bit of it for each byte of the line (hue).
   Both registers are written again in the line's gaps (change). */
static u8 l[32], r[32], two[32], lrg, lrm;	/* the colours of a cell's two halves, whether they differ; made for pic_gen and the mode */
static u8 hb[32], hbg, hbm; static u16 hbk;	/* a cell: its two bits, 0x40: a player's hue on it, 0x80: not there, 0x10, 0x20: that is its left half's, 0xFF: not looked for; for pic_gen, the mode, COLPF1 and 2 */
static int keep;				/* up to which byte the registers are best left as they are */
static int lum(int c, int k, int g)	/* colour c as ink k on ground g. In another hue: tinted black; what players can mend; what they can't */
{
	int d = (c & 14) - (k & 14); d *= d; if ((c ^ g) < 16) return d;
	return d + (!(c & 14) ? 1 : !(g & 14) ? 1 : (c & 14) > 4 ? 4 : 1 + (c & 14) / 2);
}
static int half(int c)			/* how a colour is shown: 1 ink, 0x40 with a hue, 0x80 not as it is */
{
	int g = preg[3], d = 2 * dist(g, c), f = lum(c, preg[2], g), b = f < d; return b | (d && f ? 0x80 : 0) | (b && !(g & 14) && c & 14 && (c ^ g) > 15 ? 0x40 : 0);
}
static int look(int v) { int a = half(l[v]), b = half(r[v]); return hb[v] = (a | b) & 0xC0 | a >> 2 & 0x30 | (a & 1) << 1 | (b & 1); }
static int SMALL change(int i)		/* other colours from byte i on, if they are better */
{
	const u8 *p = (const u8 *)cel; if (!ready) count(i, l, r);
	/* the two colours it is about, until a third one comes */
	u32 t = ws[i]; int j = i + 1, w, late, n[33], a = -1, b = -1, x0 = i * 4, g = preg[3], k = preg[2] & 14, e[5];
	while (j < 40) { u32 u = t | ws[j], o = u & u - 1; if (o & o - 1) break; t = u; j++; }
	late = i ? x0 + 2 * (j - i) : 0;		/* no gap for the write: up to half of what it is for may go by */
	/* what it costs is counted on to where the line's free time lets them be changed back */
	w = j; if (i) { int y = i, s; while (y && !pix[y - 1]) y--; s = slot(y ? gx[y * 4] : 0, 127, 0); if (s > 1 && (s = (2 * mpic.c[s - 2] - 44) / 4) > w) w = s < 40 ? s : 40; }
	memset(n, 0, nc * sizeof *n); for (int x = x0; x < w * 4; x++) n[id[p[x]]]++, n[ie[p[x]]]++;
	for (int c = 0; c < nc; c++) if (n[c] && t >> c & 1) { if (a < 0 || n[c] > n[a]) b = a, a = c; else if (b < 0 || n[c] > n[b]) b = c; }
	if (a < 0) return 0; if (b < 0) b = a;		/* (players took them all) */
	const u8 cg[5] = { g, g, g, cv[a], cv[b] }, ck[5] = { k, cv[a], cv[b], cv[b], cv[a] };
	for (int q = 0; q < 5; q++) { e[q] = 2 * (cg[q] != g) + ((ck[q] & 14) != k); for (int c = 0; c < nc; c++) if (n[c]) { int d = 2 * dist(cg[q], cv[c]), f = lum(cv[c], ck[q], cg[q]); e[q] += n[c] * (d < f ? d : f); } }
	for (int m = 0; m < 5; m++) {		/* the best of them that there is time for: both registers or none */
		int q = 0; for (int c = 1; c < 5; c++) if (e[c] < e[q]) q = c;
		int G = cg[q], K = ck[q] & 14, wn = nf, s1 = 0, s2 = 0; if (G == g && K == k) { if (!m) keep = j; return 0; }
		typeof(fr[0]) was[8]; memcpy(was, fr, sizeof fr);
		if (G != g) {		/* the ground: from the last pixel that isn't of its colour to the first that isn't */
			int w = G == cv[a] ? a : b, y = x0, d = x0; while (y && l[p[y - 1]] == cv[w] && r[p[y - 1]] == cv[w]) y--;
			if (g == G) while (d < 159 && id[p[d]] == w && ie[p[d]] == w) d++;
			s1 = slot(y ? gx[y] : 0, fx[d + 1 > late ? d + 1 : late], 1); }
		if (K != k && s1 >= 0) {		/* the ink: from the last 1 to the next */
			int y = i, d = x0; u32 is = 0; while (y && !pix[y - 1]) y--;
			for (int c = 0; c < nc; c++) if (lum(cv[c], K, G) < 2 * dist(G, cv[c])) is |= 1u << c;
			while (d < 159 && !((1u << id[p[d]] | 1u << ie[p[d]]) & is)) d++;
			s2 = slot(y ? gx[y * 4] : 0, fx[d + 1 > late ? d + 1 : late], 1); }
		if (s1 >= 0 && s2 >= 0) { if (G != g) put(s1, 3, G); if (K != k) put(s2, 2, K); memset(hb, 255, 32); return 1; }
		memcpy(fr, was, sizeof fr); nf = wn; e[q] = 1 << 30; }
	return 0;
}
static void SMALL hue(int i)		/* byte i has ink of another hue: a player for it. The black between is tinted too: only where the ink is half of its run of bytes or more */
{
	const u8 *v = (const u8 *)(cel + i), *p = (const u8 *)cel; int q = 0, c, d, k, n; while (!(hb[v[q]] & 0x40)) q++;
	d = hb[v[q]] & 0x10; c = d ? l[v[q]] : r[v[q]]; k = c & 0xF0; if (!ready) count(i, l, r);
	d = d ? id[v[q]] : ie[v[q]]; if (i < again[d]) return;		/* (a thin one's run) */
	for (q = 0; q < 4; q++) if (pu[q] && preg[4 + q] == k && (u32)(i * 4 - preg[8 + q] + 48) < 32) break;
	if (q == 4 || !many[d]) { int y = i, m = 0; for (; y < 40 && ws[y] >> d & 1; y++) for (int x = y * 4; x < y * 4 + 4; x++) m += (id[p[x]] == d) + (ie[p[x]] == d);
		if (m < 4 * (y - i)) { again[d] = y; return; } many[d] = 1; }
	if (q == 4) { q = player(k, i * 4, 4, &n); if (q < 0) return; take(q, k, i * 4, 4); }
	gr[q] |= 0x80 >> (i * 4 - preg[8 + q] + 48) / 4;
}
/* word i has colours that aren't there as they should be: a small figure's, in at most 3 words and most of its cells whole, become a player's, a pixel a bit, and the line's two
   stay as they are; ink that a hue can tint only if it is solid. Gives what no player shows; o: its bits */
static int SMALL figs(int i, int *o)
{
	const u8 *v = (const u8 *)(cel + i), *p = (const u8 *)cel; int left = 0; if (!ready) count(i, l, r);
	for (int q = 0; q < 4; q++) { int e = hb[v[q]]; if (!(e & 0x80)) continue;
		int x = i * 4 + q, c = e & 0x20 ? l[v[q]] : r[v[q]], d = e & 0x20 ? id[v[q]] : ie[v[q]], k, n;
		if (i < fa[d]) { left |= e; continue; }		/* (looked at before) */
		if ((k = cover(c, x)) < 0) { int j = i, z = i, a = 0, b = 0, m = x; while (z && ws[z - 1] >> d & 1) z--; while (j < 40 && ws[j] >> d & 1) j++;
			if (j - z < 4) { for (int y = x; y < j * 4; y++) { n = (id[p[y]] == d) + (ie[p[y]] == d); if (n) m = y; if (n == 2) a++; else b += n; } if (a >= b && (!(e & 0x40) || a > m - x)) k = player(c, x, 1, &n); }
			if (k < 0) { fa[d] = j; left |= e; continue; }
			take(k, c, x, 1); for (int y = i; y < 40 && y * 4 < x + 8; y++) ws[y] &= ~(1u << d); }		/* (change() needn't care for it there) */
		gr[k] |= 0x80 >> (x - preg[8 + k] + 48); if (l[v[q]] == c) *o &= ~(0x80 >> 2 * q); if (r[v[q]] == c) *o &= ~(0x40 >> 2 * q); }
	return left;
}
static int bits(int i, int *o) { const u8 *v = (const u8 *)(cel + i); int h = 0; *o = 0; for (int q = 0; q < 4; q++) { int t = hb[v[q]]; if (t == 255) t = look(v[q]); h |= t; *o = *o << 2 | (t & 3); } return h; }
static int NOINL hires(int mode)
{
	u32 pw = ~cel[0]; int o = 0, h = 0; u8 *out = pix; keep = 0;
	if (preg[0] != l[0]) put(slot(0, 99, 1), 0, l[0]);
	if (*(u16 *)(preg + 2) != hbk || pic_gen != hbg || mode != hbm) memset(hb, 255, 32);
	for (int i = 0; i < 40; i++) { u32 w = cel[i];
		if (w != pw) { const u8 *v = (const u8 *)(cel + i); u32 a = hb[v[0]], b = hb[v[1]], c = hb[v[2]], d = hb[v[3]]; pw = w; h = a | b | c | d; o = (a & 3) << 6 | (b & 3) << 4 | (c & 3) << 2 | (d & 3);
			if (h & 0x80 && (h = bits(i, &o)) & 0x80) { h = figs(i, &o); if (h && i >= keep && change(i) && (h = bits(i, &o)) & 0x80) h = figs(i, &o); pw = ~cel[i + 1]; } }
		out[i] = o; if (h & 0x40) hue(i); }
	hbk = *(u16 *)(preg + 2); hbg = pic_gen; hbm = mode; return 0x0F;
}

int NOINL pic_line(const u32 *cells, int mode, u8 *out, u8 *pl, ev_t *ev, int t0)
{
	pe = ev; pn = 0; fr[0].a = t0 + 1; fr[0].b = 200; nf = 1; memset(pu, 0, 4); memset(gr, 0, 4); cel = cells; pix = out; ready = 0;
	if (mode < 2) pic_ir = lores(col7);
	else {	/* a cell's two pixels: 320A/C each a colour 2 of its palette or the background; 320B/D two bits of one or the other palette */
		const u8 *p = (const u8 *)cells; int n = 0, k = 0, m = 0; u32 pw = ~cells[0];
		if (lrg != pic_gen || lrm != mode) { lrg = pic_gen; lrm = mode; for (int v = 0; v < 32; v++) { int a = v & 0x1E, b = (v & 0x1C) | (v & 1) << 1; if (mode == 2) a = (v & 18) | (v >> 3 & 1), b = (v & 16) | (v >> 2 & 1) | (v & 1) << 1; l[v] = col7[a]; r[v] = col7[b]; two[v] = l[v] != r[v]; } }
		for (int i = 0; i < 40; i++, p += 4) { if (cells[i] != pw) pw = cells[i], m = two[p[0]] + two[p[1]] + two[p[2]] + two[p[3]]; n += m; }
		/* pairs that differ: none, or few in a line of many colours (a map's coast), or few in thick coloured letters on black: 160 pixels show it better */
		if (n && n <= 64) { u8 a[32] = { 0 }; p = (const u8 *)cells; for (int x = 0; x < 160; x++) a[p[x]]++; for (int q = 0; q < 32; q++) if (a[q]) { for (int y = q + 1; y < 32; y++) if (l[y] == l[q]) a[q] += a[y], a[y] = 0; k += a[q] > 3; } }
		if (n <= (k - 2) * 8) n = 0;
		if (n && n <= 40 && !(l[0] & 14)) { int in = 0, h = 0; p = (const u8 *)cells; for (int x = 0; x < 160; x++) { int v = p[x], c = l[v] != l[0] ? l[v] : r[v]; if (c != l[0]) in++, h += (c ^ l[0]) > 15; } if (h * 2 > in && n * 4 <= in) n = 0; }
		pic_ir = n ? hires(mode) : lores(l); }
	pl[0] = gr[0]; pl[256] = gr[1]; pl[512] = gr[2]; pl[768] = gr[3];
	return pn;
}
/* ANTIC's own cycles, for no emulated one stands behind these writes: measured in Altirra, whose picture and whose cycle for each of 1,276 writes agree with this to
   the pixel. A drawn line: missile, list, players 0-5 (LMS 6, 7), the 40 bytes 20-98 every second cycle, refresh 25-57 every fourth; a blank one: the refresh.
   x of ev_t is the write's own cycle; WSYNC lets go so that 104 is the last cycle not ours. A colour written in cycle c shows from pixel 2c - 47 on, a place
   counts from 2c - 43 on */
lmap_t mpic, mblk;
static void AT_START lmap(lmap_t *m, int dma)
{
	int n = 0; for (int c = 0; c < 114; c++) { if (c == 104) m->a107 = n, m->a106 = n - 1; if (c >= 25 && c <= 57 && !(c - 25 & 3) || dma && c >= 20 && c <= 98 && !(c & 1)) continue; m->c[n++] = c; }
	m->a114 = n; for (; n < 128; n++) m->c[n] = 114 + n - m->a114;
}
void AT_START pic_init(void)
{
	lmap(&mpic, 1); lmap(&mblk, 0); const lmap_t *m = &mpic;
#define EFF(k, d)	((k) < 8 ? -99 : 2 * m->c[(k) - 8] - (d))
	int top = m->a114 - 7 + 8;			/* (a later one would go on in the next line) */
	for (int x = 0; x < 164; x++) { int k = 0; while (k < top && EFF(k + 1, 47) <= x) k++; fx[x] = k; while (k > 7 && EFF(k, 43) > x) k--; hx[x] = k; k = 0; while (k < 120 && EFF(k, 47) < x) k++; gx[x] = k; }
}
