/**
 * The 400/800 ATR mode's work area routines (atr_tpl.h).
 */

#include <string.h>
#include "atr_tpl.h"

// a routine's table entry, 8 bytes
enum {
	E_OFFSET,	// from the table
	E_LENGTH,
	E_NEG1,		// loop 1's LDY # operand; these five: offset in the routine, $FF = none
	E_BUF1,		// loop 1's buffer address (a word)
	E_NEG2,
	E_BUF2,
	E_SUM,		// the sum's CMP # operand
	E_END,		// 0
	E_SIZE
};
#define NONE	0xFF
#define HEADER	6

static const uint8_t *entry(const uint8_t *tpl, int k)
{
	return tpl + HEADER + k * E_SIZE;
}

bool atr_tpl_ok(const uint8_t *rom, size_t rom_size, size_t at, unsigned win_code_end)
{
	if (at > rom_size || rom_size - at < HEADER + ATR_TPL_COUNT * E_SIZE)
		return false;
	const uint8_t *tpl = rom + at;
	if (tpl[0] != 'T' || tpl[1] != ATR_TPL_VERSION)
		return false;
	unsigned work_size = ATR_TPL_WORK_SIZE(tpl);
	if (work_size == 0 || ATR_TPL_WORK_OFFSET(tpl) + work_size > win_code_end)
		return false;
	// the trap's two operands: in the fixed code, and two different bytes
	unsigned work = ATR_TPL_WORK_OFFSET(tpl), drives = ATR_TPL_DRIVES_AT(tpl), printer = ATR_TPL_PRINTER_AT(tpl);
	if (drives >= win_code_end || printer >= win_code_end || drives == printer
		|| (drives >= work && drives < work + work_size)
		|| (printer >= work && printer < work + work_size))
		return false;
	for (int k = 0; k < ATR_TPL_COUNT; k++) {
		const uint8_t *e = entry(tpl, k);
		unsigned len = e[E_LENGTH];
		if (len == 0 || len > work_size || at + e[E_OFFSET] + len > rom_size || e[E_END] != 0)
			return false;
		// the operands this file will patch for routine k, and no others
		bool loop1 = k != ATR_TPL_NODATA;
		bool loop2 = k == ATR_TPL_READ2 || k == ATR_TPL_SEND2;
		bool sum = k == ATR_TPL_READ1 || k == ATR_TPL_READ2;
		if ((e[E_NEG1] != NONE) != loop1 || (e[E_BUF1] != NONE) != loop1
			|| (e[E_NEG2] != NONE) != loop2 || (e[E_BUF2] != NONE) != loop2
			|| (e[E_SUM] != NONE) != sum)
			return false;
		if ((loop1 && (e[E_NEG1] >= len || e[E_BUF1] + 1u >= len))
			|| (loop2 && (e[E_NEG2] >= len || e[E_BUF2] + 1u >= len))
			|| (sum && e[E_SUM] >= len))
			return false;
	}
	return true;
}

uint8_t atr_sum6502(const uint8_t *buf, size_t n)
{
	unsigned s = 0, c = 0;
	for (size_t i = 0; i < n; i++) {
		unsigned t = s + buf[i] + c;
		s = t & 255;
		c = t >> 8;
	}
	return (uint8_t)s;
}

// A copy loop for the `count` bytes (1-256) that end at the 6502's address
// `end`: Y counts up from (256 - count) & $FF to 0, from the first byte's
// address less that, which is end - 256 (mod 64K)
static void patch_loop(uint8_t *work, const uint8_t *e, int neg_at, int buf_at, unsigned end, unsigned count)
{
	if (e[neg_at] == NONE || e[buf_at] == NONE)
		return;
	unsigned neg = (256 - count) & 255;
	unsigned addr = (end - 256) & 0xFFFF;
	work[e[neg_at]] = (uint8_t)neg;
	work[e[buf_at]] = (uint8_t)addr;
	work[e[buf_at] + 1] = (uint8_t)(addr >> 8);
}

size_t atr_tpl_build(const uint8_t *tpl, int k, uint16_t dbuf, unsigned n, uint8_t sum, uint8_t *work)
{
	const uint8_t *e = entry(tpl, k);
	size_t len = e[E_LENGTH];
	memcpy(work, tpl + e[E_OFFSET], len);
	if (e[E_NEG2] == NONE)
		patch_loop(work, e, E_NEG1, E_BUF1, dbuf + n, n);
	else {
		patch_loop(work, e, E_NEG1, E_BUF1, dbuf + 256u, 256);
		patch_loop(work, e, E_NEG2, E_BUF2, dbuf + n, n - 256);
	}
	if (e[E_SUM] != NONE)
		work[e[E_SUM]] = sum;
	return len;
}
