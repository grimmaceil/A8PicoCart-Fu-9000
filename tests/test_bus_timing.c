/*
 * Host-side tests for bus_timing.h (the pin S classification used to pick
 * XL/XE PHI2 timing or 400/800 RASTIME timing).
 *
 * Build and run (Linux/WSL):  ./tests/run_tests.sh
 *
 * Numbers are core clock cycles at the 250MHz the cart runs at
 * (1 cycle = 4ns). An NTSC bus cycle is 558.7ns = ~140 cycles, PAL 564ns = ~141.
 */
#include <stdio.h>
#include <stdlib.h>
#include "bus_timing.h"

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void test_xl_phi2_is_not_ras(void)
{
	// XL/XE: pin S is PHI2, low for half the cycle
	bus_timing_t t = bus_timing_classify(70, 140);
	CHECK(!t.ras_mode);
}

static void test_400_800_rastime_is_ras_ntsc(void)
{
	// stock 400/800: pin S low ~100ns (25 cycles) after PHI2 falls, period 140
	bus_timing_t t = bus_timing_classify(25, 140);
	CHECK(t.ras_mode);
	// half a cycle (70) less a 25 cycle lead: the firmware sees the fall
	// ~30ns late and its delay loop overshoots, so this samples ~50ns before
	// PHI2 rises, giving the same PHI2-to-data timing as the XL/XE code
	CHECK(t.sample_delay == 45);
}

static void test_400_800_rastime_is_ras_pal(void)
{
	bus_timing_t t = bus_timing_classify(25, 141);
	CHECK(t.ras_mode);
	CHECK(t.sample_delay == 45);
}

static void test_delay_line_tolerance(void)
{
	// LC delay line between ~60ns and ~140ns: still RAS, same sample point
	bus_timing_t lo = bus_timing_classify(15, 140);
	bus_timing_t hi = bus_timing_classify(35, 140);
	CHECK(lo.ras_mode && lo.sample_delay == 45);
	CHECK(hi.ras_mode && hi.sample_delay == 45);
}

static void test_sample_point_inside_pin_s_high_window(void)
{
	// the sample must land after pin S rises again and before it next falls
	for (uint32_t low = 10; low <= 45; low++) {
		bus_timing_t t = bus_timing_classify(low, 140);
		if (!t.ras_mode) continue;
		// at least 8 cycles after pin S rises again: the loops need pin S
		// high at the sample to find the end of the cycle
		CHECK(t.sample_delay >= low + 8);
		CHECK(t.sample_delay < 140);
	}
}

static void test_long_rastime_low_moves_sample_after_rise(void)
{
	// a slow delay line (RASTIME low 160ns = 40 cycles) still samples after
	// pin S has risen again
	bus_timing_t t = bus_timing_classify(40, 140);
	CHECK(t.ras_mode);
	CHECK(t.sample_delay == 48);
}

static void test_phi2_mod_machine_is_not_ras(void)
{
	// a 400/800 with the PHI2-on-pin-S mod looks like an XL: slightly
	// asymmetric PHI2 must still be treated as PHI2
	CHECK(!bus_timing_classify(60, 140).ras_mode);
	CHECK(!bus_timing_classify(80, 140).ras_mode);
}

static void test_no_clock_falls_back_to_xl(void)
{
	// no measurement (pin S not toggling): keep the original XL/XE behaviour
	CHECK(!bus_timing_classify(0, 0).ras_mode);
	CHECK(!bus_timing_classify(25, 0).ras_mode);
	CHECK(!bus_timing_classify(0, 140).ras_mode);
}

static void test_implausible_period_falls_back_to_xl(void)
{
	// a "period" far from the Atari's ~560ns means we measured noise
	CHECK(!bus_timing_classify(10, 40).ras_mode);	// 160ns
	CHECK(!bus_timing_classify(100, 600).ras_mode);	// 2.4us
}

// ---- the scan's sample point, kept through the cart's button ----

static void test_keep_round_trip(void)
{
	// the user's 800: low 37, period 138; the scan chose 56; it tries 45-83
	bus_keep_t k;
	bus_keep_set(&k, 37, 138, 56);
	CHECK(bus_keep_get(&k, 37, 138, 45, 83) == 56);
	// the measurement moves a little from one run to the next
	CHECK(bus_keep_get(&k, 36, 139, 44, 84) == 56);
	CHECK(bus_keep_get(&k, 40, 136, 48, 81) == 56);
	// the ends of what the scan tries
	CHECK(bus_keep_get(&k, 37, 138, 56, 83) == 56);
	CHECK(bus_keep_get(&k, 37, 138, 45, 56) == 56);
}

static void test_keep_needs_the_same_machine(void)
{
	bus_keep_t k;
	bus_keep_set(&k, 37, 138, 56);
	CHECK(bus_keep_get(&k, 37, 141, 45, 86) == 0);	// another period (PAL)
	CHECK(bus_keep_get(&k, 37, 135, 45, 80) == 0);
	CHECK(bus_keep_get(&k, 25, 138, 44, 83) == 0);	// another delay line
	CHECK(bus_keep_get(&k, 41, 138, 49, 83) == 0);
	CHECK(bus_keep_get(&k, 69, 138, 45, 83) == 0);	// an XL/XE now (PHI2)
	CHECK(bus_keep_get(&k, 0, 0, 45, 83) == 0);		// no clock
	// a delay the scan couldn't choose now
	CHECK(bus_keep_get(&k, 37, 138, 58, 83) == 0);
	CHECK(bus_keep_get(&k, 37, 138, 45, 54) == 0);
}

static void test_keep_rejects_what_it_didnt_write(void)
{
	bus_keep_t k;
	// RAM as a power-on may leave it
	static const uint32_t fill[] = { 0, 0xFFFFFFFFu, 0x55555555u, 0xAAAAAAAAu, 0xDEADBEEFu };
	for (unsigned i = 0; i < sizeof(fill) / sizeof(fill[0]); i++) {
		k.magic = k.low = k.period = k.delay = k.check = fill[i];
		CHECK(bus_keep_get(&k, 37, 138, 45, 83) == 0);
	}
	// each field changed by one bit
	for (unsigned word = 0; word < 5; word++)
		for (unsigned bit = 0; bit < 32; bit++) {
			bus_keep_set(&k, 37, 138, 56);
			((uint32_t *)&k)[word] ^= 1u << bit;
			CHECK(bus_keep_get(&k, 37, 138, 45, 83) == 0);
		}
	// the magic alone isn't enough
	bus_keep_clear(&k);
	k.magic = BUS_KEEP_MAGIC; k.low = 37; k.period = 138; k.delay = 56;
	CHECK(bus_keep_get(&k, 37, 138, 45, 83) == 0);
	bus_keep_set(&k, 37, 138, 56);
	bus_keep_clear(&k);
	CHECK(bus_keep_get(&k, 37, 138, 45, 83) == 0);
	// a delay of 0 is "nothing"
	bus_keep_set(&k, 37, 138, 0);
	CHECK(bus_keep_get(&k, 37, 138, 0, 83) == 0);
}

int main(void)
{
	test_xl_phi2_is_not_ras();
	test_400_800_rastime_is_ras_ntsc();
	test_400_800_rastime_is_ras_pal();
	test_delay_line_tolerance();
	test_sample_point_inside_pin_s_high_window();
	test_long_rastime_low_moves_sample_after_rise();
	test_phi2_mod_machine_is_not_ras();
	test_no_clock_falls_back_to_xl();
	test_implausible_period_falls_back_to_xl();
	test_keep_round_trip();
	test_keep_needs_the_same_machine();
	test_keep_rejects_what_it_didnt_write();
	if (failures) {
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("all bus_timing tests passed\n");
	return 0;
}
