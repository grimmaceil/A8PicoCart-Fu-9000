/**
 * ATX (VAPI) disk images for the 400/800 ATR mode: a protected disk as its
 * drive read it, each track's sectors with their place on the track and
 * their FDC status, so a sector can be missing, bad, there twice, long or
 * "weak" (docs/superpowers/specs/2026-11-29-formats-design.md;
 * docs/atr-400-800.md, "Image formats").
 *
 * The cart answers a read the way a drive with that disk turning in it
 * would: the sector that comes under the head next, with its status, and
 * at the time it comes. atx_command works that time out from the clock it
 * is given and says when the OS's SIO routine would have returned;
 * atr400_run (atari_cart.c) holds the answer back until then.
 *
 * Written from the format's public descriptions (the VAPI/ATX file format
 * notes; Altirra's Hardware Reference Manual on the 810): behaviour only.
 * Kept free of Pico SDK and FatFs headers so it can be unit tested on a PC
 * (tests/test_atx.c).
 */

#ifndef __ATX_H__
#define __ATX_H__

#include <stdbool.h>
#include <stdint.h>

// ---- the file ----
#define ATX_HEADER_SIZE		48
#define ATX_H_DENSITY		18	// 0 single, 1 enhanced, 2 double
#define ATX_H_START			28	// offset of the first track record (4 bytes)
#define ATX_TRACK_HEADER	32	// a track record's header:
#define ATX_T_SIZE			0	//   the record's length (4)
#define ATX_T_TYPE			4	//   0 = a track (2)
#define ATX_T_NUMBER		8	//   the track (1)
#define ATX_T_SECTORS		10	//   sectors on it (2)
#define ATX_T_CHUNKS		20	//   offset of its first chunk (4)
#define ATX_CHUNK_HEADER	8	// a chunk: length (4), type (1), sector index (1), value (2)
#define ATX_CHUNK_DATA		0x00
#define ATX_CHUNK_SECTORS	0x01	// the sector list: 8 bytes a sector
#define ATX_CHUNK_WEAK		0x10	// the sector's data is weak from byte `value` on
#define ATX_CHUNK_LONG		0x11	// a long sector
// a sector list entry: number (1), status (1), position (2), data offset in the record (4)
#define ATX_SECTOR_ENTRY	8

// A sector's status: the FDC's status after reading it
#define ATX_ST_DRQ			0x02	// with lost data: a long sector
#define ATX_ST_LOST			0x04
#define ATX_ST_CRC			0x08	// CRC error
#define ATX_ST_RNF			0x10	// record not found: the header is there, no data
#define ATX_ST_DELETED		0x20	// deleted data mark
#define ATX_ST_EXTENDED		0x40	// (the image's own: the entry has extended data)
#define ATX_ST_FDC_MASK		0x3E	// what the drive's status command shows

#define ATX_TRACKS			40
#define ATX_MAX_SECTORS		64		// on one track (a track of duplicates has ~30)
#define ATX_NO_WEAK			0xFFFF

// ---- the drive: an 810, times in microseconds ----
#define ATX_REV_US			208333	// one turn at 288 RPM
#define ATX_REV_UNITS		26042	// ... in the image's position units (8 us)
#define ATX_CMD_US			3200	// the command frame at 19200 baud, and the drive's ACK
#define ATX_STEP_US			5300	// the head, one track
#define ATX_SETTLE_US		10000	// ... and its rest after a seek
#define ATX_SECTOR_FM_US	9600	// from a sector's header to the end of its data, single density
#define ATX_SECTOR_MFM_US	6000	// ... enhanced and double density
#define ATX_RNF_REVS		2		// turns before the FDC says "record not found"
#define ATX_TRIES			4		// reads of a sector that keeps failing
#define ATX_BYTE_US			521		// one byte at 19200 baud: 10 bits
#define ATX_ANSWER_US		1000	// the drive's pause before 'C' or 'E'

// Reads `n` bytes of the image file at `off` into buf; 0 = OK
typedef int (*atx_read_fn)(void *ctx, uint32_t off, void *buf, uint32_t n);

typedef struct {
	uint8_t number;		// the sector's number in its header (1-18, or anything)
	uint8_t status;		// ATX_ST_*
	uint16_t pos;		// where its header is on the track: 0 to ATX_REV_UNITS - 1
	uint32_t data;		// file offset of its data
	uint16_t weak;		// first weak byte, or ATX_NO_WEAK
} atx_sector_t;

// The one track kept in RAM, shared by every mounted image
typedef struct {
	const void *owner;			// the image (atx_t) it belongs to, NULL = none
	int track;
	uint16_t n;					// sectors on it
	atx_sector_t sec[ATX_MAX_SECTORS];
	int last_index;				// the sector the last read ended on, -1 = none (for the tests)
} atx_cache_t;

typedef struct {
	atx_read_fn read;
	void *ctx;
	atx_cache_t *cache;
	uint8_t density;			// 0 single, 1 enhanced, 2 double
	uint8_t spt;				// sectors a track: 18, or 26
	uint16_t sector_size;		// 128, or 256
	uint32_t track_off[ATX_TRACKS];	// each track record's file offset, 0 = the image has none
	// the drive
	uint8_t head;				// the track the head is on
	uint8_t fdc;				// the FDC's status after the last read (ATX_ST_*; 0 = good)
	bool failed;				// the last command failed (the status command's bit 2)
	uint32_t rnd;				// for weak data
} atx_t;

// The image behind `read`, file_bytes long: checks the header and finds the
// track records. cache: where its tracks' sector lists go, one track at a
// time (images may share one). False if it isn't an ATX the cart can serve.
bool atx_mount(atx_t *a, atx_cache_t *cache, atx_read_fn read, void *ctx, uint32_t file_bytes);

// Sectors the disk has by its density: 720, or 1040.
uint32_t atx_num_sectors(const atx_t *a);

// The first copy of a sector that reads without error (else the first with
// data at all), with no timing, into buf (128 or 256 bytes; sectors 1-3 of
// a double density disk as they are on the disk: 256): what the drive
// list's auto-flip looks at. 0 = OK, else there is none.
int atx_plain_read(atx_t *a, uint32_t sector, uint8_t *buf);

// One SIO command for the disk in drive `unit` (0 = D1:), at time now_us
// (microseconds, from any start): cfb is the command frame (device,
// command, aux1, aux2), buf receives the data frame (512 bytes of room).
// Returns the SIO status (atr_sio.h). *done_us is when the OS's SIO routine
// would have returned with a real drive: the answer isn't due before.
// *has_data: buf holds a data frame for the Atari although the status
// isn't SIO_OK (a sector read with an error: the drive sends it after its
// 'E', and SIO stores it).
uint8_t atx_command(atx_t *a, uint8_t unit, const uint8_t cfb[4], uint8_t *buf,
	uint64_t now_us, uint64_t *done_us, bool *has_data);

#endif
