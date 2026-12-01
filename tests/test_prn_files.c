/*
 * Host test for prn_files.c: the print files on a FAT volume in memory, made
 * and read by the repo's own FatFs with the firmware's settings (long
 * names), as on the cart: /PRINTER/TEXTFILE0001.TXT, 0002, ... made one by
 * one, the folder made if it's missing, the next number after gaps, files
 * that aren't print files, a file in the folder's place, a full volume, and
 * that no existing file is ever opened or replaced.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ff.h"
#include "diskio.h"
#include "prn_files.h"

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
	switch (cmd) {
	case CTRL_SYNC: return RES_OK;
	case GET_SECTOR_COUNT: *(LBA_t *)buff = SECTORS; return RES_OK;
	case GET_SECTOR_SIZE: *(WORD *)buff = 512; return RES_OK;
	case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
	}
	return RES_PARERR;
}

static int fails = 0, cases = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static FATFS fs;
static atr_prn_scan_t scan;
static FILINFO fno;

static void fresh_volume(void)
{
	static BYTE work[FF_MAX_SS];
	memset(disk, 0, sizeof(disk));
	if (f_mkfs("", 0, work, sizeof work) != FR_OK || f_mount(&fs, "", 1) != FR_OK) {
		printf("FAIL: no volume\n");
		exit(1);
	}
}

static void put_file(const char *path, const char *text)
{
	FIL f;
	UINT bw;
	if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK || f_write(&f, text, (UINT)strlen(text), &bw) != FR_OK
		|| f_close(&f) != FR_OK) {
		printf("FAIL: can't make %s\n", path);
		exit(1);
	}
}

// a file's whole text ("" if it's empty), or NULL if there's no such file
static const char *text_of(const char *path)
{
	static char text[256];
	FIL f;
	UINT br = 0;
	if (f_open(&f, path, FA_READ) != FR_OK)
		return NULL;
	f_read(&f, text, sizeof(text) - 1, &br);
	text[br] = 0;
	f_close(&f);
	return text;
}

// a print: the next file, with this text; its number
static unsigned print(const char *text)
{
	FIL f;
	UINT bw;
	unsigned n = prn_file_create(&f, &scan, &fno);
	if (n) {
		f_write(&f, text, (UINT)strlen(text), &bw);
		f_close(&f);
	}
	return n;
}

static int files_in(const char *dir_path)
{
	DIR dir;
	int n = 0;
	if (f_opendir(&dir, dir_path) != FR_OK)
		return -1;
	while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0])
		n++;
	f_closedir(&dir);
	return n;
}

int main(void)
{
	const char *t;

	// a cart that was never on USB with this firmware: no folder. The first
	// print makes it, and file 0001; the next prints 0002, 0003
	cases++;
	fresh_volume();
	put_file("/PRINTER.TXT", "the old print file\r\n");
	CHECK(print("one\r\n") == 1 && print("two\r\n") == 2 && print("three\r\n") == 3, "the first three prints");
	CHECK((t = text_of("/PRINTER/TEXTFILE0001.TXT")) && strcmp(t, "one\r\n") == 0, "file 0001: %s", t ? t : "(none)");
	CHECK((t = text_of("/PRINTER/TEXTFILE0002.TXT")) && strcmp(t, "two\r\n") == 0, "file 0002: %s", t ? t : "(none)");
	CHECK((t = text_of("/PRINTER/TEXTFILE0003.TXT")) && strcmp(t, "three\r\n") == 0, "file 0003: %s", t ? t : "(none)");
	CHECK(files_in("/PRINTER") == 3, "%d files in the folder", files_in("/PRINTER"));
	// the names as a directory read gives them (what the menu lists)
	DIR dir;
	int seen = 0;
	if (f_opendir(&dir, "/PRINTER") == FR_OK) {
		while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0])
			seen |= 1 << atr_prn_file_number(fno.fname);
		f_closedir(&dir);
	}
	CHECK(seen == 0x0E, "the folder's names: %#x", seen);
	// the old print file is as it was
	CHECK((t = text_of("/PRINTER.TXT")) && strcmp(t, "the old print file\r\n") == 0, "/PRINTER.TXT: %s", t ? t : "(gone)");
	CHECK(files_in("/") == 2, "%d entries in the root", files_in("/"));

	// on USB: the folder is made if it's missing, and left alone if not
	cases++;
	fresh_volume();
	put_file("/PRINTER.TXT", "old\r\n");
	prn_dir_make();
	CHECK(f_stat("/PRINTER", &fno) == FR_OK && (fno.fattrib & AM_DIR), "the folder on USB");
	CHECK(files_in("/PRINTER") == 0 && files_in("/") == 2, "an empty folder beside /PRINTER.TXT");
	put_file("/PRINTER/TEXTFILE0001.TXT", "kept\r\n");
	prn_dir_make();
	CHECK((t = text_of("/PRINTER/TEXTFILE0001.TXT")) && strcmp(t, "kept\r\n") == 0, "the folder's file after a second start");
	CHECK(print("next\r\n") == 2, "the print after it");

	// gaps: the highest + 1; other files and folders don't count
	cases++;
	fresh_volume();
	f_mkdir("/PRINTER");
	put_file("/PRINTER/TEXTFILE0002.TXT", "2");
	put_file("/PRINTER/textfile0007.txt", "7");
	put_file("/PRINTER/README.TXT", "r");
	put_file("/PRINTER/TEXTFILE00012.TXT", "x");
	put_file("/PRINTER/TEXTFILE0050.DOC", "x");
	f_mkdir("/PRINTER/TEXTFILE0100.TXT");	// a folder with a print file's name
	CHECK(print("eight") == 8, "after 0002 and 0007");
	CHECK(print("nine") == 9, "... and the next");
	CHECK(text_of("/PRINTER/TEXTFILE0003.TXT") == NULL && text_of("/PRINTER/TEXTFILE0001.TXT") == NULL, "the gaps stay");
	CHECK((t = text_of("/PRINTER/textfile0007.txt")) && strcmp(t, "7") == 0, "file 0007 as it was");
	f_unlink("/PRINTER/TEXTFILE0009.TXT");
	f_unlink("/PRINTER/TEXTFILE0008.TXT");
	CHECK(print("eight again") == 8, "after the last two were deleted");

	// 9999 is there: the lowest free number, and never an existing file
	cases++;
	fresh_volume();
	f_mkdir("/PRINTER");
	put_file("/PRINTER/TEXTFILE9999.TXT", "last");
	put_file("/PRINTER/TEXTFILE0001.TXT", "first");
	put_file("/PRINTER/TEXTFILE0003.TXT", "third");
	CHECK(print("a") == 2 && print("b") == 4 && print("c") == 5, "with 9999 there: the free numbers from 1");
	CHECK((t = text_of("/PRINTER/TEXTFILE0001.TXT")) && strcmp(t, "first") == 0, "file 0001 as it was");
	CHECK((t = text_of("/PRINTER/TEXTFILE0003.TXT")) && strcmp(t, "third") == 0, "file 0003 as it was");
	CHECK((t = text_of("/PRINTER/TEXTFILE9999.TXT")) && strcmp(t, "last") == 0, "file 9999 as it was");
	CHECK((t = text_of("/PRINTER/TEXTFILE0002.TXT")) && strcmp(t, "a") == 0, "file 0002: the new print");

	// a file where the folder should be: no print, and the file stays
	cases++;
	fresh_volume();
	put_file("/PRINTER", "in the way");
	CHECK(print("x") == 0, "a file named PRINTER in the way");
	CHECK((t = text_of("/PRINTER")) && strcmp(t, "in the way") == 0 && files_in("/") == 1, "... and it's as it was");
	prn_dir_make();
	CHECK((t = text_of("/PRINTER")) && strcmp(t, "in the way") == 0, "... on USB too");

	// a full volume: prints fail without harm, and work again once there's room
	cases++;
	fresh_volume();
	CHECK(print("before") == 1, "the first print");
	{
		FIL f;
		UINT bw = 1;
		static uint8_t chunk[4096];
		memset(chunk, 'F', sizeof(chunk));
		if (f_open(&f, "/FILL.BIN", FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
			while (f_write(&f, chunk, sizeof(chunk), &bw) == FR_OK && bw == sizeof(chunk))
				;
			f_close(&f);
		}
		// the folder's own cluster may still have room for entries: fill it up
		unsigned made = 0, n;
		while ((n = print("")) != 0 && made < 2000)
			made++;
		CHECK(n == 0 && made < 2000, "a full volume still made %u files", made);
		CHECK(print("more") == 0, "... and again");
		CHECK((t = text_of("/PRINTER/TEXTFILE0001.TXT")) && strcmp(t, "before") == 0, "file 0001 on the full volume");
		int count = files_in("/PRINTER");
		CHECK(count == (int)made + 1, "%d files in the folder after %u prints", count, made + 1);
		f_unlink("/FILL.BIN");
		CHECK(print("after") == made + 2, "the print once there's room");
	}

	// the text on its way to the file (prn_text_write): records of every
	// size gather in a buffer of a piece and a record, as atr400_run has
	// it; the whole pieces go to the file when one has gathered, the rest
	// at the end. The file must have every byte in order; the buffer never
	// holds a whole piece after a call; the file's size on the volume (its
	// directory entry: what a power-off leaves) is never more than
	// PRN_SYNC_AT + a piece behind, and is the whole text after the last call
	cases++;
	fresh_volume();
	{
		static uint8_t buf[PRN_PIECE + 513], want[40000], got[40000];
		static const unsigned sizes[] = { 1, 40, 41, 513, 200, 512, 7, 511, 2, 300, 513, 513, 39, 128 };
		FIL f;
		FILINFO st;
		prn_text_t t = { 0, 0 };
		unsigned total = 0, k = 0, written = 0, synced_checks = 0;
		CHECK(prn_file_create(&f, &scan, &fno) == 1, "the print file for the pieces");
		while (total + 513 <= 30000) {
			unsigned n = sizes[k++ % (sizeof(sizes) / sizeof(sizes[0]))];
			CHECK(t.len < PRN_PIECE, "the buffer has %u bytes before a record", t.len);
			for (unsigned i = 0; i < n; i++)
				buf[t.len + i] = want[total + i] = (uint8_t)(total + i + ((total + i) >> 8) * 5);
			t.len += n;
			total += n;
			if (t.len >= PRN_PIECE) {
				unsigned whole = t.len - t.len % PRN_PIECE;
				CHECK(prn_text_write(&f, buf, &t, false, false), "a piece's write");
				written += whole;
				CHECK(t.len == total - written && t.len < PRN_PIECE, "%u bytes left in the buffer, want %u", t.len, total - written);
				CHECK(t.unsynced < PRN_SYNC_AT, "%u bytes unsynced after a write", t.unsynced);
				CHECK(f_stat("/PRINTER/TEXTFILE0001.TXT", &st) == FR_OK && st.fsize + t.unsynced == written,
					"the volume has %lu bytes of the file, %u written, %u unsynced", (unsigned long)st.fsize, written, t.unsynced);
				synced_checks += t.unsynced == 0;
			}
		}
		CHECK(synced_checks >= 5, "the file was synced %u times on the way", synced_checks);
		CHECK(prn_text_write(&f, buf, &t, true, true) && t.len == 0 && t.unsynced == 0, "the rest, synced");
		CHECK(f_stat("/PRINTER/TEXTFILE0001.TXT", &st) == FR_OK && st.fsize == total, "the file has %lu bytes, want %u", (unsigned long)st.fsize, total);
		f_close(&f);
		UINT br = 0;
		CHECK(f_open(&f, "/PRINTER/TEXTFILE0001.TXT", FA_READ) == FR_OK && f_read(&f, got, sizeof(got), &br) == FR_OK && br == total,
			"the file read back: %u bytes, want %u", br, total);
		f_close(&f);
		CHECK(memcmp(got, want, total) == 0, "the file's bytes are the text's, in order");
		// no file open: the text is dropped, nothing is written
		t.len = 700;
		t.unsynced = 0;
		CHECK(prn_text_write(NULL, buf, &t, false, false) && t.len == 700 - PRN_PIECE, "no file: a piece dropped, %u left", t.len);
		CHECK(prn_text_write(NULL, buf, &t, true, true) && t.len == 0, "no file: the rest dropped");
	}

	printf("test_prn_files: %s (%d cases, %d failure%s)\n", fails ? "FAIL" : "PASS", cases, fails, fails == 1 ? "" : "s");
	return fails ? 1 : 0;
}
