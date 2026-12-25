// Host test: power cut at any flash step, the drive must live
// (docs/superpowers/specs/2026-12-24-drive-power-cut-design.md). The firmware's own flash_fs.c, fatfs_disk.c,
// timing_log.c and FatFs on a fake 16 MB flash at the Pico's address (NOR's rule: a program only clears bits).
//
// 1. Every cut: each operation below once whole, its flash steps (an erase, a 256-byte page) recorded; then for
//    every k the flash as it was with the first k of them done, a mount in fresh RAM (a process of its own), and:
//    every sector of the drive holds what it held at the last sync that was over, or a later write to it; every
//    other file is whole, read through FatFs; the operation's own file is the old one or the new one. Where the
//    mount itself writes (a repair), the same after a cut at each of ITS steps, and a second mount.
//    On two drives: fresh, and one whose every slot was used once (no free block: the hard case).
// 2. A soak: random sector writes and syncs on one drive, the power out at a random step, that step HALF done
//    (random bits of an erase or a page), every fourth time again in the mount after it; then the same drive goes
//    on. Thousands of cuts in a row: the journal and its records go round many times.
//
//   test_power_cut                  both, about half a minute on 12 processes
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
	uint32_t steps, erases, blocks, writes, syncs;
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
	if (n) rec->erases += n == 4096, rec->blocks += n != 4096; else memcpy(s->d, d, 256);
}
static void flash_range_erase(uint32_t off, size_t n)	// (the boot ROM's: 64K at a time where it can)
{
	if (off % 4096 || n % 4096 || off + n > FLASH_BYTES) abort();
	for (uint32_t k; n; off += k, n -= k)
		step(off, k = off % 65536 || n < 65536 ? 4096 : 65536, NULL);
}
static void flash_range_program(uint32_t off, const uint8_t *d, size_t n)
{
	if (off % 256 || n % 256 || off + n > FLASH_BYTES) abort();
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
#include "timing_log.c"
#pragma GCC diagnostic pop
bool ras_mode = true, measured_stable = true;
uint32_t ras_sample_delay = 53, measured_s_low = 37, measured_s_period = 139, measured_s_low_min = 25, measured_s_low_max = 44;
uint32_t measured_early_low = 37, measured_tries, measured_at_ms = 210, scan_ok[40], scan_first = 30;
uint16_t scan_bad[40], scan_cseen[40], scan_cbad[40], scan_moved[40];
int scan_steps = 3;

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
	return fatfs_disk_write(b, s, n);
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
static void log_line(void) { timing_log("#####*#####..", "RAM 16+16+0 S80 free d0 W16+16 r0"); }
static void build(int used)
{
	create_fatfs_disk();
	f_mount(&vol, "", 1);
	f_mkdir("/GAMES");
	for (int f = 0; f < FILES; f++) put(fname(f), FA_CREATE_NEW, f, 0, BIG);
	put("/DISK.ATR", FA_CREATE_NEW, 50, 0, 92176);
	put("/PRINT.TXT", FA_CREATE_NEW, 51, 0, 700);
	log_line();
	f_mount(&vol, "", 1);
	uint8_t b[512];
	if (used)	// each sector without a slot written once, as a drive filled once has it
		for (uint32_t s = 0; s < SECTOR_NUM; s++)
			if (!flash_fs_sector_offset(s)) {
				flash_fs_read_FAT_sector(s, b);
				if (!flash_fs_write_FAT_sector(s, b)) abort();
			}
	flash_fs_sync();
	// ... and the journal's records all but used up, so that they run out in the 32 KB copy (no such place in the
	// code before the journal: 512 more rewrites there, no harm)
	for (int i = 0; used && i < 512 && flash[0xF0000 + 480 * 8] == 0xFF; i++) {
		memset(b, i, 512);
		flash_fs_write_FAT_sector(SECTOR_NUM - 1, b);
	}
	flash_fs_sync();
}

// ---- the operations ----
enum { MOUNT, ATR, FILE_, COPY, PRINT, LOG, OPS };
static const char *const op_name[OPS] = { "a mount", "an ATR sector written", "a file written", "the PC copies 32 KB", "a print's sync", "a menu start's log line" };
static const char *const op_file[OPS] = { "/F00.BIN", "/DISK.ATR", "/NEW.TXT", "/COPY.BIN", "/PRINT.TXT", "/TIMING.TXT" };
static void run(int op)
{
	FIL f;
	UINT n;
	uint8_t b[128];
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
	case LOG: measured_s_low++; log_line(); break;		// (another measurement than the last line's)
	}
}
static int slurp(const char *name, char *b, uint32_t room)	// a file's length and bytes, -1 none
{
	FIL f;
	UINT n;
	return f_open(&f, name, FA_READ) || f_read(&f, b, room, &n) ? -1 : (int)n;
}

// ---- a look at the drive after a cut ----
typedef struct { uint32_t cuts, repairs, lost, sector_cuts, sectors, file_cuts, files, own; } tally_t;	// (sectors, files: the most in one cut)
#define ADD(x, n) __atomic_fetch_add(&(x), n, __ATOMIC_RELAXED)
static void most(uint32_t *x, uint32_t n) { for (uint32_t o = *x; o < n && !__atomic_compare_exchange_n(x, &o, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED); ) ; }
static int files_wrong(void)
{
	static char b[BIG + 1];
	int bad = 0;
	for (int f = 0; f < FILES; f++) {
		bool ok = slurp(fname(f), b, sizeof b) == BIG;
		for (int i = 0; ok && i < BIG; i++) ok = (uint8_t)b[i] == pat(f, i);
		bad += !ok;
	}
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
	if (!up) _exit(1);
	uint32_t bad = sectors_wrong(before, o, k);
	if (bad) ADD(t->sector_cuts, 1), most(&t->sectors, bad);
	bad = f_mount(&vol, "", 1) ? FILES : files_wrong();
	if (bad) ADD(t->file_cuts, 1), most(&t->files, bad);
	// its own file: the old one or the new one; one that is made may be there with nothing in it (FatFs makes the entry first)
	int n = slurp(op_file[op], b, sizeof b);
	if (!(n == o->len[0] && (n < 0 || !memcmp(b, o->text[0], n))) && !(n == o->len[1] && !memcmp(b, o->text[1], n)) && !(n == 0 && o->len[0] < 0))
		ADD(t->own, 1);
	_exit(0);
}

// ---- the runs ----
#define PROCS	12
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
static int drive(int used)	// a new drive in a file of memory
{
	int fd = memfd_create("drive", 0);
	if (ftruncate(fd, FLASH_BYTES)) exit(2);
	if (!fork()) {
		flash_map(fd, MAP_SHARED);
		memset(flash, 0xFF, FLASH_BYTES);
		mount_fatfs_disk();
		build(used);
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
		power = 1000000;	// a mount with nothing to mend, the same bytes once more, the same line but for its number: no step
		mount_fatfs_disk();
		if (op == ATR) run(op);
		if (op == LOG) log_line();
		*again = 1000000 - power;
		static const uint8_t zeros[512];	// zeros into a sector never written: they read the same, but it must have a slot now (a cartridge's sector list)
		_exit(fatfs_disk_write(zeros, SECTOR_NUM - 2, 1) || !flash_fs_sector_offset(SECTOR_NUM - 2));
	}
	reap();
	for (int w = 0; w < PROCS; w++)
		if (!fork()) {
			rec_t *repair = shared(sizeof *repair), *second = shared(sizeof *second);
			flash_map(fd, MAP_PRIVATE);
			for (uint32_t k = 0; k <= o->steps; k++) {
				if (k % PROCS == (uint32_t)w) {
					ADD(t->cuts, 1);
					look(before, op, o, k, repair, t);
					if (repair->steps > 1 && !fork()) {		// the mount wrote: cut there too
						for (uint32_t j = 0; j + 1 < repair->steps; j++) {
							apply(repair->step[j].off, repair->step[j].n, repair->step[j].d);
							ADD(t->repairs, 1);
							look(before, op, o, k, second, t);
						}
						_exit(0);
					}
					while (wait(NULL) > 0) ;
				}
				if (k < o->steps) apply(o->step[k].off, o->step[k].n, o->step[k].d);
			}
			_exit(0);
		}
	reap();
	bool bad = t->lost || t->sector_cuts || t->file_cuts || t->own || *again;
	fails += bad;
	printf("%s %-5s drive, %-24s %3u erases of 4K, %u of 64K, %4u pages; %4u cuts + %5u in the mount's repair: no drive %u, sectors wrong %u (up to %u),"
		" other files wrong %u (up to %u of %d), its own %u; a mount and the same again: %u steps\n", bad ? "FAIL" : "ok  ", kind, op_name[op], o->erases, o->blocks,
		o->steps - o->erases - o->blocks, t->cuts, t->repairs, t->lost, t->sector_cuts, t->sectors, t->file_cuts, t->files, FILES, t->own, *again);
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
	static const char *const kinds[2] = { "fresh", "used" };
	int fd;
	static char out[1 << 20];
	setvbuf(stdout, out, _IOFBF, sizeof out);	// (what the firmware prints in a child goes with its _exit)
	if (argc == 4 && !strcmp(argv[1], "make")) {
		uint8_t *f = mmap(NULL, FLASH_BYTES, PROT_READ, MAP_SHARED, drive(atoi(argv[3])), 0);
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
	for (int used = 0; used < 2; used++) {
		uint8_t *before = sectors(fd = drive(used));
		for (int op = 0; op < OPS; op++) every_cut(fd, before, kinds[used], op);
		tally_t *t = shared(sizeof *t);
		for (int w = 0; w < PROCS; w++)
			if (!fork()) { seed = w + 1; soak(fd, before, 400, t); }
		reap();
		bool bad = t->lost || t->sector_cuts;
		fails += bad;
		printf("%s %-5s drive, the soak: %u cuts, each in the middle of a step, %u of them again in the next mount: no drive %u, sectors wrong %u (up to %u)\n",
			bad ? "FAIL" : "ok  ", kinds[used], t->cuts, t->repairs, t->lost, t->sector_cuts, t->sectors);
		fflush(stdout);
	}
	if (!fails) printf("test_power_cut: PASS\n");
	return fails != 0;
}
