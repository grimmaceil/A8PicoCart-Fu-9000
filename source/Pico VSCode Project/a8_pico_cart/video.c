/**
 * The video player, core 0's side without the SDK: see video.h.
 */
#include <string.h>
#include "video.h"
#include "cvideo.h"
#include "inflate.h"
#include "colortab.h"

// version 1's sound rate, mHz: a sample a scan line of the file's standard,
// the CPU clock / 114 (NTSC 1,789,772.5 Hz, PAL 1,773,447.5). What that
// format is, not what the machine is: version 2 has its rate in the header
static const uint32_t v1_rate[2] = { 15699759, 15556557 };

int vid_parse_header(const uint8_t b[VID_HDR_SIZE], vid_header_t *h)
{
	if (memcmp(b, "A8V1", 4) != 0)
		return VID_ERR_MAGIC;
	// version 1: mode 1, no flags; version 2: modes 1 and 2, flag bit 0. Another is a later format's: not played wrong
	if ((b[4] != 1 && b[4] != 2) || b[6] < 1 || b[6] > b[4] || b[7] >= b[4])
		return VID_ERR_VERSION;
	if (b[5] > 1)					// NTSC or PAL
		return VID_ERR_FORMAT;
	h->ver = b[4];
	h->pal = b[5];
	h->mode = b[6];
	h->packed = b[7];
	h->frames = b[8] | b[9] << 8 | b[10] << 16 | (uint32_t)b[11] << 24;
	h->rate = b[12] | b[13] << 8 | b[14] << 16 | (uint32_t)b[15] << 24;	// (version 1: its pictures, never 0)
	if (h->frames == 0 || h->rate == 0)
		return VID_ERR_FORMAT;
	if (h->ver == 1)
		h->rate = v1_rate[h->pal];
	else if (h->rate >> 25)			// under 33.5 kHz: a step under 2.2, and vid_stream_clock's product in 64 bits
		return VID_ERR_FORMAT;
	return VID_OK;
}

// POKEY's pin doesn't add the four volumes evenly: the more of them are on, the less a step of their total moves it (Altirra Hardware
// Reference Manual, 5.3 and appendix E.2; De Re Atari, chapter 7). By ASAP's CompressedSums[61] (pokey.fu: the pin's output for each
// total, "based on measurements of AMI-produced chips"; tests/test_video.c has it) total 30 is 0.815 of the swing to 60, a step there
// 0.7 of an even one, at 59 0.2. Of the four documented curves it is the measured one with a value a total, and it lies between the
// others (Altirra's E.2 bends less, atari800's pokeymix and PokeyMAX's pokey_mixer more: under those three this table is 3.3 to 3.8
// even steps off at worst, where no table is 18 to 23). So a level plays as the total whose output is nearest its even step of the
// swing: the rest, level 30, is total 14 (0.504); 0 stays 0 (the players' own mute: no step at a session's ends, and every fade ends
// there) and 60 stays 60; 41 totals are in use, a level 1.09 even steps off at worst (level 10). 61-63, which only a packed file not
// the converter's can hold: 0. In flash, as the one that calls this is (cv_build_field)
const uint8_t vid_total[64] = {
	0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14,
	15, 16, 16, 17, 17, 18, 19, 20, 20, 21, 22, 23, 24, 25, 26, 27, 29, 30, 32, 33, 35, 37, 39, 42, 44, 48, 51, 55, 60
};

void vid_audio_voices(uint8_t level, uint8_t audc[4])
{
	for (unsigned i = 0, t = vid_total[level]; i < 4; i++)
		audc[i] = 0x10 | (uint8_t)((t + i) / 4);
}

void vid_fade_audio(uint8_t audio[VID_LINES], uint8_t from, int n)
{
	for (int k = 0; k < n; k++)
		audio[k] = (uint8_t)(from * (n - 1 - k) / (n - 1));
}

void vid_fade_in(uint8_t audio[VID_LINES], int n)
{
	for (int k = 0; k < n; k++)
		audio[k] = (uint8_t)(audio[k] * k / (n - 1));
}

// two lookups a byte of a row (mode 1: its luminance byte's and its hue byte's nibbles paired; mode 2: a line's, over a black hue line)
static void vid_map(uint8_t *o, const uint8_t *p, const uint8_t *map, bool apac)
{
	const uint8_t *cb = p + VID_SCREEN_BYTES;
	uint8_t *oc = o + VID_SCREEN_BYTES;
	for (int j = 0, n = 1 + apac; j < VID_ROWS; j += n, p += n * VID_LINE_BYTES, o += n * VID_LINE_BYTES) {
		int row = cb[j] >> 4 << 3 | (apac ? cb[j + 1] >> 1 & 7 : 0);
		const uint8_t *m = map + VID_CT_ROWS + (apac ? row << 8 : 0);
		oc[j] = map[row] & 0xF0;
		if (apac)
			oc[j + 1] = map[row] & 0x0E;
		for (int i = 0; i < VID_LINE_BYTES; i++) {		// two pixels, (l, h) -> l' << 4 | h'
			uint8_t x = p[i], y = apac ? p[i + VID_LINE_BYTES] : 0;
			uint8_t a = m[(x & 0xF0) | y >> 4], b = m[(uint8_t)(x << 4) | (y & 15)];
			o[i] = (a & 0xF0) | b >> 4;
			if (apac)
				o[i + VID_LINE_BYTES] = (uint8_t)(a << 4) | (b & 15);
		}
	}
}

void vid_main(vid_stream_t *s, uint8_t copy[VID_PAYLOAD])
{
	int lines = cv.mach & VID_M_PAL_ANTIC ? VID_LINES_PAL : VID_LINES_NTSC;		// ANTIC's
	const uint8_t *map = s->hdr.pal == !(cv.mach & VID_M_NTSC_GTIA) ? NULL : vid_colortab[s->hdr.pal], *p = map ? copy : s->payload;
	bool apac = s->hdr.mode == VID_MODE_APAC, hold = 0, on = 1;		// on: the field before had sound
	uint8_t last = 0, arm = 3;
	cv.y0 = 24, cv.ny = VID_ROWS, cv.own = 1;
	for (int swap = 0; ; swap ^= apac) {
		bool live = !hold && cv.own < 2;
		if (live) {
			if (cv.t)
				vid_stream_clock(s, cv.t, lines);
			int r = vid_stream_next(s, cv.snd[0], lines);
			if (r < 0)			// a bad read: the last field
				cv.own = 2, live = 0;
			else if (!on)
				vid_fade_in(cv.snd[0], lines);
			if (r == 1 && map)
				vid_map(copy, s->payload, map, apac);
		}
		if (!live)				// down from where the sound was, then none
			vid_fade_audio(cv.snd[0], last, lines);
		on = live, last = cv.snd[0][lines - 1], cv.k = lines;
		for (int y = 0; y < VID_ROWS; y++) {
			int j = y ^ swap;
			memcpy(cv.top + 16 + y * VID_LINE_BYTES, p + j * VID_LINE_BYTES, VID_LINE_BYTES);
			cv.col[24 + y] = (apac && j & 1 ? VID_PRIOR_HUE : VID_PRIOR_LUM) << 8 | p[VID_SCREEN_BYTES + j] << 16;
		}
		if (cv_frame())
			return;
		hold ^= cv.key == 0x0A;		// P, the one key that doesn't end it. The others once all are up (the RETURN or fire that began it): the
		const uint8_t *i = cv.raw;	// first two records are the start's idle ones, then the 6502's
		bool key = !(i[RAW_SKSTAT] & 4);
		if ((key && (i[RAW_KBCODE] & 0x3F) != 0x0A) || !(i[RAW_SKSTAT] & 8) || (i[RAW_CONSOL] & 7) != 7 || !(i[RAW_TRIG0] & i[RAW_TRIG1] & 1)) {
			if (!arm)
				cv.own = 2;
		} else if (arm && !key)
			arm--;
	}
}

int vid_stream_open(vid_stream_t *s)
{
	uint8_t h[VID_HDR_SIZE];
	if (s->seek(s->ctx, 0) != 0 || s->read(s->ctx, h, VID_HDR_SIZE) != VID_HDR_SIZE)
		return VID_ERR_READ;
	int e = vid_parse_header(h, &s->hdr);
	if (e)
		return e;
	s->rec = s->left = 0;
	s->at = s->len = s->acc = 0;
	s->step = 0x10000;
	s->tn = s->rej = 0;
	s->t0 = s->sum = 0;
	memset(s->payload, 0, VID_PAYLOAD);
	return VID_OK;
}

void vid_stream_clock(vid_stream_t *s, uint32_t t, int lines)
{
	// this field's time (none for the first stamp: t0 is 0; so is a stamp of 0, a us in 71 minutes); how many are kept
	uint32_t d = s->t0 ? t - s->t0 : 0x10000, n = s->tn < VID_AVG ? s->tn : VID_AVG;
	int32_t e = (int32_t)(n * d - s->sum);		// n x (d - their mean)
	s->t0 = t;
	// not a field's time: over 65 ms, or over 1/8 off the kept ones' mean
	if (d >> 16 || (uint32_t)(e < 0 ? -e : e) > s->sum >> 3) {
		if (++s->rej == VID_REJ)	// the machine has changed: the measure from nothing
			s->tn = s->rej = s->sum = 0;
		return;
	}
	s->rej = 0;
	uint16_t *p = &s->dt[s->tn & (VID_AVG - 1)];
	if (s->tn >= VID_AVG)
		s->sum -= *p;
	s->sum += *p = (uint16_t)d;
	if (++s->tn == 2 * VID_AVG)
		s->tn = VID_AVG;
	if (s->tn >= VID_AVG) {		// (one 64-bit division a field, on core 0)
		uint64_t den = (uint64_t)VID_AVG * lines * 1000000000;
		s->step = (uint32_t)((((uint64_t)s->hdr.rate * s->sum << 16) + den / 2) / den);
	}
}

// the next piece of the record's sound (VID_LINES samples at most) from the
// file into s->chunk, as levels. Packed: 3 bytes for 4 samples, the three a
// little-endian number with sample i in bits 6i to 6i + 5; a record's sound
// is whole groups (the last one's spare samples 0, not played), and a piece
// that isn't the record's last is VID_LINES = 4 x 78 samples, 234 bytes.
// Unpacked in place from the last group down (group g's bytes 3g-3g+2 are
// read before its samples 4g-4g+3 are written, and lie below every sample
// written so far). Not packed: a byte a sample, level (s x 60 + 127) / 255
static int vid_stream_sound(vid_stream_t *s)
{
	s->len = s->left < VID_LINES ? s->left : VID_LINES;
	s->left -= s->len;
	int g = (s->len + 3) / 4, nb = s->hdr.packed ? 3 * g : s->len;
	if (s->read(s->ctx, s->chunk, nb) != nb)
		return VID_ERR_READ;
	if (s->hdr.packed)
		while (g--) {
			uint8_t *p = s->chunk + 3 * g, *q = s->chunk + 4 * g;
			uint32_t w = p[0] | p[1] << 8 | p[2] << 16;
			q[0] = w & 63; q[1] = w >> 6 & 63; q[2] = w >> 12 & 63; q[3] = w >> 18;
		}
	else
		for (int i = 0; i < s->len; i++)
			s->chunk[i] = (uint8_t)((s->chunk[i] * 60u + 127) / 255);
	return 0;
}

// the next piece of the file's sound into s->chunk: the rest of the record
// being played (version 2: a record's sound is as long as its picture shows,
// read a piece at a time), or the next record, its picture decoded.
// Version 1: u16 pic_len, the field's sound, the picture (pic_len 0: none);
// version 2: u16 pic_len, u32 samples, the picture, the sound
static int vid_stream_fill(vid_stream_t *s, int *pic)
{
	if (!s->left) {
		if (s->rec >= s->hdr.frames) {		// the end: from the start again
			if (s->seek(s->ctx, VID_HDR_SIZE) != 0)
				return VID_ERR_READ;
			s->rec = 0;
			s->at = s->acc = 0;					// the sound from sample 0 too, the fraction with it
			memset(s->payload, 0, VID_PAYLOAD);	// (the first picture is XORed with zeros)
		}
		uint8_t h[6];
		int v2 = s->hdr.ver == 2, hn = v2 ? 6 : 2;
		if (s->read(s->ctx, h, hn) != hn)
			return VID_ERR_READ;
		uint32_t n = h[0] | h[1] << 8;
		s->left = !v2 ? (s->hdr.pal ? VID_LINES_PAL : VID_LINES_NTSC) : h[2] | h[3] << 8 | h[4] << 16 | (uint32_t)h[5] << 24;
		// a picture in every record of version 2 and in both's first; a record with no sound would never end
		if ((n == 0 && (v2 || s->rec == 0)) || n > VID_PIC_MAX || !s->left)
			return VID_ERR_FORMAT;
		s->rec++;
		if (!v2 && vid_stream_sound(s))		// its sound is before the picture: a field's, all of it (262 or 312)
			return VID_ERR_READ;
		if (n) {
			if (s->read(s->ctx, s->zbuf, n) != (int)n)
				return VID_ERR_READ;
			size_t got;
			if (inflate_raw(s->zbuf, n, s->scratch, VID_PAYLOAD, &got, &s->iw) != INFLATE_OK || got != VID_PAYLOAD)
				return VID_ERR_DATA;
			for (size_t i = 0; i < VID_PAYLOAD; i++)
				s->payload[i] ^= s->scratch[i];
			*pic = 1;
		}
		if (!v2)
			return 0;
	}
	return vid_stream_sound(s);
}

int vid_stream_next(vid_stream_t *s, uint8_t audio[VID_LINES], int n)
{
	int pic = 0;
	for (int k = 0; k < n; k++) {
		while (s->at >= s->len) {	// past this piece (by 2 at most: a step is under 2.2): into the next
			s->at -= s->len;
			s->len = 0;
			int e = vid_stream_fill(s, &pic);
			if (e)
				return e;
		}
		audio[k] = s->chunk[s->at];
		uint32_t a = s->acc + s->step;
		s->at += a >> 16;
		s->acc = (uint16_t)a;
	}
	return pic;
}
