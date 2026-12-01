/**
 * The print files on the cart's file system (atr_dev.h, "the print files"):
 * the folder /PRINTER and the next TEXTFILEnnnn.TXT in it. FatFs only, no
 * Pico SDK headers, so it can be tested on a PC against the repo's own FatFs
 * (tests/test_prn_files.c).
 */

#ifndef __PRN_FILES_H__
#define __PRN_FILES_H__

#include <stdbool.h>
#include <stdint.h>
#include "ff.h"
#include "atr_dev.h"

// The folder, if it isn't there (the cart on USB, before the PC sees the
// drive). An existing file or folder of that name is left as it is.
void prn_dir_make(void);

// The next print file, made (empty) and open for writing in *fil: the folder
// is read for its numbers (and made, if it's missing), and the file gets the
// highest + 1, or with TEXTFILE9999.TXT there the lowest free one
// (atr_prn_scan_next). Folders in /PRINTER don't count, whatever their names.
// An existing file is never opened or replaced. Returns the file's number,
// or 0 with nothing open: the folder can't be read or made (a file of its
// name is in the way), every number is taken, or the volume is full.
// scan and fno are work space (1.3K and FatFs's long name: not on the stack).
unsigned prn_file_create(FIL *fil, atr_prn_scan_t *scan, FILINFO *fno);

// A print's text on its way to the file: it gathers in RAM (flash takes no
// partial write) and goes out a whole 512-byte piece at a time.
#define PRN_PIECE		512		// a FAT sector
#define PRN_SYNC_AT		4096
typedef struct {
	uint16_t len;		// bytes gathered in the buffer
	uint16_t unsynced;	// bytes written to the file since its last sync
} prn_text_t;

// The whole pieces of the t->len bytes in buf go to fil and the rest moves
// to buf's start; the file is synced every PRN_SYNC_AT bytes. all: every
// byte, and synced. fil NULL: the bytes are dropped. False if a write or
// the sync failed.
bool prn_text_write(FIL *fil, uint8_t *buf, prn_text_t *t, bool all);

#endif
