/*
 * Host unit tests for cas.c: CAS cassette images' chunks and records, on
 * tapes made here (no file of anyone's).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cas.h"
#include "atr_sio.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct {
	uint8_t data[8192];
	uint32_t bytes;
	int fail;
} tape_t;

static int tape_read(void *ctx, uint32_t off, void *buf, uint32_t n)
{
	tape_t *t = ctx;
	if (t->fail || off > t->bytes || n > t->bytes - off)
		return 1;
	memcpy(buf, t->data + off, n);
	return 0;
}

static void chunk(tape_t *t, const char *type, uint16_t aux, const uint8_t *data, uint16_t len)
{
	uint8_t *p = t->data + t->bytes;
	memcpy(p, type, 4);
	p[4] = len & 0xFF; p[5] = len >> 8;
	p[6] = aux & 0xFF; p[7] = aux >> 8;
	if (len)
		memcpy(p + 8, data, len);
	t->bytes += 8 + len;
}

// one of the OS's records: $55 $55, the control byte, 128 bytes of
// seed + i, the checksum
static void record(tape_t *t, uint8_t control, uint8_t seed, int spoil)
{
	uint8_t r[132];
	r[0] = r[1] = 0x55;
	r[2] = control;
	for (int i = 0; i < 128; i++)
		r[3 + i] = (uint8_t)(seed + i);
	r[131] = cas_checksum(r, 131) ^ (spoil ? 1 : 0);
	chunk(t, "data", 250, r, 132);
}

static void start(tape_t *t)
{
	memset(t, 0, sizeof(*t));
	chunk(t, "FUJI", 0, (const uint8_t *)"a test tape", 11);
	chunk(t, "baud", 600, NULL, 0);
}

static bool is_record(const uint8_t *buf, uint8_t control, uint8_t seed)
{
	if (buf[0] != 0x55 || buf[1] != 0x55 || buf[2] != control)
		return false;
	for (int i = 0; i < 128; i++)
		if (buf[3 + i] != (uint8_t)(seed + i))
			return false;
	return true;
}

int main(void)
{
	static tape_t t;
	static uint8_t buf[CAS_MAX_RECORD + 1];
	cas_t c;
	bool has_data;

	// SIO's checksum: the carry comes round
	uint8_t s1[] = { 0xFF, 0x01 }, s2[] = { 0x55, 0x55 }, s3[] = { 0xFF, 0xFF, 0xFF };
	CHECK(cas_checksum(s1, 2) == 0x01, "$FF + $01 = $01 with the carry brought round, got $%02X", cas_checksum(s1, 2));
	CHECK(cas_checksum(s2, 2) == 0xAA, "$55 + $55 = $AA");
	CHECK(cas_checksum(s3, 3) == 0xFF, "$FF three times = $FF, got $%02X", cas_checksum(s3, 3));
	CHECK(cas_checksum(s3, 0) == 0, "of nothing: 0");

	// a tape of three records and the end-of-file record, with a baud
	// chunk in the middle
	start(&t);
	record(&t, 0xFC, 10, 0);
	record(&t, 0xFC, 20, 0);
	chunk(&t, "baud", 620, NULL, 0);
	record(&t, 0xFA, 30, 0);
	record(&t, 0xFE, 0, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && c.records == 4, "a plain tape mounts, %u records", c.records);
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFC, 10), "record 1");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFC, 20), "record 2");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFA, 30), "record 3, after the baud chunk");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFE, 0), "the end-of-file record");
	CHECK(c.served == 4, "four served");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_TIMEOUT && !has_data, "the tape's end: a timeout");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_TIMEOUT, "... and again");
	// mounting again rewinds
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK, "mount again");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFC, 10), "record 1 again");

	// a wrong checksum: $8F, the bytes delivered; the tape goes on
	start(&t);
	record(&t, 0xFC, 1, 1);
	record(&t, 0xFC, 2, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK, "mounts");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_CHECKSUM_ERROR && has_data && is_record(buf, 0xFC, 1), "a record with a wrong checksum");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFC, 2), "the record after it");

	// lengths: a program's own record of 40 bytes read with DBYT 40; the
	// OS's record asked for with another length; none over 512
	start(&t);
	uint8_t own[513];
	for (int i = 0; i < 512; i++)
		own[i] = (uint8_t)(i * 3);
	own[40] = cas_checksum(own, 40);
	chunk(&t, "data", 100, own, 41);
	record(&t, 0xFC, 5, 0);
	record(&t, 0xFC, 6, 0);
	own[512] = cas_checksum(own, 512);
	chunk(&t, "data", 100, own, 513);
	uint8_t big[600] = { 0 };
	chunk(&t, "data", 100, big, 600);
	chunk(&t, "data", 100, NULL, 0);	// (an empty chunk is no record)
	record(&t, 0xFC, 7, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && c.records == 6, "mounts, %u records", c.records);
	CHECK(cas_read_record(&c, 40, buf, &has_data) == SIO_OK && memcmp(buf, own, 40) == 0, "a record of 40 bytes");
	CHECK(cas_read_record(&c, 100, buf, &has_data) == SIO_TIMEOUT && !has_data, "the OS's record asked for as 100 bytes");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFC, 6), "... and the tape has moved past it");
	CHECK(cas_read_record(&c, 512, buf, &has_data) == SIO_OK && memcmp(buf, own, 512) == 0, "a record of 512 bytes");
	CHECK(cas_read_record(&c, 599, buf, &has_data) == SIO_TIMEOUT, "599 bytes: more than the trap copies");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFC, 7), "the last record, past the empty chunk");
	CHECK(cas_read_record(&c, 0, buf, &has_data) == SIO_TIMEOUT, "the end");

	// what isn't a tape the OS can read
	start(&t);
	record(&t, 0xFC, 1, 0);
	t.data[0] = 'X';
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_NOT_CAS, "no FUJI chunk first");
	t.data[0] = 'F';
	CHECK(cas_mount(&c, tape_read, &t, t.bytes - 5) == CAS_NOT_CAS, "a record cut short");
	CHECK(cas_mount(&c, tape_read, &t, 4) == CAS_NOT_CAS, "shorter than a chunk header");
	start(&t);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_NO_DATA, "no record at all");
	const char *turbo[] = { "fsk ", "pwms", "pwmc", "pwmd", "pwml" };
	for (int i = 0; i < 5; i++) {
		start(&t);
		record(&t, 0xFC, 1, 0);
		chunk(&t, turbo[i], 0, big, 6);
		record(&t, 0xFC, 2, 0);
		CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_TURBO, "a tape with a '%s' chunk is refused", turbo[i]);
	}
	// a chunk type nobody knows is passed over
	start(&t);
	chunk(&t, "note", 0, big, 20);
	record(&t, 0xFC, 9, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK, "an unknown chunk");
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_OK && is_record(buf, 0xFC, 9), "... the record after it");

	// the file fails
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK, "mounts");
	t.fail = 1;
	CHECK(cas_read_record(&c, 131, buf, &has_data) == SIO_DEVICE_ERROR, "a read while the file can't be read");
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_NOT_CAS, "a mount while it can't");
	t.fail = 0;

	if (fails) {
		printf("test_cas: %d FAILED\n", fails);
		return 1;
	}
	printf("test_cas: all tests passed\n");
	return 0;
}
