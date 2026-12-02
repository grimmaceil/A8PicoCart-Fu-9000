/*
 * Host unit tests for reader.c, the text reader's rows: ASCII and ATASCII
 * to screen codes, the four kinds of line end, tabs, the wrap at 40 columns,
 * the status row, moving down and up through long files a line at a time
 * (against a reference that wraps the whole file in one go, written
 * separately from reader.c), the ends of the file, the index's limit, read
 * errors, and that the file is read a little at a time.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reader.h"

static int fails = 0, cases = 0;
#define CHECK(cond, ...) do { if (!(cond)) { if (++fails <= 40) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

// ---- the file: memory, with a count of what was read ----
typedef struct {
	const uint8_t *data;
	uint32_t size;
	uint32_t fail_from;		// reads that reach this offset fail (0: none do)
	uint32_t calls, bytes, max_n;
} mem_t;

static int mem_read(void *ctx, uint32_t off, uint8_t *buf, uint32_t n)
{
	mem_t *m = ctx;
	m->calls++;
	if (n > m->max_n)
		m->max_n = n;
	if (m->fail_from && off + n > m->fail_from)
		return -1;
	if (off >= m->size)
		return 0;
	if (n > m->size - off)
		n = m->size - off;
	memcpy(buf, m->data + off, n);
	m->bytes += n;
	return (int)n;
}

// a screen code as a character, for messages and expectations: '#' for
// RDR_BAD, '?' for other codes that aren't plain ASCII
static char shown(uint8_t code)
{
	if (code == RDR_BAD)
		return '#';
	if (code & 0x80)
		return '?';
	return code < 0x40 ? (char)(code + 0x20) : code < 0x60 ? '?' : (char)code;
}

static const char *row_text(const uint8_t *row)
{
	static char text[4][RDR_COLS + 1];
	static int which;
	char *t = text[which++ & 3];
	int len = RDR_COLS;
	while (len && row[len - 1] == 0)
		len--;
	for (int i = 0; i < len; i++)
		t[i] = shown(row[i]);
	t[len] = 0;
	return t;
}

static uint32_t index_buf[20000];
static rdr_t rd;
static mem_t mem;

static void open_mem(const void *data, uint32_t size, uint32_t index_max, const char *name)
{
	mem = (mem_t){ .data = data, .size = size };
	rdr_open(&rd, mem_read, &mem, size, index_buf, index_max, name);
}

// The file's rows must be these ('|' between rows, trailing blanks not
// given), found one after the other with rdr_line from the file's start
static void rows_are(const char *what, const char *data, size_t size, const char *want)
{
	char got[4096] = "";
	uint8_t row[RDR_COLS];
	open_mem(data, (uint32_t)size, 16, "T");
	uint32_t off = rd.index[0];
	int n = 0;
	while (off < rd.size && n < 60) {
		uint32_t next = rdr_line(&rd, off, row);
		if (n++)
			strcat(got, "|");
		strcat(got, row_text(row));
		CHECK(next > off, "%s: the line at %u doesn't end", what, (unsigned)off);
		if (next <= off)
			break;
		off = next;
	}
	CHECK(strcmp(got, want) == 0, "%s:\n   got  %s\n   want %s", what, got, want);
}
#define ROWS(what, text, want) rows_are(what, text, sizeof(text) - 1, want)

#define X40 "0123456789012345678901234567890123456789"

static void test_line_ends(void)
{
	cases++;
	ROWS("LF", "one\ntwo\nthree\n", "one|two|three");
	ROWS("no line end at the file's end", "one\ntwo", "one|two");
	ROWS("CR LF", "one\r\ntwo\r\n", "one|two");
	ROWS("CR alone", "one\rtwo\r", "one|two");
	ROWS("mixed", "a\nb\r\nc\rd\n", "a|b|c|d");
	ROWS("blank lines", "a\n\nb\r\n\r\nc\r\rd", "a||b||c||d");
	ROWS("LF CR is two line ends", "a\n\rb", "a||b");
	ROWS("CR CR LF is two", "a\r\r\nb", "a||b");
	ROWS("a line end only", "\n", "");
	ROWS("blank lines only", "\n\n\n", "||");
	ROWS("ATASCII", "one\x9Btwo\x9Bthree\x9B", "one|two|three");
	ROWS("ATASCII, blank lines, no end at the end", "a\x9B\x9B" "b", "a||b");
	// in an ASCII file $9B is no line end, and in an ATASCII file CR and LF
	// can't be (they'd make it ASCII)
	ROWS("$9B in an ASCII file", "a\x9B" "b\nc", "a#b|c");
}

static void test_characters(void)
{
	uint8_t row[RDR_COLS];
	cases++;
	// ASCII: $20-$7E as on the Atari, but for ` { } ~
	open_mem(" !\"#$%&'()*+,-./0123456789:;<=>?@\nAZ[\\]^_`az{|}~\n", 49, 16, "T");
	uint32_t second = rdr_line(&rd, 0, row);
	static const uint8_t want[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25,
		26, 27, 28, 29, 30, 31, 32 };
	CHECK(memcmp(row, want, sizeof(want)) == 0 && row[sizeof(want)] == 0, "ASCII to screen codes: %s", row_text(row));
	rdr_line(&rd, second, row);
	static const uint8_t want2[] = { 33, 58, 59, 60, 61, 62, 63, 7, 0x61, 0x7A, 59, 0x7C, 61, 13 };
	CHECK(memcmp(row, want2, sizeof(want2)) == 0 && row[sizeof(want2)] == 0, "ASCII to screen codes, from A: %s", row_text(row));
	// every other byte is the inverse dot, one cell each (but UTF-8, below)
	for (int c = 1; c < 256; c++) {
		uint8_t text[4] = { 'a', (uint8_t)c, 'b', '\n' };
		if ((c >= 0x20 && c < 0x7F) || c == '\n' || c == '\r' || c == '\t')
			continue;
		open_mem(text, 4, 16, "T");
		rdr_line(&rd, 0, row);
		CHECK(!rd.atascii && row[0] == 0x61 && row[1] == RDR_BAD && row[2] == 0x62 && row[3] == 0, "ASCII byte $%02X: %02X %02X %02X %02X",
			c, row[0], row[1], row[2], row[3]);
	}
	// a NUL too
	open_mem("a\0b\n", 4, 16, "T");
	rdr_line(&rd, 0, row);
	CHECK(row[0] == 0x61 && row[1] == RDR_BAD && row[2] == 0x62, "ASCII byte $00");
	// ATASCII: every byte but the EOL and the tab is its screen code
	for (int c = 0; c < 256; c++) {
		uint8_t text[3] = { (uint8_t)c, 'z', 0x9B };
		if (c == 0x9B || c == 0x7F || c == '\n' || c == '\r')
			continue;
		open_mem(text, 3, 16, "T");
		rdr_line(&rd, 0, row);
		int x = c & 0x7F;
		uint8_t code = (uint8_t)((x < 0x20 ? x + 0x40 : x < 0x60 ? x - 0x20 : x) | (c & 0x80));
		CHECK(rd.atascii && row[0] == code && row[1] == 0x7A && row[2] == 0, "ATASCII byte $%02X: %02X, want %02X", c, row[0], code);
	}
	// (CR and LF in an ATASCII file: only past the first block, where the
	// kind is decided; they're glyphs there, not line ends)
	static uint8_t big[1200];
	memset(big, 'x', sizeof(big));
	for (int i = 39; i < (int)sizeof(big); i += 40)
		big[i] = 0x9B;
	big[1000] = '\n';
	big[1001] = '\r';
	open_mem(big, sizeof(big), 16, "T");
	rdr_line(&rd, 1000, row);
	CHECK(rd.atascii && row[0] == 0x4A && row[1] == 0x4D && row[2] == 0x78, "LF and CR in an ATASCII file: %02X %02X %02X", row[0], row[1], row[2]);
}

static void test_kind(void)
{
	cases++;
	open_mem("plain\n", 6, 16, "T");
	CHECK(!rd.atascii, "LF only: ASCII");
	open_mem("no line end at all", 18, 16, "T");
	CHECK(!rd.atascii, "no line end: ASCII");
	open_mem("atari\x9B", 6, 16, "T");
	CHECK(rd.atascii, "$9B only: ATASCII");
	open_mem("caf\xC4\x9B\n", 6, 16, "T");
	CHECK(!rd.atascii, "$9B and LF (UTF-8 text): ASCII");
	open_mem("a\x9B\r", 3, 16, "T");
	CHECK(!rd.atascii, "$9B and CR: ASCII");
	open_mem("", 0, 16, "T");
	CHECK(!rd.atascii && rd.rows == 0, "an empty file: ASCII, no rows");
	// decided by the first block only
	static uint8_t late[2000];
	memset(late, 'a', sizeof(late));
	late[700] = 0x9B;
	open_mem(late, sizeof(late), 16, "T");
	CHECK(!rd.atascii, "a $9B after the first 512 bytes doesn't make it ATASCII");
	late[100] = 0x9B;
	late[900] = '\n';
	open_mem(late, sizeof(late), 16, "T");
	CHECK(rd.atascii, "a LF after the first 512 bytes doesn't make it ASCII");
}

static void test_utf8(void)
{
	cases++;
	ROWS("UTF-8, two bytes", "M\xC3\xBCnchen\n", "M#nchen");
	ROWS("UTF-8, three bytes", "5 \xE2\x82\xAC!\n", "5 #!");
	ROWS("UTF-8, four bytes", "a\xF0\x9F\x98\x80z\n", "a#z");
	ROWS("UTF-8, two in a row", "\xC3\xA4\xC3\xB6\n", "##");
	ROWS("a byte order mark at the start is skipped", "\xEF\xBB\xBFtext\nmore\n", "text|more");
	ROWS("... but not later", "a\n\xEF\xBB\xBF" "b\n", "a|#b");
	ROWS("Latin-1: a byte a character", "M\xFCnchen \xE4\xF6\n", "M#nchen ##");
	ROWS("stray continuation bytes: one each", "a\x80\x81z\n", "a##z");
	ROWS("a first byte without its rest", "a\xC3z\n", "a#z");
	ROWS("a first byte before a line end", "a\xE2\nb\n", "a#|b");
	ROWS("more continuation bytes than the first byte calls for", "a\xC3\xBC\xBCz\n", "a##z");
	// a character at the row's last column: its bytes stay with it
	ROWS("UTF-8 at column 40", "012345678901234567890123456789012345678\xC3\xBC" "next\n",
		"012345678901234567890123456789012345678#|next");
	ROWS("ATASCII has no UTF-8", "a\xC3\xBC\x9B", "a??");
}

static void test_tabs(void)
{
	cases++;
	ROWS("a tab", "a\tb\n", "a       b");
	ROWS("a tab at column 0", "\tb\n", "        b");
	ROWS("a tab at column 7", "1234567\tb\n", "1234567 b");
	ROWS("a tab at column 8", "12345678\tb\n", "12345678        b");
	ROWS("two tabs", "\t\tb\n", "                b");
	ROWS("a tab to the last column", "0123456789012345678901234567890123\tb\n", "0123456789012345678901234567890123|b");
	ROWS("a tab into column 40, then the line's end", "012345678901234567890123456789012\t\nb\n", "012345678901234567890123456789012|b");
	ROWS("ATASCII: $7F is the tab, $09 a glyph", "a\x7F" "b\x09" "c\x9B", "a       b?c");
	ROWS("ASCII: $7F is no tab", "a\x7F" "b\n", "a#b");
}

static void test_wrap(void)
{
	cases++;
	ROWS("40 characters, a line end", X40 "\nnext\n", X40 "|next");
	ROWS("40 characters, CR LF", X40 "\r\nnext\n", X40 "|next");
	ROWS("40 characters at the file's end", X40, X40);
	ROWS("41 characters, no blank: cut at 40", X40 "A\n", X40 "|A");
	ROWS("100 characters, no blank", X40 X40 "01234567890123456789\n", X40 "|" X40 "|01234567890123456789");
	ROWS("a blank in the row: the word moves down", "aaaaaaaaaa bbbbbbbbbb cccccccccc dddddddddd\n", "aaaaaaaaaa bbbbbbbbbb cccccccccc|dddddddddd");
	ROWS("the blank is the 41st character", X40 " next\n", X40 "|next");
	ROWS("the blank is the 40th", "012345678901234567890123456789012345678 next\n", "012345678901234567890123456789012345678|next");
	ROWS("two blanks at the wrap: one is dropped", X40 "  next\n", X40 "| next");
	ROWS("the row ends in blanks", "aaaa bbbb                                cccc\n", "aaaa bbbb|cccc");
	ROWS("a tab is a place to wrap", "0123456789012345678901234567890123\tabcdefghij\n", "0123456789012345678901234567890123|abcdefghij");
	ROWS("a word of 40 after a blank", "a " X40 "\n", "a|" X40);
	ROWS("a word of 41 after a blank", "a " X40 "B\n", "a|" X40 "|B");
	ROWS("three rows", "The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The end.\n",
		"The quick brown fox jumps over the lazy|dog. The quick brown fox jumps over the|lazy dog. The end.");
	ROWS("a line end after a full row and a blank", X40 " \nnext\n", X40 "||next");
	ROWS("ATASCII wraps the same", "aaaaaaaaaa bbbbbbbbbb cccccccccc dddddddddd\x9B", "aaaaaaaaaa bbbbbbbbbb cccccccccc|dddddddddd");
	ROWS("ATASCII: an inverse blank is no place to wrap", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\xA0" "bbbbbb\x9B",
		"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa?bb|bbbb");
}

// ---- the reference: the whole file wrapped in one go ----
// Written apart from reader.c: the file is cut into lines at their ends,
// each line into cells (a character, a blank or a tab, with the bytes it
// came from), and the cells are laid out in rows.
typedef struct { uint8_t row[RDR_COLS]; uint32_t off; } ref_row_t;
static ref_row_t *ref;
static uint32_t ref_n, ref_cap;

typedef struct { uint8_t code; char kind; uint32_t at; } cell_t;	// kind: 'c', ' ' or 't'

static uint8_t ref_code(int c, bool atascii)
{
	if (atascii) {
		static const uint8_t base[4] = { 0x40, 0x00, 0x20, 0x60 };	// $00-$1F, $20-$3F, $40-$5F, $60-$7F
		int x = c & 0x7F;
		return (uint8_t)((base[x >> 5] + (x & 0x1F)) | (c & 0x80));
	}
	switch (c) {
	case '`': return 7;
	case '{': return 59;
	case '}': return 61;
	case '~': return 13;
	}
	if (c < 32 || c > 126)
		return RDR_BAD;
	return (uint8_t)(c < 96 ? c - 32 : c);
}

static void ref_add(const uint8_t *row, uint32_t off)
{
	if (ref_n == ref_cap) {
		ref_cap = ref_cap ? ref_cap * 2 : 1024;
		ref = realloc(ref, ref_cap * sizeof(*ref));
	}
	memcpy(ref[ref_n].row, row, RDR_COLS);
	ref[ref_n++].off = off;
}

static void ref_wrap(const uint8_t *d, uint32_t size, bool atascii)
{
	static cell_t *cells;
	static uint32_t cells_cap;
	uint32_t p = 0;
	ref_n = 0;
	if (!atascii && size >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF)
		p = 3;
	while (p < size) {
		// one line: its cells, where it ends and where the next begins
		uint32_t e = p;
		while (e < size && (atascii ? d[e] != 0x9B : d[e] != '\n' && d[e] != '\r'))
			e++;
		uint32_t next = e;
		if (e < size)
			next = e + (!atascii && d[e] == '\r' && e + 1 < size && d[e + 1] == '\n' ? 2 : 1);
		if (e - p + 1 > cells_cap) {
			cells_cap = (e - p + 1) * 2;
			cells = realloc(cells, cells_cap * sizeof(*cells));
		}
		uint32_t n = 0;
		for (uint32_t i = p; i < e; ) {
			int c = d[i];
			cell_t cell = { ref_code(c, atascii), 'c', i };
			if (c == ' ')
				cell.kind = ' ';
			if (c == (atascii ? 0x7F : 0x09))
				cell.kind = 't';
			i++;
			if (!atascii && c >= 0xC2 && c <= 0xF4) {	// UTF-8: its other bytes belong to it
				int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
				while (more-- && i < e && (d[i] & 0xC0) == 0x80)
					i++;
			}
			cells[n++] = cell;
		}
		cells[n].at = e;	// (the end, for "the cell after the last")
		// lay the cells out
		uint32_t k = 0;
		for (;;) {
			uint8_t row[RDR_COLS] = {0};
			uint32_t col = 0, start = k, last_white = UINT32_MAX;
			bool wrapped = false;
			while (k < n) {
				if (col == RDR_COLS) {
					wrapped = true;
					if (cells[k].kind != 'c')
						k++;						// white space at the wrap is dropped
					else if (last_white != UINT32_MAX) {
						// back to the row's last white space: what came after it moves down
						uint32_t c2 = 0;
						for (uint32_t j = start; j < last_white; j++)
							c2 = cells[j].kind == 't' ? (c2 / 8 + 1) * 8 : c2 + 1;
						memset(row + c2, 0, RDR_COLS - c2);
						k = last_white + 1;
					}
					break;
				}
				if (cells[k].kind != 'c')
					last_white = k;
				if (cells[k].kind == 't')
					col = (col / 8 + 1) * 8;
				else
					row[col++] = cells[k].code;
				k++;
			}
			ref_add(row, start < n || start == 0 ? cells[start].at : cells[n].at);
			if (start == n)
				ref[ref_n - 1].off = n ? e : p;
			if (!wrapped)
				break;		// the line's end
			if (k == n && e == size)
				break;		// wrapped at the file's very end: no row for nothing
		}
		p = next;
	}
}

// pseudo-random, repeatable
static uint32_t seed;
static uint32_t rnd(void)
{
	seed = seed * 1664525u + 1013904223u;
	return seed >> 8;
}

// a file of about `lines` lines: words, blanks, tabs, long words, blank
// lines, odd bytes; ASCII with the three line ends mixed, or ATASCII
static uint8_t *make_file(uint32_t lines, bool atascii, int flavour, uint32_t *size)
{
	uint8_t *d = malloc(lines * 260 + 600);
	uint32_t n = 0;
	// (the first line always has its end in the first block: the file's kind)
	for (uint32_t l = 0; l < lines; l++) {
		uint32_t len = l == 0 ? 20 : rnd() % 10 == 0 ? 0 : rnd() % 4 == 0 ? rnd() % 250 : rnd() % 60;
		if (flavour == 1)
			len = 37 + rnd() % 8;		// around the row's width
		for (uint32_t i = 0; i < len; i++) {
			uint32_t r = rnd() % 100;
			uint8_t c;
			if (r < 14) c = ' ';
			else if (r < 16) c = atascii ? 0x7F : 0x09;
			else if (r < 18 && !atascii) { d[n++] = 0xC3; c = 0xA4 + rnd() % 8; i++; }
			else if (r < 19) c = (uint8_t)rnd();
			else c = (uint8_t)('a' + rnd() % 26);
			if (atascii ? (c == 0x9B || c == '\n' || c == '\r') : (c == '\n' || c == '\r'))
				c = '.';
			d[n++] = c;
		}
		if (atascii)
			d[n++] = 0x9B;
		else {
			uint32_t r = flavour == 2 ? 0 : rnd() % 3;
			if (r != 0) d[n++] = '\r';
			if (r != 2) d[n++] = '\n';
		}
	}
	if (flavour == 3 && n)
		n--;	// no line end at the end (for CR LF: a CR is left)
	*size = n;
	return d;
}

static void test_against_reference(void)
{
	uint8_t row[RDR_COLS];
	cases++;
	for (int t = 0; t < 24; t++) {
		uint32_t size;
		bool atascii = t & 1;
		seed = 1000 + t;
		uint8_t *d = make_file(40 + t * 37, atascii, (t >> 1) % 4, &size);
		ref_wrap(d, size, atascii);
		open_mem(d, size, 16, "T");
		CHECK(rd.atascii == atascii, "file %d: taken for %s", t, rd.atascii ? "ATASCII" : "ASCII");
		uint32_t off = rd.index[0], n = 0, bad = 0;
		while (off < rd.size && n < ref_n + 5) {
			uint32_t next = rdr_line(&rd, off, row);
			if (n < ref_n && (off != ref[n].off || memcmp(row, ref[n].row, RDR_COLS) != 0) && !bad++)
				CHECK(0, "file %d (%s), row %u: at %u \"%s\", want at %u \"%s\"", t, atascii ? "ATASCII" : "ASCII", (unsigned)n,
					(unsigned)off, row_text(row), (unsigned)ref[n].off, row_text(ref[n].row));
			n++;
			if (next <= off)
				break;
			off = next;
		}
		CHECK(n == ref_n && off == size, "file %d: %u rows to offset %u, want %u rows to %u", t, (unsigned)n, (unsigned)off,
			(unsigned)ref_n, (unsigned)size);
		free(d);
	}
}

// the status row's parts
static uint32_t status_line(const uint8_t *s)
{
	uint32_t n = 0;
	for (int i = 20; i < 26 && s[i] != 0x80; i++)
		n = n * 10 + (s[i] & 0x7F) - 16;
	return n;
}

static void status_text(const uint8_t *s, char out[RDR_COLS + 1])
{
	for (int i = 0; i < RDR_COLS; i++)
		out[i] = (s[i] & 0x80) ? shown(s[i] & 0x7F) : '!';	// '!': not in inverse
	out[RDR_COLS] = 0;
}

// the page must be the reference's rows from `top`, with the right status
static bool page_is(const uint8_t *page, uint32_t top, const char *what, int step)
{
	for (uint32_t i = 0; i < RDR_TEXT_ROWS; i++) {
		static const uint8_t blank[RDR_COLS];
		const uint8_t *want = top + i < ref_n ? ref[top + i].row : blank;
		if (memcmp(page + i * RDR_COLS, want, RDR_COLS) != 0) {
			CHECK(0, "%s, step %d, top %u: row %u is \"%s\", want \"%s\"", what, step, (unsigned)top, (unsigned)i,
				row_text(page + i * RDR_COLS), row_text(want));
			return false;
		}
	}
	const uint8_t *s = page + RDR_TEXT_ROWS * RDR_COLS;
	if (status_line(s) != top + 1) {
		CHECK(0, "%s, step %d: the status row says line %u, want %u", what, step, (unsigned)status_line(s), (unsigned)top + 1);
		return false;
	}
	return true;
}

static void test_moves(void)
{
	static uint8_t page[RDR_PAGE_SIZE];
	uint8_t row[RDR_COLS], status[RDR_COLS];
	cases++;
	for (int t = 0; t < 8; t++) {
		uint32_t size;
		bool atascii = t & 1;
		seed = 77 + t;
		uint8_t *d = make_file(t < 2 ? 3000 : 300 + t * 50, atascii, t % 4, &size);
		ref_wrap(d, size, atascii);
		open_mem(d, size, 20000, "LONGFILE.TXT");
		rdr_draw(&rd, page);
		uint32_t top = 0, last_top = ref_n - RDR_TEXT_ROWS;
		char what[40];
		snprintf(what, sizeof(what), "file %d", t);
		bool ok = page_is(page, 0, what, -1);
		// up from the top: nothing
		CHECK(!rdr_move(&rd, -1, row, status) && rd.top == 0, "%s: up from the top", what);
		// down to the end, a line at a time; then nothing more
		for (int step = 0; ok && top < last_top; step++) {
			if (!rdr_move(&rd, 1, row, status)) {
				CHECK(0, "%s: down refused at line %u of %u", what, (unsigned)top, (unsigned)last_top);
				ok = false;
				break;
			}
			rdr_scroll(page, 1, row, status);
			ok = page_is(page, ++top, what, step);
		}
		if (ok) {
			CHECK(!rdr_move(&rd, 1, row, status) && rd.top == last_top, "%s: down from the end", what);
			char s[RDR_COLS + 1];
			status_text(page + RDR_TEXT_ROWS * RDR_COLS, s);
			CHECK(strncmp(s + 26, " 100% Esc=Back", 14) == 0, "%s: the status row at the end: \"%s\"", what, s);
		}
		// a random walk: runs up and down, across the kept line starts
		for (int step = 0; ok && step < 6000; step++) {
			int dir = rnd() % 64 < 31 ? 1 : -1;
			int run = 1 + rnd() % (rnd() % 8 == 0 ? 200 : 6);
			for (int k = 0; ok && k < run; k++) {
				bool can = dir > 0 ? top < last_top : top > 0;
				bool did = rdr_move(&rd, dir, row, status);
				if (did != can) {
					CHECK(0, "%s, step %d: a move %s at line %u of %u was %s", what, step, dir > 0 ? "down" : "up", (unsigned)top,
						(unsigned)last_top, did ? "done" : "refused");
					ok = false;
					break;
				}
				if (!did)
					break;
				rdr_scroll(page, dir, row, status);
				top += dir;
				ok = page_is(page, top, what, step);
			}
		}
		// ... and what a fresh draw gives is what the moves left on the page
		if (ok) {
			static uint8_t fresh[RDR_PAGE_SIZE];
			rdr_draw(&rd, fresh);
			CHECK(memcmp(fresh, page, RDR_PAGE_SIZE) == 0, "%s: the page after the moves isn't what rdr_draw gives", what);
		}
		// back to the top, all the way
		while (ok && top > 0) {
			if (!rdr_move(&rd, -1, row, status)) {
				CHECK(0, "%s: up refused at line %u", what, (unsigned)top);
				break;
			}
			rdr_scroll(page, -1, row, status);
			ok = page_is(page, --top, what, 9999);
		}
		free(d);
	}
}

// several lines at once (a page is RDR_TEXT_ROWS): as far as there are
// lines, never past either end, the page then as a fresh draw gives it
static void test_jumps(void)
{
	static uint8_t page[RDR_PAGE_SIZE];
	uint8_t row[RDR_COLS], status[RDR_COLS];
	char s[RDR_COLS + 1];
	uint32_t size;
	cases++;
	seed = 4242;
	uint8_t *d = make_file(400, false, 0, &size);
	ref_wrap(d, size, false);
	open_mem(d, size, 20000, "PAGES.TXT");
	uint32_t top = 0, last_top = ref_n - RDR_TEXT_ROWS;
	CHECK(rdr_jump(&rd, -RDR_TEXT_ROWS) == 0 && rd.top == 0, "a page back from the top");
	// pages on to the end: whole pages, then what is left, then nothing
	bool ok = true;
	for (int step = 0; ok && step < 1000; step++) {
		uint32_t want = last_top - top < RDR_TEXT_ROWS ? last_top - top : RDR_TEXT_ROWS;
		uint32_t got = rdr_jump(&rd, RDR_TEXT_ROWS);
		CHECK(got == want, "a page on from line %u of %u moved %u lines, want %u", (unsigned)top, (unsigned)last_top, (unsigned)got, (unsigned)want);
		top += got;
		rdr_draw(&rd, page);
		ok = got == want && page_is(page, top, "pages on", step);
		if (!got)
			break;
	}
	status_text(page + RDR_TEXT_ROWS * RDR_COLS, s);
	CHECK(top == last_top && strncmp(s + 26, " 100% Esc=Back", 14) == 0, "pages on end at line %u of %u: \"%s\"", (unsigned)top, (unsigned)last_top, s);
	// ... and back to the top the same way
	for (int step = 0; ok && step < 1000; step++) {
		uint32_t want = top < RDR_TEXT_ROWS ? top : RDR_TEXT_ROWS;
		uint32_t got = rdr_jump(&rd, -RDR_TEXT_ROWS);
		CHECK(got == want, "a page back from line %u moved %u lines, want %u", (unsigned)top, (unsigned)got, (unsigned)want);
		top -= got;
		rdr_draw(&rd, page);
		ok = got == want && page_is(page, top, "pages back", step);
		if (!got)
			break;
	}
	CHECK(top == 0, "pages back end at line %u", (unsigned)top);
	// pages and lines mixed, at random: the page kept by rdr_scroll for the
	// lines and drawn again for the pages, as the firmware does
	rdr_draw(&rd, page);
	for (int step = 0; ok && step < 4000; step++) {
		int r = rnd() % 8;
		if (r < 2) {
			int lines = r ? RDR_TEXT_ROWS : -RDR_TEXT_ROWS;
			uint32_t room = lines > 0 ? last_top - top : top;
			uint32_t want = room < RDR_TEXT_ROWS ? room : RDR_TEXT_ROWS;
			uint32_t got = rdr_jump(&rd, lines);
			if (got != want) {
				CHECK(0, "step %d: a page %s from line %u moved %u lines, want %u", step, lines > 0 ? "on" : "back", (unsigned)top, (unsigned)got, (unsigned)want);
				break;
			}
			top = lines > 0 ? top + got : top - got;
			if (got)
				rdr_draw(&rd, page);
		}
		else {
			int dir = r & 1 ? 1 : -1;
			if (rdr_move(&rd, dir, row, status)) {
				rdr_scroll(page, dir, row, status);
				top += dir;
			}
		}
		ok = page_is(page, top, "pages and lines", step);
	}
	free(d);
	// a file shorter than a page: no page to go to
	open_mem("a\nb\nc\n", 6, 16, "S.TXT");
	CHECK(rdr_jump(&rd, RDR_TEXT_ROWS) == 0 && rdr_jump(&rd, -RDR_TEXT_ROWS) == 0 && rd.top == 0, "pages in a file of three lines");
}

static void test_short_files(void)
{
	static uint8_t page[RDR_PAGE_SIZE];
	uint8_t row[RDR_COLS], status[RDR_COLS];
	char s[RDR_COLS + 1], text[2000];
	cases++;
	// empty: a blank page, line 1, 100%
	open_mem("", 0, 16, "EMPTY.TXT");
	memset(page, 0x55, sizeof(page));
	rdr_draw(&rd, page);
	bool blank = true;
	for (int i = 0; i < RDR_TEXT_ROWS * RDR_COLS; i++)
		blank = blank && page[i] == 0;
	status_text(page + RDR_TEXT_ROWS * RDR_COLS, s);
	CHECK(blank && strcmp(s, " EMPTY.TXT         L1      100% Esc=Back") == 0, "an empty file: \"%s\"", s);
	CHECK(!rdr_move(&rd, 1, row, status) && !rdr_move(&rd, -1, row, status), "an empty file moves");
	// 1, 22, 23 lines: no moves; 24: one down, one up
	for (int lines = 1; lines <= 25; lines += lines == 1 ? 21 : 1) {
		int len = 0;
		for (int i = 0; i < lines; i++)
			len += sprintf(text + len, "line %d\n", i + 1);
		open_mem(text, (uint32_t)len, 16, "S.TXT");
		ref_wrap((const uint8_t *)text, (uint32_t)len, false);
		rdr_draw(&rd, page);
		page_is(page, 0, "a short file", lines);
		int downs = 0;
		while (rdr_move(&rd, 1, row, status)) {
			rdr_scroll(page, 1, row, status);
			downs++;
			page_is(page, (uint32_t)downs, "a short file", lines);
		}
		CHECK(downs == (lines > RDR_TEXT_ROWS ? lines - RDR_TEXT_ROWS : 0), "%d lines: %d moves down", lines, downs);
		int ups = 0;
		while (rdr_move(&rd, -1, row, status)) {
			rdr_scroll(page, -1, row, status);
			ups++;
		}
		CHECK(ups == downs, "%d lines: %d moves up after %d down", lines, ups, downs);
		page_is(page, 0, "a short file, back at the top", lines);
	}
}

static void test_status(void)
{
	static uint8_t page[RDR_PAGE_SIZE];
	uint8_t row[RDR_COLS], status[RDR_COLS];
	char s[RDR_COLS + 1], text[4000];
	cases++;
	// 100 lines of 9 bytes: 900 bytes; the page's 23 rows end at byte 207: 23%
	int len = 0;
	for (int i = 0; i < 100; i++)
		len += sprintf(text + len, "line %03d\n", i + 1);
	open_mem(text, (uint32_t)len, 16, "TEXTFILE0001.TXT");
	rdr_draw(&rd, page);
	status_text(page + RDR_TEXT_ROWS * RDR_COLS, s);
	CHECK(strcmp(s, " TEXTFILE0001.TXT  L1       23% Esc=Back") == 0, "the status row at the top: \"%s\"", s);
	for (int i = 0; i < 9; i++)
		rdr_move(&rd, 1, row, status);
	status_text(status, s);
	CHECK(strcmp(s, " TEXTFILE0001.TXT  L10      32% Esc=Back") == 0, "the status row at line 10: \"%s\"", s);
	while (rdr_move(&rd, 1, row, status))
		;
	status_text(status, s);
	CHECK(strcmp(s, " TEXTFILE0001.TXT  L78     100% Esc=Back") == 0, "the status row at the end: \"%s\"", s);
	// a long name is cut, an odd character in it is a '?', a short one filled
	open_mem("x\n", 2, 16, "A very long file name.txt");
	rdr_status(&rd, status);
	status_text(status, s);
	CHECK(strcmp(s, " A very long file  L1      100% Esc=Back") == 0, "a long name: \"%s\"", s);
	open_mem("x\n", 2, 16, "caf\xE9.txt");
	rdr_status(&rd, status);
	status_text(status, s);
	CHECK(strncmp(s, " caf?.txt          L1 ", 21) == 0, "an odd name: \"%s\"", s);
	// under 10%: 5000 one-byte lines... 23 of 10000 bytes is 0%
	static char many[10000];
	for (int i = 0; i < 5000; i++) {
		many[2 * i] = 'x';
		many[2 * i + 1] = '\n';
	}
	open_mem(many, sizeof(many), 20000, "M.TXT");
	rdr_status(&rd, status);
	status_text(status, s);
	CHECK(strcmp(s, " M.TXT             L1        0% Esc=Back") == 0, "0%%: \"%s\"", s);
	for (int i = 0; i < 1234; i++)
		rdr_move(&rd, 1, row, status);
	status_text(status, s);
	CHECK(strcmp(s, " M.TXT             L1235    25% Esc=Back") == 0, "line 1235: \"%s\"", s);
}

// the index's limit: with room for 3 kept line starts (lines 0, 32, 64)
// the first row can be line 95 at most, the status row says MAX there, and
// every line on the way back up is found
static void test_index_limit(void)
{
	static uint8_t page[RDR_PAGE_SIZE];
	uint8_t row[RDR_COLS], status[RDR_COLS];
	char s[RDR_COLS + 1];
	static char text[4000];
	cases++;
	int len = 0;
	for (int i = 0; i < 300; i++)
		len += sprintf(text + len, "line %03d\n", i + 1);
	ref_wrap((const uint8_t *)text, (uint32_t)len, false);
	memset(index_buf, 0xEE, 16 * sizeof(index_buf[0]));
	open_mem(text, (uint32_t)len, 3, "L.TXT");
	rdr_draw(&rd, page);
	uint32_t top = 0;
	while (rdr_move(&rd, 1, row, status)) {
		rdr_scroll(page, 1, row, status);
		top++;
	}
	status_text(status, s);
	CHECK(top == 3 * RDR_INDEX_STEP - 1, "with 3 kept line starts the first row gets to line %u, want %u", (unsigned)top, 3 * RDR_INDEX_STEP - 1);
	CHECK(strncmp(s + 19, "L96     MAX  Esc=Back", 21) == 0, "the status row there: \"%s\"", s);
	CHECK(index_buf[3] == 0xEEEEEEEEu && rd.index_n == 3, "the index: %u entries kept, the next one %08X", (unsigned)rd.index_n, (unsigned)index_buf[3]);
	page_is(page, top, "at the index's limit", 0);
	while (rdr_move(&rd, -1, row, status)) {
		rdr_scroll(page, -1, row, status);
		if (!page_is(page, --top, "back up from the index's limit", 0))
			break;
	}
	CHECK(top == 0, "back up to line %u", (unsigned)top);
	// with the file's end inside the index's reach there's no MAX
	open_mem(text, 9 * (3 * RDR_INDEX_STEP - 1 + RDR_TEXT_ROWS), 3, "L.TXT");
	while (rdr_move(&rd, 1, row, status))
		;
	status_text(status, s);
	CHECK(strncmp(s + 19, "L96     100% Esc=Back", 21) == 0, "the file's end at the index's limit: \"%s\"", s);
}

// the file is read a block at a time, and little of it
static void test_streaming(void)
{
	static uint8_t page[RDR_PAGE_SIZE];
	uint8_t row[RDR_COLS], status[RDR_COLS];
	uint32_t size;
	cases++;
	seed = 5;
	uint8_t *d = make_file(40000, false, 0, &size);
	open_mem(d, size, 20000, "BIG.TXT");
	rdr_draw(&rd, page);
	CHECK(size > 1000000 && mem.bytes <= 8 * RDR_CACHE && mem.max_n <= RDR_CACHE,
		"opening a file of %u bytes read %u bytes, %u at most at a time", (unsigned)size, (unsigned)mem.bytes, (unsigned)mem.max_n);
	// 2000 lines down: about what they hold, not the file
	uint32_t before = mem.bytes;
	for (int i = 0; i < 2000; i++)
		rdr_move(&rd, 1, row, status);
	// (a word wrapped across two blocks has the first one read again)
	CHECK(mem.bytes - before <= (rd.row_off[RDR_TEXT_ROWS] * 3 / 2 + 4 * RDR_CACHE) && rd.top == 2000,
		"2000 lines down read %u bytes (the text so far: %u)", (unsigned)(mem.bytes - before), (unsigned)rd.row_off[RDR_TEXT_ROWS]);
	// one line up: from the kept line start before it, a few blocks at most
	uint32_t worst = 0;
	for (int i = 0; i < 100; i++) {
		before = mem.bytes;
		rdr_move(&rd, -1, row, status);
		if (mem.bytes - before > worst)
			worst = mem.bytes - before;
	}
	CHECK(worst <= 40 * RDR_CACHE, "a line up read %u bytes at worst", (unsigned)worst);
	// a file without a single line end: rows of 40, and the same going back
	static uint8_t one[100000];
	for (uint32_t i = 0; i < sizeof(one); i++)
		one[i] = (uint8_t)('a' + i % 23);
	ref_wrap(one, sizeof(one), false);
	open_mem(one, sizeof(one), 20000, "ONE.TXT");
	rdr_draw(&rd, page);
	CHECK(ref_n == 2500 && mem.bytes <= 4 * RDR_CACHE, "a file of one line: %u rows, opening read %u bytes", (unsigned)ref_n, (unsigned)mem.bytes);
	uint32_t top = 0;
	bool ok = true;
	for (int i = 0; ok && i < 500; i++) {
		rdr_move(&rd, 1, row, status);
		rdr_scroll(page, 1, row, status);
		ok = page_is(page, ++top, "a file of one line, down", i);
	}
	for (int i = 0; ok && i < 500; i++) {
		rdr_move(&rd, -1, row, status);
		rdr_scroll(page, -1, row, status);
		ok = page_is(page, --top, "a file of one line, up", i);
	}
	free(d);
}

// a read error: the text ends there, the status row says ERR, nothing loops
static void test_errors(void)
{
	static uint8_t page[RDR_PAGE_SIZE];
	uint8_t row[RDR_COLS], status[RDR_COLS];
	char s[RDR_COLS + 1];
	static char text[10100];
	cases++;
	int len = 0;
	for (int i = 0; i < 1000; i++)
		len += sprintf(text + len, "line %03d\n", i + 1);
	// the first block can't be read
	mem = (mem_t){ .data = (const uint8_t *)text, .size = (uint32_t)len, .fail_from = 1 };
	rdr_open(&rd, mem_read, &mem, (uint32_t)len, index_buf, 16, "E.TXT");
	rdr_draw(&rd, page);
	status_text(page + RDR_TEXT_ROWS * RDR_COLS, s);
	CHECK(rd.failed && rd.rows == 0 && strncmp(s + 19, "L1      ERR  Esc=Back", 21) == 0, "the first read fails: %u rows, \"%s\"", (unsigned)rd.rows, s);
	CHECK(!rdr_move(&rd, 1, row, status) && !rdr_move(&rd, -1, row, status), "... and it moves");
	// the third block can't: the text ends at byte 1024, mid-line
	mem = (mem_t){ .data = (const uint8_t *)text, .size = (uint32_t)len, .fail_from = 1025 };
	rdr_open(&rd, mem_read, &mem, (uint32_t)len, index_buf, 16, "E.TXT");
	rdr_draw(&rd, page);
	int downs = 0;
	while (rdr_move(&rd, 1, row, status) && downs < 2000) {
		rdr_scroll(page, 1, row, status);
		downs++;
	}
	status_text(status, s);
	// 1024 bytes are 113 whole lines and 7 bytes of the 114th
	CHECK(rd.failed && downs == 114 - RDR_TEXT_ROWS, "a read error at byte 1024: %d moves down, want %d", downs, 114 - RDR_TEXT_ROWS);
	CHECK(strncmp(s + 19, "L92     ERR  Esc=Back", 21) == 0, "the status row after it: \"%s\"", s);
	CHECK(strncmp(row_text(page + 22 * RDR_COLS), "line 11", 7) == 0 && strncmp(row_text(page + 21 * RDR_COLS), "line 113", 8) == 0,
		"the last rows: \"%s\", \"%s\"", row_text(page + 21 * RDR_COLS), row_text(page + 22 * RDR_COLS));
	int ups = 0;
	while (rdr_move(&rd, -1, row, status) && ups < 2000)
		ups++;
	CHECK(ups == downs, "... and back up: %d moves", ups);
	// a file that is shorter than its size says (the read comes back short)
	mem = (mem_t){ .data = (const uint8_t *)text, .size = 600 };
	rdr_open(&rd, mem_read, &mem, 5000, index_buf, 16, "E.TXT");
	downs = 0;
	while (rdr_move(&rd, 1, row, status) && downs < 2000)
		downs++;
	CHECK(rd.failed && rd.size == 600 && downs == 67 - RDR_TEXT_ROWS, "a short file: size %u, %d moves down", (unsigned)rd.size, downs);
}

// test_reader --page FILE NAME OUT: the page the reader opens FILE with
// (RDR_PAGE_SIZE bytes of screen codes; NAME for the status row), for the
// bus simulation to compare with what the firmware draws from the same
// file on its flash file system (tests/sim: readertest)
static int write_page(const char *file, const char *name, const char *out)
{
	static uint8_t data[65536], page[RDR_PAGE_SIZE];
	FILE *f = fopen(file, "rb");
	if (!f) {
		perror(file);
		return 1;
	}
	uint32_t size = (uint32_t)fread(data, 1, sizeof(data), f);
	fclose(f);
	open_mem(data, size, 16, name);
	rdr_draw(&rd, page);
	f = fopen(out, "wb");
	if (!f || fwrite(page, 1, sizeof(page), f) != sizeof(page)) {
		perror(out);
		return 1;
	}
	fclose(f);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 5 && strcmp(argv[1], "--page") == 0)
		return write_page(argv[2], argv[3], argv[4]);
	test_line_ends();
	test_characters();
	test_kind();
	test_utf8();
	test_tabs();
	test_wrap();
	test_against_reference();
	test_moves();
	test_jumps();
	test_short_files();
	test_status();
	test_index_limit();
	test_streaming();
	test_errors();
	printf("test_reader: %s (%d cases, %d failure%s)\n", fails ? "FAIL" : "PASS", cases, fails, fails == 1 ? "" : "s");
	return fails ? 1 : 0;
}
