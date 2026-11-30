/*
 * Host-side tests for bank3.h: the verdict on what RAM a 400/800 has, from
 * the menu's probe report and the Pico's log of the probe's bus cycles.
 *
 * The probe is modelled here as the menu runs it (A8PicoCart.asm,
 * do_ram_probe: per address a read, four patterns written and compared, the
 * old byte written back) on machines with and without RAM in each region; a
 * cycle nothing answers reads the address's high byte (the last byte on the
 * bus). The log is what the cart's pins would show: on an 800 the data
 * buffer may or may not show the cart a RAM card's bytes ("visible").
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
} machine_t;

static uint8_t mem[0x10000];
static uint32_t log_[BANK3_LOG_SIZE + 1], log_n;

static bool has_ram(const machine_t *m, uint16_t a)
{
	return a < 0x4000 || (a < 0x6000 ? m->ram2a : a < 0x8000 ? m->ram2b : a < 0xA000 ? m->ram3 : false);
}

static void bus_log(uint16_t a, bool read, uint8_t on_pins)
{
	if (a >= 0x8000 && a < 0x8000 + BANK3_LOG_BELOW) {
		if (log_n < BANK3_LOG_SIZE)
			log_[log_n] = (a & 0x1FFF) | (uint32_t)on_pins << 13 | (uint32_t)read << 23;
		log_n++;
	}
}

static uint8_t rd(const machine_t *m, uint16_t a)
{
	uint8_t open = a >> 8;
	uint8_t v = has_ram(m, a) ? mem[a] : open;
	bus_log(a, true, has_ram(m, a) && m->visible ? v : open);
	return v;
}

static void wr(const machine_t *m, uint16_t a, uint8_t v)
{
	if (has_ram(m, a))
		mem[a] = a >= 0x8000 ? v | m->stuck3 : v;
	bus_log(a, false, v);
}

static bank3_report_t probe(const machine_t *m)
{
	static const uint8_t base[3] = { 0x40, 0x60, 0x80 }, lo[4] = { 0x00, 0xA5, 0x5A, 0xFF }, hi[4] = { 0x00, 0x0A, 0x13, 0x1B };
	uint8_t pass[3];
	log_n = 0;
	for (int i = 0; i < 0x10000; i++)
		mem[i] = (uint8_t)(i * 7 + 3);
	for (int r = 2; r >= 0; r--) {
		pass[r] = 0;
		for (int a = 3; a >= 0; a--) {
			uint16_t addr = (uint16_t)((base[r] | hi[a]) << 8 | lo[a]);
			uint8_t old = rd(m, addr);
			for (int p = 0; p < BANK3_PROBE_PATTERNS; p++) {
				wr(m, addr, bank3_probe_pattern[p]);
				if (rd(m, addr) == bank3_probe_pattern[p])
					pass[r]++;
			}
			wr(m, addr, old);
		}
	}
	// the probe changes nothing
	for (int i = 0; i < 0x10000; i++)
		if (has_ram(m, (uint16_t)i) && !(i >= 0x8000 && m->stuck3))
			CHECK(mem[i] == (uint8_t)(i * 7 + 3));
	return (bank3_report_t){ pass[0], pass[1], pass[2], m->ramsiz };
}

static bank3_verdict_t run(const machine_t *m, char *text)
{
	bank3_report_t r = probe(m);
	bank3_view_t v;
	bank3_view_from_log(log_, log_n, &v);
	bank3_verdict_t verdict = bank3_decide(&r, &v);
	if (text)
		bank3_text(text, &r, &v, verdict, false);
	return verdict;
}

int main(void)
{
	char text[41];

	// 32K: bank 2 there, bank 3 empty: the only "free"
	machine_t m32 = { true, true, false, false, 0, 0x80 };
	CHECK(run(&m32, text) == BANK3_FREE);
	CHECK(strcmp(text, "RAM 16+16+0 S80 b3:free w16/20 r0/16") == 0);

	// 48K, the card's reads seen by the cart or not (the 800's data buffer)
	machine_t m48 = { true, true, true, true, 0, 0xA0 };
	CHECK(run(&m48, text) == BANK3_CARD);
	CHECK(strcmp(text, "RAM 16+16+16 SA0 b3:card w16/20 r16/16") == 0);
	m48.visible = false;
	CHECK(run(&m48, text) == BANK3_CARD);
	CHECK(strcmp(text, "RAM 16+16+16 SA0 b3:card w16/20 r0/16") == 0);

	// 16K: a gap at $4000
	machine_t m16 = { false, false, false, false, 0, 0x40 };
	CHECK(run(&m16, text) == BANK3_NO_BANK2);
	CHECK(strcmp(text, "RAM 16+0+0 S40 b3:16K w16/20 r0/16") == 0);

	// 24K (an 8K card in the second slot), 16K + a card in the third slot
	machine_t m24 = { true, false, false, false, 0, 0x60 };
	CHECK(run(&m24, text) == BANK3_ODD);
	CHECK(strncmp(text, "RAM 16+8+0 S60 b3:odd", 21) == 0);
	machine_t m16_3 = { false, false, true, false, 0, 0x40 };
	CHECK(run(&m16_3, text) == BANK3_CARD);

	// a bad card in bank 3 (a bit stuck): no compare passes, or some. With
	// the OS counting 32K and nothing seen on the bus, "no compare passes"
	// can't be told from an empty slot by the probe alone: that is what the
	// machine's own RAM disable (RD4/RD5 high) is for
	machine_t bad = { true, true, true, false, 0x01, 0x80 };
	bank3_verdict_t v_bad = run(&bad, text);
	CHECK(v_bad == BANK3_FREE || v_bad == BANK3_ODD);
	// ... but if the cart's pins show the card's bytes, never "free"
	bad.visible = true;
	CHECK(run(&bad, text) == BANK3_ODD);

	// the probe says 32K, the OS doesn't
	machine_t os = m32;
	os.ramsiz = 0xA0;
	CHECK(run(&os, NULL) == BANK3_ODD);
	os.ramsiz = 0x40;
	CHECK(run(&os, NULL) == BANK3_ODD);

	// the 6502 read no RAM in bank 3, but the cart saw the patterns on the
	// bus in its reads: something drives it. Never "free"
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t v;
		for (uint32_t i = 1; i < log_n; i++)
			if (BANK3_EV_READ(log_[i]) && !BANK3_EV_READ(log_[i - 1]))
				log_[i] = (log_[i] & ~(0xFFu << 13)) | (log_[i - 1] & (0xFFu << 13));
		bank3_view_from_log(log_, log_n, &v);
		CHECK(v.r_match == 16 && v.r_cmp == 16);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		// ... in one read only
		probe(&m32);
		log_[2] = (log_[2] & ~(0xFFu << 13)) | (log_[1] & (0xFFu << 13));
		bank3_view_from_log(log_, log_n, &v);
		CHECK(v.r_match == 1);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
	}

	// the Pico's view must be whole: nothing logged, a cycle missed, one too
	// many, a write latched wrong, the log overrun
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t v;
		bank3_view_from_log(log_, log_n, &v);
		CHECK(bank3_view_whole(&v));
		bank3_view_from_log(log_, 0, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		bank3_view_from_log(log_, log_n - 1, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		log_[log_n] = log_[log_n - 1];
		bank3_view_from_log(log_, log_n + 1, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		bank3_view_from_log(log_, 5000, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		log_[1] ^= 1u << 13;	// the first pattern write's bit 0
		bank3_view_from_log(log_, log_n, &v);
		CHECK(v.w_ok == 15 && v.w_bad == 1);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
		probe(&m32);
		log_[1] ^= 1;			// ... its address
		bank3_view_from_log(log_, log_n, &v);
		CHECK(bank3_decide(&r, &v) == BANK3_ODD);
	}

	// the switch (key K): only "free" can be on, and the lines say so
	{
		bank3_report_t r = probe(&m32);
		bank3_view_t v;
		bank3_view_from_log(log_, log_n, &v);
		bank3_text(text, &r, &v, BANK3_FREE, true);
		CHECK(strcmp(text, "RAM 16+16+0 S80 b3:ON w16/20 r0/16") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_FREE, true), "48K: ON  cart RAM at $8000-$BFFF") == 0);
		CHECK(strcmp(bank3_switch_text(BANK3_FREE, false), "48K: off") == 0);
		for (int verdict = BANK3_UNKNOWN; verdict <= BANK3_NOT_800; verdict++) {
			CHECK(strlen(bank3_switch_text((bank3_verdict_t)verdict, false)) <= 40);
			if (verdict != BANK3_FREE)
				CHECK(strncmp(bank3_switch_text((bank3_verdict_t)verdict, false), "48K: no", 7) == 0);
		}
	}

	// the line fits the menu's row whatever the numbers
	{
		bank3_report_t r = { 9, 9, 9, 0xFF };
		bank3_view_t v = { 0xFFFF, 64, 64, 64, 64, 64, 64 };
		bank3_text(text, &r, &v, BANK3_NOT_800, false);
		CHECK(strlen(text) <= 40);
	}

	if (failures) {
		printf("test_bank3: %d FAILED\n", failures);
		return 1;
	}
	printf("test_bank3: PASS\n");
	return 0;
}
