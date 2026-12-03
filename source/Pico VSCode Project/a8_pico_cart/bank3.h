/**
 * Bank 3 RAM: the cart as the third 16K ($8000-$BFFF) of a 32K 400/800.
 * Design: docs/superpowers/specs/2026-11-29-bank3-design.md.
 *
 * This file is the detection's logic: what the menu's probe reports
 * (A8PicoCart.asm, do_ram_probe), what the Pico saw on the bus meanwhile
 * (ram_probe_loop's log), and the verdict. Fail safe: bank 3 RAM is
 * possible only when everything says "32K: bank 2 there, bank 3 empty".
 *
 * Kept free of Pico SDK headers so it can be unit tested on a PC
 * (tests/test_bank3.c).
 */

#ifndef __BANK3_H__
#define __BANK3_H__

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// The probe (keep in step with A8PicoCart.asm, do_ram_probe): at each of
// BANK3_PROBE_ADDRS addresses of a region: a read (the byte is kept), then
// each pattern written and compared, in this order, then the byte written
// back. On the bus each write is two cycles: the 6502's STA (zp),Y reads
// the address in the cycle before it writes it. So per address: R, then
// four times (R, W, R), then (R, W): 15 cycles
#define BANK3_PROBE_ADDRS		4
#define BANK3_PROBE_PATTERNS	4
#define BANK3_PROBE_PASSES		(BANK3_PROBE_ADDRS * BANK3_PROBE_PATTERNS)			// 16: every compare passed
#define BANK3_PROBE_WRITES		(BANK3_PROBE_ADDRS * (BANK3_PROBE_PATTERNS + 1))	// 20, with the bytes put back
#define BANK3_PROBE_EVENTS		(BANK3_PROBE_ADDRS * (3 * BANK3_PROBE_PATTERNS + 3))	// 60 bus cycles in bank 3
// The menu writes 1 here ($D51E) for a second pass over bank 3 with RD4
// held high, and 0 after it (ram_probe_loop: no log meanwhile)
#define BANK3_REG_RD4			0x1E
static const uint8_t bank3_probe_pattern[BANK3_PROBE_PATTERNS] = { 0xF0, 0x0F, 0xAA, 0x55 };

// The log looks only below this offset in $8000-$9FFF: above it a 48K
// machine's display list and screen ($9C20 up, with the menu's ROM at
// $A000) are read by ANTIC all the time
#define BANK3_LOG_BELOW		0x1C00
#define BANK3_LOG_SIZE		64		// events kept (the probe makes 40)

#define BANK3_SIZE			16384	// $8000-$BFFF
// The latest sample point (ras_sample_delay: core cycles after pin S falls,
// as the menu's bus timing scan chose it) bank 3 is served at. ATR mode's
// loop (emulate_atr400_b3) has the least time of all: in the bus
// simulation at the user's 800's pin S (td=148) the trap's read after its
// AW_GO write is on the bus 93ns before PHI2 falls up to delay 49, 85ns at
// 57, and 64ns (reads wrong) from 61: its work for that write takes ~62
// cycles. A later point: K says so, and nothing is served. (Those at
// 250MHz, where the limit was 57. Measured again in the simulation at the
// cart's 266.4MHz, where the 62 cycles are 15ns shorter: 95ns or more up to
// delay 64, 76ns at 65-67, reads wrong at 69; 57 scaled alone would be 61.
// At 295.2MHz: 64 scaled, 71 (240ns as before). Measured there: this loop
// 90ns or more up to delay 76, 80-90ns at 77-80, reads wrong at 81; but K's
// self-test (bank3_selftest_loop: a read straight after a write) reads right
// up to 74 and wrong at 75, so the edge is not this loop's any more)
#define BANK3_DELAY_MAX		71
// what the cart is besides bank 3's RAM (emulate_bank3)
enum { BANK3_ONLY, BANK3_XEX, BANK3_CART_8K, BANK3_WILLIAMS };
#define BANK3_NOT_FOR_CARTS	0xFFFFFFFFu	// bank3_prepare: an image size that leaves no room

// one logged S4 cycle: the cart's GPIO word one poll before pin S fell
#define BANK3_EV_ADDR(e)	((e) & 0x1FFF)
#define BANK3_EV_DATA(e)	(((e) >> 13) & 0xFF)
#define BANK3_EV_READ(e)	(((e) >> 23) & 1)

// What the menu reports ($D510-$D517, CART_CMD_RAM_REPORT)
typedef struct {
	uint8_t pass2a;		// compares passed at $4000-$5FFF (0-16)
	uint8_t pass2b;		// ... $6000-$7FFF
	uint8_t pass3;		// ... $8000-$9BFF
	uint8_t ramsiz;		// the OS's RAMSIZ ($02E4): pages of RAM its power-on test found
	// Of bank 3's four addresses, how many read as their own high byte
	// before anything was written: what a 6502 reads where nothing answers
	// (the last byte on the bus). A ROM there (a cartridge in the 800's
	// right slot) reads as its own bytes, fails every compare like an empty
	// slot, and leaves RAMSIZ at $80: only this tells them apart
	uint8_t open3;
	// compares passed in bank 3 with RD4 held high by the cart (nothing
	// driven): 0 shows the machine switches its RAM there off for RD4, the
	// guarantee the cart's driving rests on (a 48K machine shows it)
	uint8_t pass3_rd4;
} bank3_report_t;

// What the Pico saw of the probe's cycles in bank 3
typedef struct {
	uint16_t events;	// S4 cycles below BANK3_LOG_BELOW (all of them, also past the log's size)
	uint16_t writes;	// ... writes among those logged
	uint16_t w_ok;		// pattern writes with the right byte, in order
	uint16_t w_bad;		// ... with another byte, or more writes to an address than the probe makes
	uint16_t r_cmp;		// compare reads (the read straight after a pattern write, same address)
	uint16_t r_match;	// ... on which the bus had the pattern, though the cart didn't drive
	uint16_t addrs;		// addresses (runs of cycles at one address)
} bank3_view_t;

typedef enum {
	BANK3_UNKNOWN,		// no probe yet in this run of the Pico
	BANK3_FREE,			// 32K: bank 2 there, bank 3 empty. The only one the cart may fill
	BANK3_CARD,			// a RAM card answers in bank 3 (48K)
	BANK3_NO_BANK2,		// 16K: bank 3 RAM would leave a gap at $4000-$7FFF
	BANK3_ODD,			// anything else: no
	BANK3_NOT_800,		// an XL/XE: never
	BANK3_ROM,			// a cartridge in the 800's right slot (RD4 read high at the Pico's start): never
} bank3_verdict_t;

static inline void bank3_view_from_log(const uint32_t *log, uint32_t events, bank3_view_t *v)
{
	memset(v, 0, sizeof(*v));
	v->events = events > 0xFFFF ? 0xFFFF : (uint16_t)events;
	uint32_t n = events < BANK3_LOG_SIZE ? events : BANK3_LOG_SIZE;
	uint32_t cur = ~0u, wr = 0;
	uint8_t last = 0;
	bool after_write = false;
	for (uint32_t i = 0; i < n; i++) {
		uint32_t e = log[i], addr = BANK3_EV_ADDR(e);
		uint8_t data = BANK3_EV_DATA(e);
		if (addr != cur) {
			cur = addr;
			wr = 0;
			after_write = false;
			v->addrs++;
		}
		if (BANK3_EV_READ(e)) {
			if (after_write && wr <= BANK3_PROBE_PATTERNS) {
				v->r_cmp++;
				if (data == last)
					v->r_match++;
			}
			after_write = false;
		}
		else {
			v->writes++;
			if (wr < BANK3_PROBE_PATTERNS) {
				if (data == bank3_probe_pattern[wr]) v->w_ok++; else v->w_bad++;
			}
			else if (wr > BANK3_PROBE_PATTERNS)
				v->w_bad++;		// (wr == BANK3_PROBE_PATTERNS: the old byte put back)
			wr++;
			last = data;
			after_write = true;
		}
	}
}

// The pass with RD4 held high, as the cart saw it: all of its 60 cycles, and
// the 6502's 16 pattern writes latched right (one poll before pin S falls:
// the point the bank 3 loops latch at)
static inline bool bank3_view_whole(const bank3_view_t *v)
{
	return v->events == BANK3_PROBE_EVENTS && v->writes == BANK3_PROBE_WRITES && v->addrs == BANK3_PROBE_ADDRS
		&& v->w_ok == BANK3_PROBE_PASSES && v->w_bad == 0;
}

// The verdict (the user's 800, 2026-11-30, decided what counts: with RD4 low
// the cart sees nothing of the RAM's cycles, and an empty bank reads as
// nothing in particular; with RD4 high the third slot's card is switched
// off and every write reaches the cart). "Free", the only verdict the cart
// may be bank 3 for:
// - the OS counted 32K (RAMSIZ $80: it sized its RAM with RD4 low, so a
//   card in the third slot would have counted),
// - the 6502's probe found bank 2 whole (16 + 16 compares) and nothing in
//   bank 3 (0),
// - nothing passed in bank 3 with RD4 high either (d0),
// - and in that pass the cart latched the 16 pattern writes right (W16, of
//   20 writes in 60 cycles): its own write path, proven on this machine at
//   this power-on's sample point.
// A cartridge in the 800's right slot looks the same as an empty bank to
// all of this (a ROM at $8000-$9FFF: RAMSIZ $80, no compare passes): the
// right slot must be empty, by rule. high: the RD4 pass's log
// upper: the probe's writes at $A000-$BFFF as the cart logged them (writes
// only): the same 16 patterns right, of 20 writes. RD5 is to that half what
// RD4 is to the lower one
static inline bool bank3_upper_whole(const bank3_view_t *v)
{
	return v->writes == BANK3_PROBE_WRITES && v->events == BANK3_PROBE_WRITES && v->addrs == BANK3_PROBE_ADDRS
		&& v->w_ok == BANK3_PROBE_PASSES && v->w_bad == 0;
}

static inline bank3_verdict_t bank3_decide(const bank3_report_t *r, const bank3_view_t *high, const bank3_view_t *upper)
{
	if (r->pass3 == BANK3_PROBE_PASSES)
		return BANK3_CARD;
	if (r->pass3 == 0 && r->pass2a == 0 && r->pass2b == 0 && r->ramsiz <= 0x40)
		return BANK3_NO_BANK2;
	if (r->pass3 == 0 && r->pass2a == BANK3_PROBE_PASSES && r->pass2b == BANK3_PROBE_PASSES && r->ramsiz == 0x80
		&& r->pass3_rd4 == 0 && bank3_view_whole(high) && bank3_upper_whole(upper))
		return BANK3_FREE;
	return BANK3_ODD;
}

static inline const char *bank3_verdict_name(bank3_verdict_t verdict)
{
	switch (verdict) {
	case BANK3_FREE:		return "free";
	case BANK3_CARD:		return "card";
	case BANK3_NO_BANK2:	return "16K";
	case BANK3_ODD:			return "odd";
	case BANK3_NOT_800:		return "XL/XE";
	case BANK3_ROM:			return "right";
	default:				return "?";
	}
}

// The diagnostics' RAM line, at most 40 characters and a 0:
//   RAM 16+16+0 S80 free d0 W16+16 r0
// the three banks as the 6502's probe found them (16, 8 = only the first
// half, 0, ? = some compares passed), S = the OS's RAMSIZ, the verdict, d =
// bank 3's compares passed with RD4 held high (0:
// its RAM is switched off for RD4), W = the 6502's 16 pattern writes the
// cart latched right in that pass, of the writes it saw (20). A "!" at the
// end: it didn't see the pass's 60 cycles. r = RD4 as the Pico read it at
// its start, before driving it (1: a right slot cartridge; the verdict is
// then "right"). Anything but S80, 16+16+0, d0, W16/20 and r0 is not
// "free", and the line shows which
// W16+16: the pattern writes latched right at $8000 (RD4 high) and at $A000
// (RD5 high), 16 each; "!" after them: the cart didn't see the RD4 pass's 60
// cycles and 20 writes, or the 20 writes at $A000
static inline void bank3_text(char out[41], const bank3_report_t *r, const bank3_view_t *high, const bank3_view_t *upper,
	bank3_verdict_t verdict, bool right)
{
	const char *b2 = r->pass2a == BANK3_PROBE_PASSES && r->pass2b == BANK3_PROBE_PASSES ? "16"
		: r->pass2a == BANK3_PROBE_PASSES && r->pass2b == 0 ? "8"
		: r->pass2a == 0 && r->pass2b == 0 ? "0" : "?";
	const char *b3 = r->pass3 == BANK3_PROBE_PASSES ? "16" : r->pass3 == 0 ? "0" : "?";
	char line[96];
	snprintf(line, sizeof line, "RAM 16+%s+%s S%02X %s d%u W%u+%u%s r%u", b2, b3, r->ramsiz,
		bank3_verdict_name(verdict), r->pass3_rd4, high->w_ok, upper->w_ok,
		high->events == BANK3_PROBE_EVENTS && high->writes == BANK3_PROBE_WRITES && upper->writes == BANK3_PROBE_WRITES ? "" : "!", right);
	line[40] = 0;
	strcpy(out, line);
}

static inline bool bank3_delay_ok(uint32_t delay) { return delay <= BANK3_DELAY_MAX; }

// K's answer (CART_CMD_BANK3) and the start-up's: $D501 is the mask of the
// menu's mark, "K=48K" in inverse in the logo's top line ANDed with it: 0
// none (any verdict but "free"), BANK3_MARK_OFF normal video, BANK3_MARK_ON
// inverse. With "free" the RAM line's tail, its columns BANK3_TAIL_COL-39
// (a "free" line is 33 characters: bank3_text), why bank 3 isn't on or how
// it came on: the sample point over BANK3_DELAY_MAX (" s61>57"), or the
// self-test's compares passed (" t16/16"; " t0/16": it never finished);
// blank after K's off
#define BANK3_MARK_OFF	0x7F
#define BANK3_MARK_ON	0xFF
#define BANK3_TAIL_COL	33
static inline void bank3_tail(char out[8], bool late, unsigned long n)
{
	snprintf(out, 8, late ? " s%lu>%u" : " t%lu/%u", n, late ? BANK3_DELAY_MAX : BANK3_PROBE_PASSES);
}

#endif
