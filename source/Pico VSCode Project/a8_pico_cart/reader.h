/**
 * The text reader, core 0's side without the SDK or FatFs (the file through
 * a read callback): a text file as rows of 40 screen codes for the page that
 * ANTIC shows from the cartridge's window. atari_cart.c has the rest: the
 * file, the page's place in the menu's ROM, core 1's loop (cart_engines.h,
 * emulate_reader) and the moves (reader_run).
 * Design: docs/superpowers/specs/2026-11-29-printer-reader-design.md.
 *
 * The page: RDR_TEXT_ROWS rows of text and a status row, RDR_COLS screen
 * codes each. The file is never held in RAM: RDR_CACHE bytes of it at a
 * time, and the offset of every RDR_INDEX_STEP-th line start that the reader
 * has passed on its way down (for the way back up: a line is found by
 * wrapping forward from a line start before it).
 *
 * The text: ASCII or ATASCII, decided by the file's first RDR_CACHE bytes
 * (ATASCII: they have a $9B and neither CR nor LF).
 * - ASCII: LF, CR and CR LF each end a line; $09 is a tab; $20-$7E as they
 *   are, but for the four that the Atari has no glyph for (` as ', { } as
 *   [ ], ~ as -); every other byte is RDR_BAD, a dot in inverse. A UTF-8
 *   character's bytes are one such dot, and a byte order mark at the file's
 *   start is skipped.
 * - ATASCII: $9B ends a line, $7F is a tab, every other byte is shown as
 *   the Atari shows it (its screen code: the graphics, inverse, and for the
 *   control codes their glyphs).
 * A tab goes to the next column that is a multiple of 8. A line longer than
 * the row is wrapped: at its last blank or tab in the row if it has one
 * (which then isn't shown), else after RDR_COLS characters.
 *
 * Moves are by a line, or by several at once (a page is RDR_TEXT_ROWS):
 * never past the file's last line on the last row, nor above its first.
 *
 * The status row, in inverse: a blank, the name (17 characters), "L" and
 * the first row's line number (6 digits), how far the last row is through
 * the file in percent, " Esc=Back". In the percent's place: "MAX" at the
 * last line the reader can keep track of, "ERR" after a read error (the
 * text then ends where the error was).
 */

#ifndef __READER_H__
#define __READER_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RDR_COLS		40
#define RDR_TEXT_ROWS	23
#define RDR_ROWS		(RDR_TEXT_ROWS + 1)		// with the status row
#define RDR_PAGE_SIZE	(RDR_ROWS * RDR_COLS)
#define RDR_CACHE		512
#define RDR_INDEX_STEP	32
#define RDR_NAME		17
#define RDR_BAD			0x8E	// a byte with no character: '.' in inverse

// n bytes of the file from offset off into buf: the bytes read (fewer only
// at the file's end), or < 0 for an error
typedef int (*rdr_read_fn)(void *ctx, uint32_t off, uint8_t *buf, uint32_t n);
int rd_file_read(void *ctx, uint32_t off, uint8_t *buf, uint32_t n);	// that for a FatFs FIL (atari_cart.c)

typedef struct {
	rdr_read_fn read;
	void *ctx;
	uint32_t size;			// the file's (after a read error: up to it)
	bool atascii;
	bool failed;			// a read error
	uint32_t cache_off, cache_len;	// the bytes in cache (cache_len 0: none)
	uint32_t *index;		// index[i]: the offset of line i * RDR_INDEX_STEP
	uint32_t index_max;		// entries there is room for
	uint32_t index_n;		// entries kept so far
	uint32_t top;			// the first row's line (0 = the file's first)
	uint32_t rows;			// rows with a line, RDR_TEXT_ROWS unless the file is shorter
	uint32_t row_off[RDR_TEXT_ROWS + 1];	// each row's line start, and the offset after the last row's line
	uint8_t name[RDR_NAME];	// screen codes, in inverse, blank-filled
	uint8_t cache[RDR_CACHE];
} rdr_t;

// A file of `size` bytes, from its start. index: room for index_max line
// starts (1 or more). name: for the status row (ASCII).
void rdr_open(rdr_t *r, rdr_read_fn read, void *ctx, uint32_t size, uint32_t *index, uint32_t index_max,
	const char *name);

// The line that starts at off as a row (RDR_COLS screen codes, blanks after
// its end). Returns the next line's start; off itself at the file's end
// (the row is then blank).
uint32_t rdr_line(rdr_t *r, uint32_t off, uint8_t row[RDR_COLS]);

// The whole page (RDR_PAGE_SIZE bytes) as it is now
void rdr_draw(rdr_t *r, uint8_t *page);

// One line down (dir 1) or up (-1): the row that comes in (the new last
// row, or the new first row) and the new status row. False, with nothing
// changed, if there is no such line: the file's last line is on the page
// (or the last the index can keep track of), or its first is on top.
bool rdr_move(rdr_t *r, int dir, uint8_t row[RDR_COLS], uint8_t status[RDR_COLS]);

// Up to `lines` lines down (lines > 0) or up (< 0), as far as rdr_move
// goes: the lines moved (0: none, nothing changed). For a move of more
// than a line: the caller then draws the whole page (rdr_draw).
uint32_t rdr_jump(rdr_t *r, int lines);

// ... and the page changed for it: the text rows moved by one, row in, the
// status row replaced. Memory only (what's done in the vertical blank).
void rdr_scroll(uint8_t *page, int dir, const uint8_t row[RDR_COLS], const uint8_t status[RDR_COLS]);

// the status row as it is now
void rdr_status(const rdr_t *r, uint8_t status[RDR_COLS]);

#endif
