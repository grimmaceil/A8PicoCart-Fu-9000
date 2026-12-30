/**
 * The dance floor (vis.c's): twelve dances of real dancers (dance_data.h), each on its tiny stage, danced by three bodies hung on the same 13 points: the
 * Claude Code mascot, an orange asterisk with gloves, a cartoon of Dario Amodei. A dance takes 32 beats, C the next at once. 80 x 96 pixels (64 over
 * the panel) of 256 colours, a pair of lines each (put2's), written as spans straight into the picture: the stage's rows, its things, the bodies.
 */
#ifndef __DANCE_H__
#define __DANCE_H__

enum { DISCO, BARN, MEADOW, STAGE, SNOW, TENT, FARM, MOON, BEACH };
#include "dance_data.h"
enum { HIP, HIPL, NECK, SHL, HEAD, ELL, ELR, HAL, HAR, KNL, KNR, FTL, FTR, HIPR, SHR, JOINTS };
typedef struct { int16_t x, y, z; } pt_t;			// 1/16 pixel, 1/16 row (down), nearness
#define C(l, h)	((l) << 4 | (h))					// luminance, NTSC hue
#define N_DANCES	(int)(sizeof dances / sizeof *dances)

// row y's pixels x0 to x1 - 1: the one that writes the picture, and that clips
static void bar(int y, int x0, int x1, int c)
{
	x0 = x0 < 0 ? 0 : x0, x1 = x1 > 80 ? 80 : x1;
	if ((unsigned)y >= mu.rows >> 1 || x0 >= x1)
		return;
	int f = v->e.n & 1, n = (x1 >> 1) - ((x0 + 1) >> 1);
	uint8_t *l = (uint8_t *)mu_row(2 * y + f) + (x0 >> 1), *h = f ? l - 40 : l + 40, lc = (c >> 4) * 0x11, hc = (c & 15) * 0x11;
	if (x0 & 1)
		*l = (*l & 0xF0) | (lc & 15), *h = (*h & 0xF0) | (hc & 15), l++, h++;
	if (n > 12)
		memset(l, lc, n), memset(h, hc, n), l += n, h += n;
	else
		while (n-- > 0)
			*l++ = lc, *h++ = hc;
	if (x1 & 1)
		*l = (*l & 15) | (lc & 0xF0), *h = (*h & 15) | (hc & 0xF0);
}
// half the width, 1/16 pixel, of a circle of r/4 rows, k rows off its middle (a pixel is 1.7 rows wide); 0: outside
static int half(int k, int r)
{
	static const uint8_t w[9] = {16, 16, 15, 15, 14, 12, 11, 8, 4};
	k = (k < 0 ? -k : k) * 4;
	return k > r ? 0 : w[k * 8 / r] * r * 5 >> 5;
}
// a limb from a to b, r/4 rows thick each way, its ends round: a row is as wide as the widest of the circles whose middles lie n rows or nearer
static void limb(const pt_t *a, const pt_t *b, int r, int c)
{
	if (a->y > b->y) {
		const pt_t *t = a;
		a = b, b = t;
	}
	int n = (r - 2) >> 2, y0 = a->y >> 4, y1 = b->y >> 4, slope = y1 > y0 ? (b->x - a->x) * 16 / (b->y - a->y) : 0, at = a->x - (slope * (a->y & 15) >> 4), w[6];		// at: x at row y0's top
	for (int k = 0; k <= n; k++)
		w[k] = half(k, r), w[k] = w[k] < 8 ? 8 : w[k];
	for (int y = y0 - n; y <= y1 + n; y++) {
		int lo = 32000, hi = -32000;
		for (int k = y - y1 > -n ? y - y1 : -n; k <= n && k <= y - y0; k++) {		// the middle's row: y - k
			int p = at + slope * (y - k - y0), q = y - k == y1 ? b->x : p + slope, e = w[k < 0 ? -k : k];
			p = y - k == y0 ? a->x : p;
			if (p > q) {
				int t = p;
				p = q, q = t;
			}
			lo = p - e < lo ? p - e : lo, hi = q + e > hi ? q + e : hi;
		}
		bar(y, (lo + 8) >> 4, (hi + 8) >> 4, c);
	}
}
static void disc(int x, int y, int r, int c)
{
	pt_t p = {x, y, 0};
	limb(&p, &p, r, c);
}
// dance d at ph (65536 a loop), seen from yaw, its floor point at x, y, its height h rows. The two Russian dances: the lower foot on the floor always (squatting
// on their toes, the captured ankles never came near it), or in the deepest squat the seat
static void pose(pt_t *p, int d, uint32_t ph, int yaw, int x, int y, int h)
{
	int32_t a[39];
	const int8_t *c = dances[d].c;
	for (int i = 0; i < 39; i++)
		a[i] = *c++ << 15;
	for (int k = 1; k <= dances[d].k; k++) {
		int s = SIN((k * ph >> 7) & 511), t = SIN(((k * ph >> 7) + 128) & 511);
		for (int i = 0; i < 39; i++)
			a[i] += t * c[i] + s * c[i + 39];
		c += 78;
	}
	int sy = SIN(yaw & 511) >> 5, cy = SIN((yaw + 128) & 511) >> 5, hx = h * 80, hy = h * 137;		// (65536/205 a pixel, /120 a row: 1.7)
	for (int i = 0; i < 13; i++) {
		int px = a[3 * i] >> 11, py = a[3 * i + 1] >> 11, pz = a[3 * i + 2] >> 11;		// (1/16 of a unit)
		p[i] = (pt_t){((px * cy + pz * sy) >> 10) * hx >> 14, -py * hy >> 14, (pz * cy - px * sy) >> 10};
	}
	for (int i = HIPL; i <= FTR; i++)
		p[i].x += p[HIP].x, p[i].y += p[HIP].y;
	for (int i = HIPR; i <= SHR; i++) {
		pt_t *l = p + (i == HIPR ? HIPL : SHL), *m = p + (i == HIPR ? HIP : NECK);
		p[i] = (pt_t){2 * m->x - l->x, 2 * m->y - l->y, i == HIPR ? -l->z : 2 * m->z - l->z};
	}
	int low = p[FTL].y > p[FTR].y ? p[FTL].y : p[FTR].y, seat = p[HIP].y + h * 5 / 4;
	low = dances[d].place != SNOW && dances[d].place != TENT ? 0 : seat > low ? seat : low;
	for (int i = 0; i < JOINTS; i++)
		p[i].x += x * 16, p[i].y += y * 16 - low;
}
static void shadow(const pt_t *p, int y, int w)
{
	bar(y, (p[HIP].x >> 4) - w, (p[HIP].x >> 4) + w, C(1, 0)), bar(y + 1, (p[HIP].x >> 4) - w + 2, (p[HIP].x >> 4) + w - 2, C(1, 0));
}
// how far a face's features have gone round with the shoulders, pixels to the right; AWAY: its back is turned
#define AWAY	99
static int facing(const pt_t *p) { return p[SHL].x < p[SHR].x - 20 ? AWAY : (p[SHR].z - p[SHL].z) / 110; }

// The cartoon's head: 15 x 23, scaled. h, H the hair, s, d the skin and its shade, g the glasses, w white, k an eye, m the mouth
static const char face[23][16] = {
	".....hHh.hh....", "...hhhhHhhhh...", "..hHhhhhhhHhh..", ".hhhhHhhHhhhhh.", "hhHhhhhhhhhHhhh", "hhhhhHhhhHhhhhH", "Hhhhhhhhhhhhhhh", "hhHhhsshsshhHhh",
	".hhhsssssssshh.", ".hhsssssssssHh.", "..gggggsggggg..", ".sgwkwgggwkwgs.", ".sgwkwgsgwkwgs.", "..gggggsggggg..", "..sssssdsssss..", "..ssssddsssss..",
	"..sssssssssss..", "..smwwwwwwwms..", "...smwwwwwms...", "...ssmmmmmss...", "....sssssss....", ".....sssss.....", "......sss......"};
static int boots(void) { return dances[v->u.dance.d].place == SNOW ? hue(C(6, 3)) : C(14, 0); }		// (white ones can't be seen on snow)
static void person(const pt_t *p, int y, int h)
{
	enum { SKIN = C(12, 2), SHADE = C(9, 2), HAIR = C(3, 1), CURL = C(5, 1), SHIRT = C(5, 8), SLEEVE = C(7, 8), JEANS = C(5, 0) };
	int u = h / 15, far = p[SHL].z > p[SHR].z, n = (h * 23 + 30) / 60, w = h / 4, rs = (23 << 8) / n, cs = (15 << 8) / w;		// far: the right side's
	shadow(p, y, 7);
	for (int i = 0; i < 2; i++) {
		int s = far ^ i;				// 1: the right limbs
		pt_t top = {p[HIP].x + (p[s ? HIPR : HIPL].x - p[HIP].x) / 3, p[HIP].y, 0};		// (at the hip joints themselves they were wider than the shirt)
		limb(&top, p + KNL + s, 5 * u / 2, hue(JEANS)), limb(p + KNL + s, p + FTL + s, 2 * u, hue(JEANS));
		pt_t toe = {p[FTL + s].x + 8, p[FTL + s].y + 8, 0};
		limb(p + FTL + s, &toe, 2 * u, boots());
		if (i) {						// (between the far arm and the near one)
			pt_t hem = {(p[NECK].x + 3 * p[HIP].x) / 4, (p[NECK].y + 3 * p[HIP].y) / 4, 0};		// (over the hips, whose moves show)
			limb(p + SHL, p + SHR, 2 * u, hue(SHIRT));		// (his shoulders, a pixel or two past the shirt: the arms hang on them)
			limb(p + NECK, &hem, h * 3 / 10, hue(SHIRT)), limb(p + HIP, p + HIP, h * 3 / 10, hue(JEANS));
			int x = (p[HEAD].x + p[NECK].x) >> 5, top = (p[HEAD].y >> 4) - n * 2 / 3, lean = p[HEAD].x - p[NECK].x;
			bool back = facing(p) == AWAY, song = v->e.ph < 26000;			// (he sings on the beat)
			disc(p[NECK].x, p[NECK].y - 16, 2 * u, hue(SHADE));
			for (int r = 0; r < n; r++) {
				const char *row = face[r * rs >> 8];
				for (int q = 0, a = 0, at = x - w / 2 + (lean * (n - r) * 273 >> 16); q < w; q = a) {		// (273: 1 / 15 of 1 / 16)
					char c = row[q * cs >> 8];
					while (a < w && row[a * cs >> 8] == c)
						a++;
					if (c != '.')
						bar(top + r, at + q, at + a, hue(c == 'h' || (back && r < n * 9 / 10) ? HAIR : c == 'H' ? CURL : c == 's' ? SKIN : c == 'd' ? SHADE
							: c == 'w' && (r < n * 2 / 3 || !song) ? C(15, 0) : c == 'm' ? C(5, 3) : 0));
				}
			}
		}
		limb(p + (s ? SHR : SHL), p + ELL + s, 2 * u, hue(SLEEVE)), limb(p + ELL + s, p + HAL + s, 2 * u, hue(SLEEVE));
		disc(p[HAL + s].x, p[HAL + s].y, 2 * u, hue(SKIN));
	}
}
// The mascot, pixel art of blocks 2 pixels by u rows, 9 x 5 and four legs, that takes the dancer's steps a block at a time: a hand up or down is an arm's
// two blocks up or down, a foot kicks and lifts its two legs, bent knees are short legs; it leans, hops, turns its back, blinks
static void mascot(const pt_t *p, int y, int h)
{
	int c = hue(C(9, 2)), u = h > 50 ? 4 : 3, x = p[HIP].x >> 4, lean = (p[NECK].x - p[HIP].x) * 2, eye = facing(p), l[2];
	int low = p[FTL].y > p[FTR].y ? p[FTL].y : p[FTR].y, up = (y * 16 - low) >> 4, leg = ((low - p[HIP].y) * 4 / h - 14) * u / 9;
	leg = leg < 1 ? 1 : leg > 2 * u ? 2 * u : leg, up = up > 0 ? up : 0;
	shadow(p, y, 9), y -= up;
	for (int i = 0; i < 4; i++) {
		int f = (p[FTL].x < p[FTR].x) ^ (i > 1), kick = ((p[f ? FTL : FTR].x - p[HIP].x) >> 4) + (i > 1 ? -3 : 3), n = (low - p[f ? FTL : FTR].y) >> 5;
		kick = kick < -4 ? -2 : kick > 4 ? 2 : 0, n = n > leg - 1 ? 1 : leg - n;
		for (int k = 0; k < n; k++)
			bar(y - leg + k, x - 7 + 4 * i + kick * (k >= leg / 2), x - 5 + 4 * i + kick * (k >= leg / 2), c);
	}
	for (int i = 0; i < 2; i++)			// the left arm's, the right one's: -2 to 2 blocks from the shoulder's
		l[i] = (p[NECK].y - p[(p[HAL].x < p[HAR].x) ^ i ? HAL : HAR].y + h) / (2 * h), l[i] = l[i] < -2 ? -2 : l[i] > 2 ? 2 : l[i];
	for (int b = -2, r = y - leg - 1; b < 3; b++)
		for (int k = 0, at = x + (lean * (b + 2) >> 7); k < u; k++, r--) {
			bar(r, at - 9, at + 9, c);
			if (eye != AWAY && (b == 1 ? v->e.n % 200 > 8 || !k : !b && k == u - 1))
				bar(r, at + eye - 6, at + eye - 4, 0), bar(r, at + eye + 4, at + eye + 6, 0);
			for (int i = 0; i < 2; i++)
				if (!b)
					bar(r, at + (i ? 9 : -13), at + (i ? 13 : -9), c);
				else if (l[i] > 0 ? b > 0 && b <= l[i] : b < 0 && b >= l[i])
					bar(r, at + (i ? 11 : -13), at + (i ? 13 : -11), c);
		}
}
// The asterisk: eleven rays, each as long as its band is loud, turning; a dancer's arms and legs in white gloves and boots
static void aster(const pt_t *p, int y, int h)
{
	int c = hue(C(9, 2)), dark = C(4, 0), u = h / 15, eye = facing(p);
	pt_t m = {p[NECK].x, (p[NECK].y * 3 + p[HIP].y) / 4 - h * 3, 0};		// (h * 3: a good quarter of the star's height up, clear of the arms)
	shadow(p, y, 6);
	for (int s = 0; s < 2; s++) {
		limb(&m, p + (s ? HIPR : HIPL), u, dark), limb(p + (s ? HIPR : HIPL), p + KNL + s, u, dark), limb(p + KNL + s, p + FTL + s, u, dark);
		disc(p[FTL + s].x, p[FTL + s].y, 3 * u, boots());
	}
	int turn = (v->e.n * 2 + (p[SHL].y - p[SHR].y)) & 511;
	for (int i = 0; i < 11; i++) {
		int a = turn + i * 47, l = h * (52 + (hash(i) >> 28) + (v->e.band[i] >> 3)) >> 4;		// (1/16 row)
		pt_t e = {m.x + (SIN(a & 511) * (l * 9 >> 4) >> 15), m.y - (SIN((a + 128) & 511) * l >> 15), 0};
		limb(&m, &e, 3 * u / 2, c);
	}
	for (int s = 0; s < 2; s++) {
		limb(p + (s ? SHR : SHL), p + ELL + s, u, dark), limb(p + ELL + s, p + HAL + s, u, dark);
		disc(p[HAL + s].x, p[HAL + s].y, 2 * u + 2, C(15, 0));
		if (eye != AWAY)
			disc(m.x + (s ? 28 : -28) + eye * 12, m.y - 16, 2 * u, C(15, 0)), disc(m.x + (s ? 28 : -28) + eye * 16, m.y - 12, u, 0);
	}
}

// Place w, R rows, the floor from F down; t the way, 64 a field: its rows, then what stands before them
static void stage(int w, int R, int F, uint32_t t)
{
	uint8_t a[80];			// made once: the hills' heights, two pixels each; the curtain's folds, luminances and hues as the picture has them
	int beat = v->e.beats, lit = v->e.ph < 24000, i, k;
	for (i = 0; i < 40; i++)
		if (w == STAGE)
			a[i] = (4 + (SIN((i * 120 + (t >> 7)) & 511) >> 14)) * 0x11, a[40 + i] = (hue(4) & 15) * 0x11;
		else
			a[i] = F - 16 - (SIN((i * 8 + (t >> 8)) & 511) >> 12), a[40 + i] = F - 6 - (SIN((i * 14 + (t >> 6) + 90) & 511) >> 13);
#define FILL(c)		bar(y, 0, 80, hue(c))
#define DOT(x, c)	bar(y, x, (x) + 1, c)
#define ANY(r)		((int)((r) >> 8 & 255) * 5 >> 4)		/* a place in the row, by chance */
	for (int y = 0; y < R; y++) {
		int d = y - F, z = d >= 0 ? 1024 / (d + 6) : 0;		// z: how far this row of the floor is
		uint32_t r = hash(y * 77 + w);
		uint8_t *l = (uint8_t *)mu_row(2 * y + (v->e.n & 1)), *h = v->e.n & 1 ? l - 40 : l + 40;
		mu_line[2 * y + (v->e.n & 1)] = MU_LUM(0), mu_line[2 * y + (~v->e.n & 1)] = MU_HUE(10);
		if (d >= 0 && w == DISCO)				// lit tiles, new ones each beat, from the middle out to both sides
			for (i = 0, k = 40 << 8, z += 8; k < 80 << 8; i++, k += (512 << 8) / z)
				for (int s = 0; s < 2; s++) {
					uint32_t n = hash((s ? ~i : i) * 5 + (z - 8) / 16 * 131 + beat * 7);
					int e = k + (512 << 8) / z;
					bar(y, s ? 80 - (e >> 8) : k >> 8, s ? 80 - (k >> 8) : e >> 8, hue(C((n >> 28) < 7 ? 3 + 5 * lit : 2, 1 + ((n >> 8 & 255) * 15 >> 8))));
				}
		else if (d >= 0 && (w == BARN || w == STAGE || w == TENT)) {		// boards, to the point they run to, in the stage's spotlight
			int spot = w == STAGE ? 30 - ((d - 12) * (d - 12) >> 3) : 0, wide = (1100 << 6) / (z * 8 + 20);		// (1/64 pixel)
			FILL(w == TENT ? C(7, 1) : C(6, 2)), bar(y, 40 - spot, 40 + spot, hue(C(10, 2)));
			for (int n = 0, x = wide; n < 10 && x < 42 << 6; n++, x += 2 * wide)
				k = hue(C(x >> 6 < spot ? 8 : 4, 2)), DOT(40 + (x >> 6), k), DOT(40 - (x >> 6), k);
		} else if (d >= 0 && w == MOON)			// craters
			for (FILL(C(7 + (d < 2), 0)), i = 0; i < 3; i++)
				k = ANY(hash((y >> 2) * 3 + i)), bar(y, k, k + 3, C(4 + (y & 3) / 2, 0));
		else if (d >= 0 && w == SNOW)
			FILL(C(13 - (d < 2), d < 2 ? 8 : 0));
		else if (d >= 0 && w == BEACH)
			FILL(C(11 - (d < 2), d < 2 ? 15 : 1));
		else if (w == MEADOW || w == FARM) {
			if (d > 0)
				FILL(C(7, 12));
			else
				FILL(C(9 + (y * 180 / F >> 5), 9));
			for (i = 0; i < 40 && d <= 0 && d > -26; i++)
				if (y >= a[i]) {
					int c = hue(y < a[40 + i] ? C(5, 11) : C(7 + (y - a[40 + i] < 2), 12));
					l[i] = (c >> 4) * 0x11, h[i] = (c & 15) * 0x11;
				}
			for (i = 0; i < 6 && d > 0 && w == MEADOW; i++)		// flowers
				r = hash(r + i), DOT(ANY(r + (t >> 6 & 0xFFFF) * 819), hue(C(13, "\0\1\4\5"[r >> 30])));
			if (w == FARM && d >= -8 && d < 1)					// a fence
				for (i = 0; i < 80; i += 10)
					bar(y, i, i + (d == -6 || d == -3 ? 10 : 2), C(13, 0));
		} else if (w == DISCO || w == MOON || w == SNOW) {		// the night: stars; the ball's spots, that go round
			FILL(w == SNOW ? C(1, 7) : 0), k = ANY(r);
			if (w == DISCO && !(r & 3))
				k = ((unsigned)k + (t >> 4) * (1 + (y & 1))) % 80, bar(y, k, k + 2, hue(C(6, 1 + (r >> 16 & 15) % 15)));
			else if (w != DISCO && !(r & 3))
				DOT(k, C(5 + (((r >> 20) + (t >> 9)) & 7), 0));
		} else if (w == BARN && y)		// (planks: the row above)
			memcpy(l, l - 80, 40), memcpy(h, h - 80, 40);
		else if (w == BARN)
			for (FILL(C(1, 3)), i = 0; i < 80; i += 10)
				bar(y, i, i + 9, hue(C(3 + (i / 10 & 1), 3)));
		else if (w == STAGE) {
			memcpy(l, a, 40), memcpy(h, a + 40, 40);
			k = 13 + (y * y >> 9) - (y * 28 >> 8);
			if (y >= 9)
				bar(y, k, 80 - k, hue(C(2, 7)));
			for (i = k; i < 80 - k && y > 5 && y < 9; i += 9)
				bar(y, i + 9 - y, i + y, hue(C(2, 7)));
		} else if (w == TENT) {			// lozenges, and bunting under them
			int blue = hue(C(7, 8)), m = y >> 1 & 15;
			for (i = 0; i < 40; i++)
				if (((2 * i + m) >> 3 ^ (2 * i - m + 16) >> 3) & 1)
					l[i] = 0xEE, h[i] = 0;
				else
					l[i] = (blue >> 4) * 0x11, h[i] = (blue & 15) * 0x11;
			k = y - F / 2;
			for (i = 0; i < 81 && k > 0; i += k > 4 ? 80 : 8)
				bar(y, i - k + 1, k > 4 ? 80 : i + k, hue(C(10, 1)));
		} else if (d >= -12) {			// the sea
			for (FILL(C(5, 8)), i = 0; i < 4; i++)
				r = hash(r + i + (t >> 9)), DOT(i < 2 ? 34 + (int)((r >> 8) % 12) : ANY(r), hue(C(12, i < 2 ? 1 : 0)));
		} else
			k = y * 8 / (F - 12), FILL(C(4 + k, "\6\5\5\4\4\3\2\2"[k]));
	}
	for (int y = 0; y < F; y++)			// round things: the mirror ball, the sun, the Earth, the sunset's sun in stripes
		if (w == DISCO && y < 18) {
			for (int n = y < 2 ? 0 : half(y - 9, 30) >> 4, j = -n; j < n; j++)
				DOT(40 + j, C(5 + (hash(y * 9 + j + (t >> 9)) >> 29) + 3 * lit, 0));
			if (y < 2)
				DOT(40, C(6, 0));
		} else if ((w == MEADOW || w == FARM) && y < 19)
			k = half(y - 10, 34) >> 4, bar(y, 66 - k, 66 + k, hue(C(14, 1)));
		else if (w == MOON && y < 30)
			for (int n = half(y - 16, 50) >> 4, j = -n; j < n; j += 2) {
				uint32_t q = hash((y >> 2) * 40 + ((j + (int)(t >> 9)) >> 2)) >> 30;
				bar(y, 62 + j, 62 + (j + 2 < n ? j + 2 : n), hue(j > 3 ? C(2, 8) : y < 7 || y > 25 || q == 1 ? C(14, 0) : q ? C(7, 8) : C(8, 12)));
			}
		else if (w == BEACH && y < F - 12 && y > F - 37)
			k = half(y - F + 16, 80) >> 4, y < F - 26 || (y - F) & 3 ? bar(y, 40 - k, 40 + k, hue(C(14, y < F - 26 ? 1 : 2))) : (void)0;
	if (w == MEADOW || w == FARM)		// clouds
		for (int n = 0; n < 3; n++)
			for (i = -2; i < 3; i++)
				k = (int)(((t >> (7 - n)) + 41 * n) % 110) - 15 + (i < 0 ? -2 * i : i), bar(5 * n + 6 + i, k, k + 9 - 3 * (i < 0 ? -i : i), C(14, 0));
	if (w == BARN) {					// a string of lamps, hay
		for (i = 0; i < 80; i += 6)
			k = i % 40 - 20, bar(10 - (k * k >> 6), i, i + 2, hue(C((i / 6 + beat) & 1 ? 14 : 7, 1 + i % 5)));
		for (int y = F - 14; y < F; y++)
			for (i = 0; i < 28; i += 2)
				k = i < 14 ? i : 52 + i, bar(y, k, k + 2, hue(C(8 + (hash(i * 3 + y) >> 30), y == F - 14 || !i || i == 26 ? 2 : 1)));
	}
	for (int n = 0; n < 5 && w == SNOW; n++) {		// onion domes on their towers
		static const uint8_t at[5] = {9, 24, 41, 58, 72}, top[5] = {26, 18, 8, 20, 28}, onion[20] = {0, 0, 0, 0, 1, 1, 1, 2, 2, 3, 4, 5, 5, 5, 5, 5, 4, 4, 3, 3};
		for (int y = top[n] * F / 62, j = 0; y < F; y++, j++)
			if (j < 4)
				DOT(at[n], hue(C(13, 1)));
			else if (j < 20)
				for (i = -onion[j]; i < onion[j]; i += 2)
					bar(y, at[n] + i, at[n] + (i + 2 < onion[j] ? i + 2 : onion[j]), hue(C(6 + ((j + i + 8) & 2), "\4\14\3\10\5"[n])));
			else {
				bar(y, at[n] - 3, at[n] + 4, hue(C(6, 3)));
				if (j % 6 < 3)
					DOT(at[n], hue(C(12, 3)));
			}
	}
	if (w == BEACH) {					// a palm: its trunk, two arcs of leaves a side
		for (int y = 14; y < F + 4; y++)
			i = 6 + ((y - 14) * (y - 14) >> 7) + (SIN(((t >> 4) + y) & 511) >> 15), bar(y, i, i + 2, hue(C(2, 2)));
		for (int j = -11; j < 12; j++)
			for (k = j < 0 ? -j : j, i = 0; i < 3; i++)
				bar(9 + k * k / 12 + i, 7 + j, 8 + j, hue(C(4 + (j & 1), 12))), bar(10 - k / 2 + k * k / 10 + i, 7 + j, 8 + j, hue(C(4 + (j & 1), 12)));
	}
}
static void hen(int x, int y, int down)			// 7 x 6 pixels, pecking on the beat
{
	bar(y - 6 + down, x + 5, x + 7, C(14, 0)), bar(y - 5 + down, x + 5, x + 7, C(14, 0)), bar(y - 5 + down, x + 7, x + 8, hue(C(9, 1))), bar(y - 7 + down, x + 5, x + 6, hue(C(7, 4)));
	bar(y - 5, x, x + 1, C(12, 0)), bar(y - 4, x, x + 6, C(14, 0)), bar(y - 3, x, x + 6, C(14, 0)), bar(y - 2, x + 1, x + 5, C(12, 0));
	bar(y - 1, x + 2, x + 3, hue(C(8, 1))), bar(y - 1, x + 4, x + 5, hue(C(8, 1)));
}
static void dance(void)
{
	int R = mu.rows >> 1, F = R * 11 / 16, h = R * 5 / 8, turn = (v->e.beats >> 5 & 7) << 3 | v->col;
	uint32_t t = v->u.dance.way += 64;
	if (t == 64)
		v->u.dance.d = mu.tick % N_DANCES;
	else if (v->u.dance.turn != turn)
		v->u.dance.d = (v->u.dance.d + 1) % N_DANCES;
	v->u.dance.turn = turn;
	int d = v->u.dance.d, w = dances[d].place;
	stage(w, R, F, t);
	uint32_t ph = ((v->e.beats % dances[d].beats << 16) + v->e.ph) / dances[d].beats;
	int yaw = 2 * dances[d].yaw, sway = SIN((t >> 8) & 511) >> 10;		// (the view swings by 22 degrees)
	pt_t p[JOINTS];
	int walk = w == MOON ? (int)(t >> 7) % 120 - 60 : 0;			// (backwards over the Moon)
	pose(p, d, ph, yaw + sway, 15 - walk, R - 9, h), mascot(p, R - 9, h);
	pose(p, d, ph - 1500, yaw + sway, 65 - walk, R - 9, h), aster(p, R - 9, h);
	pose(p, d, ph, yaw - sway, 40 - walk, R - 5, h), person(p, R - 5, h);
	for (int i = 0; i < 3 && w == FARM; i++)
		hen(9 + 27 * i, R - 1 - i % 2, v->e.ph < 20000 && (v->e.beats + i) % 2 ? 3 : 0);
	for (int y = 0; y < R && w == SNOW; y++) {					// it snows, before everybody
		uint32_t r = hash(y - (t >> 6) + 999);
		if (!(r & 3))
			bar(y, ANY(r + (t >> 8 & 0xFF) * 819), ANY(r + (t >> 8 & 0xFF) * 819) + 1, C(15, 0));
	}
}
#endif
