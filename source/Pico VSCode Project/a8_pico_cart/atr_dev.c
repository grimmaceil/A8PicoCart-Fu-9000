/**
 * The 400/800 ATR mode's drive list and printer (atr_dev.h).
 */

#include <string.h>
#include "atr_dev.h"
#include "atr_sio.h"

static void search_reset(atr_drives_t *d);

void atr_drives_init(atr_drives_t *d, unsigned disks)
{
	if (disks < 1)
		disks = 1;
	if (disks > ATR_MAX_DISKS)
		disks = ATR_MAX_DISKS;
	d->disks = (uint8_t)disks;
	d->n = (uint8_t)(disks < ATR_MAX_DRIVES ? disks : ATR_MAX_DRIVES);
	for (unsigned i = 0; i < ATR_MAX_DRIVES; i++)
		d->image[i] = (uint8_t)i;
	// as if held: the key must be seen up once before it swaps
	d->select_held = true;
	search_reset(d);
	for (unsigned i = 0; i < ATR_MAX_DISKS; i++) {
		d->dir_end[i] = 0;
		d->dir_known[i] = false;
	}
}

// D1: gets the list's next disk, the first after the last; D2:-D4: keep theirs
static void drives_rotate(atr_drives_t *d)
{
	d->image[0] = (uint8_t)((d->image[0] + 1) % d->disks);
}

int atr_drives_unit(const atr_drives_t *d, uint8_t device)
{
	if (device < SIO_DEVICE_D1 || device >= SIO_DEVICE_D1 + d->n)
		return -1;
	return device - SIO_DEVICE_D1;
}

bool atr_drives_command(atr_drives_t *d, uint8_t device, uint8_t go)
{
	if (device != SIO_DEVICE_D1 || !(go & ATR_GO_NEW))
		return false;
	bool held = !(go & ATR_GO_SELECT);
	bool swap = held && !d->select_held && d->disks > 1;
	d->select_held = held;
	if (swap) {
		drives_rotate(d);
		search_reset(d);	// another disk in D1:: nothing seen of it yet
	}
	return swap;
}

uint16_t atr_dos2_dir_end(const atr_disk_t *disk)
{
	uint8_t sec[128];
	if ((disk->sector_size != 128 && disk->sector_size != 256) || disk->num_sectors < DOS2_DIR_LAST)
		return 0;
	if (!disk->read_page || disk->read_page(disk->ctx, DOS2_VTOC_SECTOR, 0, sec) != 0)
		return 0;
	uint32_t total = sec[1] | sec[2] << 8, unused = sec[3] | sec[4] << 8;
	if (sec[0] < 1 || sec[0] > 34 || total < 1 || total > disk->num_sectors || unused > total)
		return 0;
	for (uint16_t s = DOS2_DIR_FIRST; s <= DOS2_DIR_LAST; s++) {
		if (disk->read_page(disk->ctx, s, 0, sec) != 0)
			return 0;
		for (unsigned e = 0; e < 128; e += 16) {
			if (sec[e] == 0)
				return s;
			if (sec[e] & 0x08)
				return 0;
		}
	}
	return DOS2_DIR_LAST;
}

// the directory's end on image i (0: no DOS 2 directory)
static uint16_t drives_dir_end(atr_drives_t *d, unsigned i, const atr_disk_t disks[])
{
	if (!d->dir_known[i]) {
		d->dir_end[i] = atr_dos2_dir_end(&disks[i]);
		d->dir_known[i] = true;
	}
	return d->dir_end[i];
}

// What a disk has in a sector (all of it: 128 bytes of sectors 1-3, else the
// image's sector size)
enum { SECTOR_NONE, SECTOR_EMPTY, SECTOR_DATA };	// not on the disk or not readable; every byte zero; anything else

static int sector_state(const atr_disk_t *disk, uint16_t sector)
{
	uint8_t page[128];
	if (sector < 1 || sector > disk->num_sectors || !disk->read_page)
		return SECTOR_NONE;
	unsigned pages = atr_sector_bytes(disk, sector) / 128;
	for (unsigned p = 0; p < pages; p++) {
		if (disk->read_page(disk->ctx, sector, (uint8_t)p, page) != 0)
			return SECTOR_NONE;
		for (unsigned i = 0; i < sizeof(page); i++)
			if (page[i])
				return SECTOR_DATA;
	}
	return SECTOR_EMPTY;
}

// nothing seen of D1: so far
static void search_reset(atr_drives_t *d)
{
	d->timed = false;
	d->burst = d->prev_burst = (atr_burst_t){ 0, 0, false };
	d->search = d->search_end = 0;
}

bool atr_drives_search(atr_drives_t *d, const uint8_t cfb[4], const atr_disk_t disks[], uint32_t now_ms)
{
	int unit = atr_drives_unit(d, cfb[0]);
	if (unit < 0)
		return false;
	uint8_t cmd = cfb[1];
	uint16_t sector = cfb[2] | cfb[3] << 8;
	// a changed directory: look at it again when it's next needed
	if (cmd == 0x21 || cmd == 0x22
		|| ((cmd == 0x50 || cmd == 0x57) && sector >= DOS2_VTOC_SECTOR && sector <= DOS2_DIR_LAST))
		d->dir_known[d->image[unit]] = false;
	if (unit != 0 || cmd == 0x53 || cmd == 0x4E || d->disks < 2)
		return false;
	// the burst this command is in
	bool after_pause = d->timed && (uint32_t)(now_ms - d->last_ms) >= ATR_FLIP_GAP_MS;
	if (!d->timed || after_pause) {
		d->prev_burst = d->burst;
		d->burst = (atr_burst_t){ 0, 0, false };
	}
	d->timed = true;
	d->last_ms = now_ms;
	if (cmd != 0x52) {
		d->burst.other = true;
		d->search = 0;
		return false;
	}
	uint16_t end = drives_dir_end(d, d->image[0], disks);
	unsigned flip = 0;	// disks to move on by
	if (end)	// a whole search, and now the next
		flip = sector == DOS2_DIR_FIRST && d->search != 0 && d->search == d->search_end;
	else {
		// a probe, a pause, and the same again
		flip = d->burst.reads == 0 && !d->burst.other && !d->prev_burst.other && d->prev_burst.reads >= 1
			&& d->prev_burst.reads <= ATR_FLIP_MAX_READS && d->prev_burst.first == sector;
		// or, after a pause, a sector this disk has nothing in: on to the
		// first disk that has, in D1:'s order
		if (!flip && after_pause && sector_state(&disks[d->image[0]], sector) == SECTOR_EMPTY)
			for (unsigned k = 1; k < d->disks; k++)
				if (sector_state(&disks[(d->image[0] + k) % d->disks], sector) == SECTOR_DATA) {
					flip = k;
					break;
				}
	}
	if (flip) {
		for (unsigned k = 0; k < flip; k++)
			drives_rotate(d);
		search_reset(d);
		d->timed = true;
		end = drives_dir_end(d, d->image[0], disks);
	}
	if (end && sector == DOS2_DIR_FIRST) {
		d->search = sector;
		d->search_end = end;
	}
	else if (end && d->search != 0 && d->search < d->search_end && sector == d->search + 1)
		d->search = sector;
	else
		d->search = 0;
	if (d->burst.reads == 0)
		d->burst.first = sector;
	if (d->burst.reads < 255)
		d->burst.reads++;
	return flip != 0;
}

size_t atr_prn_text(const uint8_t *rec, size_t n, char *out)
{
	size_t len = 0;
	for (size_t i = 0; i < n; i++) {
		uint8_t c = rec[i];
		if (c == 0x9B) {	// EOL: the line's end, the rest is padding
			out[len++] = '\r';
			out[len++] = '\n';
			break;
		}
		c &= 0x7F;			// inverse video
		if (c == 0x7F)
			c = '\t';
		else if (c < 0x20)
			c = '.';
		out[len++] = (char)c;
	}
	return len;
}

uint8_t atr_prn_command(const uint8_t cfb[4], uint8_t *buf, size_t n, char *text, size_t *text_len)
{
	*text_len = 0;
	if (cfb[0] != SIO_DEVICE_PRINTER)
		return SIO_TIMEOUT;
	switch (cfb[1]) {
	case 0x57:	// 'W' write a record (AUX1: 'N' normal, 'S' sideways, 'D' double width)
		*text_len = atr_prn_text(buf, n, text);
		return SIO_OK;

	case 0x53:	// 'S' status: flags, unused, timeout (s), unused
		buf[0] = 0;
		buf[1] = 0;
		buf[2] = 30;
		buf[3] = 0;
		return SIO_OK;

	default:
		return SIO_NAK;
	}
}

// ---- the print files ----

static int upper(int c)
{
	return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

int atr_prn_file_number(const char *name)
{
	static const char pre[] = "TEXTFILE", ext[] = ".TXT";
	int n = 0;
	for (size_t i = 0; i < sizeof(pre) - 1; i++)
		if (upper((unsigned char)*name++) != pre[i])
			return -1;
	for (int i = 0; i < 4; i++, name++) {
		if (*name < '0' || *name > '9')
			return -1;
		n = n * 10 + (*name - '0');
	}
	for (size_t i = 0; i < sizeof(ext) - 1; i++)
		if (upper((unsigned char)*name++) != ext[i])
			return -1;
	return *name ? -1 : n;
}

void atr_prn_file_path(unsigned n, char *out)
{
	static const char pre[] = ATR_PRN_DIR "/TEXTFILE", ext[] = ".TXT";
	memcpy(out, pre, sizeof(pre) - 1);
	out += sizeof(pre) - 1;
	for (unsigned d = 1000; d; d /= 10)
		*out++ = (char)('0' + n / d % 10);
	memcpy(out, ext, sizeof(ext));
}

void atr_prn_scan_init(atr_prn_scan_t *s)
{
	memset(s, 0, sizeof(*s));
}

void atr_prn_scan_name(atr_prn_scan_t *s, const char *name)
{
	int n = atr_prn_file_number(name);
	if (n < 0)
		return;
	s->used[n >> 3] |= (uint8_t)(1u << (n & 7));
	if (!s->any || n > s->highest)
		s->highest = (uint16_t)n;
	s->any = true;
}

unsigned atr_prn_scan_next(const atr_prn_scan_t *s)
{
	if (!s->any)
		return 1;
	if (s->highest < ATR_PRN_FILE_MAX)
		return s->highest + 1u;
	for (unsigned n = 1; n <= ATR_PRN_FILE_MAX; n++)
		if (!(s->used[n >> 3] & (1u << (n & 7))))
			return n;
	return 0;
}

bool atr_prn_new_file(bool printed, uint32_t last_ms, uint32_t now_ms)
{
	return !printed || (uint32_t)(now_ms - last_ms) >= ATR_PRN_NEW_FILE_MS;
}
