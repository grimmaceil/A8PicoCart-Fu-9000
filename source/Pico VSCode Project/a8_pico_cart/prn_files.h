/**
 * The print files on the cart's file system (atr_dev.h, "the print files"):
 * the folder /PRINTER and the next TEXTFILEnnnn.TXT in it. FatFs only, no
 * Pico SDK headers, so it can be tested on a PC against the repo's own FatFs
 * (tests/test_prn_files.c).
 */

#ifndef __PRN_FILES_H__
#define __PRN_FILES_H__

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

#endif
