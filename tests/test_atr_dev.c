/*
 * Host unit tests for atr_dev.c, the 400/800 ATR mode's drive list (up to ten
 * disks, four of them drives; the disk swap key and auto-flip, which move
 * D1:'s disk only) and printer (a record's text, the print files' names and
 * numbers, the rule for a new file).
 */
#include <stdio.h>
#include <string.h>
#include "atr_dev.h"
#include "atr_sio.h"

static int fails = 0, cases = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// AW_GO bytes as the trap writes them: CONSOL | $80, a key's bit 0 = held
#define GO_NONE		0x87
#define GO_SELECT	(0x87 & ~ATR_GO_SELECT)
#define GO_START	(0x87 & ~ATR_GO_START)
#define GO_OPTION	(0x87 & ~ATR_GO_OPTION)

// D1: has image a, and D2:-D4: the images they always have: 1, 2, 3
static int d1_is(const atr_drives_t *d, int a)
{
	return d->image[0] == a && d->image[1] == 1 && d->image[2] == 2 && d->image[3] == 3;
}

static void test_units(void)
{
	cases++;
	for (unsigned n = 1; n <= 4; n++) {
		atr_drives_t d;
		atr_drives_init(&d, n);
		CHECK(d.n == n && d.disks == n && d1_is(&d, 0), "init, %u drives", n);
		for (unsigned dev = 0; dev < 256; dev++) {
			int want = dev >= 0x31 && dev < 0x31 + n ? (int)dev - 0x31 : -1;
			CHECK(atr_drives_unit(&d, (uint8_t)dev) == want, "%u drives: device $%02X is unit %d", n, dev, atr_drives_unit(&d, (uint8_t)dev));
		}
	}
	// more than four disks: four drives, as before; D5: and up are nobody's
	for (unsigned n = 5; n <= ATR_MAX_DISKS; n++) {
		atr_drives_t d;
		atr_drives_init(&d, n);
		CHECK(d.n == 4 && d.disks == n && d1_is(&d, 0), "init, %u disks: %u drives", n, d.n);
		for (unsigned dev = 0; dev < 256; dev++) {
			int want = dev >= 0x31 && dev <= 0x34 ? (int)dev - 0x31 : -1;
			CHECK(atr_drives_unit(&d, (uint8_t)dev) == want, "%u disks: device $%02X is unit %d", n, dev, atr_drives_unit(&d, (uint8_t)dev));
		}
	}
	// out of range: at least one disk, at most ten
	atr_drives_t d;
	atr_drives_init(&d, 0);
	CHECK(d.n == 1 && d.disks == 1, "0 disks");
	atr_drives_init(&d, 11);
	CHECK(d.n == 4 && d.disks == 10, "11 disks");
	atr_drives_init(&d, 255);
	CHECK(d.n == 4 && d.disks == 10, "255 disks");
	CHECK(ATR_MAX_DRIVES == 4 && ATR_MAX_DISKS == 10, "the list's sizes");
}

static void test_swap(void)
{
	atr_drives_t d;
	cases++;
	atr_drives_init(&d, 3);
	// SELECT held from the start (while the disk boots): no swap
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 0), "SELECT at the first command swapped");
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT), "SELECT still held swapped");
	// let go, then held: one swap, however long it's held
	CHECK(!atr_drives_command(&d, 0x31, GO_NONE), "no key swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 1), "first swap: %d %d %d", d.image[0], d.image[1], d.image[2]);
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 1), "held: a second swap");
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT & ~ATR_GO_START), "held with START: a swap");
	// again, twice: back where it started
	CHECK(!atr_drives_command(&d, 0x31, GO_NONE), "no key swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 2), "second swap");
	CHECK(!atr_drives_command(&d, 0x31, GO_NONE), "no key swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 0), "third swap");

	// the other keys aren't the swap key
	cases++;
	atr_drives_init(&d, 4);
	atr_drives_command(&d, 0x31, GO_NONE);
	CHECK(!atr_drives_command(&d, 0x31, GO_START) && !atr_drives_command(&d, 0x31, GO_OPTION)
		&& !atr_drives_command(&d, 0x31, GO_START & GO_OPTION) && d1_is(&d, 0), "START or OPTION swapped");
	// with OPTION as well, SELECT is
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT & GO_OPTION) && d1_is(&d, 1), "four drives: %d %d %d %d", d.image[0], d.image[1], d.image[2], d.image[3]);

	// only D1: commands count: neither swap on another device's, nor is
	// the key's release seen there
	cases++;
	atr_drives_init(&d, 2);
	atr_drives_command(&d, 0x31, GO_NONE);
	CHECK(!atr_drives_command(&d, 0x32, GO_SELECT) && !atr_drives_command(&d, 0x40, GO_SELECT) && d1_is(&d, 0), "a D2: or P: command swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 1), "D1: after D2: with SELECT held didn't swap");
	CHECK(!atr_drives_command(&d, 0x32, GO_NONE) && !atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 1), "let go at a D2: command only: swapped");
	// "the data is in" (0) is no new command: its bits aren't keys
	atr_drives_command(&d, 0x31, GO_NONE);
	CHECK(!atr_drives_command(&d, 0x31, 0x00) && d1_is(&d, 1), "AW_GO = 0 swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 0), "... or was taken for SELECT held");

	// one drive: nothing to swap
	cases++;
	atr_drives_init(&d, 1);
	atr_drives_command(&d, 0x31, GO_NONE);
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT) && d1_is(&d, 0), "one drive swapped");
}

// ---- the drives' disks through atr_sio_command, as atr400_run does ----
static int fake_read(void *ctx, uint32_t sector, uint8_t page, uint8_t *buf)
{
	(void)sector; (void)page;
	memset(buf, *(uint8_t *)ctx, 128);	// each disk full of its own byte
	return 0;
}
static int fake_write(void *ctx, uint32_t sector, uint8_t page, const uint8_t *buf)
{
	(void)sector; (void)page;
	*(uint8_t *)ctx = buf[0];
	return 0;
}
static int fake_format(void *ctx) { (void)ctx; return 0; }

static atr_disk_t disks[3];
static uint8_t fill[3] = { 0xA1, 0xB2, 0xC3 };

// A sector read for `device` with AW_GO's byte: its status, and the disk's
// byte in *got
static uint8_t read_dev(atr_drives_t *d, uint8_t device, uint8_t go, uint8_t *got)
{
	static uint8_t buf[512];
	uint8_t cfb[4] = { device, 0x52, 1, 0 };
	atr_drives_command(d, device, go);
	int unit = atr_drives_unit(d, device);
	if (unit < 0)
		return SIO_TIMEOUT;
	atr_disk_t *disk = &disks[d->image[unit]];
	disk->unit = (uint8_t)unit;
	uint8_t status = atr_sio_command(disk, cfb, buf);
	*got = buf[0];
	return status;
}

static void test_disks(void)
{
	atr_drives_t d;
	uint8_t got = 0;
	cases++;
	for (int i = 0; i < 3; i++)
		disks[i] = (atr_disk_t){ .sector_size = 128 << (i & 1), .num_sectors = 720, .read_only = i == 2, .read_page = fake_read, .write_page = fake_write, .format = fake_format, .ctx = &fill[i], .unit = 0 };
	atr_drives_init(&d, 3);
	CHECK(read_dev(&d, 0x31, GO_NONE, &got) == SIO_OK && got == 0xA1, "D1: $%02X", got);
	CHECK(read_dev(&d, 0x32, GO_NONE, &got) == SIO_OK && got == 0xB2, "D2: $%02X", got);
	CHECK(read_dev(&d, 0x33, GO_NONE, &got) == SIO_OK && got == 0xC3, "D3: $%02X", got);
	CHECK(read_dev(&d, 0x34, GO_NONE, &got) == SIO_TIMEOUT, "D4: answered");
	// a disk answers for the drive it's in, and no other
	uint8_t cfb[4] = { 0x31, 0x53, 0, 0 }, st[512];
	CHECK(atr_sio_command(&disks[1], cfb, st) == SIO_TIMEOUT, "D2:'s disk answered D1:");
	cfb[0] = 0x32;
	CHECK(atr_sio_command(&disks[1], cfb, st) == SIO_OK && st[0] == 0x20, "D2:'s status $%02X", st[0]);
	cfb[0] = 0x33;
	CHECK(atr_sio_command(&disks[2], cfb, st) == SIO_OK && st[0] == 0x08, "D3:'s status $%02X (write protected)", st[0]);
	// SELECT: the command it's held at already reads the next disk; the
	// other drives keep theirs (D1: and D2: now have the same disk)
	CHECK(read_dev(&d, 0x31, GO_SELECT, &got) == SIO_OK && got == 0xB2, "D1: after the swap $%02X", got);
	CHECK(read_dev(&d, 0x32, GO_SELECT, &got) == SIO_OK && got == 0xB2, "D2: after the swap $%02X", got);
	CHECK(read_dev(&d, 0x33, GO_NONE, &got) == SIO_OK && got == 0xC3, "D3: after the swap $%02X", got);
	// a disk keeps its geometry in D1:, and answers for D1: there (read_dev
	// has said which drive it's in)
	uint8_t w[512] = { 0x5A }, wcfb[4] = { 0x31, 0x50, 1, 0 };
	CHECK(read_dev(&d, 0x31, GO_SELECT, &got) == SIO_OK && got == 0xB2, "D1: again $%02X", got);
	cfb[0] = 0x31;
	CHECK(atr_sio_command(&disks[1], cfb, st) == SIO_OK && st[0] == 0x20, "the double density disk in D1: $%02X", st[0]);
	CHECK(atr_sio_command(&disks[1], wcfb, w) == SIO_OK && fill[1] == 0x5A, "a write to the disk in D1:");
	// ... which is D2:'s disk too: D2: reads what D1: wrote
	CHECK(read_dev(&d, 0x32, GO_NONE, &got) == SIO_OK && got == 0x5A, "D2: after D1:'s write $%02X", got);
	// on: the write-protected disk in D1:, and still in D3:
	CHECK(read_dev(&d, 0x31, GO_NONE, &got) == SIO_OK && got == 0x5A, "D1: with no key $%02X", got);
	CHECK(read_dev(&d, 0x31, GO_SELECT, &got) == SIO_OK && got == 0xC3, "D1: after the second swap $%02X", got);
	cfb[0] = 0x31;
	CHECK(atr_sio_command(&disks[2], cfb, st) == SIO_OK && st[0] == 0x08, "the write-protected disk in D1: $%02X", st[0]);
	CHECK(atr_sio_command(&disks[2], wcfb, w) == SIO_DEVICE_ERROR && fill[2] == 0xC3, "a write to the protected disk in D1:");
	CHECK(read_dev(&d, 0x32, GO_NONE, &got) == SIO_OK && got == 0x5A, "D2: after the second swap $%02X", got);
	CHECK(read_dev(&d, 0x33, GO_NONE, &got) == SIO_OK && got == 0xC3, "D3: after the second swap $%02X", got);
	// and round to the first
	CHECK(read_dev(&d, 0x31, GO_NONE, &got) == SIO_OK && read_dev(&d, 0x31, GO_SELECT, &got) == SIO_OK && got == 0xA1,
		"D1: after the third swap $%02X", got);
	fill[1] = 0xB2;
}

// ---- auto-flip ----
// disks in memory: 128 bytes of each sector (its first page)
#define FD_SECTORS	1040
typedef struct {
	uint8_t page0[FD_SECTORS + 1][128];
	uint32_t fail_sector;	// reads of it fail (0: none)
	unsigned reads;
	bool hi_zero;			// a sector's pages after the first are zeros ($4A bytes if not)
	uint32_t hi_data;		// ... but for this sector's: a 1 in each one's last byte
} fdisk_t;

static fdisk_t fd[ATR_MAX_DISKS];
static atr_disk_t fdisks[ATR_MAX_DISKS];

static int fd_read(void *ctx, uint32_t sector, uint8_t page, uint8_t *buf)
{
	fdisk_t *f = ctx;
	f->reads++;
	if (sector < 1 || sector > FD_SECTORS || sector == f->fail_sector)
		return 1;
	if (page == 0)
		memcpy(buf, f->page0[sector], 128);
	else if (f->hi_zero) {
		memset(buf, 0, 128);
		buf[127] = sector == f->hi_data;
	}
	else
		memset(buf, 0x4A, 128);	// (the directory is in the first 128 bytes only)
	return 0;
}

// Disk i: a DOS 2 disk of `sectors` sectors of `size` bytes with `files`
// directory entries
static void fd_make(int i, uint16_t size, uint32_t sectors, unsigned files)
{
	fdisk_t *f = &fd[i];
	memset(f, 0, sizeof(*f));
	uint8_t *vtoc = f->page0[360];
	unsigned total = sectors == 1040 ? 1010 : sectors - 13;
	vtoc[0] = 2;
	vtoc[1] = total & 0xFF;
	vtoc[2] = total >> 8;
	vtoc[3] = 100;
	for (unsigned n = 0; n < files; n++) {
		uint8_t *e = &f->page0[361 + n / 8][16 * (n % 8)];
		e[0] = n % 5 == 3 ? 0x80 : n % 5 == 4 ? 0x62 : 0x42;	// deleted, locked, a file
		e[1] = 10;
		e[3] = (uint8_t)(4 + n);
		memcpy(e + 5, "FILE    DAT", 11);
	}
	fdisks[i] = (atr_disk_t){ .sector_size = size, .num_sectors = sectors, .read_only = false, .read_page = fd_read, .write_page = NULL, .format = NULL, .ctx = f, .unit = 0 };
}

static void test_dir_end(void)
{
	cases++;
	static const struct { uint16_t size; uint32_t sectors; } fmts[] = { { 128, 720 }, { 128, 1040 }, { 256, 720 } };
	static const struct { unsigned files; uint16_t end; } ends[] = {
		{ 0, 361 }, { 1, 361 }, { 7, 361 }, { 8, 362 }, { 9, 362 }, { 20, 363 }, { 56, 368 }, { 63, 368 }, { 64, 368 } };
	for (unsigned k = 0; k < 3; k++)
		for (unsigned j = 0; j < sizeof(ends) / sizeof(ends[0]); j++) {
			fd_make(0, fmts[k].size, fmts[k].sectors, ends[j].files);
			uint16_t end = atr_dos2_dir_end(&fdisks[0]);
			CHECK(end == ends[j].end, "%u x %u, %u files: the directory ends at %u, want %u",
				(unsigned)fmts[k].sectors, fmts[k].size, ends[j].files, end, ends[j].end);
		}
	// what's after the end doesn't matter (old entries, anything)
	fd_make(0, 128, 720, 3);
	memset(fd[0].page0[361] + 64, 0xFF, 64);
	memset(fd[0].page0[362], 0xFF, 128);
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 361, "junk after the end");
	// MyDOS: a subdirectory, 16-bit sector numbers; DOS 2.5: a file past sector 720; an open file
	fd_make(0, 256, 720, 12);
	fd[0].page0[361][0] = 0x10;
	fd[0].page0[361][16] = 0x46;
	fd[0].page0[361][32] = 0x03;
	fd[0].page0[361][48] = 0x43;
	fd[0].page0[360][0] = 3;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 362, "MyDOS and DOS 2.5 entries");

	// not DOS 2 disks
	cases++;
	fd_make(0, 128, 720, 3);
	fd[0].page0[360][0] = 0;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "DOS code 0");
	fd[0].page0[360][0] = 35;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "DOS code 35");
	fd[0].page0[360][0] = 34;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 361, "DOS code 34");
	fd[0].page0[360][0] = 1;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 361, "DOS code 1");
	fd_make(0, 128, 720, 3);
	fd[0].page0[360][1] = fd[0].page0[360][2] = 0;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "a VTOC for no sectors");
	fd[0].page0[360][1] = 721 & 0xFF;
	fd[0].page0[360][2] = 721 >> 8;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "a VTOC for more sectors than the disk has");
	fd[0].page0[360][1] = 720 & 0xFF;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 361, "a VTOC for all the disk's sectors");
	fd[0].page0[360][3] = 721 & 0xFF;
	fd[0].page0[360][4] = 721 >> 8;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "more free sectors than sectors");
	fd_make(0, 128, 720, 20);
	fd[0].page0[363][16] = 0x4A;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "an entry with flag $4A");
	fd[0].page0[363][16] = 0x42;
	fd[0].page0[363][80] = 0x08;	// (after the end)
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 363, "flag $08 after the end");
	fd_make(0, 512, 720, 3);
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "512-byte sectors");
	fd_make(0, 128, 367, 3);
	fd[0].page0[360][1] = 100;
	fd[0].page0[360][2] = 0;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "367 sectors");
	fdisks[0].num_sectors = 368;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 361, "368 sectors");
	// a sector that can't be read
	fd_make(0, 128, 720, 20);
	fd[0].fail_sector = 360;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "no VTOC read");
	fd[0].fail_sector = 362;
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "no read of sector 362");
	fd[0].fail_sector = 364;	// (after the end: not read)
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 363, "no read of sector 364");
	// a disk of zeros, of $FF
	fd_make(0, 128, 720, 0);
	memset(fd[0].page0, 0, sizeof(fd[0].page0));
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "a disk of zeros");
	memset(fd[0].page0, 0xFF, sizeof(fd[0].page0));
	CHECK(atr_dos2_dir_end(&fdisks[0]) == 0, "a disk of $FF");
}

// A command for `device` as atr400_run does it: the swap key, then the
// search. 1 if the swap key moved the list, 2 if the search did. Each
// command comes 20 ms after the last, or after a pause()
static uint32_t now_ms;

static int cmd_go(atr_drives_t *d, uint8_t device, uint8_t cmd, uint16_t sector, uint8_t go)
{
	uint8_t cfb[4] = { device, cmd, (uint8_t)sector, (uint8_t)(sector >> 8) };
	int r = atr_drives_command(d, device, go) ? 1 : 0;
	now_ms += 20;
	if (atr_drives_search(d, cfb, fdisks, now_ms))
		r |= 2;
	return r;
}
// the next command comes ms after the last (always 0, for use in a CHECK's chain)
static int pause(uint32_t ms)
{
	now_ms += ms - 20;
	return 0;
}
#define GAP	ATR_FLIP_GAP_MS
static int rd(atr_drives_t *d, uint16_t sector) { return cmd_go(d, 0x31, 0x52, sector, GO_NONE); }

// D1: reads sectors 361 to `to`: 0 if nothing moved the list
static int search_to(atr_drives_t *d, uint16_t to)
{
	int r = 0;
	for (uint16_t s = 361; s <= to; s++)
		r |= rd(d, s);
	return r;
}

static void test_search(void)
{
	atr_drives_t d;
	// two disks, D1:'s directory ends in sector 362, D2:'s in 361
	cases++;
	fd_make(0, 128, 720, 10);
	fd_make(1, 128, 720, 3);
	atr_drives_init(&d, 2);
	// the boot, then a file that is there: its sectors are read after the directory's
	for (uint16_t s = 1; s <= 3; s++)
		CHECK(rd(&d, s) == 0, "boot sector %u", s);
	CHECK(search_to(&d, 361) == 0 && rd(&d, 40) == 0 && rd(&d, 41) == 0, "a file in the first directory sector");
	CHECK(search_to(&d, 362) == 0 && rd(&d, 50) == 0, "a file in the last directory sector");
	CHECK(rd(&d, 361) == 0 && d1_is(&d, 0), "found files flipped");
	// a file that isn't: the whole directory, then the search again
	CHECK(rd(&d, 362) == 0, "the end of the directory flipped");
	CHECK(rd(&d, 361) == 2 && d1_is(&d, 1), "the second search didn't flip: %d %d", d.image[0], d.image[1]);
	// ... which was the first of the new disk, whose directory is that one
	// sector: found there
	CHECK(rd(&d, 60) == 0 && rd(&d, 361) == 0 && rd(&d, 61) == 0 && d1_is(&d, 1), "the file on disk 2 flipped");
	// not found there either: back to the first disk, and so on
	CHECK(rd(&d, 361) == 0 && rd(&d, 361) == 2 && d1_is(&d, 0), "disk 2's second search");
	CHECK(rd(&d, 362) == 0 && rd(&d, 361) == 2 && d1_is(&d, 1), "disk 1's second search, again");
	CHECK(rd(&d, 361) == 2 && rd(&d, 362) == 0 && rd(&d, 361) == 2 && rd(&d, 361) == 2
		&& d1_is(&d, 0), "four searches in a row");
	// however long the program waits before it tries again, or inside a search
	CHECK(rd(&d, 362) == 0 && pause(60000) == 0 && rd(&d, 361) == 2 && pause(GAP) == 0 && rd(&d, 361) == 2
		&& rd(&d, 361) == 0 && pause(5000) == 0 && rd(&d, 362) == 0 && pause(5000) == 0 && rd(&d, 361) == 2
		&& d1_is(&d, 1), "searches with pauses");
	CHECK(rd(&d, 361) == 2 && d1_is(&d, 0), "back");

	// a found file never flips: not at once, and not as the other disks'
	// "the same again after a pause" (a file's open, then another's)
	cases++;
	atr_drives_init(&d, 2);
	CHECK(pause(GAP) == 0 && rd(&d, 361) == 0 && rd(&d, 40) == 0 && pause(GAP) == 0 && rd(&d, 361) == 0
		&& rd(&d, 41) == 0 && pause(GAP) == 0 && rd(&d, 361) == 0 && pause(GAP) == 0 && rd(&d, 361) == 0
		&& pause(GAP) == 0 && rd(&d, 40) == 0 && pause(GAP) == 0 && rd(&d, 40) == 0
		&& d1_is(&d, 0), "a DOS 2 disk flipped as a disk without a directory would");

	// no whole search: no flip
	cases++;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 361) == 0 && rd(&d, 361) == 0 && rd(&d, 361) == 0, "the first sector of two only, again and again");
	CHECK(rd(&d, 362) == 0 && rd(&d, 362) == 0 && rd(&d, 361) == 0, "the last sector twice");
	CHECK(rd(&d, 362) == 0 && rd(&d, 363) == 0 && rd(&d, 361) == 0, "past the end");
	CHECK(rd(&d, 362) == 0 && rd(&d, 360) == 0 && rd(&d, 361) == 0, "the VTOC after the directory (a listing's free sectors)");
	CHECK(rd(&d, 360) == 0 && rd(&d, 362) == 0 && rd(&d, 361) == 0, "the end without the start");
	CHECK(rd(&d, 362) == 0 && rd(&d, 0) == 0 && rd(&d, 361) == 0, "sector 0 in between");
	// other commands in between: a write, a format, a PERCOM write, an unknown one
	static const uint8_t others[] = { 0x50, 0x57, 0x21, 0x22, 0x4F, 0x3F, 0x00 };
	for (unsigned i = 0; i < sizeof(others); i++) {
		CHECK(rd(&d, 362) == 0 && cmd_go(&d, 0x31, others[i], 700, GO_NONE) == 0 && rd(&d, 361) == 0,
			"command $%02X in between: flipped", others[i]);
	}
	CHECK(d1_is(&d, 0), "no whole search: %d %d", d.image[0], d.image[1]);
	// status and PERCOM read are passed over; other drives and devices don't count
	CHECK(rd(&d, 362) == 0 && cmd_go(&d, 0x31, 0x53, 0, GO_NONE) == 0 && cmd_go(&d, 0x31, 0x4E, 0, GO_NONE) == 0
		&& cmd_go(&d, 0x32, 0x52, 5, GO_NONE) == 0 && cmd_go(&d, 0x32, 0x57, 700, GO_NONE) == 0
		&& cmd_go(&d, 0x40, 0x57, 'N', GO_NONE) == 0 && cmd_go(&d, 0x33, 0x52, 361, GO_NONE) == 0
		&& rd(&d, 361) == 2 && d1_is(&d, 1), "status, PERCOM, D2: and P: in between: no flip");
	// ... also inside the search
	CHECK(cmd_go(&d, 0x31, 0x53, 0, GO_NONE) == 0 && cmd_go(&d, 0x32, 0x52, 361, GO_NONE) == 0
		&& rd(&d, 361) == 2 && d1_is(&d, 0), "status before the second search: no flip");
	CHECK(cmd_go(&d, 0x31, 0x53, 0, GO_NONE) == 0 && rd(&d, 362) == 0 && cmd_go(&d, 0x32, 0x52, 362, GO_NONE) == 0
		&& rd(&d, 361) == 2 && d1_is(&d, 1), "status inside the search: no flip");
	// D2:'s directory read twice is nothing
	atr_drives_init(&d, 2);
	CHECK(cmd_go(&d, 0x32, 0x52, 361, GO_NONE) == 0 && cmd_go(&d, 0x32, 0x52, 361, GO_NONE) == 0
		&& d1_is(&d, 0), "D2:'s directory");

	// one drive: never
	cases++;
	atr_drives_init(&d, 1);
	CHECK(search_to(&d, 362) == 0 && rd(&d, 361) == 0 && rd(&d, 362) == 0 && rd(&d, 361) == 0
		&& d1_is(&d, 0), "one drive flipped");

	// a disk without a DOS 2 directory in D1: has no searches
	cases++;
	fd_make(0, 128, 720, 10);
	fd[0].page0[360][0] = 0;
	atr_drives_init(&d, 2);
	CHECK(search_to(&d, 368) == 0 && rd(&d, 361) == 0 && rd(&d, 361) == 0 && rd(&d, 362) == 0 && rd(&d, 361) == 0
		&& d1_is(&d, 0), "a disk without a DOS 2 directory flipped");
	// ... and when a flip brings one to D1:, the other rule is that disk's
	fd_make(0, 128, 720, 10);
	fd_make(1, 128, 720, 3);
	fd[1].page0[361][0] = 0x0F;
	atr_drives_init(&d, 2);
	CHECK(search_to(&d, 362) == 0 && rd(&d, 361) == 2 && rd(&d, 361) == 0 && search_to(&d, 368) == 0 && rd(&d, 361) == 0
		&& d1_is(&d, 1), "from a DOS 2 disk to another kind: %d %d", d.image[0], d.image[1]);
	// (the flip's read of 361 began that disk's bursts: 361 again after a pause is its retry)
	atr_drives_init(&d, 2);
	CHECK(search_to(&d, 362) == 0 && rd(&d, 361) == 2 && pause(GAP) == 0 && rd(&d, 361) == 2 && d1_is(&d, 0),
		"... and back by its rule: %d %d", d.image[0], d.image[1]);
	// (and that flip's read of 361 began a search)
	CHECK(rd(&d, 362) == 0 && rd(&d, 361) == 2 && d1_is(&d, 1), "... and on by the DOS 2 disk's");

	// round robin over three and four drives; directories that end in 361, 363, 368, 362
	cases++;
	fd_make(0, 128, 720, 0);
	fd_make(1, 256, 720, 17);
	fd_make(2, 128, 1040, 64);
	fd_make(3, 128, 720, 8);
	static const uint16_t end[4] = { 361, 363, 368, 362 };
	for (unsigned n = 3; n <= 4; n++) {
		atr_drives_init(&d, n);
		for (unsigned k = 0; k < 2 * n; k++) {
			// D1: has disk k: its whole directory (the first sector's read was the flip), then the next search
			for (uint16_t s = k ? 362 : 361; s <= end[k % n]; s++)
				CHECK(rd(&d, s) == 0, "%u drives, disk %u: sector %u flipped", n, k % n, s);
			CHECK(rd(&d, 361) == 2 && d1_is(&d, (int)((k + 1) % n)),
				"%u drives: after disk %u D1: has %u", n, k % n, d.image[0]);
		}
		CHECK(d1_is(&d, 0), "%u drives, twice around: %d %d %d %d", n, d.image[0], d.image[1], d.image[2], d.image[3]);
	}

	// the directory's end is looked up once per disk, and again after a
	// write to the directory or the VTOC, or a format, in whichever drive
	cases++;
	fd_make(0, 128, 720, 3);
	fd_make(1, 128, 720, 3);
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 361) == 0 && fd[0].reads == 2 && fd[1].reads == 0, "first search: %u reads", fd[0].reads);
	CHECK(rd(&d, 361) == 2 && rd(&d, 361) == 2 && rd(&d, 361) == 2 && fd[0].reads == 2 && fd[1].reads == 2,
		"later searches: %u and %u reads", fd[0].reads, fd[1].reads);
	// (D1: has disk 1.) Four more files on disk 1, the directory sector written: the end is still 361
	for (unsigned n = 3; n < 7; n++)
		fd[1].page0[361][16 * n] = 0x42;
	CHECK(cmd_go(&d, 0x31, 0x57, 361, GO_NONE) == 0 && rd(&d, 361) == 0 && rd(&d, 361) == 2, "7 files: no flip after 361");
	// (D1: has disk 0; D2: has disk 1, as always.) An eighth through D2:: the end is 362
	fd[1].page0[361][16 * 7] = 0x42;
	CHECK(cmd_go(&d, 0x32, 0x50, 361, GO_NONE) == 0 && rd(&d, 361) == 2 && d1_is(&d, 1), "to disk 1");
	CHECK(rd(&d, 361) == 0 && rd(&d, 362) == 0 && rd(&d, 361) == 2 && d1_is(&d, 0), "8 files: the end is 362");
	// writes elsewhere change nothing
	unsigned r0 = fd[0].reads, r1 = fd[1].reads;
	CHECK(cmd_go(&d, 0x31, 0x57, 359, GO_NONE) == 0 && cmd_go(&d, 0x32, 0x57, 369, GO_NONE) == 0
		&& rd(&d, 361) == 0 && rd(&d, 361) == 2 && rd(&d, 361) == 0 && fd[0].reads == r0 && fd[1].reads == r1,
		"writes to 359 and 369: read again");
	// (D1: has disk 1.) On to disk 0, and that formatted in D1:: no directory
	CHECK(rd(&d, 362) == 0 && rd(&d, 361) == 2 && d1_is(&d, 0), "to disk 0");
	memset(fd[0].page0, 0, sizeof(fd[0].page0));
	CHECK(cmd_go(&d, 0x31, 0x21, 0, GO_NONE) == 0 && rd(&d, 361) == 0
		&& rd(&d, 361) == 0 && d1_is(&d, 0), "a formatted disk");
	// ... and with DOS written to it (the VTOC), it has one again
	fd_make(0, 128, 720, 1);
	CHECK(cmd_go(&d, 0x31, 0x57, 360, GO_NONE) == 0 && rd(&d, 361) == 0 && rd(&d, 361) == 2 && d1_is(&d, 1),
		"a new VTOC");
	// (D1: has disk 1, and so has D2:.) A directory write through D2: is a
	// write to D1:'s disk: 16 files, its directory now ends in 363
	CHECK(rd(&d, 362) == 0 && rd(&d, 361) == 2 && rd(&d, 361) == 2 && d1_is(&d, 1), "round to disk 1 again");
	for (unsigned n = 8; n < 16; n++)
		fd[1].page0[362][16 * (n - 8)] = 0x42;
	CHECK(cmd_go(&d, 0x32, 0x57, 362, GO_NONE) == 0 && rd(&d, 361) == 0 && rd(&d, 362) == 0 && rd(&d, 361) == 0
		&& rd(&d, 362) == 0 && rd(&d, 363) == 0 && rd(&d, 361) == 2 && d1_is(&d, 0), "D2:'s write to the disk D1: has too");
}

// disks without a DOS 2 directory: a probe, a pause, the same again
static void test_probe(void)
{
	atr_drives_t d;
	for (int i = 0; i < 4; i++) {
		fd_make(i, 128, 720, 0);
		fd[i].page0[360][0] = 0;
	}
	// the boot (a long burst), then a probe of sector 500 that is tried again
	cases++;
	atr_drives_init(&d, 2);
	for (uint16_t s = 1; s <= 30; s++)
		CHECK(rd(&d, s) == 0, "boot sector %u", s);
	CHECK(pause(GAP) == 0 && rd(&d, 500) == 0 && d1_is(&d, 0), "the first probe flipped");
	CHECK(pause(GAP) == 0 && rd(&d, 500) == 2 && d1_is(&d, 1), "the second probe didn't flip");
	// found on that disk: the program reads on
	for (uint16_t s = 501; s <= 520; s++)
		CHECK(rd(&d, s) == 0, "sector %u", s);
	// ... or not: the next disk, and so on
	CHECK(pause(GAP) == 0 && rd(&d, 500) == 0 && d1_is(&d, 1), "a long burst, a pause, its first sector again");
	CHECK(pause(GAP) == 0 && rd(&d, 500) == 2 && pause(GAP) == 0 && rd(&d, 500) == 2 && pause(GAP + 1) == 0 && rd(&d, 500) == 2
		&& d1_is(&d, 0), "three retries: %d %d", d.image[0], d.image[1]);

	// the pause: ATR_FLIP_GAP_MS at least
	cases++;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 500) == 0 && rd(&d, 500) == 0 && pause(GAP - 1) == 0 && rd(&d, 500) == 0 && pause(GAP - 1) == 0 && rd(&d, 500) == 0
		&& d1_is(&d, 0), "the same sector without a pause, and after too short a one");
	CHECK(pause(GAP) == 0 && rd(&d, 500) == 2, "those four reads were one burst: a pause, and the first again");
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 500) == 0 && pause(GAP) == 0 && rd(&d, 500) == 2, "exactly the gap");
	CHECK(pause(100000) == 0 && rd(&d, 500) == 2, "a long pause");
	// the clock wraps
	atr_drives_init(&d, 2);
	now_ms = 0xFFFFFF00u;
	CHECK(rd(&d, 500) == 0 && pause(GAP) == 0 && rd(&d, 500) == 2 && now_ms < 0x10000 && pause(GAP - 1) == 0 && rd(&d, 500) == 0,
		"the clock's wrap");

	// the probe: 1 to ATR_FLIP_MAX_READS reads, the retry its first sector
	cases++;
	for (unsigned n = 1; n <= ATR_FLIP_MAX_READS + 2; n++) {
		atr_drives_init(&d, 2);
		pause(GAP);
		for (unsigned k = 0; k < n; k++)
			CHECK(rd(&d, (uint16_t)(600 + k)) == 0, "probe of %u, read %u", n, k);
		pause(GAP);
		int want = n <= ATR_FLIP_MAX_READS ? 2 : 0;
		CHECK(rd(&d, 600) == want, "a probe of %u reads, a pause, the first again: %s", n, want ? "no flip" : "a flip");
	}
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 600) == 0 && rd(&d, 601) == 0 && pause(GAP) == 0 && rd(&d, 601) == 0 && pause(GAP) == 0 && rd(&d, 600) == 0
		&& pause(GAP) == 0 && rd(&d, 600) == 2, "another sector after the pause: no retry");
	// the retry is the burst's first command
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 600) == 0 && pause(GAP) == 0 && rd(&d, 1) == 0 && rd(&d, 600) == 0 && pause(GAP) == 0
		&& cmd_go(&d, 0x31, 0x50, 700, GO_NONE) == 0 && rd(&d, 1) == 0, "the probe's sector second in the next burst, or after a write");
	// a write in the probe's burst (before, after), or any other command
	static const uint8_t others[] = { 0x50, 0x57, 0x21, 0x4F, 0x3F };
	for (unsigned i = 0; i < sizeof(others); i++) {
		atr_drives_init(&d, 2);
		CHECK(rd(&d, 600) == 0 && cmd_go(&d, 0x31, others[i], 700, GO_NONE) == 0 && pause(GAP) == 0 && rd(&d, 600) == 0
			&& pause(GAP) == 0 && rd(&d, 600) == 2, "command $%02X after the probe", others[i]);
		atr_drives_init(&d, 2);
		CHECK(cmd_go(&d, 0x31, others[i], 700, GO_NONE) == 0 && rd(&d, 600) == 0 && pause(GAP) == 0 && rd(&d, 600) == 0,
			"command $%02X before the probe", others[i]);
	}
	// status and PERCOM read are passed over, and other drives and
	// devices: they're in no burst, and don't keep one going
	atr_drives_init(&d, 3);
	CHECK(rd(&d, 600) == 0 && cmd_go(&d, 0x31, 0x53, 0, GO_NONE) == 0 && cmd_go(&d, 0x32, 0x57, 5, GO_NONE) == 0
		&& pause(GAP) == 0 && cmd_go(&d, 0x31, 0x53, 0, GO_NONE) == 0 && cmd_go(&d, 0x31, 0x4E, 0, GO_NONE) == 0
		&& cmd_go(&d, 0x33, 0x52, 600, GO_NONE) == 0 && cmd_go(&d, 0x40, 0x57, 'N', GO_NONE) == 0
		&& rd(&d, 600) == 2 && d1_is(&d, 1), "status, PERCOM, D2:, D3: and P: around the pause");
	now_ms += 100;
	uint32_t t0 = now_ms;
	atr_drives_init(&d, 2);
	rd(&d, 600);
	while (now_ms - t0 < GAP)	// a status every 500 ms through the pause
		pause(500), cmd_go(&d, 0x31, 0x53, 0, GO_NONE), cmd_go(&d, 0x32, 0x52, 600, GO_NONE);
	CHECK(rd(&d, 600) == 2, "status commands through the pause");
	// D2:'s sectors are nothing
	atr_drives_init(&d, 2);
	CHECK(cmd_go(&d, 0x32, 0x52, 600, GO_NONE) == 0 && pause(GAP) == 0 && cmd_go(&d, 0x32, 0x52, 600, GO_NONE) == 0
		&& pause(GAP) == 0 && rd(&d, 600) == 0 && d1_is(&d, 0), "D2:'s probe");

	// one drive: never
	cases++;
	atr_drives_init(&d, 1);
	CHECK(rd(&d, 600) == 0 && pause(GAP) == 0 && rd(&d, 600) == 0 && pause(GAP) == 0 && rd(&d, 600) == 0
		&& d1_is(&d, 0), "one drive flipped");

	// round robin, three and four drives; a 512-byte-sector disk among them
	cases++;
	fdisks[2].sector_size = 512;
	for (unsigned n = 3; n <= 4; n++) {
		atr_drives_init(&d, n);
		rd(&d, 4);
		for (unsigned k = 0; k < 2 * n; k++)
			CHECK(pause(GAP) == 0 && rd(&d, 4) == 2 && d1_is(&d, (int)((k + 1) % n)),
				"%u drives: after disk %u D1: has %u", n, k % n, d.image[0]);
	}

	// from such a disk to a DOS 2 disk: that disk's rule from then on
	cases++;
	fd_make(1, 128, 720, 10);
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 361) == 0 && pause(GAP) == 0 && rd(&d, 361) == 2 && d1_is(&d, 1), "to the DOS 2 disk");
	CHECK(pause(GAP) == 0 && rd(&d, 361) == 0 && pause(GAP) == 0 && rd(&d, 361) == 0, "... which has no retries");
	CHECK(rd(&d, 362) == 0 && rd(&d, 361) == 2 && d1_is(&d, 0), "... but searches");
}

// Disk i: `sectors` sectors of `size` bytes, all zeros (no DOS 2 directory)
static void fd_blank(int i, uint16_t size, uint32_t sectors)
{
	memset(&fd[i], 0, sizeof(fd[i]));
	fd[i].hi_zero = true;
	fdisks[i] = (atr_disk_t){ .sector_size = size, .num_sectors = sectors, .read_only = false, .read_page = fd_read, .write_page = NULL, .format = NULL, .ctx = &fd[i], .unit = 0 };
}

// disks without a DOS 2 directory: after a pause, a sector that is empty on
// D1:'s disk and isn't on the next
static void test_empty(void)
{
	atr_drives_t d;
	// side A's boot, the prompt, then side B's sectors 504-507 (zeros on side A)
	cases++;
	fd_blank(0, 128, 720);
	fd_blank(1, 128, 720);
	for (uint16_t s = 1; s <= 283; s++)
		fd[0].page0[s][5] = 0x60;
	for (uint16_t s = 504; s <= 507; s++)
		fd[1].page0[s][127] = 1;	// (one byte, the last, is data enough)
	fd[0].page0[510][0] = 1;		// (and the first, on side A)
	atr_drives_init(&d, 2);
	for (uint16_t s = 1; s <= 283; s++)
		CHECK(rd(&d, s) == 0, "boot sector %u", s);
	unsigned r0 = fd[0].reads, r1 = fd[1].reads;
	CHECK(pause(7000) == 0 && rd(&d, 504) == 2 && d1_is(&d, 1), "side B's sector after the prompt: %d %d", d.image[0], d.image[1]);
	// (the cost: that sector on both disks, and the new disk's VTOC for its kind)
	CHECK(fd[0].reads == r0 + 1 && fd[1].reads == r1 + 2, "the flip read %u and %u sectors", fd[0].reads - r0, fd[1].reads - r1);
	r0 = fd[0].reads, r1 = fd[1].reads;
	CHECK(rd(&d, 505) == 0 && rd(&d, 506) == 0 && rd(&d, 507) == 0 && rd(&d, 1004) == 0 && rd(&d, 510) == 0
		&& d1_is(&d, 1), "the reads after it");
	CHECK(fd[0].reads == r0 && fd[1].reads == r1, "reads inside a burst looked at %u and %u sectors", fd[0].reads - r0, fd[1].reads - r1);
	// the flip started from nothing: its read began the new disk's burst
	CHECK(pause(GAP) == 0 && rd(&d, 510) == 2 && d1_is(&d, 0), "side A's sector after a pause: %d %d", d.image[0], d.image[1]);
	CHECK(rd(&d, 504) == 0 && rd(&d, 505) == 0 && d1_is(&d, 0), "an empty sector right after a flip");
	// a sector with data on D1:'s disk is one read, and no flip
	r0 = fd[0].reads, r1 = fd[1].reads;
	CHECK(pause(GAP) == 0 && rd(&d, 283) == 0 && fd[0].reads == r0 + 1 && fd[1].reads == r1, "a sector with data: %u and %u sectors read",
		fd[0].reads - r0, fd[1].reads - r1);

	// the pause: ATR_FLIP_GAP_MS at least, and a D1: command before it
	cases++;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && rd(&d, 504) == 0 && pause(GAP - 1) == 0 && rd(&d, 504) == 0 && pause(GAP - 1) == 0 && rd(&d, 505) == 0
		&& d1_is(&d, 0), "an empty sector without a pause, and after too short a one");
	CHECK(pause(GAP) == 0 && rd(&d, 505) == 2 && d1_is(&d, 1), "exactly the gap");
	atr_drives_init(&d, 2);
	CHECK(pause(60000) == 0 && rd(&d, 504) == 0 && rd(&d, 1) == 0 && d1_is(&d, 0), "the first command of all");
	CHECK(pause(100000) == 0 && rd(&d, 505) == 2 && d1_is(&d, 1), "a long pause");
	// the clock wraps
	atr_drives_init(&d, 2);
	now_ms = 0xFFFFFF00u;
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 504) == 2 && now_ms < 0x10000 && pause(GAP - 1) == 0 && rd(&d, 510) == 0,
		"the clock's wrap");

	// the sector: empty on D1:'s disk, data on the next
	cases++;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 510) == 0 && pause(GAP) == 0 && rd(&d, 1) == 0
		&& d1_is(&d, 0), "a sector with data on D1:'s disk");
	CHECK(pause(GAP) == 0 && rd(&d, 600) == 0 && pause(GAP) == 0 && rd(&d, 601) == 0 && d1_is(&d, 0), "a sector empty on both disks");
	fd[0].page0[504][64] = 0x80;
	CHECK(pause(GAP) == 0 && rd(&d, 504) == 0 && d1_is(&d, 0), "data on both disks");
	fd[0].page0[504][64] = 0;
	// beyond D1:'s disk, or the next's; sector 0
	fd_blank(1, 128, 1040);
	fd[1].page0[721][0] = fd[1].page0[504][0] = 1;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 721) == 0 && pause(GAP) == 0 && rd(&d, 0) == 0 && pause(GAP) == 0
		&& rd(&d, 1004) == 0 && pause(GAP) == 0 && rd(&d, 65535) == 0 && d1_is(&d, 0), "sectors D1:'s disk doesn't have");
	CHECK(pause(GAP) == 0 && rd(&d, 720) == 0 && pause(GAP) == 0 && rd(&d, 504) == 2 && d1_is(&d, 1), "the last sector, then one with data");
	CHECK(pause(GAP) == 0 && rd(&d, 800) == 0 && pause(GAP) == 0 && rd(&d, 1040) == 0 && d1_is(&d, 1), "sectors the next disk doesn't have");
	// a sector that can't be read is neither empty nor data
	fd_blank(1, 128, 720);
	fd[1].page0[504][0] = fd[1].page0[505][0] = 1;
	atr_drives_init(&d, 2);
	fd[0].fail_sector = 504;
	fd[1].fail_sector = 505;
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 504) == 0 && pause(GAP) == 0 && rd(&d, 505) == 0
		&& d1_is(&d, 0), "a sector that can't be read");
	fd[0].fail_sector = fd[1].fail_sector = 0;
	CHECK(pause(GAP) == 0 && rd(&d, 504) == 2, "... and can again");

	// the read is the burst's first command; status, PERCOM read and other
	// drives' commands are passed over
	cases++;
	static const uint8_t others[] = { 0x50, 0x57, 0x21, 0x4F, 0x3F };
	for (unsigned i = 0; i < sizeof(others); i++) {
		atr_drives_init(&d, 2);
		CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && cmd_go(&d, 0x31, others[i], 700, GO_NONE) == 0 && rd(&d, 504) == 0
			&& d1_is(&d, 0), "command $%02X first after the pause", others[i]);
		CHECK(pause(GAP) == 0 && cmd_go(&d, 0x31, others[i], 504, GO_NONE) == 0 && d1_is(&d, 0),
			"command $%02X for the empty sector flipped", others[i]);
		// (a write before the pause doesn't matter)
		CHECK(pause(GAP) == 0 && rd(&d, 504) == 2, "a read after command $%02X and a pause", others[i]);
	}
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && cmd_go(&d, 0x31, 0x53, 0, GO_NONE) == 0 && cmd_go(&d, 0x31, 0x4E, 0, GO_NONE) == 0
		&& cmd_go(&d, 0x32, 0x52, 504, GO_NONE) == 0 && cmd_go(&d, 0x32, 0x57, 5, GO_NONE) == 0
		&& cmd_go(&d, 0x40, 0x57, 'N', GO_NONE) == 0 && rd(&d, 504) == 2 && d1_is(&d, 1),
		"status, PERCOM, D2: and P: after the pause");
	now_ms += 100;
	uint32_t t0 = now_ms;
	atr_drives_init(&d, 2);
	rd(&d, 1);
	while (now_ms - t0 < GAP)	// a status every 500 ms through the pause
		pause(500), cmd_go(&d, 0x31, 0x53, 0, GO_NONE), cmd_go(&d, 0x32, 0x52, 504, GO_NONE);
	CHECK(rd(&d, 504) == 2, "status commands through the pause");
	// D2:'s empty sectors are nothing
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && cmd_go(&d, 0x32, 0x52, 1, GO_NONE) == 0 && pause(GAP) == 0 && cmd_go(&d, 0x32, 0x52, 510, GO_NONE) == 0
		&& d1_is(&d, 0), "D2:'s empty sector");

	// a DOS 2 disk in D1: has its own rule only; as the next disk it's a disk like any other
	cases++;
	fd_make(0, 128, 720, 10);
	fd_blank(1, 128, 720);
	fd[1].page0[504][0] = 1;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 504) == 0 && pause(GAP) == 0 && rd(&d, 504) == 0 && pause(GAP) == 0
		&& rd(&d, 369) == 0 && d1_is(&d, 0), "a DOS 2 disk flipped at an empty sector");
	// (by its rule to the other disk, whose sector 362 is empty; the DOS 2 disk's isn't)
	CHECK(search_to(&d, 362) == 0 && rd(&d, 361) == 2 && pause(GAP) == 0 && rd(&d, 362) == 2 && d1_is(&d, 0),
		"to a DOS 2 disk: %d %d", d.image[0], d.image[1]);

	// one drive: never
	cases++;
	fd_blank(0, 128, 720);
	atr_drives_init(&d, 1);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 504) == 0 && pause(GAP) == 0 && rd(&d, 505) == 0
		&& d1_is(&d, 0), "one drive flipped");

	// more drives: on to the first disk with data in that sector, or not at all
	cases++;
	for (int i = 0; i < 4; i++)
		fd_blank(i, 128, 720);
	fd[2].page0[504][0] = fd[3].page0[504][0] = 1;
	fd[3].page0[505][0] = 1;
	fd[1].page0[506][0] = 1;
	fdisks[1].num_sectors = 500;
	atr_drives_init(&d, 3);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 504) == 2 && d1_is(&d, 2), "three drives, data on the third: %d %d %d",
		d.image[0], d.image[1], d.image[2]);
	atr_drives_init(&d, 3);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 505) == 0 && pause(GAP) == 0 && rd(&d, 600) == 0 && pause(GAP) == 0
		&& rd(&d, 506) == 0 && d1_is(&d, 0), "three drives, data on none (506: the second disk ends before it, the third has none)");
	fdisks[1].num_sectors = 720;
	fd[2].page0[506][0] = 1;
	CHECK(pause(GAP) == 0 && rd(&d, 507) == 0 && pause(GAP) == 0 && rd(&d, 506) == 2 && d1_is(&d, 1),
		"three drives, data on the second and third: %d %d %d", d.image[0], d.image[1], d.image[2]);
	// (D1: has disk 1, then 2, 0.) Disk 1's 504 is empty, disk 2's isn't
	CHECK(pause(GAP) == 0 && rd(&d, 504) == 2 && d1_is(&d, 2), "... and on: %d %d %d", d.image[0], d.image[1], d.image[2]);
	atr_drives_init(&d, 4);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 505) == 2 && d1_is(&d, 3), "four drives, data on the fourth: %d %d %d %d",
		d.image[0], d.image[1], d.image[2], d.image[3]);
	CHECK(pause(GAP) == 0 && rd(&d, 600) == 0 && pause(GAP) == 0 && rd(&d, 1) == 0 && d1_is(&d, 3), "four drives, data on none");
	// (D1: has disk 3, then 0, 1, 2.) Past disk 0 to disk 1
	CHECK(pause(GAP) == 0 && rd(&d, 506) == 2 && d1_is(&d, 1), "four drives, two disks on: %d %d %d %d",
		d.image[0], d.image[1], d.image[2], d.image[3]);

	// the retry rule's flip on the same command is the one flip: one disk on
	cases++;
	atr_drives_init(&d, 3);
	CHECK(rd(&d, 504) == 0 && pause(GAP) == 0 && rd(&d, 504) == 2 && d1_is(&d, 1), "a retry of an empty sector: %d %d %d",
		d.image[0], d.image[1], d.image[2]);
	fd[1].page0[504][0] = 1;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 504) == 0 && pause(GAP) == 0 && rd(&d, 504) == 2 && d1_is(&d, 1), "... with two drives");
	fd[1].page0[504][0] = 0;
	// the swap key at that read: the key's swap, and no flip as well
	atr_drives_init(&d, 3);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && cmd_go(&d, 0x31, 0x52, 506, GO_SELECT) == 1 && d1_is(&d, 1),
		"SELECT at an empty sector's read: %d %d %d", d.image[0], d.image[1], d.image[2]);

	// 256-byte sectors: all of the sector counts (sectors 1-3: 128 bytes); 512 too
	cases++;
	fd_blank(0, 256, 720);
	fd_blank(1, 256, 720);
	fd[0].hi_data = 504;	// D1:'s 504: data in its second half only
	fd[1].hi_data = 505;	// the next disk's 505 too
	fd[1].page0[2][0] = 1;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0, "sector 1");
	r0 = fd[0].reads, r1 = fd[1].reads;
	CHECK(pause(GAP) == 0 && rd(&d, 504) == 0 && d1_is(&d, 0), "data in the second half of D1:'s sector");
	CHECK(fd[0].reads == r0 + 2 && fd[1].reads == r1, "... read %u and %u pages", fd[0].reads - r0, fd[1].reads - r1);
	r0 = fd[0].reads, r1 = fd[1].reads;
	CHECK(pause(GAP) == 0 && rd(&d, 505) == 2 && d1_is(&d, 1), "data in the second half of the next disk's sector");
	CHECK(fd[0].reads == r0 + 2 && fd[1].reads == r1 + 2 + 1, "... read %u and %u pages", fd[0].reads - r0, fd[1].reads - r1);
	fd[0].hi_zero = false;	// (pages after the first: $4A)
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 4) == 0 && pause(GAP) == 0 && rd(&d, 2) == 2 && d1_is(&d, 1),
		"sector 4 is 256 bytes, sector 2 is 128");
	fd_blank(0, 512, 720);
	fd[0].hi_zero = false;
	fd_blank(1, 512, 720);
	fd[1].hi_data = 505;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 504) == 0 && d1_is(&d, 0), "512-byte sectors, data after the first 128");
	fd[0].hi_zero = true;
	CHECK(pause(GAP) == 0 && rd(&d, 505) == 2 && d1_is(&d, 1), "512-byte sectors");
	// disks of different sector sizes
	fd_blank(0, 128, 720);
	fd_blank(1, 256, 720);
	fd[1].hi_data = 505;
	atr_drives_init(&d, 2);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 505) == 2 && d1_is(&d, 1), "a 128-byte disk, then a 256-byte one");
}

// ---- more disks than drives: only D1: gets disks 5-10, D2:-D4: never change ----

// the SELECT key let go at one D1: command and held at the next: 1 if D1:'s disk changed
static int select_swap(atr_drives_t *d)
{
	atr_drives_command(d, 0x31, GO_NONE);
	return atr_drives_command(d, 0x31, GO_SELECT);
}

// sector 1 of the disk in `device`, read as atr400_run does: its first byte, -1 if no drive answers
static int id_of(atr_drives_t *d, uint8_t device)
{
	static uint8_t buf[512];
	uint8_t cfb[4] = { device, 0x52, 1, 0 };
	int unit = atr_drives_unit(d, device);
	if (unit < 0)
		return -1;
	atr_disk_t *disk = &fdisks[d->image[unit]];
	disk->unit = (uint8_t)unit;
	return atr_sio_command(disk, cfb, buf) == SIO_OK ? buf[0] : -2;
}

// D1: has disk `first`, D2:-D4: disks 1-3 (those of them that the list has), and no drive is past them
static int drives_have(atr_drives_t *d, unsigned n, unsigned first)
{
	for (unsigned u = 0; u < 8; u++) {
		int want = u == 0 ? 0xD0 + (int)first : u < n && u < 4 ? 0xD0 + (int)u : -1;
		if (id_of(d, (uint8_t)(0x31 + u)) != want)
			return 0;
	}
	return d1_is(d, (int)first);
}

// The user's rule (2026-12-01, after "it swaps out disk 2 from drive 2 but
// doesn't return it" on merge-all): D1: moves alone, D2:-D4: never change, a
// disk may be in two drives at once. Both drives then have the one image
// (atr400_run: mountedATRs[image], one FIL): what either writes, the other
// reads. SELECT and auto-flip in any order, with D2: and D3: used between
static int wr_dev(atr_drives_t *d, uint8_t device, uint8_t v)
{
	uint8_t w[128] = { v }, cfb[4] = { device, 0x50, 1, 0 };
	int unit = atr_drives_unit(d, device);
	atr_disk_t *disk = &disks[d->image[unit]];
	disk->unit = (uint8_t)unit;
	return atr_sio_command(disk, cfb, w);
}

static void test_two_places(void)
{
	atr_drives_t d;
	uint8_t got;
	for (unsigned n = 2; n <= 3; n++) {
		cases++;
		for (int i = 0; i < 3; i++)
			disks[i] = (atr_disk_t){ .sector_size = 128, .num_sectors = 720, .read_page = fake_read, .write_page = fake_write, .format = fake_format, .ctx = &fill[i] };
		atr_drives_init(&d, n);
		for (unsigned k = 1; k <= 3 * n; k++) {
			CHECK(read_dev(&d, 0x31, GO_NONE, &got) == SIO_OK && read_dev(&d, 0x31, GO_SELECT, &got) == SIO_OK
				&& got == fill[k % n] && d.image[0] == k % n, "%u disks, SELECT %u: D1: $%02X", n, k, got);
			CHECK(read_dev(&d, 0x32, GO_SELECT, &got) == SIO_OK && got == fill[1] && d.image[1] == 1, "%u disks, SELECT %u: D2: $%02X", n, k, got);
			CHECK(n < 3 || (read_dev(&d, 0x33, GO_NONE, &got) == SIO_OK && got == fill[2]), "%u disks, SELECT %u: D3: $%02X", n, k, got);
			if (d.image[0] == 1) {	// disk 2 in D1: and D2:: a write through each, read through the other
				uint8_t v = (uint8_t)(0x10 + k);
				CHECK(wr_dev(&d, 0x31, v) == SIO_OK && read_dev(&d, 0x32, GO_NONE, &got) == SIO_OK && got == v, "D1:'s write, D2: reads $%02X", got);
				CHECK(wr_dev(&d, 0x32, v + 1) == SIO_OK && read_dev(&d, 0x31, GO_NONE, &got) == SIO_OK && got == v + 1, "D2:'s write, D1: reads $%02X", got);
			}
		}
		fill[1] = 0xB2;
	}
	// auto-flip (a probe, a pause, the same again) between SELECTs: D1: alone
	cases++;
	for (int i = 0; i < 3; i++) {
		fd_blank(i, 128, 720);
		fd[i].page0[1][0] = (uint8_t)(0xD0 + i);
	}
	atr_drives_init(&d, 3);
	CHECK(select_swap(&d) && drives_have(&d, 3, 1), "SELECT: D1: %d, D2: %d, D3: %d", d.image[0], d.image[1], d.image[2]);
	CHECK(pause(GAP) == 0 && rd(&d, 500) == 0 && id_of(&d, 0x32) == 0xD1 && pause(GAP) == 0 && rd(&d, 500) == 2
		&& drives_have(&d, 3, 2), "a flip: D1: %d, D2: %d, D3: %d", d.image[0], d.image[1], d.image[2]);
	CHECK(select_swap(&d) && drives_have(&d, 3, 0) && select_swap(&d) && drives_have(&d, 3, 1),
		"SELECT after the flip: D1: %d, D2: %d, D3: %d", d.image[0], d.image[1], d.image[2]);
}

static void test_many(void)
{
	atr_drives_t d;
	static const unsigned counts[] = { 1, 2, 4, 5, 10 };
	const unsigned ncounts = sizeof(counts) / sizeof(counts[0]);

	// the SELECT key: D1: goes through the whole list, in its order, and
	// from the last disk to the first; with one disk nothing moves
	for (unsigned c = 0; c < ncounts; c++) {
		unsigned n = counts[c];
		cases++;
		for (unsigned i = 0; i < ATR_MAX_DISKS; i++) {
			fd_blank((int)i, 128, 720);
			fd[i].page0[1][0] = (uint8_t)(0xD0 + i);
		}
		atr_drives_init(&d, n);
		CHECK(d.disks == n && d.n == (n < 4 ? n : 4) && drives_have(&d, n, 0), "%u disks at the start", n);
		for (unsigned k = 1; k <= 2 * n + 1; k++) {
			int moved = select_swap(&d);
			CHECK(moved == (n > 1), "%u disks, SELECT %u: %s", n, k, moved ? "moved" : "didn't move");
			CHECK(drives_have(&d, n, n > 1 ? k % n : 0), "%u disks, after SELECT %u: D1: has disk %d, D2:-D4: %d %d %d", n, k,
				d.image[0], d.image[1], d.image[2], d.image[3]);
		}
	}

	// the DOS 2 directory search: every disk in turn, each with its own
	// directory end (361 + i % 8), looked up once per disk
	for (unsigned c = 0; c < ncounts; c++) {
		unsigned n = counts[c];
		cases++;
		for (unsigned i = 0; i < ATR_MAX_DISKS; i++)
			fd_make((int)i, 128, 720, 8 * (i % 8));
		atr_drives_init(&d, n);
		for (unsigned k = 0; k < 3 * n; k++) {
			unsigned disk = k % n;
			for (uint16_t s = k ? 362 : 361; s <= 361 + disk % 8; s++)
				CHECK(rd(&d, s) == 0, "%u disks, disk %u: sector %u flipped", n, disk, s);
			int r = rd(&d, 361);
			CHECK(r == (n > 1 ? 2 : 0) && d1_is(&d, (int)((k + 1) % n)), "%u disks: the search after disk %u's: %d, D1: has %d", n, disk, r, d.image[0]);
		}
		for (unsigned i = 0; i < ATR_MAX_DISKS; i++) {
			unsigned want = n > 1 && i < n ? i % 8 + 2 : 0;	// the VTOC and the directory up to its end, once
			CHECK(fd[i].reads == want, "%u disks: disk %u's directory took %u reads, want %u", n, i, fd[i].reads, want);
		}
	}

	// a probe, a pause, the same again: every disk in turn
	for (unsigned c = 0; c < ncounts; c++) {
		unsigned n = counts[c];
		cases++;
		for (unsigned i = 0; i < ATR_MAX_DISKS; i++) {
			fd_blank((int)i, 128, 720);
			fd[i].page0[4][0] = 1;		// (not empty: the third rule has nothing to say)
		}
		atr_drives_init(&d, n);
		CHECK(rd(&d, 4) == 0, "%u disks: the first probe", n);
		for (unsigned k = 0; k < 2 * n + 1; k++) {
			int r = (pause(GAP), rd(&d, 4));
			CHECK(r == (n > 1 ? 2 : 0) && d1_is(&d, (int)((k + 1) % n)), "%u disks: retry %u: %d, D1: has %d", n, k, r, d.image[0]);
		}
	}

	// the empty sector, ten disks: on to the first disk after D1:'s, in the
	// list's order and round to the first, that has data there
	cases++;
	for (unsigned i = 0; i < ATR_MAX_DISKS; i++)
		fd_blank((int)i, 128, 720);
	fd[2].page0[600][0] = fd[7].page0[600][0] = 1;	// 600: disks 2 and 7
	fd[0].page0[601][0] = 1;						// 601: disk 0
	fd[9].page0[602][0] = 1;						// 602: disk 9
	fd[0].page0[605][0] = 1;						// 605: disk 0
	fd[8].page0[606][0] = 1;						// 606: disk 8
	atr_drives_init(&d, 10);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 600) == 2 && d1_is(&d, 2), "ten disks, data on the third and eighth: D1: has %d", d.image[0]);
	CHECK(rd(&d, 600) == 0 && rd(&d, 601) == 0 && d1_is(&d, 2), "... and the reads after it");
	CHECK(pause(GAP) == 0 && rd(&d, 601) == 2 && d1_is(&d, 0), "from disk 3 round to disk 1 (8 on): D1: has %d", d.image[0]);
	CHECK(pause(GAP) == 0 && rd(&d, 602) == 2 && d1_is(&d, 9), "from disk 1 to disk 10 (9 on, the most): D1: has %d", d.image[0]);
	unsigned before[ATR_MAX_DISKS];
	for (unsigned i = 0; i < ATR_MAX_DISKS; i++)
		before[i] = fd[i].reads;
	CHECK(pause(GAP) == 0 && rd(&d, 604) == 0 && d1_is(&d, 9), "data on none: D1: has %d", d.image[0]);
	for (unsigned i = 0; i < ATR_MAX_DISKS; i++)	// each disk looked at once: 9 steps at most
		CHECK(fd[i].reads == before[i] + 1, "data on none: disk %u read %u times", i, fd[i].reads - before[i]);
	CHECK(pause(GAP) == 0 && rd(&d, 605) == 2 && d1_is(&d, 0), "from disk 10 to disk 1 (1 on): D1: has %d", d.image[0]);
	CHECK(pause(GAP) == 0 && rd(&d, 602) == 2 && d1_is(&d, 9) && pause(GAP) == 0 && rd(&d, 600) == 2 && d1_is(&d, 2),
		"from disk 10 past disks 1 and 2 to disk 3: D1: has %d", d.image[0]);
	CHECK(pause(GAP) == 0 && rd(&d, 606) == 2 && d1_is(&d, 8) && pause(GAP) == 0 && rd(&d, 600) == 2 && d1_is(&d, 2),
		"from disk 9 round to disk 3, not back to disk 8: D1: has %d", d.image[0]);
	// five disks: the disk beyond the drives, and round from it
	atr_drives_init(&d, 5);
	fd[4].page0[610][0] = fd[3].page0[611][0] = 1;
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 610) == 2 && d1_is(&d, 4), "five disks, data on the fifth: D1: has %d", d.image[0]);
	CHECK(pause(GAP) == 0 && rd(&d, 611) == 2 && d1_is(&d, 3), "five disks, from the fifth round to the fourth: D1: has %d", d.image[0]);
	// (disks the list doesn't have are never looked at: 602's data is on disk 10)
	CHECK(pause(GAP) == 0 && rd(&d, 602) == 0 && d1_is(&d, 3), "five disks: a sector only the tenth has");
	// four disks, as before: D1: gets the disks D2:-D4: have
	atr_drives_init(&d, 4);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 611) == 2 && d1_is(&d, 3), "four disks, data on the fourth: D1: has %d", d.image[0]);

	// the quick test disks (tests/mkdisktest.py, disktest.asm): the boot, then
	// at each key, seconds apart, a filler sector (17 and 18 in turn) and the
	// marker (16), all with data on every disk: auto-flip must never take a
	// key for a retry, so D1: only moves with SELECT, and then one disk
	cases++;
	for (unsigned i = 0; i < ATR_MAX_DISKS; i++) {
		fd_blank((int)i, 128, 18);
		for (uint16_t s = 1; s <= 6; s++)
			fd[i].page0[s][0] = 0x60;
		fd[i].page0[16][4] = (uint8_t)(i + 1);
		fd[i].page0[17][0] = 0x55;
		fd[i].page0[18][0] = 0xAA;
	}
	atr_drives_init(&d, 10);
	for (uint16_t s = 1; s <= 6; s++)
		CHECK(rd(&d, s) == 0, "test disk: boot sector %u", s);
	for (unsigned k = 0, at = 0; k < 45; k++) {
		int select = k % 3 == 2;
		int r = (k ? pause(k % 2 ? 2000 : 30000) : 0) | cmd_go(&d, 0x31, 0x52, (uint16_t)(17 + k % 2), select ? GO_SELECT : GO_NONE);
		r |= rd(&d, 16) << 4 | cmd_go(&d, 0x32, 0x52, 16, GO_NONE) << 8 | cmd_go(&d, 0x34, 0x52, 16, GO_NONE) << 12;
		if (select)
			at = (at + 1) % 10;
		CHECK(r == (select ? 1 : 0) && d1_is(&d, (int)at), "test disk, key %u%s: $%X, D1: has disk %d, want %u", k, select ? " with SELECT" : "", r, d.image[0], at);
	}

	// a save disk in D2: stays there, whatever moves D1: (the key, a
	// search, a retry, an empty sector), with ten disks and with two
	for (unsigned n = 2; n <= 10; n += 8) {
		cases++;
		for (unsigned i = 0; i < ATR_MAX_DISKS; i++) {
			if (i % 2)
				fd_make((int)i, 128, 720, 3);	// DOS 2 disks: the odd ones (D2:'s too)
			else
				fd_blank((int)i, 128, 720);
			fd[i].page0[1][0] = (uint8_t)(0xD0 + i);
			fd[i].page0[4][0] = 1;
		}
		fd[n == 2 ? 1 : 6].page0[650][0] = 1;
		atr_drives_init(&d, n);
		unsigned at = 0;
		for (unsigned k = 0; k < 40; k++) {
			int r;
			if (k % 4 == 3) {	// the key
				r = select_swap(&d) ? 2 : 0;
				at = (at + 1) % n;
			}
			else if (at % 2) {	// a DOS 2 disk: a search, and the next
				r = (rd(&d, 361), rd(&d, 361));
				at = (at + 1) % n;
			}
			else if (k % 4 == 2 && n == 10 && at < 6) {	// an empty sector: on to disk 6 (the seventh)
				r = (rd(&d, 1), pause(GAP), rd(&d, 650));
				at = 6;
			}
			else {				// a retry
				r = (pause(GAP), rd(&d, 4), pause(GAP), rd(&d, 4));
				at = (at + 1) % n;
			}
			CHECK(r == 2 && drives_have(&d, n, at), "%u disks, step %u: %d, D1: has disk %d (want %u), D2:-D4: %d %d %d", n, k, r,
				d.image[0], at, d.image[1], d.image[2], d.image[3]);
		}
	}
}

// the swap key and auto-flip
static void test_search_select(void)
{
	atr_drives_t d;
	cases++;
	fd_make(0, 128, 720, 10);
	fd_make(1, 128, 720, 10);
	fd_make(2, 128, 720, 10);
	atr_drives_init(&d, 3);
	CHECK(rd(&d, 1) == 0, "the key up once");
	// SELECT held at the second search: the key's swap, and no flip as well
	CHECK(search_to(&d, 362) == 0 && cmd_go(&d, 0x31, 0x52, 361, GO_SELECT) == 1 && d1_is(&d, 1),
		"SELECT at the second search: %d %d %d", d.image[0], d.image[1], d.image[2]);
	// ... still held through the search of the new disk and the next: that one flips
	CHECK(cmd_go(&d, 0x31, 0x52, 362, GO_SELECT) == 0 && cmd_go(&d, 0x31, 0x52, 361, GO_SELECT) == 2
		&& d1_is(&d, 2), "SELECT held, the next disk's second search");
	// the key in the middle of a search: the new disk's search starts at its 361
	CHECK(cmd_go(&d, 0x31, 0x52, 362, GO_NONE) == 0, "release");
	CHECK(rd(&d, 361) == 2 && cmd_go(&d, 0x31, 0x52, 362, GO_SELECT) == 1 && rd(&d, 361) == 0 && d1_is(&d, 1),
		"SELECT at the directory's second sector, then 361");
	CHECK(rd(&d, 362) == 0 && rd(&d, 361) == 2 && d1_is(&d, 2), "a search after that");
	// the key at another command after a whole search
	CHECK(rd(&d, 362) == 0 && cmd_go(&d, 0x31, 0x53, 0, GO_SELECT) == 1 && rd(&d, 361) == 0 && d1_is(&d, 0),
		"SELECT at a status command after a search");
	// auto-flip doesn't change what the key has seen: a flip, then a swap, held: no second swap
	CHECK(rd(&d, 362) == 0, "release");
	CHECK(cmd_go(&d, 0x31, 0x52, 361, GO_NONE) == 2 && cmd_go(&d, 0x31, 0x52, 362, GO_SELECT) == 1
		&& cmd_go(&d, 0x31, 0x52, 361, GO_SELECT) == 0 && cmd_go(&d, 0x31, 0x52, 362, GO_SELECT) == 0
		&& cmd_go(&d, 0x31, 0x52, 361, GO_SELECT) == 2 && cmd_go(&d, 0x31, 0x52, 362, GO_SELECT) == 0
		&& d1_is(&d, 0), "flip, swap, flip: %d %d %d", d.image[0], d.image[1], d.image[2]);
	// SELECT held from the start: no swap, and searches flip
	atr_drives_init(&d, 3);
	CHECK(cmd_go(&d, 0x31, 0x52, 361, GO_SELECT) == 0 && cmd_go(&d, 0x31, 0x52, 362, GO_SELECT) == 0
		&& cmd_go(&d, 0x31, 0x52, 361, GO_SELECT) == 2 && d1_is(&d, 1), "SELECT held from the start");

	// disks without a directory: SELECT held at the retry is the key's swap, and no flip as well
	cases++;
	for (int i = 0; i < 3; i++)
		fd[i].page0[360][0] = 0;
	atr_drives_init(&d, 3);
	CHECK(rd(&d, 1) == 0 && pause(GAP) == 0 && rd(&d, 600) == 0 && pause(GAP) == 0
		&& cmd_go(&d, 0x31, 0x52, 600, GO_SELECT) == 1 && d1_is(&d, 1),
		"SELECT at the retry: %d %d %d", d.image[0], d.image[1], d.image[2]);
	// ... and the swap's read began the new disk's bursts
	CHECK(pause(GAP) == 0 && cmd_go(&d, 0x31, 0x52, 600, GO_SELECT) == 2 && d1_is(&d, 2), "the retry after the swap");
	// the key at another command between probe and retry: the swap only
	CHECK(cmd_go(&d, 0x31, 0x53, 0, GO_NONE) == 0 && pause(GAP) == 0 && cmd_go(&d, 0x31, 0x53, 0, GO_SELECT) == 1
		&& rd(&d, 600) == 0 && d1_is(&d, 0), "SELECT at a status command before the retry");
}

// ---- the printer ----
static void text_is(const char *what, const uint8_t *rec, size_t n, const char *want)
{
	char out[64];
	memset(out, '#', sizeof(out));
	size_t len = atr_prn_text(rec, n, out);
	cases++;
	CHECK(len == strlen(want) && memcmp(out, want, len) == 0, "%s: \"%.*s\" (%u), want \"%s\"", what, (int)len, out, (unsigned)len, want);
	CHECK(len <= n + 1 && out[n + 1] == '#', "%s: wrote past n + 1 bytes", what);
}

static void test_text(void)
{
	uint8_t rec[40];
	// a line, its EOL, the handler's padding (blanks; any bytes are dropped)
	memset(rec, ' ', sizeof(rec));
	memcpy(rec, "HELLO, WORLD\x9B", 13);
	text_is("a line", rec, 40, "HELLO, WORLD\r\n");
	memset(rec + 13, 0x9B, 27);
	text_is("EOLs in the padding", rec, 40, "HELLO, WORLD\r\n");
	memset(rec + 13, 'X', 27);
	text_is("junk in the padding", rec, 40, "HELLO, WORLD\r\n");
	// an empty line
	rec[0] = 0x9B;
	text_is("an empty line", rec, 40, "\r\n");
	// a full record without an EOL: the line goes on in the next record
	memcpy(rec, "0123456789012345678901234567890123456789", 40);
	text_is("40 characters", rec, 40, "0123456789012345678901234567890123456789");
	rec[39] = 0x9B;
	text_is("39 characters and the EOL", rec, 40, "012345678901234567890123456789012345678\r\n");
	// sideways (29 bytes) and double width (20) records
	text_is("29 bytes", rec, 29, "01234567890123456789012345678");
	rec[19] = 0x9B;
	text_is("20 bytes", rec, 20, "0123456789012345678\r\n");
	text_is("no bytes", rec, 0, "");
	// tab, inverse characters, control characters, the top of ASCII
	static const uint8_t mix[] = { 'A', 0x7F, 'B', 'a' | 0x80, 'z' | 0x80, ' ' | 0x80, 0x00, 0x1B, 0x1F, 0x80, 0x9A, 0x9C,
		0xFF, '~', '{', '`', 0x7D, 0x9B, 'Q' };
	text_is("mixed", mix, sizeof(mix), "A\tBaz ......\t~{`}\r\n");
}

static void test_command(void)
{
	uint8_t buf[512], cfb[4] = { 0x40, 0x57, 'N', 0 };
	char text[64];
	size_t len = 99;
	cases++;
	memset(buf, ' ', sizeof(buf));
	memcpy(buf, "READY\x9B", 6);
	CHECK(atr_prn_command(cfb, buf, 40, text, &len) == SIO_OK && len == 7 && memcmp(text, "READY\r\n", 7) == 0, "'W': %u bytes", (unsigned)len);
	cfb[2] = 'S';	// sideways: the length is the caller's (DBYT)
	CHECK(atr_prn_command(cfb, buf, 29, text, &len) == SIO_OK && len == 7, "'W' sideways: %u bytes", (unsigned)len);
	CHECK(atr_prn_command(cfb, buf, 0, text, &len) == SIO_OK && len == 0, "'W' without data: %u bytes", (unsigned)len);
	// status
	cfb[1] = 0x53;
	memset(buf, 0xEE, 8);
	len = 99;
	CHECK(atr_prn_command(cfb, buf, 0, text, &len) == SIO_OK && len == 0, "'S'");
	CHECK(buf[0] == 0 && buf[1] == 0 && buf[2] == 30 && buf[3] == 0 && buf[4] == 0xEE, "status block %u %u %u %u", buf[0], buf[1], buf[2], buf[3]);
	// anything else is refused, and makes no text
	static const uint8_t others[] = { 0x52, 0x50, 0x21, 0x3F, 0x4E, 0x00, 0xFF };
	for (unsigned i = 0; i < sizeof(others); i++) {
		cfb[1] = others[i];
		len = 99;
		CHECK(atr_prn_command(cfb, buf, 40, text, &len) == SIO_NAK && len == 0, "command $%02X accepted", others[i]);
	}
	// P2: and others aren't there
	cfb[0] = 0x41;
	cfb[1] = 0x57;
	len = 99;
	CHECK(atr_prn_command(cfb, buf, 40, text, &len) == SIO_TIMEOUT && len == 0, "device $41 answered");
}

// ---- the print files: /PRINTER/TEXTFILEnnnn.TXT ----
static void test_file_names(void)
{
	char path[ATR_PRN_PATH_SIZE + 4];
	cases++;
	CHECK(strcmp(ATR_PRN_DIR, "/PRINTER") == 0, "the print files' folder is %s", ATR_PRN_DIR);
	static const struct { unsigned n; const char *path; } paths[] = {
		{ 1, "/PRINTER/TEXTFILE0001.TXT" }, { 2, "/PRINTER/TEXTFILE0002.TXT" }, { 10, "/PRINTER/TEXTFILE0010.TXT" },
		{ 123, "/PRINTER/TEXTFILE0123.TXT" }, { 4321, "/PRINTER/TEXTFILE4321.TXT" }, { 9999, "/PRINTER/TEXTFILE9999.TXT" },
	};
	for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
		memset(path, '#', sizeof(path));
		atr_prn_file_path(paths[i].n, path);
		CHECK(strcmp(path, paths[i].path) == 0 && path[ATR_PRN_PATH_SIZE] == '#', "file %u is %.30s", paths[i].n, path);
		// ... and its name gives the number back
		CHECK(atr_prn_file_number(path + sizeof(ATR_PRN_DIR)) == (int)paths[i].n, "the number of %s", path);
	}
	static const struct { const char *name; int n; } names[] = {
		{ "TEXTFILE0001.TXT", 1 }, { "textfile0042.txt", 42 }, { "TextFile9999.Txt", 9999 }, { "TEXTFILE0000.TXT", 0 },
		// not print files: three and five digits, other names, no or another extension, more after it
		{ "TEXTFILE001.TXT", -1 }, { "TEXTFILE00001.TXT", -1 }, { "TEXTFILE10000.TXT", -1 }, { "TEXTFILE.TXT", -1 },
		{ "TEXTFILE12A4.TXT", -1 }, { "TEXTFILE-123.TXT", -1 }, { "TEXTFILE 123.TXT", -1 }, { "TEXTFILE+123.TXT", -1 },
		{ "TEXTFIL0001.TXT", -1 }, { "XTEXTFILE0001.TXT", -1 }, { "TEXTFILE0001", -1 }, { "TEXTFILE0001.TX", -1 },
		{ "TEXTFILE0001.TXT2", -1 }, { "TEXTFILE0001.TXT.BAK", -1 }, { "TEXTFILE0001.DOC", -1 }, { "TEXTFI~1.TXT", -1 },
		{ "PRINTER.TXT", -1 }, { "README.TXT", -1 }, { "", -1 }, { "TEXTFILE", -1 }, { "TEXTFILE0001.", -1 },
	};
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		CHECK(atr_prn_file_number(names[i].name) == names[i].n, "\"%s\" is number %d, want %d", names[i].name,
			atr_prn_file_number(names[i].name), names[i].n);
}

static atr_prn_scan_t scan;

static unsigned next_of(const char *const names[], size_t n)
{
	atr_prn_scan_init(&scan);
	for (size_t i = 0; i < n; i++)
		atr_prn_scan_name(&scan, names[i]);
	return atr_prn_scan_next(&scan);
}
#define NEXT_OF(...) next_of((const char *const[]){ __VA_ARGS__ }, sizeof((const char *const[]){ __VA_ARGS__ }) / sizeof(char *))

static void test_file_numbers(void)
{
	char name[ATR_PRN_PATH_SIZE];
	cases++;
	atr_prn_scan_init(&scan);
	CHECK(atr_prn_scan_next(&scan) == 1, "an empty folder: file %u", atr_prn_scan_next(&scan));
	CHECK(NEXT_OF("README.TXT", "PRINTER.TXT", "TEXTFILE001.TXT", "NOTES") == 1, "a folder with other files only");
	CHECK(NEXT_OF("TEXTFILE0001.TXT") == 2, "after 0001");
	CHECK(NEXT_OF("TEXTFILE0001.TXT", "TEXTFILE0002.TXT", "TEXTFILE0003.TXT") == 4, "after 0001-0003");
	// the highest + 1, not the first gap; in any order, any case
	CHECK(NEXT_OF("TEXTFILE0001.TXT", "TEXTFILE0007.TXT") == 8, "after 0001 and 0007 (a gap)");
	CHECK(NEXT_OF("textfile0007.txt", "TEXTFILE0003.TXT", "README.TXT", "TEXTFILE0005.TXT") == 8, "after 0007, 0003, 0005");
	CHECK(NEXT_OF("TEXTFILE0500.TXT") == 501, "after 0500 alone");
	CHECK(NEXT_OF("TEXTFILE0000.TXT") == 1, "after 0000");
	CHECK(NEXT_OF("TEXTFILE9998.TXT") == 9999, "after 9998");
	// names that aren't print files don't count, whatever their digits
	CHECK(NEXT_OF("TEXTFILE0002.TXT", "TEXTFILE00009.TXT", "TEXTFILE0100.DOC", "XTEXTFILE0300.TXT") == 3, "others with digits");
	// the same file twice changes nothing
	CHECK(NEXT_OF("TEXTFILE0004.TXT", "TEXTFILE0004.TXT") == 5, "a file seen twice");
	// 9999 is there: the lowest free number
	CHECK(NEXT_OF("TEXTFILE9999.TXT") == 1, "9999 alone: file %u", atr_prn_scan_next(&scan));
	CHECK(NEXT_OF("TEXTFILE9999.TXT", "TEXTFILE0001.TXT", "TEXTFILE0002.TXT", "TEXTFILE0004.TXT") == 3, "9999, 0001, 0002, 0004");
	CHECK(NEXT_OF("TEXTFILE9999.TXT", "TEXTFILE0000.TXT") == 1, "9999 and 0000: never file 0");
	// a full folder: every number from 1 taken
	atr_prn_scan_init(&scan);
	for (unsigned n = 1; n <= ATR_PRN_FILE_MAX; n++) {
		atr_prn_file_path(n, name);
		atr_prn_scan_name(&scan, name + sizeof(ATR_PRN_DIR));
		if (n == 9998)
			CHECK(atr_prn_scan_next(&scan) == 9999, "after 0001-9998");
	}
	CHECK(atr_prn_scan_next(&scan) == 0, "a full folder: file %u", atr_prn_scan_next(&scan));
	// ... and with one number free again, that one
	for (unsigned gap = 1; gap < ATR_PRN_FILE_MAX; gap += 617) {
		atr_prn_scan_init(&scan);
		for (unsigned n = 1; n <= ATR_PRN_FILE_MAX; n++)
			if (n != gap) {
				atr_prn_file_path(n, name);
				atr_prn_scan_name(&scan, name + sizeof(ATR_PRN_DIR));
			}
		CHECK(atr_prn_scan_next(&scan) == gap, "all but %u: file %u", gap, atr_prn_scan_next(&scan));
	}
}

// a new file: at the first record, and after 10 s or more without one
static void test_new_file(void)
{
	cases++;
	CHECK(ATR_PRN_NEW_FILE_MS == 10000, "the pause for a new file: %u ms", (unsigned)ATR_PRN_NEW_FILE_MS);
	CHECK(atr_prn_new_file(false, 0, 0), "the first record");
	CHECK(atr_prn_new_file(false, 0, 5), "the first record, whatever the time");
	CHECK(atr_prn_new_file(false, 123456, 123457), "the first record after a start (the last time is stale)");
	CHECK(!atr_prn_new_file(true, 1000, 1000), "the next record at once");
	CHECK(!atr_prn_new_file(true, 1000, 3000), "2 s later");
	CHECK(!atr_prn_new_file(true, 1000, 10999), "9.999 s later");
	CHECK(atr_prn_new_file(true, 1000, 11000), "10 s later");
	CHECK(atr_prn_new_file(true, 1000, 11001), "10.001 s later");
	CHECK(atr_prn_new_file(true, 1000, 3600000), "an hour later");
	// the clock's wrap (49.7 days)
	CHECK(!atr_prn_new_file(true, 0xFFFFF000u, 0x00000010u), "4 s later, over the clock's wrap");
	CHECK(!atr_prn_new_file(true, 0xFFFFF000u, 0xFFFFF000u + 9999u), "9.999 s later, over the wrap");
	CHECK(atr_prn_new_file(true, 0xFFFFF000u, 0xFFFFF000u + 10000u), "10 s later, over the wrap");
	// a print as the firmware sees it (prn_command): records with their
	// times; a status command isn't output and changes nothing
	static const struct { uint32_t ms; bool status, new_file; } run[] = {
		{ 5000, false, true }, { 5020, false, false }, { 9000, true, false }, { 14999, false, false },
		{ 20000, true, false }, { 24998, false, false },	// 9.999 s after the last record, whatever the status command
		{ 34998, false, true }, { 35000, false, false }, { 60000, true, false }, { 60001, false, true },
	};
	bool printed = false;
	uint32_t last = 0;
	for (size_t i = 0; i < sizeof(run) / sizeof(run[0]); i++) {
		if (run[i].status)
			continue;
		CHECK(atr_prn_new_file(printed, last, run[i].ms) == run[i].new_file, "the record at %u ms: %s", (unsigned)run[i].ms,
			run[i].new_file ? "a new file" : "the same file");
		printed = true;
		last = run[i].ms;
	}
}

int main(void)
{
	test_file_names();
	test_file_numbers();
	test_new_file();
	test_units();
	test_swap();
	test_disks();
	test_dir_end();
	test_search();
	test_probe();
	test_empty();
	test_many();
	test_search_select();
	test_two_places();
	test_text();
	test_command();
	printf("test_atr_dev: %s (%d cases, %d failure%s)\n", fails ? "FAIL" : "PASS", cases, fails, fails == 1 ? "" : "s");
	return fails ? 1 : 0;
}
