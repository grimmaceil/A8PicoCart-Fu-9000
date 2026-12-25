/*
 * Host unit tests for atr_tpl.c, the 400/800 ATR mode's work area routines:
 * the boot ROM's table (the real ROM image, rom.h) is checked, and each
 * routine atr_tpl_build() makes is run in a small 6502 against a model of
 * the cartridge's data port, for lengths and buffer addresses on both sides
 * of every edge.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "atr_tpl.h"
#include "rom.h"

static int fails = 0, cases = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// keep in step with A8PicoCart.asm (build/rom/A8PicoCart.lab)
#define TPL_ROM		0x1D00
#define WIN_ROM		0x1E00
#define WIN			0xD500
#define WIN_CODE_END	0xE8
#define AW_DATA		0xD5F8
#define AW_REWIND	0xD5FB
#define GO			0xD54D	// AtrIrq.go: STA AW_GO
#define WORK		0xD55C	// AtrIrq.work
#define DONE		0xD58D	// AtrIrq.done
#define PDRV		0xD51D	// AtrIrq.pdrv: CMP #1 (the number of drives)
#define PPRN		0xD517	// AtrIrq.pprn: CMP #$40 (the printer's device)
#define HEADER		6		// the table's header; the routines' entries follow
#define STATUS		0x30
#define CHKSUM		0x31

static const uint8_t *tpl = &A8PicoCart_rom[TPL_ROM];

// ---- the machine: 64K, and the cartridge's data port ----
static uint8_t mem[65536];
static uint8_t port[1024];		// atr_buf
static unsigned idx;			// the data port's place in it
static int rewinds, port_reads, port_writes, bad_writes;
static int corrupt_at;			// the port misreads this byte (-1: none) ...
static int corrupt_passes;		// ... on this many passes, from the first

static uint8_t rd(uint16_t a)
{
	if (a == AW_DATA) {
		uint8_t v = port[idx & 1023];
		if ((int)idx == corrupt_at && rewinds <= corrupt_passes)
			v ^= 0x40;
		idx++;
		port_reads++;
		return v;
	}
	return mem[a];
}

static void wr(uint16_t a, uint8_t v)
{
	if (a == AW_DATA) {
		port[idx++ & 1023] = v;
		port_writes++;
	}
	else if (a == AW_REWIND) {
		idx = 0;
		rewinds++;
	}
	else if ((a & 0xFF00) == WIN)
		bad_writes++;	// the window's code and other registers: not a routine's business
	else
		mem[a] = v;
}

// ---- a 6502 for the opcodes the routines use; runs from the work area
// until AtrIrq.done or AtrIrq.go. Returns that address, or 0 (lost) ----
static uint8_t A, X, Y;
static int C, Z;	// (N and V aren't tested by the routines; D is clear in SIO)

static void nz(uint8_t v) { Z = v == 0; }

static uint16_t run6502(void)
{
	uint16_t pc = WORK;
	A = 0xA5; X = 0x5A; Y = 0x77; C = 1; Z = 0;
	for (int steps = 0; steps < 100000; steps++) {
		if (pc == DONE || pc == GO)
			return pc;
		if (pc < WORK || pc >= DONE)
			return 0;	// out of the work area
		uint8_t op = mem[pc], lo = mem[(uint16_t)(pc + 1)], hi = mem[(uint16_t)(pc + 2)];
		uint16_t abs = (uint16_t)(lo | hi << 8);
		switch (op) {
		case 0xA2: X = lo; nz(X); pc += 2; break;					// LDX #
		case 0xA0: Y = lo; nz(Y); pc += 2; break;					// LDY #
		case 0xA9: A = lo; nz(A); pc += 2; break;					// LDA #
		case 0xAD: A = rd(abs); nz(A); pc += 3; break;				// LDA abs
		case 0xB9: A = rd((uint16_t)(abs + Y)); nz(A); pc += 3; break;	// LDA abs,Y
		case 0x8D: wr(abs, A); pc += 3; break;						// STA abs
		case 0x99: wr((uint16_t)(abs + Y), A); pc += 3; break;		// STA abs,Y
		case 0x85: wr(lo, A); pc += 2; break;						// STA zp
		case 0x84: wr(lo, Y); pc += 2; break;						// STY zp
		case 0x65: {												// ADC zp
			unsigned t = (unsigned)A + rd(lo) + (unsigned)C;
			A = (uint8_t)t; C = (int)(t >> 8); nz(A); pc += 2;
			break;
		}
		case 0xC9: C = A >= lo; nz((uint8_t)(A - lo)); pc += 2; break;	// CMP #
		case 0x18: C = 0; pc += 1; break;							// CLC
		case 0xC8: Y++; nz(Y); pc += 1; break;						// INY
		case 0xCA: X--; nz(X); pc += 1; break;						// DEX
		case 0xD0: pc += 2; if (!Z) pc = (uint16_t)(pc + (int8_t)lo); break;	// BNE
		case 0xF0: pc += 2; if (Z) pc = (uint16_t)(pc + (int8_t)lo); break;	// BEQ
		case 0x4C: pc = abs; break;									// JMP
		default:
			printf("  opcode $%02X at $%04X\n", op, pc);
			return 0;
		}
	}
	return 0;	// never ended
}

static uint32_t rnd_state = 12345;
static uint8_t rnd8(void)
{
	rnd_state = rnd_state * 1664525u + 1013904223u;
	return (uint8_t)(rnd_state >> 24);
}

// Sets the machine up with routine k for n bytes at dbuf in the work area
static uint8_t before[65536];
static void setup(int k, uint16_t dbuf, unsigned n, uint8_t sum)
{
	for (unsigned i = 0; i < 65536; i++)
		mem[i] = rnd8();
	memcpy(&mem[WIN], &A8PicoCart_rom[WIN_ROM], 256);
	size_t len = atr_tpl_build(tpl, k, dbuf, n, sum, &mem[WORK]);
	CHECK(len >= 3 && len <= ATR_TPL_WORK_SIZE(tpl), "routine %d: length %u", k, (unsigned)len);
	mem[STATUS] = 0x01;
	memcpy(before, mem, sizeof(mem));
	idx = 0;	// (as AW_GO leaves it)
	rewinds = port_reads = port_writes = bad_writes = 0;
	corrupt_at = -1;
	corrupt_passes = 0;
}

// Nothing in memory changed but CHKSUM, the n bytes at dbuf if `data`, and
// STATUS if `status`
static void check_rest(const char *what, uint16_t dbuf, unsigned n, int data, int status)
{
	int changed = 0;
	for (unsigned a = 0; a < 65536; a++) {
		if (a == CHKSUM || (status && a == STATUS) || (data && (uint16_t)(a - dbuf) < n))
			continue;
		if (mem[a] != before[a] && !changed++)
			CHECK(0, "%s n=%u DBUF=$%04X: $%04X changed", what, n, dbuf, a);
	}
	CHECK(bad_writes == 0, "%s n=%u DBUF=$%04X: %d write(s) into the window", what, n, dbuf, bad_writes);
}

// corrupt: 0 no, 1 the first pass only, 3 every pass
static void test_read(uint16_t dbuf, unsigned n, int corrupt)
{
	const char *what = corrupt == 0 ? "read" : corrupt == 1 ? "read, one bad pass" : "read, all passes bad";
	cases++;
	for (unsigned i = 0; i < sizeof(port); i++)
		port[i] = rnd8();
	setup(atr_tpl_read_for(n), dbuf, n, atr_sum6502(port, n));
	if (corrupt) {
		corrupt_at = (int)((n * 5 / 8) % n);
		corrupt_passes = corrupt;
	}
	uint16_t end = run6502();
	CHECK(end == DONE, "%s n=%u DBUF=$%04X: ended at $%04X", what, n, dbuf, end);
	int passes = corrupt == 0 ? 1 : corrupt == 1 ? 2 : 3;
	CHECK(rewinds == passes && port_reads == passes * (int)n && port_writes == 0,
		"%s n=%u DBUF=$%04X: %d passes, %d reads, %d writes", what, n, dbuf, rewinds, port_reads, port_writes);
	int diff = 0;
	for (unsigned i = 0; i < n; i++)
		diff += mem[(uint16_t)(dbuf + i)] != port[i];
	if (corrupt < 3) {
		CHECK(diff == 0, "%s n=%u DBUF=$%04X: %d byte(s) wrong", what, n, dbuf, diff);
		CHECK(mem[STATUS] == 0x01, "%s n=%u DBUF=$%04X: STATUS $%02X", what, n, dbuf, mem[STATUS]);
	}
	else {
		CHECK(diff == 1, "%s n=%u DBUF=$%04X: %d byte(s) wrong, want the bad one", what, n, dbuf, diff);
		CHECK(mem[STATUS] == ATR_TPL_SUM_ERROR, "%s n=%u DBUF=$%04X: STATUS $%02X", what, n, dbuf, mem[STATUS]);
	}
	check_rest(what, dbuf, n, 1, corrupt == 3);
}

static void test_send(uint16_t dbuf, unsigned n)
{
	cases++;
	memset(port, 0xEE, sizeof(port));
	setup(atr_tpl_send_for(n), dbuf, n, 0);
	uint16_t end = run6502();
	CHECK(end == GO && A == 0, "send n=%u DBUF=$%04X: ended at $%04X, A=$%02X", n, dbuf, end, A);
	CHECK(port_writes == (int)n + 1 && port_reads == 0 && rewinds == 0,
		"send n=%u DBUF=$%04X: %d writes, %d reads, %d rewinds", n, dbuf, port_writes, port_reads, rewinds);
	int diff = 0;
	for (unsigned i = 0; i < n; i++)
		diff += port[i] != before[(uint16_t)(dbuf + i)];
	CHECK(diff == 0, "send n=%u DBUF=$%04X: %d byte(s) wrong", n, dbuf, diff);
	// the 6502's sum is the firmware's
	CHECK(port[n] == atr_sum6502(port, n), "send n=%u DBUF=$%04X: sum $%02X, atr_sum6502 $%02X", n, dbuf, port[n], atr_sum6502(port, n));
	CHECK(mem[STATUS] == 0x01, "send n=%u DBUF=$%04X: STATUS $%02X", n, dbuf, mem[STATUS]);
	check_rest("send", dbuf, n, 0, 0);
}

static void test_nodata(void)
{
	cases++;
	setup(ATR_TPL_NODATA, 0x1234, 0, 0);
	// the window's image holds it until the first command
	CHECK(memcmp(&mem[WORK], &A8PicoCart_rom[WIN_ROM + (WORK & 0xFF)], 3) == 0, "the image's work area isn't TplNoData");
	uint16_t end = run6502();
	CHECK(end == DONE, "no data: ended at $%04X", end);
	CHECK(port_reads == 0 && port_writes == 0 && rewinds == 0, "no data: the port was used");
	CHECK(mem[STATUS] == 0x01, "no data: STATUS $%02X", mem[STATUS]);
	check_rest("no data", 0, 0, 0, 0);
	CHECK(mem[CHKSUM] == before[CHKSUM], "no data: CHKSUM changed");
}

static void test_table(void)
{
	static uint8_t rom[sizeof(A8PicoCart_rom)];
	cases++;
	CHECK(sizeof(A8PicoCart_rom) == 8192, "rom.h isn't an 8K ROM");
	CHECK(atr_tpl_ok(A8PicoCart_rom, sizeof(A8PicoCart_rom), TPL_ROM, WIN_CODE_END), "the ROM's table is refused");
	CHECK(ATR_TPL_WORK_OFFSET(tpl) == (WORK & 0xFF), "work area at $%02X", ATR_TPL_WORK_OFFSET(tpl));
	// the addresses this test stops at: STA AW_GO, and the work area's end
	CHECK(A8PicoCart_rom[WIN_ROM + (GO & 0xFF)] == 0x8D && A8PicoCart_rom[WIN_ROM + (GO & 0xFF) + 1] == 0xF9, "AtrIrq.go isn't at $%04X", GO);
	CHECK(WORK + ATR_TPL_WORK_SIZE(tpl) == DONE, "AtrIrq.done isn't at $%04X", DONE);
	// the trap's two operands the firmware patches at ATR start: CMP #1
	// (drives), CMP #$40 (the printer)
	const uint8_t *win = &A8PicoCart_rom[WIN_ROM];
	CHECK(ATR_TPL_DRIVES_AT(tpl) == (PDRV & 0xFF) + 1 && win[PDRV & 0xFF] == 0xC9 && win[ATR_TPL_DRIVES_AT(tpl)] == 1,
		"the drives operand: at $%02X", ATR_TPL_DRIVES_AT(tpl));
	CHECK(ATR_TPL_PRINTER_AT(tpl) == (PPRN & 0xFF) + 1 && win[PPRN & 0xFF] == 0xC9 && win[ATR_TPL_PRINTER_AT(tpl)] == 0x40,
		"the printer operand: at $%02X", ATR_TPL_PRINTER_AT(tpl));

	// tables that must be refused: one byte of the real one changed
	static const struct { int at; uint8_t v; const char *what; } bad[] = {
		{ 0, 'U', "no 'T'" },
		{ 1, 1, "version 1 (a 4-byte header)" },
		{ 1, 3, "another version" },
		{ 1, 0, "version 0" },
		{ 2, 0xE0, "work area over the registers" },
		{ 3, 0, "no work area" },
		{ 3, 0x20, "work area smaller than a routine" },
		{ 4, 0xE8, "the drives operand in the registers" },
		{ 4, 0x5C, "the drives operand in the work area" },
		{ 5, 0x8C, "the printer operand in the work area" },
		{ 5, 0xFF, "the printer operand outside the code" },
		{ 5, 0x1E, "one operand for the drives and the printer" },
		{ HEADER + 8 * 1 + 1, 0x3F, "a routine longer than the work area" },
		{ HEADER + 8 * 0 + 1, 0, "an empty routine" },
		{ HEADER + 8 * 1 + 2, 0x27, "LDY # operand outside the routine" },
		{ HEADER + 8 * 1 + 3, 0x26, "buffer address half outside the routine" },
		{ HEADER + 8 * 2 + 4, 0xFF, "the two-loop read without loop 2's LDY #" },
		{ HEADER + 8 * 2 + 5, 0x30, "loop 2's buffer address half outside the routine" },
		{ HEADER + 8 * 2 + 6, 0x31, "sum operand outside the routine" },
		{ HEADER + 8 * 1 + 6, 0xFF, "a read without a sum" },
		{ HEADER + 8 * 3 + 4, 0x10, "the one-loop send with a loop 2" },
		{ HEADER + 8 * 4 + 7, 1, "entry not ending in 0" },
		{ HEADER + 8 * 0 + 2, 1, "TplNoData with an operand" },
	};
	for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		cases++;
		memcpy(rom, A8PicoCart_rom, sizeof(rom));
		rom[TPL_ROM + bad[i].at] = bad[i].v;
		CHECK(!atr_tpl_ok(rom, sizeof(rom), TPL_ROM, WIN_CODE_END), "table accepted: %s", bad[i].what);
	}
	// a table or a routine that runs off the ROM's end
	cases++;
	CHECK(!atr_tpl_ok(A8PicoCart_rom, sizeof(A8PicoCart_rom), sizeof(A8PicoCart_rom) - 8, WIN_CODE_END), "table accepted at the ROM's end");
	CHECK(!atr_tpl_ok(A8PicoCart_rom, TPL_ROM + 0x60, TPL_ROM, WIN_CODE_END), "table accepted with its routines cut off");
	// an older boot ROM: no table there
	memset(rom, 0xFF, sizeof(rom));
	CHECK(!atr_tpl_ok(rom, sizeof(rom), TPL_ROM, WIN_CODE_END), "table accepted in an empty ROM");
}

static void test_sum(void)
{
	static const uint8_t ff[3] = { 0xFF, 0xFF, 0xFF };
	static const uint8_t wrap[4] = { 0x80, 0x80, 0x01, 0xFF };	// $00 c, $02, $01 c
	cases++;
	CHECK(atr_sum6502(ff, 0) == 0, "sum of nothing");
	CHECK(atr_sum6502(ff, 1) == 0xFF, "sum of $FF");
	CHECK(atr_sum6502(ff, 2) == 0xFE, "sum of $FF $FF");		// the last carry is dropped
	CHECK(atr_sum6502(ff, 3) == 0xFE, "sum of $FF $FF $FF");
	CHECK(atr_sum6502(wrap, 4) == 0x01, "sum with carries: $%02X", atr_sum6502(wrap, 4));
}

int main(void)
{
	static const unsigned lengths[] = { 1, 4, 12, 128, 129, 255, 256, 257, 384, 511, 512 };
	// page-aligned, crossing pages from mid-page, near a page's end, and
	// low enough that a loop's base address wraps below 0
	static const uint16_t bufs[] = { 0x0400, 0x3F81, 0x9C10, 0x06FF, 0x0080 };
	test_table();
	test_sum();
	test_nodata();
	for (unsigned b = 0; b < sizeof(bufs) / sizeof(bufs[0]); b++)
		for (unsigned l = 0; l < sizeof(lengths) / sizeof(lengths[0]); l++) {
			test_read(bufs[b], lengths[l], 0);
			test_read(bufs[b], lengths[l], 1);
			test_read(bufs[b], lengths[l], 3);
			test_send(bufs[b], lengths[l]);
		}
	// random lengths and addresses: the 6502's sum against atr_sum6502
	for (int i = 0; i < 300; i++) {
		unsigned n = 1u + (unsigned)((rnd8() << 8 | rnd8()) % 512);
		uint16_t dbuf = (uint16_t)(0x0200 + ((rnd8() << 8 | rnd8()) % 0x9C00));
		test_send(dbuf, n);
		test_read(dbuf, n, i % 3 == 0);
	}
	printf("test_atr_tpl: %s (%d cases, %d failure%s)\n", fails ? "FAIL" : "PASS", cases, fails, fails == 1 ? "" : "s");
	return fails ? 1 : 0;
}
