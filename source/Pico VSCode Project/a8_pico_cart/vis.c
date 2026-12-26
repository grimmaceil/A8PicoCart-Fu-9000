/**
 * The music player's six pictures and their palettes (music.h: vis_*). Pure C, no SDK; it runs from flash, its state is mu.vis alone.
 * Most pictures are made a line, or a pair, at a time in px, a byte a pixel, and packed into the line's 40 bytes: put1 one line of one mode,
 * put2 a pair, a luminance line and a hue line of the same pixels, whose places change every field: the eye mixes them to 256 colours (the
 * video player's APAC). Hue 0 is black on a hue line: grey is sharp only where both lines are luminance lines (the toasters).
 */
#include <string.h>
#include "music.h"
#include "visart.h"
#include "ear.h"

enum { VIS_EQ, VIS_FLOW, VIS_TOAST, VIS_SCOPE, VIS_AVM, VIS_SIX, VIS_N };	// fire's order
typedef struct { uint32_t col[80]; uint8_t wheel[256]; uint16_t t1, t2, t3, w, a, b; } flow_t;
typedef struct { uint8_t tx[80]; int16_t e[2], size[2]; uint16_t beat, most; uint8_t hue[2], wait[2], shape, nh, nv; } avm_t;
typedef struct { uint16_t row[8], beat, score; uint8_t x0, y0, x1, y1, c, r, bx, by, age, pad, fill; } six_t;	// (row: a bit a brick, 15)
typedef struct {
	ear_t e;
	uint32_t px[20];				// the line being made
	vis_pal_t pal[2];				// this palette and the one before, still in the lines the change hasn't come to
	uint8_t pic, col, wipe, hue;	// the picture, the palette; the change's front (4 lines a step, 40: done); the glow's hue
	uint8_t mark;					// the beats / 8 when the palette came
	uint16_t seed;
	union {
		flow_t flow;
		uint32_t way;				// the toasters', 1/64 pixels
		struct { int8_t old[MU_V][80]; uint8_t gain; } scope;		// (old: the field before's last)
		avm_t avm;
		six_t six;
	} u;
} vis_t;
_Static_assert(sizeof(vis_t) <= sizeof mu.vis, "its place in the arena");
static vis_t *const v = (vis_t *)(void *)mu.vis;

static uint32_t rnd(void) { return v->seed = v->seed * 25173 + 13849; }
static const vis_pal_t *pal(int y) { return &v->pal[y >> 2 >= v->wipe]; }		// line y's palette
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
// line y black
static void put0(int y)
{
	mu_line[y] = MU_LUM(0);
	memset(mu_row(y), 0, 40);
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

// 1: 15 bars of 17 lamps, a falling peak on each, over a floor that mirrors them. Each line its own hue, 16 luminances in it: a lamp is
// round, its colour is its height's
static void eq(void)
{
	static const uint8_t lit[4] = {8, 13, 11, 6}, peak[4] = {13, 15, 15, 12};
	for (int s = 19; s >= 0; s--) {				// lamp s, from the top; 0-2 of them: the mirror's, below the floor
		int k = s - 3, m = k < 0 ? ~k : k;		// (k -1: lamp 0's image)
		CLEAR();
		for (int b = 0; b < 15; b++) {
			int h = (v->e.band[b] * 17 >> 5) - m * 8, t = v->e.top[b] * 17 >> 8 == m && v->e.top[b] > 6;		// h: in lines of the lamp
			uint8_t *p = PX + 3 + 5 * b;
			for (int x = 0; x < 4; x++) {
				int l = t ? peak[x] : h <= 0 ? 1 : h > 7 ? lit[x] : 1 + (lit[x] * h >> 3);
				p[x] = k < 0 ? l >> ((k < -1) + 1) : l;
			}
		}
		int y = k < 0 ? 136 + m * 8 : (16 - k) * 8;
		for (int i = 0; i < 8; i++, y++)
			if (k < 0 ? i > 1 : i < 6)
				put1(y, MU_LUM(pal(y)->row[m * 15 >> 4]));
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
	for (int y = 0; y < 80; y++) {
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
// a line, and don't, by the flight's plan: all climb at one speed through a round of 230 lines, metal in two parts of it, bread in the two
// between, and a slice jumps out of its slot only while no wing stands over the toasters. They rise from behind 24 lines of bars, the palette's
#define SKY		136
#define ROUND	230
// a sprite over lines 0 to SKY - 1, which hold pixel x of a word in its bits 4x (the left one lowest: a shift moves all) till toast's end
static void spr(const vis_spr_t *s, int x, int y, uint32_t brown)		// brown: bread's hue in every pixel; 0: metal
{
	const uint32_t *p = s->px;
	int w = s->w, n = s->h, k = ((x -= s->x) & 7) * 4, at = x >> 3;
	if ((y -= s->y) < 0)
		n += y, p -= y * w, y = 0;
	for (; n > 0 && y < SKY; n--, y++) {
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
		{70, 101, 7}, {22, 104, 6}, {8, 216, 7}, {50, 213, 6},
		{36, 25, 5}, {90, 47, 5}, {12, 140, 5}, {64, 162, 5},
		{14, 42, 8}, {66, 32, 8}, {40, 157, 9}, {92, 147, 9}};
	ear_t *e = &v->e;
	uint32_t way = v->u.way += 10 + (e->loud >> 5);
	int ph = e->ph >> 8, up = SIN(2 * ph) >> 13, wing = "\3\4\4\3\2\1\0\1"[ph >> 5];		// (down on the beat, which lifts them; slowly up again)
	memset(mu_row(0), 0, SKY * 40);
	for (int y = 0; y < SKY; y++) {
		mu_line[y] = MU_LUM(0);
		if (y % 5 == 2) {						// a star, and how it twinkles
			int l = 4 + (e->band[y % 15] >> 5), h = pal(y)->row[y >> 3 & 15], x = (y * y * 11 + y * 23) % 80;
			mu_row(y)[x >> 3] = (uint32_t)(h ? h : l) << (x & 7) * 4;
			if (h)
				mu_line[y] = MU_HUE(l & 14);
		}
	}
	uint32_t brown = 0x11111111 * (cv.mach & VID_M_NTSC_GTIA ? 2 : vis_hue_pal[2]);
	for (int i = -2; i < ALL; i++) {
		int j = i < 0 ? i + 10 : i;				// (-2, -1: the slices of toasters 8 and 10, the highest of their two)
		j += i == -1;
		int x = (int)((fly[j].x * 64 + way * fly[j].go / 8) % (104 * 64) >> 6) - 12, y = 184 - up - (int)((fly[j].y * 64 + way * 7 / 4) % (ROUND * 64) >> 6);
		const vis_spr_t *s = vis_spr + (i < 0 || i >= FAR || (i < BREAD && !(i & 1)) ? 0 : SPR_FAR);
		if (i < 0) {
			if (ph < 128)
				spr(s + SPR_TOAST, x, y - 2 - (SIN(2 * ph) * e->loud >> 19), brown);
		} else if (i < BREAD)
			spr(s + SPR_TOAST, x, y, brown);
		else
			spr(s + SPR_BACK + wing, x, y, 0), spr(s + SPR_BODY, x, y, 0), spr(s + SPR_WING + wing, x, y, 0);
	}
	for (uint32_t *d = mu_row(0); d < mu_row(SKY); d++)		// GTIA's order: a byte's left pixel in its bits 7-4
		*d = (*d & 0x0F0F0F0F) << 4 | (*d >> 4 & 0x0F0F0F0F);
	for (int y = SKY; y < MU_ROWS; y++) {
		int h = (MU_ROWS - 1 - y) * 11;
		if (!(y & 1)) {
			memset(PX, y == SKY ? 6 : 2, 80);
			for (int b = 0; b < 15; b++)
				if (e->band[b] > h)
					PX[3 + 5 * b] = PX[6 + 5 * b] = 9, PX[4 + 5 * b] = PX[5 + 5 * b] = 12;
		}
		put1(y, MU_LUM(pal(y)->row[(MU_ROWS - 1 - y) * 5 >> 3]));
	}
}

static void dot(int x, int y, int l)
{
	uint8_t *d = (uint8_t *)mu_row(y) + (x >> 1);
	*d = x & 1 ? (*d & 0xF0) | l : (*d & 15) | l << 4;
}
// 4: a scope a voice, each in a lane and a hue of its own, held still at the steepest way up through its middle
static void scope(void)
{
	int nv = mu.voices, h = MU_ROWS / nv, most = 0, half = cv.k >> 1, g = v->u.scope.gain;
	for (int i = 0; i < nv; i++) {
		int8_t w[80 + MU_POINTS];
		memcpy(w, v->u.scope.old[i], 80), memcpy(w + 80, mu.wave[i], half), memcpy(v->u.scope.old[i], w + half, 80);
		int sum = 0, at = 0, up = 0;
		for (int k = 80; k < 80 + half; k++)
			sum += w[k];
		sum /= half;
		for (int k = 1; k < half; k++)
			if (w[k - 1] < sum && w[k] >= sum && w[k] - w[k - 1] > up)
				up = w[k] - w[k - 1], at = k - 1;
		int y0 = i * h, mid = h >> 1, c = i * 16 / nv + 1;
		for (int y = y0; y < y0 + h; y++) {			// the lane: its middle line, a mark every 8 pixels
			uint32_t *d = mu_row(y);
			mu_line[y] = MU_LUM(pal(y)->row[c]);
			for (int x = 0; x < 10; x++)
				d[x] = y == y0 + mid ? 0x22222222 : y & 3 || y == y0 ? 0 : 0x02000000;
		}
		for (int x = 0, last = 0; x < 80; x++) {	// the trace, joined up, with a glow of 3 lines on both sides
			int s = w[at + x] - sum;
			if (s > most) most = s;
			if (-s > most) most = -s;
			s = mid - (s * g * h * 3 >> 16);
			s = y0 + (s < 4 ? 4 : s > h - 4 ? h - 4 : s);
			if (!x) last = s;
			int lo = s < last ? s : last, hi = s < last ? last : s;
			for (int k = 0; k < 3; k++)
				dot(x, lo - 3 + k, "\1\3\6"[k]), dot(x, hi + 3 - k, "\1\3\6"[k]);
			for (uint8_t *d = (uint8_t *)mu_row(lo) + (x >> 1); d < (uint8_t *)mu_row(hi + 1); d += 40)
				*d |= x & 1 ? 15 : 0xF0;
			last = s;
		}
	}
	for (int y = nv * h; y < MU_ROWS; y++)
		put0(y);
	// the loudest voice fills 3/4 of its lane; the gain is slow to grow, the glow faint: with 8 voices cut in and out together the lanes flashed
	int want = most < 24 ? 255 : 6000 / most;
	v->u.scope.gain += want < g ? (want - g - 3) / 4 : want > g && v->e.n & 1;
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
		if ((unsigned)y >= MU_ROWS)
			continue;
		int t = y * a->nv * 8 / 5 & 255;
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
// beats a minute. Lines: 0-9 the digits, 12-14 the top, 18-97 8 rows of bricks, 8 of 10 lines each, 151-154 the bat
static void six(void)
{
	six_t *b = &v->u.six;
	ear_t *e = &v->e;
	int n = 0;
	for (int r = 0; r < 8; r++)
		for (int m = b->row[r]; m; m &= m - 1)
			n++;
	if (e->beats != b->beat || !b->y0) {
		b->beat = e->beats, b->x0 = b->x1, b->y0 = b->y1;
		if (!b->y0)
			b->x0 = 39, b->y0 = 146;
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
			b->x1 = 7 + (rnd() >> 4) % 65, b->y1 = 146;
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
	for (int y = 0; y < MU_ROWS; y++) {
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
			} else if (y >= 151 && y < 155)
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

static void newpal(void)
{
	v->pal[1] = v->pal[0], v->pal[0] = vis_pal[v->col], v->wipe = 0;
	if (v->col == PAL_GLOW)
		memset(v->pal[0].row, v->hue, 17);			// (all, the pairs' too)
	if (!(cv.mach & VID_M_NTSC_GTIA))
		for (int i = 0; i < 17; i++)
			v->pal[0].row[i] = vis_hue_pal[v->pal[0].row[i]];
}
void vis_colour(void)
{
	v->col = (v->col + 1) % PAL_N, v->mark = v->e.beats >> 3;
	newpal();
}
void vis_open(void)
{
	memset(mu.vis, 0, sizeof mu.vis);
	memset(v->e.ring, 30, sizeof v->e.ring);
	v->e.ref = 260, v->e.per = 120, v->seed = 1, v->hue = 4;
	newpal(), v->wipe = 40;
}
void vis_next(void)
{
	v->pic = (v->pic + 1) % VIS_N;
	memset(&v->u, 0, sizeof v->u);
}
void vis_frame(void)
{
	ear_t *e = &v->e;
	ear(e, (fft_t *)mu_row(0));
	if (v->wipe < 40)
		v->wipe += 2;
	if ((uint8_t)((e->beats >> 3) - v->mark) == 8)			// 64 beats: the next palette
		vis_colour();
	else if (v->col == PAL_GLOW && !(e->beats & 7) && e->ph < 4000 && v->wipe == 40)
		v->hue = v->hue % 15 + 1, newpal();
	switch (v->pic) {
	case VIS_EQ: eq(); break;
	case VIS_FLOW: flow(); break;
	case VIS_TOAST: toast(); break;
	case VIS_SCOPE: scope(); break;
	case VIS_AVM: avm(); break;
	case VIS_SIX: six(); break;
	}
}
