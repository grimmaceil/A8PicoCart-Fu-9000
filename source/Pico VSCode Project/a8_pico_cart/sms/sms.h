/**
 * The Sega Master System of a .SMS session: the core's interface (session.c, vsim, tests/sms), its state, and what its two files
 * share. sms_z80.c is the processor, sms_core.c the rest: memory, ports, VDP, PSG. What came from where, and the licences: UPSTREAM.md, LICENSE.
 * Design: docs/superpowers/specs/2026-12-23-sms-design.md.
 *
 * The picture, the sound and the clock are the NES's (nes_video.h): the core calls nes_line (nes_line2 while nes_aspect), nes_sound and nes_frame.
 * Both files run wholly from RAM, their constants with them (.ov_sms, memmap_custom.ld): the flash's cache is the game's
 */
#ifndef __SMS_H__
#define __SMS_H__

#include "cvideo.h"

#define SMS_RAM 16384						// the cartridge's RAM: one bank
// NULL, or the menu's message (30 characters at most; then nothing was written but the list). heap: CV_HEAP bytes, 8-aligned; ram: SMS_RAM bytes.
// list[k]: file sector k is at base + list[k] * 512; room for 2,049: a size that is no power of two is repeated in it here. All stay put for the session
const char *sms_open(void *heap, uint8_t *ram, uint16_t *list, uintptr_t base, uint32_t size);
void sms_main(void);						// returns when nes_frame returned 1. Called by name (stack_room.sh follows only bl)

// The state, in heap. The Z80's bytes first: a byte's short load (Thumb) reaches 31, a word's 124
typedef struct sms_t {
	// the Z80
	union { uint16_t w[4]; uint8_t r[6]; struct { uint16_t bc, de, hl, sp; }; };	// an opcode's register i (B C D E H L) is r[i ^ 1]
	uint16_t x[2], bc2, de2, hl2, pc;		// x: IX, IY; ..2: the second set
	uint8_t a, f, a2, f2, i;
	uint8_t iff;							// bit 0 IFF1 (interrupts on), 1 IFF2, 2 halted
	int32_t rest;							// inside z80_run: clocks put aside, to end the run early
	uint32_t rr;							// R comes from it: the clocks run so far
	const uint8_t *map[129];				// address a is at map[a >> 9][a]: a 512-byte piece each, less its address. [128]: a PC past $FFFF
	// memory
	uint8_t *cram;							// sms_open's ram
	const uint16_t *list; uintptr_t base;	// ... its list and base
	uint16_t sm;							// the list's sectors, a power of two, less 1
	uint8_t mapper;							// 0 Sega's, 1 Codemasters', 2 4PAK's
	uint8_t slot[3], ctl;					// the banks as written; $FFFC: bit 3 cartridge RAM in the third slot
	// ports
	uint8_t pad[8];							// $DC, $DD before $3F's levels, 0 down: in an even line, an odd one, then as a paddle game asks, TH 1 low, TH 1 high
	uint8_t io3e, io3f, knob;				// knob: vpad_paddles'
	// VDP
	uint8_t v, h, vs;						// the line as V is read (00-DA, D5-FF, or 00-EA, E5-FF); the picture's height, 192 or 224, and the Y scroll, both line 0's
	uint8_t st, lirq;						// the status: $80 frame, $40 overflow, $20 collision; $10 while the line interrupt's flag is up
	uint8_t lc;								// the line counter
	uint8_t early;							// 1: this line's status read ran past the frame event and has had its flag
	uint8_t latch, code, buf;				// 1: the command's first byte is in; its top two bits; the read buffer
	uint16_t va;							// the address
	uint8_t reg[16], lum[32];				// R0-R10, 11-15 nothing; the colours as greys 0-15
	// PSG
	uint16_t per[3]; int16_t cnt[4];		// the tones' periods; ticks to a channel's next step
	uint8_t vol[4], psgl, noise;			// 0 loud, 15 off; the latched register, 0-7; the noise's
	uint8_t out, tick;						// the outputs, a bit a channel; lines, for 57 ticks in 4
	uint16_t lfsr;
	uint16_t line[256 + 8] __attribute__((aligned(4)));		// the line drawn, 8 more for the X scroll
	uint8_t vram[16384] __attribute__((aligned(4)));
	uint8_t ram[8192];
} sms_t;
_Static_assert(sizeof(sms_t) <= CV_HEAP, "the core's state in the heap");		// (on the PC, with its longer pointers, too: the harnesses)
_Static_assert(__builtin_offsetof(sms_t, i) < 31 && (sizeof(void *) > 4 || __builtin_offsetof(sms_t, map) <= 124), "the Z80's fields in Thumb's reach");

// The Z80 (sms_z80.c). Runs t clocks (> 0) or more; returns t less what it used (<= 0: the overrun), more than 0 if EI or an OUT ended it early for a
// waiting interrupt: the caller takes it and calls again with the rest
int  z80_run(sms_t *s, int t);
void z80_int(sms_t *s, uint32_t pc);		// $38: an interrupt (13 clocks, the caller's to take off), $66: the NMI (11). IM 0 and 2 aren't told apart: no game uses them
// What it calls (sms_core.c; the Z80's test has its own)
void sms_wr(sms_t *s, uint32_t a, uint32_t v);
uint32_t sms_in(sms_t *s, uint32_t port, int left);		// left: the line's clocks after this instruction, below 0 past its end (the status race)
int  sms_out(sms_t *s, uint32_t port, uint32_t v);		// not 0: an interrupt now waits
// The VDP's INT, a level: the frame's flag with R1 bit 5, or the line's with R0 bit 4
static inline int sms_irq(const sms_t *s) { return (s->st & s->reg[1] << 2 & 0x80) | (s->lirq & s->reg[0]); }

#endif
