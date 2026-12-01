/*
 * Host-side tests for bank3.h: the verdict on what RAM a 400/800 has, from
 * the menu's probe report and the Pico's log of the probe's pass with RD4
 * held high.
 *
 * The probe is modelled here as the 6502 runs it (A8PicoCart.asm,
 * do_ram_probe): per address a read, four patterns written and compared,
 * the old byte written back, and before each write the read of the same
 * address that STA (zp),Y makes (15 bus cycles per address, 60 in bank 3);
 * then bank 3 again with RD4 held high, which is the pass the Pico logs.
 * The machines are modelled on the user's 800 (2026-11-30): with RD4 high a
 * card in the third slot is switched off and the cart's pins show the
 * 6502's writes; a cycle nothing answers reads as nothing in particular
 * (here: a byte that is none of the patterns).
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
	uint8_t stuck3;				// bank 3's RAM has these bits stuck at 1 (a bad card)
	uint8_t ramsiz;
	bool rom3;					// a ROM at $8000-$9FFF (a right slot cartridge)
	bool rd4_ignored;			// the RAM at $8000 is not switched off by RD4 (it must be)
	bool writes_hidden;			// the cart's pins don't show the 6502's writes (they must, with RD4 high)
	bool upper_deaf;			// the cart sees no writes at $A000-$BFFF
} machine_t;

static uint8_t mem[0x10000];
static uint32_t log_[BANK3_LOG_SIZE + 1], log_n;	// the pass with RD4 high
static uint32_t log5_[BANK3_LOG_SIZE + 1], log5_n;	// the writes at $A000-$BFFF
static bool rd4;

static bool has_ram(const machine_t *m, uint16_t a)
{
	if (a >= 0x8000 && a < 0xA000)
		return m->ram3 && (!rd4 || m->rd4_ignored);
	return a < 0x4000 || (a < 0x6000 ? m->ram2a : a < 0x8000 ? m->ram2b : false);	// ($A000 up: the menu's ROM)
}

static void bus_log(uint16_t a, bool read, uint8_t on_pins)
{
	if (rd4 && a >= 0x8000 && a < 0x8000 + BANK3_LOG_BELOW) {
		if (log_n < BANK3_LOG_SIZE)
			log_[log_n] = (a & 0x1FFF) | (uint32_t)on_pins << 13 | (uint32_t)read << 23;
		log_n++;
	}
}

static uint8_t rd(const machine_t *m, uint16_t a)
{
	uint8_t open = 0x3C ^ (uint8_t)a;	// (nothing in particular: not the high byte, not a pattern)
	bool rom = m->rom3 && a >= 0x8000 && a < 0xA000;
	uint8_t v = has_ram(m, a) || rom ? mem[a] : open;
	bus_log(a, true, v);
	return v;
}

static void wr(const machine_t *m, uint16_t a, uint8_t v)
{
	rd(m, a);	// STA (zp),Y: the read before the write
	if (has_ram(m, a))
		mem[a] = a >= 0x8000 ? v | m->stuck3 : v;
	bus_log(a, false, m->writes_hidden ? (uint8_t)~v : v);
	if (a >= 0xA000 && a < 0xC000 && !m->upper_deaf) {
		if (log5_n < BANK3_LOG_SIZE)
			log5_[log5_n] = (a & 0x1FFF) | (uint32_t)v << 13;
		log5_n++;
	}
}

static uint8_t region(const machine_t *m, int r)
{
	static const uint8_t base[4] = { 0x40, 0x60, 0x80, 0xA0 }, lo[4] = { 0x00, 0xA5, 0x5A, 0xFF }, hi[4] = { 0x00, 0x0A, 0x13, 0x1B };
	uint8_t pass = 0;
	for (int a = 3; a >= 0; a--) {
		uint16_t addr = (uint16_t)((base[r] | hi[a]) << 8 | lo[a]);
		uint8_t old = rd(m, addr);
		for (int p = 0; p < BANK3_PROBE_PATTERNS; p++) {
			wr(m, addr, bank3_probe_pattern[p]);
			if (rd(m, addr) == bank3_probe_pattern[p])
				pass++;
		}
		wr(m, addr, old);
	}
	return pass;
}

static bank3_report_t probe(const machine_t *m)
{
	uint8_t pass[3], pass_rd4;
	log_n = log5_n = 0;
	for (int i = 0; i < 0x10000; i++)
		mem[i] = (uint8_t)(i * 7 + 3);
	rd4 = false;
	for (int r = 2; r >= 0; r--)
		pass[r] = region(m, r);
	rd4 = true;
	pass_rd4 = region(m, 2);
	rd4 = false;
	region(m, 3);	// the menu's ROM is there: the writes change nothing
	// the probe changes nothing
	for (int i = 0; i < 0x10000; i++)
		if ((has_ram(m, (uint16_t)i) || m->rom3) && !(i >= 0x8000 && m->stuck3))
			CHECK(mem[i] == (uint8_t)(i * 7 + 3));
	return (bank3_report_t){ pass[0], pass[1], pass[2], m->ramsiz, 0, pass_rd4 };
}

static const bank3_view_t *upper_view(void)
{
	static bank3_view_t v;
	bank3_view_from_log(log5_, log5_n, &v);
	return &v;
}

static bank3_verdict_t run(const machine_t *m, char *text)
{
	bank3_report_t r = probe(m);
	bank3_view_t high;
	bank3_view_from_log(log_, log_n, &high);
	bank3_verdict_t verdict = bank3_decide(&r, &high, upper_view());
	if (text)
		bank3_text(text, &r, &high, upper_view(), verdict, false, false);
	return verdict;
}

int main(void)
{
	char text[41];

	// 32K: the user's 800 with the third card out: the only "free"
	machine_t m32 = { .ram2a = true, .ram2b = true, .ramsiz = 0x80 };
	CHECK(run(&m32, text) == BANK3_FREE);
	CHECK(log_n == BANK3_PROBE_EVENTS && log_n == 60);
	CHECK(strcmp(text, "RAM 16+16+0 S80 free d0 W16+16 r0") == 0);

	// 48K: its three cards in. RD4 high switches the card off (d0), and the
	// cart has the writes (W16)
	machine_t m48 = { .ram2a = true, .ram2b = true, .ram3 = true, .ramsiz = 0xA0 };
	CHECK(run(&m48, text) == BANK3_CARD);
	CHECK(strcmp(text, "RAM 16+16+16 SA0 card d0 W16+16 r0") == 0);
	// ... a machine that doesn't switch it off: the line shows it, d16
	m48.rd4_ignored = true;
	CHECK(run(&m48, text) == BANK3_CARD);
	CHECK(strcmp(text, "RAM 16+16+16 SA0 card d16 W16+16 r0") == 0);

	// 16K: a gap at $4000
	machine_t m16 = { .ramsiz = 0x40 };
	CHECK(run(&m16, text) == BANK3_NO_BANK2);
	CHECK(strcmp(text, "RAM 16+0+0 S40 16K d0 W16+16 r0") == 0);

	// 24K (an 8K card in the second slot), 16K + a card in the third slot
	machine_t m24 = { .ram2a = true, .ramsiz = 0x60 };
	CHECK(run(&m24, text) == BANK3_ODD);
	CHECK(strcmp(text, "RAM 16+8+0 S60 odd d0 W16+16 r0") == 0);
	machine_t m16_3 = { .ram3 = true, .ramsiz = 0x40 };
	CHECK(run(&m16_3, text) == BANK3_CARD);

	// Every part of "free" is needed. The OS doesn't count 32K:
	machine_t os = m32;
	os.ramsiz = 0xA0;
	CHECK(run(&os, text) == BANK3_ODD);
	CHECK(strcmp(text, "RAM 16+16+0 SA0 odd d0 W16+16 r0") == 0);
	os.ramsiz = 0x40;
	CHECK(run(&os, NULL) == BANK3_ODD);
	// a bad card in bank 3 (a bit stuck): some compares pass
	machine_t bad = { .ram2a = true, .ram2b = true, .ram3 = true, .stuck3 = 0x01, .ramsiz = 0x80 };
	CHECK(run(&bad, NULL) == BANK3_ODD);
	// something answers with RD4 high that didn't with it low
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t high;
		bank3_view_from_log(log_, log_n, &high);
		r.pass3_rd4 = 1;
		CHECK(bank3_decide(&r, &high, upper_view()) == BANK3_ODD);
		bank3_text(text, &r, &high, upper_view(), BANK3_ODD, false, false);
		CHECK(strcmp(text, "RAM 16+16+0 S80 odd d1 W16+16 r0") == 0);
	}
	// the cart doesn't get the 6502's writes with RD4 high (it must: W16)
	machine_t deaf = m32;
	deaf.writes_hidden = true;
	CHECK(run(&deaf, text) == BANK3_ODD);
	CHECK(strcmp(text, "RAM 16+16+0 S80 odd d0 W0+16 r0") == 0);
	// ... or not its writes at $A000-$BFFF
	deaf = m32;
	deaf.upper_deaf = true;
	CHECK(run(&deaf, text) == BANK3_ODD);
	CHECK(strcmp(text, "RAM 16+16+0 S80 odd d0 W16+0! r0") == 0);
	// ... or not all of the pass: nothing logged, a cycle missed, one too
	// many, the pass without the reads before its writes (40 cycles), a
	// write latched wrong, an address wrong, the log overrun. "!" in the line
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t v;
		bank3_view_from_log(log_, log_n, &v);
		CHECK(bank3_view_whole(&v));
		bank3_view_from_log(log_, 0, &v);
		CHECK(bank3_decide(&r, &v, upper_view()) == BANK3_ODD);
		bank3_text(text, &r, &v, upper_view(), BANK3_ODD, false, false);
		CHECK(strcmp(text, "RAM 16+16+0 S80 odd d0 W0+16! r0") == 0);
		bank3_view_from_log(log_, log_n - 1, &v);
		CHECK(bank3_decide(&r, &v, upper_view()) == BANK3_ODD);
		log_[log_n] = log_[log_n - 1];
		bank3_view_from_log(log_, log_n + 1, &v);
		CHECK(bank3_decide(&r, &v, upper_view()) == BANK3_ODD);
		bank3_view_from_log(log_, 40, &v);
		CHECK(bank3_decide(&r, &v, upper_view()) == BANK3_ODD);
		bank3_view_from_log(log_, 5000, &v);
		CHECK(bank3_decide(&r, &v, upper_view()) == BANK3_ODD);
		log_[2] ^= 1u << 13;	// the first pattern write's bit 0 (the log: R, R W R, ...)
		bank3_view_from_log(log_, log_n, &v);
		CHECK(v.w_ok == 15 && v.w_bad == 1);
		CHECK(bank3_decide(&r, &v, upper_view()) == BANK3_ODD);
		probe(&m32);
		log_[2] ^= 1;			// ... its address
		bank3_view_from_log(log_, log_n, &v);
		CHECK(bank3_decide(&r, &v, upper_view()) == BANK3_ODD);
	}

	// What the verdict can't see: a cartridge in the 800's right slot, a ROM
	// at $8000-$9FFF. No compare passes, the OS counts 32K, the cart has the
	// writes: "free". The right slot must be empty, by rule (the port notes)
	machine_t rom = { .ram2a = true, .ram2b = true, .ramsiz = 0x80, .rom3 = true };
	CHECK(run(&rom, NULL) == BANK3_FREE);

	// ... unless the Pico read RD4 high at its start (a cartridge there ties
	// it to +5V): the firmware then makes "free" the verdict BANK3_ROM
	{
		bank3_report_t r = probe(&rom);
		bank3_view_t high;
		bank3_view_from_log(log_, log_n, &high);
		bank3_text(text, &r, &high, upper_view(), BANK3_ROM, false, true);
		CHECK(strcmp(text, "RAM 16+16+0 S80 right d0 W16+16 r1") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_ROM, false, false), "48K: no, right slot cartridge") == 0);
	}

	// the switch (key K): only "free" can be on, and the lines say so; not
	// after the bus timing scan has run again
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t high;
		bank3_view_from_log(log_, log_n, &high);
		bank3_text(text, &r, &high, upper_view(), BANK3_FREE, true, false);
		CHECK(strcmp(text, "RAM 16+16+0 S80 ON d0 W16+16 r0") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_FREE, true, false), "48K: ON  cart RAM at $8000-$BFFF") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_FREE, false, false), "48K: off") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_FREE, false, true), "48K: no, bus rescanned: power off/on") == 0);
		// ... nor at a sample point later than ATR mode's loop keeps up with
		// (BANK3_DELAY_MAX: 57, from the bus simulation at the 800's pin S)
		CHECK(bank3_delay_ok(53) && bank3_delay_ok(57) && !bank3_delay_ok(58) && !bank3_delay_ok(1000));
		bank3_late_text(text, 58);
		CHECK(strcmp(text, "48K: no, bus sample point 58 > 57") == 0);
		bank3_late_text(text, 0xFFFFFFFFu);
		CHECK(strlen(text) <= 40 && strncmp(text, "48K: no", 7) == 0);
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
		bank3_text(text, &r, &v, upper_view(), BANK3_NOT_800, false, true);
		CHECK(strlen(text) <= 40);
	}

	if (failures) {
		printf("test_bank3: %d FAILED\n", failures);
		return 1;
	}
	printf("test_bank3: PASS\n");
	return 0;
}
