/*
 * Host unit tests for atr_sio.c, the disk drive commands of the 400/800 ATR
 * mode, on an in-memory ATR image laid out as read_atr_sector() reads one.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "atr_sio.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct {
	uint8_t *data;		// the image, without the 16-byte header
	uint32_t bytes;
	int fail_reads;		// read_page fails while set
	int formats;
} fake_t;

static uint32_t offset(const atr_disk_t *d, uint32_t sector, uint8_t page)
{
	return sector <= 3 ? (sector - 1) * 128 : 384 + (sector - 4) * d->sector_size + page * 128;
}

static atr_disk_t *cur;

static int fake_read(void *ctx, uint32_t sector, uint8_t page, uint8_t *buf)
{
	fake_t *f = ctx;
	if (f->fail_reads)
		return 2;
	memcpy(buf, f->data + offset(cur, sector, page), 128);
	return 0;
}

static int fake_write(void *ctx, uint32_t sector, uint8_t page, const uint8_t *buf)
{
	fake_t *f = ctx;
	memcpy(f->data + offset(cur, sector, page), buf, 128);
	return 0;
}

static int fake_format(void *ctx)
{
	fake_t *f = ctx;
	memset(f->data, 0, f->bytes);
	f->formats++;
	return 0;
}

static uint8_t pat(uint32_t sector, uint32_t i) { return (uint8_t)(sector * 7 + i * 13 + (sector >> 8)); }

// an image of n sectors of size bytes (1-3: 128), each filled with pat()
static atr_disk_t make(fake_t *f, uint16_t size, uint32_t n)
{
	atr_disk_t d = { .sector_size = size, .num_sectors = 0, .read_only = false, .read_page = fake_read, .write_page = fake_write, .format = fake_format, .ctx = f, .unit = 0 };
	f->bytes = n <= 3 ? n * 128 : 384 + (n - 3) * size;
	f->data = malloc(f->bytes);
	f->fail_reads = 0;
	f->formats = 0;
	d.num_sectors = atr_num_sectors(size, f->bytes);
	for (uint32_t s = 1; s <= n; s++)
		for (uint32_t i = 0; i < atr_sector_bytes(&d, s); i++)
			f->data[offset(&d, s, 0) + i] = pat(s, i);
	return d;
}

static uint8_t cmd(atr_disk_t *d, uint8_t dev, uint8_t c, uint32_t aux, uint8_t *buf)
{
	uint8_t cfb[4] = { dev, c, aux & 0xFF, aux >> 8 };
	cur = d;
	return atr_sio_command(d, cfb, buf);
}

static void test_sizes(void)
{
	CHECK(atr_num_sectors(128, 92160) == 720, "SD");
	CHECK(atr_num_sectors(128, 133120) == 1040, "ED");
	CHECK(atr_num_sectors(256, 183936) == 720, "DD");
	CHECK(atr_num_sectors(256, 384) == 3, "DD, 3 sectors");
	CHECK(atr_num_sectors(512, 384 + 512 * 10) == 13, "512-byte sectors");
	CHECK(atr_num_sectors(256, 184320) == 720, "DD, 256-byte boot sector slots");
	CHECK(atr_padded_boot(256, 184320) && !atr_padded_boot(256, 183936) && !atr_padded_boot(128, 92160)
	      && !atr_padded_boot(512, 512 * 100), "padded boot sectors by size");
}

// an image file (header and all) of a geometry, read and written through
// atr_sector_offset as atari_cart.c does
typedef struct {
	atr_geometry_t g;
	uint8_t *file;
	uint32_t bytes;
} img_t;

static int img_read(void *ctx, uint32_t sector, uint8_t page, uint8_t *buf)
{
	img_t *m = ctx;
	uint32_t at = atr_sector_offset(&m->g, sector, page);
	if (at + 128 > m->bytes)
		return 2;
	memcpy(buf, m->file + at, 128);
	return 0;
}

static int img_write(void *ctx, uint32_t sector, uint8_t page, const uint8_t *buf)
{
	img_t *m = ctx;
	uint32_t at = atr_sector_offset(&m->g, sector, page);
	if (at + 128 > m->bytes)
		return 2;
	memcpy(m->file + at, buf, 128);
	return 0;
}

static int img_format(void *ctx)
{
	img_t *m = ctx;
	memset(m->file + m->g.data_offset, 0, m->bytes - m->g.data_offset);
	return 0;
}

static atr_disk_t img_disk(img_t *m)
{
	atr_disk_t d = { .sector_size = m->g.sector_size, .num_sectors = m->g.num_sectors, .read_only = m->g.write_protected, .read_page = img_read, .write_page = img_write, .format = img_format, .ctx = m, .unit = 0 };
	return d;
}

static void put_header(uint8_t *hdr, uint16_t size, uint32_t image_bytes, uint8_t flags)
{
	memset(hdr, 0, 16);
	hdr[0] = 0x96; hdr[1] = 0x02;
	hdr[2] = (uint8_t)(image_bytes >> 4); hdr[3] = (uint8_t)(image_bytes >> 12);
	hdr[4] = (uint8_t)size; hdr[5] = (uint8_t)(size >> 8);
	hdr[6] = (uint8_t)(image_bytes >> 20);
	hdr[15] = flags;
}

// A 720 x 256 image with 256-byte boot sector slots, as an ATR or an XFD
// (head = 16 or 0): physical (sectors 1-3 at 0, $100, $200) or SIO2PC (at 0,
// $80, $100, then 384 unused bytes); sector 4 at $300 in both.
static void test_padded_boot(uint32_t head, int sio2pc)
{
	img_t m;
	uint8_t buf[1024];
	m.bytes = head + 720 * 256;
	m.file = calloc(m.bytes, 1);
	uint8_t *img = m.file + head;
	for (uint32_t s = 1; s <= 720; s++) {
		uint32_t at = s > 3 ? (s - 1) * 256 : (s - 1) * (sio2pc ? 128 : 256);
		for (uint32_t i = 0; i < (s > 3 ? 256u : 128u); i++)
			img[at + i] = pat(s, i);
	}
	if (head) {
		put_header(m.file, 256, 720 * 256, 0);
		CHECK(atr_header_geometry(m.file, m.bytes, &m.g), "ATR header");
	} else
		CHECK(atr_xfd_geometry(m.bytes, &m.g), "XFD");
	CHECK(m.g.boot_layout != ATR_BOOT_LOGICAL, "padded boot sectors seen");
	atr_set_boot_layout(&m.g, img + ATR_PAD_OFFSET);
	CHECK(m.g.boot_layout == (sio2pc ? ATR_BOOT_SIO2PC : ATR_BOOT_PHYSICAL), "boot layout %d", m.g.boot_layout);
	CHECK(m.g.data_offset == head && m.g.sector_size == 256 && m.g.num_sectors == 720, "geometry");
	CHECK(atr_sector_offset(&m.g, 1, 0) == head, "sector 1 offset");
	CHECK(atr_sector_offset(&m.g, 2, 0) == head + (sio2pc ? 0x80u : 0x100u), "sector 2 offset");
	CHECK(atr_sector_offset(&m.g, 3, 0) == head + (sio2pc ? 0x100u : 0x200u), "sector 3 offset");
	CHECK(atr_sector_offset(&m.g, 4, 0) == head + 0x300, "sector 4 offset");
	CHECK(atr_sector_offset(&m.g, 4, 1) == head + 0x380, "sector 4, second half");
	CHECK(atr_sector_offset(&m.g, 720, 1) == m.bytes - 128, "last sector ends the file");

	atr_disk_t d = img_disk(&m);
	uint32_t secs[] = { 1, 2, 3, 4, 5, 720 };
	for (unsigned k = 0; k < sizeof(secs) / sizeof(secs[0]); k++) {
		uint32_t s = secs[k], bytes = s <= 3 ? 128 : 256;
		int bad = 0;
		memset(buf, 0xEE, sizeof(buf));
		CHECK(cmd(&d, 0x31, 'R', s, buf) == SIO_OK, "read %u", s);
		for (uint32_t i = 0; i < bytes; i++)
			bad += buf[i] != pat(s, i);
		CHECK(!bad && buf[bytes] == 0xEE, "sector %u: %d wrong bytes (head %u, sio2pc %d)", s, bad, head, sio2pc);
	}
	CHECK(cmd(&d, 0x31, 'R', 721, buf) == SIO_NAK, "sector 721");
	// writes land in the same places, and nowhere else
	for (uint32_t i = 0; i < 256; i++)
		buf[i] = (uint8_t)(i * 5 + 3);
	CHECK(cmd(&d, 0x31, 'W', 2, buf) == SIO_OK && cmd(&d, 0x31, 'W', 4, buf) == SIO_OK
	      && cmd(&d, 0x31, 'W', 720, buf) == SIO_OK, "writes");
	int bad = 0;
	for (uint32_t s = 1; s <= 720; s++) {
		uint32_t at = s > 3 ? (s - 1) * 256 : (s - 1) * (sio2pc ? 128 : 256);
		int written = s == 2 || s == 4 || s == 720;
		for (uint32_t i = 0; i < (s > 3 ? 256u : 128u); i++)
			bad += img[at + i] != (written ? (uint8_t)(i * 5 + 3) : pat(s, i));
	}
	CHECK(!bad, "after writes: %d wrong bytes (head %u, sio2pc %d)", bad, head, sio2pc);
	if (head)
		CHECK(m.file[0] == 0x96 && m.file[15] == 0, "header changed");
	free(m.file);
}

static void test_geometry(void)
{
	atr_geometry_t g;
	uint8_t hdr[16];
	static const struct { uint32_t bytes; uint16_t size; uint32_t n; uint8_t layout; } xfd[] = {
		{ 92160, 128, 720, ATR_BOOT_LOGICAL },		// SD
		{ 133120, 128, 1040, ATR_BOOT_LOGICAL },	// ED
		{ 183936, 256, 720, ATR_BOOT_LOGICAL },		// DD, 128-byte boot sectors
		{ 184320, 256, 720, ATR_BOOT_PHYSICAL },	// DD, 256-byte slots
		{ 368256, 256, 1440, ATR_BOOT_LOGICAL },	// DS/DD
		{ 368640, 256, 1440, ATR_BOOT_PHYSICAL },
		{ 128 * 100, 128, 100, ATR_BOOT_LOGICAL },	// short
	};
	for (unsigned k = 0; k < sizeof(xfd) / sizeof(xfd[0]); k++) {
		CHECK(atr_xfd_geometry(xfd[k].bytes, &g), "XFD of %u bytes", xfd[k].bytes);
		CHECK(g.data_offset == 0 && g.sector_size == xfd[k].size && g.num_sectors == xfd[k].n
		      && g.boot_layout == xfd[k].layout && !g.write_protected,
		      "XFD of %u bytes: %u x %u, layout %d", xfd[k].bytes, g.num_sectors, g.sector_size, g.boot_layout);
	}
	CHECK(atr_xfd_geometry(92160, &g) && atr_sector_offset(&g, 1, 0) == 0
	      && atr_sector_offset(&g, 720, 0) == 92160 - 128, "SD XFD offsets");
	CHECK(atr_xfd_geometry(183936, &g) && atr_sector_offset(&g, 3, 0) == 256 && atr_sector_offset(&g, 4, 0) == 384
	      && atr_sector_offset(&g, 720, 1) == 183936 - 128, "DD XFD offsets");
	CHECK(!atr_xfd_geometry(92160 + 1, &g) && !atr_xfd_geometry(0, &g) && !atr_xfd_geometry(256, &g), "bad XFD sizes");

	put_header(hdr, 128, 92160, 0);
	CHECK(atr_header_geometry(hdr, 16 + 92160, &g) && g.data_offset == 16 && g.sector_size == 128
	      && g.num_sectors == 720 && g.boot_layout == ATR_BOOT_LOGICAL && !g.write_protected, "SD ATR");
	CHECK(atr_sector_offset(&g, 1, 0) == 16 && atr_sector_offset(&g, 720, 0) == 16 + 719 * 128, "SD ATR offsets");
	put_header(hdr, 256, 183936, 0);
	CHECK(atr_header_geometry(hdr, 16 + 183936, &g) && g.sector_size == 256 && g.num_sectors == 720
	      && g.boot_layout == ATR_BOOT_LOGICAL, "DD ATR");
	CHECK(atr_sector_offset(&g, 3, 0) == 16 + 256 && atr_sector_offset(&g, 4, 0) == 16 + 384
	      && atr_sector_offset(&g, 5, 1) == 16 + 384 + 256 + 128, "DD ATR offsets");
	atr_set_boot_layout(&g, hdr);	// (no padding: stays logical)
	CHECK(g.boot_layout == ATR_BOOT_LOGICAL, "logical stays");
	// write protect: bit 0 of byte 15 only (bytes 8-11 can be APE's CRC)
	put_header(hdr, 128, 92160, 1);
	CHECK(atr_header_geometry(hdr, 16 + 92160, &g) && g.write_protected, "write-protect flag");
	put_header(hdr, 128, 92160, 2);
	hdr[8] = 0x20;
	CHECK(atr_header_geometry(hdr, 16 + 92160, &g) && !g.write_protected, "other flags aren't write protect");
	// not ATRs
	put_header(hdr, 128, 92160, 0);
	hdr[0] = 0x97;
	CHECK(!atr_header_geometry(hdr, 16 + 92160, &g), "bad signature");
	put_header(hdr, 100, 92160, 0);
	CHECK(!atr_header_geometry(hdr, 16 + 92160, &g), "bad sector size");
	put_header(hdr, 128, 92160, 0);
	CHECK(!atr_header_geometry(hdr, 8, &g), "short file");
}

// a write-protected ATR, from its header to the drive: reads, no writes, no
// format, nothing changed
static void test_write_protect(void)
{
	img_t m;
	uint8_t buf[1024];
	m.bytes = 16 + 92160;
	m.file = calloc(m.bytes, 1);
	put_header(m.file, 128, 92160, 1);
	memset(m.file + 16, 0x5A, 92160);
	CHECK(atr_header_geometry(m.file, m.bytes, &m.g), "ATR header");
	atr_disk_t d = img_disk(&m);
	CHECK(d.read_only, "read only from the header");
	memset(buf, 0, sizeof(buf));
	CHECK(cmd(&d, 0x31, 'W', 1, buf) == SIO_DEVICE_ERROR && cmd(&d, 0x31, 'P', 720, buf) == SIO_DEVICE_ERROR,
	      "writes refused");
	CHECK(cmd(&d, 0x31, '!', 0, buf) == SIO_DEVICE_ERROR && cmd(&d, 0x31, '"', 0, buf) == SIO_DEVICE_ERROR,
	      "format refused");
	CHECK(cmd(&d, 0x31, 'S', 0, buf) == SIO_OK && buf[0] == 0x08, "status %02x", buf[0]);
	CHECK(cmd(&d, 0x31, 'R', 1, buf) == SIO_OK && buf[0] == 0x5A && buf[127] == 0x5A, "reads work");
	int bad = 0;
	for (uint32_t i = 16; i < m.bytes; i++)
		bad += m.file[i] != 0x5A;
	CHECK(!bad, "image changed: %d bytes", bad);
	// the same image without the flag: format zeros the sectors, not the header
	m.file[15] = 0;
	CHECK(atr_header_geometry(m.file, m.bytes, &m.g), "ATR header");
	d = img_disk(&m);
	CHECK(!d.read_only && cmd(&d, 0x31, '!', 0, buf) == SIO_OK && m.file[0] == 0x96 && m.file[16] == 0
	      && m.file[m.bytes - 1] == 0, "format when not protected");
	free(m.file);
}

static void test_read_write(uint16_t size, uint32_t n)
{
	fake_t f;
	atr_disk_t d = make(&f, size, n);
	uint8_t buf[1024];
	uint32_t secs[] = { 1, 3, 4, 100, n };
	for (unsigned k = 0; k < sizeof(secs) / sizeof(secs[0]); k++) {
		uint32_t s = secs[k];
		memset(buf, 0xEE, sizeof(buf));
		CHECK(cmd(&d, 0x31, 'R', s, buf) == SIO_OK, "read %u", s);
		uint16_t bytes = atr_sector_bytes(&d, s);
		CHECK(bytes == (s <= 3 ? 128 : size), "sector %u size %u", s, bytes);
		int bad = 0;
		for (uint32_t i = 0; i < bytes; i++)
			bad += buf[i] != pat(s, i);
		CHECK(!bad, "sector %u: %d wrong bytes (size %u)", s, bad, size);
		CHECK(buf[bytes] == 0xEE, "sector %u: read past its end", s);
	}
	CHECK(cmd(&d, 0x31, 'R', 0, buf) == SIO_NAK, "sector 0");
	CHECK(cmd(&d, 0x31, 'R', n + 1, buf) == SIO_NAK, "sector n+1");

	// write, read back, neighbours untouched
	for (uint32_t i = 0; i < 512; i++)
		buf[i] = (uint8_t)(i * 3 + 1);
	CHECK(cmd(&d, 0x31, 'W', n - 1, buf) == SIO_OK, "write");
	CHECK(cmd(&d, 0x31, 'P', 2, buf) == SIO_OK, "put sector 2");
	memset(buf, 0, sizeof(buf));
	CHECK(cmd(&d, 0x31, 'R', n - 1, buf) == SIO_OK, "read back");
	int bad = 0;
	for (uint32_t i = 0; i < size; i++)
		bad += buf[i] != (uint8_t)(i * 3 + 1);
	CHECK(!bad, "written sector: %d wrong bytes", bad);
	CHECK(cmd(&d, 0x31, 'R', n, buf) == SIO_OK && buf[0] == pat(n, 0) && buf[size - 1] == pat(n, size - 1),
	      "next sector changed");
	CHECK(cmd(&d, 0x31, 'R', 3, buf) == SIO_OK && buf[0] == pat(3, 0) && buf[127] == pat(3, 127),
	      "sector 3 changed by the sector 2 write");
	CHECK(cmd(&d, 0x31, 'W', n + 1, buf) == SIO_NAK, "write past the end");

	d.read_only = true;
	CHECK(cmd(&d, 0x31, 'W', 5, buf) == SIO_DEVICE_ERROR, "write protected");
	CHECK(cmd(&d, 0x31, 'S', 0, buf) == SIO_OK && (buf[0] & 0x08), "status: write protected bit");
	d.read_only = false;
	f.fail_reads = 1;
	CHECK(cmd(&d, 0x31, 'R', 5, buf) == SIO_DEVICE_ERROR, "failed read");
	f.fail_reads = 0;
	free(f.data);
}

static void test_status_percom(uint16_t size, uint32_t n, uint8_t stat0, const uint8_t want[8])
{
	fake_t f;
	atr_disk_t d = make(&f, size, n);
	uint8_t buf[1024];
	CHECK(cmd(&d, 0x31, 'S', 0, buf) == SIO_OK, "status");
	CHECK(buf[0] == stat0 && buf[1] == 0xFF && buf[2] == 0xE0 && buf[3] == 0,
	      "status %02x %02x %02x %02x for %u x %u", buf[0], buf[1], buf[2], buf[3], n, size);
	CHECK(cmd(&d, 0x31, 'N', 0, buf) == SIO_OK, "PERCOM");
	CHECK(memcmp(buf, want, 8) == 0 && buf[8] == 0xFF, "PERCOM for %u x %u: %02x %02x %02x %02x %02x %02x %02x %02x",
	      n, size, buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7]);
	CHECK(cmd(&d, 0x31, 'O', 0, buf) == SIO_OK, "write PERCOM");
	free(f.data);
}

static void test_other(void)
{
	fake_t f;
	atr_disk_t d = make(&f, 128, 720);
	uint8_t buf[1024];
	CHECK(cmd(&d, 0x32, 'R', 1, buf) == SIO_TIMEOUT, "D2:");
	CHECK(cmd(&d, 0x31, '?', 0, buf) == SIO_NAK, "high speed index");
	CHECK(cmd(&d, 0x31, 'X', 0, buf) == SIO_NAK, "unknown command");
	CHECK(cmd(&d, 0x31, '!', 0, buf) == SIO_OK && f.formats == 1, "format");
	CHECK(buf[0] == 0xFF && buf[1] == 0xFF && buf[127] == 0xFF, "format: no bad sectors");
	CHECK(cmd(&d, 0x31, 'R', 100, buf) == SIO_OK && buf[0] == 0 && buf[127] == 0, "formatted sector");
	CHECK(cmd(&d, 0x31, '"', 0, buf) == SIO_OK && f.formats == 2, "format enhanced");
	d.read_only = true;
	CHECK(cmd(&d, 0x31, '!', 0, buf) == SIO_DEVICE_ERROR && f.formats == 2, "format, write protected");
	free(f.data);
}

int main(void)
{
	static const uint8_t sd[8] = { 40, 1, 0, 18, 0, 0, 0, 128 };
	static const uint8_t ed[8] = { 40, 1, 0, 26, 0, 4, 0, 128 };
	static const uint8_t dd[8] = { 40, 1, 0, 18, 0, 4, 1, 0 };
	static const uint8_t hd[8] = { 1, 1, 0x0F, 0xA0, 0, 4, 1, 0 };	// 4000 x 256
	static const uint8_t dsdd[8] = { 40, 1, 0, 18, 1, 4, 1, 0 };	// 1440 x 256, XF551 360K
	static const uint8_t dsqd[8] = { 80, 1, 0, 18, 1, 4, 1, 0 };	// 2880 x 256, 720K
	static const uint8_t dshd[8] = { 80, 1, 0, 36, 1, 4, 1, 0 };	// 5760 x 256, 1.44M
	static const uint8_t sd1440[8] = { 1, 1, 0x05, 0xA0, 0, 0, 0, 128 };	// 1440 x 128: one track, as before
	test_sizes();
	test_read_write(128, 720);
	test_read_write(128, 1040);
	test_read_write(256, 720);
	test_read_write(512, 100);
	test_status_percom(128, 720, 0x00, sd);
	test_status_percom(128, 1040, 0x80, ed);
	test_status_percom(256, 720, 0x20, dd);
	test_status_percom(256, 4000, 0x20, hd);
	test_status_percom(256, 1440, 0x20, dsdd);
	test_status_percom(256, 2880, 0x20, dsqd);
	test_status_percom(256, 5760, 0x20, dshd);
	test_status_percom(128, 1440, 0x00, sd1440);
	test_geometry();
	for (int sio2pc = 0; sio2pc < 2; sio2pc++) {
		test_padded_boot(16, sio2pc);	// ATR
		test_padded_boot(0, sio2pc);	// XFD
	}
	test_write_protect();
	test_other();
	printf("test_atr_sio: %s (%d failure%s)\n", fails ? "FAIL" : "PASS", fails, fails == 1 ? "" : "s");
	return fails ? 1 : 0;
}
