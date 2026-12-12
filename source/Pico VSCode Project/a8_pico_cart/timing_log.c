/**
 * The menu start's line in /TIMING.TXT (atari_cart.c calls it). Its own
 * file, so that atari_cart.c's bus loops compile as they did without it.
 * Built only with A8_LOG (CMake's, on by default; atari_cart.h).
 */

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "ff.h"
#include "atari_cart.h"
#if A8_LOG

extern bool ras_mode, measured_stable;
extern uint32_t ras_sample_delay, measured_s_low, measured_s_period, measured_s_low_min, measured_s_low_max;
extern uint32_t measured_early_low, measured_tries, measured_at_ms;
extern uint32_t scan_ok[], scan_first;
extern uint16_t scan_bad[], scan_cseen[], scan_cbad[];
extern int scan_steps;

// /TIMING.TXT on the cart's drive (the user: "save timing on the pico flash
// when I run it"): one line a menu start, what '?' shows without reading
// the screen:
//   12 v0.2 R39/37-45 148 e39 t210 250.0MHz | 48 #####*#####.. 72 | s58 217ns | RAM 16+16+0 S80 free d0 W16+16 r0
// the run's number (the last line's + 1: there is no clock), the firmware's
// version (A8_VERSION: build.sh passes version.inc's; the menu's start is
// the place for it: nothing is written once a cart runs), the banner's
// measurement (R: 400/800, X: XL/XE), the clock, the scan's map, the sample
// point in use in core cycles and ns, the RAM probe's line (ram: $D502).
// map: the scan's, 40 characters ($D560).
// Written from the RAM probe's last command of a menu start (RAM_REPORT; an
// XL/XE's RAM_PROBE): the measurement and the scan are done, and the 6502
// waits in RAM for the command's answer, as for Remember's flash writes.
// Over TIMING_MAX the file starts over (the numbers go on).
// An XL/XE (v0.2.26, its scan a measurement): before that line, a line of
// the scan's steps, each its delay: the ROM echoes ($BF00-$BF0F) wrong/seen,
// the CCTL echoes ($D5A0-$D5AF) wrong/seen (atari_cart.c, bus_scan_loop_xl):
//   XL scan: 25:612/612,611/611 27:...
// (before, so that the last line is still the run's, whose number the next
// start reads)
#define TIMING_MAX	16384
void timing_log(const char *map, const char *ram)
{
	FATFS fs;
	FIL f;
	UINT n = 0, i;
	char b[200];	// (a line is under 170 characters)
	static const char name[] = "/TIMING.TXT";
	if (f_mount(&fs, "", 1) != FR_OK)
		return;
	if (f_open(&f, name, FA_READ | FA_WRITE | FA_OPEN_ALWAYS) == FR_OK) {
		FSIZE_t size = f_size(&f);
		f_lseek(&f, size > 190 ? size - 190 : 0);
		f_read(&f, b, 190, &n);		// the file's end: its last line, and the place to write
		b[n] = 0;
		for (i = n > 2 ? n - 2 : 0; i && b[i - 1] != '\n'; i--) ;
		unsigned long run = 0;
		while (b[i] >= '0' && b[i] <= '9') run = run * 10 + (unsigned)(b[i++] - '0');
		run++;
		if (size > TIMING_MAX && (f_close(&f), f_open(&f, name, FA_WRITE | FA_CREATE_ALWAYS)) != FR_OK)
			goto out;
		if (!ras_mode && scan_steps > 0) {
			f_write(&f, "  XL scan:", 10, &n);
			for (int k = 0; k < scan_steps; k++) {
				unsigned cs = scan_cseen[k], cb = scan_cbad[k];
				n = snprintf(b, sizeof b, " %lu:%lu/%lu,%u/%u", (unsigned long)(scan_first + 2 * k),	/* (SCAN_STEP) */
					(unsigned long)(scan_bad[k] - cb), (unsigned long)(scan_ok[k] + scan_bad[k] - cs), cb, cs);
				f_write(&f, b, n, &n);
			}
			f_write(&f, "\r\n", 2, &n);
		}
		int ml = 40;
		while (ml && map[ml - 1] == ' ') ml--;
		n = snprintf(b, sizeof b, "%lu " A8_VERSION " %c%lu/%lu-%lu %lu %c%lu t%lu %u.%uMHz | %.*s | s%lu %luns | %.40s\r\n", run, ras_mode ? 'R' : 'X',
			(unsigned long)measured_s_low, (unsigned long)measured_s_low_min, (unsigned long)measured_s_low_max,
			(unsigned long)measured_s_period, measured_stable ? 'e' : 'd',
			(unsigned long)(measured_stable ? measured_early_low : (measured_tries < 99 ? measured_tries : 99)),
			(unsigned long)measured_at_ms, CART_CLK_VCO_MHZ / (CART_CLK_DIV1 * CART_CLK_DIV2), CART_CLK_VCO_MHZ * 10 / (CART_CLK_DIV1 * CART_CLK_DIV2) % 10,
			ml, map, (unsigned long)ras_sample_delay,
			(unsigned long)(ras_sample_delay * (1000 * CART_CLK_DIV1 * CART_CLK_DIV2) / CART_CLK_VCO_MHZ), ram);
		f_write(&f, b, n < sizeof b ? n : sizeof b - 1, &n);
		f_close(&f);
	}
out:
	f_mount(0, "", 1);
}
#endif
