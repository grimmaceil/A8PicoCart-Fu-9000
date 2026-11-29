/*
 * Host-side tests for flash_verdict.h: what the flash read measurement (USB
 * serial 'M', big carts phase 0) makes of its results, by the decision table
 * in docs/400-800-PORT.md.
 *
 * Build and run (Linux/WSL):  ./tests/run_tests.sh
 *
 * The tables are made by hand: a method clean at divider 2 for a range of
 * clocks and RX delays, with the slowest path there in ns. The address
 * sample point is then 479 - path ns: 210 or later (good) for a path of
 * 269ns or less, 180 or later (marginal) for 299ns or less.
 */
#include <stdio.h>
#include <string.h>
#include "flash_verdict.h"

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

enum { C200, C216, C232, C250, C266, C280 };

// method m clean at divider 2 at clocks c0-c1 and delays d0-d1 (sweep,
// path and stress), its slowest path path_ns there
static void clean(fm_table_t *t, uint32_t m, int c0, int c1, int d0, int d1, uint32_t path_ns)
{
	for (int ci = c0; ci <= c1; ci++)
		for (int d = d0; d <= d1; d++) {
			t->scan_ok[ci][1][d] |= 1u << m;
			t->path_ok[ci][d] |= 1u << m;
			t->stress_ok[ci][d] |= 1u << m;
			t->path_max[ci][d][m == FM_X8] = (uint16_t)((path_ns * fm_clk[ci] + 500) / 1000);
		}
}

static void fresh(fm_table_t *t)
{
	memset(t, 0, sizeof *t);
	t->stress = true;
}

static void test_nothing_clean_stops(void)
{
	fm_table_t t;
	fresh(&t);
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == -1 && v.rank == 0);
	// divider 4 doesn't count
	for (int ci = 0; ci < FM_CLKS; ci++)
		for (int d = 0; d <= FM_MAX_DLY; d++)
			t.scan_ok[ci][0][d] = 0xff;
	CHECK(fm_decide(&t).method == -1);
}

static void test_good_everywhere_is_a_at_the_lowest_clock(void)
{
	fm_table_t t;
	fresh(&t);
	clean(&t, FM_D8, C200, C280, 1, 2, 250);
	clean(&t, FM_X8, C200, C280, 1, 2, 250);
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == FM_D8 && v.rank == 1);
	CHECK(v.ci == C200 && v.dly == 1);		// the middle of delays 1-2: the lower
	CHECK(v.sample_ns == 229);
	CHECK(v.steps == 5);
}

static void test_b_when_direct_reads_dont_work(void)
{
	fm_table_t t;
	fresh(&t);
	clean(&t, FM_X8, C200, C280, 0, 2, 260);
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == FM_X8 && v.rank == 1 && v.ci == C200 && v.dly == 1);
}

static void test_within_the_rating_before_a(void)
{
	// A good only from 232 MHz (flash 116, over 108); B good from 200
	fm_table_t t;
	fresh(&t);
	clean(&t, FM_D8, C232, C280, 1, 1, 200);
	clean(&t, FM_X8, C200, C280, 1, 1, 260);
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == FM_X8 && v.rank == 1 && v.ci == C200);
	// without B: A over the rating, at the lowest such clock
	fresh(&t);
	clean(&t, FM_D8, C232, C280, 1, 1, 200);
	v = fm_decide(&t);
	CHECK(v.method == FM_D8 && v.rank == 2 && v.ci == C232 && v.steps == 3);
}

static void test_216_is_within_the_rating(void)
{
	// 216 / 2 = 108 MHz: within; 200 not clean
	fm_table_t t;
	fresh(&t);
	clean(&t, FM_D8, C216, C280, 1, 1, 250);
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == FM_D8 && v.rank == 1 && v.ci == C216);
}

static void test_two_clean_clocks_above(void)
{
	// clean at 200-232 only: 200 has two above it, 216 one
	fm_table_t t;
	fresh(&t);
	clean(&t, FM_D8, C200, C232, 1, 1, 250);
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == FM_D8 && v.ci == C200 && v.steps == 2);
	fresh(&t);
	clean(&t, FM_D8, C216, C232, 1, 1, 250);
	CHECK(fm_decide(&t).method == -1);
	// 266 and 280 have no two clocks above them: never an operating point
	fresh(&t);
	clean(&t, FM_D8, C266, C280, 1, 1, 150);
	CHECK(fm_decide(&t).method == -1);
}

static void test_margin_at_the_same_delay(void)
{
	// 216 clean at delay 1 only; 232 and 250 at delay 2 only: no margin
	// for 216 (its delay isn't clean above it), one step for 232
	fm_table_t t;
	fresh(&t);
	clean(&t, FM_D8, C216, C216, 1, 1, 250);
	clean(&t, FM_D8, C232, C250, 2, 2, 250);
	CHECK(fm_steps_above(&t, C216, FM_D8, 1) == 0);
	CHECK(fm_steps_above(&t, C232, FM_D8, 2) == 1);
	CHECK(fm_decide(&t).method == -1);
	// 266 clean at delay 2 too: 232 has its two (over the rating)
	clean(&t, FM_D8, C266, C266, 2, 2, 250);
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == FM_D8 && v.rank == 2 && v.ci == C232 && v.dly == 2 && v.steps == 2);
}

static void test_marginal_takes_the_latest_sample_point(void)
{
	// paths of 295, 290, 285, 280, 275, 270ns: sample points 184-209
	fm_table_t t;
	fresh(&t);
	for (int ci = C200; ci <= C280; ci++)
		clean(&t, FM_D8, ci, ci, 1, 1, 295 - 5 * (uint32_t)ci);
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == FM_D8 && v.rank == 3);
	CHECK(v.ci == C250 && v.sample_ns == 199);
	// a good B (rank 1) comes before a marginal A
	clean(&t, FM_X8, C200, C280, 1, 1, 260);
	v = fm_decide(&t);
	CHECK(v.method == FM_X8 && v.rank == 1);
}

static void test_too_slow_stops(void)
{
	// sample point 159ns: under 180
	fm_table_t t;
	fresh(&t);
	clean(&t, FM_D8, C200, C280, 0, 4, 320);
	clean(&t, FM_X8, C200, C280, 0, 4, 340);
	CHECK(fm_decide(&t).method == -1);
	// a path over the whole budget: no sample point at all
	CHECK(fm_sample_ns(&t, C200, FM_X8, 0) == 139);
	t.path_max[C200][0][1] = 200;	// 1000ns at 200 MHz
	CHECK(fm_sample_ns(&t, C200, FM_X8, 0) == 0);
}

static void test_the_stress_read_counts_when_it_ran(void)
{
	// clean everywhere but the stress read at 216 MHz failed
	fm_table_t t;
	fresh(&t);
	clean(&t, FM_D8, C200, C280, 1, 1, 250);
	t.stress_ok[C216][1] = 0;
	fm_verdict_t v = fm_decide(&t);
	CHECK(v.method == FM_D8 && v.rank == 2 && v.ci == C232);
	// no stress read (something on the bus): it doesn't count
	t.stress = false;
	v = fm_decide(&t);
	CHECK(v.method == FM_D8 && v.rank == 1 && v.ci == C200);
}

static void test_the_widest_run_of_delays(void)
{
	fm_table_t t;
	int first = -1, last = -1;
	fresh(&t);
	clean(&t, FM_D8, C200, C280, 0, 0, 250);
	clean(&t, FM_D8, C200, C280, 2, 4, 250);
	CHECK(fm_clean_run(&t, C200, FM_D8, &first, &last) == 3 && first == 2 && last == 4);
	// two as wide: the lower
	fresh(&t);
	clean(&t, FM_D8, C200, C280, 0, 1, 250);
	clean(&t, FM_D8, C200, C280, 3, 4, 250);
	CHECK(fm_clean_run(&t, C200, FM_D8, &first, &last) == 0 && first == 0 && last == 1);
	// one method's results don't count for the other
	CHECK(fm_clean_run(&t, C200, FM_X8, &first, &last) == -1);
}

int main(void)
{
	test_nothing_clean_stops();
	test_good_everywhere_is_a_at_the_lowest_clock();
	test_b_when_direct_reads_dont_work();
	test_within_the_rating_before_a();
	test_216_is_within_the_rating();
	test_two_clean_clocks_above();
	test_margin_at_the_same_delay();
	test_marginal_takes_the_latest_sample_point();
	test_too_slow_stops();
	test_the_stress_read_counts_when_it_ran();
	test_the_widest_run_of_delays();
	if (failures) {
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("all flash_verdict tests passed\n");
	return 0;
}
