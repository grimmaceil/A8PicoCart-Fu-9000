// Host test for flash_fs.c, the layer under the cart's USB drive: each
// 512-byte FAT sector in a slot of a 4K flash block, found through the map
// (the first 15 blocks). Every sector of the drive (SECTOR_NUM: FatFs's, the
// USB drive's, f_mkfs's) written once, each followed by a rewrite of one
// written before it, then random ones rewritten many times: after each step
// every mapped sector has a slot of its own and reads back what was last
// written to it, and no write programs over data. Then the map read back
// from flash, and a drive formatted at the old size (30716 sectors, before
// v0.2.23): its sectors past the slots, with every slot used, get none: each
// write is refused and changes nothing. Last a map torn by a power cut in
// older firmware, half a block of it $FF: those sectors read as never written,
// and written again they get slots.
// flash_fs.c is built in here, on a fake 16 MB flash where the Pico's is
// (0x10000000: flash_fs.c keeps addresses in 32 bits); run_tests.sh makes
// the SDK headers it includes empty, and this has what it uses of them.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <sys/mman.h>
#define XIP_BASE			0x10000000u
#define FLASH_SECTOR_SIZE	4096u
#define FLASH_PAGE_SIZE		256u
#define FLASH_BYTES			(16u << 20)
#define __uninitialized_ram(name) name
static uint8_t *const flash = (uint8_t *)(uintptr_t)XIP_BASE;
static int fails, faults, refused;
// erase: all 1s; program: bits only go from 1 to 0. A fault: a program onto
// bytes that aren't erased (another sector's slot; the journal's records,
// below the file system, are programmed one by one, $FF around them, and
// struck out with zeros), anything past the flash's end (on the cart: flash
// offset 0, the boot code), or misaligned
static void flash_range_erase(uint32_t off, size_t n)
{
	if (off % FLASH_SECTOR_SIZE || n % FLASH_SECTOR_SIZE || off + n > FLASH_BYTES) { faults++; return; }
	memset(flash + off, 0xFF, n);
}
static void flash_range_program(uint32_t off, const uint8_t *d, size_t n)
{
	if (off % FLASH_PAGE_SIZE || n % FLASH_PAGE_SIZE || off + n > FLASH_BYTES) { faults++; return; }
	bool dirty = false;
	for (size_t i = 0; i < n; i++)
		dirty |= flash[off + i] != 0xFF && (off >= 1 << 20 || (d[i] && d[i] != 0xFF)), flash[off + i] &= d[i];
	faults += dirty;
}
static uint32_t save_and_disable_interrupts(void) { return 0; }
static void restore_interrupts(uint32_t s) { (void)s; }
#include "flash_fs.c"
#include "fatfs_disk.h"

static uint32_t gen[NUM_FAT_SECTORS];	// how often each sector was written: 0 never (it reads as zeros)
static void data(uint8_t *b, uint32_t s, uint32_t g)	// sector s's bytes after its g'th write
{
	for (uint32_t i = 0; i < 512; i++) {
		uint32_t x = (s << 9 | i) * 2654435761u + g * 0x9E3779B9u;
		x ^= x >> 13;
		b[i] = g ? (uint8_t)((x * 0x85EBCA6Bu) >> 24) : 0;
	}
}
static void put(uint32_t s)	// sector s's next bytes, written, or counted as refused
{
	uint8_t b[512];
	data(b, s, gen[s] + 1);
	if (flash_fs_write_FAT_sector(s, b))
		gen[s]++;
	else
		refused++;
}
static uint32_t rnd(uint32_t n)
{
	static uint32_t x = 12345;
	x = x * 1103515245u + 12345u;
	return (x >> 8) % n;
}
// every sector of the map: in a slot of its own if mapped, and reading back
// what was last written to it; and that many writes refused since the last check
static void check(const char *step, int refusals)
{
	static uint8_t seen[FLASH_BYTES / 512];
	uint8_t got[512], want[512];
	int shared = 0, wrong = 0;
	memset(seen, 0, sizeof seen);
	for (uint32_t s = 0; s < NUM_FAT_SECTORS; s++) {
		uint32_t o = flash_fs_sector_offset(s);
		shared += o && seen[o / 512]++;
		flash_fs_read_FAT_sector(s, got);
		data(want, s, gen[s]);
		wrong += memcmp(got, want, 512) != 0;
	}
	if (shared || wrong || faults || refused != refusals) {
		printf("FAIL %s: %d sectors in another's slot, %d read back wrong, %d flash faults (a program over data, past the end), %d writes refused (%d wanted)\n",
			step, shared, wrong, faults, refused, refusals);
		fails++;
	}
	refused = 0;
}

int main(void)
{
	if (mmap(flash, FLASH_BYTES + FLASH_SECTOR_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != flash) {
		perror("test_flash_fs: mmap at 0x10000000");
		return 1;
	}
	memset(flash, 0xFF, FLASH_BYTES + FLASH_SECTOR_SIZE);
	flash_fs_create();
	flash_fs_created();
	check("a new file system", 0);
	for (uint32_t s = 0; s < SECTOR_NUM; s++)
		put(s), put(rnd(s + 1));
	check("every sector written once", 0);
	if (fails)	// (a slot handed out twice: the rewrites only spread it)
		return 1;
	char step[32];
	for (int r = 1; r <= 8; r++) {
		for (int k = 0; k < 4096; k++)
			put(rnd(SECTOR_NUM));
		snprintf(step, sizeof step, "rewrites, round %d", r);
		check(step, 0);
	}
	flash_fs_sync();
	if (flash_fs_mount())
		printf("FAIL the map read back from flash: no file system\n"), fails++;
	check("the map read back from flash", 0);
	// the old size's sectors past the slots, until the flash reset: no slot for them
	for (uint32_t s = SECTOR_NUM; s < NUM_FAT_SECTORS; s++)
		put(s);
	check("writes past the slots", NUM_FAT_SECTORS - SECTOR_NUM);
	for (int k = 0; k < 4096; k++)
		put(rnd(SECTOR_NUM));
	check("rewrites after them", 0);
	flash_fs_sync();
	memset(flash + HW_FLASH_STORAGE_BASE + 3 * 4096 + 2048, 0xFF, 2048);
	flash_fs_mount();
	for (uint32_t s = (3 * 4096 + 2048 - 8) / 2, k = 0; k < 1024; k++)
		gen[s + k] = 0;
	check("a torn map", 0);
	for (uint32_t s = (3 * 4096 + 2048 - 8) / 2, k = 0; k < 1024; k++)
		put(s + k), put(rnd(SECTOR_NUM));
	check("writes after it", 0);
	if (!fails)
		printf("test_flash_fs: PASS (%d sectors in %d slots, each written once and %d rewrites; %d writes with no slot refused)\n",
			SECTOR_NUM, (NUM_FLASH_SECTORS - 15) * 8, SECTOR_NUM + 9 * 4096, NUM_FAT_SECTORS - SECTOR_NUM);
	return fails != 0;
}
