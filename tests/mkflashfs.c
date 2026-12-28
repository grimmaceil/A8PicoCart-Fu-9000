/*
 * Builds an A8PicoCart flash file system image on a PC, so the bus simulation
 * can run the menu's real commands (directory reads, opening files) against
 * the firmware's own FatFs and flash_fs code.
 *
 *   mkflashfs <out.img> <file or FOLDER/>...
 *
 * An argument that ends in '/' makes that folder in the volume's root, and
 * the files after it go into it ("/" alone: back to the root). +N: FILL, all the room but N sectors.
 *
 * The image is the cart's flash from HW_FLASH_STORAGE_BASE (1MB) on: flash
 * sectors 0-14 hold flash_fs's sector map ("RHE!FS30" header, then one entry
 * per 512-byte FAT sector: flash sector << 3 | 512-byte slot), data from
 * sector 15. The FAT volume is made by the repo's FatFs (fatfs/ff.c) with the
 * firmware's settings and size (SECTOR_NUM, fatfs_disk.h: a sector per flash
 * slot), as create_fatfs_disk() would. A file's every sector has its slot, as the
 * cart's writer gives it (flash_fs_write_FAT_sector), all zeros too: the cartridge
 * engines' sector list wants one (Super Mario Bros 3 has such a sector); the
 * volume's own all-zero sectors are left out, to keep the image small.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ff.h"
#include "diskio.h"
#include "fatfs_disk.h"

#define MAP_SECTORS		15
static uint8_t disk[SECTOR_NUM][512], used[SECTOR_NUM], data;	// used: written while data (f_write below)

DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return 0; }
DSTATUS disk_status(BYTE pdrv) { (void)pdrv; return 0; }
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	(void)pdrv;
	if (sector + count > SECTOR_NUM) return RES_PARERR;
	memcpy(buff, disk[sector], count * 512);
	return RES_OK;
}
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
	(void)pdrv;
	if (sector + count > SECTOR_NUM) return RES_PARERR;
	memcpy(disk[sector], buff, count * 512);
	if (data) memset(used + sector, 1, count);
	return RES_OK;
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
	(void)pdrv;
	switch (cmd) {
	case CTRL_SYNC: return RES_OK;
	case GET_SECTOR_COUNT: *(LBA_t *)buff = SECTOR_NUM; return RES_OK;
	case GET_SECTOR_SIZE: *(WORD *)buff = 512; return RES_OK;
	case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
	}
	return RES_PARERR;
}

static int die(const char *what, int res) { fprintf(stderr, "mkflashfs: %s failed (%d)\n", what, res); exit(1); }

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: mkflashfs <out.img> <file>...\n"); return 2; }
	static BYTE work[FF_MAX_SS];
	FATFS fs;
	FRESULT r;
	if ((r = f_mkfs("", 0, work, sizeof work)) != FR_OK) die("f_mkfs", r);
	if ((r = f_mount(&fs, "", 1)) != FR_OK) die("f_mount", r);
	f_setlabel("A8-PICOCART");
	char folder[64] = "";	// with its '/', or empty: the root
	for (int i = 2; i < argc; i++) {
		size_t len = strlen(argv[i]);
		if (len && argv[i][len - 1] == '/') {
			if (len >= sizeof folder) die("folder name too long", 0);
			strcpy(folder, len > 1 ? argv[i] : "");
			if (len > 1) {
				char dir[64];
				memcpy(dir, argv[i], len - 1);
				dir[len - 1] = 0;
				if ((r = f_mkdir(dir)) != FR_OK) die(dir, r);
			}
			continue;
		}
		if (argv[i][0] == '+') {
			static const uint8_t none[512];
			FATFS *p;
			DWORD left;
			FIL f;
			UINT bw;
			f_getfree("", &left, &p);
			if ((r = f_open(&f, "FILL", FA_CREATE_NEW | FA_WRITE)) != FR_OK) die("FILL", r);
			data = 1;
			for (left = left * p->csize - atoi(argv[i] + 1); left; left--)
				if ((r = f_write(&f, none, 512, &bw)) != FR_OK || bw != 512) die("FILL", r);
			f_close(&f);
			data = 0;
			continue;
		}
		FILE *in = fopen(argv[i], "rb");
		if (!in) { perror(argv[i]); return 1; }
		const char *base = strrchr(argv[i], '/');
		base = base ? base + 1 : argv[i];
		char name[512];
		snprintf(name, sizeof name, "%s%s", folder, base);
		FIL f;
		if ((r = f_open(&f, name, FA_CREATE_ALWAYS | FA_WRITE)) != FR_OK) die(name, r);
		static uint8_t buf[65536];
		size_t n;
		while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
			UINT bw;
			data = 1;
			if ((r = f_write(&f, buf, (UINT)n, &bw)) != FR_OK || bw != n) die("f_write", r);
		}
		f_close(&f);			// (it writes the last sector, if part of one: data too, 16 bytes of zeros at a NES file's end)
		data = 0;
		fclose(in);
	}
	f_mount(0, "", 0);

	// flash_fs layout: map, then each non-empty FAT sector in the next free slot
	static uint8_t img[NUM_FLASH_SECTORS * 4096];
	memset(img, 0xFF, sizeof img);
	uint8_t *map = img;
	memset(map, 0, MAP_SECTORS * 4096);
	memcpy(map, "RHE!FS30", 8);
	uint32_t slot = MAP_SECTORS * 8, last = 0;
	static const uint8_t zero[512];
	for (int s = 0; s < SECTOR_NUM; s++) {
		if (!used[s] && !memcmp(disk[s], zero, 512)) continue;	// unmapped reads as zeros
		uint16_t entry = (uint16_t)slot;	// (sector << 3) | offset
		map[8 + 2 * s] = entry & 0xFF;
		map[8 + 2 * s + 1] = entry >> 8;
		memcpy(img + slot * 512, disk[s], 512);
		last = ++slot;
	}
	size_t size = ((last * 512 + 4095) / 4096) * 4096;
	FILE *out = fopen(argv[1], "wb");
	if (!out || fwrite(img, 1, size, out) != size) { perror(argv[1]); return 1; }
	fclose(out);
	printf("%s: %zu bytes, %d file(s)\n", argv[1], size, argc - 2);
	return 0;
}
