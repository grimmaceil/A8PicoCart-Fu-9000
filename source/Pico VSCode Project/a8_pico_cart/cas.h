/**
 * CAS files: a program for the OS's cassette boot in a container. The cart
 * hands its records over one at a time, straight from the file: part 1, the
 * boot file, at the start (A8PicoCart.asm, "CAS FILES"), then one for each
 * read the program itself asks SIO for (docs/atr-400-800.md, "Tapes").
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
	uint16_t left;		// part 1's records still to go, the one after them too (0: the program's own reads)
	uint16_t at;		// ... the next one's address in the Atari
	uint8_t boot[10];	// part 1's header: flags, NREC, LOAD, INIT (OS rev. B $F30E, XL OS $C5C9); then what the OS's C:
						// handler has when the program starts: BPTR, FTYPE, FEOF, BLIM (CasBoot stores them)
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
#define CAS_BUF				0x03FD	// the C: handler's buffer, a whole record

// Part 1 looked through, only c->boot kept: the first NREC records
// (0: 256, as the OS counts) must each be an OS record whose sum is right and
// which isn't the end-of-file record (the OS: BOOT ERROR). Returns how many,
// the tape rewound for cas_next, or 0 with *bad = the record (1 = the first)
// that isn't. r: CAS_MAX_RECORD + 1 bytes of room.
int cas_boot(cas_t *c, uint8_t *r, int *bad);

// The answer to the 6502's next request, into buf (CAS_MAX_RECORD + 1 bytes
// of room). In part 1, whatever it asked for: the next record's 128 data
// bytes (*n) for their place from LOAD on (*dbuf; header included, as the OS
// moves them: $F32D / $C5E8); after NREC of them one more record, as the OS
// reads it ($F35E / $C61B: the end-of-file record, or the program's first),
// for the C: handler's buffer (*has_data: there is one): CAS_PART1_END. There the tape stops: from then on cas_read_record of *n
// bytes, a record for each read the program asks for.
uint8_t cas_next(cas_t *c, uint8_t *buf, uint16_t *dbuf, uint16_t *n, bool *has_data);
#define CAS_PART1_END		0x88	// (bit 7: the window's load loop ends, A8PicoCart.asm)

// Nothing left, or only an end-of-file record: many programs count their
// records and never read it.
bool cas_over(const cas_t *c);

// SIO's checksum of n bytes: each added with the carry of the addition
// brought round.
uint8_t cas_checksum(const uint8_t *p, uint32_t n);

#endif
