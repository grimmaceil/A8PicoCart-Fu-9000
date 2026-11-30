/*
 * Host-side tests for bank3.h: the verdict on what RAM a 400/800 has, from
 * the menu's probe report and the Pico's log of the probe's bus cycles.
 *
 * The probe is modelled here as the 6502 runs it (A8PicoCart.asm,
 * do_ram_probe): per address a read, four patterns written and compared,
 * the old byte written back, and before each write the read of the same
 * address that STA (zp),Y makes (15 bus cycles per address, 60 in bank 3);
 * then bank 3 again with RD4 held high, which the Pico doesn't log. The
 * machines have RAM, a ROM or nothing in each region; a cycle nothing
 * answers reads the address's high byte (the last byte on the bus). The log
 * is what the cart's pins would show: on an 800 the data buffer may or may
 * not show the cart a RAM card's bytes ("visible"); a right slot
 * cartridge's bytes it sees directly.
 *
 * Build and run (Linux/WSL):  ./tests/run_tests.sh
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bank3.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

typedef struct {
	bool ram2a, ram2b, ram3;	// RAM at $4000, $6000, $8000
	bool visible;				// the cart's pins show a bank 3 card's read data
	uint8_t stuck3;				// bank 3's RAM has these bits stuck at 1 (a bad card)
	uint8_t ramsiz;
	bool rom3;					// a ROM at $8000-$9FFF (a right slot cartridge)
	bool rd4_ignored;			// the RAM at $8000 is not switched off by RD4 (it must be)
} machine_t;

static uint8_t mem[0x10000];
static uint32_t log_[BANK3_LOG_SIZE + 1], log_n;
static uint32_t log2_[BANK3_LOG_SIZE + 1], log2_n;	// the pass with RD4 high
static bool rd4, logging;

static bool has_ram(const machine_t *m, uint16_t a)
{
	if (a >= 0x8000 && a < 0xA000)
		return m->ram3 && (!rd4 || m->rd4_ignored);
	return a < 0x4000 || (a < 0x6000 ? m->ram2a : a < 0x8000 ? m->ram2b : false);
}

static void bus_log(uint16_t a, bool read, uint8_t on_pins)
{
	(void)logging;
	if (a >= 0x8000 && a < 0x8000 + BANK3_LOG_BELOW) {
		uint32_t *l = rd4 ? log2_ : log_, *n = rd4 ? &log2_n : &log_n;
		if (*n < BANK3_LOG_SIZE)
			l[*n] = (a & 0x1FFF) | (uint32_t)on_pins << 13 | (uint32_t)read << 23;
		(*n)++;
	}
}

static uint8_t rd(const machine_t *m, uint16_t a)
{
	uint8_t open = a >> 8;
	bool rom = m->rom3 && a >= 0x8000 && a < 0xA000;
	uint8_t v = has_ram(m, a) || rom ? mem[a] : open;
	bus_log(a, true, rom || (has_ram(m, a) && m->visible) ? v : open);
	return v;
}

static void wr(const machine_t *m, uint16_t a, uint8_t v)
{
	rd(m, a);	// STA (zp),Y: the read before the write
	if (has_ram(m, a))
		mem[a] = a >= 0x8000 ? v | m->stuck3 : v;
	bus_log(a, false, v);
}

static void region(const machine_t *m, int r, uint8_t *pass, uint8_t *open)
{
	static const uint8_t base[3] = { 0x40, 0x60, 0x80 }, lo[4] = { 0x00, 0xA5, 0x5A, 0xFF }, hi[4] = { 0x00, 0x0A, 0x13, 0x1B };
	*pass = *open = 0;
	for (int a = 3; a >= 0; a--) {
		uint16_t addr = (uint16_t)((base[r] | hi[a]) << 8 | lo[a]);
		uint8_t old = rd(m, addr);
		if (old == addr >> 8)
			(*open)++;
		for (int p = 0; p < BANK3_PROBE_PATTERNS; p++) {
			wr(m, addr, bank3_probe_pattern[p]);
			if (rd(m, addr) == bank3_probe_pattern[p])
				(*pass)++;
		}
		wr(m, addr, old);
	}
}

static bank3_report_t probe(const machine_t *m)
{
	uint8_t pass[3], open[3], pass_rd4, open_rd4;
	log_n = log2_n = 0;
	for (int i = 0; i < 0x10000; i++)
		mem[i] = (uint8_t)(i * 7 + 3);
	rd4 = false;
	logging = true;
	for (int r = 2; r >= 0; r--)
		region(m, r, &pass[r], &open[r]);
	rd4 = true;
	logging = false;
	region(m, 2, &pass_rd4, &open_rd4);
	rd4 = false;
	// the probe changes nothing
	for (int i = 0; i < 0x10000; i++)
		if ((has_ram(m, (uint16_t)i) || m->rom3) && !(i >= 0x8000 && m->stuck3))
			CHECK(mem[i] == (uint8_t)(i * 7 + 3));
	return (bank3_report_t){ pass[0], pass[1], pass[2], m->ramsiz, open[2], pass_rd4 };
}

static bank3_verdict_t run(const machine_t *m, char *text)
{
	bank3_report_t r = probe(m);
	bank3_view_t v;
	bank3_view_from_log(log_, log_n, &v);
	bank3_verdict_t verdict = bank3_decide(&r, &v);
	if (text) {
		// the line: from the pass with RD4 high (its writes as the cart's pins
		// had them; here all right at the sample point too)
		bank3_view_t high;
		bank3_view_from_log(log2_, log2_n, &high);
		bank3_text(text, &r, &high, high.w_ok, false);
	}
	return verdict;
}

int main(void)
{
	char text[41];

	// 32K: bank 2 there, bank 3 empty: the only "free". 60 bus cycles
	machine_t m32 = { true, true, false, false, 0, 0x80, false, false };
	CHECK(run(&m32, text) == BANK3_FREE);
	CHECK(log_n == BANK3_PROBE_EVENTS && log_n == 60);
	CHECK(strcmp(text, "RAM 16+16+0 S80 32K d0 W16/20 E16") == 0);

	// 48K, the card's reads seen by the cart or not (the 800's data buffer).
	// RD4 high switches the card off: d0
	machine_t m48 = { true, true, true, true, 0, 0xA0, false, false };
	CHECK(run(&m48, text) == BANK3_CARD);
	CHECK(strcmp(text, "RAM 16+16+16 SA0 card d0 W16/20 E16") == 0);
	m48.visible = false;
	CHECK(run(&m48, text) == BANK3_CARD);
	CHECK(strcmp(text, "RAM 16+16+16 SA0 card d0 W16/20 E16") == 0);
	// ... a machine that doesn't (it must): the line shows it, d16
	m48.rd4_ignored = true;
	CHECK(run(&m48, text) == BANK3_CARD);
	CHECK(strcmp(text, "RAM 16+16+16 SA0 card d16 W16/20 E16") == 0);

	// 16K: a gap at $4000
	machine_t m16 = { false, false, false, false, 0, 0x40, false, false };
	CHECK(run(&m16, text) == BANK3_NO_BANK2);
	CHECK(strcmp(text, "RAM 16+0+0 S40 16K d0 W16/20 E16") == 0);

	// 24K (an 8K card in the second slot), 16K + a card in the third slot
	machine_t m24 = { true, false, false, false, 0, 0x60, false, false };
	CHECK(run(&m24, text) == BANK3_ODD);
	CHECK(strncmp(text, "RAM 16+8+0 S60 odd d0", 21) == 0);
	machine_t m16_3 = { false, false, true, false, 0, 0x40, false, false };
	CHECK(run(&m16_3, text) == BANK3_CARD);

	// A cartridge in the 800's right slot: a ROM at $8000-$9FFF. No compare
	// passes and the OS counts 32K, as with an empty slot (so also with a
	// 48K machine's RAM switched off under it). Never "free": its bytes
	// aren't open bus
	machine_t rom = { true, true, false, false, 0, 0x80, true, false };
	CHECK(run(&rom, text) == BANK3_ROM);
	CHECK(strcmp(text, "RAM 16+16+0 S80 32K d0 W16/20 E16") == 0);	// (the line can't tell: the OS counts 32K)
	rom.ram3 = true;	// (the RAM under it: hidden)
	CHECK(run(&rom, NULL) != BANK3_FREE);
	// ... one address of the four that isn't open bus is enough
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t v;
		bank3_view_from_log(log_, log_n, &v);
		r.open3 = 3;
		CHECK(bank3_decide(&r, &v) == BANK3_ROM);
		r.open3 = 4;
		r.pass3_rd4 = 1;	// something answers with RD4 high that didn't with it low
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
	}

	// a bad card in bank 3 (a bit stuck): some compares pass
	machine_t bad = { true, true, true, true, 0x01, 0x80, false, false };
	CHECK(run(&bad, text) == BANK3_ODD);

	// the probe says 32K, the OS doesn't
	machine_t os = m32;
	os.ramsiz = 0xA0;
	CHECK(run(&os, NULL) == BANK3_ODD);
	os.ramsiz = 0x40;
	CHECK(run(&os, NULL) == BANK3_ODD);

	// the 6502 read no RAM in bank 3, but the cart saw the patterns on the
	// bus in its compare reads: something drives it. Never "free"
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t v;
		for (uint32_t i = 1; i < log_n; i++)
			if (BANK3_EV_READ(log_[i]) && !BANK3_EV_READ(log_[i - 1]))
				log_[i] = (log_[i] & ~(0xFFu << 13)) | (log_[i - 1] & (0xFFu << 13));
		bank3_view_from_log(log_, log_n, &v);
		CHECK(v.r_match == 16 && v.r_cmp == 16);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		// ... in one read only (the log: R, R W R, ...: the first compare read is [3])
		probe(&m32);
		log_[3] = (log_[3] & ~(0xFFu << 13)) | (log_[2] & (0xFFu << 13));
		bank3_view_from_log(log_, log_n, &v);
		CHECK(v.r_match == 1);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
	}

	// the Pico's view must be whole: nothing logged, a cycle missed, one too
	// many, the probe without its reads before the writes (40 cycles: what
	// the first version of this file took for the whole of it), a write
	// latched wrong, the log overrun. The line then ends in "!"
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t v;
		bank3_view_from_log(log_, log_n, &v);
		CHECK(bank3_view_whole(&v));
		bank3_view_from_log(log_, 0, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		bank3_text(text, &r, &v, 0, false);	// (a pass it saw nothing of: W0/0, and the "!")
		CHECK(strcmp(text, "RAM 16+16+0 S80 32K d0 W0/0 E0!") == 0);
		bank3_view_from_log(log_, log_n - 1, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		log_[log_n] = log_[log_n - 1];
		bank3_view_from_log(log_, log_n + 1, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		bank3_view_from_log(log_, 40, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		bank3_view_from_log(log_, 5000, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		log_[2] ^= 1u << 13;	// the first pattern write's bit 0
		bank3_view_from_log(log_, log_n, &v);
		CHECK(v.w_ok == 15 && v.w_bad == 1);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		probe(&m32);
		log_[2] ^= 1;			// ... its address
		bank3_view_from_log(log_, log_n, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
	}

	// the switch (key K): only "free" can be on, and the lines say so; not
	// after the bus timing scan has run again
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t v;
		bank3_view_from_log(log_, log_n, &v);
		bank3_view_t high;
		bank3_view_from_log(log2_, log2_n, &high);
		bank3_text(text, &r, &high, 3, true);
		CHECK(strcmp(text, "RAM 16+16+0 S80 ON d0 W16/20 E3") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_FREE, true, false), "48K: ON  cart RAM at $8000-$BFFF") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_FREE, false, false), "48K: off") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_FREE, false, true), "48K: no, bus rescanned: power off/on") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_ROM, false, false), "48K: no, ROM at $8000 (right slot?)") == 0);
		for (int verdict = BANK3_UNKNOWN; verdict <= BANK3_ROM; verdict++) {
			CHECK(strlen(bank3_switch_text((bank3_verdict_t)verdict, false, true)) <= 40);
			CHECK(strncmp(bank3_switch_text((bank3_verdict_t)verdict, false, true), "48K: no", 7) == 0);
			if (verdict != BANK3_FREE)
				CHECK(strncmp(bank3_switch_text((bank3_verdict_t)verdict, false, false), "48K: no", 7) == 0);
		}
	}

	// the line fits the menu's row whatever the numbers
	{
		bank3_report_t r = { 9, 9, 9, 0xFF, 4, 16 };
		bank3_view_t v = { 0xFFFF, 64, 64, 64, 64, 64, 64 };
		bank3_text(text, &r, &v, 64, false);
		CHECK(strlen(text) <= 40);
	}

	if (failures) {
		printf("test_bank3: %d FAILED\n", failures);
		return 1;
	}
	printf("test_bank3: PASS\n");
	return 0;
}
