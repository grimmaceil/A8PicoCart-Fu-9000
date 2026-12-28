/**
 * Big carts, phase 0: what the flash read measurement (flash_measure.c, USB
 * serial 'M') makes of its results, by the decision table in
 * docs/history/400-800-PORT-to-2026-12-27.md ("Phase 0"). Plain C, no SDK, so that
 * tests/test_flash_verdict.c can run it on the host.
 *
 * At divider 2 a setting (clock, RX sample delay) is clean for a method if
 * its sweep (FM_N scattered reads), its path (the same reads through the
 * engine-shaped path) and, if it ran, its stress read (both ways) had no
 * wrong byte, no read without an answer and no flash set up again.
 *
 * A candidate for phase 1 is a clock of 200-250 MHz whose RX delay (of its
 * clean delays, the one clean at the most clock steps above: fm_pick_delay)
 * is also clean at the next two clocks (the margin: everything 7-16% faster,
 * as a warm chip is slower).
 * Its address sample point is the latest, in ns after PHI2 falls, from which
 * the slowest path seen there still has the byte on the bus 70ns before
 * PHI2 falls. In this order:
 *   1. sample point FM_SAMPLE_GOOD_NS or later and the flash clock within
 *      the chip's rating: engine A (direct SSI, d8), else engine B (XIP,
 *      x8), at the lowest such clock;
 *   2. the same with the flash clock over the chip's rating;
 *   3. sample point FM_SAMPLE_MIN_NS or later (marginal): engine A, else B,
 *      at the clock with the latest sample point;
 *   4. none of these: stop.
 */

#ifndef __FLASH_VERDICT_H__
#define __FLASH_VERDICT_H__

#include <stdbool.h>
#include <stdint.h>

enum { FM_X32, FM_X8, FM_D8, FM_D32, FM_METHODS };	// uncached XIP 32/8-bit, direct SSI 8/32-bit frames

#define FM_CLKS			6
static const uint16_t fm_clk[FM_CLKS] = { 200, 216, 232, 250, 266, 280 };	// clk_sys, MHz
#define FM_MAX_DLY		4				// RX sample delays 0-4

// the flash chip's rating: 108 MHz in the Boya BY25Q128AS's older datasheet
// (120 MHz in a newer one). A clk_sys / 2 above it runs the flash over it.
#define FM_RATED_MHZ	108

// The bus cycle's budget: the data must be on the bus FM_DEADLINE_NS after
// PHI2 falls (the bus simulation's 70ns set-up in a 559ns cycle), less
// FM_PAD_NS for the pads and the bus. An engine plans its address sample
// for a time after the pin S fall it sees; the 6502A's address is valid
// 140ns after PHI2 falls at the latest, the firmware sees the fall 10-30ns
// late and a SysTick wait overshoots by up to ~28ns. So a sample planned no
// sooner than 130ns can land as late as ~188ns: a path that leaves 210ns
// for the sample has ~20ns to spare; one that leaves 180-209ns works only
// if the machine's address settles sooner than the 6502's worst case.
#define FM_DEADLINE_NS		489
#define FM_PAD_NS			10
#define FM_SAMPLE_GOOD_NS	210
#define FM_SAMPLE_MIN_NS	180

typedef struct {
	uint8_t scan_ok[FM_CLKS][2][FM_MAX_DLY + 1];	// the sweep, by clock, divider (0: 4, 1: 2), RX delay: a bit per method
	uint8_t path_ok[FM_CLKS][FM_MAX_DLY + 1];		// the path, divider 2
	uint8_t stress_ok[FM_CLKS][FM_MAX_DLY + 1];		// the stress read, divider 2, both ways
	uint16_t path_max[FM_CLKS][FM_MAX_DLY + 1][2];	// the slowest path, divider 2, clk_sys cycles: [0] d8, [1] x8
	bool stress;									// the stress read ran (else it doesn't count)
} fm_table_t;

typedef struct {
	int method;			// FM_D8 (engine A), FM_X8 (engine B), or -1: stop
	int rank;			// 1-3 as above (0: stop)
	uint32_t ci;		// the clock (fm_clk[ci])
	int dly;			// the RX sample delay
	uint32_t sample_ns;	// the latest address sample point there
	uint32_t steps;		// the clean clock steps above it at that delay
} fm_verdict_t;

static inline bool fm_clean_at(const fm_table_t *t, uint32_t ci, uint32_t m, int dly)
{
	uint32_t bit = 1u << m;
	return ci < FM_CLKS && dly >= 0 && dly <= FM_MAX_DLY && (t->scan_ok[ci][1][dly] & bit)
		&& (t->path_ok[ci][dly] & bit) && (!t->stress || (t->stress_ok[ci][dly] & bit));
}

// the margin: how many clock steps above ci are clean at the same RX delay
static inline uint32_t fm_steps_above(const fm_table_t *t, uint32_t ci, uint32_t m, int dly)
{
	uint32_t k = 0;
	while (fm_clean_at(t, ci + k + 1, m, dly)) k++;
	return k;
}

// The RX delay to use at clock ci: of the clean delays there, the one clean
// at the most clock steps above ci; of several as good, the middle one (the
// upper of two). -1 if none is clean. Not the middle of the clean delays:
// the flash chip's output delay is fixed in ns while the RX delay counts
// clk_sys cycles, so the clean delays move up as the clock rises, and of
// two clean ones the lower is the one that fails first at the clocks above.
static inline int fm_pick_delay(const fm_table_t *t, uint32_t ci, uint32_t m)
{
	int best[FM_MAX_DLY + 1], n = 0;
	uint32_t most = 0;
	for (int dly = 0; dly <= FM_MAX_DLY; dly++) {
		if (!fm_clean_at(t, ci, m, dly)) continue;
		uint32_t k = fm_steps_above(t, ci, m, dly);
		if (n && k < most) continue;
		if (n && k > most) n = 0;
		most = k;
		best[n++] = dly;
	}
	return n ? best[n / 2] : -1;
}

static inline uint32_t fm_cycles_ns(uint32_t cycles, uint32_t mhz)
{
	return (cycles * 1000u + mhz / 2) / mhz;
}

// the latest address sample point (ns after PHI2 falls) from which the
// slowest path seen at this setting still has the byte on the bus in time
static inline uint32_t fm_sample_ns(const fm_table_t *t, uint32_t ci, uint32_t m, int dly)
{
	uint32_t ns = fm_cycles_ns(t->path_max[ci][dly][m == FM_X8], fm_clk[ci]);
	return ns < FM_DEADLINE_NS - FM_PAD_NS ? FM_DEADLINE_NS - FM_PAD_NS - ns : 0;
}

static inline fm_verdict_t fm_decide(const fm_table_t *t)
{
	fm_verdict_t v = { -1, 0, 0, 0, 0, 0 };
	for (int rank = 1; rank <= 3 && v.method < 0; rank++)
		for (uint32_t m = FM_D8; m >= FM_X8 && v.method < 0; m--)
			for (uint32_t ci = 0; ci + 2 < FM_CLKS; ci++) {
				int dly = fm_pick_delay(t, ci, m);
				if (dly < 0 || fm_steps_above(t, ci, m, dly) < 2) continue;
				uint32_t ns = fm_sample_ns(t, ci, m, dly);
				bool rated = fm_clk[ci] / 2 <= FM_RATED_MHZ;
				bool take = rank < 3 ? ns >= FM_SAMPLE_GOOD_NS && rated == (rank == 1)
					: ns >= FM_SAMPLE_MIN_NS && (v.method < 0 || ns > v.sample_ns);
				if (!take) continue;
				v.method = (int)m; v.rank = rank; v.ci = ci; v.dly = dly; v.sample_ns = ns;
				v.steps = fm_steps_above(t, ci, m, dly);
				if (rank < 3) break;
			}
	return v;
}

#endif
