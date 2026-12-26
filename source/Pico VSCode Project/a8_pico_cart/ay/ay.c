/**
 * The AY-3-8910's and YM2149's other files (ay.h; music.h's core ay): their fields. Register dumps, YM3 to YM6 with the effects of YM5 and YM6 (SID voice,
 * digidrum, sync buzzer) and VTX; the frames of pt3.c; z80run.c's for the rest. Layout and rules of the dumps: AtariAudio's YmRenderer (Arnaud Carre, MIT),
 * tick for tick its output. All of it in the overlay .ov_ay, but for the mix table. It uses core 0's hardware divider unsaved (ay.inc).
 */
#include <string.h>
#include "ay.h"
#include "../vgm/ay.inc"

ayf_t af;
uint8_t ay_beat;
static AY chip[2];
// A dump's and a module's time is in 1/12288 of a chip tick: a frame is clock * 1536 / Hz, a cycle of the ST's timer clock (2,457,600 Hz) clock / 1600, both
// whole for its 2 MHz. So a SID voice never slides against its tone. A timer's write is at the next whole tick: it is stored LATE
#define LATE	12287
#define NEVER	~0u
static struct {
	uint32_t step, unit, next, at[2], add[2], drum[2], dend[2], src[16], tick;		// at, add: the MFP's timers A and B; src: the columns' next tokens
	uint8_t left[16], dist[16], r[16], fx[2], fv[2], vol[2], ph[2], wait[2], pre[2];
} yf;

static int level[MU_V];							// the beeper's, the SCC's voices as they stand
static uint8_t lined[MU_V];						// ... and the points of mu.wave they have

static void timer(int t, int pre, int count)	// a new count tells at the next expiry; one that stood begins with the count written then (0 is 256)
{
	static const uint8_t div[8] = {0, 2, 5, 8, 25, 32, 50, 100};
	uint32_t s = div[pre] * 2 * yf.unit, w = yf.next + LATE, q, l;
	if (!pre) {
		yf.at[t] = NEVER, yf.wait[t] = count;
		return;
	}
	yf.add[t] = s * (count ? count : 256);
	if (yf.at[t] == NEVER)
		yf.at[t] = w + s * (yf.wait[t] ? yf.wait[t] : 256);
	else if (pre != yf.pre[t])					// the count left goes on at the new pace
		q = div[yf.pre[t]], l = yf.at[t] - w, s = udiv(l, q), yf.at[t] = w + s * div[pre] + udiv((l - s * q) * div[pre] + q - 1, q);
	yf.pre[t] = pre;
}
static uint32_t effect(int t, int code, int pre, int count)		// a frame's effect in slot t. Returns the registers it keeps
{
	uint32_t c = yf.r[code] & 0xF0, v, l;
	if (af.five)
		c = c & 0x30 ? (c & 0x30) | t << 6 : 0;	// YM5: slot 0 is the SID voice, slot 1 the drum
	if (c & 0x30) {
		v = (c >> 4 & 3) - 1, l = yf.r[8 + v], c >>= 6;
		if (c != 2 && (c != 1 || (l & 31) < af.drums)) {	// (2, the "sinus SID": no player has it, no rule is published)
			yf.fx[t] = c + 1, yf.fv[t] = v, yf.vol[t] = l & 15;
			if (c == 1)
				yf.drum[t] = af.dr[l & 31], yf.dend[t] = yf.drum[t] + af.dl[l & 31];
			timer(t, yf.r[pre] >> 5, yf.r[count]);
		}
	} else if (yf.fx[t] != 2)					// (a drum ends by itself)
		yf.fx[t] = 0, timer(t, 0, 0);
	return yf.fx[t] ? 256 << yf.fv[t] : 0;
}
static uint32_t dump(void)						// a dump's next frame into yf.r. Returns the registers not to write
{
	uint32_t p = yf.tick & 255, keep = 0, at = af.base + yf.tick * af.inc, c, t;
	if (yf.tick++ == af.frames) {
		mu.end = 1, yf.tick--, yf.at[0] = yf.at[1] = NEVER, yf.r[8] = yf.r[9] = yf.r[10] = 0;
		return 0xF8FF;
	}
	for (c = 0; c < af.cols; c++)
		if (af.inc)
			yf.r[c] = *mu_at(at), at += af.by;
		else {
			uint8_t *ring = af.pk - 4096 + c * 256;		// (ym.c's KEPT)
			if (!yf.left[c])
				t = af.pk[yf.src[c]++], yf.left[c] = t & 128 ? t - 125 : t + 1, yf.dist[c] = t & 128 ? af.pk[yf.src[c]++] : 0;
			yf.left[c]--, yf.r[c] = ring[p] = yf.dist[c] ? ring[(p - yf.dist[c]) & 255] : af.pk[yf.src[c]++];
		}
	if (af.cols == 16)
		keep = effect(0, 1, 6, 14) | effect(1, 3, 8, 15);
	for (t = 0; t < 2; t++)
		if (yf.fx[t] == 2)
			yf.r[7] |= 9 << yf.fv[t];			// a drum's voice has no tone and no noise
	if (!(yf.r[11] | yf.r[12]))
		yf.r[11] = yf.r[12] = 255;				// (some files set the envelope's period a frame late)
	return keep;
}
static void frame(int t)
{
	uint32_t keep = 0;
	int c, r, k;
	for (c = 0; c < af.chips; c++) {
		if (af.kind == K_DUMP)
			keep = dump();
		else {
			k = pt3_frame(c, yf.r);
			if (!c)
				ay_beat = MU_BEATS | (k & 1), mu.end |= k >> 1;
		}
		ay_to(chip + c, t);
		for (r = 0; r < 13 + (yf.r[13] != 255); r++) {	// a tone's high byte first where it isn't 0: no period under 2 on the way, which would restart the tone
			k = r < 6 && yf.r[r | 1] & 15 ? r ^ 1 : r;
			if (!(keep >> k & 1))
				ay_w(chip + c, k, yf.r[k]);
		}
	}
}
static void expire(int i, int t)				// a timer's work
{
	uint32_t v = 8 + yf.fv[i], k;
	yf.at[i] += yf.add[i], ay_to(chip, t);
	if (yf.fx[i] == 1)
		ay_w(chip, v, ++yf.ph[i] & 1 ? yf.vol[i] : 0);
	else if (yf.fx[i] == 4)
		ay_w(chip, 13, yf.vol[i]);
	else if ((k = yf.drum[i]++) < yf.dend[i])
		ay_w(chip, v, k & 1 ? af.pk[k >> 1] & 15 : af.pk[k >> 1] >> 4);
	else
		yf.fx[i] = 0, timer(i, 0, 0);
}

void ay_song(int k)
{
	memset(&yf, 0, sizeof yf), memcpy(yf.src, af.col, sizeof yf.src), yf.at[0] = yf.at[1] = NEVER;
	if (af.kind == K_Z80)
		z80_song(k);							// (the CPC's clock is known only here)
	else
		yf.step = (uint64_t)af.clk * 1536 / af.rate, yf.unit = af.clk / 1600;
	if (af.kind == K_PT3)
		pt3_song();
	snd_open(af.clk), ay_init(chip, af.clk, 0), ay_init(chip + 1, af.clk, 3), ay_beat = 0, memset(level, 0, sizeof level), memset(lined, 0, sizeof lined);
}

uint32_t ay_reg(int r) { return chip[0].r[r]; }
void ay_port(int t, int r, int v) { ay_to(chip, t >> T_TICK), ay_w(chip, r, v); }
void ay_level(int t, int v, int l)
{
	uint32_t k = T_TICK, p = snd.at + (t >> k) * snd.spt + ((t & ((1 << k) - 1)) * snd.spt >> k);
	if (l != level[v]) {
		put(p, l - level[v]);
		for (p >>= 23; lined[v] < p; lined[v]++)
			mu.wave[v][lined[v]] = level[v];
		level[v] = l;
	}
}

void ay_play(int32_t *out, int n)
{
	int e = snd_end(n), c;
	uint32_t end = e * 12288, t;
	if (af.kind == K_Z80) {
		c = af.cpc, z80_field(e);
		if (c != af.cpc)						// the first word to a CPC's port: from the start again with its clocks
			ay_song(mu.song), e = snd_end(n), z80_field(e);
		for (c = 3; c < mu.voices; lined[c++] = 0)
			memset(mu.wave[c] + lined[c], level[c], n / 2 - lined[c]);
	} else {
		ay_beat &= MU_BEATS;
		for (;;) {
			c = yf.at[0] > yf.at[1], t = yf.at[c];
			if (yf.next + LATE < t)
				t = yf.next, c = 2;
			if (t >= end)
				break;
			t = (t >> 12) * 43691 >> 17;		// (t / 12288)
			if (c == 2)
				frame(t), yf.next += yf.step;
			else
				expire(c, t);
		}
		yf.next -= end;
		for (c = 0; c < 2; c++)
			if (yf.at[c] != NEVER)
				yf.at[c] -= end;
		mu.beat = ay_beat;
	}
	for (c = 0; c < (af.kind == K_Z80 ? 1 : af.chips); c++)
		ay_end(chip + c, e);
	snd_out(out, n, e);
}
