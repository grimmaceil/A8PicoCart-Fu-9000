/**
 * The Game Boy's and the 2600's picture and sound as the Atari side takes them, pure C, no SDK: see cvideo.h.
 */
#include <string.h>
#include "cvideo.h"
#include "save.h"

cv_t cv;
set_t set = SET_FIRST;

void cv_start(uint8_t *top, uint8_t *bot)
{
	static const uint8_t up[RAW_REGS] = {0xFF, 1, 1, 7, 0xFF, 0xFF, VPAD_POT_OPEN, VPAD_POT_OPEN, VPAD_POT_OPEN, VPAD_POT_OPEN};
	memset(&cv, 0, sizeof cv);
	cv.top = top, cv.bot = bot, cv.key = 0xFF;
	memcpy(cv.raw, up, sizeof up);
}

// The sound's filters, a tune's and a console's: the high pass, the equalizer's seven, the low pass, one kind: Andrew Simper's state variable filter (Cytomic, "SVF, trapezoidal"),
// stable at any corner and, in 32-bit integers, quiet at 62 Hz, where a biquad isn't. b is its band pass, l its low pass; m0-m2 mix the kind
// wanted. Off or flat: a1 0, not run, so the levels stay what they are without
// (a x c / 16384 in two parts, HI and LO >> 14: the sums of LO fit, the factors being 3 x 16384 at most, but the last band's one of 4. A band between the
// outer two is its sample and some of b: a third less to work out)
#define HI(a, c)	(((a) >> 14) * (c))
#define LO(a, c)	(((a) & 0x3FFF) * (c))
static inline __attribute__((always_inline)) void svf_run(svf_t *f, int32_t *p, int n, bool bell)
{
	int a1 = f->a1, a2 = f->a2, g = f->g, m1 = f->m1, s1 = f->s1, s2 = f->s2;
	for (; n--; p++) {
		int x = *p, d = x - s2, b = HI(d, a2) + HI(s1, a1) + ((LO(d, a2) + LO(s1, a1)) >> 14), l = s2 + HI(b, g) + (LO(b, g) >> 14);
		s1 = 2 * b - s1, s2 = 2 * l - s2;
		*p = bell ? x + HI(b, m1) + (LO(b, m1) >> 14) : HI(x, f->m0) + HI(b, m1) + HI(l, f->m2) + ((LO(x, f->m0) + LO(b, m1) + LO(l, f->m2)) >> 14);
	}
	f->s1 = s1, f->s2 = s2;
}
static void svf_set(svf_t *f, float g, float k, float m0, float m1, float m2)
{
	float a = 16384 / (1 + g * (g + k));
	if (!f->a1)
		f->s1 = f->s2 = 0;
	f->a1 = a, f->a2 = a * g, f->g = g * 16384, f->m0 = m0 * 16384, f->m1 = m1 * 16384, f->m2 = m2 * 16384;
}
// the factors from set.mus. The corners as tan(pi f / rate), worked out by the compiler (NTSC's rate: on PAL they are 1% low); a level's
// A is 10^(dB / 40). The outer two bands are shelves, for all below and above
#define TAN(f)	((float)__builtin_tan(3.14159265 * (f) / 15700))
#define DB(d)	((float)__builtin_pow(10, (d) / 40.0))
const char tone_high[] = "Off\0" "40Hz\0" "60Hz\0" "90Hz\0" "130Hz\0" "180Hz\0" "250Hz\0" "350Hz\0" "500Hz",
	tone_low[] = "Off\0" "6kHz\0" "5kHz\0" "4kHz\0" "3kHz\0" "2kHz\0" "1.5k\0" "1kHz";
const char *cv_word(const char *w, int n) { while (n--) w += strlen(w) + 1; return w; }
void tone_set(svf_t *f)
{
	static const float high[9] = {0, TAN(40), TAN(60), TAN(90), TAN(130), TAN(180), TAN(250), TAN(350), TAN(500)},
		low[8] = {0, TAN(6000), TAN(5000), TAN(4000), TAN(3000), TAN(2000), TAN(1500), TAN(1000)},
		band[TONES - 2] = {TAN(90), TAN(125), TAN(250), TAN(500), TAN(1000), TAN(2000), TAN(2800)},
		amp[13] = {DB(-12), DB(-10), DB(-8), DB(-6), DB(-4), DB(-2), 1, DB(2), DB(4), DB(6), DB(8), DB(10), DB(12)},
		root[13] = {DB(-6), DB(-5), DB(-4), DB(-3), DB(-2), DB(-1), 1, DB(1), DB(2), DB(3), DB(4), DB(5), DB(6)};
	set.mus.high ? svf_set(f, high[set.mus.high], 1.4142f, 1, -1.4142f, -1) : (void)(f->a1 = 0);
	for (int i = 0; i < TONES - 2; i++) {
		int e = set.mus.eq[i] + 6;
		float A = amp[e], g = band[i];
		f++;
		if (e == 6 || !set.mus.on)
			f->a1 = 0;
		else if (!i)
			svf_set(f, g / root[e], 1.4142f, 1, 1.4142f * (A - 1), A * A - 1);
		else if (i == TONES - 3)
			svf_set(f, g * root[e], 1.4142f, A * A, 1.4142f * (1 - A) * A, 1 - A * A);
		else
			svf_set(f, g, .7071f / A, 1, .7071f * (A - 1 / A), 0);
	}
	set.mus.low ? svf_set(f + 1, low[set.mus.low], 1.4142f, 0, 0, 1) : (void)(f[1].a1 = 0);
}

// n samples x, round 0, through the filters that are on (4 bits of fraction in there; 2^18 at most, room for the boosts), then to levels 0-60 by the loudest output so
// far: *peak, down 1/2^sink a call, never under least. Never louder than 60 levels: the peak is this call's own before it is used. (No error carried on to the
// next: it costs 3 dB of noise)
void tone_out(svf_t *f, int32_t *x, int n, int32_t *peak, int least, int sink)
{
	int32_t top = 0, p = *peak - (*peak >> sink);
	int on = 0;
	for (int k = 0; k < TONES; k++)
		if (f[k].a1) {
			for (int i = 0; !on && i < n; i++)
				x[i] = (x[i] > 1 << 18 ? 1 << 18 : x[i] < -(1 << 18) ? -(1 << 18) : x[i]) * 16;
			on = 4;
			if (f[k].m0 == 16384 && !f[k].m2)		// (two loops: a test in one costs what the short way saves)
				svf_run(f + k, x, n, true);
			else
				svf_run(f + k, x, n, false);
		}
	for (int i = 0; i < n; i++) {
		int32_t a = x[i] >>= on;
		a = a < 0 ? -a : a;
		top = a > top ? a : top;
	}
	p = p < least ? least : p;
	*peak = p = top > p ? top : p;
	int s = p >> 15 ? 17 - __builtin_clz(p) : 0, g = (30 << 16) / (p >> s);		// (p >> s: 15 bits at most, so x * g fits)
	for (int i = 0; i < n; i++)
		cv.snd[0][i] = 30 + (((x[i] >> s) * g + 0x8000) >> 16);
}
// A console's frame, cv.smp to cv.snd[0]: no filter on: as they are, capped. Else as loud as without, but turned down where that would cap (a boost)
void tone_frame(tone_t *t)
{
	int on = 0;
	for (int k = 0; k < TONES; k++)
		on |= t->f[k].a1;
	for (int i = 0; i < cv.k; i++) {
		int s = cv.smp[i], v = 30 + (s >> 7);
		if (on)
			t->x[i] = s;
		else
			cv.snd[0][i] = v < 0 ? 0 : v > 60 ? 60 : v;		// (in place: byte i is behind sample i)
	}
	if (on)
		tone_out(t->f, t->x, cv.k, &t->peak, 30 << 7, 10);
}

// ANTIC starts the list at scan line 8, row 0's: y0 blank lines ($70 is 8, $n0 n + 1), then mode E lines ($0E), each
// with its address ($4E) where the counter can't just go on: the first, $B000's (102) and the bottom view's (192)
int cv_dlist(uint8_t d[NES_DL_MAX], int y0, int ny)
{
	uint8_t *p = d;
	for (int b = y0; b > 0; b -= 8)
		*p++ = b < 8 ? (b - 1) << 4 : 0x70;
	for (int y = y0; y < y0 + ny; y++)
		if (y == y0 || y == 102 || y == 192) {
			unsigned a = 0xA000 + NES_AT(y);
			*p++ = 0x4E, *p++ = a, *p++ = a >> 8;
		} else
			*p++ = 0x0E;
	*p++ = 0x41, *p++ = 0x10, *p++ = 0xBE;		// JVB to the list itself
	return p - d;
}

// record k: line k's writes 1-3, line k - 1's 4-6 (cvideo.h's table). Beside the picture every colour is 0, the TIA's black.
// The Game Boy's black, code 0, isn't sent (the 6502 set it once); its white, code 3, is in the +0 of the lines beside the picture. +6, the session's tag (top, bottom), stays.
// The NES's: no rows (cv.ny 0), the field's PRIOR as that white
void cv_build_field(vid_field_t *f, int lines, int vcs, bool end)
{
	uint8_t *r = f->code, a[4];
	f->lines = lines;
	for (int k = 0; k < lines; k++, r += VID_STRIDE) {
		unsigned y = k - 8;
		uint32_t c = y - cv.y0 < cv.ny ? cv.col[y] : vcs ? 0 : cv.col[cv.y0] >> 24 << 8;	// (unsigned: above the picture is far past ny)
		r[0] = c >> 8, r[1] = c >> 16;
		if (vcs) {
			r[2] = c >> 24, r[VID_STRIDE + 3] = c;		// (COLUBK in the low byte)
			r[VID_STRIDE + 4] = 0x10 | cv.snd[0][k];	// AUDC: volume only
			r[VID_STRIDE + 5] = 0x10 | cv.snd[1][k];
		} else {
			vid_audio_voices(cv.snd[0][k], a);
			r[2] = a[0], r[VID_STRIDE + 3] = a[1], r[VID_STRIDE + 4] = a[2], r[VID_STRIDE + 5] = a[3];
		}
		r[7] = VID_MARK;
	}
	r[7] = end ? 0 : VID_MARK;		// record `lines`: the last line's writes 4-6, and the end
}
