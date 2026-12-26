/**
 * Register lists, VGM and VGZ (music.h's core vgm): the AY-3-8910 and YM2149 of the MSX, the CPC, the Spectrum, and of the Atari ST, whose tunes
 * tools/sndh2vgz converts on the PC; or the YM2612 (fm.c) and the SN76489 of the Mega Drive and the Master System, each alone or both. All of it, constants
 * too, in the overlay .ov_vgm, but for the AY's mix table; vgm_open.c reads the header. A packed list is inflated as it plays, into a window of 32K; the
 * window as it was where the list is played again from is kept. It uses core 0's hardware divider unsaved (ay.inc).
 */
#include <string.h>
#include "vgm.h"
#include "ay.inc"

vgm_t vgm;
uint8_t vgm_over;
static AY ay;
// Time, with the AY, is in 1/441 of a chip tick: a VGM's sample, 1/44100 s, is then clock / 800, whole for the ST's 2 MHz, so writes never slide against the
// tones nor change order with a tone's own edge: a SID voice, and a tone a timer starts again, are made of just that. A write is at the next whole tick.
// Else it is fm.c's, 1/32768 of an FM sample
static uint32_t now, unit, skip;		// skip: bytes of a block of samples (for other chips) still to pass over
static int dac;
static uint8_t dacn;		// mu.wave's points of the DAC's voice

//////////////////////////////////////////////////////////////// the stream: inflate, a symbol at a time as it is asked for
#define QUICK	9							// codes of so many bits by a table, the rarer ones bit by bit
typedef struct { uint16_t count[16], sym[288], quick[1 << QUICK]; } HUF;		// quick, by the next bits: symbol | its bits << 9; 0 longer, or none
typedef struct { uint32_t pos, w, r, bits, stored; uint8_t cnt, last, in; HUF l, d; } Z;			// w, r: bytes made and read; in: 1 a packed block, 2 a stored one
static Z z, z2;							// z2, win2: as they were at the loop's place
static union {
	uint8_t b[32768];
	struct { uint32_t at, file; } block[4096];	// a plain list's instead: the DAC's samples stay in the file; a block's place in all of them, and there
} win, win2;

static inline void need(int n)				// n bits, 15 at most, there
{
	for (; z.cnt < n; z.cnt += 8)			// (past the end a few zeros: the last code's bits)
		z.bits |= (uint32_t)(z.pos < mu.size ? *mu_at(z.pos) : 0) << z.cnt, vgm_over |= z.pos++ > mu.size + 8;
}
static uint32_t bits(int n)
{
	need(n);
	uint32_t v = z.bits & ((1u << n) - 1);
	z.bits >>= n, z.cnt -= n;
	return v;
}
static FAST int symbol(const HUF *h)		// -1: no such code
{
	need(15);
	uint32_t b = z.bits, q = h->quick[b & ((1 << QUICK) - 1)];
	if (q) {
		z.bits = b >> (q >> 9), z.cnt -= q >> 9;
		return q & 511;
	}
	int code = 0, first = 0, at = 0, c;
	for (int n = 1; n < 16; n++) {			// canonical codes
		code |= b & 1, b >>= 1, c = h->count[n];
		if (code - c < first) {
			z.bits = b, z.cnt -= n;
			return h->sym[at + code - first];
		}
		at += c, first = (first + c) << 1, code <<= 1;
	}
	return -1;
}
static void codes(HUF *h, const uint8_t *len, int n)
{
	uint16_t to[17];
	int i, k, code, r;
	memset(h->count, 0, sizeof h->count), memset(h->quick, 0, sizeof h->quick);
	for (i = 0; i < n; i++)
		h->count[len[i]]++;
	for (h->count[0] = to[1] = 0, i = 1; i < 16; i++)
		to[i + 1] = to[i] + h->count[i];
	for (i = 0; i < n; i++)
		if (len[i])
			h->sym[to[len[i]]++] = i;
	for (i = k = 1, code = 0, n = 0; i <= QUICK; i++, code <<= 1)		// the codes in their order, each turned over: a stream's first bit is a code's highest
		for (k = h->count[i]; k--; code++, n++) {
			for (r = 0, to[0] = 0; to[0] < i; to[0]++)
				r |= (code >> to[0] & 1) << (i - 1 - to[0]);
			for (; r < 1 << QUICK; r += 1 << i)
				h->quick[r] = h->sym[n] | i << 9;
		}
}
static FAST void block(void)
{
	static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
	static uint8_t len[320];				// (not on the stack: it runs in a field)
	int i, k, n, s, nl = 288, nd = 30;
	z.last = bits(1), z.in = bits(2);
	if (!z.in) {							// stored: from the next byte on, its length and that turned over
		bits(z.cnt & 7), z.in = 2, z.stored = bits(8), z.stored |= bits(8) << 8, bits(8), bits(8);
		return;
	}
	if (z.in == 1)							// fixed codes
		for (i = 0; i < 318; i++)
			len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : i < 288 ? 8 : 5;
	else if (z.in == 2) {
		nl = bits(5) + 257, nd = bits(5) + 1, n = bits(4) + 4;
		memset(len, 0, 19);
		for (i = 0; i < n; i++)
			len[order[i]] = bits(3);
		codes(&z.l, len, 19);
		for (i = 0; i < nl + nd; ) {
			s = symbol(&z.l), k = 1, n = s;
			if (s > 15)
				n = s == 16 && i ? len[i - 1] : 0, k = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7);
			while (k-- && i < nl + nd)
				len[i++] = n & 15;
		}
	} else {
		vgm_over = 1;
		return;
	}
	z.in = 1, codes(&z.d, len + nl, nd), codes(&z.l, len, nl);
}
static FAST void more(void)					// the next symbol's bytes into the window
{
	static const uint16_t dist[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
	static const uint8_t run[29] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 255};	// (less 3)
	uint32_t w = z.w, f;
	int s, n;
	while (!vgm_over) {
		if (!z.in) {
			if (z.last)
				break;
			block();
		}
		if (z.in == 2) {
			if (z.stored--) {
				win.b[z.w++ & 32767] = bits(8);
				return;
			}
			z.in = 0;
			continue;
		}
		s = symbol(&z.l);
		if (s == 256) {
			z.in = 0;
			continue;
		}
		if (s < 256) {
			win.b[z.w++ & 32767] = s;
			return;
		}
		s -= 257;
		if (s > 28)
			break;
		n = run[s] + 3 + (s > 7 && s < 28 ? bits((s >> 2) - 1) : 0);
		s = symbol(&z.d);
		if ((unsigned)s > 29)
			break;
		f = w - dist[s] - (s > 3 ? bits((s >> 1) - 1) : 0);
		z.w = w + n;
		do
			win.b[w++ & 32767] = win.b[f++ & 32767];
		while (--n);
		return;
	}
	vgm_over = 1;
}
uint32_t vgm_get(void)
{
	if (vgm.pack) {
		if (z.r == z.w)
			more();
		if (z.r < z.w)
			return win.b[z.r++ & 32767];
	} else if (z.pos < mu.size)
		return *mu_at(z.pos++);
	vgm_over = 1;
	return 0x66;
}
void vgm_seek(uint32_t to)
{
	if (to < z.r || vgm_over || !z.pos)			// (on from where it is, else from the start)
		memset(&z, 0, sizeof z), z.pos = vgm.pack, vgm_over = 0;
	if (vgm.pack)
		for (z.r = to; z.w < to && !vgm_over; )
			more();
	else
		z.pos = to;
}

//////////////////////////////////////////////////////////////// the player
static uint32_t get2(void) { uint32_t v = vgm_get(); return v | vgm_get() << 8; }
static uint32_t get4(void) { uint32_t v = get2(); return v | get2() << 16; }

// The Sega chips' field: its lines are summed up in the outputs themselves, FM_S x 14 bits x both sides over 128, and shifted down at its end. The PSG and the
// DAC: each up to a time, a line or its part at a time, by what they were high x how long
static fm_t *const fm = (fm_t *)(void *)snd.q;		// the AY's field isn't needed then
_Static_assert(sizeof *fm <= sizeof snd.q, "the FM lies in the AY's line");
static struct {
	uint32_t t, eol, sum, tick;		// done up to; where the line ends; its sum; 16 clocks
	int32_t left[4];				// to a voice's next step
	uint16_t per[3], lfsr, line;
	uint8_t vol[4], latch, noise, high, pan;
} psg;
static struct {
	uint32_t t, eol, next, per, from, len, left, pos;	// a stream's next sample, its period; the part of the samples it plays, what is left; where the list's own ($8n) are
	uint32_t blocks, all, lo, n, file;		// the blocks and their bytes; the block read last: its place, length and place in the file
	uint32_t foreign;				// the streams (mod 32) that are for other chips
	int v;
	uint16_t line;
	uint8_t again;
} pcm;

static void psg_w(uint32_t v)		// $80 | register << 4 | its low 4 bits; then a tone's high 6, or a volume or the noise once more
{
	if (v & 0x80)
		psg.latch = v >> 4 & 7;
	uint32_t c = psg.latch >> 1;
	if (psg.latch & 1)
		psg.vol[c] = v & 15;
	else if (c == 3)
		psg.noise = v & 7, psg.lfsr = 0x8000;
	else
		psg.per[c] = v & 0x80 ? (psg.per[c] & 0x3F0) | (v & 15) : (psg.per[c] & 15) | (v & 63) << 4;
}
// The rules are sms/sms_core.c's psg(): a tone of period 0 or 1 is high for good; the noise's step comes after two periods; by the third tone's
// 0 or 1 it is the fastest there is: hi-hats
static FAST void psg_to(uint32_t t)
{
	static const uint16_t level[16] = {2048, 1627, 1292, 1026, 815, 648, 514, 409, 325, 258, 205, 163, 129, 103, 82, 0};		// 2 dB a step
	while (psg.t < t) {
		uint32_t e = psg.eol < t ? psg.eol : t, len = e - psg.t;
		for (int c = 0; c < 4; c++) {
			if (psg.vol[c] == 15)				// (silent: it stands meanwhile)
				continue;
			uint32_t b = 1 << c, hi = 0, r, p = c < 3 ? psg.per[c] : (psg.noise & 3) < 3 ? 16u << (psg.noise & 3) : psg.per[2] ? psg.per[2] : 1;
			int n = len, x = psg.left[c];
			if (p < 2 && c < 3)
				hi = n;
			else {
				for (p *= psg.tick; x <= n; ) {
					n -= x;
					if (psg.high & b)
						hi += x;
					x = p;
					if (c < 3)
						psg.high ^= b;
					else
						r = psg.lfsr, psg.lfsr = r >> 1 | ((psg.noise & 4 ? r ^ r >> 3 : r) & 1) << 15, x = p * 2, psg.high = (psg.high & 7) | (psg.lfsr & 1) << 3;
				}
				if (psg.high & b)
					hi += n;
				psg.left[c] = x - n;
			}
			psg.sum += (hi >> 3) * level[psg.vol[c]] * ((psg.pan >> c & 1) + (psg.pan >> c >> 4 & 1));
		}
		psg.t = e;
		if (e == psg.eol) {
			fm->out[psg.line] += psg.sum >> 3;		// (a tone a quarter of an FM channel at its loudest: libvgm's mix)
			if (!(psg.line & 1))
				psg.sum >>= 20, mu.wave[vgm.fm ? 6 : 0][psg.line >> 1] = psg.sum > 127 ? 127 : psg.sum;
			psg.line++, psg.eol += fm->line, psg.sum = 0;
		}
	}
}

static int sample(uint32_t at)		// of all the blocks' bytes one, as the DAC takes it
{
	if (at >= pcm.all)					// (a packed list has none: win is its window)
		return 0;
	if (at - pcm.lo >= pcm.n) {
		uint32_t b = 0;
		for (uint32_t k = 2048; k; k >>= 1)
			if (b + k < pcm.blocks && win.block[b + k].at <= at)
				b += k;
		pcm.lo = win.block[b].at, pcm.file = win.block[b].file, pcm.n = (b + 1 < pcm.blocks ? win.block[b + 1].at : pcm.all) - pcm.lo;
	}
	return *mu_at(at - pcm.lo + pcm.file) - 128;
}
static FAST void dac_to(uint32_t t)
{
	int on = fm->dac * fm->c[5].pan, v = pcm.v * on, line = pcm.line;
	uint32_t at = pcm.t, eol = pcm.eol, e;
	int32_t *o = fm->out;
	while (at < t) {
		e = eol < t ? eol : t;
		if (pcm.left && pcm.next < e)
			e = pcm.next;
		o[line] += (int)(e - at) * v >> 1, at = e;
		if (e == eol) {
			if (!(line & 1))
				mu.wave[vgm.sn ? 7 : 6][line >> 1] = v >> 1;
			line++, eol += fm->line;
		}
		if (pcm.left && e == pcm.next) {
			pcm.v = sample(pcm.from + pcm.len - pcm.left), v = pcm.v * on, pcm.next += pcm.per;
			if (!--pcm.left && pcm.again)
				pcm.left = pcm.len;
		}
	}
	pcm.t = at, pcm.eol = eol, pcm.line = line;
}
static void stream(uint32_t c)		// $90-$95: a part of the samples played by itself. One at a time: they all go to the one DAC
{
	uint32_t id = vgm_get(), v;
	if (c == 0x90)
		v = 1u << (id & 31), pcm.foreign = vgm_get() == 2 ? pcm.foreign & ~v : pcm.foreign | v, get2();
	else if (pcm.foreign >> (id & 31) & 1)
		for (v = VGM_ARGS(c) - 1; v--; )
			vgm_get();
	else if (c == 0x92)
		v = get4(), v = udiv(unit * 44100, v + !v), pcm.per = v < FM_S ? FM_S : v;		// (no faster than the FM)
	else if (c == 0x91)
		get2(), vgm_get();
	else {
		dac_to(now), pcm.left = 0, pcm.next = now;
		if (c == 0x93) {
			v = get4(), id = vgm_get();
			if (v + 1)
				pcm.from = v;
			v = get4(), pcm.again = id >> 7, id &= 15;
			pcm.left = pcm.len = id == 1 ? v : id == 2 ? udiv(v * udiv(unit * 44100, pcm.per), 1000) : id == 3 && pcm.from < pcm.all ? pcm.all - pcm.from : 0;
		} else if (c == 0x95) {
			v = get2(), pcm.again = vgm_get() & 1;
			if (v < pcm.blocks)
				pcm.from = win.block[v].at, pcm.left = pcm.len = (v + 1 < pcm.blocks ? win.block[v + 1].at : pcm.all) - pcm.from;
		}
	}
}

//////////////////////////////////////////////////////////////// the player
static uint32_t mark;				// a packed list's byte from which on it is played again, until it has come: then its state is kept
void vgm_song(int k)
{
	(void)k;
	vgm_seek(vgm.data);
	skip = 0, mark = vgm.pack && vgm.loop ? vgm.loop : ~0u;
	if (vgm.ay) {
		snd_open(vgm.ay), ay_init(&ay, vgm.ay, 0);
		unit = vgm.ay / 800, now = 440, dac = 0;
		return;
	}
	uint32_t clk = vgm.fm ? vgm.fm : 7670454;
	fm_song(fm, clk), memset(&psg, 0, sizeof psg), memset(&pcm, 0, sizeof pcm), memset(psg.vol, 15, 4);
	unit = (uint64_t)clk * 2048 / (9 * 44100), now = 0;
	psg.eol = pcm.eol = fm->line, psg.lfsr = 0x8000, psg.pan = 255, psg.tick = vgm.sn ? ((uint64_t)clk * 65536 / (9 * vgm.sn) + 1) >> 1 : 1, pcm.per = FM_S;
}

static void dac_wave(uint32_t p, int v)		// the DAC's level is v from p on
{
	for (; dacn < p >> 23; dacn++)
		mu.wave[3][dacn] = dac;
	put(p, (v - dac) * 2), dac = v;
}
void vgm_play(int32_t *out, int n)
{
	// commands a field, dear ones counted more: a tune needs 1,100 of the AY's, 1,800 with a DAC at 44 kHz; a packed file could have a thousand million without a wait
	int e = vgm.ay ? snd_end(n) : 0, most = vgm.ay ? 8192 : 4096;
	uint32_t end = vgm.ay ? e * 441 : n * fm->line, c, r;
	dacn = 0;
	if (!vgm.ay)
		memset(out, 0, n * 4), fm->out = out;
	while (now < end && !mu.end && --most > 0) {
		if (z.r == mark)
			z2 = z, win2 = win, mark = ~0u;
		c = vgm_get();
		if (skip)
			skip = vgm_over ? 0 : skip - 1;
		else if (c >> 4 == 7)
			now += ((c & 15) + 1) * unit;
		else if (c == 0x61)
			now += get2() * unit;
		else if (c == 0xA0 && vgm.ay)
			r = vgm_get(), ay_to(&ay, udiv(now, 441)), ay_w(&ay, r, vgm_get());
		else if (c == 0x50 && vgm.sn)
			psg_to(now), psg_w(vgm_get());
		else if (c == 0x4F && vgm.sn)		// the Game Gear's two sides
			psg_to(now), psg.pan = vgm_get();
		else if (c == 0x52 || c == 0x53) {
			uint32_t port = c & 1;
			r = vgm_get(), c = vgm_get();
			if (vgm.ay) {
				if (r == 0x2A && !port)
					dac_wave(snd.at + udiv(now, 441) * snd.spt, (int)c - 128);
			} else if (vgm.fm) {
				if (r == (port ? 0xB6 : 0x2A) || r == 0x2B)		// the DAC's level, its side, its switch
					dac_to(now);
				if (r == 0x2A && !port)
					pcm.v = (int)c - 128;
				else
					fm_w(fm, now, port, r, c), most -= 7;		// (it may end six runs early; a tune has 150 a field)
			}
		} else if (c >> 4 == 8) {			// one of the samples; a wait too
			if (vgm.fm)
				dac_to(now), pcm.v = sample(pcm.pos++);
			now += (c & 15) * unit;
		} else if (c == 0x62)
			now += 735 * unit;
		else if (c == 0x63)
			now += 882 * unit;
		else if (c == 0x66) {
			if (vgm.loop && mark == ~0u) {
				most -= 1024;
				if (vgm.pack)
					z = z2, win = win2, vgm_over = 0;
				else
					vgm_seek(vgm.loop);
				continue;
			}
			mu.end = 1;							// (silence, till the next tune comes)
			if (vgm.ay)
				for (ay_to(&ay, udiv(now, 441)), r = 8; r < 11; r++)
					ay_w(&ay, r, 0);
			if (vgm.fm)
				for (dac_to(now), pcm.v = pcm.left = 0, r = 0; r < 7; r++)
					fm_w(fm, now, 0, 0x28, r);
			if (vgm.sn)
				psg_to(now), memset(psg.vol, 15, 4);
		} else if (c == 0x67) {				// samples: the DAC's, or for other chips
			r = get2() >> 8, c = get4();
			if (vgm.pack || vgm.ay)
				skip = c;
			else {
				if (c > mu.size - z.pos)
					c = mu.size - z.pos;
				most -= 15;					// (8 misses of the flash's cache)
				if (!r && pcm.blocks < 4096 && (!pcm.blocks || win.block[pcm.blocks - 1].file < z.pos))		// (not once more where the list is played again)
					win.block[pcm.blocks].at = pcm.all, win.block[pcm.blocks++].file = z.pos, pcm.all += c;
				z.pos += c;
			}
		} else if (c - 0x90 < 6 && vgm.fm)
			stream(c);
		else if (c == 0xE0 && vgm.fm)
			pcm.pos = get4();
		else								// what else is for others
			for (r = VGM_ARGS(c); r--; )
				vgm_get();
	}
	if (now < end)
		now = end;
	if (vgm.ay) {
		if (vgm.dma)
			dac_wave(snd.at + e * snd.spt, mu.end ? 0 : dac);
		ay_end(&ay, e), snd_out(out, n, e);
	} else {
		if (vgm.sn) {
			psg_to(end), psg.t = psg.line = 0, psg.eol = fm->line;
			for (c = 0, r = 1; r < 3; r++)			// the note: the loudest tone's
				if (psg.vol[r] < psg.vol[c])
					c = r;
			mu.note[vgm.fm ? 6 : 0] = psg.vol[c] < 15 && psg.per[c] > 6 ? mu_note(udiv(vgm.sn >> 1, psg.per[c])) : 0;
		}
		if (vgm.fm)
			dac_to(end), pcm.t = pcm.line = 0, pcm.eol = fm->line, pcm.next -= end, fm_end(fm, end);
		for (int i = 0; i < n; i++)
			out[i] >>= 11;
	}
	now -= end;
	if (mu.end)
		now = vgm.ay ? 440 : 0;
}
