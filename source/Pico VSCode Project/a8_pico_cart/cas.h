/**
 * CAS files: a program for the OS's cassette boot in a container. The cart
 * loads it like an XEX (atari_cart.c, load_file; A8PicoCart.asm, "CAS
 * FILES"; docs/400-800-PORT.md, "CAS files"): cas_boot takes out the boot
 * file, the data bytes of its first records.
 *
 * The format, from the atari800 emulator's and A8CAS's descriptions of it
 * (behaviour only): chunks of a 4-byte type, a length (2 bytes) and an aux
 * value (2), then `length` bytes. 'FUJI' is the tape's description, 'baud'
 * sets the rate (aux), 'data' is one record as it is on the tape, its
 * checksum last (aux: the gap before it in ms). 'fsk ' and 'pwm?' chunks
 * hold signals the OS's SIO can't read (turbo systems, protection): a tape
 * with any of those is refused.
 * Kept free of Pico SDK and FatFs headers so it can be unit tested on a PC
 * (tests/test_cas.c).
 */

#ifndef __CAS_H__
#define __CAS_H__

#include <stdbool.h>
#include <stdint.h>

#define SIO_DEVICE_CASSETTE	0x60
#define SIO_CHECKSUM_ERROR	0x8F	// SIO's status for a record whose checksum is wrong

#define CAS_CHUNK_HEADER	8
#define CAS_MAX_RECORD		512		// bytes without the checksum (the trap's routines copy up to 512)

// Reads `n` bytes of the image file at `off` into buf; 0 = OK
typedef int (*cas_read_fn)(void *ctx, uint32_t off, void *buf, uint32_t n);

typedef struct {
	cas_read_fn read;
	void *ctx;
	uint32_t bytes;		// the file's length
	uint32_t pos;		// file offset of the next chunk
	uint32_t records;	// 'data' chunks in the file
	uint32_t served;	// ... of them read so far
} cas_t;

enum { CAS_OK, CAS_NOT_CAS, CAS_TURBO, CAS_NO_DATA };

// The tape behind `read`, file_bytes long, rewound. CAS_NOT_CAS: no 'FUJI'
// chunk first, or a chunk runs past the file's end; CAS_TURBO: it has
// 'fsk ' or 'pwm?' chunks; CAS_NO_DATA: no record at all.
int cas_mount(cas_t *c, cas_read_fn read, void *ctx, uint32_t file_bytes);

// SIO's read of the next record, n bytes (DBYT; the OS's records are 131:
// $55 $55, a control byte, 128 data bytes): the next 'data' chunk into buf
// (CAS_MAX_RECORD + 1 bytes of room), and the tape moves on. Returns the
// SIO status: SIO_OK; SIO_CHECKSUM_ERROR if the record's last byte isn't
// the sum of the others (then *has_data: SIO has stored the bytes all the
// same); SIO_TIMEOUT at the tape's end, for a record of another length
// than n + 1 (SIO would wait for bytes that don't come, or lose the
// rest), or for n over CAS_MAX_RECORD; SIO_DEVICE_ERROR if the file can't
// be read.
uint8_t cas_read_record(cas_t *c, uint32_t n, uint8_t *buf, bool *has_data);

#define CAS_BOOT_RECORD		131		// an OS record without its sum: $55 $55, the control byte, 128 bytes
#define CAS_EOF				0xFE	// the control byte of the OS's end-of-file record

// The boot file into out (32K of room): the first record's data starts
// with the boot header (flags, NREC, LOAD, INIT: OS rev. B $F30E, XL OS
// $C5C9), and the data bytes (128) of the first NREC records (0: 256, as
// the OS counts), header included, go to out one after another, as the OS
// moves them to LOAD ($F32D / $C5E8). Each must be an OS record whose sum
// is right and which isn't the end-of-file record (the OS: BOOT ERROR).
// Returns NREC * 128, or 0 with *bad = the record (1 = the first) that
// isn't, and the file is past it.
uint32_t cas_boot(cas_t *c, uint8_t *out, int *bad);

// SIO's checksum of n bytes: each added with the carry of the addition
// brought round.
uint8_t cas_checksum(const uint8_t *p, uint32_t n);

#endif
