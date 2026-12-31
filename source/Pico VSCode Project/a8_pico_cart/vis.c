/**
 * The music player's pictures and their palettes (music.h: vis_*). Pure C, no SDK; it runs from flash, its state is mu.vis alone.
 * Most pictures are made a line, or a pair, at a time in px, a byte a pixel, and packed into the line's 40 bytes: put1 one line of one mode,
 * put2 a pair, a luminance line and a hue line of the same pixels, whose places change every field: the eye mixes them to 256 colours (the
 * video player's APAC). Hue 0 is black on a hue line: grey is sharp only where both lines are luminance lines (the toasters).
 * All of them draw mu.rows lines, 128 over the panel or the screen saver's 192. Nothing in them stands still for good: phosphor burns in.
 */
#include <string.h>
#include "music.h"
#include "visart.h"
#include "ear.h"

enum { VIS_EQ, VIS_FLOW, VIS_TOAST, VIS_SCOPE, VIS_AVM, VIS_SIX, VIS_WARP, VIS_WORKS, VIS_LAVA, VIS_SPACE, VIS_DEMO, VIS_SNOW, VIS_DANCE, VIS_FINE, VIS_SPEC, VIS_LAND, VIS_ISO, VIS_NONE, VIS_N };	// fire's order
typedef struct { uint32_t col[80]; uint8_t wheel[256]; uint16_t t1, t2, t3, w, a, b; } flow_t;
typedef struct { uint8_t tx[80]; int16_t e[2], size[2]; uint16_t beat, most; uint8_t hue[2], wait[2], shape, nh, nv; } avm_t;
typedef struct { uint16_t row[8], beat, score; uint8_t x0, y0, x1, y1, c, r, bx, by, age, pad, fill; } six_t;	// (row: a bit a brick, 15)
typedef struct { struct { uint8_t x, y, age, hue; uint16_t seed; } s[5]; uint16_t beat; uint8_t at; } works_t;
typedef struct { uint16_t sum[80], r[5], t; uint8_t inv[256], map[256]; } lava_t;
#define LOUD	170			// (a bin is quieter than its band, the measure)
#define FADE	10			// a line, of 255
#define RIDGES	16
typedef struct { uint8_t row[4][160]; uint16_t top, n; uint8_t rows, from, left; } spec_t;	// (row: the last four lines, line top at top & 3; n: ear's field, the last drawn)
typedef struct { uint8_t h[RIDGES][40], at; } land_t;		// (h: the ridges; the newest at at)
typedef struct {
	ear_t e;
	uint32_t px[20];				// the line being made
	vis_pal_t pal[2];				// this palette and the one before, still in the lines the change hasn't come to
	uint8_t pic, col, wipe, hue;	// the picture, the palette; the change's front (4 lines a step, WIPED: done); the glow's hue
	uint8_t mark;					// the beats / 8 when the palette came
	uint16_t seed;
	union {
		flow_t flow;
		uint32_t way;				// the toasters', 1/64 pixels; the stars', the space's, the demo's
		struct { uint32_t way; uint8_t d, turn; } dance;	// the dance floor's: its way, the dance, the count that ends it
		struct { int8_t old[MU_V][80]; uint8_t gain; } scope;		// (old: the field before's last)
		avm_t avm;
		six_t six;
		works_t works;
		lava_t lava;
		spec_t spec;
		land_t land;
	} u;
} vis_t;
_Static_assert(sizeof(vis_t) <= sizeof mu.vis, "its place in the arena");
static vis_t *const v = (vis_t *)(void *)mu.vis;

static uint32_t rnd(void) { return v->seed = v->seed * 25173 + 13849; }
static uint32_t hash(uint32_t n) { return n *= 2654435761u, n ^= n >> 15, n * 2246822519u; }
static const vis_pal_t *pal(int y) { return &v->pal[y >> 2 >= v->wipe]; }		// line y's palette
#define WIPED	(MU_ROWS / 4)
#define PX	((uint8_t *)v->px)
#define CLEAR()	memset(v->px, 0, sizeof v->px)

// line y out of px's low 4 bits
static void put1(int y, uint32_t line)
{
	uint32_t *d = mu_row(y);
	mu_line[y] = line;
	for (uint32_t *s = v->px; s < v->px + 20; s += 2) {
		uint32_t a = s[0] << 4 | s[0] >> 8, b = s[1] << 4 | s[1] >> 8;
		*d++ = (a & 0xFF) | (a >> 8 & 0xFF00) | (b & 0xFF) << 16 | (b << 8 & 0xFF000000);
	}
}
// line y black; all of them
static void put0(int y)
{
	mu_line[y] = MU_LUM(0);
	memset(mu_row(y), 0, 40);
}
static void black(void)
{
	for (int y = 0; y < mu.rows; y++)
		put0(y);
}
// lines y and y + 1 (y even) out of px's luminance << 4 | hue
static void put2(int y, const vis_pal_t *p)
{
	int f = v->e.n & 1;
	uint32_t *l = mu_row(y + f), *h = mu_row(y + (f ^ 1));
	mu_line[y + f] = MU_LUM(p->row[16]), mu_line[y + (f ^ 1)] = p->mono ? MU_LUM(p->row[16]) : MU_HUE(p->bright);
	for (uint32_t *s = v->px; s < v->px + 20; s += 2) {
		uint32_t a = (s[0] & 0xF0F0F0F0) | (s[0] >> 12 & 0x0F0F0F0F), b = (s[1] & 0xF0F0F0F0) | (s[1] >> 12 & 0x0F0F0F0F);
		*l++ = a = (a & 0xFF) | (a >> 8 & 0xFF00) | (b & 0xFF) << 16 | (b << 8 & 0xFF000000);
		if (!p->mono) {
			a = (s[0] << 4 & 0xF0F0F0F0) | (s[0] >> 8 & 0x0F0F0F0F), b = (s[1] << 4 & 0xF0F0F0F0) | (s[1] >> 8 & 0x0F0F0F0F);
			a = (a & 0xFF) | (a >> 8 & 0xFF00) | (b & 0xFF) << 16 | (b << 8 & 0xFF000000);
		}
		*h++ = a;
	}
}

// 1: 15 bars of 13 or 21 lamps, a falling peak on each, over a floor that mirrors them. Each line its own hue, 16 luminances in it: a lamp is
// round, its colour is its height's
static void eq(void)
{
	static const uint8_t lit[4] = {8, 13, 11, 6}, peak[4] = {13, 15, 15, 12};
	int n = mu.rows / 8 - 3;
	for (int s = n + 2; s >= 0; s--) {			// lamp s, from the top; 0-2 of them: the mirror's, below the floor
		int k = s - 3, m = k < 0 ? ~k : k;		// (k -1: lamp 0's image)
		CLEAR();
		for (int b = 0; b < 15; b++) {
			int h = (v->e.band[b] * n >> 5) - m * 8, t = v->e.top[b] * n >> 8 == m && v->e.top[b] > 6;		// h: in lines of the lamp
			uint8_t *p = PX + 3 + 5 * b;
			for (int x = 0; x < 4; x++) {
				int l = t ? peak[x] : h <= 0 ? 1 : h > 7 ? lit[x] : 1 + (lit[x] * h >> 3);
				p[x] = k < 0 ? l >> ((k < -1) + 1) : l;
			}
		}
		int y = (k < 0 ? n + m : n - 1 - k) * 8, c = m * 15 / (n - 1);
		for (int i = 0; i < 8; i++, y++)
			if (k < 0 ? i > 1 : i < 6)
				put1(y, MU_LUM(pal(y)->row[c]));
			else
				put0(y);
	}
}

// 2: colour that flows: two waves of waves, each bent by the other's way; the bass bends them, the loudness drives them
static void flow(void)
{
	flow_t *f = &v->u.flow;
	int go = v->e.loud >> 2;
	f->t1 += 20 + go, f->t2 += 28 + go, f->t3 += 12 + go, f->w += 8 + (go >> 1);
	f->a += v->e.band[1] * 4 - (f->a >> 4), f->b += v->e.band[5] * 2 - (f->b >> 4);		// (the warp follows the music over 16 fields: straight from the bands it flashed)
	int A = 24 + (f->a >> 8), B = 20 + (f->b >> 8);
	// a column's three phases in a word, 8 bits each, a line's added to all three at once (a carry into the next is 1/256 of a turn: unseen)
	for (int x = 0; x < 80; x++)
		f->col[x] = ((x * 2 + (SIN((x * 5 + (f->t1 >> 5)) & 511) * A >> 15)) & 255) | ((x * 3 / 2 + (SIN((x * 7 + (f->t2 >> 5)) & 511) * B >> 15)) & 255) << 8
			| (uint32_t)(SIN((x * 3 + (f->t3 >> 5)) & 511) / 256) << 16;
	const vis_pal_t *was = 0;
	for (int y = 0; y < mu.rows / 2; y++) {
		const vis_pal_t *q = pal(2 * y);
		if (q != was)
			for (int i = 0; i < 256; i++)			// the colour wheel, twice round
				f->wheel[i] = 0xF0 | q->row[i >> 3 & 15];
		was = q;
		uint32_t w = ((y * 2 + (SIN((y * 6 + (f->t2 >> 5)) & 511) * B >> 15) + (f->t1 >> 7)) & 255)
			| ((255 - y * 2 + (SIN((y * 4 + (f->t1 >> 5)) & 511) * A >> 15) + (f->t2 >> 7)) & 255) << 8
			| (uint32_t)(SIN((y * 5 + (f->t3 >> 5)) & 511) / 256 + (f->w >> 5)) << 16;
		const uint32_t *c = f->col;
		const uint8_t *wave = vis_wave, *lum = vis_lum + 128, *wheel = f->wheel;
		for (uint8_t *p = PX; p < PX + 80; p++) {
			uint32_t k = *c++ + w;
			int i = wave[k & 255], j = wave[k >> 8 & 255];		// 0-127
			*p = lum[i - j] & wheel[(i + j + (k >> 16)) & 255];
		}
		put2(2 * y, q);
	}
}

// 3: silver toasters that fly on the music, a wingbeat a beat, and toast. Metal is grey only where every line is GTIA 9 with hue 0; bread is
// a pair's (its greys, then brown), a star a hue: black behind all three (luminance 0 of a hue isn't). So metal and bread may never meet in
// a line, and don't, by the flight's plan: all climb at one speed through a round of 286 lines, metal in two parts of it, bread in the two
// between, and a slice jumps out of its slot only while no wing stands over the toasters. They rise from under the picture's
// edge; nothing in it stands still, so it needs no roll.
#define ROUND	286		// (over the screen saver's 192 lines, a toaster's 48 below them and 41 above)
// a sprite over the picture's lines, which hold pixel x of a word in its bits 4x (the left one lowest: a shift moves all) till toast's end
static void spr(const vis_spr_t *s, int x, int y, uint32_t brown)		// brown: bread's hue in every pixel; 0: metal
{
	const uint32_t *p = s->px;
	int w = s->w, n = s->h, k = ((x -= s->x) & 7) * 4, at = x >> 3, sky = mu.rows;
	if ((y -= s->y) < 0)
		n += y, p -= y * w, y = 0;
	for (; n > 0 && y < sky; n--, y++) {
		uint32_t *d = mu_row(y) + at, hue = (y ^ v->e.n) & 1 ? brown : 0;		// (the pair's lines change places every field)
		mu_line[y] = hue ? MU_HUE(8) : MU_LUM(0);
		for (int i = at; i < at + w; i++, d++) {
			uint32_t a = *p++, m = a | a >> 1;
			m |= m >> 2, m = (m & 0x11111111) * 15;			// 15 where a pixel is
			if (hue)
				a = m & hue;
			if ((unsigned)i < 10)
				d[0] = (d[0] & ~(m << k)) | a << k;
			if ((unsigned)(i + 1) < 10)
				d[1] = (d[1] & ~(m >> 1 >> (31 - k))) | a >> 1 >> (31 - k);
		}
	}
}
static void toast(void)
{
	// where each is at the start: pixels, lines of the round (from below up), its speed across, 1/8. Bread first, for metal takes the lines
	// it reaches; then the far toasters, behind the near ones. A toaster's lines: 44 over its place (the wings up), 41 under it (the next one's)
	enum { BREAD = 4, FAR = 8, ALL = 12 };
	static const struct { uint8_t x, y, go; } fly[ALL] = {
		{70, 109, 8}, {22, 112, 4}, {8, 252, 8}, {50, 249, 4},
		{36, 25, 3}, {90, 47, 3}, {12, 168, 3}, {64, 190, 3},
		{14, 42, 9}, {66, 32, 9}, {40, 185, 11}, {92, 175, 11}};
	int sky = mu.rows;
	ear_t *e = &v->e;
	uint32_t way = v->u.way += 10 + (e->loud >> 5);
	int ph = e->ph >> 8, up = SIN(2 * ph) >> 13, wing = "\3\4\4\3\2\1\0\1"[ph >> 5];		// (down on the beat, which lifts them; slowly up again)
	memset(mu_row(0), 0, sky * 40);
	for (int y = 0; y < sky; y++) {
		mu_line[y] = MU_LUM(0);
		uint32_t r = (1u << 30) + y - (way >> 9);
		if (r % 5 == 2) {						// a star, and how it twinkles: they fall behind, the other way, three depths at three speeds across
			int l = 4 + (e->band[r % 15] >> 5), h = pal(y)->row[r / 5 & 15], x = (hash(r) + ((1u << 30) - (way * (1 + r % 3) >> 9))) % 80;
			mu_row(y)[x >> 3] = (uint32_t)(h ? h : l) << (x & 7) * 4;
			if (h)
				mu_line[y] = MU_HUE(l & 14);
		}
	}
	uint32_t brown = 0x11111111 * (cv.mach & VID_M_NTSC_GTIA ? 2 : vis_hue_pal[2]);
	for (int i = -2; i < ALL; i++) {
		int j = i < 0 ? i + 10 : i;				// (-2, -1: the slices of toasters 8 and 10, the highest of their two)
		j += i == -1;
		int x = (int)((fly[j].x * 64 + way * fly[j].go / 8) % (104 * 64) >> 6) - 12, y = sky + 48 - up - (int)((fly[j].y * 64 + way * 7 / 4) % (ROUND * 64) >> 6);
		const vis_spr_t *s = vis_spr + (i < 0 || i >= FAR || (i < BREAD && !(i & 1)) ? 0 : SPR_FAR);
		if (i < 0) {
			if (ph < 128)
				spr(s + SPR_TOAST, x, y - 2 - (SIN(2 * ph) * e->loud >> 19), brown);
		} else if (i < BREAD)
			spr(s + SPR_TOAST, x, y, brown);
		else
			spr(s + SPR_BACK + wing, x, y, 0), spr(s + SPR_BODY, x, y, 0), spr(s + SPR_WING + wing, x, y, 0);
	}
	for (uint32_t *d = mu_row(0); d < mu_row(sky); d++)		// GTIA's order: a byte's left pixel in its bits 7-4
		*d = (*d & 0x0F0F0F0F) << 4 | (*d >> 4 & 0x0F0F0F0F);
}

// an NTSC colour for this machine's GTIA
static uint8_t hue(int c) { return cv.mach & VID_M_NTSC_GTIA || !(c & 15) ? c : (c & 0xF0) | vis_hue_pal[c & 15]; }
static void dot(int x, int y, int l)
{
	uint8_t *d = (uint8_t *)mu_row(y) + (x >> 1);
	*d = x & 1 ? (*d & 0xF0) | l : (*d & 15) | l << 4;
}
// Voice i's points from where they rise steepest through their middle on, 80 and 2 more, one before them too; w: room for them. *sum: the middle
static const int8_t *trace(int i, int8_t *w, int *sum)
{
	int half = cv.k >> 1, m = 0, at = 0, up = 0;
	memcpy(w + 1, v->u.scope.old[i], 80), memcpy(w + 81, mu.wave[i], half), memcpy(v->u.scope.old[i], w + 1 + half, 80);
	w[0] = w[1], w += 81;
	for (int k = 0; k < half; k++)
		m += w[k];
	*sum = m /= half;
	for (int k = 1; k < half; k++)
		if (w[k - 81] < m && w[k - 80] >= m && w[k - 80] - w[k - 81] > up)
			up = w[k - 80] - w[k - 81], at = k - 1;
	return w - 80 + at;
}
// the loudest voice fills 3/4 of its lane; the gain is slow to grow: with 8 voices cut in and out together the lanes flashed
static void gain(int most)
{
	int want = most < 24 ? 255 : 6000 / most, g = v->u.scope.gain;
	v->u.scope.gain += want < g ? (want - g - 3) / 4 : want > g && v->e.n & 1;
}
// 4: a scope a voice, each in a lane of its own, held still at the steepest way up through its middle. Its colours are its own too: 15 hues go round,
// one on every 16 fields, and each voice has its share of them, spread from its middle line outwards. No line, no mark stands: a silent voice is faint
static void scope(void)
{
	int nv = mu.voices, h = mu.rows / nv, mid = h >> 1, share = 15 / nv - 1, most = 0, g = v->u.scope.gain;
	for (int i = 0; i < nv; i++) {
		int8_t w[81 + MU_POINTS];
		int sum;
		const int8_t *t = trace(i, w, &sum);
		int y0 = i * h, c = (v->e.n >> 4) + i * 15 / nv, lit = mu.vol[i] > 10 ? 15 : 5 + mu.vol[i];
		for (int y = 0; y < h; y++) {
			int k = (c + (y < mid ? mid - y : y - mid) * share / mid) % 15;
			// (the first two palettes: the whole wheel; the others are their own few)
			mu_line[y0 + y] = MU_LUM(v->col > PAL_RAINBOW ? pal(y0 + y)->row[k] : cv.mach & VID_M_NTSC_GTIA ? k + 1 : vis_hue_pal[k + 1]);
		}
		memset(mu_row(y0), 0, h * 40);
		for (int x = 0, last = 0; x < 80; x++) {	// the trace, joined up, with a glow of 3 lines on both sides, and filled to its middle
			int s = t[x] - sum;
			if (s > most) most = s;
			if (-s > most) most = -s;
			s = mid - (s * g * h * 3 >> 16);
			s = y0 + (s < 4 ? 4 : s > h - 4 ? h - 4 : s);
			if (!x) last = s;
			int lo = s < last ? s : last, hi = s < last ? last : s;
			for (int y = hi < y0 + mid ? hi : y0 + mid; y < (lo > y0 + mid ? lo : y0 + mid); y++)
				dot(x, y, 4);
			for (int k = 0; k < 3 && lit > 5; k++)
				dot(x, lo - 3 + k, "\1\3\6"[k]), dot(x, hi + 3 - k, "\1\3\6"[k]);
			for (uint8_t *d = (uint8_t *)mu_row(lo) + (x >> 1); d < (uint8_t *)mu_row(hi + 1); d += 40)
				*d = x & 1 ? (*d & 0xF0) | lit : (*d & 15) | lit << 4;
			last = s;
		}
	}
	for (int y = nv * h; y < mu.rows; y++)
		put0(y);
	gain(most);
}

// The scopes again, in one slow colour and 160 fine dots: between two points a curve. As on a glass tube a jump is dim, where
// the beam is quick; the peaks are brighter, the loudest white
static void fine(void)
{
	int nv = mu.voices, h = mu.rows / nv, mid = h >> 1, most = 0, g = v->u.scope.gain, c = hue(1 + ((v->e.n >> 6) + 2 * v->col) % 15) << 4;
	memset(mu_row(0), 0xFF, mu.rows * 40);
	for (int y = 0; y < mu.rows; y++) {
		int up = y % h - mid;
		mu_line[y] = MU_FINE(c | ((8 + (up < 0 ? -up : up) * 6 / mid) & 14), c | 4);
	}
	for (int i = 0; i < nv; i++) {
		int8_t w[81 + MU_POINTS];
		int sum, last = 0;
		const int8_t *t = trace(i, w, &sum);
		for (int x = 0; x < 160; x++) {
			const int8_t *p = t + (x >> 1);
			int s = (x & 1 ? 9 * (p[0] + p[1]) - p[-1] - p[2] : 16 * p[0]) - 16 * sum, a = (s < 0 ? -s : s) >> 4;
			if (a > most) most = a;
			s = mid - (s * g / 16 * h * 3 >> 16);
			s = s < 2 ? 2 : s > h - 3 ? h - 3 : s;
			if (!x) last = s;
			int lo = s < last ? s : last, hi = s < last ? last : s, beam = mu.vol[i] <= 10 || hi - lo > h / 4 ? 1 : a * g > 5400 ? 2 : 0, bit = 6 - 2 * (x & 3);
			uint8_t *d = (uint8_t *)mu_row(i * h + lo - 1) + (x >> 2);
			for (int y = lo - 1; y <= hi + 1; y++, d += 40)		// (a line of glow over and under it)
				*d = (*d & ~(3 << bit)) | (y < lo || y > hi ? 1 : beam) << bit;
			last = s;
		}
	}
	gain(most);
}

// 5: after the Atari Video Music (C240, 1977; US 4,081,829): two diamonds, the left and the right channel's, each as large as its channel is
// loud at that very line, coloured by how often it swings through its middle; solid, hole (where only one is) or ring; 1, 2, 3 or 5
// across, 1, 2 or 4 down; by itself it takes others now and then. A voice in two is the left channel
static void avm(void)
{
	avm_t *a = &v->u.avm;
	if ((uint16_t)(v->e.beats - a->beat) >= 16 || !a->nh) {
		int r = rnd() >> 4;
		a->beat = v->e.beats, a->shape = (r & 255) % 3, a->nh = "\1\2\3\5"[r >> 8 & 3], a->nv = 1 << ((r >> 10 & 1) + (a->nh > 1));
		for (int x = 0; x < 80; x++) {
			int t = (2 * x + 1) * a->nh * 8 / 5 & 255;
			a->tx[x] = t < 128 ? 128 - t : t - 128;
		}
	}
	int half = cv.k >> 1, cross[2] = {0}, was[2] = {0}, sum[2] = {0}, th = a->nh * 12, g = (1 << 23) / (a->most + 200);
	for (int k = 0; k < half; k++) {
		int s[2] = {0};
		for (int i = 0; i < mu.voices; i++)
			s[i & 1] += mu.wave[i][k];
		for (int c = 0; c < 2; c++) {
			int up = s[c] > 0;
			cross[c] += up & !was[c], was[c] = up;
			s[c] = s[c] < 0 ? -s[c] : s[c];
			sum[c] += s[c], a->e[c] += (s[c] * 64 - a->e[c]) >> 4;		// (e: 16 lines' mean, 1 ms, the outline's play)
		}
		int y = 2 * k - 32;				// sample k is scan lines 2k, 2k + 1
		if ((unsigned)y >= mu.rows)
			continue;
		int t = y * a->nv * 256 / mu.rows & 255;
		t = t < 128 ? 128 - t : t - 128;
		int w0 = 20 + ((a->size[0] * 6 + a->e[0] / 8) * g >> 19) - t, w1 = 14 + ((a->size[1] * 6 + a->e[1] / 8) * g >> 19) - t, in = w1 < w0;	// (in: the inner one, which came last, is on top)
		const vis_pal_t *q = pal(y);
		int h1 = in ? w1 : w0, h2 = in ? w0 : w1, l1 = a->shape == 2 ? h1 - th : 0, l2 = a->shape == 2 ? h2 - th : 0;
		int c1 = a->shape == 1 ? 0 : q->mono ? 8 : q->row[a->hue[in]], c2 = q->mono ? 13 : q->row[a->hue[in ^ 1]];
		const uint8_t *tx = a->tx;
		for (uint8_t *p = PX; p < PX + 80; p++) {
			int d = *tx++;
			*p = d < h1 ? d < l1 ? 0 : c1 : d < h2 && d >= l2 ? c2 : 0;
		}
		uint32_t line = q->mono ? MU_LUM(q->row[16]) : MU_HUE(12);
		put1(y, line), put1(y + 1, line);
	}
	a->most -= a->most >> 8;
	for (int c = 0; c < 2; c++) {
		int m = sum[c] * 16 / half;				// the field's mean, 16 a step of the wave: the size, quick to grow, slow to shrink: it doesn't flash
		a->size[c] += m > a->size[c] ? (m - a->size[c]) / 20 : (m - a->size[c]) / 64;
		if (a->size[c] > a->most)
			a->most = a->size[c];
		int hue = (cross[c] + 8 * c) & 15;
		if (a->wait[c])							// a colour stays 24 fields at least: the C240's may change with every one
			a->wait[c]--;
		else if (a->hue[c] != hue)
			a->hue[c] = hue, a->wait[c] = 24;
	}
}

// 6: the music plays a game: the ball is at a brick on one beat, at the bat on the next; the wall is an equalizer; over it the score and the
// beats a minute. Lines: 0-9 the digits, 12-14 the top, 18-97 8 rows of bricks, 8 of 10 lines each, the bat 4 lines, 5 above the last
static void six(void)
{
	six_t *b = &v->u.six;
	ear_t *e = &v->e;
	int n = 0, bat = mu.rows - 9;
	for (int r = 0; r < 8; r++)
		for (int m = b->row[r]; m; m &= m - 1)
			n++;
	if (e->beats != b->beat || !b->y0) {
		b->beat = e->beats, b->x0 = b->x1, b->y0 = b->y1;
		if (!b->y0)
			b->x0 = 39, b->y0 = bat - 5;
		if (n < 24)						// too few left: a row more a beat, till the wall is whole
			b->fill = 1;
		if (n == 120)
			b->fill = 0;
		for (int r = 0; b->fill && r < 8; r++)
			if (b->row[r] != 0x7FFF) {
				b->row[r] = 0x7FFF;
				break;
			}
		if (b->y1 && b->y1 < 100) {		// at a brick: it goes, and the ball comes back to the bat
			b->row[b->r] &= ~(1 << b->c);
			b->bx = b->c, b->by = b->r, b->age = 1, b->score++;
			b->x1 = 7 + (rnd() >> 4) % 65, b->y1 = bat - 5;
		} else {						// at the bat: to the loudest column's lowest brick, seldom the same twice
			int best = -1000, c = 0;
			for (int i = 0; i < 15; i++) {
				int l = e->band[i] + (rnd() >> 9 & 127) - (i == b->c) * 200;
				if (l > best)
					best = l, c = i;
			}
			int r = 7;
			while (r > 0 && !(b->row[r] >> c & 1))
				r--;
			b->c = c, b->r = r, b->x1 = 4 + 5 * c, b->y1 = 26 + r * 10;
		}
	}
	int t = e->ph >> 8, x = b->x0 + ((b->x1 - b->x0) * t >> 8), y0 = b->y0 + ((b->y1 - b->y0) * t >> 8);
	if (b->age && ++b->age > 24)
		b->age = 0;
	b->pad += b->y1 > 100 ? (b->x1 - b->pad) / 4 : (x - b->pad) / 8;
	int bpm = (cv.k == VID_LINES_PAL ? 11966 : 14382) / e->per;
	for (int y = 0; y < mu.rows; y++) {
		int c = 0, r = (y - 18) / 10, i = (y - 18) % 10;
		CLEAR();
		if (y < 10) {
			for (int k = 0, s = b->score, q = bpm; k < 3; k++, s /= 10, q /= 10)
				for (int d = 0; d < 3; d++) {
					PX[11 - 4 * k + d] = vis_dig[s % 10] >> (14 - y / 2 * 3 - d) & 1 ? 10 : 0;
					PX[74 - 4 * k + d] = vis_dig[q % 10] >> (14 - y / 2 * 3 - d) & 1 ? 10 : 0;
				}
		} else if (y >= 12 && y < 15)
			memset(PX + 1, 7, 78);
		else if (y >= 15) {
			PX[1] = PX[78] = 7;
			if (y >= 18 && r < 8) {
				int m = b->row[r];
				c = m ? pal(y)->row[14 - r * 2] : 0;
				if (i < 8)
					for (int k = 0; k < 15; k++, m >>= 1)
						if (m & 1)
							memset(PX + 3 + 5 * k, e->band[k] > (7 - r) * 32 ? i ? 11 : 14 : i ? 5 : 7, 4);
			} else if (y >= bat && y < bat + 4)
				memset(PX + b->pad - 4, 12, 10);		// (grey: a hue's own black would show across the line)
			if (b->age) {							// the brick that went: white, then its pieces fall
				int yy = 18 + b->by * 10 + (b->age * b->age >> 3), l = 15 - (b->age >> 1);
				if (y >= yy && y < yy + 8 - (b->age >> 2))
					for (int k = 0; k < 4; k++)
						if (b->age < 6 || ((y - yy) ^ k) & 2)
							PX[3 + 5 * b->bx + k] = l;
			}
			if (y >= y0 && y < y0 + 5)
				PX[x] = PX[x + 1] = 15;
		}
		put1(y, MU_LUM(c));
	}
}

// 7: through the stars, as fast as the music is loud; each goes with a band, and its streak is as long as its way since the last field but two
static void warp(void)
{
	int half = mu.rows / 2;
	uint32_t way = v->u.way += 24 + (v->e.loud >> 1) + (v->e.ph < 8192 ? 24 : 0);		// (a push with the beat)
	black();
	for (int y = 0; y < mu.rows; y++) {
		int d = y < half ? half - y : y - half;
		mu_line[y] = MU_LUM(pal(y)->row[(d * 15 / half + (v->e.n >> 5)) & 15]);
	}
	for (int i = 0; i < 72; i++) {
		uint32_t at = way * 2 + i * 1820, h = hash((at >> 14) * 72 + i + 1);		// (a round is 16,384; each time round a star of another place)
		int x = (int)(h >> 24) - 128, y = (int)(h >> 16 & 255) - 128, b = v->e.band[i % 15] >> 5;
		for (int k = 2; k >= 0; k--) {				// the streak's far end first
			int z = 16384 - (int)(at & 16383) + k * 160, px = 40 + x * 1024 / z, py = half + y * 2600 / z;
			int l = (15 - (z >> 10)) * (3 - k) / 3 + b - 2;
			if ((unsigned)px < 80 && (unsigned)py < mu.rows && l > 0) {
				dot(px, py, l > 15 ? 15 : l);
				if (z < 5000 && py + 1 < mu.rows)		// (near: larger)
					dot(px, py + 1, l > 15 ? 15 : l);
			}
		}
	}
}

// 8: a rocket goes up with every beat and bursts on the next. A spark has its own colour: a dot in a pair's two lines, luminance and hue
static void spark(int x, int y, int l, int hue)
{
	if ((unsigned)x >= 80 || (unsigned)y >= mu.rows / 2 || l <= 0)
		return;
	const vis_pal_t *q = pal(2 * y);
	int f = v->e.n & 1;
	dot(x, 2 * y + f, l > 15 ? 15 : l), dot(x, 2 * y + (f ^ 1), q->mono ? l > 15 ? 15 : l : q->row[hue]);
}
static void works(void)
{
	works_t *w = &v->u.works;
	int half = mu.rows / 2, f = v->e.n & 1, ph = v->e.ph >> 8;
	if (v->e.beats != w->beat) {
		w->beat = v->e.beats;
		if (w->s[w->at].x)
			w->s[w->at].age = 1;			// it is up: the burst
		w->at = (w->at + 1) % 5;
		int r = rnd() >> 3, a = v->e.loud >> 3;
		w->s[w->at].x = 12 + r % 57, w->s[w->at].y = half / 2 - a / 3 + (r >> 6 & 15), w->s[w->at].age = 0, w->s[w->at].hue = r >> 8 & 15, w->s[w->at].seed = r;
	}
	black();
	for (int y = 0; y < mu.rows; y += 2) {
		const vis_pal_t *q = pal(y);
		mu_line[y + f] = MU_LUM(q->row[16]), mu_line[y + (f ^ 1)] = q->mono ? MU_LUM(q->row[16]) : MU_HUE(10);
	}
	for (int i = 0; i < 5; i++) {
		int age = w->s[i].age, x = w->s[i].x, y = w->s[i].y;
		if (!x || age > 90)
			continue;
		if (!age) {						// on its way, slower and slower
			int up = SIN(ph >> 1), at = half - ((half - y) * up >> 15);
			for (int k = 0; k < 4; k++)
				spark(x, at + k * 2, 12 - 3 * k, 1);
			continue;
		}
		for (int k = 0; k < 32; k++) {		// 32 sparks: slowed by the air, drawn down, each with two shadows of where it was
			int s = 150 + (w->s[i].seed * (k + 3) >> 5 & 127), c = SIN(k * 16 + 128), n = SIN(k * 16);
			for (int back = 2; back >= 0; back--) {
				int t = age - back * 3, r = t > 0 ? s * t / (t + 14) : 0;
				spark(x + (c * r >> 20), y + (n * r >> 19) + (t * t >> 9), t > 0 ? (17 - age / 6) * (3 - back) / 3 - (age > 50 && (k ^ v->e.n) & 2 ? 4 : 0) : 0, (w->s[i].hue + (k & 1) * 3) & 15);
			}
		}
		w->s[i].age++;
	}
}

// 9: five drops in a lamp: each is warm by its nearness (1 - d^2 / R^2)^2, R 45 lines, and swells with its bands; where the warmth of all together is enough
// it glows, so they stretch and run into one another
static void lava(void)
{
	lava_t *l = &v->u.lava;
	int half = mu.rows / 2;
	if (!l->inv[0])
		for (int i = 0; i < 256; i++)
			l->inv[i] = (255 - i) * (256 - i) >> 8;
	l->t += 3;
	const vis_pal_t *was = 0;
	int bx[5], by[5];
	for (int i = 0; i < 5; i++) {
		int want = 130 + ((v->e.band[i * 3] + v->e.band[i * 3 + 1]) >> 2);
		l->r[i] += want - (l->r[i] >> 6);			// (over 64 fields, 1/64: it breathes; quicker, it flashed)
		bx[i] = 40 + (SIN((l->t * (3 + i) / 16 + i * 100) & 511) * 30 >> 15), by[i] = half + (SIN((l->t * (7 - i) / 16 + i * 190) & 511) * (half - 8) >> 15);
	}
	for (int y = 0; y < half; y++) {
		const vis_pal_t *q = pal(2 * y);
		if (q != was)
			for (int i = 0; i < 256; i++) {			// warmth to colour: nothing, a quick bright edge, then deeper hues
				int k = i - 88, m = k < 0 ? 0 : k < 12 ? 3 + k : 15 - (k >> 4);
				l->map[i] = m > 0 ? (m > 15 ? 15 : m) << 4 | q->row[((k >> 3) + (l->t >> 8)) & 15] : 0;
			}
		was = q;
		memset(l->sum, 0, sizeof l->sum);
		for (int i = 0; i < 5; i++) {
			int dy = y - by[i], d = dy * dy, r = l->r[i] >> 6;
			if (d >= 2048)
				continue;
			for (int x = bx[i] < 22 ? 0 : bx[i] - 22, to = bx[i] > 57 ? 80 : bx[i] + 23; x < to; x++) {
				int e = x - bx[i], k = (e * e * 4 + d) >> 3;
				if (k < 256)
					l->sum[x] += l->inv[k] * r >> 8;
			}
		}
		for (int x = 0; x < 80; x++)
			PX[x] = l->map[l->sum[x] > 255 ? 255 : l->sum[x]];
		put2(2 * y, q);
	}
}

// 10: deep space: stars of a pixel in three depths, the far ones dim and slow. Nearer than they are, one thing at a time, every 34 seconds, nothing in
// some: its speed and its size are its nearness, and it may come closer. 16 of them, nine minutes, till one comes again. A thing is a function of
// a, b, in lines both (a pixel is 24/7 wide), from its middle. Pixel art: its pixels are square, four lines, in five shades, the steps between them and
// its edge dithered. A grey one has every line's luminance, a coloured one's odd lines are hues; the last two are drawings, a line a line
enum { O_NONE, O_CLOUD, O_ROCK, O_COMET, O_RING, O_SPIRAL, O_MAN, O_LOST };
static int root(int n)			// (near enough: a spiral's radius)
{
	int r = 1;
	while (r * r < n)
		r += 1 + r / 8;
	return r;
}
static int thing(int what, int a, int b, int t, int *hue)		// its luminance there, below 1: none
{
	int d = a * a + b * b, l = 0;
	switch (what) {
	case O_CLOUD: {							// (thinner to its rim, where it is nothing)
		int n = SIN((a * 9 + (SIN((b * 11 + t) & 511) >> 9)) & 511) + SIN((b * 13 + (SIN((a * 7 + t * 5) & 511) >> 9)) & 511) + SIN(((a - b) * 23) & 511) / 2;
		*hue = (n >> 14) + (t >> 6);
		d = (3136 - d) >> 6;
		return d > 0 ? d * d * (8 + (n >> 12)) >> 11 : 0;
	}
	case O_ROCK: {							// it tumbles under its light: a lump with three craters
		static const int8_t hole[3][3] = {{-5, -4, 17}, {5, 1, 11}, {-2, 8, 8}};
		int s = SIN(t & 511) >> 5, c = SIN((t & 511) + 128) >> 5, x = (a * c + b * s) >> 10, y = (b * c - a * s) >> 10;
		l = d < 165 + x * y / 2 - x * 3 ? 10 - (a + b) / 3 : 0;
		for (int i = 0; i < 3; i++)
			if ((x - hole[i][0]) * (x - hole[i][0]) + (y - hole[i][1]) * (y - hole[i][1]) < hole[i][2])
				l -= 5;
		return l;
	}
	case O_COMET: {							// the tail up and to the right, thinner and wider
		int u = (a - b) * 3 >> 2, w = (a + b) * 3 >> 2;
		w = w < 0 ? -w : w, *hue = 5;
		return d < 10 ? 15 : u > 0 ? 13 - u / 4 - w * 8 / (u / 3 + 2) : 0;
	}
	case O_RING: {
		int q = b * 4 + a, r = a * a + q * q;
		*hue = 12 + (b >> 2 & 1);
		if (d < 200)
			l = 11 - (a + b) / 3;
		if (r > 480 && r < 1000 && (r < 700 || r > 780) && (q > 0 || !l))		// (round it: before it below, behind it above)
			l = r < 700 ? 9 : 6, *hue = 14;
		return l;
	}
	case O_SPIRAL: {						// two arms: the double angle's cosine and sine without the angle
		b = b * 2 + a / 2, d = a * a + b * b + 1;
		int r = root(d), k = (r * 14 + t) & 511;
		*hue = r / 5 + 4;
		l = ((a * a - b * b) * 64 / d * (SIN(k + 128) >> 8) + a * b * 128 / d * (SIN(k) >> 8)) >> 11;		// -4 to 4
		return r < 5 ? 14 - r : l + 9 - r / 4;
	}
	case O_MAN: {							// he turns over, once in half a minute
		int s = SIN(t & 511) >> 5, c = SIN((t & 511) + 128) >> 5;
		for (a--, d = 0; d < 2; d++, a += 2) {	// (two points: a pixel is wide)
			int x = ((a * c + b * s) >> 10) + 24, y = ((b * c - a * s) >> 10) + 24;
			l += (unsigned)x < 48 && (unsigned)y < 48 ? vis_man[y * 6 + (x >> 3)] >> (x & 7) * 4 & 15 : 0;
		}
		return (l + 1) >> 1;
	}
	case O_LOST: {
		const vis_spr_t *s = vis_spr + (b < -8 && a < 4 ? SPR_WING : SPR_BODY);
		int x = ((a * 7) >> 5) + s->x, y = b + s->y;
		return x >= 0 && x < s->w * 8 && (unsigned)y < s->h ? s->px[y * s->w + (x >> 3)] >> (x & 7) * 4 & 15 : 0;
	}
	}
	return 0;
}
static const struct { uint8_t what, r, speed, far, near; } plan[16] = {		// (r: its half height; speed: lines in 128 fields, 19 at least; far, near: 16 / its size when it comes, when it goes)
	{O_NONE, 0, 0, 0, 0}, {O_CLOUD, 56, 21, 18, 16}, {O_COMET, 44, 40, 18, 12}, {O_NONE, 0, 0, 0, 0}, {O_ROCK, 17, 26, 20, 8}, {O_SPIRAL, 52, 20, 16, 14}, {O_NONE, 0, 0, 0, 0}, {O_MAN, 30, 33, 22, 3},
	{O_NONE, 0, 0, 0, 0}, {O_RING, 34, 22, 18, 7}, {O_ROCK, 17, 60, 9, 5}, {O_NONE, 0, 0, 0, 0}, {O_CLOUD, 56, 19, 22, 20}, {O_LOST, 42, 24, 20, 14}, {O_SPIRAL, 52, 24, 18, 13}, {O_COMET, 44, 19, 40, 36}};
static void space(void)
{
	uint32_t t = v->u.way++, k = t >> 11, u = t & 2047, h = hash(k);
	int what = plan[k & 15].what, n = mu.rows, m = plan[k & 15].far - ((plan[k & 15].far - plan[k & 15].near) * (int)u >> 11);
	black();
	if (what) {
		int high = plan[k & 15].r * 16 / m, wide = high * 7 / 24 + 1, e = what < O_MAN ? 4 : 1, grey = what == O_ROCK || e == 1, turn = grey ? t >> 2 : what == O_SPIRAL ? t >> 1 : h >> 20 & 511;
		int cy = n + high - (int)(u * plan[k & 15].speed >> 7), cx = 36 + (h >> 27) - (int)(u * plan[k & 15].speed >> 10);		// (all at one angle, up and left)
		for (int b = -high / e; b <= high / e; b++)
			for (int x = cx < wide ? 0 : cx - wide; x < 80 && x <= cx + wide; x++) {
				int c = 0, l = thing(what, (x - cx) * 55 * m >> 8, b * e * m >> 4, turn, &c);
				if (e > 1 && l > 0)
					l = (l + ("\0\2\3\1"[(b & 1) * 2 + ((x - cx) & 1)])) & ~3;
				l = l > 15 ? 15 : l;
				for (int i = 0, y = cy + b * e; i < e; i++, y++) {
					if ((unsigned)y >= (unsigned)n)
						continue;
					const vis_pal_t *q = pal(y);
					int odd = i & !grey && !q->mono;
					if (odd)
						mu_line[y] = MU_HUE(what == O_CLOUD ? 4 : 8);
					if (l > 0)
						dot(x, y, odd ? q->row[c & 15] : l);
				}
			}
	}
	for (int i = 0; i < 3; i++)				// behind it
		for (int y = 0, top = t * (3 + 4 * i) >> 7; y < n - 1; y++) {
			uint32_t w = hash(top + y + (i << 20));
			int x = ((w >> 8) - (top >> 3)) & 127, at = y + (mu_line[y] >> 15 & 1);
			if (w >> 28 < 2 && x < 80 && !(((uint8_t *)mu_row(at))[x >> 1] >> (x & 1 ? 0 : 4) & 15))
				dot(x, at, 3 + i * 4 + (w >> 20 & 3) + (v->e.band[w >> 16 & 7] >> 6));
		}
}

// 11: a crack intro: copper bars, and what is known of the tune in letters four lines a point, that climb and fall over an arch on their way, and in small
// ones below, half as fast. The arch all but stands (vis_sin's table): when it went along with the text each letter kept its height. Letters stay whole
static void letters(const char *s, int n, uint32_t at, int y, int tall, int amp)
{
	for (int x = 0; x < 80; x++) {
		uint32_t i = (at + x) % (n * 8);
		int k = (s[i >> 3] & 0x7F) - 32, up = y + (SIN(((x - (i & 7)) * 5 - at) & 511) * amp >> 15);
		for (int r = 0; k > 0 && r < 8; r++)
			for (int j = font8[k][r] & 0x80 >> (i & 7) ? tall : 0; j--; )
				dot(x, up + r * tall + j, 15 - r / 2);
	}
}
static char *say(char *p, const char *s)			// a space for one or more
{
	for (; *s; s++)
		if ((*s & 0x7F) > 32 || p[-1] != ' ')
			*p++ = (*s & 0x7F) > 32 ? *s : ' ';
	return p;
}
static void demo(void)
{
	char s[400] = " ", *p = s + 1;
	int n = mu.rows, half = n / 2, tall = n > 128 ? 4 : 2, amp = n / 8 + (v->e.band[1] >> 5);		// (4 lines a point or, over the panel, 2: large ones passing are flashes)
	uint32_t t = v->u.way++;
	const char *all[] = {"--- A8PICOCART FU 9000 PRESENTS --- ", mu.name, " ... ", mu.title, " ... ", mu.author, " ... ", mu.kind, " ... NO TAPES WERE HARMED ... GREETINGS TO EVERYONE WHO STILL OWNS A SOLDERING IRON ... PRESS FIRE ... "};
	for (unsigned i = 0; i < sizeof all / sizeof *all; i++)
		p = say(p, all[i]);
	black();
	for (int i = 0; i < n >> 6; i++)		// a bar: 15 lines of one luminance each, its hue its own
		for (int y = half - 8 + (SIN((t * 2 + i * 50) & 511) * (half - 10) >> 15), k = -7; k < 8; k++)
			memset(mu_row(y + 8 + k), (9 - (k < 0 ? -k : k)) * 0x11, 40), mu_line[y + 8 + k] = MU_LUM(pal(y + 8 + k)->row[(i * 5 + (t >> 6)) & 15]);
	for (int y = half - 24 - amp; y < half - 24 + amp + 8 * tall; y++)		// the letters' own rainbow, but for a bar's lines
		if (mu_line[y] == MU_LUM(0))
			mu_line[y] = MU_LUM(pal(y)->row[((y + t) >> 2) & 15]);
	letters(s, p - s, t, half - 24, tall, amp);
	letters(s, p - s, t >> 1, n - 20, 2, 3);
}

// 12: a dead channel: snow, a word of it six instructions
static void snow(void)
{
	uint32_t s = (v->e.n + 1) * 2654435761u, *d = mu_row(0);
	for (int y = 0; y < mu.rows; y++) {
		mu_line[y] = MU_TEXT;
		for (int i = 0; i < 10; i++)
			s ^= s << 13, s ^= s >> 17, s ^= s << 5, *d++ = s;
	}
}

// 15 to 17: the tune's spectrum over time. The FFT's bins as loudness, 0-255 over 30 dB (they lie behind the FFT in mu.mix), and out of them 160
// columns: 60 Hz to 6.8 kHz, two to a bin at first, then wider and wider. A column falls by fade at most, or a tune's fast cuts would go by as flashes
static void columns(uint8_t *to, const uint8_t *was, int fade)
{
	uint8_t *l = (uint8_t *)mu.mix + 1024;
	for (int k = 1; k < 224; k++) {
		int p = lg16(ear_pow((fft_t *)mu.mix, k)) + (k >> 2) - v->e.ref + LOUD;		// (music falls off towards the high notes)
		l[k] = p < 0 ? 0 : p > 159 ? 255 : p * (p + 159) * 82 >> 14;			// (bent: what is loud stands out)
	}
	for (int i = 0, at = 32, d = 8; i < 160; i++, at += d) {			// (at, d: 1/16 bins)
		int k = at >> 4, x = l[k], o = was[i] - fade;
		d = i < 64 ? 8 : 8 + ((i - 64) >> 1);
		if (d < 16)
			x += (l[k + 1] - x) * (at & 15) >> 4;
		else
			for (; ++k < (at + d) >> 4; )
				x = l[k] > x ? l[k] : x;
		to[i] = x > o ? x : o;
	}
}
// 15: from above, in the fine scopes' 160 dots: the louder the brighter, the newest line on top, and every line is born with the palette's next hue
// and keeps it. A line has black, its own colour and white; the odd ones' colour is bright, the even ones' dim: with a dither 25 steps of light. Down
// go 4 lines in 3 fields, and the past needs no room: each of the three buffers has it as of three fields ago, so it moves by 4 and gets the last 4
static void spec(void)
{
	spec_t *w = &v->u.spec;
	static const uint8_t code[2][8] = {{3, 0, 3, 0, 0, 2, 2}, {3, 3, 0, 0, 2, 0, 2}};
	uint8_t *was = w->row[w->top & 3], *now = w->row[(w->top + 1) & 3];
	w->top++;
	if (v->e.n % 3 == 2) {						// two lines: one half way first
		uint8_t *half = now;
		now = w->row[++w->top & 3], columns(now, was, FADE);
		for (int i = 0; i < 160; i++)
			half[i] = (was[i] + now[i]) >> 1;
	} else
		columns(now, was, FADE);
	if (!w->rows || (uint16_t)(w->n + 1) != v->e.n)	// new, or the equalizer's sliders were here: no past
		w->from = 0, w->left = 3;
	else if (w->rows != mu.rows)				// the panel has gone: none where it was
		w->from = MU_ROWS - MU_PANEL, w->left = 3;
	w->n = v->e.n, w->rows = mu.rows;
	if (w->left && w->from < mu.rows)
		w->left--, memset(mu_row(w->from), 0xFF, (mu.rows - w->from) * 40);
	for (uint32_t *d = mu_row(mu.rows), *e = mu_row(4); d > e; )
		d--, *d = d[-40];
	for (int y = 0; y < 4; y++) {
		const uint8_t *l = w->row[(w->top - y) & 3], *c = code[y & 1];
		uint8_t *d = (uint8_t *)mu_row(y);
		int a = (w->top - y) & 1 ? 32 : 160, b = a ^ 192;		// (the dither, 2 x 2: 32 224, 160 96)
		for (int i = 0; i < 160; i += 4, l += 4)
			*d++ = c[(l[0] * 6 + a) >> 8] << 6 | c[(l[1] * 6 + b) >> 8] << 4 | c[(l[2] * 6 + a) >> 8] << 2 | c[(l[3] * 6 + b) >> 8];
	}
	for (int y = 0; y < mu.rows; y++)
		mu_line[y] = MU_FINE(pal(y)->row[(uint16_t)(w->top - y) >> 4 & 15] << 4 | (y & 1 ? 10 : 4), 0);
}
// The two landscapes: the height is the loudness. A ridge, NOTES heights of four columns each, every three fields, the loudest of the three. They
// are drawn from the front to the back, and a column shows only what stands over all before it (hor): no pixel is drawn twice
#define NOTES	40
static const uint8_t *ridge(int back) { return v->u.land.h[(v->u.land.at - back) & (RIDGES - 1)]; }
static int ridges(void)						// how far the newest is on its way to the next, 0-2 thirds
{
	land_t *w = &v->u.land;
	int f = v->e.n % 3;
	uint8_t col[160], was[160], *h = (uint8_t *)ridge(0);
	for (int i = 0; i < 160; i++)
		was[i] = h[i >> 2];
	columns(col, was, f ? 0 : 3 * FADE);
	if (!f)
		w->at++, h = (uint8_t *)ridge(0);
	for (const uint8_t *c = col; c < col + 160; c += 4) {
		int a = c[0] > c[1] ? c[0] : c[1], b = c[2] > c[3] ? c[2] : c[3];
		*h++ = a > b ? a : b;
	}
	return f;
}
// 16: mountains in 160 dots, seen from the front: the newest ridge at the lower edge and as wide as the screen, back there three quarters of it. Lit from the
// left, the higher the brighter, in black, grey, the line's colour and white, a dither between; the ridge's own line is sharp. The colours wander down
static void land(void)
{
	static const uint8_t tone[8] = {0, 0, 0, 2, 3, 1, 1, 1};		// (as changes of black, 3; the first two and the last two for the light's sake)
	int f = ridges(), rows = mu.rows;
	uint8_t hor[160];
	memset(mu_row(0), 0xFF, rows * 40), memset(hor, rows, 160);
	for (int y = 0; y < rows; y++)
		mu_line[y] = MU_FINE(pal(y)->row[((y >> 3) - (v->e.n >> 3)) & 15] << 4 | 8, 4);
	for (int k = 0; k < RIDGES; k++) {
		const uint8_t *h = ridge(k);
		int z = 524288 / (2048 + 17 * (3 * k + f)), d = 16384 / z;		// the ridge's size, 256 the nearest's; a dot's step along it, 256 a note
		int base = rows - ((256 - z) * rows * 19 >> 11), tall = z * rows * 7 >> 12, up = 65536 / tall, at = 128 * (NOTES - 1) - 159 * d / 2;
		for (int x = 0; x < 160; x++, at += d) {
			if ((unsigned)at >= (NOTES - 1) * 256)
				continue;
			const uint8_t *n = h + (at >> 8);
			int go = n[1] - n[0], l = n[0] + (go * (at & 255) >> 8), y = base - (l * tall >> 8), o = hor[x], bit = 6 - 2 * (x & 3);
			if (y < 0)
				y = 0;
			if (y >= o)
				continue;
			hor[x] = y, o = o > base ? base + 1 : o;	// (below its base black)
			int line = y + ((go < 0 ? -go : go) * d * tall >> 16) + 1;	// (as high as it climbs in a dot: no gaps in it)
			go = go > 40 ? 80 : go < -40 ? -80 : 2 * go;
			uint32_t t = ((base - o) * up + go * 256) * 3 + 0x20000, dither = (x ^ o) & 1 ? o & 1 ? 0x9000 : 0x7000 : o & 1 ? 0x5000 : 0xB000;	// (the height at line o as l's, and the light)
			uint8_t *r = (uint8_t *)mu_row(o) + (x >> 2) - 40, *end = (uint8_t *)mu_row(line);
			for (; r >= end; r -= 40)
				t += 3 * up, *r ^= tone[(t + dither) >> 16] << bit, dither ^= 0xE000;
			for (end = (uint8_t *)mu_row(y), o = tone[3 + (l > 40) + (l > 130)] << bit; r >= end; r -= 40)
				*r ^= o;
		}
	}
}
// 17: isometric, a block that stands still, low notes at its left corner, the high ones at the lowest; the newest sound is its left front edge, and
// runs back from there to the right, straight between the ridges. The height has the colour too: the floor cold, the peaks hot. A pixel right along
// either edge is SLOPE / 16 pairs of lines
#define SLOPE	13
static void iso(void)
{
	const vis_pal_t *p = v->pal;
	int f = v->e.n & 1, way = ridges() * 16 / 3, rows = mu.rows >> 1, low = rows * (96 - 3 - NOTES * SLOPE / 16) / 96, tall = rows * 27 / 96, up = 65536 / tall;	// (low: the left corner's line)
	uint8_t hor[2 * NOTES];
	memset(mu_row(0), 0, mu.rows * 40);
	for (int y = 0; y < mu.rows; y += 2)
		mu_line[y + f] = MU_LUM(p->row[16]), mu_line[y + (f ^ 1)] = p->mono ? MU_LUM(p->row[16]) : MU_HUE(p->bright);
	for (int x = 0; x < 2 * NOTES; x++)				// the front edges' lower ends
		hor[x] = low + 2 + ((x < NOTES ? x : 2 * NOTES - 2 - x) * SLOPE * rows / (16 * 96));
	for (int d = 0; d < NOTES; d++) {
		int k = d * 6 - way, m, last = 0;				// 1/16 ridges back; the newest is wide enough for the way to the next
		k = k < 0 ? 0 : k, m = k & 15, k >>= 4;
		const uint8_t *a = ridge(k), *b = ridge(k + 1);
		for (int i = 0; i < NOTES; i++) {
			int x = i + d, l = (a[i] * (16 - m) + b[i] * m) >> 4, base = low + (i - d) * SLOPE * rows / (16 * 96), y = base - (l * tall >> 8), o = hor[x], q = x & 1 ? 0 : 4;
			int lit = l > last + 12 ? 2 : l < last - 12 ? -2 : 0, t = (base - o) * up;		// (light from the left)
			last = l;
			if (y < 0)
				y = 0;
			if (y >= o)
				continue;
			hor[x] = y;
			for (uint8_t *r = (uint8_t *)mu_row(2 * o) + (x >> 1); r -= 80, --o >= y; ) {
				t += up;
				int c = t < 0 ? 0 : t >> 8 > l ? l >> 4 : t >> 12, e = c + lit;
				e = e < 1 ? 1 : e > 15 ? 15 : e;
				r[40 * f] |= e << q, r[40 * (f ^ 1)] |= (p->mono ? e : p->row[c]) << q;
			}
		}
	}
}

static void newpal(void)
{
	v->pal[1] = v->pal[0], v->pal[0] = vis_pal[v->col], v->wipe = 0;
	if (v->col == PAL_GLOW)
		memset(v->pal[0].row, v->hue, 17);			// (all, the pairs' too)
	if (!(cv.mach & VID_M_NTSC_GTIA))
		for (int i = 0; i < 17; i++)
			v->pal[0].row[i] = vis_hue_pal[v->pal[0].row[i]];
}
void vis_colour(int dir)
{
	v->col = (v->col + PAL_N + dir) % PAL_N, v->mark = v->e.beats >> 3;
	newpal();
}
const char *vis_name(int colour)
{
	static const char s[VIS_N + PAL_N][12] = {"Equalizer", "Flow", "Toasters", "Scopes", "Diamonds", "Surprise", "Warp", "Fireworks", "Lava lamp", "Deep space", "Cracktro", "Snow", "Dance floor", "Fine scopes", "Spectrum", "Mountains", "Heat map", "Nothing", "Atari", "Rainbow", "Fire", "Ice", "C64", "Glow", "Grey", "Heat"};
	return s[colour ? VIS_N + v->col : v->pic];
}
unsigned vis_look(void) { return v->col << 8 | v->pic; }
void vis_open(unsigned look)
{
	memset(mu.vis, 0, sizeof mu.vis);
	v->pic = (look & 255) % VIS_N, v->col = (look >> 8 & 255) % PAL_N;
	memset(v->e.ring, 30, sizeof v->e.ring);
	v->e.ref = 260, v->e.per = 120, v->seed = 1, v->hue = 4;
	newpal(), v->wipe = WIPED;
}
void vis_any(unsigned r)
{
	static const uint8_t p[] = {VIS_FLOW, VIS_TOAST, VIS_SIX, VIS_WARP, VIS_WORKS, VIS_LAVA, VIS_SPACE, VIS_SNOW, VIS_DANCE};	// (in silence ear.h counts two beats a second)
	vis_open((r & 0xFF00) | p[(r & 255) % sizeof p]);
}
void vis_next(int dir)
{
	v->pic = (v->pic + VIS_N + dir) % VIS_N;
	memset(&v->u, 0, sizeof v->u);
	if (v->pic >= VIS_SPEC && v->pic <= VIS_ISO)
		v->col = v->pic == VIS_ISO ? PAL_HEAT : PAL_RAINBOW, newpal();
}
static void hear(void)			// a field's start: the bands, the beat, the palette's own changes
{
	ear_t *e = &v->e;
	ear(e, (fft_t *)mu.mix);
	if (v->wipe < WIPED)
		v->wipe += 2;
	if (v->pic == VIS_ISO)				// (heat stays, till C)
		v->mark = e->beats >> 3;
	else if ((uint8_t)((e->beats >> 3) - v->mark) == 8)			// 64 beats: the next palette
		vis_colour(1);
	else if (v->col == PAL_GLOW && !(e->beats & 7) && e->ph < 4000 && v->wipe == WIPED)
		v->hue = v->hue % 15 + 1, newpal();
}
#include "dance.h"
// The equalizer: 7 sliders, the one in hand the brightest, a black edge round each, over the 15 bands and their peaks, dimmed. 8 lines a step of 2 dB
void vis_eq(void)
{
	hear();
	for (int y = 0; y < 112; y++) {
		CLEAR();
		for (int b = 0; b < 15; b++) {
			int h = 111 - y, t = v->e.top[b] * 7 >> 4;
			memset(PX + 3 + 5 * b, h == t && t > 2 ? 7 : h < v->e.band[b] * 7 >> 4 ? 4 : 0, 4);
		}
		for (int i = 0; i < MU_BANDS; i++) {
			int at = 48 - 8 * mus_set.eq[i], in = i == mu.band, k = y - at;
			uint8_t *p = PX + 4 + 10 * i;
			if (k >= -1 && k < 9) {
				memset(p - 1, 0, 8);
				if (k >= 0 && k < 8)
					memset(p, k == 3 || k == 4 ? 2 : in ? 15 : 10, 6);
			} else					// the slot, bright from 0 dB to the knob
				p[1] = p[4] = 0, p[2] = p[3] = (y < 52) != (k < 0) ? in ? 13 : 8 : in ? 6 : 3;
		}
		put1(y, MU_LUM(pal(y)->row[(111 - y) * 9 >> 6]));
	}
	for (int y = 112; y < MU_ROWS - MU_PANEL; y++)
		put0(y);
}
static void rev(uint32_t *a, uint32_t *b)
{
	for (uint32_t t; a < --b; *b = t)
		t = *a, *a++ = *b;
}
static void turn(uint32_t *p, int k, int n)		// p's n words k down, the first k behind the rest
{
	rev(p, p + k), rev(p + k, p + n), rev(p, p + n);
}
void vis_frame(void)
{
	hear();
	switch (v->pic) {
	case VIS_EQ: eq(); break;
	case VIS_FLOW: flow(); break;
	case VIS_TOAST: toast(); break;
	case VIS_SCOPE: scope(); break;
	case VIS_AVM: avm(); break;
	case VIS_SIX: six(); break;
	case VIS_WARP: warp(); break;
	case VIS_WORKS: works(); break;
	case VIS_LAVA: lava(); break;
	case VIS_SPACE: space(); break;
	case VIS_DEMO: demo(); break;
	case VIS_SNOW: snow(); break;
	case VIS_DANCE: dance(); break;
	case VIS_FINE: fine(); break;
	case VIS_SPEC: spec(); break;
	case VIS_LAND: land(); break;
	case VIS_ISO: iso(); break;
	case VIS_NONE: black(); break;
	}
	if (mu.roll && v->pic != VIS_SPACE && v->pic != VIS_TOAST && v->pic != VIS_SPEC)	// (these move by themselves, and what left them at the top would come in again below; the spectrum's past must stay where it is)
		turn(mu_row(0), 10 * mu.roll, 10 * MU_ROWS), turn(mu_line, mu.roll, MU_ROWS);
}
