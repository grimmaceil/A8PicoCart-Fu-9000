/**
 * The 400/800 ATR mode's work area routines (A8PicoCart.asm, "the work
 * area's routines"; docs/atr-400-800.md, "The window").
 *
 * The SIO trap in the CCTL window has a fixed part and a work area that the
 * firmware rewrites for each command while the 6502 waits for the status: a
 * copy of one of five routines kept in the boot ROM, its operands patched
 * for the command's buffer and length. The boot ROM's table says where the
 * routines and their operands are, so this file knows no 6502 addresses.
 * Kept free of Pico SDK headers so it can be unit tested on a PC
 * (tests/test_atr_tpl.c, which runs the routines in a small 6502).
 */

#ifndef __ATR_TPL_H__
#define __ATR_TPL_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ATR_TPL_VERSION	2
#define ATR_TPL_MAX_BYTES	512		// two copy loops of up to 256 bytes
#define ATR_TPL_SUM_ERROR	0x8F	// SIO's checksum error: the status after three wrong sums

// the routines, in the table's order
enum {
	ATR_TPL_NODATA,		// no data phase, or the command failed
	ATR_TPL_READ1,		// data port -> DBUF, 1-256 bytes, checked by sum
	ATR_TPL_READ2,		// ... 257-512 bytes
	ATR_TPL_SEND1,		// DBUF -> data port, 1-256 bytes, then their sum
	ATR_TPL_SEND2,		// ... 257-512 bytes
	ATR_TPL_COUNT
};

// the table's header: 'T', version, work area offset in the window, its
// size, and the window offsets of the trap's two operands that are patched
// once, at ATR start: the number of drives (1-4: the trap takes D1: to Dn:)
// and the printer's device ($40; a value no device uses: no printer)
#define ATR_TPL_WORK_OFFSET(tpl)	((tpl)[2])
#define ATR_TPL_WORK_SIZE(tpl)		((tpl)[3])
#define ATR_TPL_DRIVES_AT(tpl)		((tpl)[4])
#define ATR_TPL_PRINTER_AT(tpl)		((tpl)[5])

// Is there a table this file can use at rom[at]? Every routine must lie in
// the ROM and fit the work area, its operands in it, and the work area in
// the window's code part (below win_code_end); the two operands of the
// header in that part too, and not in the work area.
bool atr_tpl_ok(const uint8_t *rom, size_t rom_size, size_t at, unsigned win_code_end);

// The sum the routines make of n bytes: each byte added with the carry of
// the last addition (6502 ADC), from 0 and no carry; the low 8 bits.
uint8_t atr_sum6502(const uint8_t *buf, size_t n);

// The read or send routine for n bytes (1-512)
static inline int atr_tpl_read_for(unsigned n) { return n <= 256 ? ATR_TPL_READ1 : ATR_TPL_READ2; }
static inline int atr_tpl_send_for(unsigned n) { return n <= 256 ? ATR_TPL_SEND1 : ATR_TPL_SEND2; }

// Copies routine k from the table tpl (checked by atr_tpl_ok) to work,
// patched for n bytes (1-256 for the one-loop routines, 257-512 for the
// two-loop ones; not used by ATR_TPL_NODATA) at the 6502's address dbuf, and
// for the reads the sum the 6502 must get. Returns the routine's length.
size_t atr_tpl_build(const uint8_t *tpl, int k, uint16_t dbuf, unsigned n, uint8_t sum, uint8_t *work);

#endif
