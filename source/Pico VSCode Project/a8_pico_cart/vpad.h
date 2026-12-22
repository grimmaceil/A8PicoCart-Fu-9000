/**
 * The virtual pad: the Atari's inputs as the 6502 writes them raw, the record (nplayer.asm: one register a blank
 * line, LN-11 to LN-2, to $D5E0-$D5E9; the Atari's scan is the same for every core), to the two ports' pads (vpad.c;
 * pure C, no SDK: the firmware's nes_session.h, the host tests). A core reads vpad_t through its own 8-byte map.
 */
#ifndef __VPAD_H__
#define __VPAD_H__

#include <stdint.h>

// the record, $D5E0 + r, as read: every input 0 = down (HRM); POT0-3 the pots' last scan, 0-228 (its count RAW_REGS:
// atari_cart.h's RAW_N is the raw ring's)
enum { RAW_PORTA, RAW_TRIG0, RAW_TRIG1, RAW_CONSOL, RAW_SKSTAT, RAW_KBCODE, RAW_POT0, RAW_REGS = RAW_POT0 + 4 };
#define VPAD_POT_OPEN	228		// POKEY's count's end: a line that never charged (nothing on it; a Joy2B+ button down)

// a port's pad. b: down, NES order: 0 A (fire), 1 B (Joy2B+ button 2; SHIFT port 1, START port 2), 2 Select
// (SELECT), 3 Start (OPTION), 4-7 Up, Down, Left, Right. x: 0 Joy2B+ button 2 down, 1 button 3 down; 6, 7 pot A,
// pot B seen below 228 this session (a Joy2B+ there: then 228 is its button down). pot: the port's two pots, raw
typedef struct { uint8_t b, x, pot[2]; } vpad_t;

void    vpad_scan(const uint8_t r[RAW_REGS], vpad_t p[2]);	// a frame's record -> both ports (x's seen bits kept)
uint8_t vpad_core(const vpad_t *p, const uint8_t m[8]);	// a core's pad: its bit i is vpad bit m[i] (0-7 b, 8-15 x)
extern const uint8_t vpad_nes[8];						// the NES's: the identity (b) (nes_map is nes_video.h's function)
int nes_quit_key(const uint8_t r[RAW_REGS]);				// ESC down
int nes_pause_key(const uint8_t r[RAW_REGS]);				// P down

#endif
