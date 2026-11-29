/**
 * Remember: what the cart last started, kept through power-off, so that a
 * power-on starts it again (key R in the menu; atari_cart.c has the
 * commands, A8PicoCart.asm the menu's side).
 *
 * This is the record and its rules, the part that needs no Pico: kept free
 * of Pico SDK and FatFs headers so it can be unit tested on a PC
 * (tests/test_remember.c).
 *
 * The record lives in two raw 4K flash sectors just below the file system
 * (flash offsets $0FE000 and $0FF000; memmap_custom.ld keeps the firmware
 * below them), not in a file: it's read without FatFs, and a write can't
 * be half done. Each sector holds one record, or nothing:
 *
 *   offset  bytes
 *        0      4  "A8RM"
 *        4      2  version (1)
 *        6      2  length (1300)
 *        8      4  sequence number: the higher valid one is the state
 *       12      1  flags: bit 0 Remember is on, bit 1 BASIC is on
 *       13      1  kind: what was last started (REMEMBER_*)
 *       14      1  drives in the drive list, 0-4
 *       15      1  0
 *       16    256  the item's path (CAR/ROM, XEX, or the disk image RETURN
 *                  was pressed on), NUL-padded
 *      272 4 x 256  the drive list's paths, D1: first, NUL-padded
 *     1296      4  CRC-32 of the 1296 bytes before it
 *
 * all little-endian. A new state goes to the sector that doesn't hold the
 * newest valid record (erase, program, read back), with the next sequence
 * number: power lost on the way leaves a bad CRC there and the old state
 * in the other sector. A state equal to the newest one isn't written at
 * all, so starting the same game every day costs no erase. With Remember
 * off the record holds nothing else (no BASIC, no item, no drives), and
 * with no valid record at all Remember is off.
 *
 * The cart's button (the Pico's RUN pin) forgets: the Pico then starts with
 * Remember off and nothing remembered, whatever the record says
 * (remember_start), and the record is switched off at the menu's next
 * REMEMBER command (a flash write only in a menu command: atari_cart.c).
 * Switched off without an erase: the records there are struck out, each by
 * programming a zero over its first byte (flash bits only go from 1 to 0
 * without an erase, and one byte is enough: no "A8RM", no record), the
 * older one first. With no valid record Remember is off. A page program
 * takes about a millisecond, a sector erase 50 to 400: the menu sends this
 * command as it starts, with the cartridge off the bus for as long as the
 * write takes, and a RESET on a 400/800 in that time finds no cartridge.
 */

#ifndef __REMEMBER_H__
#define __REMEMBER_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "menu_names.h"

#define REMEMBER_FLASH_OFFSET	0x0FE000	// the first of the two sectors, from the start of the flash
#define REMEMBER_SECTOR_SIZE	4096
#define REMEMBER_SECTORS		2
#define REMEMBER_RECORD_SIZE	1300
#define REMEMBER_PROGRAM_SIZE	1536	// the record in whole 256-byte flash pages, $FF after it
#define REMEMBER_VERSION		1
#define REMEMBER_PATH_MAX		DRIVE_PATH_MAX

// what was last started
enum {
	REMEMBER_NOTHING,	// nothing since Remember was switched on
	REMEMBER_NO_CART,	// X=Boot: no cartridge image, no drives
	REMEMBER_CART,		// a CAR or ROM file: item
	REMEMBER_XEX,		// an XEX file: item
	REMEMBER_DISKS		// the drive list, or with an empty list the one image: item
};

typedef struct {
	bool remember;		// Remember is on
	bool basic;			// the menu's BASIC switch
	uint8_t kind;		// REMEMBER_*
	char item[REMEMBER_PATH_MAX];
	drive_list_t drives;
} remember_state_t;

// CRC-32 (IEEE 802.3, as zlib's)
uint32_t remember_crc32(const uint8_t *data, size_t n);

// The record for state with this sequence number: REMEMBER_RECORD_SIZE
// bytes, then $FF up to REMEMBER_PROGRAM_SIZE (out's size). With Remember
// off it's the same record whatever else state holds. False, and nothing
// written, if state can't be a record: a path without its NUL, more than
// DRIVE_LIST_MAX drives, an unknown kind.
bool remember_encode(const remember_state_t *state, uint32_t seq, uint8_t *out);

// The state in a sector (its first REMEMBER_RECORD_SIZE bytes are read).
// False, and state untouched, unless it holds a whole record of this
// version with the right CRC.
bool remember_decode(const uint8_t *sector, remember_state_t *state, uint32_t *seq);

// The newer of the two sectors' valid records: returns its sector (0 or 1)
// with its state and sequence number, or -1 if neither sector has one
// (state is then "Remember off", *seq 0). state and seq may be NULL.
int remember_newest(const uint8_t *s0, const uint8_t *s1, remember_state_t *state, uint32_t *seq);

// What the Pico starts with: the newest record's state (as remember_newest;
// "Remember off" if there is none), or, after the cart's button, nothing:
// Remember off, BASIC off, no item, no drives. True if flash is still to be
// told: the button came with Remember on in the record, so the state given
// here is to be stored (remember_plan) once a menu command can write.
bool remember_start(const uint8_t *s0, const uint8_t *s1, bool button, remember_state_t *state);

// What to write so that want is the remembered state: returns the sector
// to erase and program (0 or 1) with its record in out (as remember_encode),
// or -1 if nothing is to be written: want is the state already there, or
// can't be a record.
int remember_plan(const uint8_t *s0, const uint8_t *s1, const remember_state_t *want, uint8_t *out);

// Striking the records out (the cart's button, with Remember on in flash):
// the sectors that hold a valid record, the older first, in sectors; returns
// how many (0-2). Power lost between the two leaves the newest: still on, as
// if the button hadn't been pressed.
int remember_strike_plan(const uint8_t *s0, const uint8_t *s1, int sectors[REMEMBER_SECTORS]);

// What to program at a sector's start to strike its record out: one flash
// page, all $FF (which changes nothing) but a zero for the first byte.
#define REMEMBER_STRIKE_SIZE	256
void remember_strike_page(uint8_t *page);

// Where the name starts in a path: after its last '/'.
const char *remember_base(const char *path);

// A path's folder: the path up to its last '/', "" for a file in the root.
// out: REMEMBER_PATH_MAX bytes.
void remember_folder(const char *path, char *out);

#endif
