// Host tests for bigcart.h: the cartridges served from flash by the one
// engine (bc800.S's lookup), on both machines. The cart types, the
// preflight's sums, and each type's description against a model of the
// cartridge written here from the rules of upstream's loops, through the
// views and the switch table bc8_build makes: every state's bytes, with and
// without a header, with and without bank 3's RAM, with the $9FFC patch (a
// 400/800) and without it (an XL/XE). Changing a rule in the header makes
// this fail. And a file by its bytes (test_pick): the CAR header's rule, the
// guess by size, the groups (v0.3.9: an oracle by engine settings proves each
// link and that none is missing), the types a headerless file may be on each
// machine, their names; and the Atari 2600's line and list (test_vcs).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static uint8_t mem(uint32_t addr);
static void poke(uint32_t addr, uint8_t v);
#define BC8_PEEK(a)		mem(a)
#define BC8_POKE(a, v)	poke(a, v)
#include "bigcart.h"
#include "menu_names.h"	// (MENU_NAME_WIDTH: the type list's names)
#include "cvideo.h"		// (the 2600's boards, K_*)

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// a made-up 32-bit address space: flash in the uncached XIP window from
// 1 MB up (the file system), RAM (cart_ram)
#define XIP		0x13000000u
#define FS		(1024u * 1024u)
#define RAM		0x20010000u
#define FLASH_SECTORS	16384u
#define RAM_SIZE	(128u * 1024u)
static uint8_t flash[FLASH_SECTORS * 512], ram[RAM_SIZE], image[BIGCART_MAX_IMAGE + 16];
static int flash_reads;

static uint8_t mem(uint32_t addr)
{
	if (addr >= XIP + FS && addr < XIP + FS + sizeof flash) { flash_reads++; return flash[addr - XIP - FS]; }
	if (addr >= RAM && addr < RAM + RAM_SIZE) return ram[addr - RAM];
	printf("FAIL: a read at %08x, outside flash and RAM\n", (unsigned)addr);
	exit(1);
}

static void poke(uint32_t addr, uint8_t v)
{
	if (addr >= RAM && addr < RAM + RAM_SIZE) { ram[addr - RAM] = v; return; }
	printf("FAIL: a write at %08x, outside RAM\n", (unsigned)addr);
	exit(1);
}

static uint32_t rnd_state = 12345;
static uint32_t rnd(void) { rnd_state = rnd_state * 1103515245u + 12345u; return rnd_state >> 8; }

static void test_types(void)
{
	// not ours
	static const int others[] = { 0, 4, 5, 6, 7, 16, 19, 20, 47, 60, 62, 65, 74, 76, 255 };
	for (size_t i = 0; i < sizeof others / sizeof others[0]; i++)
		CHECK(bigcart_find(others[i]) == NULL, "type %d is not a type we serve", others[i]);
	const bigcart_type_t *t = bigcart_find(42);
	CHECK(t && t->start_bank == 0x7F && t->bank_mask == 0x7F && t->bank_size == 8192 && t->size == 1048576, "type 42: Atarimax 1 MB old, 128 banks of 8K, starts in $7F");
	t = bigcart_find(75);
	CHECK(t && t->start_bank == 0 && t->bank_mask == 0x7F && t->bank_size == 8192 && t->size == 1048576, "type 75: Atarimax 1 MB new, starts in bank 0");
	t = bigcart_find(64);
	CHECK(t && t->start_bank == 0 && t->bank_mask == 0x7F && t->bank_size == 16384 && t->size == 2097152, "type 64: MegaCart 2 MB, 128 banks");
	// Flash MegaCart 4 MB (atari800: a write to $D500-$D51F, the byte the 16K bank, $FF the cart off; power-on 254)
	t = bigcart_find(63);
	CHECK(t && t->start_bank == 254 && t->bank_mask == 0xFF && t->bank_size == 16384 && t->size == 4194304 && t->trig == BC_T_DATA && t->amask == 0xE0 && !t->aval && bc_views(t) == 257,
		"type 63: Flash MegaCart 4 MB, 256 banks of 16K, starts in bank 254, written at $D500-$D51F");
	for (uint32_t v = 0; t && v < 256; v++)
		CHECK(bc_rule(t, v) == (int32_t)(v == 0xFF ? BC_ST_LO_OFF | BC_ST_HI_OFF : v), "type 63: the byte $%02X", (unsigned)v);
	CHECK(BIGCART_MAX_IMAGE == 4096u * 1024u && BIGCART_MAX_SECTORS == 8193 && BC8_VIEWS_MAX == 257, "4 MB at most: 8193 file sectors with a CAR's header; 256 banks and \"off\"");
	t = bigcart_find(110);
	CHECK(t && t->start_bank == 0 && t->bank_mask == 0x3F && t->bank_size == 8192 && t->size == 524288, "type 110: J(atari)Cart 512K, 64 banks of 8K from bank 0");
	// J(atari)Cart 8K to 1 MB (atari800: any access to $D5xx, the state = A0-A7: the bank its low bits, A7: off)
	for (int c = 104; c <= 111; c++) {
		t = bigcart_find(c);
		CHECK(t && t->size == 8192u << (c - 104) && t->bank_mask == (1u << (c - 104)) - 1 && t->trig == BC_T_ADDR, "type %d: J(atari)Cart, %u banks of 8K", c, 1u << (c - 104));
		for (uint32_t v = 0; t && v < 256; v++)
			CHECK(bc_rule(t, v) == (int32_t)((v & t->bank_mask) | (v & 0x80 ? BC_ST_LO_OFF | BC_ST_HI_OFF : 0)), "type %d: $D5%02X", c, (unsigned)v);
	}
	// aDawliah (atari800: every access to $D5xx: the next bank of 4 or 8)
	for (int c = 69; c <= 70; c++) {
		t = bigcart_find(c);
		CHECK(t && t->trig == BC_T_COUNT && !t->map && t->map_mask == (c == 69 ? 3 : 7) && t->bank_mask == t->map_mask && t->size == (c == 69 ? 32768u : 65536u), "type %d: aDawliah: by count, %d banks", c, c == 69 ? 4 : 8);
		for (uint32_t v = 0; t && v <= t->map_mask; v++)
			CHECK(bc_rule(t, v) == (int32_t)v, "type %d: access %u shows bank %u", c, (unsigned)v, (unsigned)v);
	}
	// XEGS 64K banks 8-15: type 13's row
	{
		const bigcart_type_t *a = bigcart_find(67), *b = bigcart_find(13);
		bigcart_type_t x;
		if (a && b) { x = *a; x.car_type = 13; x.name = b->name; }
		CHECK(a && b && !memcmp(&x, b, sizeof x), "type 67 is type 13's row (but its number and name)");
	}
	for (size_t i = 0; i < BIGCART_TYPES; i++) {
		t = &bigcart_types[i];
		CHECK(t->size <= BIGCART_MAX_IMAGE && bigcart_sectors(t, 16) <= BIGCART_MAX_SECTORS, "type %d: at most 4 MB", t->car_type);
		CHECK(bigcart_sectors(t, 16) == t->size / 512 + 1 && bigcart_sectors(t, 0) == (t->size + 511) / 512, "type %d: file sectors", t->car_type);
		for (size_t j = i + 1; j < BIGCART_TYPES; j++) CHECK(bigcart_types[j].car_type != t->car_type, "type %d is there once", t->car_type);
	}
	// an image at $8000 only: right slot 8K, low bank 8K, right slot 4K
	for (int c = 0; c < 3; c++) {
		static const int llo[] = { 21, 53, 59 };
		t = bigcart_find(llo[c]);
		CHECK(t && bc_lo(t) && t->trig == BC_T_NONE && t->size == (llo[c] == 59 ? 4096u : 8192u) && bc_views(t) * bc8_view_words(t, false) * 4 == 2 * 2 * BC8_ROW_WORDS * 4, "type %d: at $8000-$9FFF only, no switch", llo[c]);
		CHECK(t && bc8_flags(t, false, 0) == 1 && bc8_flags(t, true, 0) == 3, "type %d: RD4 high, RD5 only with bank 3's RAM", llo[c]);
		CHECK(t && bc_src(t, 0, 1, 0) == BC_SRC_NONE && bc_src(t, 0, 1, 8191) == BC_SRC_NONE, "type %d: $A000-$BFFF is not the cartridge's", llo[c]);
	}
	CHECK(strlen(BIGCART_MSG_RIGHT) <= 30, "the menu shows 30 characters of a message");
	CHECK(strlen(BIGCART_MSG_SLOT) <= 30 && strlen(BIGCART_MSG_CHECK) <= 30 && strlen(BIGCART_MSG_LAYOUT) <= 30 && strlen(BIGCART_MSG_NO_ENGINE) <= 30,
		"the menu shows 30 characters of a message");
	CHECK(BC8_XL_SAMPLE == 53 && BC8_XL_PERIOD == 140, "the XL/XE's sample point: the user's 800's place in the cycle");
}

static void test_sums(void)
{
	static uint8_t buf[70000];
	bigcart_sum_t a = { 0, 0 }, b = { 0, 0 }, c = { 0, 0 };
	for (size_t i = 0; i < sizeof buf; i++) buf[i] = (uint8_t)rnd();
	const uint8_t abc[] = { 1, 2, 3 };
	bigcart_sum_add(&c, abc, 3);
	CHECK(c.s1 == 6 && c.s2 == 1 + 3 + 6, "s1 the bytes' sum, s2 the sum of the sums");
	bigcart_sum_add(&a, buf, sizeof buf);
	for (size_t at = 0; at < sizeof buf; ) { uint32_t n = rnd() % 700; if (n > sizeof buf - at) n = (uint32_t)(sizeof buf - at); bigcart_sum_add(&b, buf + at, n); at += n; }
	CHECK(a.s1 == b.s1 && a.s2 == b.s2, "in one piece or in many: the same sums");
	for (int i = 0; i < 2000; i++) {
		size_t at = rnd() % sizeof buf;
		uint8_t was = buf[at];
		buf[at] ^= (uint8_t)(1u << (rnd() & 7));
		bigcart_sum_t x = { 0, 0 };
		bigcart_sum_add(&x, buf, sizeof buf);
		CHECK(x.s1 != a.s1, "one wrong bit changes s1");
		buf[at] = was;
		size_t j = rnd() % sizeof buf;
		if (buf[j] == buf[at]) continue;
		uint8_t y = buf[j]; buf[j] = buf[at]; buf[at] = y;
		bigcart_sum_t z = { 0, 0 };
		bigcart_sum_add(&z, buf, sizeof buf);
		CHECK(z.s1 == a.s1 && z.s2 != a.s2, "two bytes that changed places change s2 only");
		y = buf[j]; buf[j] = buf[at]; buf[at] = y;
	}
}

// ---- the engine: every type, through the views ----
// The model: a cartridge of each type, from the rules of upstream's loops
// (cart_engines.h) and atari800's DOC/cart.txt, written apart from bigcart.h's
// descriptions. bank: the bank (Bounty Bob: $8000's 4K; b2: $9000's); lo, hi:
// the 8K is shown
typedef struct { int type; uint32_t size, bank, b2, cnt; bool lo, hi; } model_t;

static void model_init(model_t *m, int type, uint32_t size)
{
	*m = (model_t){ .type = type, .size = size, .hi = true };
	m->lo = type == 2 || (type >= 12 && type <= 14) || (type >= 23 && type <= 38 && type != 22) || type == 18 || type == 40 || type == 64 || type == 61 || type == 67 || type == 63;
	if (type == 42) m->bank = 127;
	if (type == 63) m->bank = 254;
	if (type == 15 || type == 44) m->bank = 1;
	if (type == 21 || type == 53 || type == 59) { m->lo = true; m->hi = false; }	// right slot 8K, low bank 8K, right slot 4K: $8000-$9FFF only
}

// an access to $D5xx (a: A0-A7)
static void model_cctl(model_t *m, uint32_t a, bool w, uint32_t d)
{
	uint32_t xegs[] = { 3, 7, 15, 31, 63, 127 };
	switch (m->type) {
	case 8: case 22: if (!(a & 0xF0)) { m->bank = a & (m->type == 8 ? 7 : 3); m->hi = !(a & 8); } break;
	case 9: case 10: case 11:
		if ((a & 0xF0) == (m->type == 9 ? 0x70u : m->type == 10 ? 0xD0u : 0xE0u)) { m->bank = ~a & 7; m->hi = !(a & 8); }
		break;
	case 43: if ((a & 0xE0) == 0xE0) { m->bank = (~a & 7) + (a & 0x10 ? 0 : 8); m->hi = !(a & 8); } break;
	case 12: case 13: case 14: case 23: case 24: case 25: if (w) m->bank = d & xegs[m->type < 20 ? m->type - 12 : m->type - 20]; break;
	case 67: if (w) m->bank = d & 7; break;		// (as 13: the bytes its software writes, 8-15, pick the same banks)
	case 104: case 105: case 106: case 107: case 108: case 109: case 110: case 111: m->bank = a & (m->size / 8192 - 1); m->hi = !(a & 0x80); break;
	case 69: case 70: m->bank = (m->bank + 1) & (m->size / 8192 - 1); break;
	case 33: case 34: case 35: case 36: case 37: case 38: if (w) { m->bank = d & xegs[m->type - 33]; m->lo = m->hi = !(d & 0x80); } break;
	case 17: if (w) { m->bank = d & 15; m->hi = !(d & 0x80); } break;
	case 26: case 27: case 28: case 29: case 30: case 31: case 32: case 64:
		if (w) { m->bank = d & (m->size / 16384 - 1); m->lo = m->hi = !(d & 0x80); }
		break;
	case 61: m->bank = a & 127; m->lo = m->hi = !(a & 0x80); break;
	case 63: if (w && !(a & 0xE0)) { if (d == 0xFF) m->lo = m->hi = false; else { m->bank = d; m->lo = m->hi = true; } } break;
	case 39: case 46: m->hi = false; break;
	case 40: m->lo = m->hi = false; break;
	case 41: if (!(a & 0xE0)) { m->bank = a & 15; m->hi = !(a & 0x10); } break;
	case 42: case 75: m->bank = a & 127; m->hi = !(a & 0x80); break;
	case 50: case 51: m->bank = a & (m->type == 50 ? 7 : 15); m->hi = !(a & 0x10); break;
	case 52: if (++m->cnt == 5) m->cnt = 0; m->bank = m->cnt & 3; m->hi = m->cnt != 4; break;
	case 54: case 55: case 56: if (w && !(a & 0xE0)) { m->bank = d & (m->size / 16384 - 1); m->hi = !(d & 0x40); m->lo = (d & 0x20) != 0; } break;
	case 15: case 44:	// OSS type B (the 8K one: two banks)
		if ((a & 8) && !(a & 1)) m->hi = false;
		else { m->hi = true; m->bank = (!(a & 8) ? ((a & 1) ? 3 : 1) : 2) & (m->type == 44 ? 1 : 3); }
		break;
	case 3: case 45:	// OSS type A; an address that names no bank changes nothing
		if (a & 8) m->hi = false;
		else if ((a & 15) == 0) { m->hi = true; m->bank = 0; }
		else if ((a & 15) == 3 || (a & 15) == 7) { m->hi = true; m->bank = m->type == 3 ? 1 : 2; }
		else if ((a & 15) == 4) { m->hi = true; m->bank = m->type == 3 ? 2 : 1; }
		break;
	}
}

// Bounty Bob: an access at $8000-$9FFF
static void model_s4(model_t *m, uint32_t a)
{
	if (m->type == 18 && (a & 0xFFF) >= 0xFF6 && (a & 0xFFF) <= 0xFF9) { if (a & 0x1000) m->b2 = (a & 15) - 6; else m->bank = (a & 15) - 6; }
}

// the byte at a of an 8K: the image's offset; -1: $FF; -2: not the cartridge's
static int32_t model_src(const model_t *m, uint32_t half, uint32_t a)
{
	if (!(half ? m->hi : m->lo)) return -2;
	switch (m->type) {
	case 2: case 40: case 26: case 27: case 28: case 29: case 30: case 31: case 32: case 64: case 61: case 54: case 55: case 56: case 63:
		return (int32_t)(m->bank * 16384 + half * 8192 + a);
	case 12: case 13: case 14: case 23: case 24: case 25: case 33: case 34: case 35: case 36: case 37: case 38: case 67:
		return (int32_t)(half ? m->size - 8192 + a : m->bank * 8192 + a);
	case 18: return (int32_t)(half ? 0x8000 + a : a < 4096 ? m->bank * 4096 + a : 0x4000 + m->b2 * 4096 + a - 4096);
	case 15: case 44: return (int32_t)(a < 4096 ? m->bank * 4096 + a : a - 4096);
	case 3: case 45: return (int32_t)(a < 4096 ? m->bank * 4096 + a : 0x3000 + a - 4096);
	case 58: return a < 4096 ? -1 : (int32_t)(a - 4096);
	case 57: return a < 6144 ? -1 : (int32_t)(a - 6144);
	case 46: return (int32_t)(a & 4095);
	case 21: case 53: case 59: return a < 8192 - m->size ? -1 : (int32_t)(a - (8192 - m->size));	// the image at $9FFF's end, $FF before it
	default: return (int32_t)(m->bank * 8192 + a);
	}
}

#define B3_AT	(RAM + 68928u)	// bank 3's 16K in the made-up RAM: right after the cartridge engine (arena.h's AR_BANK3)
static uint32_t tab8[BC8_TAB_BYTES / 4], lut8[256];
#define sec16	((uint16_t *)(void *)&ram[BC8_SEC_AT])	// the load's sector list where the firmware has it: over the buffer (bigcart_load)

// a view's two 8Ks against the model: n = bytes compared. The bytes at every word's ends, and some between
static uint32_t view_check(const bigcart_type_t *t, const model_t *m, const uint32_t *view, uint32_t hdr, bool b3, bool patched, uint32_t *n)
{
	uint32_t bad = 0, two = bc8_two(t, b3), flags = view[BC8_ROW_FLAGS];
	for (uint32_t half = 0; half < 2; half++) {
		const uint32_t *row = view + (two ? half : 0) * BC8_ROW_WORDS;
		bool shown = model_src(m, half, 0) != -2;
		if (!half && !two) { if (shown) bad++; continue; }		// (no row for $8000-$9FFF: the type never shows it)
		if (((flags >> half) & 1) != (shown || b3)) bad++;
		if ((row[BC8_ROW_RAM] != 0) != (!shown && b3) || (row[BC8_ROW_RAM] && row[BC8_ROW_RAM] != B3_AT + half * 8192)) bad++;
		for (uint32_t a = 0; a < 8192; a += ((a + hdr) & 511) >= 500 || ((a + hdr) & 511) < 12 || (a & 2047) >= 2040 || (a & 2047) < 8 ? 1 : 29) {
			int32_t src = model_src(m, half, a);
			uint32_t at = bc8_addr(view, two, hdr, half, a);
			uint8_t want = src >= 0 ? image[hdr + (uint32_t)src] : 0xFF;
			if (patched && !half && a == 0x1FFC && src >= 0 && !want) want = 0xFF;
			(*n)++;
			if (src == -2 && b3) { if (at != B3_AT + half * 8192 + a) bad++; }	// the RAM's own byte
			else if (src == -2) { if (flags >> half & 1) bad++; (void)mem(at); }	// (not driven; but the read loop reads there)
			else if (mem(at) != want) bad++;
		}
	}
	return bad;
}

static void test_bc8(void)
{
	// (v0.3.12, the RAM design's step 2: rows of 20 words, the sector list 2 bytes a sector over the buffer)
	CHECK(BC8_TAB_AT == 16384 + 160 + 1024 && BC8_TAB_BYTES == 257 * 160 && BC8_END == BC8_PIECE_AT + 18 * 512 && BC8_END == 68928 && B3_AT == RAM + BC8_END,
		"cart_ram: the buffer, core 1's view, the switch table, 257 views of two rows, the work area, the $FF block, the pieces: 68,928 bytes, bank 3's RAM right after them");
	CHECK(BC8_SEC_AT == 0 && BIGCART_MAX_SECTORS * 2 <= BC8_LUT_AT, "the load's sector list (4 MB's 8,193 sectors) lies over the buffer and core 1's view alone");
	CHECK(sizeof BC8_MSG_RUN == 41, "the menu's line is 40 characters");
	uint32_t total = 0, pieces_max = 0;
	for (size_t ti = 0; ti < BIGCART_TYPES; ti++)
		for (uint32_t hdr = 0; hdr <= 16; hdr += 16)
			for (int mach = 0; mach < 3; mach++)		// a 400/800, one with bank 3, an XL/XE (no bank 3, no $9FFC patch)
				for (int zero = 0; zero < 2; zero++) {
					bool xl = mach == 2, b3 = mach == 1;
					const bigcart_type_t *t = &bigcart_types[ti];
					// $9FFC = 0 patched to $FF: a 400/800, and not an image for $8000 only (its 0 there is how the OS finds
					// it): what is expected; bc8_build is asked for the patch on every 400/800 and leaves these out itself
					bool pat = !xl && t->car_type != 21 && t->car_type != 53 && t->car_type != 59;
					static uint16_t where[FLASH_SECTORS];
					uint32_t n = bigcart_sectors(t, hdr), vw = bc8_view_words(t, b3), bad = 0, bytes = 0, states = 0;
					model_t m;
					for (uint32_t i = 0; i < t->size + hdr; i++) image[i] = (uint8_t)(rnd() ^ (i * 5)) | 1;
					// $9FFC at power-on: 0 or not; and the same place in other banks 0 always
					for (uint32_t o = 0x1FFC; o < t->size; o += 0x2000) image[hdr + o] = 0;
					model_init(&m, t->car_type, t->size);
					if (model_src(&m, 0, 0x1FFC) >= 0) image[hdr + (uint32_t)model_src(&m, 0, 0x1FFC)] = zero ? 0 : 0x90;
					for (uint32_t i = 0; i < FLASH_SECTORS; i++) where[i] = (uint16_t)i;
					for (uint32_t i = FLASH_SECTORS - 1; i > 0; i--) { uint32_t j = rnd() % (i + 1); uint16_t x = where[i]; where[i] = where[j]; where[j] = x; }
					memset(flash, 0xEE, sizeof flash);
					memset(ram, 0xDD, sizeof ram);
					for (uint32_t s = 0; s < n; s++) {
						uint32_t len = t->size + hdr - s * 512 < 512 ? t->size + hdr - s * 512 : 512;
						memcpy(&flash[where[s] * 512u], &image[s * 512], len);
						sec16[s] = where[s];
					}
					for (uint32_t i = 0; i < BC8_TAB_BYTES / 4; i++) tab8[i] = 0xDEAD0000u;
					bc8_build_t b = { .t = t, .hdr = hdr, .b3 = b3, .patch = !xl, .ram = B3_AT, .sec = sec16, .base = XIP + FS, .tab = tab8, .tab_at = RAM + BC8_TAB_AT, .lut = lut8,
						.fill = RAM + BC8_FILL_AT, .piece = RAM + BC8_PIECE_AT, .piece_end = RAM + BC8_END };
					bool ok = bc_views(t) * vw * 4 <= BC8_TAB_BYTES && bc8_build(&b);
					CHECK(ok, "type %d: its views and pieces fit", t->car_type);
					if (!ok) continue;
					if ((b.piece - RAM - BC8_PIECE_AT) / 512 > pieces_max) pieces_max = (b.piece - RAM - BC8_PIECE_AT) / 512;
					CHECK(hdr || b.piece == RAM + BC8_PIECE_AT + (pat && zero && bc_lo(t) && !t->start_off ? 512 : 0), "type %d: no header: no piece put together, but $9FFC's", t->car_type);
					// the engine's side: the view in sight, as bc800.S's bank side keeps it
					const uint32_t *view = tab8 + bc_view(t, bc_start(t)) * vw;
					// preloaded (after the build, over the sector list, as bigcart_load has it): core 1's own view of the power-on
					// state shows the same bytes, every ROM's from the buffer; nothing of it past BC8_LIVE_WORDS
					{
						static uint32_t live[BC8_LIVE_WORDS + 4];
						uint32_t n0 = 0, pre = 0;
						for (uint32_t i = 0; i < BC8_LIVE_WORDS + 4; i++) live[i] = 0xDEAD0001u;
						bc8_preload(&b, live, RAM);
						flash_reads = 0;
						pre = view_check(t, &m, live, hdr, b3, pat, &n0);
						CHECK(pre == 0 && flash_reads == 0, "type %d: the power-on view preloaded: the model's bytes, none from flash (%u wrong, %d from flash)", t->car_type, (unsigned)pre, flash_reads);
						for (uint32_t i = 0; i < bc8_view_words(t, b3); i++) if (i % BC8_ROW_WORDS <= 16 && !live[i / BC8_ROW_WORDS * BC8_ROW_WORDS + 17]) CHECK(live[i] == RAM || live[i] == RAM + 8192, "type %d: a preloaded row's word names the buffer", t->car_type);
						CHECK(live[BC8_LIVE_WORDS] == 0xDEAD0001u, "type %d: core 1's own view within its 40 words", t->car_type);
					}
					uint32_t cnt = 0, bbst = 0;
					bad += view_check(t, &m, view, hdr, b3, pat, &bytes);
					// Flash MegaCart 4 MB starts in bank 254: the $9FFC patch is that view's, and no other bank's
					if (t->car_type == 63) for (uint32_t v = 0; v < 256; v++)
						CHECK(mem(bc8_addr(tab8 + v * vw, 1, hdr, 0, 0x1FFC)) == (v == 254 && zero && !xl ? 0xFF : image[hdr + v * 16384 + 0x1FFC]), "type 63: bank %u's $9FFC", (unsigned)v);
					if (!pat && !xl) CHECK(mem(bc8_addr(view, 1, hdr, 0, 0x1FFC)) == (zero ? 0 : 0x90), "type %d: $9FFC is the image's own byte: no patch", t->car_type);
					if (t->car_type == 59) CHECK(mem(bc8_addr(view, 1, hdr, 0, 0)) == 0xFF && mem(bc8_addr(view, 1, hdr, 0, 4095)) == 0xFF && mem(bc8_addr(view, 1, hdr, 0, 4096)) == image[hdr], "type 59: $FF at $8000-$8FFF, the image at $9000");
					for (int step = 0; step < 400; step++) {
						uint32_t a = rnd() & 0xFF, d = rnd() & 0xFF, e = 0, r = rnd();
						bool w = rnd() & 1;
						// (now and then what the type's own software does: its bank numbers and its off bit)
						if (r % 3 == 0) { a &= t->bank_mask | t->off_hi | t->off_lo | t->aval | 0x0F; d &= t->bank_mask | t->off_hi | t->off_lo; a = (a & ~t->amask) | t->aval; }
						if (t->trig == BC_T_S4) {
							uint32_t ad = r % 4 ? 0x0FF4 + (rnd() % 8) + (rnd() & 0x1000) : rnd() & 0x1FFF;
							model_s4(&m, ad);
							if ((ad & 0xFFF) - 0xFF6 < 4) { bbst = ad & 0x1000 ? (bbst & 3) | ((ad & 0xFFF) - 0xFF6) << 2 : (bbst & 12) | ((ad & 0xFFF) - 0xFF6); e = bc8_view_at(t, b3, RAM + BC8_TAB_AT, bbst); }	// (its 16 states' views: core 1's table, bigcart_park)
						}
						else {
							model_cctl(&m, a, w, d);
							if (t->trig == BC_T_DATA) { if (w && (a & t->amask) == t->aval) e = lut8[d]; }
							else if (t->trig == BC_T_COUNT) { if (++cnt > t->map_mask) cnt = 0; e = lut8[cnt]; }
							else e = lut8[a];
						}
						if (e) { view = tab8 + (e - RAM - BC8_TAB_AT) / 4; states++; }
						CHECK((size_t)(view - tab8) % vw == 0 && (size_t)(view - tab8) / vw < bc_views(t), "type %d: the switch table names a view", t->car_type);
						// (the patch is the power-on view's: bank 0's $9FFC wherever that view is shown)
						bad += view_check(t, &m, view, hdr, b3, pat && (t->layout == BC_LBB ? (size_t)(view - tab8) / vw < 4 : view == tab8 + bc_view(t, bc_start(t)) * vw), &bytes);
					}
					CHECK(bad == 0, "type %d, header %u, bank 3 %d, XL/XE %d: every view's bytes are the model's (%u wrong of %u, %u switches)", t->car_type, (unsigned)hdr, b3, xl, (unsigned)bad, (unsigned)bytes, (unsigned)states);
					CHECK(t->trig == BC_T_NONE || states > 20, "type %d: its switches were tried (%u)", t->car_type, (unsigned)states);
					total += bytes;
				}
	printf("  the views (a 400/800's, with and without bank 3; an XL/XE's): %u types, %u bytes compared with the model; %u pieces at most\n", (unsigned)BIGCART_TYPES, (unsigned)total, (unsigned)pieces_max);
	CHECK(pieces_max <= BC8_PIECES && pieces_max == 16, "Bounty Bob's 15 pieces (two 4K banks that meet in a file sector; the image's fourth and fifth follow each other) and $9FFC's fit");
	// a control: a description with one rule changed must fail the same check
	{
		bigcart_type_t wrong = *bigcart_find(8);
		model_t m;
		uint32_t bytes = 0, bad = 0;
		wrong.inv = 1;		// (Williams with a bank bit inverted)
		for (uint32_t i = 0; i < wrong.size + 16; i++) image[i] = (uint8_t)(rnd() ^ (i * 5)) | 1;
		for (uint32_t s = 0; s < bigcart_sectors(&wrong, 16); s++) { memcpy(&flash[s * 512u], &image[s * 512], 512); sec16[s] = (uint16_t)s; }
		bc8_build_t b = { .t = &wrong, .hdr = 16, .ram = B3_AT, .sec = sec16, .base = XIP + FS, .tab = tab8, .tab_at = RAM + BC8_TAB_AT, .lut = lut8,
			.fill = RAM + BC8_FILL_AT, .piece = RAM + BC8_PIECE_AT, .piece_end = RAM + BC8_END };
		bc8_build(&b);
		model_init(&m, 8, wrong.size);
		model_cctl(&m, 2, false, 0);
		bad = view_check(&wrong, &m, tab8 + (lut8[2] - RAM - BC8_TAB_AT) / 4, 16, false, false, &bytes);
		CHECK(bad > 500, "a wrong rule in a description shows (%u wrong bytes)", (unsigned)bad);
	}
}

// The oracle for the groups (v0.3.9: bigcart.h's as), by engine settings: t serves m: the same size, layout, banks,
// power-on state and fixed 4K bank; m's trigger is t's (at the same $D5xx addresses for a data write; a count
// wrapping alike), or m has none; and from every state m can be in, every trigger value 0-255 (a count's 0-map_mask)
// leaves t where it leaves m, but that t may switch off (both 8Ks, whatever bank the state keeps) on a data write with
// D7 set (MegaCart 16K's and Switchable XEGS's switch, which Standard 16K's and XEGS's software never writes)
static uint32_t next(const bigcart_type_t *t, uint32_t s, uint32_t v)
{
	int32_t r = t->trig == BC_T_NONE ? -1 : bc_rule(t, v);
	return r < 0 ? s : (uint32_t)r;
}

static int serves(const bigcart_type_t *t, const bigcart_type_t *m)
{
	if (t == m || t->size != m->size || t->layout != m->layout || t->bank_size != m->bank_size || t->bank_mask != m->bank_mask
		|| bc_start(t) != bc_start(m) || t->fixed != m->fixed || (m->trig != BC_T_NONE && (t->trig != m->trig
		|| (m->trig == BC_T_DATA && (t->amask != m->amask || t->aval != m->aval)) || (m->trig == BC_T_COUNT && t->map_mask != m->map_mask))))
		return 0;
	uint32_t vs = t->trig == BC_T_COUNT ? t->map_mask + 1u : 256u;
	static uint8_t reach[0x400];	// the states m can be in: power-on's and what any trigger value makes
	memset(reach, 0, sizeof reach);
	reach[bc_start(m)] = 1;
	for (uint32_t v = 0; v < vs; v++)
		reach[next(m, bc_start(m), v)] = 1;
	for (uint32_t s = 0; s < 0x400; s++)
		for (uint32_t v = 0; reach[s] && v < vs; v++)
			if (next(t, s, v) != next(m, s, v) && !(t->trig == BC_T_DATA && v & 0x80 && (~next(t, s, v) & (BC_ST_LO_OFF | BC_ST_HI_OFF)) == 0))
				return 0;
	return 1;
}

static const bigcart_type_t *group(const bigcart_type_t *t) { return t->as ? bigcart_find(t->as) : t; }

// A file by its bytes (docs/superpowers/specs/2026-12-18-cart-type-pick-design.md): the CAR header's rule, the guess
// by size, the groups, the types a headerless file of each size may be on each machine (the user picks), the names
static void test_pick(void)
{
	// ---- the header: "CART", 0, 0, 0, a type of ours, the file 16 + its size; the checksum not looked at ----
	uint8_t h[16];
	for (size_t i = 0; i < BIGCART_TYPES; i++) {
		const bigcart_type_t *t = &bigcart_types[i];
		memcpy(h, "CART\0\0\0", 7);
		h[7] = t->car_type;
		for (int k = 8; k < 16; k++) h[k] = (uint8_t)rnd();	// (any checksum: ALPHA.CAR's 0 too)
		CHECK(bigcart_header(h, 16 + t->size) == t, "type %d: a header", t->car_type);
		memset(h + 8, 0, 8);
		CHECK(bigcart_header(h, 16 + t->size) == t, "type %d: a header with checksum 0", t->car_type);
		CHECK(!bigcart_header(h, 16 + t->size - 1) && !bigcart_header(h, 16 + t->size + 1) && !bigcart_header(h, t->size), "type %d: the size off by one, or without the header's 16: none", t->car_type);
		for (int k = 0; k < 7; k++) {	// each byte of "CART" and of the three zeros wrong
			uint8_t was = h[k];
			h[k] ^= k < 4 ? 0x20 : 0x01;
			CHECK(!bigcart_header(h, 16 + t->size), "type %d: byte %d wrong: none", t->car_type, k);
			h[k] = was;
		}
	}
	{
		static const int unknown[] = { 0, 4, 5, 6, 7, 16, 19, 20, 47, 60, 62, 65, 74, 76, 112, 255 };
		memcpy(h, "CART\0\0\0", 7);
		for (size_t i = 0; i < sizeof unknown / sizeof unknown[0]; i++) {
			h[7] = (uint8_t)unknown[i];
			CHECK(!bigcart_header(h, 16 + 8192) && !bigcart_header(h, 16 + 16384), "type %d is unknown: no header", unknown[i]);
		}
	}
	// ---- the groups (v0.3.9, as): each link proved by the oracle (serves), every pair it relates grouped ----
	for (size_t i = 0; i < BIGCART_TYPES; i++) {
		const bigcart_type_t *m = &bigcart_types[i], *t = m->as ? bigcart_find(m->as) : NULL;
		if (m->as)
			CHECK(t && !t->as && serves(t, m), "type %d: its group's row %d is a row of the table, no member, and serves it", m->car_type, m->as);
		for (size_t j = 0; j < BIGCART_TYPES; j++)
			CHECK(!serves(&bigcart_types[j], m) || group(&bigcart_types[j]) == group(m), "types %d and %d: one serves the other, in one group", bigcart_types[j].car_type, m->car_type);
	}
	{	// the oracle's own controls: what the groups aren't (a switch by address, an off switch by address, another power-on bank)
		static const int no[][2] = { { 104, 1 }, { 40, 2 }, { 2, 26 }, { 75, 42 }, { 106, 22 }, { 61, 64 }, { 69, 52 }, { 52, 69 } };
		for (size_t i = 0; i < sizeof no / sizeof no[0]; i++)
			CHECK(!serves(bigcart_find(no[i][0]), bigcart_find(no[i][1])), "type %d doesn't serve type %d", no[i][0], no[i][1]);
	}
	// ---- the guess by size, a group's row: 8-128K as before, 256K and 512K XEGS, through their groups; 1 MB
	// Atarimax old (42), 2 MB 64 ----
	static const uint32_t sizes[] = { 2048, 4096, 8192, 16384, 32768, 40960, 65536, 131072, 262144, 524288, 1048576, 2097152, 4194304 };
	static const int guess[] = { 57, 58, 1, 26, 33, 18, 34, 35, 36, 37, 42, 64, 63 };
	for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		const bigcart_type_t *g = bigcart_find(bigcart_guess(sizes[i]));
		CHECK(bigcart_guess(sizes[i]) == guess[i] && g && g->size == sizes[i] && !g->as, "%u bytes: the guess is %d, a group's row of that size", (unsigned)sizes[i], guess[i]);
	}
	for (size_t i = 0; i < BIGCART_TYPES; i++)
		CHECK(bigcart_guess(bigcart_types[i].size) != 0, "type %d: its size has a guess", bigcart_types[i].car_type);
	{
		static const uint32_t none[] = { 0, 1, 16, 2047, 2049, 8191, 8193, 8208, 12288, 24576, 49152, 98304, 196608, 1048575, 8388608 };
		for (size_t i = 0; i < sizeof none / sizeof none[0]; i++)
			CHECK(!bigcart_guess(none[i]), "%u bytes: no guess", (unsigned)none[i]);
	}
	// ---- the candidates: every group of the size this machine serves (each row as its group's row, as; the refusal
	// the group's row's), the guess first (else the first allowed), the rest in the order of their first rows in the
	// table, each once; none for other sizes. Machines: a 400/800, an 800 with a cartridge in its right slot (nothing
	// that shows $8000-$9FFF), an XL/XE (not 21, 59) ----
	int most = 0, most_lines = 0, lists = 0;
	for (int mach = 0; mach < 3; mach++) {
		bool right = mach == 1, xl = mach == 2;
		for (size_t i = 0; i < BIGCART_TYPES; i++) {	// the refusals: load_file's tests, the menu's messages
			const bigcart_type_t *t = &bigcart_types[i];
			const char *want = right && bc_lo(t) ? BIGCART_MSG_SLOT : xl && (t->car_type == 21 || t->car_type == 59) ? BIGCART_MSG_RIGHT : NULL;
			const char *got = bigcart_refused(t, right, xl);
			CHECK(want ? got && !strcmp(got, want) : !got, "type %d, machine %d: refused as load_file has it", t->car_type, mach);
		}
		for (size_t si = 0; si < sizeof sizes / sizeof sizes[0] + 3; si++) {
			uint32_t size = si < sizeof sizes / sizeof sizes[0] ? sizes[si] : si == sizeof sizes / sizeof sizes[0] ? 12288 : si == sizeof sizes / sizeof sizes[0] + 1 ? 8208 : 3u << 20;
			uint8_t c[BIGCART_PICK_MAX + 8];
			memset(c, 0xEE, sizeof c);
			int n = bigcart_candidates(size, right, xl, c), want = 0, last = -1;
			const bigcart_type_t *g = bigcart_find(bigcart_guess(size));
			bool g_ok = g && !bigcart_refused(g, right, xl);
			for (size_t i = 0, f; i < BIGCART_TYPES; i++)	// the groups of that size served here: each counted at its first row
				if (bigcart_types[i].size == size) {
					for (f = 0; group(&bigcart_types[f]) != group(&bigcart_types[i]) || bigcart_types[f].size != size; f++) ;
					want += f == i && !bigcart_refused(group(&bigcart_types[i]), right, xl);
				}
			CHECK(n == want && n <= BIGCART_PICK_MAX && c[n] == 0xEE, "%u bytes, machine %d: %d candidates, as many as groups of that size served here (%d)", (unsigned)size, mach, n, want);
			CHECK(!g_ok || (n && c[0] == g->car_type), "%u bytes, machine %d: the guess first", (unsigned)size, mach);
			for (int k = 0; k < n && k < BIGCART_PICK_MAX; k++) {
				const bigcart_type_t *t = bigcart_find(c[k]);
				int at = 0;
				while (at < (int)BIGCART_TYPES && (group(&bigcart_types[at]) != t || bigcart_types[at].size != size)) at++;
				CHECK(t && !t->as && t->size == size && !bigcart_refused(t, right, xl), "%u bytes, machine %d: candidate %d (type %d) is a group's row of that size, served here", (unsigned)size, mach, k, c[k]);
				for (int j = 0; j < k; j++) CHECK(c[j] != c[k], "%u bytes, machine %d: type %d once", (unsigned)size, mach, c[k]);
				if (k || !g_ok) { CHECK(at > last, "%u bytes, machine %d: candidate %d in the table's order", (unsigned)size, mach, k); last = at; }
			}
			// the lines (v0.3.10): each choice's group, every member a line, in the table's order (ascending CAR
			// numbers in a group), the choices' order kept, nothing else
			uint8_t l[BIGCART_LINES_MAX + 8];
			memset(l, 0xEE, sizeof l);
			int k = n ? bigcart_lines(c, n, l) : 0, j = 0;
			for (int a = 0; a < n; a++) {
				int first = j, members = 0;
				for (size_t i = 0; i < BIGCART_TYPES; i++) members += group(&bigcart_types[i]) == bigcart_find(c[a]);
				for (; j < k && group(bigcart_find(l[j])) == bigcart_find(c[a]); j++)
					CHECK(j == first || l[j] > l[j - 1], "%u bytes, machine %d: line %d (type %d) after its group's line above", (unsigned)size, mach, j, l[j]);
				CHECK(j - first == members, "%u bytes, machine %d: type %d's group, %d lines, one a member", (unsigned)size, mach, c[a], members);
			}
			CHECK(j == k && k <= BIGCART_LINES_MAX && l[k] == 0xEE, "%u bytes, machine %d: %d lines, the groups' and no more", (unsigned)size, mach, k);
			if (n > most) most = n;
			if (k > most_lines) most_lines = k;
			lists += n > 1;
		}
	}
	CHECK(most == BIGCART_PICK_MAX, "the longest list (64K's) is BIGCART_PICK_MAX long (%d)", most);
	CHECK(most_lines == BIGCART_LINES_MAX && BIGCART_LINES_MAX <= 16, "the most lines (64K's) are BIGCART_LINES_MAX (%d), the menu's rows 6-21 hold them", most_lines);
	{	// every size on the three machines by hand (docs/manual/Cartridges.md has them): 0 a 400/800, 1 an 800 with a
		// right slot cartridge, 2 an XL/XE; the lines (v0.3.10) after the choices, the 400/800's (the XL/XE's the same
		// but 4K's 59; with a right slot cartridge each choice is a line of its own: no group of two is left)
		static const struct { uint32_t size; int n[3]; uint8_t c[3][BIGCART_PICK_MAX]; int nl; uint8_t l[BIGCART_LINES_MAX]; } by_hand[] = {
			{ 2048,    { 1, 1, 1 }, { { 57 }, { 57 }, { 57 } }, 1, { 57 } },
			{ 4096,    { 3, 2, 2 }, { { 58, 46, 59 }, { 58, 46 }, { 58, 46 } }, 3, { 58, 46, 59 } },					// 59 shows $9000-$9FFF; no 59 on an XL/XE
			{ 8192,    { 5, 4, 5 }, { { 1, 44, 39, 104, 53 }, { 1, 44, 39, 104 }, { 1, 44, 39, 104, 53 } }, 6, { 1, 44, 39, 104, 21, 53 } },	// 53 for 21 too: on an XL/XE as well
			{ 16384,   { 6, 4, 6 }, { { 26, 3, 45, 15, 40, 105 }, { 3, 45, 15, 105 }, { 26, 3, 45, 15, 40, 105 } }, 7, { 2, 26, 3, 45, 15, 40, 105 } },
			{ 32768,   { 6, 4, 6 }, { { 33, 22, 27, 52, 69, 106 }, { 22, 52, 69, 106 }, { 33, 22, 27, 52, 69, 106 } }, 7, { 12, 33, 22, 27, 52, 69, 106 } },
			{ 40960,   { 1, 0, 1 }, { { 18 }, { 0 }, { 18 } }, 1, { 18 } },						// (with a right slot cartridge load_file gives the guess's refusal)
			{ 65536,   { 9, 7, 9 }, { { 34, 8, 9, 10, 11, 28, 50, 70, 107 }, { 8, 9, 10, 11, 50, 70, 107 }, { 34, 8, 9, 10, 11, 28, 50, 70, 107 } }, 11, { 13, 34, 67, 8, 9, 10, 11, 28, 50, 70, 107 } },
			{ 131072,  { 8, 5, 8 }, { { 35, 43, 17, 29, 41, 51, 54, 108 }, { 43, 17, 41, 51, 108 }, { 35, 43, 17, 29, 41, 51, 54, 108 } }, 9, { 14, 35, 43, 17, 29, 41, 51, 54, 108 } },
			{ 262144,  { 4, 1, 4 }, { { 36, 30, 55, 109 }, { 109 }, { 36, 30, 55, 109 } }, 5, { 23, 36, 30, 55, 109 } },
			{ 524288,  { 4, 1, 4 }, { { 37, 31, 56, 110 }, { 110 }, { 37, 31, 56, 110 } }, 5, { 24, 37, 31, 56, 110 } },
			{ 1048576, { 4, 2, 4 }, { { 42, 38, 32, 75 }, { 42, 75 }, { 42, 38, 32, 75 } }, 6, { 42, 25, 38, 32, 75, 111 } },
			{ 2097152, { 2, 0, 2 }, { { 64, 61 }, { 0 }, { 64, 61 } }, 2, { 64, 61 } },
			{ 4194304, { 1, 0, 1 }, { { 63 }, { 0 }, { 63 } }, 1, { 63 } },
		};
		for (size_t i = 0; i < sizeof by_hand / sizeof by_hand[0]; i++)
			for (int mach = 0; mach < 3; mach++) {
				uint8_t c[BIGCART_PICK_MAX], l[BIGCART_LINES_MAX];
				int n = bigcart_candidates(by_hand[i].size, mach == 1, mach == 2, c);
				CHECK(n == by_hand[i].n[mach] && !memcmp(c, by_hand[i].c[mach], (size_t)n), "%u bytes, machine %d: the list by hand", (unsigned)by_hand[i].size, mach);
				if (mach == 0) {
					int k = bigcart_lines(c, n, l);
					CHECK(k == by_hand[i].nl && !memcmp(l, by_hand[i].l, (size_t)k), "%u bytes: the lines by hand", (unsigned)by_hand[i].size);
				}
			}
		const char *m = bigcart_refused(bigcart_find(18), true, false);
		CHECK(m && !strcmp(m, BIGCART_MSG_SLOT), "Bounty Bob with a right slot cartridge: its message");
	}
	// ---- the names (v0.3.10: every row's, a line of the list each): at most 36 characters (MENU_NAME_WIDTH: the
	// list's columns 4-39), " (N)" last, N its CAR number; each name once ----
	int named = 0;
	for (size_t i = 0; i < BIGCART_TYPES; i++) {
		const bigcart_type_t *t = &bigcart_types[i];
		char tail[8];
		size_t len = t->name ? strlen(t->name) : 0;
		snprintf(tail, sizeof tail, " (%d)", t->car_type);
		named += len > 0;
		CHECK(len > strlen(tail) && len <= MENU_NAME_WIDTH && !strcmp(t->name + len - strlen(tail), tail), "type %d: its name \"%s\": %d characters at most, \"%s\" last", t->car_type, t->name ? t->name : "", MENU_NAME_WIDTH, tail);
		for (size_t k = 0; k < len; k++) CHECK(t->name[k] >= 32 && t->name[k] < 127, "type %d: the name is plain ASCII", t->car_type);
		for (size_t j = 0; j < i; j++) CHECK(!t->name || !bigcart_types[j].name || strcmp(t->name, bigcart_types[j].name), "type %d: its name once", t->car_type);
	}
	printf("  the pick: %u types' headers, %u sizes' guesses, %d rows named, %d lists of two or more on three machines (the longest %d choices, %d lines)\n",
		(unsigned)BIGCART_TYPES, (unsigned)(sizeof sizes / sizeof sizes[0]), named, lists, most, most_lines);
}

// A dump without a header (v0.3.24): the start block the Atari's OS reads at $BFFA-$BFFF (a right slot's at $9FFA-$9FFF): where each
// type has it in the file at power-on, by hand, and which six bytes are one: 0 at $BFFC, the init address and, with $BFFD's
// D2, the run address in what the type shows
static void test_start(void)
{
	static const struct { uint32_t at; uint8_t t[33]; } by_hand[] = {
		{ 2042, { 57 } }, { 4090, { 58, 46, 59, 44, 15 } },		// (the OSS ones with their first 4K at $B000)
		{ 8186, { 1, 39, 21, 53, 8, 9, 10, 11, 17, 22, 41, 43, 50, 51, 52, 69, 70, 75, 104, 105, 106, 107, 108, 109, 110, 111 } },	// bank 0 of 8K banks
		{ 16378, { 2, 3, 45, 26, 27, 28, 29, 30, 31, 32, 40, 54, 55, 56, 61, 64 } },	// bank 0 of 16K banks; OSS's last 4K
		{ 32762, { 12, 33 } }, { 40954, { 18 } }, { 65530, { 13, 34, 67 } }, { 131066, { 14, 35 } }, { 262138, { 23, 36 } }, { 524282, { 24, 37 } },
		{ 1048570, { 25, 38, 42 } }, { 254 * 16384 + 16378, { 63 } } };		// XEGS: the last 8K; old Atarimax: bank $7F; Flash MegaCart: 254
	unsigned seen = 0;
	for (size_t i = 0; i < sizeof by_hand / sizeof by_hand[0]; i++)
		for (const uint8_t *k = by_hand[i].t; *k; k++, seen++) {
			const bigcart_type_t *t = bigcart_find(*k);
			uint32_t lo = *k == 59 || *k == 21 || *k == 53 || bc_lo(t) ? 0x8000 : 0xA000, hi = *k == 59 || *k == 21 || *k == 53 ? 0xA000 : 0xC000;
			CHECK(bigcart_start_at(t) == by_hand[i].at, "type %d: its start block at %u in the file, want %u", *k, (unsigned)bigcart_start_at(t), (unsigned)by_hand[i].at);
			for (int c = 0; c < 9; c++) {	// the run address, $BFFC, $BFFD, the init address: a start or not
				const struct { uint32_t run; uint8_t zero, opt; uint32_t init; bool ok; } b[] = {
					{ lo, 0, 4, hi - 1, true }, { hi - 1, 0, 5, lo, true }, { 0, 0, 0, lo, true }, { 0xFFFF, 0, 0x80, hi - 1, true },	// (no D2: the run address isn't used)
					{ lo, 1, 4, lo, false }, { lo - 1, 0, 4, lo, false }, { hi, 0, 4, lo, false }, { lo, 0, 4, lo - 1, false }, { lo, 0, 4, hi, false } };
				const uint8_t six[6] = { (uint8_t)b[c].run, (uint8_t)(b[c].run >> 8), b[c].zero, b[c].opt, (uint8_t)b[c].init, (uint8_t)(b[c].init >> 8) };
				CHECK(bigcart_starts(t, six) == b[c].ok, "type %d: block %d is %sa start", *k, c, b[c].ok ? "" : "not ");
			}
		}
	CHECK(seen == BIGCART_TYPES, "every type by hand (%u of %u)", seen, (unsigned)BIGCART_TYPES);
	printf("  the start blocks: %u types' places by hand\n", seen);
}

// The Atari 2600's cartridges (2026-12-23): the sizes that give the computer's list its line, and the second list by hand: each board of
// the size, the guess first, the others in the table's order; the names, each with its board's code last
static void test_vcs(void)
{
	static const struct { uint32_t size; int n; uint8_t k[VCS_LINES_MAX]; } lists[] = {
		{ 2048, 2, { K_2K, K_CV } }, { 4096, 2, { K_4K, K_CV } }, { 8192, 9, { K_F8, K_E0, K_E7, K_FC, K_FE, K_3F, K_UA, K_0840, K_0FA0 } },
		{ 10240, 1, { K_DPC } }, { 10495, 1, { K_DPC } }, { 10496, 1, { K_DPC } }, { 12288, 1, { K_FA } }, { 16384, 5, { K_F6, K_E7, K_JANE, K_FC, K_3F } },
		{ 32768, 3, { K_F4, K_FC, K_3F } }, { 65536, 4, { K_EF, K_F0, K_FC, K_3F } }, { 131072, 2, { K_FC, K_3F } }, { 262144, 2, { K_FC, K_3F } },
		{ 524288, 2, { K_FC, K_3F } }, { 6144, 2, { K_FC, K_3F } }, { 24576, 2, { K_FC, K_3F } }, { 40960, 2, { K_FC, K_3F } } };
	static const uint32_t none[] = { 0, 1, 1024, 2047, 2049, 8191, 8193, 8208, 10239, 10497, 12289, 524289, 526336, 1048576, 2097152, 4194304 };
	static const char *const code[] = { "2K", "4K", "F8", "F6", "F4", "FA", "EF", "DPC", "E0", "E7", "F0", "JANE", "FC", "FE", "CV", "3F", "UA", "0840", "0FA0" };
	int most = 0;
	for (size_t i = 0; i < sizeof none / sizeof none[0]; i++)
		CHECK(!vcs_size(none[i]), "%u bytes: no 2600 cartridge", (unsigned)none[i]);
	for (size_t i = 0; i < sizeof lists / sizeof lists[0]; i++)
		for (int g = 0; g < lists[i].n; g++) {
			uint8_t l[VCS_LINES_MAX + 1], want[VCS_LINES_MAX] = { PICK_VCS + 1 + lists[i].k[g] };
			for (int j = 0, k = 1; j < lists[i].n; j++)
				if (j != g) want[k++] = PICK_VCS + 1 + lists[i].k[j];
			l[lists[i].n] = 0xEE;
			int n = vcs_lines(lists[i].size, lists[i].k[g], l);
			CHECK(vcs_size(lists[i].size) && n == lists[i].n && !memcmp(l, want, (size_t)n) && l[n] == 0xEE, "%u bytes, the guess %s: the list by hand (%d lines)", (unsigned)lists[i].size, code[lists[i].k[g]], n);
			if (n > most) most = n;
		}
	CHECK(most == VCS_LINES_MAX && most <= 16 && BIGCART_LINES_MAX + 1 <= 16, "the most lines (8K's) are VCS_LINES_MAX (%d), and rows 6-21 hold every list", most);
	CHECK(VCS_TYPES == K_0FA0 + 2 && sizeof code / sizeof code[0] == K_0FA0 + 1 && PICK_VCS + VCS_TYPES <= 256, "a line a board, after the machine's own, in a byte");
	CHECK(!strcmp(vcs_types[0].name, "Atari 2600"), "the computer's list says Atari 2600");
	for (size_t i = 0; i < BIGCART_TYPES; i++)
		CHECK(bigcart_types[i].car_type < PICK_VCS, "type %d: below the 2600's numbers", bigcart_types[i].car_type);
	for (int k = 0; k <= K_0FA0; k++) {
		const char *name = vcs_types[1 + k].name;
		char tail[8];
		snprintf(tail, sizeof tail, " (%s)", code[k]);
		CHECK(strlen(name) > strlen(tail) && strlen(name) <= MENU_NAME_WIDTH && !strcmp(name + strlen(name) - strlen(tail), tail), "board %s: its name \"%s\"", code[k], name);
		for (int j = 0; j < k; j++) CHECK(strcmp(name, vcs_types[1 + j].name), "board %s: its name once", code[k]);
	}
	printf("  the 2600's: %u sizes' lists by hand, the longest %d lines\n", (unsigned)(sizeof lists / sizeof lists[0]), most);
}

int main(void)
{
	test_types();
	test_sums();
	test_bc8();
	test_pick();	// (after the views: their random images as before)
	test_start();
	test_vcs();
	if (fails) { printf("test_bigcart: %d of %d checks FAILED\n", fails, checks); return 1; }
	printf("test_bigcart: PASS (%d checks)\n", checks);
	return 0;
}
