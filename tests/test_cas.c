/*
 * Host unit tests for cas.c: CAS files' chunks, records and two parts, on
 * files made here (no file of anyone's). Given CAS files as arguments
 * (`test_cas A.cas B.cas`), it checks what cas_next hands out of each
 * against the file's own records, and prints the boot header.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cas.h"
#include "atr_sio.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct {
	uint8_t data[65536];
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

// one of the OS's records with these 128 data bytes
static void record_of(tape_t *t, uint8_t control, const uint8_t *data, int spoil)
{
	uint8_t r[132];
	r[0] = r[1] = 0x55;
	r[2] = control;
	memcpy(r + 3, data, 128);
	r[131] = cas_checksum(r, 131) ^ (spoil ? 1 : 0);
	chunk(t, "data", 250, r, 132);
}

// a boot file of n records (NREC in the header: nrec) loading at $0800
// with its init at $0D7E: record i's data bytes are 3i + k, but the first
// record's first six are the header; record spoil_at has a wrong sum,
// eof_at is the end-of-file record (1 = the first, 0 = none)
static void boot_tape(tape_t *t, int n, uint8_t nrec, int spoil_at, int eof_at)
{
	start(t);
	for (int i = 0; i < n; i++) {
		uint8_t d[128];
		for (int k = 0; k < 128; k++)
			d[k] = (uint8_t)(3 * i + k);
		if (i == 0) {
			const uint8_t h[6] = { 0, nrec, 0x00, 0x08, 0x7E, 0x0D };
			memcpy(d, h, 6);
		}
		record_of(t, i + 1 == eof_at ? CAS_EOF : 0xFC, d, i + 1 == spoil_at);
	}
}

// Part 1 handed out: n records' 128 data bytes, each to its place from
// LOAD on, then the record after them (control; 0: none) for the C: handler's
// buffer at $03FD, CAS_PART1_END
static bool part1_ok(cas_t *c, int n, uint8_t control)
{
	uint8_t buf[CAS_MAX_RECORD + 1];
	uint16_t at, len;
	bool data;
	for (int i = 0; i < n; i++) {
		at = 0x3FD, len = 131;	// (what the 6502 asks for doesn't count in part 1)
		if (cas_next(c, buf, &at, &len, &data) != SIO_OK || data || at != 0x0800 + 128 * i || len != 128)
			return false;
		for (int k = i ? 0 : 6; k < 128; k++)
			if (buf[k] != (uint8_t)(3 * i + k))
				return false;
	}
	return cas_next(c, buf, &at, &len, &data) == CAS_PART1_END && data == !!control && (!data || (at == 0x3FD && len == 131 && buf[2] == control));
}

// A real CAS file: what cas_next hands out, against the file's own 'data' chunks
static int real_file(const char *path, tape_t *t)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		printf("FAIL %s: can't open\n", path);
		return 1;
	}
	memset(t, 0, sizeof(*t));
	t->bytes = (uint32_t)fread(t->data, 1, sizeof(t->data), f);
	fclose(f);
	cas_t c;
	int bad = 0;
	uint8_t buf[CAS_MAX_RECORD + 1];
	if (cas_mount(&c, tape_read, t, t->bytes) != CAS_OK || !cas_boot(&c, buf, &bad)) {
		printf("FAIL %s: doesn't mount, or boot record %d is bad\n", path, bad);
		return 1;
	}
	// the records as the file has them
	static const uint8_t *rec[4096];
	int n = 0;
	for (uint32_t pos = 0; pos + 8 <= t->bytes && n < 4096; ) {
		const uint8_t *p = t->data + pos;
		uint32_t len = p[4] | p[5] << 8;
		if (memcmp(p, "data", 4) == 0 && len)
			rec[n++] = p + 8;
		pos += 8 + len;
	}
	int nrec = rec[0][4] ? rec[0][4] : 256, load = rec[0][5] | rec[0][6] << 8, i;
	uint16_t at, len;
	bool data, ok = true;
	for (i = 0; ok && i < nrec; i++)
		ok = cas_next(&c, buf, &at, &len, &data) == SIO_OK && at == load + 128 * i && len == 128 && !memcmp(buf, rec[i] + 3, 128);
	ok = ok && cas_next(&c, buf, &at, &len, &data) == CAS_PART1_END && data && at == 0x3FD && len == 131 && !memcmp(buf, rec[i], 131);
	for (i++; ok && i < n; i++)
		at = 0x3FD, len = 131, ok = cas_next(&c, buf, &at, &len, &data) == SIO_OK && at == 0x3FD && len == 131 && !memcmp(buf, rec[i], 131);
	ok = ok && cas_next(&c, buf, &at, &len, &data) == SIO_TIMEOUT;
	printf("%s %s: NREC %d, LOAD $%04X, INIT $%02X%02X, %d records\n", ok ? "ok  " : "FAIL", path, rec[0][4], load, rec[0][8], rec[0][7], n);
	return !ok;
}

int main(int argc, char **argv)
{
	static tape_t t;
	static uint8_t buf[CAS_MAX_RECORD + 1];
	uint16_t at, len;
	cas_t c;
	bool has_data;
	int bad;

	if (argc > 1) {
		int f = 0;
		for (int i = 1; i < argc; i++)
			f += real_file(argv[i], &t);
		return f != 0;
	}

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

	// two parts: part 1 stops after NREC + 1 records, the end-of-file record
	// the last (for the C: handler); the next one is part 2's first
	boot_tape(&t, 5, 5, 0, 0);
	record(&t, CAS_EOF, 0, 0);
	record(&t, 0xFC, 77, 0);
	record(&t, CAS_EOF, 78, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && cas_boot(&c, buf, &bad), "a boot tape");
	CHECK(!cas_over(&c), "not over");
	CHECK(c.served == 0 && c.boot[1] == 5 && c.boot[3] == 0x08 && c.boot[4] == 0x7E, "rewound, its header kept");
	CHECK(part1_ok(&c, 5, CAS_EOF) && c.served == 6, "part 1: five records and the one after them, %u", c.served);
	CHECK(!cas_over(&c), "part 2 to come");
	at = 0x3FD, len = 131;
	CHECK(cas_next(&c, buf, &at, &len, &has_data) == SIO_OK && is_record(buf, 0xFC, 77) && at == 0x3FD && len == 131, "part 2's first, whole, where the program wants it");
	CHECK(cas_over(&c) && c.served + 1 == c.records, "only an end-of-file record left: over, and the tape not moved");
	CHECK(cas_next(&c, buf, &at, &len, &has_data) == SIO_OK && is_record(buf, CAS_EOF, 78) && c.served == c.records, "its end-of-file record, the tape's last");
	CHECK(cas_over(&c), "at its end: over");
	CHECK(cas_next(&c, buf, &at, &len, &has_data) == SIO_TIMEOUT && !has_data, "the tape's end");
	// part 2's records have the length the program asks for, and its sum's errors
	boot_tape(&t, 1, 1, 0, 0);
	record(&t, CAS_EOF, 0, 0);
	chunk(&t, "data", 100, own, 41);
	record(&t, 0xFC, 3, 1);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && cas_boot(&c, buf, &bad) && part1_ok(&c, 1, CAS_EOF), "a one-record part 1");
	len = 40;
	CHECK(cas_next(&c, buf, &at, &len, &has_data) == SIO_OK && !memcmp(buf, own, 40), "a short record");
	len = 131;
	CHECK(cas_next(&c, buf, &at, &len, &has_data) == SIO_CHECKSUM_ERROR && has_data && is_record(buf, 0xFC, 3), "a wrong sum: the bytes all the same");
	// NREC fewer than the records, no end-of-file record: the OS reads the one after all the same
	boot_tape(&t, 6, 2, 0, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && cas_boot(&c, buf, &bad) && part1_ok(&c, 2, 0xFC) && c.served == 3, "NREC 2 of six records");
	// one part, and the tape ends with it
	boot_tape(&t, 2, 2, 0, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && cas_boot(&c, buf, &bad) && part1_ok(&c, 2, 0), "no record after part 1");
	// what the C: handler has of the record after part 1, with the header: BPTR, FTYPE, FEOF, BLIM (test_tape: the OS's own)
	static const struct { uint8_t control, spoil, want[4]; } after[] = {
		{ 0xFC, 0, { 1, 0x80, 0, 128 } }, { 0xFA, 0, { 1, 0x80, 0, 50 } }, { CAS_EOF, 0, { 0, 0x80, 0xFF, 128 } }, { CAS_EOF, 1, { 1, 0x80, 0, 128 } } };
	for (int i = 0; i < 4; i++) {
		boot_tape(&t, 1, 1, 0, 0);
		record(&t, after[i].control, (uint8_t)(50 - 127), after[i].spoil);
		CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && cas_boot(&c, buf, &bad) && !memcmp(c.boot + 6, after[i].want, 4) && part1_ok(&c, 1, after[i].control), "a $%02X record after part 1%s", after[i].control, after[i].spoil ? ", its sum wrong" : "");
	}
	// NREC 0: 256 records, as the OS counts
	boot_tape(&t, 256, 0, 0, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && cas_boot(&c, buf, &bad) && part1_ok(&c, 256, 0), "NREC 0: 256 records");
	// a file with fewer than NREC: the first one missing
	boot_tape(&t, 3, 4, 0, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && !cas_boot(&c, buf, &bad) && bad == 4, "NREC 4 of three records: record 4, got %d", bad);
	// a wrong sum, an end-of-file record, a record of another length: refused
	boot_tape(&t, 4, 4, 2, 0);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && !cas_boot(&c, buf, &bad) && bad == 2, "a wrong sum in record 2, got %d", bad);
	boot_tape(&t, 4, 4, 0, 3);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && !cas_boot(&c, buf, &bad) && bad == 3, "the end-of-file record as record 3, got %d", bad);
	boot_tape(&t, 1, 2, 0, 0);
	chunk(&t, "data", 100, own, 41);
	CHECK(cas_mount(&c, tape_read, &t, t.bytes) == CAS_OK && !cas_boot(&c, buf, &bad) && bad == 2, "a record of 40 bytes as record 2, got %d", bad);

	if (fails) {
		printf("test_cas: %d FAILED\n", fails);
		return 1;
	}
	printf("test_cas: all tests passed\n");
	return 0;
}
