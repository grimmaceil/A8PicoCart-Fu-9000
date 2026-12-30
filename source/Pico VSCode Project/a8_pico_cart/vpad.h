/**
 * The virtual pad: the Atari's inputs as the 6502 writes them raw, the record (nplayer.asm, cplayer.asm: one register a
 * blank line, LN-11 to LN-2, to $D5E0-$D5E9; the Atari's scan is the same for every core) and, the NES's nplayer alone, the
 * sticks every scan line (Task E4: PORTA to $D5E0 in each step's tail), to the two ports' pads (vpad.c; pure C, no SDK: the firmware's
 * session.h and atari_cart.c's vid_in_irq, the host tests). A core reads vpad_t through its own 8-byte map.
 */
#ifndef __VPAD_H__
#define __VPAD_H__

#include <stdint.h>

// the record, $D5E0 + r, as read: every input 0 = down (HRM); POT0-3 the pots' last scan, 0-228 (its count: RAW_REGS)
enum { RAW_PORTA, RAW_TRIG0, RAW_TRIG1, RAW_CONSOL, RAW_SKSTAT, RAW_KBCODE, RAW_POT0, RAW_REGS = RAW_POT0 + 4 };
#define VPAD_POT_OPEN	228		// POKEY's count's end: a line that never charged (nothing on it; a Joy2B+ button down)

// a port's pad. b: down, NES order: 0 A (fire), 1 B (Joy2B+ button 2; SHIFT port 1, SPACE port 2), 2 Select
// (SELECT), 3 Start (START), 4-7 Up, Down, Left, Right: a stick's lines, an encoder's counts' signs. x: 0 Joy2B+
// button 2 down, 1 button 3 down (no NES button: the owner); 6, 7 pot A, pot B seen below 228 this session (a Joy2B+
// there: then 228 is its button down). pot: the two pots, raw. dx, dy: an encoder's counts this frame (x right +,
// y down +) over its speed, 0 for a stick. dev: the port's device (0 stick, 1 trak-ball, 2 driving controller:
// vpad_set), sp: its speed (a step 2^sp counts), c: the counts vpad_scan has taken (vpad_irq.n's x and y)
// was: vpad_ways' own, in what was padding: bits 0-3 the lines a field ago (1 down), 4 a trak-ball has shown itself, 5 a direction's line has changed alone once, 6 VPAD_MENU
// sw: 1 while S has the two joystick ports changed over (both pads' the same): the lines, counts and device are the other port's
typedef struct { uint8_t b, x, pot[2]; int8_t dx, dy; uint8_t dev, sp, sw, was; int16_t c[2]; } vpad_t;

// The player's writes to $D5E0-$D5E9 as core 0's interrupt takes them from core 1's FIFO (atari_cart.c, vid_in_irq).
// raw: the record as last written, +0
// PORTA every scan line (nplayer's steps'; the record's own at LN-11 one more, cplayer's only one); n: each encoder axis's count, x port 1, x
// port 2, y port 1, y port 2, free running, the interrupt's alone (vpad_scan keeps what it took in c: nothing
// read-modify-written by both); sk: SKSTAT as written, held until the KBCODE written a line after it, then both in raw
// together (a key raw shows down has its own code there, whenever ns_frame takes its snapshot: both players read SKSTAT
// first for that, and a snapshot between the two writes had the new SKSTAT with the key before's code, a P after an
// ESC a false quit); dec: each port's decoder (vpad.c's vpad_dev), 16 two-bit entries: entry (o << 2 | n) for an
// axis's two lines in the last sample (o) and this one (n), 00 none, 01 +1, 11 -1
typedef struct { uint8_t raw[RAW_REGS]; int16_t n[4]; uint8_t sk; uint32_t dec[2]; } vpad_irq_t;
extern volatile vpad_irq_t vpad_irq;

// one write r (< RAW_REGS) of byte b; PORTA's (r 0) also through the decoders when it changed: an axis's lines then
// and now as its entry's number in m's nibbles, x port 1, x port 2 ((o & 0x33) << 2 | (b & 0x33)), y port 1, y
// port 2 (bits 2-3, 6-7 the same, from bit 8); SKSTAT's into sk, KBCODE's with it. Inline in vid_in_irq (every scan
// line: about 120 cycles an interrupt, PORTA unchanged; about 77 more changed) and in vsim's model of it. PORTA's
// test first: the line's write takes no other
static inline __attribute__((always_inline)) void vpad_in(uint32_t r, uint32_t b)
{
	if (!r) {
		uint32_t o = vpad_irq.raw[0];
		vpad_irq.raw[0] = b;
		if (o != b)
			for (uint32_t a = 0, m = (o & 0x33) << 2 | (b & 0x33) | ((o & 0xCC) | (b & 0xCC) >> 2) << 8; a < 4; a++, m >>= 4)
				vpad_irq.n[a] += (int32_t)(vpad_irq.dec[a & 1] >> ((m & 15) << 1) << 30) >> 30;
	} else if (r == RAW_SKSTAT)
		vpad_irq.sk = b;
	else {
		vpad_irq.raw[r] = b;
		if (r == RAW_KBCODE)
			vpad_irq.raw[RAW_SKSTAT] = vpad_irq.sk;
	}
}

// a frame's record and counts (vpad_irq.n) -> both ports (x's seen bits, dev, sp kept); a key newly down (KBCODE) ->
// a setting, any other key nothing
void    vpad_scan(const uint8_t r[RAW_REGS], const volatile int16_t n[4], vpad_t p[2]);
void    vpad_set(uint8_t k, vpad_t p[2]);
unsigned vpad_ways(vpad_t *v, unsigned l);				// a port's lines (1 down), once a field: the ways pushed, or rolled (vpad.c)
#define VPAD_BALL(v)	((v)->was & 16)
#define VPAD_MENU		64		// in was: a menu's session (the music player's), not a game's: vpad_scan makes a ball's lines its ways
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
int nes_pause_key(const uint8_t r[RAW_REGS]);				// P down

#endif
