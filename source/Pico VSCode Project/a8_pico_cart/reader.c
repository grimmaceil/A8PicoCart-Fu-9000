/**
 * The text reader, core 0's side without the SDK or FatFs (reader.h).
 */

#include <string.h>
#include "reader.h"

// the file's byte at pos, or -1 past its end (a read error ends the file there)
static int rdr_byte(rdr_t *r, uint32_t pos)
{
	if (pos >= r->size)
		return -1;
	if (pos - r->cache_off >= r->cache_len) {	// (also below cache_off: unsigned)
		uint32_t base = pos & ~(uint32_t)(RDR_CACHE - 1);
		int n = r->read(r->ctx, base, r->cache, RDR_CACHE);
		r->cache_off = base;
		r->cache_len = n > 0 ? (uint32_t)n : 0;
		if (pos - base >= r->cache_len) {
			r->failed = true;
			r->size = pos;
			return -1;
		}
	}
	return r->cache[pos - r->cache_off];
}

// ASCII or ATASCII (c: the character without its inverse bit) to a screen code
static uint8_t screen_code(uint8_t c)
{
	return c < 0x20 ? c + 0x40 : c < 0x60 ? c - 0x20 : c;
}

void rdr_open(rdr_t *r, rdr_read_fn read, void *ctx, uint32_t size, uint32_t *index, uint32_t index_max,
	const char *name)
{
	memset(r, 0, sizeof(*r));
	r->read = read;
	r->ctx = ctx;
	r->size = size;
	r->index = index;
	r->index_max = index_max;
	for (int i = 0; i < RDR_NAME; i++) {
		uint8_t c = *name ? (uint8_t)*name++ : ' ';
		r->name[i] = (c >= 0x20 && c < 0x7F ? screen_code(c) : screen_code('?')) | 0x80;
	}
	// ATASCII: a $9B, and neither CR nor LF, in the first block
	bool eol = false, crlf = false;
	if (rdr_byte(r, 0) >= 0)
		for (uint32_t i = 0; i < r->cache_len; i++) {
			eol = eol || r->cache[i] == 0x9B;
			crlf = crlf || r->cache[i] == '\n' || r->cache[i] == '\r';
		}
	r->atascii = eol && !crlf;
	// a UTF-8 byte order mark isn't text
	uint32_t start = 0;
	if (!r->atascii && rdr_byte(r, 0) == 0xEF && rdr_byte(r, 1) == 0xBB && rdr_byte(r, 2) == 0xBF)
		start = 3;
	r->index[0] = start;
	r->index_n = 1;
	r->top = 0;
	uint8_t row[RDR_COLS];
	uint32_t off = start;
	for (r->rows = 0; r->rows < RDR_TEXT_ROWS && off < r->size; r->rows++) {
		r->row_off[r->rows] = off;
		off = rdr_line(r, off, row);
	}
	// (a read error in there shortens the file: rows that start past its new end aren't lines)
	while (r->rows > 0 && r->row_off[r->rows - 1] >= r->size)
		r->rows--;
	if (off > r->size)
		off = r->size;
	r->row_off[r->rows] = r->rows ? off : start;
}

uint32_t rdr_line(rdr_t *r, uint32_t off, uint8_t row[RDR_COLS])
{
	unsigned col = 0;
	unsigned brk_col = 0;		// the row's last blank or tab: its column ...
	uint32_t brk_next = 0;		// ... and the byte after it (0: none yet)
	unsigned cont = 0;			// bytes still to come of a UTF-8 character
	uint32_t pos = off;
	int c;
	memset(row, 0, RDR_COLS);
	while ((c = rdr_byte(r, pos)) >= 0) {
		// the line's end
		if (r->atascii ? c == 0x9B : c == '\n')
			return pos + 1;
		if (!r->atascii && c == '\r')
			return pos + (rdr_byte(r, pos + 1) == '\n' ? 2 : 1);
		// the rest of a UTF-8 character: no column of its own
		if (cont && (c & 0xC0) == 0x80) {
			cont--;
			pos++;
			continue;
		}
		cont = 0;
		bool tab = c == (r->atascii ? 0x7F : 0x09);
		bool blank = c == ' ';
		if (col == RDR_COLS) {
			// the row is full, and the line goes on
			if (blank || tab)
				return pos + 1;		// ... with white space: the next row starts after it
			if (brk_next) {			// ... in a word: the whole word goes to the next row
				memset(row + brk_col, 0, RDR_COLS - brk_col);
				return brk_next;
			}
			return pos;				// ... a word as long as the row: cut here
		}
		if (tab) {
			brk_col = col;
			brk_next = pos + 1;
			col = (col | 7) + 1;	// (40 is a multiple of 8: never past the row)
		}
		else {
			uint8_t code;
			if (r->atascii)
				code = screen_code(c & 0x7F) | (c & 0x80);
			else if (c >= 0x20 && c < 0x7F) {
				if (c == '`') c = '\'';
				else if (c == '{') c = '[';
				else if (c == '}') c = ']';
				else if (c == '~') c = '-';
				code = screen_code((uint8_t)c);
			}
			else {
				code = RDR_BAD;
				// a UTF-8 character's first byte: the bytes that follow are part of it
				cont = c >= 0xF0 && c <= 0xF4 ? 3 : c >= 0xE0 && c <= 0xEF ? 2 : c >= 0xC2 && c <= 0xDF ? 1 : 0;
			}
			if (blank) {
				brk_col = col;
				brk_next = pos + 1;
			}
			row[col++] = code;
		}
		pos++;
	}
	return pos;		// the file's end (r->size, also after a read error)
}

// "nnnnnn" left-justified in `width` cells, in inverse
static void put_number(uint8_t *at, unsigned width, uint32_t n)
{
	char digits[10];
	unsigned len = 0;
	do
		digits[len++] = (char)('0' + n % 10);
	while ((n /= 10) != 0);
	for (unsigned i = 0; i < width; i++)
		at[i] = (i < len ? screen_code((uint8_t)digits[len - 1 - i]) : 0) | 0x80;
}

static void put_text(uint8_t *at, const char *s)
{
	while (*s)
		*at++ = screen_code((uint8_t)*s++) | 0x80;
}

// the reader can't go further down: the next line's start couldn't be kept
static bool rdr_at_max(const rdr_t *r)
{
	return (r->top + 1) % RDR_INDEX_STEP == 0 && (r->top + 1) / RDR_INDEX_STEP >= r->index_max;
}

void rdr_status(const rdr_t *r, uint8_t status[RDR_COLS])
{
	// " name............. Lnnnnnn nnn% Esc=Back"
	memset(status, 0x80, RDR_COLS);
	memcpy(status + 1, r->name, RDR_NAME);
	put_text(status + 19, "L");
	put_number(status + 20, 6, r->top + 1);
	uint32_t end = r->row_off[r->rows];
	uint32_t percent = r->size ? (uint32_t)((uint64_t)end * 100 / r->size) : 100;
	if (r->failed)
		put_text(status + 27, "ERR");
	else if (rdr_at_max(r) && end < r->size)
		put_text(status + 27, "MAX");
	else {
		// right-justified, "%" after it
		char text[5] = { ' ', ' ', (char)('0' + percent % 10), '%', 0 };
		if (percent >= 10)
			text[1] = (char)('0' + percent / 10 % 10);
		if (percent >= 100)
			text[0] = '1';
		put_text(status + 27, text);
	}
	put_text(status + 32, "Esc=Back");
}

void rdr_draw(rdr_t *r, uint8_t *page)
{
	memset(page, 0, RDR_TEXT_ROWS * RDR_COLS);
	for (uint32_t i = 0; i < r->rows; i++)
		rdr_line(r, r->row_off[i], page + i * RDR_COLS);
	rdr_status(r, page + RDR_TEXT_ROWS * RDR_COLS);
}

bool rdr_move(rdr_t *r, int dir, uint8_t row[RDR_COLS], uint8_t status[RDR_COLS])
{
	if (dir > 0) {
		// the line after the last row's, if there is one
		uint32_t off = r->row_off[r->rows];
		if (r->rows < RDR_TEXT_ROWS || off >= r->size || rdr_at_max(r))
			return false;
		uint32_t next = rdr_line(r, off, row);
		if (off >= r->size)		// (a read error just now: no such line)
			return false;
		memmove(&r->row_off[0], &r->row_off[1], RDR_TEXT_ROWS * sizeof(r->row_off[0]));
		r->row_off[RDR_TEXT_ROWS] = next;
		r->top++;
		// every RDR_INDEX_STEP-th line's start is kept, for the way back
		if (r->top % RDR_INDEX_STEP == 0 && r->top / RDR_INDEX_STEP == r->index_n)
			r->index[r->index_n++] = r->row_off[0];
	}
	else {
		if (r->top == 0)
			return false;
		// the line before the first row's: forward from the kept start before it
		uint32_t want = r->top - 1;
		uint32_t off = r->index[want / RDR_INDEX_STEP];
		for (uint32_t n = want % RDR_INDEX_STEP; n; n--)
			off = rdr_line(r, off, row);
		rdr_line(r, off, row);
		if (r->failed && off >= r->size)
			return false;
		memmove(&r->row_off[1], &r->row_off[0], RDR_TEXT_ROWS * sizeof(r->row_off[0]));
		r->row_off[0] = off;
		r->top--;
	}
	rdr_status(r, status);
	return true;
}

uint32_t rdr_jump(rdr_t *r, int lines)
{
	uint8_t row[RDR_COLS], status[RDR_COLS];
	int dir = lines < 0 ? -1 : 1;
	uint32_t n = 0;
	for (uint32_t todo = (uint32_t)(lines < 0 ? -lines : lines); todo && rdr_move(r, dir, row, status); todo--)
		n++;
	return n;
}

void rdr_scroll(uint8_t *page, int dir, const uint8_t row[RDR_COLS], const uint8_t status[RDR_COLS])
{
	if (dir > 0) {
		memmove(page, page + RDR_COLS, (RDR_TEXT_ROWS - 1) * RDR_COLS);
		memcpy(page + (RDR_TEXT_ROWS - 1) * RDR_COLS, row, RDR_COLS);
	}
	else {
		memmove(page + RDR_COLS, page, (RDR_TEXT_ROWS - 1) * RDR_COLS);
		memcpy(page, row, RDR_COLS);
	}
	memcpy(page + RDR_TEXT_ROWS * RDR_COLS, status, RDR_COLS);
}
