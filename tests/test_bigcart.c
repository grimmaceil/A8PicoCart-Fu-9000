// Host tests for bigcart.h: carts over 128K, phase 1 (XL/XE). The cart
// types, the bank arithmetic, what an access to $D5xx does, the table with
// one entry per 512-byte file sector (every byte of a made-up image found
// through it, the file's sectors scattered over a made-up flash, the hot
// ones in RAM), which sectors are hot, the preflight's sums, the counters'
// line; and biglog.h: the 400/800 engines' log, its times, tables, counters
// and text. Changing a rule in the headers makes this fail.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bigcart.h"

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
	// not ours: the carts up to 128K (load_file's own table), and big ones not built yet
	static const int others[] = { 0, 1, 2, 12, 14, 26, 27, 28, 29, 41, 60, 62, 63, 65, 74, 76, 110, 255 };
	for (size_t i = 0; i < sizeof others / sizeof others[0]; i++)
		CHECK(bigcart_find(others[i]) == NULL, "type %d is not a big cart type", others[i]);
	for (size_t i = 0; i < BIGCART_TYPES; i++) {
		t = &bigcart_types[i];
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
			for (size_t ri = 0; ri < sizeof rooms / sizeof rooms[0]; ri++) {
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
		for (uint32_t header = 0; header <= 16; header += 16) {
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

// The 400/800 engines' log (biglog.h). A read as bc800.S notes it: SysTick's
// low byte at t cycles after the fall's clear; into the ring and its class's
// table, or from BIGLOG_TAIL before the bus cycle's end into the table alone
static void log_read(biglog_t *log, uint32_t t, uint32_t q, uint32_t cls)
{
	uint32_t c = (log->rvr8 + 1u - t) & 255u;
	if (c & 0x80) {
		uint32_t at = (log->v.ring_at - (uint32_t)(uintptr_t)log->ring) / 4u;
		log->ring[at] = c << 24 | q << 2 | cls;
		log->v.ring_at = (uint32_t)(uintptr_t)log->ring + ((at + 1) % BIGLOG_RING) * 4u;
	}
	if (log->hist[cls][c >> 2])
		log->hist[cls][c >> 2]--;
}

static void log_new(biglog_t *log, int car_type, uint32_t period)
{
	memset(log, 0, sizeof *log);
	memset(log->hist, 0xFF, sizeof log->hist);
	log->v.ring_at = (uint32_t)(uintptr_t)log->ring;
	log->magic = BIGLOG_MAGIC;
	log->car_type = (uint8_t)car_type;
	log->rvr8 = (uint8_t)biglog_rvr8(period);
	log->period = (uint16_t)period;
	log->delay = 53; log->s_low = 37; log->s_min = 25; log->s_max = 44;
	log->xip_min = 49; log->xip_max = 51;
}

#define T_OF(from_fall)	((from_fall) + BIGLOG_BYTE - BIGLOG_CLEAR)	// SysTick's time for a byte that many cycles after the fall
static void test_log(int show)
{
	static biglog_t log;
	static char text[BIGLOG_TEXT_MAX + 64];
	bigcart_stats_t st = { 0 };
	const uint32_t P = 139;
	CHECK(sizeof(biglog_t) == 856 && offsetof(biglog_t, hist) == 256 && offsetof(biglog_t, v) == 800, "biglog_t's layout is bc800.S's (%u bytes)", (unsigned)sizeof(biglog_t));
	CHECK(biglog_rvr8(139) == 230 && biglog_rvr8(141) == 232, "SysTick's reload byte: the tail starts BIGLOG_TAIL cycles before the cycle's length");
	CHECK(biglog_rvr8(175) == 255 && biglog_rvr8(40) == 146 && biglog_from_fall(1) == 0 && biglog_from_fall(100) == 98, "... within a byte, whatever the cycle");
	log_new(&log, 30, P);
	// the tail is where the engine's bit test says: c < 128 from P - BIGLOG_TAIL on
	for (uint32_t t = 1; t <= log.rvr8 + 1u; t++) {
		uint32_t c = (log.rvr8 + 1u - t) & 255u;
		CHECK(biglog_t_of(&log, c) == t, "t %u back from its byte", (unsigned)t);
		CHECK(!(c & 0x80) == (t >= P - BIGLOG_TAIL), "t %u: %s the tail", (unsigned)t, c & 0x80 ? "before" : "in");
	}
	CHECK(biglog_text(&log, "test", text) > 0 && !strstr(text, " flash\r\n") && !strstr(text, " RAM\r\n"), "an empty log: a text, no reads");
	biglog_counters(&log, &st);
	CHECK(st.magic == BIGCART_STATS_MAGIC && st.car_type == 30 && !st.missed && !st.late && !st.tight && !st.retry && !st.stale && !st.switches, "... and no counts");
	// reads: hot ones from RAM early, flash ones later, a retried one, tight, late and missed ones
	const bigcart_type_t *ty = bigcart_find(30);
	uint32_t hot_q = 16 + 0x123, cold_q = 16 + 13 * 16384 + 0x2F00;	// bank 0 $8123 (RAM), bank 13 $AF00 (flash)
	CHECK(bigcart_hot_slot(ty, 16, bigcart_hot_room(ty), hot_q / 512) >= 0 && bigcart_hot_slot(ty, 16, bigcart_hot_room(ty), cold_q / 512) < 0, "the test's two bytes: one kept in RAM, one not");
	for (int i = 0; i < 1000; i++) log_read(&log, T_OF(45), hot_q, BIGLOG_NEXT);
	for (int i = 0; i < 70000; i++) log_read(&log, T_OF(96), cold_q, BIGLOG_NEXT);	// (a bin stops at 65535)
	for (int i = 0; i < 7; i++) log_read(&log, T_OF(60), hot_q + 1, BIGLOG_IDLE);
	for (int i = 0; i < 5; i++) log_read(&log, T_OF(99), cold_q + 2, BIGLOG_RETRY);
	for (int i = 0; i < 2; i++) log_read(&log, P - BIGLOG_TAIL, cold_q + 3, BIGLOG_RETRY2);	// the tail's first cycle: not tight yet
	for (int i = 0; i < 4; i++) log_read(&log, T_OF(P - 20), cold_q + 4, BIGLOG_NEXT);		// tight
	for (int i = 0; i < 3; i++) log_read(&log, T_OF(P - 5), cold_q + 5, BIGLOG_NEXT);		// late
	log_read(&log, T_OF(P + 30), cold_q + 6, BIGLOG_IDLE);									// missed
	log_read(&log, T_OF(50), hot_q + 7, BIGLOG_NEXT);										// the last read in the ring
	log.v.stale = 2; log.v.switches = 5021;
	biglog_counters(&log, &st);
	CHECK(st.missed == 1 && st.late == 3 && st.tight == 4 && st.retry == 7 && st.stale == 2 && st.switches == 5021,
		"the counters from the tables: m%u l%u t%u r%u s%u b%u", (unsigned)st.missed, (unsigned)st.late, (unsigned)st.tight, (unsigned)st.retry, (unsigned)st.stale, (unsigned)st.switches);
	size_t len = biglog_text(&log, "test", text);
	if (show) { fwrite(text, 1, len, stdout); return; }
	CHECK(len > 0 && len < BIGLOG_TEXT_MAX && len == strlen(text), "the text: %u bytes", (unsigned)len);
	CHECK(strstr(text, "CAR type 30, 256K, banks of 16K") && strstr(text, "pin S low 37 (25-44), cycle 139, sample point 53") && strstr(text, "one byte's load 49-51 cycles"), "its head: the cart, the machine, the flash");
	CHECK(strstr(text, "counters: Big30 m1 s2 l3 t4 r7 b5021\r\n") != NULL, "the counters' line, as the menu's row has it");
	CHECK(strstr(text, " 42- 45     1000        0        0        0\r\n") != NULL, "a bin of the table: 1000 reads at 45");
	CHECK(strstr(text, " 94- 97    65535        0        0        0\r\n") && strstr(text, " 98-101        0        0        5        0\r\n"), "a full bin stops at 65535; the retried reads in the next");
	CHECK(strstr(text, "        4        0        0        0  tight\r\n") && strstr(text, "        3        0        0        0  late\r\n") && strstr(text, "        0        1        0        0  missed\r\n"), "tight, late and missed bins are marked");
	// the ring: 64 entries, the newest last; tail reads aren't in it
	const char *last = strstr(text, "     50 next  ");
	CHECK(last && strstr(last, "    0 $812A RAM\r\n") == last + 14 && last[14 + 17] == 0, "the last line is the last read: bank 0 $812A from RAM");
	CHECK(strstr(text, "   13 $AF02 flash\r\n") && strstr(text, "retry    13 $AF02"), "a retried flash read of bank 13 in the ring");
	CHECK(!strstr(text, "$AF03") && !strstr(text, "$AF04") && !strstr(text, "$AF05") && !strstr(text, "$AF06"), "the tail's reads are in the table only");
	int lines = 0;
	for (const char *p = strstr(text, " cycles class"); p && (p = strstr(p + 1, "\r\n")) != NULL; ) lines++;
	CHECK(lines == 1 + BIGLOG_RING, "the ring's lines: the last 64 reads (%d)", lines - 1);
	// no log, or a type that isn't one: nothing
	log.magic = 0;
	CHECK(biglog_text(&log, "test", text) == 0, "no text without the magic");
	log.magic = BIGLOG_MAGIC; log.car_type = 1;
	CHECK(biglog_text(&log, "test", text) == 0, "... or for a type that isn't a big cart's");
	// a ring pointer that isn't in the ring (RAM that isn't whole): still a text
	log.car_type = 30; log.v.ring_at = 12345;
	CHECK(biglog_text(&log, "test", text) > 0, "a bad ring pointer: the text all the same");
}

int main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--log") == 0) { test_log(1); return 0; }	// an example of the log's text
	test_types();
	test_banks();
	test_hot();
	test_table();
	test_sums();
	test_stats();
	test_log(0);
	if (fails) { printf("test_bigcart: %d of %d checks FAILED\n", fails, checks); return 1; }
	printf("test_bigcart: PASS (%d checks)\n", checks);
	return 0;
}
