/* The mixer: libxmp's voices (mixer.c's rules for loops, queued samples and ends, its time constants), the sound by runs. A run is the
 * outputs whose samples lie in one piece: in flash up to the sector's end, or in a small buffer a packed sample was unpacked to. One loop
 * (trk_loop.S) then plays it: 14 to 25 cycles an output, a miss of 112 for each new word of flash. Each kind as its own machine did: the Amiga's formats
 * hold a sample until the next (the steps' images are part of its sound: a line took 1.6 dB of treble from the median tune, 10 from the worst; against an Amiga's
 * output -32 dB, the line -21), the PC's a line between two. 8 bits: a 16-bit sample's high byte. */
#pragma GCC optimize("O2")
#include "common.h"
#include "player.h"
#include "mixer.h"
#include "period.h"
#include "virtual.h"

#define CHUNK 256
static int8_t chunk[CHUNK + 1];	/* (one at a time; the stack would do) */

/* --- packed samples. A restart point a CK samples, and one for each loop's start: a jump never unpacks more than CK */
#define CK_D 256
#define CK_P 2048
struct ckp { uint32 bit, next; short s, s2; int w; };

/* n samples of an IT 2.14/2.15 one from d->at on (itsex.c), their high bytes to o. A value of w bits: one in span from lo up is a new width, any
 * other the next difference. lo, span and sh = 32 - w change with the width only; a copy each for 8 and 16 bits, 2.14 and 2.15. acc holds the
 * stream's next have bits, p the byte after them, pe the end of its sector, or of the file: past that (a file cut short) the last value is held */
#define MORE(bits) while (have < (bits)) { \
		if (p == pe) { if (++page >= pages) goto held; p = mu_at(page << 9), pe = p + (page == pages - 1 ? (mu.size - 1 & 511) + 1 : 512); } \
		acc |= (uint32)*p++ << have, have += 8; \
	}
static inline __attribute__((always_inline)) void it(struct trk_dec *d, int8_t *o, int n, const int w16, const int two)
{
	const int top = w16 ? 17 : 9;
	const uint32 pages = (mu.size + 511) >> 9;
	int w = d->w, s = d->s, s2 = d->s2, have = 0, k = d->bit & 7;
	uint32 acc = 0, v, lo, span, sh, page = d->bit >> 12;
	const uint8_t *p, *pe;
	if (d->bit >> 3 >= mu.size) goto held;
	p = mu_at(d->bit >> 3), pe = p + MIN(512 - (d->bit >> 3 & 511), mu.size - (d->bit >> 3));
	if (k) acc = *p++ >> k, have = 8 - k;
	for (;;) {
		if (w > top) goto held;			/* (a broken file) */
		sh = 32 - w;
		if (w < 7) lo = 1u << (w - 1), span = 1;
		else if (w < top) lo = (1u << (w - 1)) - (w16 ? 8 : 4), span = w16 ? 16 : 8;
		else lo = 1u << (top - 1), span = lo;
		for (; n; n--) {
			MORE(w)
			v = acc << sh >> sh, acc >>= w, have -= w;
			if (v - lo < span) break;
			s += (int32)(v << sh) >> sh;
			if (two) s2 += s;
			*o++ = (two ? s2 : s) >> (w16 ? 8 : 0);
		}
		if (!n) break;
		if (w < 7) {
			MORE(4)
			v = acc & (w16 ? 15 : 7), acc >>= w16 ? 4 : 3, have -= w16 ? 4 : 3;
			k = v + 1;
		} else if (w < top) k = v - lo + 1;
		else { w = (v + 1) & 0xff; continue; }
		w = k < w ? k : k + 1;
	}
	/* p's place in the file: its sector's start is where mu_at has it */
	d->s = s, d->s2 = s2, d->w = w, d->bit = (((page << 9) + (p - mu_at(page << 9))) << 3) - have;
	return;
held:	memset(o, (two ? s2 : s) >> (w16 ? 8 : 0), n), d->w = top + 1;
}
static RAMFUNC void it8(struct trk_dec *d, int8_t *o, int n) { it(d, o, n, 0, 0); }
static RAMFUNC void it8b(struct trk_dec *d, int8_t *o, int n) { it(d, o, n, 0, 1); }
static RAMFUNC void it16(struct trk_dec *d, int8_t *o, int n) { it(d, o, n, 1, 0); }
static RAMFUNC void it16b(struct trk_dec *d, int8_t *o, int n) { it(d, o, n, 1, 1); }
RAMFUNC void trk_it(struct trk_dec *d, int kind, int8_t *o, int n)
{
	const int w16 = kind & TRK_16, blk = w16 ? 0x4000 : 0x8000;
	while (n) {
		int k = blk - (d->at & (blk - 1));			/* up to the block's end; a block starts anew */
		if (k == blk) d->bit = (d->next + 2) << 3, d->next += 2 + (trk_byte(d->next) | trk_byte(d->next + 1) << 8), d->w = w16 ? 17 : 9, d->s = d->s2 = 0;
		if (k > n) k = n;
		if (!o && k > CHUNK) k = CHUNK;
		int8_t *to = o ? o : chunk;
		if (w16) { if (kind & TRK_215) it16b(d, to, k); else it16(d, to, k); }		/* (by name: tests/stack_room.sh) */
		else if (kind & TRK_215) it8b(d, to, k); else it8(d, to, k);
		if (kind & TRK_UNS && o) for (int i = k; i--;) o[i] ^= 0x80;
		if (o) o += k;
		n -= k, d->at += k;
	}
}
/* XM's: s = the sum of what is before d->at. On (o, or 0 to skip), or back from d->at down, o from its end */
static int adpcm(const struct xmp_sample *x, int i)	/* ModPlug's: 16 steps, then a nibble a sample */
{
	return (int8)trk_byte(x->data - 16 + (trk_byte(x->data + (i >> 1)) >> (i & 1) * 4 & 15));
}
RAMFUNC void trk_xm(struct trk_dec *d, const struct xmp_sample *x, int8_t *o, int n)
{
	int s = d->s, w = x->kind & TRK_16;
	uint32 pos = x->data + ((uint32)d->at << w);
	if (x->kind & TRK_ADPCM) { for (; n--; d->at++) { s += adpcm(x, d->at); if (o) *o++ = s; } d->s = s; return; }
	d->at += n;
	while (n) {
		const uint8_t *p = mu_at(pos);
		int k = (512 - (pos & 511)) >> w;
		if (w && !k) { s += trk_byte(pos) | trk_byte(pos + 1) << 8, pos += 2, n--; if (o) *o++ = s >> 8; continue; }	/* (over the sectors' edge) */
		if (k > n) k = n;
		n -= k, pos += k << w;
		if (w) {
			if (o) for (; k--; p += 2) s += p[0] | p[1] << 8, *o++ = s >> 8;
			else for (; k--; p += 2) s += p[0] | p[1] << 8;
		} else {
			if (o) for (; k--;) s += *p++, *o++ = s;
			else for (; k--;) s += *p++;
		}
	}
	d->s = s;
}
static RAMFUNC void xm_back(struct trk_dec *d, const struct xmp_sample *x, int8_t *o, int n)
{
	int s = d->s, w = x->kind & TRK_16;
	uint32 pos = x->data + ((uint32)d->at << w);
	if (o) o += n;
	if (x->kind & TRK_ADPCM) { for (; n--;) { if (o) *--o = s; s -= adpcm(x, --d->at); } d->s = s; return; }
	d->at -= n;
	while (n) {
		int k = (((pos - 1) & 511) + 1) >> w;
		const uint8_t *p = mu_at(pos - 1) + 1;
		if (w && !k) { if (o) *--o = s >> 8; pos -= 2, n--, s -= trk_byte(pos) | trk_byte(pos + 1) << 8; continue; }
		if (k > n) k = n;
		n -= k, pos -= k << w;
		if (w) for (; k--;) { if (o) *--o = s >> 8; p -= 2, s -= p[0] | p[1] << 8; }
		else for (; k--;) { if (o) *--o = s; s -= *--p; }
	}
	d->s = s;
}
int trk_npoints(const struct xmp_sample *x) { return x->kind & TRK_PACK ? (x->len + CK_P - 1) / CK_P : (x->len + CK_D - 1) / CK_D; }

/* at the open: a sample's restart points, by unpacking it once */
void trk_points(struct module_data *m, int smp)
{
	struct xmp_sample *x = &m->mod.xxs[smp];
	int pack = x->kind & TRK_PACK, ck = pack ? CK_P : CK_D, i, l[2] = { x->lps, m->xtra[smp].sus };
	struct trk_dec d = { 0 };
	if (!x->data || !(x->kind & (TRK_PACK | TRK_DELTA))) return;
	x->ck = calloc(trk_npoints(x) + 2, pack ? sizeof(struct ckp) : 2);
	d.next = x->data, d.w = x->kind & TRK_16 ? 17 : 9;
	for (i = 0; d.at < x->len; ) {
		int at = d.at, to = MIN(x->len, (at / ck + 1) * ck), j;
		for (j = 0; j < 2; j++) if (l[j] > at && l[j] < to) to = l[j];		/* stop at the loops' starts too */
		for (j = 0; j < 3; j++) {
			i = j == 2 ? at % ck ? -1 : at / ck : l[j] == at ? trk_npoints(x) + j : -1;
			if (i < 0) continue;
			if (pack) ((struct ckp *)x->ck)[i] = (struct ckp){ d.bit, d.next, d.s, d.s2, d.w };
			else ((short *)x->ck)[i] = d.s;
		}
		if (pack) trk_it(&d, x->kind, 0, to - at); else trk_xm(&d, x, 0, to - at);
	}
}
/* d to sample at */
static RAMFUNC void go(struct module_data *m, struct trk_dec *d, const struct xmp_sample *x, int smp, int at)
{
	int pack = x->kind & TRK_PACK, ck = pack ? CK_P : CK_D, i = at / ck, from = i * ck, j;
	int l[2] = { x->lps, m->xtra[smp].sus };
	if (at == d->at && d->w) return;
	for (j = 0; j < 2; j++) if (l[j] <= at && l[j] >= from) i = trk_npoints(x) + j, from = l[j];
	if (!(d->w && d->at <= at && d->at >= from)) {		/* (nearer from where it is: go on) */
		d->at = from, d->w = 1;
		if (pack) { const struct ckp *c = (struct ckp *)x->ck + i; d->bit = c->bit, d->next = c->next, d->s = c->s, d->s2 = c->s2, d->w = c->w; }
		else d->s = ((short *)x->ck)[i];
	}
	if (at > d->at) { if (pack) trk_it(d, x->kind, 0, at - d->at); else trk_xm(d, x, 0, at - d->at); }
}

/* how many steps (16.16) until p reaches room samples: rounded up, 1 at least */
#define STEPS(room, frac, step) ((((uint32)(room) << 16) - (frac) + (step) - 1) / (uint32)(step))

static int sus_loop(const struct mixer_voice *v, const struct xmp_sample *x) { return x->flg & XMP_SAMPLE_SLOOP && ~v->flags & VOICE_RELEASE; }
static int any_loop(const struct mixer_voice *v, const struct xmp_sample *x) { return x->flg & XMP_SAMPLE_LOOP || sus_loop(v, x); }

/* n outputs of v from its place, none past the sample's ends; the place stays (the caller moves it) */
static RAMFUNC void run(struct module_data *m, struct mixer_voice *v, int32_t *o, int n, int vol)
{
	const struct xmp_sample *x = &m->mod.xxs[v->smp];
	const int ram = x->kind & TRK_RAMMED, w = ram ? 0 : x->kind & TRK_16, st = v->step, back = v->flags & VOICE_REVERSE, step = back ? -st : st, end = v->end - 1;
	const int kind = ram ? 0 : w | (x->kind & TRK_UNS);
	const uint32 hold = m->mod.xxp->fmt <= TRKP_MED4 && !kind && !back && st < 65536 ? 0xffffffffu / st : 0;
	int pos = v->pos, frac = v->frac, k, t;
	if (back && --frac < 0) frac = 0xffff, pos--;		/* backwards the mirror of forwards: the sample below, from (start, end] */
	if (!(x->kind & (TRK_DELTA | TRK_PACK))) {
		const uint32 at = x->data + (w && !(x->kind & TRK_BE));
		for (; n > 0; n -= k, o += k) {
			uint32 fp = at + ((uint32)pos << w), in = ram ? pos : (int)(fp & 511) >> w;	/* the sample's number in the sector */
			int last = ram ? end : pos + ((511 - (fp & 511)) >> w);				/* the piece's last sample: it has no next one here */
			const uint8_t *b = ram ? x->ck : mu_at(fp) - (in << w);
			uint8_t two[4];
			if (last > end) last = end;
			if (pos >= last) {				/* between two pieces, or a loop's end and its start */
				int next = pos < end ? pos + 1 : v->flags & VOICE_BIDIR || !any_loop(v, x) ? pos : v->start;
				two[0] = b[in << w], two[1 << w] = ram ? b[next] : trk_byte(at + ((uint32)next << w)), b = two, in = 0, last = pos + 1;
			}
			if (back) k = (t = (st >> 8) * n + 512) >> 8 < (int)in ? n : (int)(((in << 16) + frac) / (uint32)st + 1);
			else k = (t = (st >> 8) * n + 512) >> 8 < last - pos ? n : (int)STEPS(last - pos, frac, st);
			if (k > n) k = n;
			if (hold) trk_steps(b, (in << 16) + frac, st, vol, o, k, hold); else trk_loop(b, (in << 16) + frac, step, vol, o, k, kind);
			t = frac + step * k, pos += t >> 16, frac = t & 0xffff;
		}
		return;
	}
	for (; n > 0; n -= k, o += k) {				/* unpack what the next outputs span and one more, then the same loop */
		int lo, c, have;
		k = (st >> 8) * n + 512 >> 8 < CHUNK - 2 ? n : (int)((CHUNK - 3 << 16) / (uint32)st);
		if (!k) k = 1;
		if (k > n) k = n;
		t = step * (k - 1) + frac;
		if (!back) {			/* the last two before d->at are kept: a step under 1 needs them again */
			lo = pos, c = MIN((t >> 16) + 2, end + 1 - lo), have = v->d.w && v->d.kept ? v->d.at - pos : 0;
			if (have == 1) chunk[0] = v->d.last[1];
			else if (have == 2) chunk[0] = v->d.last[0], chunk[1] = v->d.last[1];
			else go(m, &v->d, x, v->smp, lo), have = 0;
			if (x->kind & TRK_PACK) trk_it(&v->d, x->kind, chunk + have, c - have); else trk_xm(&v->d, x, chunk + have, c - have);
			if (c > 1) v->d.last[0] = chunk[c - 2];
			v->d.last[1] = chunk[c - 1], v->d.kept = 1;
		} else {
			lo = MAX(pos + (t >> 16), 0), c = MIN(pos + 2, end + 1) - lo, v->d.kept = 0;
			if (x->kind & TRK_PACK) go(m, &v->d, x, v->smp, lo), trk_it(&v->d, x->kind, chunk, c);
			else {
				if (v->d.w && v->d.at > lo + c && v->d.at <= lo + c + CK_D) xm_back(&v->d, x, 0, v->d.at - lo - c);
				else go(m, &v->d, x, v->smp, lo + c);
				xm_back(&v->d, x, chunk, c);
			}
		}
		chunk[c] = chunk[c - 1];		/* (at the sample's end: held) */
		trk_loop((uint8_t *)chunk, ((uint32)(pos - lo) << 16) + frac, step, vol, o, k, x->kind & TRK_PACK ? 0 : x->kind & TRK_UNS);
		t = frac + step * k, pos += t >> 16, frac = t & 0xffff;
	}
}

/* IT's resonant filter over a voice's own outputs. Its three factors add up to 1, so y = a0 x + b0 y1 + b1 y2 is y1 + a0 (x - y1) + b1 (y2 - y1):
 * two products, 13-bit factors (a0 up to 4.4, a peak near half the rate: DSP_EFFECT_FILTER_A0), y in 16 bits, twice the sample's scale */
static RAMFUNC void filtered(struct module_data *m, struct mixer_voice *v, int32_t *o, int n)
{
	static int32_t t[VID_LINES];
	int a0 = v->a0, b1 = v->b1, y1 = v->y1, y2 = v->y2, vol = v->mv, i;
	memset(t, 0, n * 4);
	run(m, v, t, n, 128);
	for (i = 0; i < n; i++) {
		int y = y1 + ((a0 * (t[i] - y1) + b1 * (y2 - y1) + 4096) >> 13);
		if (y > 32767) y = 32767; else if (y < -32768) y = -32768;
		y2 = y1, y1 = y, o[i] += (y >> 1) * vol >> 6;
	}
	v->y1 = y1, v->y2 = y2;
}

/* --- libxmp's loops and ends */
static void ends(struct module_data *m, struct mixer_voice *v)
{
	struct xmp_sample *x = &m->mod.xxs[v->smp];
	v->flags &= ~VOICE_BIDIR;
	if (sus_loop(v, x)) {
		v->start = m->xtra[v->smp].sus, v->end = m->xtra[v->smp].sue;
		if (x->flg & XMP_SAMPLE_SLOOP_BIDIR) v->flags |= VOICE_BIDIR;
	} else if (x->flg & XMP_SAMPLE_LOOP) {
		v->start = x->lps, v->end = x->lpe;
		if (x->flg & XMP_SAMPLE_LOOP_FULL && ~v->flags & SAMPLE_LOOP) v->end = x->len;
		else if (x->flg & XMP_SAMPLE_LOOP_BIDIR) v->flags |= VOICE_BIDIR;
	} else v->start = 0, v->end = x->len;
}
static void wrap(struct context_data *ctx, struct mixer_voice *v)
{
	struct module_data *m = &ctx->m;
	int changed = ~v->flags & SAMPLE_LOOP;
	v->flags |= SAMPLE_LOOP;
	if (changed) ends(m, v);
	if (~v->flags & VOICE_BIDIR) v->pos += v->flags & VOICE_REVERSE ? v->end - v->start : v->start - v->end;
	else {
		int e = (v->flags ^= VOICE_REVERSE) & VOICE_REVERSE ? v->end * 2 - ctx->s.bidir_adjust : v->start * 2;
		v->pos = e - v->pos;
		if (v->frac) v->pos--, v->frac = 0x10000 - v->frac;
	}
	if (v->pos > m->mod.xxs[v->smp].len + 1) v->pos = m->mod.xxs[v->smp].len + 1;
}
static void sample_end(struct context_data *ctx, struct mixer_voice *v, int end)
{
	struct module_data *m = &ctx->m;
	struct channel_data *xc = &ctx->p.xc_data[v->chn];
	if (!end) { xc->note_flags &= ~NOTE_SAMPLE_END; return; }
	xc->note_flags |= NOTE_SAMPLE_END, v->flags &= ~(VOICE_ACTIVE | VOICE_RUNS);
	if (HAS_QUIRK(QUIRK_RSTCHN)) libxmp_virt_resetvoice(ctx, v - ctx->p.virt.voice_array, 0);
}
static void hotswap(struct context_data *ctx, struct mixer_voice *v)
{
	int vol = v->vol, pan = v->pan;
	libxmp_mixer_setpatch(ctx, v - ctx->p.virt.voice_array, v->queued, 0);
	v->flags |= SAMPLE_LOOP, v->vol = vol, v->pan = pan;
}

int libxmp_mixer_get_ticksize(int freq, double time_factor, double rrate, int bpm)
{
	float t = bpm > 0 ? freq * time_factor * rrate / bpm / 1000 : 8;	/* outputs a tick, as 16.16: trk_play carries what a tick leaves over */
	return (t < 8 ? 8 : t > 32767 ? 32767 : t) * 65536;
}
/* a tick's start: each voice's step and volume; trk_mix plays it in pieces */
void libxmp_mixer_softmixer(struct context_data *ctx)
{
	struct player_data *p = &ctx->p;
	struct module_data *m = &ctx->m;
	const float rate = C4_PERIOD / ctx->s.freq;
	ctx->s.bidir_adjust = m->read_event_type == READ_EVENT_IT;
	ctx->s.ticksize = libxmp_mixer_get_ticksize(ctx->s.freq, m->time_factor * p->time_factor_relative, m->rrate, p->bpm);
	for (int i = 0; i < p->virt.maxvoc; i++) {
		struct mixer_voice *v = &p->virt.voice_array[i];
		float st;
		v->flags &= ~(ANTICLICK | VOICE_RUNS);
		if (v->chn < 0) continue;
		if (v->period < 1) { libxmp_virt_resetvoice(ctx, i, 1); continue; }
		if (v->pos < 0) v->pos = v->frac = 0;
		v->pos0 = v->pos;
		if (v->flags & SAMPLE_PAUSED) {
			if (~v->flags & SAMPLE_QUEUED || v->queued < 0) { v->flags &= ~SAMPLE_QUEUED; continue; }
			hotswap(ctx, v), ends(m, v), v->pos = v->start, v->frac = 0;
		} else ends(m, v);
		v->mv = m->mvolbase > 0 && m->mvol != m->mvolbase ? v->vol * m->mvol / m->mvolbase : v->vol;
		st = rate * m->xtra[v->smp].c5spd / v->period * 65536.0f;
		if (st < 33 || st >= 104 * 65536.0f) continue;
		v->step = st, v->flags |= VOICE_RUNS;
	}
}
static RAMFUNC void voice(struct context_data *ctx, struct mixer_voice *v, int32_t *o, int n)
{
	struct module_data *m = &ctx->m;
	struct xmp_sample *x = &m->mod.xxs[v->smp];
	int guard = n;
	while (n > 0) {
		int back = v->flags & VOICE_REVERSE, dist = back ? v->pos - v->start : v->end - v->pos, k = 0, t;
		if (dist > 0 || (back && !dist && v->frac)) {
			k = n;
			if ((v->step >> 8) * n + 512 >> 8 >= dist)
				k = dist > 32767 ? n : back ? (int)((((uint32)dist << 16) + v->frac + v->step - 1) / (uint32)v->step) : (int)STEPS(dist, v->frac, v->step);
			if (k > n) k = n;
			if (v->mv && x->data) {
				if (m->quirk & QUIRK_FILTER && !(v->cutoff >= 0xfe && !v->resonance)) filtered(m, v, o, k);
				else run(m, v, o, k, v->mv);
			}
			t = v->frac + (back ? -v->step * k : v->step * k), v->pos += t >> 16, v->frac = t & 0xffff;	/* (312 steps of 104 fit) */
		} else if (--guard <= 0) break;
		o += k, n -= k;
		if ((!any_loop(v, x) || ctx->p.xc_data[v->chn].split) && ~v->flags & SAMPLE_QUEUED) {
			if (n > 0) sample_end(ctx, v, 1);
			break;
		}
		if (n > 0 || (~v->flags & VOICE_REVERSE ? v->pos >= v->end : v->pos < v->start || (v->pos == v->start && !v->frac))) {
			if (v->flags & SAMPLE_QUEUED) {		/* Protracker's change of sample at the loop's end */
				if (v->queued < 0 || (!any_loop(v, x) && ~m->mod.xxs[v->queued].flg & XMP_SAMPLE_LOOP)) {
					v->flags &= ~SAMPLE_QUEUED, v->flags |= SAMPLE_PAUSED, sample_end(ctx, v, 1);
					return;
				}
				hotswap(ctx, v), v->flags |= VOICE_RUNS, ends(m, v), v->pos = v->start, v->frac = 0, x = &m->mod.xxs[v->smp];
				continue;
			}
			wrap(ctx, v);
		}
	}
}
/* Twice the rate, then one half-band filter of 15 taps (every second one 0), and the 1/16 at which four full voices, an Amiga, are full scale. What lies over the
 * Atari's 7,850 Hz folds back as false tones: at one point an output 23 dB under the tune (the median of 26; an AHX 9 to 26), so 28 to 40, twice as fine as the 61
 * levels' own rounding; four times the rate gives 1 dB more */
int32_t trk_two[TRK_PAST + 2 * VID_LINES];
RAMFUNC void trk_half(int32_t *out, int n)
{
	const int32_t *x = trk_two;
	for (; n--; x += 2)
		*out++ = ((x[7] >> 4) * 256 + ((x[6] + x[8]) >> 4) * 160 - ((x[4] + x[10]) >> 4) * 43 + ((x[2] + x[12]) >> 4) * 16 - ((x[0] + x[14]) >> 4) * 5) >> 9;
	memmove(trk_two, x, TRK_PAST * 4);
}
/* a voice alone for the pictures: the mix now less the mix before it (was), every fourth of twice the outputs, at its 1/1024: a full voice fills the 8 bits. For
 * the first MU_V voices, called after each. at: o's place in the field */
int32_t trk_was[MU_POINTS];
RAMFUNC void trk_wave(int v, const int32_t *o, int at, int n)
{
	int8_t *w = mu.wave[v] + ((at + 3) >> 2);
	int32_t *was = trk_was;
	for (int i = -at & 3; i < n; i += 4) {
		int d = o[i], y = (d - *was) >> 10;
		*was++ = d;
		if (y != (int8_t)y) y = y >> 31 ^ 127;		/* (a filter's peak, a mix volume over 1) */
		*w++ = y;
	}
}
/* n of the field's doubled outputs from at on, VID_LINES at most: the first channels' own voices one by one, then the others (IT's notes dying away too: their chn is past the tune's) */
RAMFUNC void trk_mix(struct context_data *ctx, int32_t *o, int at, int n)
{
	memset(trk_was, 0, sizeof trk_was), o += at;
	for (int rest = 0; rest < 2; rest++) {
		struct mixer_voice *v = ctx->p.virt.voice_array;
		for (int i = ctx->p.virt.maxvoc; i--; v++) if (v->flags & VOICE_RUNS && (v->chn >= MU_V) == rest) {
			int c = v->chn;			/* (a sample's end may free the voice) */
			voice(ctx, v, o, n);
			if (!rest) trk_wave(c, o, at, n);
		}
	}
}

/* --- the calls of virtual.c and player.c */
#define V struct module_data *m = &ctx->m; struct mixer_voice *v = &ctx->p.virt.voice_array[voc]; (void)m
void libxmp_mixer_voicepos(struct context_data *ctx, int voc, double pos, int ac)
{
	V;
	struct xmp_sample *x;
	if (v->flags & SAMPLE_QUEUED) {
		v->flags &= ~SAMPLE_QUEUED;
		if (v->queued < 0) v->flags |= SAMPLE_PAUSED;
		else if (v->smp != v->queued) hotswap(ctx, v);
		v->flags |= SAMPLE_LOOP;
	}
	x = &m->mod.xxs[v->smp];
	v->pos = pos, v->frac = (pos - v->pos) * 65536.0f;
	ends(m, v);
	if (v->pos >= v->end) {
		v->pos = v->end, v->frac = 0;
		if (~v->flags & VOICE_REVERSE && any_loop(v, x)) wrap(ctx, v);
	} else if (v->flags & VOICE_REVERSE && !v->pos && v->frac < 6554) v->pos = v->end, v->frac = 0;
}
double libxmp_mixer_getvoicepos(struct context_data *ctx, int voc) { V; return v->pos + v->frac / 65536.0f; }
void libxmp_mixer_setpatch(struct context_data *ctx, int voc, int smp, int ac)
{
	V;
	v->smp = smp, v->vol = v->pan = 0, v->d.w = 0;
	v->flags = (v->flags & ~(SAMPLE_LOOP | SAMPLE_QUEUED | SAMPLE_PAUSED | VOICE_REVERSE | VOICE_BIDIR)) | VOICE_ACTIVE;
	sample_end(ctx, v, 0);
	libxmp_mixer_voicepos(ctx, voc, 0, ac);
}
void libxmp_mixer_queuepatch(struct context_data *ctx, int voc, int smp) { V; if (smp != v->smp || v->flags & SAMPLE_PAUSED) v->queued = smp, v->flags |= SAMPLE_QUEUED; }
void libxmp_mixer_setnote(struct context_data *ctx, int voc, int note) { V; v->note = MIN(note, 149), v->period = libxmp_note_to_period_mix(v->note, 0); }
void libxmp_mixer_setperiod(struct context_data *ctx, int voc, double period) { V; v->period = period; }
void libxmp_mixer_setvol(struct context_data *ctx, int voc, int vol) { V; v->vol = vol; }
void libxmp_mixer_release(struct context_data *ctx, int voc, int rel)
{
	V;
	if (!rel) { v->flags &= ~VOICE_RELEASE; return; }
	if (~v->flags & VOICE_RELEASE && sus_loop(v, &m->mod.xxs[v->smp]) && ~m->mod.xxs[v->smp].flg & XMP_SAMPLE_LOOP_BIDIR) v->flags &= ~VOICE_REVERSE;
	v->flags |= VOICE_RELEASE;
}
void libxmp_mixer_reverse(struct context_data *ctx, int voc, int rev) { V; if (v->flags & VOICE_ACTIVE) v->flags = rev ? v->flags | VOICE_REVERSE : v->flags & ~VOICE_REVERSE; }
void libxmp_mixer_seteffect(struct context_data *ctx, int voc, int type, int val)
{
	V;
	switch (type) {
	case DSP_EFFECT_CUTOFF: v->cutoff = val; break;
	case DSP_EFFECT_RESONANCE: v->resonance = val; break;
	case DSP_EFFECT_FILTER_A0: v->a0 = MIN(val >> (FILTER_SHIFT - 13), 36000); break;
	case DSP_EFFECT_FILTER_B1: v->b1 = val >> (FILTER_SHIFT - 13); break;
	}
}
void libxmp_mixer_setpan(struct context_data *ctx, int voc, int pan) { V; v->pan = pan; }
int libxmp_mixer_numvoices(struct context_data *ctx, int num) { return num > ctx->s.numvoc || num < 0 ? ctx->s.numvoc : num; }
int libxmp_mixer_on(struct context_data *ctx, int rate, int format, int c4rate) { ctx->s.freq = rate, ctx->s.format = format, ctx->s.mix = DEFAULT_MIX, ctx->s.dsp = XMP_DSP_LOWPASS; return 0; }
void libxmp_mixer_off(struct context_data *ctx) {}
