/*
 * Host test for runlog.c: /CART.LOG on a FAT volume in memory, by the repo's own FatFs with the firmware's settings
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ff.h"
#include "diskio.h"
#include "runlog.h"

#define SECTORS	4096	// 2 MB
static uint8_t disk[SECTORS][512];

DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return 0; }
DSTATUS disk_status(BYTE pdrv) { (void)pdrv; return 0; }
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	(void)pdrv;
	if (sector + count > SECTORS) return RES_PARERR;
	memcpy(buff, disk[sector], count * 512);
	return RES_OK;
}
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
	(void)pdrv;
	if (sector + count > SECTORS) return RES_PARERR;
	memcpy(disk[sector], buff, count * 512);
	return RES_OK;
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
	(void)pdrv;
	if (cmd == GET_SECTOR_COUNT) *(LBA_t *)buff = SECTORS;
	if (cmd == GET_SECTOR_SIZE) *(WORD *)buff = 512;
	if (cmd == GET_BLOCK_SIZE) *(DWORD *)buff = 1;
	return RES_OK;
}

static int fails, cases;
#define CHECK(cond, ...) do { cases++; if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static FATFS fs;
FATFS FatFs;
bool ras_mode = true;			// atari_cart.c's
uint32_t measured_s_low = 39, measured_s_period = 148, ras_sample_delay = 58;
static char was[8192];

static int get(void)	// the log's length, its text in was; -1: none
{
	FIL f;
	UINT br = 0;
	int r = f_mount(&fs, "", 1) || f_open(&f, RUNLOG_FILE, FA_READ) || f_read(&f, was, sizeof was - 1, &br) || f_close(&f) ? -1 : (int)br;
	f_mount(0, "", 1);
	was[br] = 0;
	return r;
}
static void drive(uint32_t fill)	// a fresh one, fill bytes of it taken
{
	static BYTE work[4096];
	static uint8_t junk[65536];
	FIL f;
	UINT bw = 1;
	if (f_mkfs("", 0, work, sizeof work) || f_mount(&fs, "", 1)) printf("no volume\n"), exit(1);
	if (fill && !f_open(&f, "/FILL", FA_WRITE | FA_CREATE_ALWAYS)) {
		while (fill && bw) f_write(&f, junk, fill < sizeof junk ? fill : sizeof junk, &bw), fill -= bw;
		f_close(&f);
	}
	f_mount(0, "", 1);
}

#define LINE	"v0 R39/148 s58 | RAM 16K | "
static void is(const char *what, const char *want)	// the whole file; then a fresh drive
{
	int n = get();
	CHECK(n == (int)strlen(want) && !strcmp(was, want), "%s: \"%s\", want \"%s\"", what, n < 0 ? "no file" : was, want);
	drive(0);
}
static void boot(int how, uint32_t pc, uint32_t cmd) { runlog_boot(how, pc, cmd); runlog_start("RAM 16K"); }

int main(void)
{
	char line[256];
	int n, top = 0, overs = 0, last = 0;

	drive(0);
	memset(&run_kept, 0xA5, sizeof run_kept);	// (RAM as a power-on leaves it)
	boot(RUN_POWER, 0, 0);
	runlog_start("RAM 16K");			// RESET in the menu: nothing more
	is("power on", LINE "power on\r\n");
	memset(&run_kept, 0xA5, sizeof run_kept);
	boot(RUN_BUTTON, 0, 0);
	is("the button, nothing whole kept", LINE "button\r\n");

	runlog_open("/NES/SMB3.NES");
	runlog_end(5400, 2);
	runlog_start("RAM 16K");
	is("a console's session", "  /NES/SMB3.NES\r\n" LINE "ESC, 5400 fields, 2 late\r\n");
	runlog_open("/5200/CONGO.A52");
	runlog_end(0, 0);				// (a 5200 game: the Atari's own chips make its fields, nothing counts them)
	runlog_start("RAM 16K");
	is("a 5200 game", "  /5200/CONGO.A52\r\n" LINE "ESC\r\n");
	runlog_boot(RUN_FAULT, 0x10001234, 5);		// the menu goes on after its message, with no RAM_PROBE: the next file's line brings it
	runlog_open("/A.GB");
	runlog_end(60, 0);
	runlog_start("RAM 16K");
	is("the menu's own, then a game", "v0 R39/148 s58 | - | menu: fault at 10001234, cmd 05\r\n  /A.GB\r\n" LINE "ESC, 60 fields, 0 late\r\n");
	runlog_open("/A.CAR");
	boot(RUN_BUTTON, 0, 0);
	is("a cartridge, the button", "  /A.CAR\r\n" LINE "button\r\n");
	runlog_open("/A.GB");
	run_kept.core = 2, run_kept.pc = 0x1000abcd;
	boot(RUN_BUTTON, 0, 0);
	boot(RUN_BUTTON, 0, 0);				// (said once)
	is("a fault, the button", "  /A.GB\r\n" LINE "button, fault core 1 at 1000ABCD\r\n" LINE "button\r\n");
	runlog_open("/T.CAS");
	run_kept.records = 57;
	boot(RUN_BUTTON, 0, 0);
	is("a tape, the button", "  /T.CAS\r\n" LINE "button, 57 records\r\n");
	runlog_open("/T.CAS");
	run_kept.records = 57;
	boot(RUN_POWER, 0, 0);				// (a short power-off can leave RAM whole: not looked at)
	is("a tape, the power switch", "  /T.CAS\r\n" LINE "power on\r\n");
	boot(RUN_FAULT, 0x10001234, 5);
	boot(RUN_STALL, 0, 0x1);
	is("the menu's own", LINE "menu: fault at 10001234, cmd 05\r\n" LINE "menu: stalled in cmd 01\r\n");
	ras_mode = false;
	boot(RUN_POWER, 0, 0);
	ras_mode = true;
	is("an XL/XE", "v0 X39/148 s58 | RAM 16K | power on\r\n");

	memset(line, 'x', 255), line[255] = 0;
	for (int i = 0; i < 100; i++) {		// 100 of the longest paths, 259 bytes a line: it starts over every 15
		line[0] = '!' + i % 90;
		runlog_open(line);
		n = get();
		CHECK(n >= 259 && !strncmp(was + n - 257, line, 255) && !strcmp(was + n - 2, "\r\n"), "line %d isn't the file's last", i);
		overs += n < last;
		last = n;
		if (n > top) top = n;
	}
	CHECK(top <= RUNLOG_MAX && top > RUNLOG_MAX - 259, "the longest: %d", top);
	CHECK(overs == 6, "started over %d times", overs);

	drive(SECTORS * 512);			// not a sector left
	runlog_open("/X");
	CHECK(get() <= 0, "a full drive: %d bytes", get());
	memset(disk, 0, sizeof disk);		// no file system: only comes back
	runlog_open("/X");
	CHECK(get() == -1, "no drive: a log");
	printf("test_runlog: %s, %d cases, %d failures\n", fails ? "FAIL" : "PASS", cases, fails);
	return fails != 0;
}
