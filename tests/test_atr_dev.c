/*
 * Host unit tests for atr_dev.c, the 400/800 ATR mode's drive list (the
 * disk swap key) and printer (a record's text, the print file's name).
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

static int order_is(const atr_drives_t *d, int a, int b, int c, int e)
{
	return d->image[0] == a && d->image[1] == b && d->image[2] == c && d->image[3] == e;
}

static void test_units(void)
{
	cases++;
	for (unsigned n = 1; n <= 4; n++) {
		atr_drives_t d;
		atr_drives_init(&d, n);
		CHECK(d.n == n && order_is(&d, 0, 1, 2, 3), "init, %u drives", n);
		for (unsigned dev = 0; dev < 256; dev++) {
			int want = dev >= 0x31 && dev < 0x31 + n ? (int)dev - 0x31 : -1;
			CHECK(atr_drives_unit(&d, (uint8_t)dev) == want, "%u drives: device $%02X is unit %d", n, dev, atr_drives_unit(&d, (uint8_t)dev));
		}
	}
	// out of range: at least one drive, at most four
	atr_drives_t d;
	atr_drives_init(&d, 0);
	CHECK(d.n == 1, "0 drives");
	atr_drives_init(&d, 9);
	CHECK(d.n == 4, "9 drives");
}

static void test_swap(void)
{
	atr_drives_t d;
	cases++;
	atr_drives_init(&d, 3);
	// SELECT held from the start (while the disk boots): no swap
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 0, 1, 2, 3), "SELECT at the first command swapped");
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT), "SELECT still held swapped");
	// let go, then held: one swap, however long it's held
	CHECK(!atr_drives_command(&d, 0x31, GO_NONE), "no key swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 1, 2, 0, 3), "first swap: %d %d %d", d.image[0], d.image[1], d.image[2]);
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 1, 2, 0, 3), "held: a second swap");
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT & ~ATR_GO_START), "held with START: a swap");
	// again, twice: back where it started
	CHECK(!atr_drives_command(&d, 0x31, GO_NONE), "no key swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 2, 0, 1, 3), "second swap");
	CHECK(!atr_drives_command(&d, 0x31, GO_NONE), "no key swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 0, 1, 2, 3), "third swap");

	// the other keys aren't the swap key
	cases++;
	atr_drives_init(&d, 4);
	atr_drives_command(&d, 0x31, GO_NONE);
	CHECK(!atr_drives_command(&d, 0x31, GO_START) && !atr_drives_command(&d, 0x31, GO_OPTION)
		&& !atr_drives_command(&d, 0x31, GO_START & GO_OPTION) && order_is(&d, 0, 1, 2, 3), "START or OPTION swapped");
	// with OPTION as well, SELECT is
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT & GO_OPTION) && order_is(&d, 1, 2, 3, 0), "four drives: %d %d %d %d", d.image[0], d.image[1], d.image[2], d.image[3]);

	// only D1: commands count: neither swap on another device's, nor is
	// the key's release seen there
	cases++;
	atr_drives_init(&d, 2);
	atr_drives_command(&d, 0x31, GO_NONE);
	CHECK(!atr_drives_command(&d, 0x32, GO_SELECT) && !atr_drives_command(&d, 0x40, GO_SELECT) && order_is(&d, 0, 1, 2, 3), "a D2: or P: command swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 1, 0, 2, 3), "D1: after D2: with SELECT held didn't swap");
	CHECK(!atr_drives_command(&d, 0x32, GO_NONE) && !atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 1, 0, 2, 3), "let go at a D2: command only: swapped");
	// "the data is in" (0) is no new command: its bits aren't keys
	atr_drives_command(&d, 0x31, GO_NONE);
	CHECK(!atr_drives_command(&d, 0x31, 0x00) && order_is(&d, 1, 0, 2, 3), "AW_GO = 0 swapped");
	CHECK(atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 0, 1, 2, 3), "... or was taken for SELECT held");

	// one drive: nothing to swap
	cases++;
	atr_drives_init(&d, 1);
	atr_drives_command(&d, 0x31, GO_NONE);
	CHECK(!atr_drives_command(&d, 0x31, GO_SELECT) && order_is(&d, 0, 1, 2, 3), "one drive swapped");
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
		disks[i] = (atr_disk_t){ 128 << (i & 1), 720, i == 2, fake_read, fake_write, fake_format, &fill[i], 0 };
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
	// SELECT: the command it's held at already reads the next disk
	CHECK(read_dev(&d, 0x31, GO_SELECT, &got) == SIO_OK && got == 0xB2, "D1: after the swap $%02X", got);
	CHECK(read_dev(&d, 0x32, GO_SELECT, &got) == SIO_OK && got == 0xC3, "D2: after the swap $%02X", got);
	CHECK(read_dev(&d, 0x33, GO_NONE, &got) == SIO_OK && got == 0xA1, "D3: after the swap $%02X", got);
	// each disk keeps its geometry and write protection in its new drive
	cfb[0] = 0x32;
	CHECK(atr_sio_command(&disks[2], cfb, st) == SIO_OK && st[0] == 0x08, "the write-protected disk in D2: $%02X", st[0]);
	cfb[0] = 0x31;
	CHECK(atr_sio_command(&disks[1], cfb, st) == SIO_OK && st[0] == 0x20, "the double density disk in D1: $%02X", st[0]);
	uint8_t w[512] = { 0x5A }, wcfb[4] = { 0x32, 0x50, 1, 0 };
	CHECK(atr_sio_command(&disks[2], wcfb, w) == SIO_DEVICE_ERROR && fill[2] == 0xC3, "a write to the protected disk in D2:");
	wcfb[0] = 0x31;
	CHECK(atr_sio_command(&disks[1], wcfb, w) == SIO_OK && fill[1] == 0x5A, "a write to the disk in D1:");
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

static void test_names(void)
{
	char name[13];
	cases++;
	atr_prn_name(1, name);
	CHECK(strcmp(name, "PRINT001.TXT") == 0, "name 1: %s", name);
	atr_prn_name(42, name);
	CHECK(strcmp(name, "PRINT042.TXT") == 0, "name 42: %s", name);
	atr_prn_name(999, name);
	CHECK(strcmp(name, "PRINT999.TXT") == 0, "name 999: %s", name);
	for (unsigned n = 1; n <= 999; n++) {
		atr_prn_name(n, name);
		CHECK(atr_prn_number(name) == n, "number of %s", name);
	}
	CHECK(atr_prn_number("print007.txt") == 7 && atr_prn_number("Print120.Txt") == 120, "lower case names");
	static const char *const not[] = { "PRINT000.TXT", "PRINT01.TXT", "PRINT0001.TXT", "PRINT001.TXT2", "PRINT001.TX",
		"PRINT001", "PRINTA01.TXT", "PRINT 01.TXT", "XPRINT001.TXT", "PRINT001.DOC", "", "README.TXT" };
	for (unsigned i = 0; i < sizeof(not) / sizeof(not[0]); i++)
		CHECK(atr_prn_number(not[i]) == 0, "\"%s\" taken for a print file", not[i]);

	// the next free number: the lowest not in the folder
	cases++;
	atr_prn_numbers_t s;
	memset(&s, 0, sizeof(s));
	CHECK(atr_prn_numbers_free(&s) == 1, "an empty folder: %u", atr_prn_numbers_free(&s));
	atr_prn_numbers_add(&s, "PRINT001.TXT");
	atr_prn_numbers_add(&s, "print002.txt");
	atr_prn_numbers_add(&s, "PRINT004.TXT");
	atr_prn_numbers_add(&s, "NOTES.TXT");
	CHECK(atr_prn_numbers_free(&s) == 3, "1, 2 and 4 used: %u", atr_prn_numbers_free(&s));
	atr_prn_numbers_add(&s, "PRINT003.TXT");
	CHECK(atr_prn_numbers_free(&s) == 5, "1 to 4 used: %u", atr_prn_numbers_free(&s));
	for (unsigned n = 1; n <= 998; n++) {
		atr_prn_name(n, name);
		atr_prn_numbers_add(&s, name);
	}
	CHECK(atr_prn_numbers_free(&s) == 999, "1 to 998 used: %u", atr_prn_numbers_free(&s));
	atr_prn_numbers_add(&s, "PRINT999.TXT");
	CHECK(atr_prn_numbers_free(&s) == 0, "all used: %u", atr_prn_numbers_free(&s));
}

int main(void)
{
	test_units();
	test_swap();
	test_disks();
	test_text();
	test_command();
	test_names();
	printf("test_atr_dev: %s (%d cases, %d failure%s)\n", fails ? "FAIL" : "PASS", cases, fails, fails == 1 ? "" : "s");
	return fails ? 1 : 0;
}
