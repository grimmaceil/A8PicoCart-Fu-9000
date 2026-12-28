/**
 * CAS files: the chunks, the records and the two parts (cas.h).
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

__attribute__((noinline, noclone))	// (one body: GCC made a second for n = 131, the OS's record)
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

int cas_boot(cas_t *c, uint8_t *r, int *bad)
{
	bool data;
	int n = 1;
	for (int i = 0; i < n; i++) {
		*bad = i + 1;
		if (cas_read_record(c, CAS_BOOT_RECORD, r, &data) != SIO_OK || r[2] == CAS_EOF)
			return 0;
		if (i == 0) {
			memcpy(c->boot, r + 3, 6);
			n = r[4] ? r[4] : 256;
		}
	}
	// the one after them, as the OS's RBLOKV leaves the C: handler (OS rev. B $EFE9, XL OS $FD8D): it goes on into the
	// handler's get-byte, so BPTR is 1; $FE: 0, FEOF on; $FA: its count in BLIM; none, or a bad one: as after the last
	uint8_t *h = c->boot + 6;
	bool ok = cas_read_record(c, CAS_BOOT_RECORD, r, &data) == SIO_OK, eof = ok && r[2] == CAS_EOF;
	h[0] = !eof;
	h[1] = 0x80;
	h[2] = eof ? 0xFF : 0;
	h[3] = ok && r[2] == 0xFA ? r[130] : 128;
	c->pos = c->served = 0;
	c->left = (uint16_t)(n + 1);
	c->at = (uint16_t)(c->boot[2] | c->boot[3] << 8);
	return n;
}

uint8_t cas_next(cas_t *c, uint8_t *buf, uint16_t *dbuf, uint16_t *n, bool *has_data)
{
	if (!c->left)
		return cas_read_record(c, *n, buf, has_data);
	uint8_t s = cas_read_record(c, CAS_BOOT_RECORD, buf, has_data);	// (part 1's are good: cas_boot)
	if (!--c->left) {
		*has_data |= s == SIO_OK;
		*dbuf = CAS_BUF;
		*n = CAS_BOOT_RECORD;
		return CAS_PART1_END;
	}
	memmove(buf, buf + 3, 128);
	*dbuf = c->at;
	*n = 128;
	c->at += 128;
	return SIO_OK;
}

bool cas_over(const cas_t *c)
{
	cas_t t = *c;	// (a look ahead: the tape doesn't move)
	uint8_t r[CAS_BOOT_RECORD + 1];
	bool data;
	return c->served == c->records ||
		(c->served + 1 == c->records && cas_read_record(&t, CAS_BOOT_RECORD, r, &data) == SIO_OK && r[2] == CAS_EOF);
}
