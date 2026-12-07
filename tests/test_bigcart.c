// Host tests for bigcart.h: carts over 128K, phase 1 (XL/XE). The cart
// types, the bank arithmetic, what an access to $D5xx does, the table with
// one entry per 512-byte file sector (every byte of a made-up image found
// through it, the file's sectors scattered over a made-up flash, the hot
// ones in RAM), which sectors are hot, the preflight's sums, the counters'
// line; and the 400/800's engine (bc800.S's lookup), which serves every
// type: each type's description against a model of the cartridge written
// here from the rules of upstream's loops, through the views and the switch
// table bc8_build makes: every state's bytes, with and without a header,
// with and without bank 3's RAM, the $9FFC patch. Changing a rule in the
// header makes this fail.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static uint8_t mem(uint32_t addr);
static void poke(uint32_t addr, uint8_t v);
#define BC8_PEEK(a)		mem(a)
#define BC8_POKE(a, v)	poke(a, v)
#include "bigcart.h"
#define XL_TYPE(t)	((t)->family != BIGCART_NONE)	// the XL/XE's engines: the types over 128K

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// a made-up 32-bit address space: flash in the uncached XIP window from
// 1 MB up (the file system), RAM (cart_ram)
#define XIP		0x13000000u
#define FS		(1024u * 1024u)
#define RAM		0x20010000u
#define FLASH_SECTORS	8192u
static uint8_t flash[FLASH_SECTORS * 512], ram[BIGCART_RAM], image[BIGCART_MAX_IMAGE + 16];
static uint32_t tab[BIGCART_MAX_SECTORS];
static int flash_reads, ram_reads;
static uint32_t hot_at = BIGCART_HOT_AT;	// of the type built last (build)

static uint8_t mem(uint32_t addr)
{
	if (addr >= XIP + FS && addr < XIP + FS + sizeof flash) { flash_reads++; return flash[addr - XIP - FS]; }
	if (addr >= RAM + hot_at && addr < RAM + BIGCART_RAM) { ram_reads++; return ram[addr - RAM]; }
	printf("FAIL: a read at %08x, outside flash and the hot sectors\n", (unsigned)addr);
	exit(1);
}

static void poke(uint32_t addr, uint8_t v)
{
	if (addr >= RAM + hot_at && addr < RAM + BIGCART_RAM) { ram[addr - RAM] = v; return; }
	printf("FAIL: a write at %08x, outside RAM\n", (unsigned)addr);
	exit(1);
}

static uint32_t rnd_state = 12345;
static uint32_t rnd(void) { rnd_state = rnd_state * 1103515245u + 12345u; return rnd_state >> 8; }

// the image in a file with a header, its sectors anywhere in flash, the hot
// ones copied to RAM: as bigcart.c's load does
static void build(const bigcart_type_t *t, uint32_t header, uint32_t room)
{
	static uint16_t where[FLASH_SECTORS];
	uint32_t n = bigcart_sectors(t, header);
	hot_at = bigcart_hot_at(t);
	for (uint32_t i = 0; i < t->size + header; i++) image[i] = (uint8_t)(rnd() ^ (i * 7));
	for (uint32_t i = 0; i < FLASH_SECTORS; i++) where[i] = (uint16_t)i;
	for (uint32_t i = FLASH_SECTORS - 1; i > 0; i--) { uint32_t j = rnd() % (i + 1); uint16_t x = where[i]; where[i] = where[j]; where[j] = x; }
	memset(flash, 0xEE, sizeof flash);
	memset(ram, 0xDD, sizeof ram);
	for (uint32_t s = 0; s < n; s++) {
		uint32_t len = t->size + header - s * 512 < 512 ? t->size + header - s * 512 : 512;
		memcpy(&flash[where[s] * 512u], &image[s * 512], len);
		tab[s] = bigcart_tab_entry(XIP + FS + where[s] * 512u, s);
		int32_t slot = bigcart_hot_slot(t, header, room, s);
		if (slot >= 0) {
			memcpy(&ram[hot_at + (uint32_t)slot * 512], &flash[where[s] * 512u], 512);
			tab[s] = bigcart_tab_entry(RAM + hot_at + (uint32_t)slot * 512, s);
		}
	}
}

static void test_types(void)
{
	const bigcart_type_t *t;
	CHECK(BIGCART_MAX_SECTORS == 4097 && BIGCART_HOT_AT == 8704 && BIGCART_HOT_SECTORS == 239, "cart_ram's layout up to 1 MB (as before 2 MB carts): hot at %u, %u hot",
		(unsigned)BIGCART_HOT_AT, (unsigned)BIGCART_HOT_SECTORS);
	CHECK(BIGCART_HOT_AT_2M == 16896 && BIGCART_HOT_SECTORS_2M == 223, "cart_ram's layout over 1 MB: hot at %u, %u hot", (unsigned)BIGCART_HOT_AT_2M, (unsigned)BIGCART_HOT_SECTORS_2M);
	for (size_t i = 0; i < BIGCART_TYPES; i++) {
		t = &bigcart_types[i];
		if (!XL_TYPE(t)) continue;
		CHECK(bigcart_sectors(t, 16) * 4 <= bigcart_hot_at(t) && bigcart_hot_at(t) + bigcart_hot_room(t) * 512 <= BIGCART_RAM,
			"type %d: its table and its hot sectors fit cart_ram", t->car_type);
		CHECK((t->size > 1048576) == (bigcart_hot_room(t) == 223) && (t->size <= 1048576) == (bigcart_hot_room(t) == 239), "type %d: hot room", t->car_type);
	}
	t = bigcart_find(31);
	CHECK(t && t->family == BIGCART_16K_DATA && t->start_bank == 0 && t->bank_mask == 0x1F && t->bank_size == 16384 && t->size == 524288, "type 31: MegaCart 512K, 32 banks");
	t = bigcart_find(32);
	CHECK(t && t->family == BIGCART_16K_DATA && t->start_bank == 0 && t->bank_mask == 0x3F && t->bank_size == 16384 && t->size == 1048576, "type 32: MegaCart 1 MB, 64 banks");
	t = bigcart_find(64);
	CHECK(t && t->family == BIGCART_16K_DATA && t->start_bank == 0 && t->bank_mask == 0x7F && t->bank_size == 16384 && t->size == 2097152, "type 64: MegaCart 2 MB, 128 banks");
	t = bigcart_find(61);
	CHECK(t && t->family == BIGCART_16K_ADDR && t->start_bank == 0 && t->bank_mask == 0x7F && t->bank_size == 16384 && t->size == 2097152, "type 61: MegaMax 2 MB, 128 banks, switched by address");
	t = bigcart_find(42);
	CHECK(t && t->family == BIGCART_S5 && t->start_bank == 0x7F && t->bank_mask == 0x7F && t->bank_size == 8192 && t->size == 1048576, "type 42: Atarimax 1 MB old, 128 banks of 8K, starts in $7F");
	t = bigcart_find(75);
	CHECK(t && t->family == BIGCART_S5 && t->start_bank == 0 && t->bank_mask == 0x7F && t->bank_size == 8192 && t->size == 1048576, "type 75: Atarimax 1 MB new, starts in bank 0");
	t = bigcart_find(30);
	CHECK(t && t->family == BIGCART_S4S5 && t->start_bank == 0 && t->bank_mask == 0x0F && t->bank_size == 16384 && t->size == 262144, "type 30: MegaCart 256K, 16 banks of 16K, starts in bank 0");
	// not ours
	static const int others[] = { 0, 4, 5, 6, 7, 16, 19, 20, 21, 47, 53, 59, 60, 62, 63, 65, 74, 76, 110, 255 };
	for (size_t i = 0; i < sizeof others / sizeof others[0]; i++)
		CHECK(bigcart_find(others[i]) == NULL, "type %d is not a type we serve", others[i]);
	// the XL/XE's engines: the seven types over 128K, and no other
	static const int xl[] = { 30, 31, 32, 42, 61, 64, 75 };
	for (size_t i = 0, n = 0; i < BIGCART_TYPES; i++) {
		t = &bigcart_types[i];
		CHECK(t->size <= BIGCART_MAX_IMAGE && bigcart_sectors(t, 16) <= BIGCART_MAX_SECTORS, "type %d: at most 2 MB", t->car_type);
		for (size_t j = i + 1; j < BIGCART_TYPES; j++) CHECK(bigcart_types[j].car_type != t->car_type, "type %d is there once", t->car_type);
		if (!XL_TYPE(t)) { CHECK(t->size <= 128u * 1024 || t->layout == BC_LXEGS || bc_halves(t), "type %d: no XL/XE engine: 128K at most, or new here", t->car_type); continue; }
		bool is = false;
		for (size_t j = 0; j < 7; j++) is |= t->car_type == xl[j];
		CHECK(is && ++n <= 7, "type %d has an XL/XE engine", t->car_type);
		CHECK(((uint32_t)t->bank_mask + 1) * t->bank_size == t->size, "type %d: its banks make its size", t->car_type);
		CHECK(t->size > 128u * 1024 && t->size <= BIGCART_MAX_IMAGE, "type %d: over 128K, at most 1 MB", t->car_type);
		CHECK(bigcart_sectors(t, 16) <= BIGCART_MAX_SECTORS && bigcart_sectors(t, 16) == t->size / 512 + 1 && bigcart_sectors(t, 0) == t->size / 512, "type %d: file sectors", t->car_type);
	}
	CHECK(strlen(BIGCART_MSG_SLOT) <= 30 && strlen(BIGCART_MSG_CHECK) <= 30 && strlen(BIGCART_MSG_LAYOUT) <= 30 && strlen(BIGCART_MSG_NO_ENGINE) <= 30,
		"the menu shows 30 characters of a message");
}

static void test_banks(void)
{
	const bigcart_type_t *am = bigcart_find(42), *mc = bigcart_find(30);
	for (uint32_t b = 0; b < 128; b++)
		CHECK(bigcart_base(am, 16, b) == b * 8192 + 16 && bigcart_base(am, 0, b) == b * 8192, "Atarimax bank %u", (unsigned)b);
	CHECK(bigcart_base(am, 16, 0x80) == 16 && bigcart_base(am, 16, 0xFF) == 127 * 8192 + 16, "Atarimax: seven bank bits");
	for (uint32_t b = 0; b < 16; b++)
		CHECK(bigcart_base(mc, 16, b) == b * 16384 + 16, "MegaCart bank %u", (unsigned)b);
	CHECK(bigcart_base(mc, 16, 0x10) == 16 && bigcart_base(mc, 16, 0x7F) == 15 * 16384 + 16, "MegaCart 256K: four bank bits");
	// the larger MegaCarts and the MegaMax: the type's bank bits, the same rules
	static const int big16[] = { 31, 32, 64, 61 };
	for (size_t i = 0; i < 4; i++) {
		const bigcart_type_t *t = bigcart_find(big16[i]);
		for (uint32_t v = 0; v < 256; v++)
			for (int w = 0; w < 2; w++) {
				bool on = (v & 1) != 0, was = on; uint32_t bank = 3;
				bool by_addr = t->family == BIGCART_16K_ADDR;
				bool did = bigcart_cctl(t, by_addr ? 0xD500 | v : 0xD500 | (v ^ 0x33), w, by_addr ? v ^ 0xFF : v, &on, &bank);
				if (!by_addr && !w)
					CHECK(!did && on == was && bank == 3, "type %d: a read of $D5xx changes nothing", t->car_type);
				else
					CHECK(did && on == (v < 0x80) && bank == (v < 0x80 ? (v & t->bank_mask) : 3), "type %d $%02X: on %d bank %u", t->car_type, (unsigned)v, on, (unsigned)bank);
			}
		CHECK(bigcart_base(t, 16, t->bank_mask) == (uint32_t)t->bank_mask * 16384 + 16 && bigcart_base(t, 16, (uint32_t)t->bank_mask + 1) == 16, "type %d: its bank bits", t->car_type);
	}

	// $D5xx. Atarimax: the address, reads and writes alike, the data ignored
	for (uint32_t a = 0; a < 256; a++)
		for (int w = 0; w < 2; w++) {
			bool on = (a & 1) != 0; uint32_t bank = 5;
			bool did = bigcart_cctl(am, 0xD500 | a, w, a ^ 0xFF, &on, &bank);
			CHECK(did && on == (a < 0x80) && bank == (a < 0x80 ? a : 5), "Atarimax $D5%02X %s: on %d bank %u", (unsigned)a, w ? "write" : "read", on, (unsigned)bank);
		}
	// MegaCart: a byte written, at any address; reads do nothing
	for (uint32_t d = 0; d < 256; d++) {
		bool on = true; uint32_t bank = 9;
		CHECK(!bigcart_cctl(mc, 0xD500 | (d ^ 0x55), false, d, &on, &bank) && on && bank == 9, "MegaCart: a read of $D5xx changes nothing");
		on = (d & 1) != 0;
		bool did = bigcart_cctl(mc, 0xD500 | (d ^ 0x55), true, d, &on, &bank);
		CHECK(did && on == (d < 0x80) && bank == (d < 0x80 ? (d & 15) : 9), "MegaCart write $%02X: on %d bank %u", (unsigned)d, on, (unsigned)bank);
	}
}

// the hot sectors: each once, the start bank's first and all of them, then
// from the image's start up; exactly the room; both functions agree
static void test_hot(void)
{
	static uint8_t seen[BIGCART_MAX_SECTORS];
	static const uint32_t rooms[] = { 0, 1, 16, 17, 18, 33, 100, BIGCART_HOT_SECTORS_2M, BIGCART_HOT_SECTORS, 600, 5000 };
	for (size_t ti = 0; ti < BIGCART_TYPES; ti++)
		for (uint32_t header = 0; header <= 16; header += 16)
			for (size_t ri = 0; ri < sizeof rooms / sizeof rooms[0] && XL_TYPE(&bigcart_types[ti]); ri++) {
				const bigcart_type_t *t = &bigcart_types[ti];
				uint32_t room = rooms[ri], n = bigcart_sectors(t, header), count = 0;
				uint32_t a = bigcart_base(t, header, t->start_bank) / 512, b = (bigcart_base(t, header, t->start_bank) + t->bank_size - 1) / 512;
				int32_t last = -1;
				memset(seen, 0, sizeof seen);
				for (uint32_t k = 0; k < room; k++) {
					int32_t s = bigcart_hot_sector(t, header, k);
					if (s < 0) { CHECK(k == n, "type %d: the hot list ends after every sector (%u of %u)", t->car_type, (unsigned)k, (unsigned)n); break; }
					CHECK((uint32_t)s < n && !seen[s], "type %d header %u: hot sector %d once and in the file", t->car_type, (unsigned)header, (int)s);
					seen[s] = 1; count++;
					CHECK(bigcart_hot_slot(t, header, room, (uint32_t)s) == (int32_t)k, "type %d: sector %d has slot %u", t->car_type, (int)s, (unsigned)k);
					if (k <= b - a) CHECK((uint32_t)s == a + k, "type %d: the start bank's sectors come first", t->car_type);
					else { CHECK(s > last, "type %d: then from the image's start up", t->car_type); last = s; }
				}
				CHECK(count == (room < n ? room : n), "type %d room %u: %u hot sectors", t->car_type, (unsigned)room, (unsigned)count);
				for (uint32_t s = 0; s < n + 5; s++)
					CHECK((bigcart_hot_slot(t, header, room, s) >= 0) == (s < n && seen[s]), "type %d room %u: sector %u hot or not", t->car_type, (unsigned)room, (unsigned)s);
				CHECK(bigcart_hot_sector(t, header, n) == -1 && bigcart_hot_sector(t, header, n + 7) == -1, "no hot sector after the last");
			}
	// with cart_ram's room: which banks are all in RAM (the design note's list)
	for (size_t ti = 0; ti < BIGCART_TYPES; ti++) {
		const bigcart_type_t *t = &bigcart_types[ti];
		if (!XL_TYPE(t)) continue;
		uint32_t whole = 0, low = 0, part = 0, in_bank[128];
		for (uint32_t bank = 0; bank <= t->bank_mask; bank++) {
			in_bank[bank] = 0;
			for (uint32_t o = 0; o < t->bank_size; o += 16)
				if (bigcart_hot_slot(t, 16, bigcart_hot_room(t), (bigcart_base(t, 16, bank) + o) / 512) >= 0) in_bank[bank] += 16;
			if (in_bank[bank] == t->bank_size) whole++;
		}
		while (low <= t->bank_mask && in_bank[low] == t->bank_size) low++;	// banks 0 to low - 1 are whole
		part = in_bank[low];												// ... and this much of the next
		printf("  type %d: %u banks all in RAM (the start bank $%02X, banks 0-%u), and %u bytes of bank %u\n", t->car_type, (unsigned)whole,
			t->start_bank, (unsigned)low - 1, (unsigned)part, (unsigned)low);
		CHECK(in_bank[t->start_bank] == t->bank_size, "type %d: the start bank is all in RAM", t->car_type);
		if (t->car_type == 42) CHECK(whole == 14 && low == 13 && part == 7152, "type 42: bank $7F, banks 0-12, 7152 bytes of 13 (%u %u %u)", (unsigned)whole, (unsigned)low, (unsigned)part);
		if (t->car_type == 75) CHECK(whole == 14 && low == 14 && part == 7664, "type 75: banks 0-13 and 7664 bytes of 14 (%u %u %u)", (unsigned)whole, (unsigned)low, (unsigned)part);
		if (t->car_type == 30) CHECK(whole == 7 && low == 7 && part == 7664, "type 30: banks 0-6 and 7664 bytes of 7 (%u %u %u)", (unsigned)whole, (unsigned)low, (unsigned)part);
		if (t->car_type == 31 || t->car_type == 32) CHECK(whole == 7 && low == 7 && part == 7664, "type %d: as type 30 (%u %u %u)", t->car_type, (unsigned)whole, (unsigned)low, (unsigned)part);
		if (t->car_type == 64 || t->car_type == 61) CHECK(whole == 6 && low == 6 && part == 223 * 512 - 16 - 6 * 16384, "type %d: banks 0-5 and 15856 bytes of 6 (%u %u %u)", t->car_type, (unsigned)whole, (unsigned)low, (unsigned)part);
	}
}

// every byte of the image, as the engine asks for it: base + A0-A12 (and
// 8192 more for the MegaCart's $A000 half), through the table
static void test_table(void)
{
	for (size_t ti = 0; ti < BIGCART_TYPES; ti++)
		for (uint32_t header = 0; header <= 16 && XL_TYPE(&bigcart_types[ti]); header += 16) {
			const bigcart_type_t *t = &bigcart_types[ti];
			uint32_t bad = 0;
			build(t, header, bigcart_hot_room(t));
			flash_reads = ram_reads = 0;
			for (uint32_t bank = 0; bank <= t->bank_mask; bank++)
				for (uint32_t half = 0; half < t->bank_size; half += 8192)
					for (uint32_t a = 0; a < 8192; a++) {
						uint32_t q = bigcart_base(t, header, bank) + half + a;
						if (mem(bigcart_addr(tab, q)) != image[header + bank * t->bank_size + half + a]) bad++;
					}
			CHECK(bad == 0, "type %d header %u: %u wrong bytes through the table", t->car_type, (unsigned)header, (unsigned)bad);
			// all that fits is in RAM, less the header's bytes in sector 0 and
			// the file's bytes past the image in a last sector
			CHECK(ram_reads + flash_reads == (int)t->size, "every byte read once");
			CHECK((uint32_t)ram_reads > (bigcart_hot_room(t) - 1) * 512 - 16 && (uint32_t)ram_reads <= bigcart_hot_room(t) * 512,
				"type %d: %d bytes from RAM, %d from flash", t->car_type, ram_reads, flash_reads);
			// the start bank's bytes never come from flash
			flash_reads = 0;
			for (uint32_t o = 0; o < t->bank_size; o++) mem(bigcart_addr(tab, bigcart_base(t, header, t->start_bank) + o));
			CHECK(flash_reads == 0, "type %d: the start bank is read from RAM", t->car_type);
		}
	// a control: a table entry one sector off gives wrong bytes
	const bigcart_type_t *t = bigcart_find(30);
	build(t, 16, 0);
	tab[40] += 512;
	uint32_t bad = 0;
	for (uint32_t q = 16; q < t->size + 16; q++)
		if (mem(bigcart_addr(tab, q)) != image[q]) bad++;
	CHECK(bad > 400 && bad <= 512, "a wrong table entry shows (%u wrong bytes)", (unsigned)bad);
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

static void test_stats(void)
{
	char s[48];
	bigcart_stats_t st = { .magic = BIGCART_STATS_MAGIC, .car_type = 42, .stale = 1, .retry = 12, .late = 2, .tight = 3, .switches = 5021, .missed = 7 };
	CHECK(bigcart_stats_text(&st, s, sizeof s) == 27 && strcmp(s, "Big42 m7 s1 l2 t3 r12 b5021") == 0, "the counters' line: \"%s\"", s);
	st.magic = 0;
	CHECK(bigcart_stats_text(&st, s, sizeof s) == 0, "nothing without the magic (RAM after a power-on)");
	bigcart_stats_t top = { BIGCART_STATS_MAGIC, 30, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u };
	size_t n = bigcart_stats_text(&top, s, sizeof s);
	CHECK(n <= 40 && n == strlen(s) && strcmp(s, "Big30 m99999 s99999 l99999 t99999 r99999") == 0, "full counters stay within the row, the worst first: \"%s\"", s);
	CHECK(bigcart_stats_text(&top, s, 40) == 0, "no room: nothing");
}

// ---- the 400/800's engine: every type, through the views ----
// The model: a cartridge of each type, from the rules of upstream's loops
// (cart_engines.h) and atari800's DOC/cart.txt, written apart from bigcart.h's
// descriptions. bank: the bank (Bounty Bob: $8000's 4K; b2: $9000's); lo, hi:
// the 8K is shown
typedef struct { int type; uint32_t size, bank, b2, cnt; bool lo, hi; } model_t;

static void model_init(model_t *m, int type, uint32_t size)
{
	*m = (model_t){ .type = type, .size = size, .hi = true };
	m->lo = type == 2 || (type >= 12 && type <= 14) || (type >= 23 && type <= 38 && type != 22) || type == 18 || type == 40 || type == 64 || type == 61;
	if (type == 42) m->bank = 127;
	if (type == 15 || type == 44) m->bank = 1;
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
	case 33: case 34: case 35: case 36: case 37: case 38: if (w) { m->bank = d & xegs[m->type - 33]; m->lo = m->hi = !(d & 0x80); } break;
	case 17: if (w) { m->bank = d & 15; m->hi = !(d & 0x80); } break;
	case 26: case 27: case 28: case 29: case 30: case 31: case 32: case 64:
		if (w) { m->bank = d & (m->size / 16384 - 1); m->lo = m->hi = !(d & 0x80); }
		break;
	case 61: m->bank = a & 127; m->lo = m->hi = !(a & 0x80); break;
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
	case 2: case 40: case 26: case 27: case 28: case 29: case 30: case 31: case 32: case 64: case 61: case 54: case 55: case 56:
		return (int32_t)(m->bank * 16384 + half * 8192 + a);
	case 12: case 13: case 14: case 23: case 24: case 25: case 33: case 34: case 35: case 36: case 37: case 38:
		return (int32_t)(half ? m->size - 8192 + a : m->bank * 8192 + a);
	case 18: return (int32_t)(half ? 0x8000 + a : a < 4096 ? m->bank * 4096 + a : 0x4000 + m->b2 * 4096 + a - 4096);
	case 15: case 44: return (int32_t)(a < 4096 ? m->bank * 4096 + a : a - 4096);
	case 3: case 45: return (int32_t)(a < 4096 ? m->bank * 4096 + a : 0x3000 + a - 4096);
	case 58: return a < 4096 ? -1 : (int32_t)(a - 4096);
	case 57: return a < 6144 ? -1 : (int32_t)(a - 6144);
	case 46: return (int32_t)(a & 4095);
	default: return (int32_t)(m->bank * 8192 + a);
	}
}

#define B3_AT	(RAM + 0x1A000u)	// bank 3's 16K in the made-up RAM
static uint32_t sec8[BIGCART_MAX_SECTORS], tab8[BC8_TAB_BYTES / 4], lut8[256];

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
	CHECK(BC8_END <= 104 * 1024 && BC8_TAB_AT == 16384 + 256 + 1024 && BC8_TAB_BYTES == 129 * 256, "cart_ram: the buffer, core 1's view, the switch table, 129 views of two rows; all below bank 3's RAM");
	CHECK(sizeof BC8_MSG_RUN == 41, "the menu's line is 40 characters");
	CHECK(bigcart_raw_type(8192) == 1 && bigcart_raw_type(16384) == 2 && bigcart_raw_type(32768) == 12 && bigcart_raw_type(65536) == 13 && bigcart_raw_type(131072) == 14
		&& !bigcart_raw_type(4096) && !bigcart_raw_type(262144), "files without a header: 8K, 16K, and XEGS by size");
	uint32_t total = 0, pieces_max = 0;
	for (size_t ti = 0; ti < BIGCART_TYPES; ti++)
		for (uint32_t hdr = 0; hdr <= 16; hdr += 16)
			for (int b3 = 0; b3 < 2; b3++)
				for (int zero = 0; zero < 2; zero++) {
					const bigcart_type_t *t = &bigcart_types[ti];
					static uint16_t where[FLASH_SECTORS];
					uint32_t n = bigcart_sectors(t, hdr), vw = bc8_view_words(t, b3), bad = 0, bytes = 0, states = 0;
					model_t m;
					hot_at = 0;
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
						sec8[s] = XIP + FS + where[s] * 512u;
					}
					for (uint32_t i = 0; i < BC8_TAB_BYTES / 4; i++) tab8[i] = 0xDEAD0000u;
					bc8_build_t b = { .t = t, .hdr = hdr, .b3 = b3, .patch = true, .ram = B3_AT, .sec = sec8, .tab = tab8, .tab_at = RAM + BC8_TAB_AT, .lut = lut8,
						.fill = RAM + BC8_FILL_AT, .piece = RAM + BC8_PIECE_AT, .piece_end = RAM + BC8_SEC_AT };
					bool ok = bc_views(t) * vw * 4 <= BC8_TAB_BYTES && bc8_build(&b);
					CHECK(ok, "type %d: its views and pieces fit", t->car_type);
					if (!ok) continue;
					if ((b.piece - RAM - BC8_PIECE_AT) / 512 > pieces_max) pieces_max = (b.piece - RAM - BC8_PIECE_AT) / 512;
					CHECK(hdr || b.piece == RAM + BC8_PIECE_AT + (zero && bc_lo(t) && !t->start_off ? 512 : 0), "type %d: no header: no piece put together, but $9FFC's", t->car_type);
					// the engine's side: the view in sight, as bc800.S's bank side keeps it
					const uint32_t *view = tab8 + bc_view(t, bc_start(t)) * vw;
					// preloaded: core 1's own view of the power-on state shows the same bytes, every ROM's from the buffer
					{
						static uint32_t live[64];
						uint32_t n0 = 0, pre = 0;
						bc8_preload(&b, live, RAM);
						flash_reads = 0;
						pre = view_check(t, &m, live, hdr, b3, true, &n0);
						CHECK(pre == 0 && flash_reads == 0, "type %d: the power-on view preloaded: the model's bytes, none from flash (%u wrong, %d from flash)", t->car_type, (unsigned)pre, flash_reads);
						for (uint32_t i = 0; i < vw; i++) if (i % 32 <= 16 && !live[i / 32 * 32 + 17]) CHECK(live[i] == RAM || live[i] == RAM + 8192, "type %d: a preloaded row's word names the buffer", t->car_type);
					}
					uint32_t cnt = 0, bbst = 0;
					bad += view_check(t, &m, view, hdr, b3, true, &bytes);
					for (int step = 0; step < 400; step++) {
						uint32_t a = rnd() & 0xFF, d = rnd() & 0xFF, e = 0, r = rnd();
						bool w = rnd() & 1;
						// (now and then what the type's own software does: its bank numbers and its off bit)
						if (r % 3 == 0) { a &= t->bank_mask | t->off_hi | t->off_lo | t->aval | 0x0F; d &= t->bank_mask | t->off_hi | t->off_lo; a = (a & ~t->amask) | t->aval; }
						if (t->trig == BC_T_S4) {
							uint32_t ad = r % 4 ? 0x0FF4 + (rnd() % 8) + (rnd() & 0x1000) : rnd() & 0x1FFF;
							model_s4(&m, ad);
							if ((ad & 0xFFF) - 0xFF6 < 4) { bbst = ad & 0x1000 ? (bbst & 3) | ((ad & 0xFFF) - 0xFF6) << 2 : (bbst & 12) | ((ad & 0xFFF) - 0xFF6); e = RAM + BC8_TAB_AT + bbst * 256; }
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
						bad += view_check(t, &m, view, hdr, b3, t->layout == BC_LBB ? (size_t)(view - tab8) / vw < 4 : view == tab8 + bc_view(t, bc_start(t)) * vw, &bytes);
					}
					CHECK(bad == 0, "type %d, header %u, bank 3 %d: every view's bytes are the model's (%u wrong of %u, %u switches)", t->car_type, (unsigned)hdr, b3, (unsigned)bad, (unsigned)bytes, (unsigned)states);
					CHECK(t->trig == BC_T_NONE || states > 20, "type %d: its switches were tried (%u)", t->car_type, (unsigned)states);
					total += bytes;
				}
	printf("  the 400/800's views: %u types, %u bytes compared with the model; %u pieces at most\n", (unsigned)BIGCART_TYPES, (unsigned)total, (unsigned)pieces_max);
	CHECK(pieces_max <= BC8_PIECES && pieces_max == 16, "Bounty Bob's 15 pieces (two 4K banks that meet in a file sector; the image's fourth and fifth follow each other) and $9FFC's fit");
	// a control: a description with one rule changed must fail the same check
	{
		bigcart_type_t wrong = *bigcart_find(8);
		model_t m;
		uint32_t bytes = 0, bad = 0;
		wrong.inv = 1;		// (Williams with a bank bit inverted)
		for (uint32_t i = 0; i < wrong.size + 16; i++) image[i] = (uint8_t)(rnd() ^ (i * 5)) | 1;
		for (uint32_t s = 0; s < bigcart_sectors(&wrong, 16); s++) { memcpy(&flash[s * 512u], &image[s * 512], 512); sec8[s] = XIP + FS + s * 512u; }
		bc8_build_t b = { .t = &wrong, .hdr = 16, .ram = B3_AT, .sec = sec8, .tab = tab8, .tab_at = RAM + BC8_TAB_AT, .lut = lut8,
			.fill = RAM + BC8_FILL_AT, .piece = RAM + BC8_PIECE_AT, .piece_end = RAM + BC8_SEC_AT };
		bc8_build(&b);
		model_init(&m, 8, wrong.size);
		model_cctl(&m, 2, false, 0);
		bad = view_check(&wrong, &m, tab8 + (lut8[2] - RAM - BC8_TAB_AT) / 4, 16, false, false, &bytes);
		CHECK(bad > 500, "a wrong rule in a description shows (%u wrong bytes)", (unsigned)bad);
	}
}

int main(void)
{
	test_types();
	test_banks();
	test_hot();
	test_table();
	test_sums();
	test_stats();
	test_bc8();
	if (fails) { printf("test_bigcart: %d of %d checks FAILED\n", fails, checks); return 1; }
	printf("test_bigcart: PASS (%d checks)\n", checks);
	return 0;
}
