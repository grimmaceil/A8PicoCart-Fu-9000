/**
 * The menu start's line in /TIMING.TXT, the video trace's /VIDTRACE.TXT and a tape's line in /TAPE.TXT
 * (atari_cart.c calls them). Their own file, so that atari_cart.c's bus
 * loops compile as they did without them. Built only with A8_LOG (CMake's,
 * on by default; atari_cart.h).
 */

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "ff.h"
#include "fatfs_disk.h"
#include "atari_cart.h"
#if A8_LOG

extern bool ras_mode, measured_stable;
extern uint32_t ras_sample_delay, measured_s_low, measured_s_period, measured_s_low_min, measured_s_low_max;
extern uint32_t measured_early_low, measured_tries, measured_at_ms;
extern uint32_t scan_ok[], scan_first;
extern uint16_t scan_bad[], scan_cseen[], scan_cbad[], scan_moved[];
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
		if (ras_mode && scan_steps > 0) {	// (ns after PHI2's fall : the cart's reads whose address still moved after that)
			f_write(&f, "  settle ns", 11, &n);
			for (int k = 0; k < scan_steps; k++) {
				n = snprintf(b, sizeof b, " %lu:%u", (unsigned long)(scan_first + 2 * k - 42 + 19) * 4, scan_moved[k + 1]);	/* (SCAN_BACK; 19 cycles of the look's own) */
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

// /VIDTRACE.TXT, a new one each time: the video trace a reset in mid-video left (atari_cart.h's
// vtrace_t; atari_cart_main calls this before it clears cart_ram, the disk not yet mounted). A line
// of the header: the video's bus (R: 400/800, its sample point; X: XL/XE), core 1's last field and
// VID_START data, core 0's fields made and underruns and when it made the last (us from the newest
// entry), and this start's bus measurement (as /TIMING.TXT's); then each entry, oldest first: us
// from the newest entry (each at its first access), CCTL or WIN, R or W, the address, the byte
// (the 6502's, or what the cart drove), the accesses in a row (x512+: and more), and for a block
// start ($D5xx read) the field core 1 played, vid_seq & 31:
//   -16683 CCTL R $D500 $A9 x262 f5
void vtrace_dump(vtrace_t *t)
{
	FATFS fs;
	FIL f;
	UINT n;
	char b[200];
	uint32_t h = t->head, k = h < VT_N ? h : VT_N, t0 = t->e[h % VT_N][0];
	if (mount_fatfs_disk() && f_mount(&fs, "", 1) == FR_OK && f_open(&f, "/VIDTRACE.TXT", FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
		n = snprintf(b, sizeof b, "A8PicoCart " A8_VERSION " video trace | video %c s%lu | core 1: seq %lu mstd $%02lX | core 0: ready %lu"
			" underruns %lu at %ld | this start %c%lu/%lu-%lu %lu | %lu entries, us from the newest\r\n", t->bus >> 31 ? 'R' : 'X',
			(unsigned long)(t->bus & 0xFFFF), (unsigned long)t->seq, (unsigned long)t->mstd, (unsigned long)t->ready,
			(unsigned long)t->underruns, (long)(t->t - t0), ras_mode ? 'R' : 'X', (unsigned long)measured_s_low,
			(unsigned long)measured_s_low_min, (unsigned long)measured_s_low_max, (unsigned long)measured_s_period, (unsigned long)k);
		f_write(&f, b, n, &n);
		if (t->fault) {		// a HardFault in the session (hardfault_report)
			n = snprintf(b, sizeof b, "FAULT on core %lu: r4-r7, r0-r3, r12, lr, pc, psr, frame", (unsigned long)t->fault - 1);
			for (int i = 0; i < 13; i++)
				n += snprintf(b + n, sizeof b - n, " %08lX", (unsigned long)t->reg[i]);
			f_write(&f, b, n, &n);
			n = snprintf(b, sizeof b, "\r\nfirmware words the flash cache had wrong: %lu\r\n", (unsigned long)t->nbad);
			f_write(&f, b, n, &n);
			for (uint32_t i = 0; i < t->nbad && i < 8; i++) {
				n = snprintf(b, sizeof b, "  %08lX: cache %08lX, flash %08lX\r\n", (unsigned long)t->bad[i][0], (unsigned long)t->bad[i][1], (unsigned long)t->bad[i][2]);
				f_write(&f, b, n, &n);
			}
		}
		for (uint32_t i = h + 1 - k; i != h + 1; i++) {
			uint32_t *e = t->e[i % VT_N], w = e[1], a = w >> 9 & 0x1FFF;
			n = snprintf(b, sizeof b, "%ld %s %c $%04lX $%02lX x%lu%s", (long)(e[0] - t0), w >> 31 ? "WIN" : "CCTL", w >> 30 & 1 ? 'W' : 'R',
				(unsigned long)(w >> 31 ? 0xA000 + a : 0xD500 | (a & 0xFF)), (unsigned long)(w >> 22 & 0xFF), (unsigned long)(w & 511) + 1,
				(w & 511) == 511 ? "+" : "");
			n += snprintf(b + n, sizeof b - n, w >> 30 ? "\r\n" : " f%lu\r\n", (unsigned long)(a >> 8));
			f_write(&f, b, n, &n);
		}
		// the raw ring (v0.3.7), oldest first, one line a cycle: n from the newest (0), A0-A12, R or W, the
		// select low (CCTL, S5, S4, -), D0-D7 (--: not sampled, a 400/800's cycle not the cart's), xN: N alike
		// in a row (a halted 6502 repeats its read). The newest is before RAW_MARK (raw[1] to [RAW_N - 1]; none:
		// the last), which took the oldest's slot: RAW_N - 1 of them; a word 0 was never written
		uint32_t *r = t->raw, m = 1;
		while (m < RAW_N && r[m] != RAW_MARK)
			m++;
		n = snprintf(b, sizeof b, "raw: the last %u bus cycles, the newest last; the bus last seen (the ring's last turn) at %ld us"
			" from the newest event\r\n", RAW_N - 1, (long)(t->seen - t0));
		f_write(&f, b, n, &n);
#define RAWW(v)	((v) & ((v) >> 31 ? 0x83A01FFFu : 0x83BFFFFFu))	// (A0-A12, D0-D7 if sampled, CCTL, R/W, S4, S5, not sampled)
		for (uint32_t i = m + 1, end = m + RAW_N, x; i < end; i += x) {
			uint32_t w = RAWW(r[i % RAW_N]);
			for (x = 1; i + x < end && RAWW(r[(i + x) % RAW_N]) == w; x++) ;
			if (!w)
				continue;
			char d[3] = "--";
			if (!(w >> 31))
				snprintf(d, sizeof d, "%02lX", (unsigned long)(w >> 13 & 0xFF));
			n = snprintf(b, sizeof b, "%ld %04lX %c %s %s", (long)i - (long)(end - 1), (unsigned long)(w & 0x1FFF), w & 1u << 23 ? 'R' : 'W',
				!(w & 1u << 21) ? "CCTL" : !(w & 1u << 25) ? "S5" : !(w & 1u << 24) ? "S4" : "-", d);
			n += snprintf(b + n, sizeof b - n, x > 1 ? " x%lu\r\n" : "\r\n", (unsigned long)x);
			f_write(&f, b, n, &n);
		}
		f_close(&f);
	}
	f_mount(0, "", 1);
	t->magic = 0;
}

// /TAPE.TXT: a line a tape's session that the cart's button ended (atari_cart.h's tape_log_t; the disk not yet mounted):
//   v0.3.33 tape: 9 requests, 7 of 134 records (part 1: 4), the last: status $8A, DDEVIC $60 DCOMND $52 DBUF $03FD DBYT 131
void tape_dump(const tape_log_t *t)
{
	FATFS fs;
	FIL f;
	UINT n;
	char b[160];	// (a line is under 140 characters)
	const uint8_t *d = t->dcb;
	if (mount_fatfs_disk() && f_mount(&fs, "", 1) == FR_OK && f_open(&f, "/TAPE.TXT", FA_WRITE | FA_OPEN_APPEND) == FR_OK) {
		n = snprintf(b, sizeof b, A8_VERSION " tape: %u requests, %u of %u records (part 1: %u), the last: status $%02X, DDEVIC $%02X DCOMND $%02X DBUF $%02X%02X DBYT %u\r\n",
			t->asked, t->served, t->records, t->nrec, t->status, d[0], d[2], d[5], d[4], d[8] | d[9] << 8);
		f_write(&f, b, n, &n);
		f_close(&f);
	}
	f_mount(0, "", 1);
}
#endif
