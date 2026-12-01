/*
 * Host unit tests for atx.c: the ATX (VAPI) parser and the turning disk, on
 * the made-up image of tests/mkatx.py (its docstring says what is where).
 *
 *   test_atx prot.atx
 *
 * The times are worked out by hand from atx.h's constants: one turn is
 * 208,333 us; a header at position p (of 26042) is p * 208333 / 26042 us
 * after the index; the image's headers are 1440 units apart from 200.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "atx.h"
#include "atr_sio.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct {
	uint8_t *data;
	uint32_t bytes;
	int fail;		// reads fail while set
	uint32_t reads;
} file_t;

static int file_read(void *ctx, uint32_t off, void *buf, uint32_t n)
{
	file_t *f = ctx;
	f->reads++;
	if (f->fail || off > f->bytes || n > f->bytes - off)
		return 1;
	memcpy(buf, f->data + off, n);
	return 0;
}

static uint8_t pat(uint32_t sector, uint32_t i) { return (uint8_t)(sector * 7 + i * 13); }

static bool is_pat(const uint8_t *buf, uint32_t sector, uint32_t from, uint32_t to)
{
	for (uint32_t i = from; i < to; i++)
		if (buf[i] != pat(sector, i))
			return false;
	return true;
}

static uint8_t buf[512];
static atx_cache_t cache;

// a read of `sector` from D1: at time now
static uint8_t rd(atx_t *a, uint32_t sector, uint64_t now, uint64_t *done, bool *has_data)
{
	uint8_t cfb[4] = { 0x31, 0x52, sector & 0xFF, sector >> 8 };
	return atx_command(a, 0, cfb, buf, now, done, has_data);
}

static uint8_t cmd(atx_t *a, uint8_t c, uint32_t aux, uint64_t now)
{
	uint8_t cfb[4] = { 0x31, c, aux & 0xFF, aux >> 8 };
	uint64_t done;
	bool has_data;
	return atx_command(a, 0, cfb, buf, now, &done, &has_data);
}

#define XFER	(ATX_ANSWER_US + 130 * ATX_BYTE_US)	// 'C', 128 bytes, the checksum

static void test_made_up(file_t *f)
{
	atx_t a;
	uint64_t done;
	bool has_data;
	CHECK(atx_mount(&a, &cache, file_read, f, f->bytes), "the made-up image mounts");
	CHECK(a.density == 0 && a.spt == 18 && a.sector_size == 128 && atx_num_sectors(&a) == 720, "single density: %d %d %d", a.density, a.spt, a.sector_size);
	for (int t = 0; t < ATX_TRACKS; t++)
		CHECK(a.track_off[t] != 0, "track %d found", t);

	// ---- without timing (the drive list's auto-flip) ----
	CHECK(atx_plain_read(&a, 1, buf) == 0 && is_pat(buf, 1, 0, 128), "plain sector 1");
	CHECK(atx_plain_read(&a, 720, buf) == 0 && is_pat(buf, 720, 0, 128), "plain sector 720");
	CHECK(atx_plain_read(&a, 94, buf) == 0 && buf[0] == 0xA1 && is_pat(buf, 94, 1, 128), "plain 94: the first copy, got $%02X", buf[0]);
	CHECK(atx_plain_read(&a, 98, buf) == 0 && is_pat(buf, 98, 0, 128), "plain 98: the CRC error sector's data");
	CHECK(atx_plain_read(&a, 93, buf) != 0, "plain 93: no such sector");
	CHECK(atx_plain_read(&a, 111, buf) != 0, "plain 111: not in the list");
	CHECK(atx_plain_read(&a, 113, buf) != 0, "plain 113: no data");
	CHECK(atx_plain_read(&a, 0, buf) != 0 && atx_plain_read(&a, 721, buf) != 0, "plain: sector 0 and 721");

	// ---- a plain sector: sector 1, its header 1599 us after the index ----
	// the command 3200; the header has just gone by, so nearly a whole turn:
	// 1599 + 208333 - 3200 = 206732; the sector 9600; then the answer
	CHECK(atx_mount(&a, &cache, file_read, f, f->bytes), "mount again");
	CHECK(rd(&a, 1, 0, &done, &has_data) == SIO_OK && has_data && is_pat(buf, 1, 0, 128), "sector 1 reads");
	CHECK(done == 3200 + 206732 + 9600 + XFER, "sector 1 at time 0: done %llu, want %u", (unsigned long long)done, 3200 + 206732 + 9600 + XFER);
	CHECK(a.head == 0, "the head stays on track 0");
	// asked 100 us before the command would end at the header: no wait at all
	CHECK(rd(&a, 1, 208333 + 1599 - 3200, &done, &has_data) == SIO_OK, "sector 1 again");
	CHECK(done == 208333 + 1599 + 9600 + XFER, "sector 1 just in time: done %llu", (unsigned long long)done);
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[0] == 0x18 && buf[1] == 0xFF && buf[2] == 0xE0 && buf[3] == 0, "status after a good read: %02X %02X %02X %02X", buf[0], buf[1], buf[2], buf[3]);

	// ---- the seek, and the duplicate: sector 94 is on track 5 twice, at
	// 13119 us ($A1) and 116798 us ($B2) ----
	// 3200 + 5 * 5300 + 10000 = 39700; the next sector 4 is the second:
	// 116798 - 39700 = 77098
	CHECK(atx_mount(&a, &cache, file_read, f, f->bytes), "mount again");
	CHECK(rd(&a, 94, 0, &done, &has_data) == SIO_OK && buf[0] == 0xB2 && is_pat(buf, 94, 1, 128), "94 at time 0: the copy at 14600, got $%02X", buf[0]);
	CHECK(done == 39700 + 77098 + 9600 + XFER, "94 after a seek of 5 tracks: done %llu, want %u", (unsigned long long)done, 39700 + 77098 + 9600 + XFER);
	CHECK(a.head == 5, "the head is on track 5");
	// a program that reads it again 2 ms after SIO returned gets the other
	// copy: 195128 + 2000 + 3200 = 200328; the first comes round at 13119 +
	// 208333: 21124 later
	CHECK(done == 195128, "the first read ends at 195128");
	CHECK(rd(&a, 94, done + 2000, &done, &has_data) == SIO_OK && buf[0] == 0xA1, "94 again at once: the copy at 1640, got $%02X", buf[0]);
	CHECK(done == 200328 + 21124 + 9600 + XFER, "the second read: done %llu", (unsigned long long)done);
	// ... and so on: read back to back, the two take turns
	for (int i = 0; i < 6; i++) {
		uint8_t want = i & 1 ? 0xA1 : 0xB2;
		CHECK(rd(&a, 94, done + 2000, &done, &has_data) == SIO_OK && buf[0] == want, "94, read %d back to back: got $%02X, want $%02X", i + 3, buf[0], want);
	}
	// asked half a turn later instead, the same copy comes twice
	CHECK(rd(&a, 94, 10 * 208333 + 20000, &done, &has_data) == SIO_OK && buf[0] == 0xB2, "94 at 20 ms after an index: $%02X", buf[0]);
	CHECK(rd(&a, 94, 20 * 208333 + 20000, &done, &has_data) == SIO_OK && buf[0] == 0xB2, "94 at 20 ms after another index: $%02X", buf[0]);
	CHECK(rd(&a, 94, 30 * 208333 + 120000, &done, &has_data) == SIO_OK && buf[0] == 0xA1, "94 at 120 ms after an index: $%02X", buf[0]);

	// ---- a CRC error: sector 98, its header at 139837 us; four tries, a
	// turn apart, then 'E' and the data ----
	// 1000000 + 3200 is 169868 us after an index: 139837 + 208333 - 169868
	// = 178302 to the header, 9600 the sector, three more turns
	memset(buf, 0, sizeof(buf));
	CHECK(rd(&a, 98, 1000000, &done, &has_data) == SIO_DEVICE_ERROR, "98: a CRC error is the drive's 'E'");
	CHECK(has_data && is_pat(buf, 98, 0, 128), "98: its data comes all the same");
	CHECK(done == 1003200 + 178302 + 9600 + 3 * 208333 + XFER, "98: four tries: done %llu, want %u", (unsigned long long)done, 1003200 + 178302 + 9600 + 3 * 208333 + XFER);
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[0] == 0x1C && buf[1] == 0xF7, "status after the CRC error: %02X %02X", buf[0], buf[1]);
	// a good read clears it
	CHECK(rd(&a, 91, 2000000, &done, &has_data) == SIO_OK, "91 is good");
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[0] == 0x18 && buf[1] == 0xFF, "status after a good read again: %02X %02X", buf[0], buf[1]);

	// ---- no such sector: 93 (its place has the second 94), 111 (not in
	// the list), 113 (in the list without data): four tries of two turns ----
	CHECK(rd(&a, 93, 3000000, &done, &has_data) == SIO_DEVICE_ERROR, "93 isn't there");
	CHECK(done == 3003200 + 4 * 2 * 208333 + XFER, "93: done %llu", (unsigned long long)done);
	CHECK(rd(&a, 111, 6000000, &done, &has_data) == SIO_DEVICE_ERROR && has_data, "111 isn't there");
	CHECK(done == 6003200 + 5300 + 10000 + 4 * 2 * 208333 + XFER, "111, a track on: done %llu", (unsigned long long)done);
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[0] == 0x1C && buf[1] == 0xEF, "status after a missing sector: %02X %02X", buf[0], buf[1]);
	CHECK(rd(&a, 113, 9000000, &done, &has_data) == SIO_DEVICE_ERROR, "113 has no data");
	CHECK(done == 9003200 + 4 * 2 * 208333 + XFER, "113: done %llu", (unsigned long long)done);
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[1] == 0xEF, "status after 113: %02X", buf[1]);

	// ---- weak data: 128 from byte 64 on ----
	uint8_t first[128];
	int differ = 0;
	CHECK(rd(&a, 128, 12000000, &done, &has_data) == SIO_OK && is_pat(buf, 128, 0, 64), "128 reads, its first half as written");
	memcpy(first, buf, 128);
	for (int i = 0; i < 4; i++) {
		CHECK(rd(&a, 128, 13000000 + i * 777777, &done, &has_data) == SIO_OK && is_pat(buf, 128, 0, 64), "128 again");
		if (memcmp(first + 64, buf + 64, 64) != 0)
			differ++;
	}
	CHECK(differ == 4, "128's second half changes at every read (%d of 4 did)", differ);
	CHECK(!is_pat(first, 128, 64, 128), "128's weak bytes aren't the file's");
	// ---- a long sector and a deleted one: 'E', the data, the FDC's bits ----
	CHECK(rd(&a, 132, 17000000, &done, &has_data) == SIO_DEVICE_ERROR && has_data && is_pat(buf, 132, 0, 128), "132, a long sector");
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[1] == 0xF9, "status after the long sector: %02X", buf[1]);
	CHECK(rd(&a, 135, 19000000, &done, &has_data) == SIO_DEVICE_ERROR && has_data && is_pat(buf, 135, 0, 128), "135, deleted");
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[1] == 0xDF, "status after the deleted sector: %02X", buf[1]);

	// ---- what an ATX doesn't do ----
	CHECK(rd(&a, 1, 21000000, &done, &has_data) == SIO_OK, "1 is good");
	CHECK(cmd(&a, 0x50, 1, 0) == SIO_DEVICE_ERROR && cmd(&a, 0x57, 1, 0) == SIO_DEVICE_ERROR, "writes: the disk is write-protected");
	cmd(&a, 0x53, 0, 0);
	CHECK((buf[0] & 0x0C) == 0x0C, "status after a write: %02X", buf[0]);
	CHECK(cmd(&a, 0x21, 0, 0) == SIO_DEVICE_ERROR && cmd(&a, 0x22, 0, 0) == SIO_DEVICE_ERROR, "format");
	CHECK(cmd(&a, 0x4E, 0, 0) == SIO_NAK && cmd(&a, 0x4F, 0, 0) == SIO_NAK && cmd(&a, 0x3F, 0, 0) == SIO_NAK, "PERCOM and the high speed index: NAK");
	CHECK(cmd(&a, 0x52, 0, 0) == SIO_NAK && cmd(&a, 0x52, 721, 0) == SIO_NAK && cmd(&a, 0x50, 721, 0) == SIO_NAK, "sector 0 and 721: NAK");
	uint8_t d2[4] = { 0x32, 0x52, 1, 0 };
	CHECK(atx_command(&a, 0, d2, buf, 0, &done, &has_data) == SIO_TIMEOUT, "D2:'s frame for the disk in D1:");
	CHECK(atx_command(&a, 1, d2, buf, 0, &done, &has_data) == SIO_OK, "... and for it in D2:");

	// ---- the file fails ----
	CHECK(atx_mount(&a, &cache, file_read, f, f->bytes), "mount again");
	f->fail = 1;
	CHECK(rd(&a, 400, 0, &done, &has_data) == SIO_DEVICE_ERROR && !has_data, "a read while the file can't be read");
	CHECK(atx_plain_read(&a, 400, buf) != 0, "... and without timing");
	f->fail = 0;
	CHECK(rd(&a, 400, 0, &done, &has_data) == SIO_OK && is_pat(buf, 400, 0, 128), "... and after");

	// the track cache: sectors of one track read the list once
	f->reads = 0;
	rd(&a, 401, 0, &done, &has_data);
	rd(&a, 402, 0, &done, &has_data);
	CHECK(f->reads == 2, "two more sectors of the cached track: %u file reads, want 2", f->reads);
}

static void test_bad_files(file_t *f)
{
	atx_t a;
	uint64_t done;
	bool has_data;
	file_t g = *f;
	g.data = malloc(f->bytes);
	memcpy(g.data, f->data, f->bytes);
	g.data[0] = 'X';
	CHECK(!atx_mount(&a, &cache, file_read, &g, g.bytes), "not AT8X");
	g.data[0] = 'A';
	g.data[ATX_H_DENSITY] = 3;
	CHECK(!atx_mount(&a, &cache, file_read, &g, g.bytes), "a density the cart doesn't know");
	g.data[ATX_H_DENSITY] = 0;
	CHECK(!atx_mount(&a, &cache, file_read, &g, 40), "shorter than its header");
	CHECK(!atx_mount(&a, &cache, file_read, &g, 48 + 16), "no whole track");
	// cut in the middle of track 20: the 20 before it stand
	uint32_t cut = 0;
	CHECK(atx_mount(&a, &cache, file_read, &g, g.bytes), "whole again");
	cut = a.track_off[20] + 100;
	g.bytes = cut;
	CHECK(atx_mount(&a, &cache, file_read, &g, cut), "cut in track 20: mounts");
	CHECK(a.track_off[19] != 0 && a.track_off[20] == 0 && a.track_off[39] == 0, "... with tracks 0-19");
	CHECK(rd(&a, 19 * 18 + 1, 0, &done, &has_data) == SIO_OK, "... track 19 reads");
	CHECK(rd(&a, 20 * 18 + 1, 0, &done, &has_data) == SIO_DEVICE_ERROR, "... track 20 has no sectors");
	g.bytes = f->bytes;
	// a start offset beyond the file
	g.data[ATX_H_START] = 0xFF; g.data[ATX_H_START + 1] = 0xFF; g.data[ATX_H_START + 2] = 0xFF; g.data[ATX_H_START + 3] = 0x7F;
	CHECK(!atx_mount(&a, &cache, file_read, &g, g.bytes), "the first track beyond the file's end");
	// garbage after the header never reads outside the file
	memcpy(g.data, f->data, f->bytes);
	for (uint32_t i = 48; i < g.bytes; i++)
		g.data[i] = (uint8_t)(i * 2654435761u >> 24);
	atx_mount(&a, &cache, file_read, &g, g.bytes);
	for (uint32_t s = 1; s <= 720; s += 17)
		rd(&a, s, 0, &done, &has_data);
	// a sector whose data offset points past its track record: no data
	memcpy(g.data, f->data, f->bytes);
	CHECK(atx_mount(&a, &cache, file_read, &g, g.bytes), "whole again");
	uint32_t entry = a.track_off[0] + 32 + 8;	// track 0's first sector: number 1
	g.data[entry + 4] = 0xF0; g.data[entry + 5] = 0xFF; g.data[entry + 6] = 0x00; g.data[entry + 7] = 0x00;
	CHECK(atx_mount(&a, &cache, file_read, &g, g.bytes), "mounts");
	CHECK(rd(&a, 1, 0, &done, &has_data) == SIO_DEVICE_ERROR, "sector 1 with its data outside the record: not found");
	CHECK(rd(&a, 2, 0, &done, &has_data) == SIO_OK, "... sector 2 is fine");
	free(g.data);
}

// a double and an enhanced density image, one track with one sector, made here
static void test_densities(void)
{
	static uint8_t img[48 + 32 + 16 + 8 + 256 + 8];
	file_t f = { img, sizeof(img), 0, 0 };
	atx_t a;
	uint64_t done;
	bool has_data;
	memset(img, 0, sizeof(img));
	memcpy(img, "AT8X", 4);
	img[ATX_H_DENSITY] = 2;
	img[ATX_H_START] = 48;
	uint8_t *t = img + 48;
	t[0] = (32 + 16 + 8 + 256 + 8) & 0xFF; t[1] = (32 + 16 + 8 + 256 + 8) >> 8;
	t[ATX_T_NUMBER] = 0;
	t[ATX_T_SECTORS] = 1;
	t[ATX_T_CHUNKS] = 32;
	uint8_t *c = t + 32;
	c[0] = 16; c[4] = ATX_CHUNK_SECTORS;
	c[8] = 4;							// number 4
	c[10] = 0x10; c[11] = 0x27;			// position 10000: 79998 us
	c[12] = 32 + 16 + 8;				// its data
	c[16] = (8 + 256) & 0xFF; c[17] = (8 + 256) >> 8;
	for (int i = 0; i < 256; i++)
		c[24 + i] = (uint8_t)(i ^ 0x5A);
	CHECK(atx_mount(&a, &cache, file_read, &f, f.bytes), "a double density image mounts");
	CHECK(a.spt == 18 && a.sector_size == 256 && atx_num_sectors(&a) == 720, "double density: %d x %d", a.spt, a.sector_size);
	CHECK(rd(&a, 4, 0, &done, &has_data) == SIO_OK && buf[0] == 0x5A && buf[255] == (0xFF ^ 0x5A), "its sector 4: 256 bytes");
	// 3200, then 79998 - 3200 to the header, 6000 the sector (MFM), then
	// 'C' and 258 bytes
	CHECK(done == 79998 + 6000 + ATX_ANSWER_US + 258 * ATX_BYTE_US, "double density times: done %llu", (unsigned long long)done);
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[0] == 0x38, "double density status: %02X", buf[0]);
	// the same file as enhanced density: 26 sectors a track, 128 bytes
	img[ATX_H_DENSITY] = 1;
	CHECK(atx_mount(&a, &cache, file_read, &f, f.bytes), "an enhanced density image mounts");
	CHECK(a.spt == 26 && a.sector_size == 128 && atx_num_sectors(&a) == 1040, "enhanced density: %d x %d", a.spt, a.sector_size);
	CHECK(rd(&a, 4, 0, &done, &has_data) == SIO_OK && buf[0] == 0x5A, "its sector 4");
	CHECK(done == 79998 + 6000 + XFER, "enhanced density times: done %llu", (unsigned long long)done);
	CHECK(rd(&a, 27, 0, &done, &has_data) == SIO_DEVICE_ERROR, "sector 27 is track 1's first: not in this image");
	cmd(&a, 0x53, 0, 0);
	CHECK(buf[0] == 0x9C, "enhanced density status after an error: %02X", buf[0]);
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		printf("usage: test_atx prot.atx (tests/mkatx.py makes it)\n");
		return 2;
	}
	FILE *fp = fopen(argv[1], "rb");
	if (!fp) {
		printf("can't open %s\n", argv[1]);
		return 2;
	}
	static uint8_t data[200000];
	file_t f = { data, (uint32_t)fread(data, 1, sizeof(data), fp), 0, 0 };
	fclose(fp);
	test_made_up(&f);
	test_bad_files(&f);
	test_densities();
	if (fails) {
		printf("test_atx: %d FAILED\n", fails);
		return 1;
	}
	printf("test_atx: all tests passed\n");
	return 0;
}
