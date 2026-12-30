/*
 * Host test for save.c: a game's battery RAM as NAME.SAV beside the game, on a FAT volume in memory, by the repo's own FatFs with the firmware's
 * settings. Every disk write is counted: a game that saved nothing must cost none.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ff.h"
#include "diskio.h"
#include "save.h"
set_t set = SET_FIRST;			// (cvideo.c's)

#define SECTORS	4096	// 2 MB
static uint8_t disk[SECTORS][512];
static int writes;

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
	writes++;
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
static uint8_t ram[32768], was[40000];
static char path[256];		// (static: the session's is the menu's, alive through it)

static void put(const char *name, uint8_t seed, uint32_t n)
{
	FIL f;
	UINT bw;
	for (uint32_t i = 0; i < n; i++) was[i] = i * 7 + (i >> 8) + seed;
	if (f_open(&f, name, FA_WRITE | FA_CREATE_ALWAYS) || f_write(&f, was, n, &bw) || bw != n || f_close(&f)) printf("can't make %s\n", name), exit(1);
}
static int get(const char *name)	// its length, its bytes in was; -1: none
{
	FIL f;
	UINT br;
	return f_open(&f, name, FA_READ) || f_read(&f, was, sizeof was, &br) || f_close(&f) ? -1 : (int)br;
}
// a session: the core's fill, the open; play: the game writes; the end's answer
static void start(const char *game, const char *name, uint32_t n)
{
	strcpy(path, game);
	memset(ram, 0xFF, sizeof ram);
	save_n = 0;
	save_open(path, name, ram, n);
	writes = 0;
}
static void play(uint8_t seed, uint32_t n) { for (uint32_t i = 0; i < n; i++) ram[i] = i * 13 + (i >> 9) + seed; }
static int files(const char *dir)
{
	DIR d;
	FILINFO i;
	int n = 0;
	for (f_opendir(&d, dir); !f_readdir(&d, &i) && i.fname[0]; ) n++;
	f_closedir(&d);
	return n;
}
static DWORD room(void) { DWORD n; FATFS *p; f_getfree("", &n, &p); return n * p->csize; }	// in sectors

static bool says(const char *want) { const char *m = save_close(); return m && !strcmp(m, want); }
#define FULL()	says("Drive full: not saved")
static void lock(const char *entry)	// the read-only attribute on a file (its 11 bytes in the directory), as a PC sets it
{
	for (int s = 0; s < SECTORS; s++) for (int i = 0; i < 512; i += 32) if (!memcmp(&disk[s][i], entry, 11)) disk[s][i + 11] |= AM_RDO;
	f_mount(&fs, "", 1);
}

int main(void)
{
	static BYTE work[FF_MAX_SS];
	if (f_mkfs("", 0, work, sizeof work) || f_mount(&fs, "", 1) || f_mkdir("/NES")) return printf("no volume\n"), 1;
	put("/NES/Zelda II - The Adventure of Link (U).nes", 1, 3000);
	const char *const zelda = "Zelda II - The Adventure of Link (U).nes", *const sav = "/NES/Zelda II - The Adventure of Link (U).SAV", *const menu = "/NES/ZELDAI~1.NES";

	// no file: the RAM as the core filled it; nothing saved: nothing written, no file
	start(menu, zelda, 8192);
	CHECK(ram[0] == 0xFF && ram[8191] == 0xFF, "no file, and the RAM changed");
	CHECK(!save_close() && !writes && get(sav) < 0 && files("/NES") == 1, "nothing saved: %d writes, %d files", writes, files("/NES"));
	// saved: the file has the RAM's bytes, no more, under the game's long name
	start(menu, zelda, 8192);
	play(5, sizeof ram);
	CHECK(!save_close() && get(sav) == 8192 && !memcmp(was, ram, 8192) && files("/NES") == 2, "saved: %d bytes, %d files", get(sav), files("/NES"));
	// ... the next session finds them, not a byte past them; looked at only: no write
	start(menu, zelda, 8192);
	CHECK(!memcmp(was, ram, 8192) && ram[8192] == 0xFF, "the save isn't read back");
	CHECK(!save_close() && !writes, "only looked at: %d writes", writes);
	// ... one byte changed, the last
	start(menu, zelda, 8192);
	ram[8191] ^= 1;
	CHECK(!save_close() && get(sav) == 8192 && !memcmp(was, ram, 8192), "one byte");
	// ... the pause's Save prefs, then the session's end: written once; changed after it: again
	int now = writes;
	CHECK(!save_close() && writes == now, "saved twice: %d writes more", writes - now);
	ram[0] ^= 1;
	CHECK(!save_close() && writes > now && get(sav) == 8192 && !memcmp(was, ram, 8192), "saved again");
	// no battery (0 bytes): the file there is left alone, whatever the RAM does
	start(menu, zelda, 0);
	CHECK(ram[0] == 0xFF, "no battery, and a file read");
	play(9, sizeof ram);
	CHECK(!save_close() && !writes, "no battery: %d writes", writes);

	// a longer file, a PC emulator's with a clock's 48 bytes behind the RAM: they stay
	put("/Kirby.SAV", 3, 8192 + 48);
	uint8_t tail[48];
	memcpy(tail, was + 8192, 48);
	start("/KIRBY.GB", "Kirby.gb", 8192);
	CHECK(!memcmp(ram, was, 8192) && ram[8192] == 0xFF, "a longer file's start");
	play(1, 8192);
	CHECK(!save_close() && get("/Kirby.SAV") == 8192 + 48 && !memcmp(was, ram, 8192) && !memcmp(was + 8192, tail, 48), "a longer file's tail");
	// a shorter one (2K of RAM, which the cart keeps as 8): read, the rest the core's fill, then whole
	put("/Short.SAV", 4, 2048);
	start("/SHORT.GB", "Short.gb", 8192);
	CHECK(!memcmp(ram, was, 2048) && ram[2048] == 0xFF, "a shorter file");
	play(2, 8192);
	CHECK(!save_close() && get("/Short.SAV") == 8192 && !memcmp(was, ram, 8192), "a shorter file, saved");

	// what the user has set: none made while all is as it was at first; one block, whole; read back; written only if it differs; cut short, changed or a longer one's: as none
	const set_t first = set;
	writes = 0;
	set_load();
	CHECK(!set_save() && !writes && f_stat("/SETTINGS.SAV", 0) == FR_NO_FILE && !memcmp(&set, &first, sizeof set), "settings nobody changed: %d writes", writes);
	set.gb_light = 1, set.grey = 1, set.mus.eq[6] = -5;
	const set_t mine = set;
	const int len = (sizeof set + 3) / 4 * 4 + 4;		// (the CRC on a word's)
	CHECK(!set_save() && get("/SETTINGS.SAV") == len && !memcmp(was, &mine, sizeof set), "settings: %d bytes", get("/SETTINGS.SAV"));
	set = first, set_load(), writes = 0;
	CHECK(!memcmp(&set, &mine, sizeof set) && !set_save() && !writes, "settings read back: %d writes", writes);
	for (int k = 0; k < 3; k++) {
		int n = get("/SETTINGS.SAV"), m = n - !k + (k == 2);
		was[1] ^= k == 1;
		FIL f; UINT u;
		CHECK(f_open(&f, "/SETTINGS.SAV", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && f_write(&f, was, m, &u) == FR_OK && f_close(&f) == FR_OK, "a settings' file");
		set = first, set_load();
		CHECK(k == 2 || !memcmp(&set, &first, sizeof set), "bad settings taken, %d", k);
		set = mine;
		CHECK(!set_save() && get("/SETTINGS.SAV") == len + (k == 2), "bad settings mended, %d: %d bytes", k, get("/SETTINGS.SAV"));
	}
	set = first;
	CHECK(!set_save() && (set = mine, set_load(), !memcmp(&set, &first, sizeof set)), "back to the first");
	f_unlink("/SETTINGS.SAV");

	// names: no extension, dots, MBC2's 512 bytes, 32K; a path with no room for the name: no save, and no wrong file
	start("/GAME", "game", 512);
	play(3, 512);
	CHECK(!save_close() && get("/game.SAV") == 512, "a name without an extension");
	start("/MRDO!V~1.GB", "Mr. Do! v1.1.gb", 32768);
	play(4, 32768);
	CHECK(!save_close() && get("/Mr. Do! v1.1.SAV") == 32768 && !memcmp(was, ram, 32768), "a name with dots");
	char longest[256];
	memset(longest, 'x', 255), longest[255] = 0;
	int n = files("/");
	start("/XXXXXX~1", longest, 8192);
	play(5, 8192);
	CHECK(!save_close() && !writes && files("/") == n, "a name too long");
	longest[250] = 0;		// ("/" + 250 + ".SAV" = 255: the longest that fits)
	start("/XXXXXX~1", longest, 8192);
	play(5, 8192);
	CHECK(!save_close() && files("/") == n + 1, "the longest name");

	// a name with a character outside code page 437 (an en dash, Japanese): f_readdir gives the short one, and another game's save can have that
	// as its own short name ("Pokemon Red.SAV" is POKEMO~1.SAV)
	put("/Pokemon Red.SAV", 9, 8192);
	start("/POKEMO~1.GBC", "POKEMO~1.GBC", 8192);
	CHECK(ram[0] == 0xFF && ram[8191] == 0xFF, "a short name: another game's save read");
	play(6, 8192);
	CHECK(!save_close() && get("/Pokemon Red.SAV") == 8192 && was[0] == 9 && was[8191] == (uint8_t)(8191 * 7 + 31 + 9), "a short name: another game's save overwritten");
	start("/POKEMO~1.GBC", "POKEMO~1.GBC", 8192);
	play(6, 8192);
	CHECK(!save_close() && !writes, "a short name: its own save isn't read back (%d writes)", writes);

	// a save a PC made read-only: read, not written, and said
	put("/LOCKED.SAV", 2, 8192);
	lock("LOCKED  SAV");
	start("/LOCKED.GB", "LOCKED.GB", 8192);
	CHECK(ram[0] == 2, "a read-only save isn't read");
	play(7, 8192);
	CHECK(says("Not saved: .SAV is read-only") && get("/LOCKED.SAV") == 8192 && was[0] == 2, "a read-only save");

	// a full drive (less than the save is free): a new save: no, and nothing of it is left; a shorter one: no, and it is as it was; a whole
	// one needs no room
	put("/Less.SAV", 6, 2048);
	put("/FILL.BIN", 7, 512);
	FIL f;
	if (f_open(&f, "/FILL.BIN", FA_WRITE) || f_lseek(&f, (FSIZE_t)(room() - 8) * 512) || f_close(&f)) return printf("can't fill the drive\n"), 1;
	DWORD left = room();
	CHECK(left > 0 && left < 16, "%u sectors free", (unsigned)left);
	n = files("/");
	start("/NEW.GB", "New.gb", 8192);
	play(6, 8192);
	CHECK(FULL() && get("/New.SAV") < 0 && files("/") == n && room() == left, "full, a new save: %d files for %d, %u free", files("/"), n, (unsigned)room());
	start("/LESS.GB", "Less.gb", 8192);
	play(7, 8192);
	memcpy(ram + 8192, was, 2048);
	CHECK(FULL(), "full, a shorter save");
	uint8_t old[2048];
	for (int i = 0; i < 2048; i++) old[i] = i * 7 + (i >> 8) + 6;
	CHECK(get("/Less.SAV") == 2048 && !memcmp(was, old, 2048) && room() == left, "full: the shorter save is not as it was (%d bytes)", get("/Less.SAV"));
	start("/SHORT.GB", "Short.gb", 8192);
	play(8, 8192);
	CHECK(!save_close() && get("/Short.SAV") == 8192 && !memcmp(was, ram, 8192), "full, a whole save");

	printf("test_save: %s, %d cases\n", fails ? "FAIL" : "PASS", cases);
	return fails != 0;
}
