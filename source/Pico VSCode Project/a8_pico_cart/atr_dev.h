/**
 * The 400/800 ATR mode's drive list and printer (docs/atr-400-800.md,
 * "Drives D1:-D4:, the printer, the disk swap key"): which mounted image is
 * in which drive, the SELECT key that moves the list on by one disk, and
 * the P: device's commands, with a record's text for the print file.
 * Kept free of Pico SDK and FatFs headers so it can be unit tested on a PC
 * (tests/test_atr_dev.c).
 */

#ifndef __ATR_DEV_H__
#define __ATR_DEV_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ATR_MAX_DRIVES		4
#define SIO_DEVICE_PRINTER	0x40

// AW_GO's byte for a new command: bit 7, and CONSOL (0 = held)
#define ATR_GO_NEW		0x80
#define ATR_GO_START	0x01
#define ATR_GO_SELECT	0x02
#define ATR_GO_OPTION	0x04

// ---- the drive list ----

typedef struct {
	uint8_t image[ATR_MAX_DRIVES];	// the mounted image in each drive (D1: first)
	uint8_t n;						// drives, 1-4
	bool select_held;				// at the last D1: command
} atr_drives_t;

// n images, image i in drive i
void atr_drives_init(atr_drives_t *d, unsigned n);

// The drive a command frame's device is for (0 = D1:), or -1 if it isn't
// one of the list's drives.
int atr_drives_unit(const atr_drives_t *d, uint8_t device);

// A new command for `device`, `go` the byte the trap wrote to AW_GO. The
// disk swap key: a D1: command with SELECT held, after a D1: command
// without it, moves every disk one drive down before the command is done:
// D1: gets D2:'s, ... the last drive D1:'s. True if the list changed.
// (Commands for other devices change nothing, so SELECT held through a
// program's D2: accesses still swaps once. And the key must be up at one
// D1: command after the start before it swaps: held while the disk boots,
// it isn't a swap.)
bool atr_drives_command(atr_drives_t *d, uint8_t device, uint8_t go);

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

// The print file's name for a number 1-999: "PRINTnnn.TXT" (out: 13 bytes)
void atr_prn_name(unsigned number, char out[13]);

// The number in such a name (any case), or 0 if it isn't one
unsigned atr_prn_number(const char *name);

// The numbers in use, for picking the next free one: a bit each
typedef struct { uint8_t used[125]; } atr_prn_numbers_t;	// bits 1-999
void atr_prn_numbers_add(atr_prn_numbers_t *s, const char *name);	// a file in the folder
unsigned atr_prn_numbers_free(const atr_prn_numbers_t *s);		// the lowest free, 0 = none

#endif
