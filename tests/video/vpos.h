// Where in a file's sound the video player is, for its tests (test_video.c
// and vsim.c; tests/sim/video_sim.mjs has the same rule in its own words):
// worked out from the two machines' clocks, not taken from video.c.
// A file has a sample a scan line of its standard, the machine plays one a
// line of its own; a line is 114 CPU cycles on both, so the file's position
// goes on by the clocks' ratio a machine line, kept to 16 bits of fraction
// and rounded down to a sample. After the file's last sample its first
// again, the fraction dropped.
#include <stdint.h>

// twice the CPU clock in Hz: NTSC 1,789,772.5, PAL 1,773,447.5
static const uint32_t vpos_clk[2] = { 3579545, 3546895 };

// file samples a machine line, 16.16 (fpal, mpal: 1 PAL): 65536 on its own standard
static inline uint32_t vpos_step(int fpal, int mpal)
{
	return (uint32_t)((65536ull * vpos_clk[fpal] + vpos_clk[mpal] / 2) / vpos_clk[mpal]);
}
// the machine lines a round of the file takes (total: its samples): up to the first line past its end
static inline uint32_t vpos_round(uint32_t step, uint32_t total)
{
	return (uint32_t)((((uint64_t)total << 16) + step - 1) / step);
}
// the file's sample at machine line j, counted from the start of play
static inline uint32_t vpos(uint32_t j, uint32_t step, uint32_t total)
{
	return (uint32_t)((uint64_t)(j % vpos_round(step, total)) * step >> 16);
}
