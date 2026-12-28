/**
 * /CART.LOG (runlog.h). In flash, core 0's: in the menu, where the 6502 waits in RAM for a command's answer. A file of its own: atari_cart.c's
 * bus loops compile as they did without it
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "ff.h"
#include "runlog.h"

extern FATFS FatFs;		// (the menu's: no command keeps it mounted into the next)
extern bool ras_mode;
extern uint32_t measured_s_low, measured_s_period, ras_sample_delay;

run_keep_t __attribute__((section(".uninitialized_data.run_kept"))) run_kept;	// (the SDK's __uninitialized_ram: start-up neither copies nor clears it)
static char end[48];		// how the last run ended, "": said already

// A line and its CR LF. The drive is mounted here and unmounted after; full or damaged: nothing
static void append(const char *line)
{
	FIL f;
	UINT n;
	if (f_mount(&FatFs, "", 1) == FR_OK && f_open(&f, RUNLOG_FILE, FA_WRITE | FA_OPEN_APPEND) == FR_OK) {
		if (f_size(&f) + strlen(line) + 2 > RUNLOG_MAX) {
			f_lseek(&f, 0);
			f_truncate(&f);
		}
		f_write(&f, line, strlen(line), &n);
		f_write(&f, "\r\n", 2, &n);
		f_close(&f);
	}
	f_mount(0, "", 1);
}

void runlog_boot(int how, uint32_t pc, uint32_t cmd)
{
	bool kept = how == RUN_BUTTON && run_kept.magic == RUN_KEEP_MAGIC;
	if (how == RUN_FAULT)
		snprintf(end, sizeof end, "menu: fault at %08lX, cmd %02lX", (unsigned long)pc, (unsigned long)cmd);
	else if (how == RUN_STALL)
		snprintf(end, sizeof end, "menu: stalled in cmd %02lX", (unsigned long)cmd);
	else if (kept && run_kept.core)
		snprintf(end, sizeof end, "button, fault core %lu at %08lX", (unsigned long)run_kept.core - 1, (unsigned long)run_kept.pc);
	else if (kept && run_kept.records)
		snprintf(end, sizeof end, "button, %lu records", (unsigned long)run_kept.records);
	else
		strcpy(end, how == RUN_BUTTON ? "button" : "power on");
	run_kept.magic = 0;
}

void runlog_end(uint32_t fields, uint32_t late)
{
	snprintf(end, sizeof end, fields ? "ESC, %lu fields, %lu late" : "ESC", (unsigned long)fields, (unsigned long)late);
}

void runlog_start(const char *ram)
{
	char b[160];
	if (!end[0])
		return;
	snprintf(b, sizeof b, A8_VERSION " %c%lu/%lu s%lu | %.40s | %s", ras_mode ? 'R' : 'X', (unsigned long)measured_s_low,
		(unsigned long)measured_s_period, (unsigned long)ras_sample_delay, ram, end);
	end[0] = 0;
	append(b);
}

void runlog_open(const char *path)
{
	char b[260];
	runlog_start("-");		// (after the menu's own fault the menu goes on without a RAM_PROBE: its end is still to be said)
	snprintf(b, sizeof b, "  %s", path);
	append(b);
	run_kept = (run_keep_t){ .magic = RUN_KEEP_MAGIC };
}
