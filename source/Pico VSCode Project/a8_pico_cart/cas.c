/**
 * CAS files: the chunks, the records and the boot file (cas.h).
 */

#include <string.h>
#include "cas.h"
#include "atr_sio.h"

uint8_t cas_checksum(const uint8_t *p, uint32_t n)
{
	uint32_t sum = 0;
	for (uint32_t i = 0; i < n; i++) {
		sum += p[i];
		sum = (sum & 0xFF) + (sum >> 8);
	}
	return (uint8_t)sum;
}

// The chunk at c->pos: its type, length and where its bytes are; false at
// the file's end, for a chunk that runs past it, or if the file can't be
// read (*err)
static bool chunk_at(const cas_t *c, uint32_t pos, uint8_t type[4], uint32_t *len, bool *err)
{
	uint8_t h[CAS_CHUNK_HEADER];
	*err = false;
	if (pos > c->bytes || c->bytes - pos < CAS_CHUNK_HEADER)
		return false;
	if (c->read(c->ctx, pos, h, sizeof(h))) {
		*err = true;
		return false;
	}
	memcpy(type, h, 4);
	*len = h[4] | h[5] << 8;
	if (*len > c->bytes - pos - CAS_CHUNK_HEADER) {
		*err = true;
		return false;
	}
	return true;
}

int cas_mount(cas_t *c, cas_read_fn read, void *ctx, uint32_t file_bytes)
{
	uint8_t type[4];
	uint32_t len, pos = 0;
	bool err;
	memset(c, 0, sizeof(*c));
	c->read = read;
	c->ctx = ctx;
	c->bytes = file_bytes;
	if (!chunk_at(c, 0, type, &len, &err) || memcmp(type, "FUJI", 4) != 0)
		return CAS_NOT_CAS;
	while (chunk_at(c, pos, type, &len, &err)) {
		if (memcmp(type, "fsk ", 4) == 0 || memcmp(type, "pwm", 3) == 0)
			return CAS_TURBO;
		if (memcmp(type, "data", 4) == 0 && len > 0)
			c->records++;
		pos += CAS_CHUNK_HEADER + len;
	}
	if (err)
		return CAS_NOT_CAS;
	return c->records ? CAS_OK : CAS_NO_DATA;
}

uint8_t cas_read_record(cas_t *c, uint32_t n, uint8_t *buf, bool *has_data)
{
	uint8_t type[4];
	uint32_t len;
	bool err;
	*has_data = false;
	while (chunk_at(c, c->pos, type, &len, &err)) {
		uint32_t data = c->pos + CAS_CHUNK_HEADER;
		c->pos = data + len;
		if (memcmp(type, "data", 4) != 0 || len == 0)
			continue;
		c->served++;
		if (n == 0 || n > CAS_MAX_RECORD || len != n + 1)
			return SIO_TIMEOUT;
		if (c->read(c->ctx, data, buf, len))
			return SIO_DEVICE_ERROR;
		if (cas_checksum(buf, n) != buf[n]) {
			*has_data = true;
			return SIO_CHECKSUM_ERROR;
		}
		return SIO_OK;
	}
	return err ? SIO_DEVICE_ERROR : SIO_TIMEOUT;
}

uint32_t cas_boot(cas_t *c, uint8_t *out, int *bad)
{
	uint8_t r[CAS_BOOT_RECORD + 1];
	bool data;
	uint32_t n = 1;
	for (uint32_t i = 0; i < n; i++) {
		*bad = (int)i + 1;
		if (cas_read_record(c, CAS_BOOT_RECORD, r, &data) != SIO_OK || r[2] == CAS_EOF)
			return 0;
		if (i == 0)
			n = r[4] ? r[4] : 256;
		memcpy(out + 128 * i, r + 3, 128);
	}
	return n * 128;
}
