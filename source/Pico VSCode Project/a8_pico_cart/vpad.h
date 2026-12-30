/**
 * The virtual pad: the Atari's inputs as the 6502 writes them raw, the record (nplayer.asm, cplayer.asm: one register a
 * blank line, LN-11 to LN-2, to $D5E0-$D5E9; the Atari's scan is the same for every core) and, the NES's nplayer alone, the
 * sticks every scan line (PORTA to $D5E0 in each step's tail), to the two ports' pads (vpad.c; pure C, no SDK: the firmware's
 * session.h and atari_cart.c's vid_in_irq, the host tests). A core reads vpad_t through its own 8-byte map.
 */
#ifndef __VPAD_H__
#define __VPAD_H__

#include <stdint.h>

// the record, $D5E0 + r, as read: every input 0 = down (HRM); POT0-3 the pots' last scan, 0-228 (its count: RAW_REGS)
enum { RAW_PORTA, RAW_TRIG0, RAW_TRIG1, RAW_CONSOL, RAW_SKSTAT, RAW_KBCODE, RAW_POT0, RAW_REGS = RAW_POT0 + 4 };
#define VPAD_POT_OPEN	228		// POKEY's count's end: a line that never charged (nothing on it; a Joy2B+ button down)

// a port's pad. b: down, NES order: 0 A (fire), 1 B (Joy2B+ button 2; SHIFT port 1, SPACE port 2), 2 Select
// (SELECT), 3 Start (START), 4-7 Up, Down, Left, Right: the stick's lines. x: 0 Joy2B+
// button 2 down, 1 button 3 down (no NES button: the owner); 6, 7 pot A, pot B seen below 228 this session (a Joy2B+
// there: then 228 is its button down). pot: the two pots, raw.
// sw: 1 while S has the two joystick ports changed over (both pads' the same): the lines are the other port's
typedef struct { uint8_t b, x, pot[2], sw; } vpad_t;

// The player's writes to $D5E0-$D5E9 as core 0's interrupt takes them from core 1's FIFO (atari_cart.c, vid_in_irq).
// raw: the record as last written, PORTA every scan line (nplayer's steps'; the record's own at LN-11 one more, cplayer's only one);
// sk: SKSTAT as written, held until the KBCODE written a line after it, then both in raw
// together (a key raw shows down has its own code there, whenever ns_frame takes its snapshot: both players read SKSTAT
// first for that, and a snapshot between the two writes had the new SKSTAT with the key before's code, a P after an
// ESC a false quit)
typedef struct { uint8_t raw[RAW_REGS], sk; } vpad_irq_t;
extern volatile vpad_irq_t vpad_irq;

// one write r (< RAW_REGS) of byte b. Inline in vid_in_irq (every scan line) and in vsim's model of it
static inline __attribute__((always_inline)) void vpad_in(uint32_t r, uint32_t b)
{
	if (r == RAW_SKSTAT)
		vpad_irq.sk = b;
	else {
		vpad_irq.raw[r] = b;
		if (r == RAW_KBCODE)
			vpad_irq.raw[RAW_SKSTAT] = vpad_irq.sk;
	}
}

// a frame's record -> both ports (x's seen bits kept)
void    vpad_scan(const uint8_t r[RAW_REGS], vpad_t p[2]);
void    vpad_swap(vpad_t p[2]);							// S: the two joystick ports changed over, and back
void    vpad_ports(uint8_t r[RAW_REGS]);					// the record with the two joystick ports changed over (S), before a scan
uint8_t vpad_core(const vpad_t *p, const uint8_t m[8]);	// a core's pad: its bit i is vpad bit m[i] (0-7 b, 8-15 x)
extern const uint8_t vpad_nes[8], vpad_gb[8];			// the NES's: the identity (b) (nes_map is nes_video.h's function); the Game Boy's
// the second buttons' keys, 1 down: bit 0 SHIFT (pad 1: SKSTAT bit 3, a bit of its own), bit 1 SPACE (pad 2: KBCODE $21, $61 when
// pressed with SHIFT; down while SKSTAT bit 2 is low, the code stays after it). Every core's, the 2600's from the record too
static inline unsigned vpad_b(const uint8_t r[RAW_REGS])
{
	return (~r[RAW_SKSTAT] >> 3 & 1) | (!(r[RAW_SKSTAT] & 4) && (r[RAW_KBCODE] & 0x3F) == 0x21) << 1;
}
int nes_quit_key(const uint8_t r[RAW_REGS]);				// ESC down
int nes_pause_key(const uint8_t r[RAW_REGS]);				// P down: 1, a pause; M: 2, the menu (osd.h)

// Once a frame, the four pots: the ports with paddles, bits 0 and 1, the last seen; 0 none yet. A paddle is a pot between a Joy2B+'s 1 and an empty plug's 228, two
// frames running (one alone: a Joy2B+'s button let go while the pots are read). st, the session's: bits 0, 1 the last frame's, 2, 3 the answer
static inline int vpad_paddles(uint8_t *st, const uint8_t *pot)
{
	int now = 0;
	for (int i = 0; i < 4; i++)
		now |= ((uint8_t)(pot[i] - 8) < VPAD_POT_OPEN - 8) << (i >> 1);
	int both = now & *st;
	*st = now | (both ? both << 2 : *st & 12);
	return *st >> 2;
}

#endif
