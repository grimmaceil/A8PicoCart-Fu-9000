/* stream52.h - the 6502 code a console's core makes of its register writes, each at its cycle (a52.c, a7800/a78.c: one text, each its own S and its
   own copy in RAM). S needs what a52.h's "the stream" and "the field being made" have; EM, hop and pad write the code, emit_line a line's events,
   idle_line the once-a-field chores: ANTIC's list and players' page, and the Atari's inputs */
/* T runs on over the lines in the CPU's free cycles: the real ANTIC steals the same cycles as the emulated one, for it fetches the same list. S.sx: where the stream is, in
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
#ifndef ROOM		/* the bytes a piece must still have where there is time to go on to the next: before a WSYNC, before the event e of z (the 7800's core knows how many it needs) */
#define ROOM	45
#define ROOMZ	45
#define IDLEW	106		/* a chore ends here at the latest */
#endif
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
				if (S.oe - S.o < ROOM && S.sx + 7 <= w - 2) hop(), g -= 3;
				if (S.sx + 4 < S.wm) { int q = S.wm - S.sx - 4; if (q < 2) q = 2; pad(q); g -= q; }		/* not into the line before: that one's cycle 106 is surely over */
				int q = S.sx + 4 + S.xj, rel = S.sx < S.x0p ? w : m->a107 - S.xj - (m->c[q + 1] == m->c[q] + 1);	/* begun in the line before: held, and let go at 106 */
				EM(0x8D); EM(0x0A); EM(0xD4); g -= rel - S.sx; S.sx = rel; wd = 2;
				}
		} else wd = 1;
		if (e == z) break;
		if (S.oe - S.o < ROOMZ && (g == 3 || g > 4) || S.oe - S.o < 24) hop(), g -= 3;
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
	for (; S.chore < NCHORE && t + 12 <= IDLEW; S.chore++) { const u16 *c = chores[S.chore]; int im = c[0] < 0x100;
		EM(im ? 0xA9 : 0xAD); EM(c[0]); if (!im) EM(c[0] >> 8); EM(0x8D); EM(c[1]); EM(c[1] >> 8); t += im ? 6 : 8; S.rv[0] = -1; }
	S.sx = t - S.x0p;
}
