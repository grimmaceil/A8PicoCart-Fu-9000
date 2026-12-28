/**
 * /CART.LOG, the short log for a bug report (runlog.c; docs/superpowers/specs/2026-12-28-short-log-design.md)
 */
#ifndef __RUNLOG_H__
#define __RUNLOG_H__

#include <stdint.h>

#define RUNLOG_FILE	"/CART.LOG"
#define RUNLOG_MAX	4096		// bytes; a line that would pass them starts the file over

// What the cart's button leaves of the run it ended, in RAM that start-up leaves alone (as remember.h's printer_kept)
typedef struct {
	uint32_t magic;		// RUN_KEEP_MAGIC: a file was opened
	uint32_t core;		// a HardFault while it ran: the core + 1, and its pc (hardfault_report)
	uint32_t pc;
	uint32_t records;	// a tape's, handed over
} run_keep_t;
#define RUN_KEEP_MAGIC	0x4E525641u	// "AVRN"
extern run_keep_t run_kept;

enum { RUN_POWER, RUN_BUTTON, RUN_FAULT, RUN_STALL };	// how the Pico came to start; the last two: the menu's own fault (pc), its command that didn't end

void runlog_boot(int how, uint32_t pc, uint32_t cmd);	// the Pico starts: how the last run ended, for the next runlog_start (nothing is written yet)
void runlog_end(uint32_t fields, uint32_t late);		// a console's or a video's session is over: the same (0 fields: a 5200 game's, not counted)
void runlog_start(const char *ram);		// a menu start (RAM_PROBE, RAM_REPORT: ram, their text): the machine and the end; nothing if no run ended since
void runlog_open(const char *path);		// a file is about to be opened: its path. Before anything reads it (a write moves blocks, a sector list points into the flash)

#endif
