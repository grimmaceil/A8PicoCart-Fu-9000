/**
 * ATX (VAPI) disk images: the parser and the turning disk (atx.h).
 */

#include <string.h>
#include "atx.h"
#include "atr_sio.h"

static uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

bool atx_mount(atx_t *a, atx_cache_t *cache, atx_read_fn read, void *ctx, uint32_t file_bytes)
{
	uint8_t h[ATX_HEADER_SIZE];
	memset(a, 0, sizeof(*a));
	a->read = read;
	a->ctx = ctx;
	a->cache = cache;
	if (cache->owner == a)
		cache->owner = NULL;	// (another image's track stays)
	a->rnd = 0x2545F491;
	if (file_bytes < ATX_HEADER_SIZE || read(ctx, 0, h, sizeof(h)) || memcmp(h, "AT8X", 4) != 0)
		return false;
	a->density = h[ATX_H_DENSITY];
	if (a->density > 2)
		return false;
	a->spt = a->density == 1 ? 26 : 18;
	a->sector_size = a->density == 2 ? 256 : 128;
	// the track records, one after the other, up to the file's end
	uint32_t off = le32(&h[ATX_H_START]);
	int tracks = 0;
	while (off >= ATX_HEADER_SIZE && off <= file_bytes - ATX_TRACK_HEADER) {
		uint8_t t[ATX_TRACK_HEADER];
		if (read(ctx, off, t, sizeof(t)))
			return false;
		uint32_t size = le32(&t[ATX_T_SIZE]);
		if (size < ATX_TRACK_HEADER || size > file_bytes - off)
			break;	// (cut short: what came before it stands)
		if (le16(&t[ATX_T_TYPE]) == 0 && t[ATX_T_NUMBER] < ATX_TRACKS && !a->track_off[t[ATX_T_NUMBER]]) {
			a->track_off[t[ATX_T_NUMBER]] = off;
			tracks++;
		}
		off += size;
	}
	return tracks > 0;
}

uint32_t atx_num_sectors(const atx_t *a)
{
	return (uint32_t)ATX_TRACKS * a->spt;
}

// The track's sector list and its weak chunks into the cache; false if the
// file can't be read (a track the image doesn't have is an empty one)
static bool load_track(atx_t *a, int track)
{
	uint8_t t[ATX_TRACK_HEADER], ch[ATX_CHUNK_HEADER], e[ATX_SECTOR_ENTRY];
	atx_cache_t *c = a->cache;
	if (c->owner == a && c->track == track)
		return true;
	c->owner = NULL;
	c->n = 0;
	c->last_index = -1;
	uint32_t rec = a->track_off[track];
	if (rec) {
		if (a->read(a->ctx, rec, t, sizeof(t)))
			return false;
		uint32_t size = le32(&t[ATX_T_SIZE]);
		uint32_t listed = le16(&t[ATX_T_SECTORS]);
		uint32_t at = le32(&t[ATX_T_CHUNKS]);
		if (at < ATX_TRACK_HEADER)
			at = ATX_TRACK_HEADER;
		while (at <= size - ATX_CHUNK_HEADER && size >= ATX_CHUNK_HEADER) {
			if (a->read(a->ctx, rec + at, ch, sizeof(ch)))
				return false;
			uint32_t len = le32(ch);
			if (len < ATX_CHUNK_HEADER || len > size - at)
				break;	// (0: the list's end)
			if (ch[4] == ATX_CHUNK_SECTORS && c->n == 0) {
				uint32_t n = (len - ATX_CHUNK_HEADER) / ATX_SECTOR_ENTRY;
				if (n > listed)
					n = listed;
				if (n > ATX_MAX_SECTORS)
					n = ATX_MAX_SECTORS;
				for (uint32_t i = 0; i < n; i++) {
					if (a->read(a->ctx, rec + at + ATX_CHUNK_HEADER + i * ATX_SECTOR_ENTRY, e, sizeof(e)))
						return false;
					atx_sector_t *s = &a->cache->sec[i];
					s->number = e[0];
					s->status = e[1];
					s->pos = le16(&e[2]) % ATX_REV_UNITS;
					s->data = le32(&e[4]);
					s->weak = ATX_NO_WEAK;
					// data that isn't in the record: no data
					if (size < a->sector_size || s->data < ATX_TRACK_HEADER || s->data > size - a->sector_size)
						s->status |= ATX_ST_RNF;
					s->data += rec;
				}
				c->n = n;
			}
			else if (ch[4] == ATX_CHUNK_WEAK && ch[5] < c->n)
				c->sec[ch[5]].weak = le16(&ch[6]);
			at += len;
		}
	}
	c->owner = a;
	c->track = track;
	return true;
}

static uint32_t rnd(atx_t *a)
{
	a->rnd ^= a->rnd << 13;
	a->rnd ^= a->rnd >> 17;
	a->rnd ^= a->rnd << 5;
	return a->rnd;
}

int atx_plain_read(atx_t *a, uint32_t sector, uint8_t *buf)
{
	if (sector < 1 || sector > atx_num_sectors(a))
		return 2;
	if (!load_track(a, (sector - 1) / a->spt))
		return 2;
	uint8_t number = (sector - 1) % a->spt + 1;
	int found = -1;
	for (int i = 0; i < a->cache->n; i++) {
		const atx_sector_t *s = &a->cache->sec[i];
		if (s->number != number || (s->status & ATX_ST_RNF))
			continue;
		if (found < 0)
			found = i;
		if (!(s->status & ATX_ST_FDC_MASK)) {
			found = i;
			break;
		}
	}
	if (found < 0)
		return 2;
	return a->read(a->ctx, a->cache->sec[found].data, buf, a->sector_size) ? 2 : 0;
}

// Where the head is on the track at time t: microseconds since the index
static uint32_t angle_us(uint64_t t)
{
	return (uint32_t)(t % ATX_REV_US);
}

// A position of the image, in microseconds after the index
static uint32_t pos_us(uint16_t pos)
{
	return (uint32_t)((uint64_t)pos * ATX_REV_US / ATX_REV_UNITS);
}

// The cached track's sector with this number whose header comes under the
// head next from time t; -1 if the track has none. *wait_us: how long until
// it does.
static int next_sector(const atx_t *a, uint8_t number, uint64_t t, uint32_t *wait_us)
{
	uint32_t here = angle_us(t), best = 0;
	int found = -1;
	for (int i = 0; i < a->cache->n; i++) {
		const atx_sector_t *s = &a->cache->sec[i];
		if (s->number != number || (s->status & ATX_ST_RNF))
			continue;
		uint32_t p = pos_us(s->pos);
		uint32_t wait = p >= here ? p - here : p + ATX_REV_US - here;
		if (found < 0 || wait < best) {
			found = i;
			best = wait;
		}
	}
	*wait_us = best;
	return found;
}

// The read of one sector: the seek, the tries, the data. Returns the FDC
// status (0 = good) and moves *t on to the end of the last try; false if
// the image file can't be read.
static bool read_sector(atx_t *a, uint32_t sector, uint8_t *buf, uint64_t *t, uint8_t *fdc)
{
	uint8_t track = (sector - 1) / a->spt;
	uint8_t number = (sector - 1) % a->spt + 1;
	if (!load_track(a, track))
		return false;
	if (track != a->head) {
		uint32_t steps = track > a->head ? track - a->head : a->head - track;
		*t += steps * ATX_STEP_US + ATX_SETTLE_US;
		a->head = track;
	}
	uint32_t sector_us = a->density ? ATX_SECTOR_MFM_US : ATX_SECTOR_FM_US;
	*fdc = ATX_ST_RNF;
	for (int try = 0; try < ATX_TRIES; try++) {
		uint32_t wait;
		int i = next_sector(a, number, *t, &wait);
		a->cache->last_index = i;
		if (i < 0) {	// no such sector: the FDC watches the track go by
			*fdc = ATX_ST_RNF;
			*t += (uint64_t)ATX_RNF_REVS * ATX_REV_US;
			continue;
		}
		const atx_sector_t *s = &a->cache->sec[i];
		*t += wait + sector_us;
		if (a->read(a->ctx, s->data, buf, a->sector_size))
			return false;
		if (s->weak < a->sector_size)
			for (uint32_t k = s->weak; k < a->sector_size; k++)
				buf[k] = (uint8_t)rnd(a);
		*fdc = s->status & ATX_ST_FDC_MASK;
		if (!*fdc)
			break;
	}
	return true;
}

uint8_t atx_command(atx_t *a, uint8_t unit, const uint8_t cfb[4], uint8_t *buf,
	uint64_t now_us, uint64_t *done_us, bool *has_data)
{
	uint8_t cmd = cfb[1];
	uint32_t sector = cfb[2] | (cfb[3] << 8);
	uint64_t t = now_us + ATX_CMD_US;
	*done_us = now_us;
	*has_data = false;
	if (cfb[0] != SIO_DEVICE_D1 + unit)
		return SIO_TIMEOUT;

	switch (cmd) {
	case 0x52: {	// 'R' read sector
		if (sector < 1 || sector > atx_num_sectors(a))
			return SIO_NAK;
		uint8_t fdc;
		a->rnd ^= (uint32_t)now_us;
		if (!a->rnd)
			a->rnd = 1;
		if (!read_sector(a, sector, buf, &t, &fdc)) {
			a->fdc = ATX_ST_RNF;
			a->failed = true;
			return SIO_DEVICE_ERROR;
		}
		a->fdc = fdc;
		a->failed = fdc != 0;
		// 'C' or 'E', then the data frame and its checksum: the first 128
		// bytes of sectors 1-3 on double density, as on any drive
		uint32_t bytes = sector <= 3 ? 128 : a->sector_size;
		*done_us = t + ATX_ANSWER_US + (uint64_t)(bytes + 2) * ATX_BYTE_US;
		*has_data = true;
		return fdc ? SIO_DEVICE_ERROR : SIO_OK;
	}

	case 0x50:	// 'P' put sector
	case 0x57:	// 'W' write sector: the disk is write-protected
	case 0x21:	// '!' format
	case 0x22:	// '"' format enhanced density
		if ((cmd == 0x50 || cmd == 0x57) && (sector < 1 || sector > atx_num_sectors(a)))
			return SIO_NAK;
		a->failed = true;
		return SIO_DEVICE_ERROR;

	case 0x53:	// 'S' status: drive, FDC (inverted), format timeout, unused
		buf[0] = 0x10 | 0x08			// motor on, write protected
			| (a->failed ? 0x04 : 0)
			| (a->density == 2 ? 0x20 : 0)
			| (a->density == 1 ? 0x80 : 0);
		buf[1] = (uint8_t)~a->fdc;
		buf[2] = 0xE0;
		buf[3] = 0x00;
		*done_us = t + ATX_ANSWER_US + 6 * ATX_BYTE_US;
		return SIO_OK;

	default:	// PERCOM and the rest: an 810
		return SIO_NAK;
	}
}
