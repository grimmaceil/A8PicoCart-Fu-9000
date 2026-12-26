/**
 * The AY-3-8910 and the YM2149, by events: a level stands until a tone, the noise or the envelope that is heard is due. Included by vgm.c and by
 * ../ay/ay.c, each in its overlay. Rules and mix: AtariAudio (Arnaud Carre, MIT); tick for tick its output (tests/music/run_ay.sh same).
 * A tick is 8 clocks, 250 kHz in the ST; times are ticks of this field. Who writes says when: ay_to(c, t), then ay_w. A field: snd_end(n) its
 * last tick, ay_to(c, that) and ay_end, snd_out.
 * What isn't heard runs on: its edges are counted when it is heard again, by one divide. A SID voice, silent half its time, loses its pitch else.
 * The output: every change of a level goes into its quarter of a scan line and the next, split where in it the tick lies, so a step is the
 * wave's mean over it; then the filter of mos_tab.h, 32 steps to an output.
 * It uses core 0's hardware divider unsaved, as mos.c does.
 */
#ifndef FAST
#define FAST	__attribute__((noinline))
#endif
#define TAPS	32
#ifdef __arm__
#define SIO		((volatile uint32_t *)0xD0000060)
static inline uint32_t udiv(uint32_t a, uint32_t b) { SIO[0] = a, SIO[1] = b; __asm volatile("b 1f\n1: b 1f\n1: b 1f\n1: b 1f\n1:"); return SIO[4]; }	// (its 8 cycles)
#else
static inline uint32_t udiv(uint32_t a, uint32_t b) { return a / b; }
#endif

extern const uint8_t ay_mix[5984];		// ay_mix.c, in flash
typedef struct {
	int t, due[4], per[4], ndue, nper;	// the tick reached; the three tones' next edges (3: the envelope's next step, a tick late), the noise's next bit
	uint32_t rnd, fix, mul, key, clk;	// the levels that stand, 5 bits a voice; 1 at each voice the envelope drives; the levels that sound; the clock, Hz
	uint8_t r[14], cut, dirty, edge, noise, toff, noff, live, hiss, envv, epos, seg, out, v0, wn;	// bits 0-2 the voices; v0: its first of mu.wave, wn: its points made
} AY;
static struct {
	uint32_t spt, at;					// steps a tick, 12.20; where in the field's first step its tick 0 lies
	int lvl, q[TAPS + VID_LINES * 4 + 4];	// the last 32 steps, then the field's: the level's changes while it is made, levels after
} snd;

static void snd_open(uint32_t clk) { snd.spt = (((uint64_t)mu.rate << 25) + clk / 2) / clk, snd.at = snd.lvl = 0, memset(snd.q, 0, sizeof snd.q); }		// (4 x rate / (clk / 8))
static int snd_end(int n) { return udiv(((uint32_t)n << 22) - snd.at + snd.spt - 1, snd.spt); }		// the first tick that isn't before the end of n lines
static inline void put(uint32_t p, int d)		// the level changes by d at p, a step's 1/2^20
{
	uint32_t f = p >> 8 & 0xFFF;
	int *q = snd.q + TAPS + (p >> 20);
	q[0] += d * (int)(4096 - f), q[1] += d * (int)f;
}
static FAST void snd_out(int32_t *out, int n, int end)
{
	static const int16_t fir[16] = {-173, -196, -144, 60, 356, 577, 518, 74, -643, -1278, -1348, -473, 1393, 3858, 6193, 7610};
	int *q = snd.q + TAPS, *p, l = snd.lvl, s;
	for (p = q; p < q + n * 4; p++)
		l += *p, *p = l >> 6;
	snd.lvl = l;
	for (p = q - TAPS + 4; p < q - TAPS + n * 4 + 4; p += 4) {
		s = 0;
#define F(i) s += (p[i] + p[31 - i]) * fir[i];
		F(0) F(1) F(2) F(3) F(4) F(5) F(6) F(7) F(8) F(9) F(10) F(11) F(12) F(13) F(14) F(15)
		*out++ = s >> 14;
	}
	snd.at += end * snd.spt - ((uint32_t)n << 22);
	memcpy(snd.q, q + n * 4 - TAPS, (TAPS + 4) * 4);		// (four of the next field's, begun)
	memset(q + 4, 0, sizeof snd.q - (TAPS + 4) * 4);
}

static void ay_init(AY *c, uint32_t clk, int v0)
{
	memset(c, 0, sizeof *c);
	for (int v = 0; v < 4; v++)
		c->per[v] = c->due[v] = 1;
	c->ndue = 1, c->nper = 2, c->rnd = 1, c->noise = 7, c->key = 0, c->seg = 0x2A, c->epos = 64, c->clk = clk, c->v0 = v0;
	c->r[7] = 63, c->dirty = 1;
}
static void ay_skip(AY *c, int v)				// tone v's edges, the envelope's steps, to now: it ran unheard
{
	uint32_t n = udiv(c->t - c->due[v], c->per[v]) + 1;
	c->due[v] += n * c->per[v];
	if (v < 3)
		c->edge ^= (n & 1) << v;
	else
		n += c->epos, c->epos = n < 128 ? n : 64 | (n & 63);
}
static void ay_hold(AY *c, int v)				// ... before a write moves its next one: once a tick, as that may then lie behind
{
	if (!(c->cut >> v & 1) && c->due[v] <= c->t)
		ay_skip(c, v);
	c->cut |= 1 << v;
}
static FAST void ay_w(AY *c, uint32_t r, uint32_t d)
{
	static const uint8_t mask[14] = {255, 15, 255, 15, 255, 15, 31, 63, 31, 31, 31, 255, 255, 15};
	// a shape's four parts of 32 steps, 2 bits each from the top: 0 falls, 1 rises, 2 rests at 0, 3 at 31. The last two repeat
	static const uint8_t seg[16] = {0x2A, 0x2A, 0x2A, 0x2A, 0x6A, 0x6A, 0x6A, 0x6A, 0x00, 0x2A, 0x11, 0x3F, 0x55, 0x7F, 0x44, 0x6A};
	int v, p;
	c->dirty = 1;
	if (r == 0x1E)								// the converter's own: these voices' tones start again ("sync square", a timer's work in the ST)
		for (v = 0; v < 3; v++)
			if (d >> v & 1)
				ay_hold(c, v), c->edge ^= 1 << v, c->due[v] = c->t + c->per[v];
	if (r > 13)
		return;
	c->r[r] = d &= mask[r];
	if (r < 6 || r == 11 || r == 12) {			// a period: what is left of the old one moves by the difference. 0 counts as 1
		v = r < 6 ? r >> 1 : 3, r = r < 6 ? r & 6 : 11;
		p = c->r[r] | c->r[r + 1] << 8, p += !p;
		ay_hold(c, v), c->due[v] += p - c->per[v], c->per[v] = p;
	} else if (r == 6)
		p = d ? d * 2 : 2, c->ndue += p - c->nper, c->nper = p;		// (it counts every second tick)
	else if (r == 13)
		c->seg = seg[d], c->epos = 0, c->cut |= 8, c->due[3] = c->t + c->per[3];
}
static void ay_regs(AY *c)						// what the writes changed, once before it runs on
{
	int v, b, l;
	c->toff = c->r[7] & 7, c->noff = c->r[7] >> 3, c->live = c->hiss = c->envv = c->dirty = c->fix = c->mul = 0;
	for (v = 0, b = 1; v < 3; v++, b += b) {
		if (!(c->r[v * 2] | c->r[v * 2 + 1]))
			c->toff |= b, c->noff |= b;			// period 0: a voice held high, as for samples, whatever the noise
		l = c->r[8 + v];
		if (l & 16)
			c->envv |= b, c->mul |= 1 << v * 5;
		else if (l)
			c->fix |= (l * 2 + 1) << v * 5;
		if (l)
			c->live |= b & ~c->toff, c->hiss |= b & ~c->noff;
	}
	for (v = 0; v < 4; v++)
		if (c->cut >> v & 1 && c->due[v] <= c->t)
			c->due[v] = c->t + 1;
	for (c->cut = 0; c->ndue <= c->t; )
		c->ndue += 2;
}
static void ay_wave(AY *c, uint32_t n)			// mu.wave's points before n: the voices as they stand
{
	int8_t *w = mu.wave[c->v0] + c->wn;
	int a = (c->key & 31) * 4, b = (c->key >> 5 & 31) * 4, d = c->key >> 10 << 2;
	for (; c->wn < n; c->wn++, w++)
		w[0] = a, w[MU_POINTS] = b, w[MU_POINTS * 2] = d;
}
static FAST void ay_run(AY *c, int to)
{
	static const uint16_t on[8] = {0, 0x1F, 0x3E0, 0x3FF, 0x7C00, 0x7C1F, 0x7FE0, 0x7FFF},
		tet[32] = {0, 1, 4, 10, 20, 35, 56, 84, 120, 165, 220, 286, 364, 455, 560, 680, 816, 969, 1140, 1330, 1540, 1771, 2024, 2300, 2600, 2925, 3276, 3654, 4060, 4495, 4960, 5456},
		tri[32] = {0, 1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 66, 78, 91, 105, 120, 136, 153, 171, 190, 210, 231, 253, 276, 300, 325, 351, 378, 406, 435, 465, 496};
	int t = c->t, k, v, moves;
	uint32_t m, lv, x, y, z;
	if (c->dirty)
		ay_regs(c);
	for (v = 0; v < 3; v++)
		if (c->live >> v & 1 && c->due[v] <= t)
			ay_skip(c, v);
	if (c->envv && c->due[3] <= t)
		ay_skip(c, 3);
	lv = c->fix, moves = c->envv;
	do {
		k = to;
		if (moves) {
			if (c->due[3] == t + 1)				// (it tells in the tick it falls in, the others after theirs)
				c->due[3] += c->per[3], c->epos = c->epos == 127 ? 64 : c->epos + 1;
			x = c->epos & 31, y = c->seg >> (6 - (c->epos >> 5) * 2) & 3;
			lv = c->fix + c->mul * (y == 1 ? x : y == 0 ? 31 - x : y == 2 ? 0 : 31);
			moves = c->epos < 32 || !(y & 2);	// (at rest: for good)
			if (moves && c->due[3] <= k)
				k = c->due[3] - 1;
		}
		m = lv & on[(c->edge | c->toff) & (c->noise | c->noff)];
		if (m != c->key) {
			x = snd.at + t * snd.spt;
			if (x >> 23 != c->wn)
				ay_wave(c, x >> 23);
			c->key = m;
			uint32_t a = m & 31, b = m >> 5 & 31, d = m >> 10;		// the table wants them in order
			if (a < b) y = a, a = b, b = y;
			if (b < d) y = b, b = d, d = y;
			if (a < b) y = a, a = b, b = y;
			z = ay_mix[tet[a] + tri[b] + d];
			put(x, z - c->out), c->out = z;
		}
		if (c->hiss && c->ndue < k)
			k = c->ndue;
		for (v = 0; v < 3; v++)
			if (c->live >> v & 1 && c->due[v] < k)
				k = c->due[v];
		t = k;
		for (v = 0; v < 3; v++)
			if (c->live >> v & 1 && c->due[v] <= t)
				c->due[v] += c->per[v], c->edge ^= 1 << v;
		while (c->ndue <= t)
			x = (c->rnd ^ c->rnd >> 2) & 1, c->rnd = c->rnd >> 1 | x << 16, c->ndue += c->nper, c->noise = x ? 7 : 0;
	} while (t < to);
	c->t = t;
}
static inline void ay_to(AY *c, int t) { if (t > c->t) ay_run(c, t); }
static void ay_end(AY *c, int e)				// the field ends at tick e: times are the next one's; the notes
{
	ay_to(c, e), ay_wave(c, mu.lines / 2);
	for (int v = 0; v < 4; v++) {
		if (!(c->cut >> v & 1) && c->due[v] <= e)
			ay_skip(c, v);
		c->due[v] -= e;
	}
	c->ndue -= e, c->t = c->wn = 0;
	for (int v = 0; v < 3; v++)					// a tone's: clock / 16 / period; the envelope's, where it alone makes one: 32 steps a turn
		mu.note[c->v0 + v] = c->live >> v & 1 ? c->per[v] > 12 ? mu_note(udiv(c->clk, c->per[v])) : 0
			: c->envv >> v & 1 && (c->epos < 32 || !(c->seg & 2)) && c->per[3] < 256 ? mu_note(udiv(c->clk >> 4, c->per[3])) : 0;
}
