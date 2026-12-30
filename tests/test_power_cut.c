// Host test: power cut at any flash step, the drive must live
// (docs/superpowers/specs/2026-12-24-drive-power-cut-design.md). The firmware's own flash_fs.c, fatfs_disk.c,
// and FatFs on a fake 16 MB flash at the Pico's address (NOR's rule: a program only clears bits).
//
// 1. Every cut: each operation below once whole, its flash steps (an erase, a 256-byte page) recorded; then for
//    every k the flash as it was with the first k of them done, a mount in fresh RAM (a process of its own), and:
//    every sector of the drive holds what it held at the last sync that was over, or a later write to it; every
//    other file is whole, read through FatFs; the operation's own file is the old one or the new one. Where the
//    mount itself writes (a repair), the same after a cut at each of ITS steps, and a second mount.
//    Every step that programs a journal record (commit, strike) also HALF done: each bit that is to go in both its words
//    gone in both alone, and all but it; and one bit too few of the block's number with the rest done (commit), one gone
//    with the rest not begun (strike). What is left must not be another block's record.
//    A game's save (save.c, 8K over an old one): its own file has the old or the new bytes a sector; how many cuts leave some of each is counted (the
//    map's two blocks, and a drive with no erased slot, where each sector is replaced by itself: the design takes that).
//    The flash reset: a cut leaves the old drive whole, or none (then the USB start's format must do), or the new one.
//    On three drives: fresh; used, whose every slot was used once (no free block: the hard case); tight, with two
//    free blocks and 3 slots more, for a sync that a sector's write must do itself, no slot being free (counted).
// 2. A print on drives that find another program's bytes in the journal's place.
// 3. A soak: random sector writes and syncs on one drive, the power out at a random step, that step HALF done
//    (random bits of an erase or a page), every fourth time again in the mount after it; then the same drive goes
//    on. Thousands of cuts in a row: the journal and its records go round many times.
//
//   test_power_cut                  all, about a minute on 8 processes
//   test_power_cut make FILE KIND   the drive (0 fresh, 1 used) as this build's code writes it, to FILE
//   test_power_cut read FILE        mounts FILE: its files whole? (one build's drive read by another's code)
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#define XIP_BASE			0x10000000u
#define FLASH_SECTOR_SIZE	4096u
#define FLASH_BLOCK_SIZE	65536u
#define FLASH_PAGE_SIZE		256u
#define FLASH_BYTES			(16u << 20)
#define __uninitialized_ram(name) name
#define A8_VERSION "v0"
static uint8_t *const flash = (uint8_t *)(uintptr_t)XIP_BASE;

// ---- the flash: steps done, recorded, or cut ----
typedef struct { uint32_t off, n; uint8_t d[FLASH_PAGE_SIZE]; } step_t;	// n: an erase's bytes, or 0: a page's program
typedef struct {
	uint32_t steps, erases, blocks, writes, syncs, forced;
	int32_t len[2];											// the operation's own file before and after: its length (-1: none), its text
	step_t step[8192];
	struct { uint32_t sector, at; uint8_t d[512]; } w[1024];	// FatFs's sector writes, in order: at which step each began
	struct { uint32_t writes, at; } sync[64];					// a sync: the writes before it, the step it was over at
	char text[2][100000];
} rec_t;
static rec_t *rec;			// where steps are recorded, or none
static int power = -1;		// steps until the power goes (-1: it stays)
static uint32_t seed = 1;
static uint32_t rnd(uint32_t n) { seed = seed * 1103515245u + 12345u; return (seed >> 8) % n; }
static void apply(uint32_t off, uint32_t n, const uint8_t *d)
{
	if (n)
		memset(flash + off, 0xFF, n);
	else
		for (int i = 0; i < 256; i++) flash[off + i] &= d[i];
}
static void step(uint32_t off, uint32_t n, const uint8_t *d)
{
	if (!power) {		// this one is half done: each of its bits by chance (more or fewer of them, by the turn)
		uint32_t some = rnd(256);
		for (uint32_t i = 0; i < (n ? n : 256); i++) {
			uint8_t m = 0;
			for (int b = 0; b < 8; b++) m |= (rnd(256) < some) << b;
			if (n) flash[off + i] |= m; else flash[off + i] &= d[i] | m;
		}
		_exit(0);
	}
	power--;
	apply(off, n, d);
	if (!rec) return;
	step_t *s = &rec->step[rec->steps++];
	if (rec->steps > 8192) abort();
	s->off = off, s->n = n;
	if (n) rec->erases += n == 4096, rec->blocks += n != 4096, memset(s->d, 0, 256); else memcpy(s->d, d, 256);
}
static void flash_range_erase(uint32_t off, size_t n)	// (the boot ROM's: 64K at a time where it can)
{
	if (off % 4096 || n % 4096 || off + n > FLASH_BYTES) _exit(3);	// (no abort: a core dump takes WSL a second)
	for (uint32_t k; n; off += k, n -= k)
		step(off, k = off % 65536 || n < 65536 ? 4096 : 65536, NULL);
}
static void flash_range_program(uint32_t off, const uint8_t *d, size_t n)
{
	if (off % 256 || n % 256 || off + n > FLASH_BYTES) _exit(3);
	for (; n; off += 256, d += 256, n -= 256)
		step(off, 0, d);
}
static uint32_t save_and_disable_interrupts(void) { return 0; }
static void restore_interrupts(uint32_t s) { (void)s; }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#include "flash_fs.c"
#include "fatfs_disk.c"
#pragma GCC diagnostic pop
#include "save.h"
set_t set = SET_FIRST;	// (cvideo.c's)
// ---- FatFs's disk: the firmware's, each write noted ----
static bool pc;				// the PC writes: no sync until 250 ms after its last sector (msc_disk.c)
DSTATUS disk_initialize(BYTE p) { (void)p; return 0; }
DSTATUS disk_status(BYTE p) { (void)p; return 0; }
DRESULT disk_read(BYTE p, BYTE *b, LBA_t s, UINT n) { (void)p; return fatfs_disk_read(b, s, n); }
static void note(uint32_t s, const uint8_t *b)
{
	if (rec->writes == 1024) abort();
	rec->w[rec->writes].sector = s, rec->w[rec->writes].at = rec->steps;
	memcpy(rec->w[rec->writes++].d, b, 512);
}
DRESULT disk_write(BYTE p, const BYTE *b, LBA_t s, UINT n)
{
	(void)p;
	for (UINT i = 0; rec && i < n; i++) note(s + i, b + 512 * i);
	uint32_t k = rec ? rec->steps : 0;
	DRESULT r = fatfs_disk_write(b, s, n);
	for (bool map = false; rec && k < rec->steps && !map; k++)	// (a block of the map erased within a sector's write: it had to sync)
		rec->forced += map = rec->step[k].n && rec->step[k].off - (1 << 20) < 15 * 4096;
	return r;
}
DRESULT disk_ioctl(BYTE p, BYTE cmd, void *b)
{
	(void)p;
	if (cmd == GET_SECTOR_COUNT) *(LBA_t *)b = SECTOR_NUM;
	if (cmd == GET_SECTOR_SIZE) *(WORD *)b = 512;
	if (cmd == GET_BLOCK_SIZE) *(DWORD *)b = 1;
	if (cmd == CTRL_SYNC && !pc) {
		fatfs_disk_sync();
		if (rec) rec->sync[rec->syncs].writes = rec->writes, rec->sync[rec->syncs++].at = rec->steps;
	}
	return RES_OK;
}

// ---- the drive ----
#define FILES	24
#define BIG		131072
static FATFS vol;
static uint8_t pat(uint32_t f, uint32_t i) { return (uint8_t)((i * 131 ^ (i >> 9) * 29 ^ (i >> 13) * 7) + f * 37 + 0x35); }
static const char *fname(int f)
{
	static char n[24];
	snprintf(n, sizeof n, f < FILES / 2 ? "/F%02d.BIN" : "/GAMES/F%02d.BIN", f);
	return n;
}
static void put(const char *name, int mode, uint32_t f, uint32_t from, uint32_t n)	// n of pattern f's bytes from from, at the end
{
	static uint8_t b[BIG];
	FIL fil;
	UINT w;
	for (uint32_t i = 0; i < n; i++) b[i] = pat(f, from + i);
	if (f_open(&fil, name, FA_WRITE | mode) || f_lseek(&fil, f_size(&fil)) || f_write(&fil, b, n, &w) || w != n || f_close(&fil)) abort();
}
enum { FRESH, USED, TIGHT };
#define NEVER	19		// the tight drive's sectors never written, its last
static void build(int kind)
{
	create_fatfs_disk();
	f_mount(&vol, "", 1);
	f_mkdir("/GAMES");
	for (int f = 0; f < FILES; f++) put(fname(f), FA_CREATE_NEW, f, 0, BIG);
	put("/DISK.ATR", FA_CREATE_NEW, 50, 0, 92176);
	put("/PRINT.TXT", FA_CREATE_NEW, 51, 0, 700);
	put("/GAMES/GAME.SAV", FA_CREATE_NEW, 52, 0, 8192);
	f_mount(&vol, "", 1);
	uint8_t b[512];
	if (kind == TIGHT) used_bitmap[NUM_FLASH_SECTORS - 1] = used_bitmap[NUM_FLASH_SECTORS - 2] = 0xFF;	// (kept free, till the sync below)
	if (kind)	// each sector without a slot written once, as a drive filled once has it
		for (uint32_t s = 0; s < SECTOR_NUM - (kind == TIGHT ? NEVER : 0); s++)
			if (!flash_fs_sector_offset(s)) {
				flash_fs_read_FAT_sector(s, b);
				if (!flash_fs_write_FAT_sector(s, b)) abort();
			}
	flash_fs_sync();
	// ... and the journal's records all but used up, so that they run out in the 32 KB copy (no such place in the
	// code before the journal: 512 more rewrites there, no harm)
	for (int i = 0; kind == USED && i < 512 && flash[0xF0000 + 480 * 8] == 0xFF; i++) {
		memset(b, i, 512);
		flash_fs_write_FAT_sector(SECTOR_NUM - 1, b);
	}
	flash_fs_sync();
}
// Another program's bytes in the journal (blocks b on; its block n not) and in the first r bytes of the records: n is
// where the first record not used yet has its journal block, so that one looks good. end 1: the page ends in zeros;
// 2: the last record's number is one (block 14's), only its CRC is wrong
static const struct { const char *name; uint16_t b, n, r, end; } others[] = {
	{ "drive, other bytes, 1 record", 0, 1, 8, 0 }, { "drive, other bytes, 5 records", 0, 5, 40, 2 }, { "drive, other bytes, 3 records and 1 block", 4, 16, 24, 0 }, { "drive, other bytes, all, 0 at the end", 0, 16, 4096, 1 },
};
static void other_bytes(int o)
{
	uint8_t *j = flash + 0xE0000, *r = flash + 0xF0000;
	memset(j, 0xFF, 0x11000);
	for (int i = 0; i < (others[o].b ? 4096 : 0x10000); i++) if (i >> 12 != others[o].n) j[others[o].b * 4096 + i] = rnd(256);
	for (int i = 0; i < others[o].r; i++) r[i] = rnd(256);
	if (others[o].end == 1) memset(r + 4080, 0, 16);
	if (others[o].end == 2) *(uint32_t *)(r + others[o].r - 8) = 14 | ~14u << 16;
}

// ---- the operations ----
enum { MOUNT, ATR, FILE_, COPY, PRINT, SAVE, RESET, FULL, OPS };
static const char *const op_name[OPS] = { "a mount", "an ATR sector written", "a file written", "the PC copies 32 KB", "a print's sync", "a game's save",
	"the flash reset", "the PC fills the last slots" };
static const char *const op_file[OPS] = { "/F00.BIN", "/DISK.ATR", "/NEW.TXT", "/COPY.BIN", "/PRINT.TXT", "/GAMES/GAME.SAV", "/WELCOME.TXT", "/F00.BIN" };
static void run(int op)
{
	FIL f;
	UINT n;
	uint8_t b[512];
	switch (op) {
	case ATR:		// (write_atr_sector: 128 bytes, a sync)
		memset(b, 0xA5, 128);
		if (f_open(&f, "/DISK.ATR", FA_READ | FA_WRITE) || f_lseek(&f, 16 + 128 * 400) || f_write(&f, b, 128, &n) || f_sync(&f)) abort();
		break;
	case FILE_: put("/NEW.TXT", FA_CREATE_NEW, 60, 0, 5000); break;
	case COPY:
		pc = true;
		put("/COPY.BIN", FA_CREATE_NEW, 61, 0, 32768);
		pc = false;
		disk_ioctl(0, CTRL_SYNC, NULL);
		break;
	case PRINT: put("/PRINT.TXT", FA_OPEN_EXISTING, 51, 700, 300); break;
	case SAVE: {
		static char path[256] = "/GAMES/GAME.GB";
		static uint8_t ram[8192];
		save_open(path, "Game.gb", ram, sizeof ram);
		for (int i = 0; i < 8192; i++) ram[i] = pat(62, i);
		if (save_close()) abort();
		break;
	}
	case RESET: create_fatfs_disk(); break;
	case FULL:		// one sector 20 times: the two free blocks, then in place; then 16 new ones: 3 slots, and none free before a sync
		pc = true;
		for (int i = 0; i < 36; i++) {
			memset(b, i + 1, 512);
			if (disk_write(0, b, i < 20 ? SECTOR_NUM - 100 : SECTOR_NUM - NEVER + i - 20, 1)) abort();
		}
		pc = false;
		disk_ioctl(0, CTRL_SYNC, NULL);
		break;
	}
}
static int slurp(const char *name, char *b, uint32_t room)	// a file's length and bytes, -1 none
{
	FIL f;
	UINT n;
	return f_open(&f, name, FA_READ) || f_read(&f, b, room, &n) ? -1 : (int)n;
}

// ---- a look at the drive after a cut ----
typedef struct { uint32_t mixed, cuts, halves, repairs, lost, sector_cuts, sectors, file_cuts, files, own; } tally_t;	// (sectors, files: the most in one cut)
#define ADD(x, n) __atomic_fetch_add(&(x), n, __ATOMIC_RELAXED)
static void most(uint32_t *x, uint32_t n) { for (uint32_t o = *x; o < n && !__atomic_compare_exchange_n(x, &o, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED); ) ; }
static uint8_t whole[FILES][BIG];	// what they hold
static int files_wrong(void)
{
	static char b[BIG + 1];
	int bad = 0;
	for (int f = 0; f < FILES; f++) bad += slurp(fname(f), b, sizeof b) != BIG || memcmp(b, whole[f], BIG);
	return bad;
}
// The drive's sectors that hold neither what they had at the last sync over by step k of o (before: at its start) nor
// a later write begun by then
static uint32_t sectors_wrong(const uint8_t *before, const rec_t *o, uint32_t k)
{
	static const uint8_t *was[SECTOR_NUM];
	uint32_t base = 0, bad = 0;
	uint8_t b[512];
	for (uint32_t s = 0; s < SECTOR_NUM; s++) was[s] = before + 512 * s;
	for (uint32_t i = 0; i < o->syncs; i++) if (o->sync[i].at <= k) base = o->sync[i].writes;
	for (uint32_t i = 0; i < base; i++) was[o->w[i].sector] = o->w[i].d;
	for (uint32_t s = 0; s < SECTOR_NUM; s++) {
		flash_fs_read_FAT_sector(s, b);
		bool ok = !memcmp(b, was[s], 512);
		for (uint32_t i = base; !ok && i < o->writes && o->w[i].at <= k; i++) ok = o->w[i].sector == s && !memcmp(b, o->w[i].d, 512);
		bad += !ok;
	}
	return bad;
}
// a process of its own (fresh RAM, as after a power-on): mount, its steps into repair, then what is wrong into t
static void look(const uint8_t *before, int op, const rec_t *o, uint32_t k, rec_t *repair, tally_t *t)
{
	static char b[100000];
	pid_t p = fork();
	int st;
	if (p) {
		if (waitpid(p, &st, 0) != p || st) ADD(t->lost, 1);
		return;
	}
	rec = repair, repair->steps = 0;
	bool up = mount_fatfs_disk();
	rec = NULL;
	if (op == RESET && !up) create_fatfs_disk(), up = mount_fatfs_disk();	// (main.c, the next USB start)
	if (!up) _exit(1);
	FILINFO fi;
	bool none = f_mount(&vol, "", 1);
	if (op != RESET || none || !f_stat("/GAMES", &fi)) {	// (the reset's new drive: its own file only)
		uint32_t bad = sectors_wrong(before, o, op == RESET ? 0 : k);
		if (bad) ADD(t->sector_cuts, 1), most(&t->sectors, bad);
		bad = none ? FILES : files_wrong();
		if (bad) ADD(t->file_cuts, 1), most(&t->files, bad);
	}
	// its own file: the old one or the new one; one that is made may be there with nothing in it (FatFs makes the entry first)
	int n = slurp(op_file[op], b, sizeof b), is = 0;
	for (int i = 0; op == SAVE && n == 8192 && i < n; i += 512)		// (is: 1 a sector of the old, 2 of the new, 4 of neither)
		is |= !memcmp(b + i, o->text[0] + i, 512) ? 1 : !memcmp(b + i, o->text[1] + i, 512) ? 2 : 4;
	if (is == 3)
		ADD(t->mixed, 1);
	else if (!(n == o->len[0] && (n < 0 || !memcmp(b, o->text[0], n))) && !(n == o->len[1] && !memcmp(b, o->text[1], n)) && !(n == 0 && o->len[0] < 0))
		ADD(t->own, 1);
	_exit(0);
}

// ---- the runs ----
#define PROCS	8
#define TURNS	2500	// each process's on a drive, in the soak
static void *shared(size_t n) { return mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); }
static void flash_map(int fd, int how)
{
	// (past its end 32 MB more to read: a torn map's $FFFF entries, the code before the journal)
	if (mmap(flash, FLASH_BYTES, PROT_READ | PROT_WRITE, how | MAP_FIXED, fd, 0) != flash ||
		mmap(flash + FLASH_BYTES, 2 * FLASH_BYTES, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) {
		perror("test_power_cut: mmap at 0x10000000");
		exit(2);
	}
}
static int fails;
static void reap(void)		// every child done; one that fell over is a failure
{
	for (int st; wait(&st) > 0; ) if (st) printf("FAIL a process ended with %x\n", st), fails++;
}
static int drive(int kind, int other)	// a new drive in a file of memory; other: with those bytes in the journal's place, -1 none
{
	int fd = memfd_create("drive", 0);
	if (ftruncate(fd, FLASH_BYTES)) exit(2);
	if (!fork()) {
		flash_map(fd, MAP_SHARED);
		memset(flash, 0xFF, FLASH_BYTES);
		mount_fatfs_disk();
		build(kind);
		if (other >= 0) other_bytes(other);
		_exit(0);
	}
	reap();
	return fd;
}
// the drive's sectors as v0.3 finds them, the layout read here by hand: at 1 MB "RHE!FS30", then a 16-bit entry a sector, the
// slot's number in 512s from 1 MB, or 0: never written, zeros
static uint8_t *sectors(int fd)
{
	uint8_t *f = mmap(NULL, FLASH_BYTES, PROT_READ, MAP_SHARED, fd, 0), *d = shared(SECTOR_NUM * 512);
	const uint16_t *map = (const uint16_t *)(f + (1 << 20) + 8);
	if (memcmp(f + (1 << 20), "RHE!FS30", 8)) printf("FAIL no header on a new drive\n"), fails++;
	for (int s = 0; s < SECTOR_NUM; s++) if (map[s]) memcpy(d + 512 * s, f + (1 << 20) + 512 * map[s], 512);
	return d;
}
static void every_cut(int fd, const uint8_t *before, const char *kind, int op)
{
	rec_t *o = shared(sizeof *o);
	uint32_t *again = shared(4);
	tally_t *t = shared(sizeof *t);
	if (!fork()) {			// the operation, whole
		flash_map(fd, MAP_PRIVATE);
		rec = o;
		if (!mount_fatfs_disk()) _exit(1);
		rec = NULL;
		f_mount(&vol, "", 1);
		o->len[0] = slurp(op_file[op], o->text[0], sizeof o->text[0]);
		rec = o;
		run(op);
		rec = NULL;
		f_mount(&vol, "", 1);
		o->len[1] = slurp(op_file[op], o->text[1], sizeof o->text[1]);
		power = 1000000;	// a mount with nothing to mend, the same bytes once more: no step
		mount_fatfs_disk();
		if (op == ATR) run(op);
		*again = 1000000 - power;
		static const uint8_t zeros[512];	// zeros into a sector never written: they read the same, but it must have a slot now (a cartridge's sector list)
		_exit(fatfs_disk_write(zeros, SECTOR_NUM - 2, 1) || !flash_fs_sector_offset(SECTOR_NUM - 2));
	}
	reap();
	for (int w = 0; w < PROCS; w++)
		if (!fork()) {
			rec_t *repair = shared(sizeof *repair), *second = shared(sizeof *second);
			flash_map(fd, MAP_PRIVATE);
			for (uint32_t k = 0, after = 0; k <= o->steps; k++) {	// (after: the step after the last record page)
				const step_t *s = &o->step[k];
				bool r = k < o->steps && !s->n && s->off >> 12 == 0xF0;
				if (k % PROCS == (uint32_t)w) {
					ADD(t->cuts, 1);
					look(before, op, o, k, repair, t);
					for (int i = 0, at; r && i < 96; i++) {		// a record page: half done
						const uint32_t *d = (const uint32_t *)s->d, *was = (const uint32_t *)(flash + s->off), bit = 1u << (i & 31);
						for (at = 0; d[at] == 0xFFFFFFFF && d[at + 1] == 0xFFFFFFFF; at += 2) ;
						if (!(was[at] & ~d[at] & bit) || (i < 64 && !(was[at + 1] & ~d[at + 1] & bit))) continue;
						if (!fork()) {
							uint32_t *f = (uint32_t *)(flash + s->off) + at, still = i < 32 || (i > 63 && !d[at]) ? ~bit : bit;
							f[0] &= d[at] | still, f[1] &= d[at + 1] | (i < 64 ? still : d[at] ? 0 : ~0u);
							ADD(t->halves, 1);
							look(before, op, o, k, second, t);
							_exit(0);
						}
						wait(NULL);
					}
					// The mount wrote: cut there too. (A repair that does the operation's own steps again, from the
					// commit on, leaves what they leave, cut anywhere: once a record is enough)
					if (repair->steps > 1 && (k == after || after + repair->steps > o->steps || memcmp(repair->step, &o->step[after], repair->steps * sizeof(step_t))) && !fork()) {
						for (uint32_t j = 0; j + 1 < repair->steps; j++) {
							apply(repair->step[j].off, repair->step[j].n, repair->step[j].d);
							ADD(t->repairs, 1);
							look(before, op, o, k, second, t);
						}
						_exit(0);
					}
					while (wait(NULL) > 0) ;
				}
				if (k < o->steps) apply(s->off, s->n, s->d);
				if (r) after = k + 1;
			}
			_exit(0);
		}
	reap();
	bool bad = t->lost || t->sector_cuts || t->file_cuts || t->own || *again || (op == FULL && !o->forced);
	fails += bad;
	printf("%s %s: %s: %u erases of 4K, %u of 64K, %u pages, %u syncs forced; %u cuts + %u in a record + %u in the mount's repair: no drive %u,"
		" sectors wrong %u (up to %u), other files wrong %u (up to %u of %d), its own %u (%u of both); a mount and the same again: %u steps\n", bad ? "FAIL" : "ok  ", kind, op_name[op], o->erases, o->blocks,
		o->steps - o->erases - o->blocks, o->forced, t->cuts, t->halves, t->repairs, t->lost, t->sector_cuts, t->sectors, t->file_cuts, t->files, FILES, t->own, t->mixed, *again);
	fflush(stdout);
}
static void soak(int fd, const uint8_t *before, uint32_t turns, tally_t *t)	// (a process of its own, and the flash)
{
	rec_t *o = shared(sizeof *o);
	uint8_t *model = shared(SECTOR_NUM * 512);
	memcpy(model, before, SECTOR_NUM * 512);
	flash_map(-1, MAP_SHARED | MAP_ANONYMOUS);
	if (pread(fd, flash, FLASH_BYTES, 0) != FLASH_BYTES) _exit(1);
	for (uint32_t i = 0; i < turns; i++) {
		uint32_t s0 = rnd(1 << 24);
		pid_t p = fork();
		int st;
		if (!p) {
			seed = s0;
			o->steps = o->writes = o->syncs = 0;
			if (!mount_fatfs_disk()) _exit(1);
			rec = o, power = rnd(250);
			for (;;) {
				uint32_t b[128], s = rnd(4) ? rnd(64) * 477 : rnd(SECTOR_NUM);
				for (int j = 0; j < 128; j++) b[j] = rnd(1 << 24);
				if (disk_write(0, (uint8_t *)b, s, 1)) _exit(1);
				if (!rnd(6)) disk_ioctl(0, CTRL_SYNC, NULL);
			}
		}
		waitpid(p, &st, 0);
		if (!st && i % 4 == 3) {	// the power goes in the next mount too
			if (!(p = fork())) { seed = s0 ^ 1, power = rnd(20), mount_fatfs_disk(); _exit(0); }
			waitpid(p, NULL, 0);
			ADD(t->repairs, 1);
		}
		ADD(t->cuts, 1);
		if (!st && !(p = fork())) {
			if (!mount_fatfs_disk()) _exit(1);
			uint32_t bad = sectors_wrong(model, o, o->steps);
			if (bad) ADD(t->sector_cuts, 1), most(&t->sectors, bad);
			for (uint32_t j = 0; j < o->writes; j++) flash_fs_read_FAT_sector(o->w[j].sector, model + 512 * o->w[j].sector);
			_exit(0);
		}
		if (!st) waitpid(p, &st, 0);
		if (st) { ADD(t->lost, 1); break; }		// (nothing to go on with)
	}
	_exit(0);
}

int main(int argc, char **argv)
{
	static const char *const kinds[] = { "fresh drive", "used drive", "tight drive" };
	int fd;
	static char out[1 << 20];
	setvbuf(stdout, out, _IOFBF, sizeof out);	// (what the firmware prints in a child goes with its _exit)
	for (int f = 0; f < FILES; f++) for (int i = 0; i < BIG; i++) whole[f][i] = pat(f, i);
	if (argc == 4 && !strcmp(argv[1], "make")) {
		uint8_t *f = mmap(NULL, FLASH_BYTES, PROT_READ, MAP_SHARED, drive(atoi(argv[3]), -1), 0);
		FILE *o = fopen(argv[2], "wb");
		return !o || fwrite(f, 1, FLASH_BYTES, o) != FLASH_BYTES || fclose(o) || fails;
	}
	if (argc == 3 && !strcmp(argv[1], "read")) {
		if ((fd = open(argv[2], O_RDONLY)) < 0) { perror(argv[2]); return 2; }
		static rec_t none;
		uint8_t *before = sectors(fd);
		flash_map(fd, MAP_PRIVATE);
		bool up = mount_fatfs_disk() && !f_mount(&vol, "", 1);
		uint32_t s = up ? sectors_wrong(before, &none, 0) : SECTOR_NUM, f = up ? files_wrong() : FILES;
		printf("%s: %s, %u sectors wrong, %u of %d files wrong\n", argv[2], up ? "mounts" : "NO DRIVE", s, f, FILES);
		return fails || !up || s || f;
	}
	uint8_t *before[2];
	int fds[2];
	for (int kind = FRESH; kind <= TIGHT; kind++) {
		uint8_t *b = sectors(fd = drive(kind, -1));
		for (int op = 0; op < OPS; op++)
			if (op == FULL ? kind == TIGHT : op == RESET ? kind == USED : kind != TIGHT) every_cut(fd, b, kinds[kind], op);
		if (kind < 2) before[kind] = b, fds[kind] = fd;
	}
	for (int o = 0; o < 4; o++) fd = drive(FRESH, o), every_cut(fd, sectors(fd), others[o].name, PRINT);
	for (int kind = 0; kind < 2; kind++) {
		tally_t *t = shared(sizeof *t);
		for (int w = 0; w < PROCS; w++)
			if (!fork()) { seed = w + 1; soak(fds[kind], before[kind], TURNS, t); }
		reap();
		bool bad = t->lost || t->sector_cuts;
		fails += bad;
		printf("%s %s: the soak: %u cuts, each in the middle of a step, %u of them again in the next mount: no drive %u, sectors wrong %u (up to %u)\n",
			bad ? "FAIL" : "ok  ", kinds[kind], t->cuts, t->repairs, t->lost, t->sector_cuts, t->sectors);
	}
	if (!fails) printf("test_power_cut: PASS\n");
	return fails != 0;
}
