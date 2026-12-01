/**
 * The 400/800 ATR mode's drive list and printer (docs/atr-400-800.md,
 * "Drives D1:-D4:, the printer, the disk swap key"): which mounted image is
 * in which drive, the SELECT key that puts the list's next disk in D1:, and
 * the P: device's commands, with a record's text for the print file.
 *
 * The list has up to ATR_MAX_DISKS disks. The first four are drives D1:-D4:
 * (never more: the 6502's trap answers D1:-Dn:, n <= 4). D2:-D4: keep the
 * list's disks 2-4, always. D1: alone moves: it starts with disk 1 and gets
 * every disk of the list in turn, in the list's order, disk 1 again after
 * the last (the SELECT key and auto-flip). Disks 5-10 are only ever in D1:.
 * With 2-4 disks D1: so gets the disks that D2:-D4: have, too: after one
 * step with two disks, D1: and D2: both have disk 2.
 * Kept free of Pico SDK and FatFs headers so it can be unit tested on a PC
 * (tests/test_atr_dev.c).
 */

#ifndef __ATR_DEV_H__
#define __ATR_DEV_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "atr_sio.h"

#define ATR_MAX_DRIVES		4	// D1:-D4:
#define ATR_MAX_DISKS		10	// the list: disks that D1: can have
#define SIO_DEVICE_PRINTER	0x40

// AW_GO's byte for a new command: bit 7, and CONSOL (0 = held)
#define ATR_GO_NEW		0x80
#define ATR_GO_START	0x01
#define ATR_GO_SELECT	0x02
#define ATR_GO_OPTION	0x04

// ---- the drive list ----

// D1:'s commands with less than ATR_FLIP_GAP_MS between them (auto-flip)
typedef struct {
	uint16_t first;	// the first sector read
	uint8_t reads;	// sector reads (255: or more)
	bool other;		// a write, or anything else that isn't a read
} atr_burst_t;

typedef struct {
	uint8_t image[ATR_MAX_DRIVES];	// the mounted image in each drive (D1: first): D1:'s moves, drive k + 1 keeps image k
	uint8_t n;						// drives, 1-4: min(disks, 4)
	uint8_t disks;					// mounted images, 1-10
	bool select_held;				// at the last D1: command
	// auto-flip (atr_drives_search):
	bool timed;						// last_ms is a D1: command's time
	uint32_t last_ms;
	atr_burst_t burst, prev_burst;	// the burst going on, and the one before it
	uint16_t search;				// D1:'s directory search so far: the last of its sectors read in order from 361 (0: none)
	uint16_t search_end;			// ... and the sector that search ends at (the directory's end on D1:'s disk)
	uint16_t dir_end[ATR_MAX_DISKS];	// each image's atr_dos2_dir_end, once asked for
	bool dir_known[ATR_MAX_DISKS];
} atr_drives_t;

// disks images (1 to ATR_MAX_DISKS): image i in drive i for the first four
void atr_drives_init(atr_drives_t *d, unsigned disks);

// The drive a command frame's device is for (0 = D1:), or -1 if it isn't
// one of the list's drives.
int atr_drives_unit(const atr_drives_t *d, uint8_t device);

// A new command for `device`, `go` the byte the trap wrote to AW_GO. The
// disk swap key: a D1: command with SELECT held, after a D1: command
// without it, puts the list's next disk in D1: before the command is done
// (after the last disk the first again; the other drives keep theirs). True
// if D1:'s disk changed.
// (Commands for other devices change nothing, so SELECT held through a
// program's D2: accesses still swaps once. And the key must be up at one
// D1: command after the start before it swaps: held while the disk boots,
// it isn't a swap.)
bool atr_drives_command(atr_drives_t *d, uint8_t device, uint8_t go);

// ---- auto-flip: the next disk when a program asks for the same thing again,
// or for what only another disk has ----

#define ATR_FLIP_GAP_MS		1500	// without a D1: command: the end of a burst
#define ATR_FLIP_MAX_READS	8		// in a burst that can be a probe

#define DOS2_VTOC_SECTOR	360
#define DOS2_DIR_FIRST		361
#define DOS2_DIR_LAST		368

// The sector a file search ends at on a disk with a DOS 2 directory (DOS
// 2.0S/D, 2.5, MyDOS and the like): the first of sectors 361-368 with an
// entry that was never used (flag byte $00; 8 entries of 16 bytes in a
// sector's first 128 bytes, in double density too), 368 if there is none. 0
// if the disk doesn't look like one: sectors of 128 or 256 bytes and at
// least 368 of them; sector 360 a VTOC (byte 0, the DOS code, 1 to 34; its
// sector count 1 to the image's, and no more free sectors than that); and no
// entry before the end with bit 3 of its flag byte set (no DOS uses it).
uint16_t atr_dos2_dir_end(const atr_disk_t *disk);

// A new command (cfb, the command frame) for one of the drives at time
// now_ms (milliseconds, from any start; it may wrap), after
// atr_drives_command and before it is done; disks[i] is image i. Auto-flip:
// when a program that didn't find what it wanted on D1:'s disk ("insert
// disk 2") asks for the same again, D1: gets the list's next disk as with
// the swap key, before the read is done; or when it reads, after a prompt,
// a sector that D1:'s disk has nothing in and another disk has. True if
// D1:'s disk changed. Which of the rules say so depends on the disk in D1: at that
// read: the first for a disk with a DOS 2 directory, the other two for any
// other disk:
//
// - A disk with a DOS 2 directory (atr_dos2_dir_end): a DOS that doesn't
//   find a file reads the directory from sector 361 up to its end, and the
//   next try starts with 361 again. So: D1: commands read 361, 362, ... up
//   to the directory's end, one after the other, and the next D1: command
//   reads 361 again: a flip, at that read (which then is the first of a
//   search on the new disk), however long the program waited. Any other
//   D1: command in between is no such search: another sector's read (a
//   found file's sectors, the VTOC), a write, a format, a PERCOM write, an
//   unknown command. A search that found its file never flips, whatever
//   comes later.
// - Any other disk: D1:'s commands are taken in bursts, a burst ending when
//   no D1: command comes for ATR_FLIP_GAP_MS. The first command of a burst
//   being a read of the sector the burst before began with, and that burst
//   having been reads only, ATR_FLIP_MAX_READS at most (a probe: an ID
//   sector, another DOS's directory), is a retry after a prompt: a flip.
//   Not without the pause, and not after a longer burst or one with a write.
// - Any other disk, too (the empty sector): a program that says "insert side
//   B", waits for a key and then reads side B's sectors without a look at
//   what's in the drive. The first command of a burst (so: after a pause of
//   ATR_FLIP_GAP_MS, and after an earlier D1: command; not the first command
//   of all, or the first after a flip or a swap) being a read of a sector
//   that D1:'s disk has, with every byte of it zero (128 bytes of sectors
//   1-3, else the image's sector size), while the same sector of another
//   disk of the list has a byte that isn't: a flip, on by as many disks as
//   it takes for D1: to get the first disk, in the list's order after
//   D1:'s own (and round to the first), that has data there (disks - 1 at
//   most); none has: no flip. A sector that a
//   disk doesn't have, or that can't be read, is neither empty nor data. If
//   the rule above flips at the same read, that is the flip: one disk on.
//   Only a burst's first read looks at the disks' sectors: D1:'s, and if
//   that's empty the others' until one has data.
//
// For both: D1:'s status ('S') and PERCOM read ('N') commands are passed
// over as if they hadn't come (a DOS may ask those at any time; they don't
// keep a burst going either), and so are commands for other drives and
// devices. A flip, and a swap by the SELECT key, start from nothing: no
// search and no bursts so far, but for a flip's own read (so the same
// command never does both, and the next disk can flip in turn). With one
// disk nothing flips.
// An image's directory end is worked out when first needed and kept until a
// write to its sectors 360-368 or a format (in any drive).
bool atr_drives_search(atr_drives_t *d, const uint8_t cfb[4], const atr_disk_t disks[], uint32_t now_ms);

// ---- the printer ----

// The text of one 'W' record of n bytes for the print file: up to the
// record's EOL ($9B), which becomes CR LF (what follows is the handler's
// padding); without an EOL all n bytes and no line end (the line goes on in
// the next record). ATASCII TAB ($7F) becomes a tab, inverse characters
// normal ones, and other control characters '.'. out must hold n + 1
// bytes. Returns the text's length.
size_t atr_prn_text(const uint8_t *rec, size_t n, char *out);

// One SIO command for the printer. cfb is the command frame; for 'W' buf
// holds the record's n bytes (n = 0: no data came with it), and its text
// goes to text (n + 1 bytes), its length to *text_len; 'S' puts the 4
// status bytes in buf. *text_len is 0 for anything else. Returns the SIO
// status.
uint8_t atr_prn_command(const uint8_t cfb[4], uint8_t *buf, size_t n, char *text, size_t *text_len);

// ---- the print files ----
//
// Each print goes to its own file on the cart, ATR_PRN_DIR "/TEXTFILEnnnn.TXT",
// four digits from 0001: TEXTFILE0001.TXT, TEXTFILE0002.TXT, ... A new file
// starts at a record ('W') when nothing was printed yet since ATR mode
// started, or when the last record came ATR_PRN_NEW_FILE_MS or more before.
// Its number is the highest in the folder + 1; with 9999 there, the lowest
// that is free.
#define ATR_PRN_DIR				"/PRINTER"
#define ATR_PRN_FILE_MAX		9999
#define ATR_PRN_NEW_FILE_MS		10000
#define ATR_PRN_PATH_SIZE		sizeof(ATR_PRN_DIR "/TEXTFILE0000.TXT")

// The number of a print file's name (without its folder): "TEXTFILE", four
// digits, ".TXT", in any case and nothing else: 0-9999. -1 for other names.
int atr_prn_file_number(const char *name);

// Print file n's path (ATR_PRN_PATH_SIZE bytes with the NUL)
void atr_prn_file_path(unsigned n, char *out);

// The folder's numbers: give it every file name in the folder, then ask for
// the next file's number.
typedef struct {
	bool any;			// a print file was seen
	uint16_t highest;	// ... the highest number
	uint8_t used[(ATR_PRN_FILE_MAX + 8) / 8];	// bit n: file n is there
} atr_prn_scan_t;

void atr_prn_scan_init(atr_prn_scan_t *s);
void atr_prn_scan_name(atr_prn_scan_t *s, const char *name);
// 1 for an empty folder; the highest number + 1; with ATR_PRN_FILE_MAX
// there, the lowest free number from 1; 0 if every number is taken.
unsigned atr_prn_scan_next(const atr_prn_scan_t *s);

// The time rule. printed: a record came before (since ATR mode started), at
// last_ms; now_ms: this record's time (milliseconds from any start; it may
// wrap). True if this record starts a new file.
bool atr_prn_new_file(bool printed, uint32_t last_ms, uint32_t now_ms);

#endif
