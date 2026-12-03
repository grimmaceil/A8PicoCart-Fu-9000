/*
 * Host-side tests for bus_timing.h (the pin S classification used to pick
 * XL/XE PHI2 timing or 400/800 RASTIME timing).
 *
 * Build and run (Linux/WSL):  ./tests/run_tests.sh
 *
 * Numbers are core clock cycles at the 295.2MHz the cart runs at
 * (1 cycle = 3.388ns). An NTSC bus cycle is 558.7ns = ~165 cycles, PAL 564ns = ~166.
 */
#include <stdio.h>
#include <stdlib.h>
#include "bus_timing.h"

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void test_xl_phi2_is_not_ras(void)
{
	// XL/XE: pin S is PHI2, low for half the cycle
	bus_timing_t t = bus_timing_classify(82, 165);
	CHECK(!t.ras_mode);
}

static void test_400_800_rastime_is_ras_ntsc(void)
{
	// stock 400/800: pin S low ~100ns (30 cycles) after PHI2 falls, period 165
	bus_timing_t t = bus_timing_classify(30, 165);
	CHECK(t.ras_mode);
	// half a cycle (82) less a 30 cycle lead: the firmware sees the fall
	// ~30ns late and its delay loop overshoots, so this samples ~50ns before
	// PHI2 rises, giving the same PHI2-to-data timing as the XL/XE code
	CHECK(t.sample_delay == 52);
}

static void test_400_800_rastime_is_ras_pal(void)
{
	bus_timing_t t = bus_timing_classify(30, 166);
	CHECK(t.ras_mode);
	CHECK(t.sample_delay == 53);
}

static void test_delay_line_tolerance(void)
{
	// LC delay line between ~60ns and ~140ns: still RAS, same sample point
	bus_timing_t lo = bus_timing_classify(18, 165);
	bus_timing_t hi = bus_timing_classify(41, 165);
	CHECK(lo.ras_mode && lo.sample_delay == 52);
	CHECK(hi.ras_mode && hi.sample_delay == 52);
}

static void test_sample_point_inside_pin_s_high_window(void)
{
	// the sample must land after pin S rises again and before it next falls
	for (uint32_t low = 10; low <= 54; low++) {
		bus_timing_t t = bus_timing_classify(low, 165);
		if (!t.ras_mode) continue;
		// at least 10 cycles after pin S rises again: the loops need pin S
		// high at the sample to find the end of the cycle
		CHECK(t.sample_delay >= low + 10);
		CHECK(t.sample_delay < 165);
	}
}

static void test_long_rastime_low_moves_sample_after_rise(void)
{
	// a slow delay line (RASTIME low 160ns = 47 cycles) still samples after
	// pin S has risen again
	bus_timing_t t = bus_timing_classify(47, 165);
	CHECK(t.ras_mode);
	CHECK(t.sample_delay == 57);
}

static void test_phi2_mod_machine_is_not_ras(void)
{
	// a 400/800 with the PHI2-on-pin-S mod looks like an XL: slightly
	// asymmetric PHI2 must still be treated as PHI2
	CHECK(!bus_timing_classify(71, 165).ras_mode);
	CHECK(!bus_timing_classify(94, 165).ras_mode);
}

static void test_no_clock_falls_back_to_xl(void)
{
	// no measurement (pin S not toggling): keep the original XL/XE behaviour
	CHECK(!bus_timing_classify(0, 0).ras_mode);
	CHECK(!bus_timing_classify(25, 0).ras_mode);
	CHECK(!bus_timing_classify(0, 165).ras_mode);
}

static void test_implausible_period_falls_back_to_xl(void)
{
	// a "period" far from the Atari's ~560ns means we measured noise
	CHECK(!bus_timing_classify(12, 47).ras_mode);	// 160ns
	CHECK(!bus_timing_classify(118, 708).ras_mode);	// 2.4us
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
	if (failures) {
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("all bus_timing tests passed\n");
	return 0;
}
