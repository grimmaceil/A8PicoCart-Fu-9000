/**
 * The 400/800 ATR mode's drive list and printer (atr_dev.h).
 */

#include <string.h>
#include "atr_dev.h"
#include "atr_sio.h"

void atr_drives_init(atr_drives_t *d, unsigned n)
{
	if (n < 1)
		n = 1;
	if (n > ATR_MAX_DRIVES)
		n = ATR_MAX_DRIVES;
	d->n = (uint8_t)n;
	for (unsigned i = 0; i < ATR_MAX_DRIVES; i++)
		d->image[i] = (uint8_t)i;
	// as if held: the key must be seen up once before it swaps
	d->select_held = true;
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
	bool swap = held && !d->select_held && d->n > 1;
	d->select_held = held;
	if (swap) {
		uint8_t first = d->image[0];
		for (unsigned i = 0; i + 1 < d->n; i++)
			d->image[i] = d->image[i + 1];
		d->image[d->n - 1] = first;
	}
	return swap;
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

void atr_prn_name(unsigned number, char out[13])
{
	memcpy(out, "PRINT000.TXT", 13);
	out[5] = (char)('0' + number / 100 % 10);
	out[6] = (char)('0' + number / 10 % 10);
	out[7] = (char)('0' + number % 10);
}

unsigned atr_prn_number(const char *name)
{
	static const char pattern[] = "PRINT###.TXT";
	unsigned number = 0;
	for (unsigned i = 0; i < sizeof(pattern); i++) {	// (with the 0 at the end)
		char c = name[i];
		if (pattern[i] == '#') {
			if (c < '0' || c > '9')
				return 0;
			number = number * 10 + (unsigned)(c - '0');
		}
		else {
			if (c >= 'a' && c <= 'z')
				c = (char)(c - 'a' + 'A');
			if (c != pattern[i])
				return 0;
		}
	}
	return number;
}

void atr_prn_numbers_add(atr_prn_numbers_t *s, const char *name)
{
	unsigned number = atr_prn_number(name);
	if (number)
		s->used[number >> 3] |= (uint8_t)(1u << (number & 7));
}

unsigned atr_prn_numbers_free(const atr_prn_numbers_t *s)
{
	for (unsigned number = 1; number <= 999; number++)
		if (!(s->used[number >> 3] & (1u << (number & 7))))
			return number;
	return 0;
}
