/**
 * Raw deflate decoder (see inflate.h): an ALTERED version of Mark Adler's puff.c 2.3 (zlib's contrib/puff,
 * https://github.com/madler/zlib), changed for this firmware (its own state and error codes, no setjmp). Its notice:
 *
 *   Copyright (C) 2002-2013 Mark Adler, all rights reserved. version 2.3, 21 Jan 2013
 *
 *   This software is provided 'as-is', without any express or implied warranty. In no event will the author be held
 *   liable for any damages arising from the use of this software.
 *
 *   Permission is granted to anyone to use this software for any purpose, including commercial applications, and to
 *   alter it and redistribute it freely, subject to the following restrictions:
 *
 *   1. The origin of this software must not be misrepresented; you must not claim that you wrote the original
 *      software. If you use this software in a product, an acknowledgment in the product documentation would be
 *      appreciated but is not required.
 *   2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original
 *      software.
 *   3. This notice may not be removed or altered from any source distribution.
 *
 *   Mark Adler    madler@alumni.caltech.edu
 *
 * A code of up to 9 bits is looked up; a longer one, and the stream's last few, decoded a bit at a time, as puff.c does all.
 * A 7.9K picture of 5.8K takes 3.7 ms on the Pico (puff's way: 10.2).
 */
#include <string.h>
#include "inflate.h"

#define MAXBITS		15
#define MAXLCODES	286
#define MAXDCODES	30
#define FIXLCODES	288

typedef struct {
	const uint8_t *in;
	size_t inlen, inpos;
	uint32_t bitbuf;
	int bitcnt;
	uint8_t *out;
	size_t outcap, outpos;
	int err;
	inflate_work_t *w;
} state_t;

typedef inflate_huff_t huff_t;

static int bits(state_t *s, int need)
{
	uint32_t val = s->bitbuf;
	while (s->bitcnt < need) {
		if (s->inpos == s->inlen) {
			s->err = INFLATE_ERR_INPUT;
			return 0;
		}
		val |= (uint32_t)s->in[s->inpos++] << s->bitcnt;
		s->bitcnt += 8;
	}
	s->bitbuf = val >> need;
	s->bitcnt -= need;
	return (int)(val & ((1u << need) - 1));
}

static int stored(state_t *s)
{
	s->inpos -= s->bitcnt >> 3;		// to a byte boundary: whole bytes that decode took ahead go back
	s->bitbuf = 0;
	s->bitcnt = 0;
	if (s->inpos + 4 > s->inlen)
		return INFLATE_ERR_INPUT;
	unsigned len = s->in[s->inpos] | s->in[s->inpos + 1] << 8;
	unsigned nlen = s->in[s->inpos + 2] | s->in[s->inpos + 3] << 8;
	s->inpos += 4;
	if (len != (~nlen & 0xFFFF))
		return INFLATE_ERR_DATA;
	if (s->inpos + len > s->inlen)
		return INFLATE_ERR_INPUT;
	if (s->outpos + len > s->outcap)
		return INFLATE_ERR_OUTPUT;
	memcpy(s->out + s->outpos, s->in + s->inpos, len);
	s->outpos += len;
	s->inpos += len;
	return INFLATE_OK;
}

static int decode(state_t *s, const huff_t *h)
{
	while (s->bitcnt < INFLATE_FAST && s->inpos < s->inlen)
		s->bitbuf |= (uint32_t)s->in[s->inpos++] << s->bitcnt, s->bitcnt += 8;
	int f = h->fast[s->bitbuf & ((1 << INFLATE_FAST) - 1)], n = f & 15;
	if (f && n <= s->bitcnt) {
		s->bitbuf >>= n, s->bitcnt -= n;
		return f >> 4;
	}
	int code = 0, first = 0, index = 0;
	for (int len = 1; len <= MAXBITS; len++) {
		code |= bits(s, 1);
		int count = h->count[len];
		if (code - count < first)
			return h->symbol[index + (code - first)];
		index += count;
		first += count;
		first <<= 1;
		code <<= 1;
	}
	return INFLATE_ERR_DATA;
}

// Returns 0 for a complete code, > 0 for an incomplete one, < 0 if
// over-subscribed.
static int construct(huff_t *h, const short *length, int n)
{
	short offs[MAXBITS + 1];
	for (int len = 0; len <= MAXBITS; len++)
		h->count[len] = 0;
	memset(h->fast, 0, sizeof h->fast);
	for (int sym = 0; sym < n; sym++)
		h->count[length[sym]]++;
	if (h->count[0] == n)
		return 0;
	int left = 1;
	for (int len = 1; len <= MAXBITS; len++) {
		left <<= 1;
		left -= h->count[len];
		if (left < 0)
			return left;
	}
	offs[1] = 0;
	for (int len = 1; len < MAXBITS; len++)
		offs[len + 1] = offs[len] + h->count[len];
	for (int sym = 0; sym < n; sym++)
		if (length[sym] != 0)
			h->symbol[offs[length[sym]]++] = (short)sym;
	// the codes in order, each turned round (the stream has a code's first bit lowest), at every place whose low bits it is
	const short *sym = h->symbol;
	for (int len = 1, code = 0; len <= INFLATE_FAST; len++, code <<= 1)
		for (int i = h->count[len]; i--; code++, sym++) {
			int r = 0;
			for (int b = 0; b < len; b++)
				r |= (code >> b & 1) << (len - 1 - b);
			for (; r < 1 << INFLATE_FAST; r += 1 << len)
				h->fast[r] = (uint16_t)(*sym << 4 | len);
		}
	return left;
}

static const short lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
	35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const short lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
	3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const short dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
	257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const short dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
	7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

static int codes(state_t *s, const huff_t *lencode, const huff_t *distcode)
{
	int sym;
	do {
		sym = decode(s, lencode);
		if (s->err)
			return s->err;
		if (sym < 0)
			return sym;
		if (sym < 256) {
			if (s->outpos >= s->outcap)
				return INFLATE_ERR_OUTPUT;
			s->out[s->outpos++] = (uint8_t)sym;
		} else if (sym > 256) {
			sym -= 257;
			if (sym >= 29)
				return INFLATE_ERR_DATA;
			size_t len = lbase[sym] + bits(s, lext[sym]);
			int dsym = decode(s, distcode);
			if (s->err)
				return s->err;
			if (dsym < 0 || dsym >= 30)
				return INFLATE_ERR_DATA;
			size_t dist = dbase[dsym] + bits(s, dext[dsym]);
			if (s->err)
				return s->err;
			if (dist > s->outpos)
				return INFLATE_ERR_DATA;
			if (s->outpos + len > s->outcap)
				return INFLATE_ERR_OUTPUT;
			uint8_t *o = s->out + s->outpos;
			const uint8_t *from = o - dist;
			for (size_t i = 0; i < len; i++)
				o[i] = from[i];
			s->outpos += len;
		}
	} while (sym != 256);
	return INFLATE_OK;
}

static int fixed(state_t *s)
{
	short *l = s->w->lengths;
	for (int sym = 0; sym < FIXLCODES; sym++)
		l[sym] = sym < 144 ? 8 : sym < 256 ? 9 : sym < 280 ? 7 : 8;
	construct(&s->w->len, l, FIXLCODES);
	for (int sym = 0; sym < MAXDCODES; sym++)
		l[sym] = 5;
	construct(&s->w->dist, l, MAXDCODES);
	return codes(s, &s->w->len, &s->w->dist);
}

static int dynamic(state_t *s)
{
	static const short order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
	short *lengths = s->w->lengths;
	huff_t *dyn_len = &s->w->len, *dyn_dist = &s->w->dist;
	int nlen = bits(s, 5) + 257;
	int ndist = bits(s, 5) + 1;
	int ncode = bits(s, 4) + 4;
	if (s->err)
		return s->err;
	if (nlen > MAXLCODES || ndist > MAXDCODES)
		return INFLATE_ERR_DATA;
	int index;
	for (index = 0; index < ncode; index++)
		lengths[order[index]] = (short)bits(s, 3);
	for (; index < 19; index++)
		lengths[order[index]] = 0;
	if (s->err)
		return s->err;
	if (construct(dyn_len, lengths, 19) != 0)
		return INFLATE_ERR_DATA;
	index = 0;
	while (index < nlen + ndist) {
		int sym = decode(s, dyn_len);
		if (s->err)
			return s->err;
		if (sym < 0)
			return sym;
		if (sym < 16)
			lengths[index++] = (short)sym;
		else {
			short len = 0;
			if (sym == 16) {
				if (index == 0)
					return INFLATE_ERR_DATA;
				len = lengths[index - 1];
				sym = 3 + bits(s, 2);
			} else if (sym == 17)
				sym = 3 + bits(s, 3);
			else
				sym = 11 + bits(s, 7);
			if (s->err)
				return s->err;
			if (index + sym > nlen + ndist)
				return INFLATE_ERR_DATA;
			while (sym--)
				lengths[index++] = len;
		}
	}
	if (lengths[256] == 0)
		return INFLATE_ERR_DATA;
	int err = construct(dyn_len, lengths, nlen);
	if (err && (err < 0 || nlen != dyn_len->count[0] + dyn_len->count[1]))
		return INFLATE_ERR_DATA;
	err = construct(dyn_dist, lengths + nlen, ndist);
	if (err && (err < 0 || ndist != dyn_dist->count[0] + dyn_dist->count[1]))
		return INFLATE_ERR_DATA;
	return codes(s, dyn_len, dyn_dist);
}

int inflate_raw(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap, size_t *dst_len,
	inflate_work_t *w)
{
	state_t s = { .in = src, .inlen = src_len, .out = dst, .outcap = dst_cap, .w = w };
	int last, err;
	do {
		last = bits(&s, 1);
		int type = bits(&s, 2);
		if (s.err) {
			err = s.err;
			break;
		}
		if (type == 0)
			err = stored(&s);
		else if (type == 1)
			err = fixed(&s);
		else if (type == 2)
			err = dynamic(&s);
		else
			err = INFLATE_ERR_DATA;
	} while (!err && !last);
	*dst_len = s.outpos;
	return err;
}
