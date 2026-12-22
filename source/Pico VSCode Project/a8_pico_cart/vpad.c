/**
 * The virtual pad, pure C, no SDK: see vpad.h.
 */
#include "vpad.h"

/*
 The pads (bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right)
 from the Atari's inputs, every one 0 = down (HRM: PORTA, TRIG, CONSOL,
 SKSTAT). Sticks: PORTA's low nibble player 1's up, down, left, right, its
 high nibble player 2's. A: the triggers (bit 0; the rest of TRIG not looked
 at). B: SHIFT (SKSTAT bit 3) for player 1, START (CONSOL bit 0) for player
 2. NES Select and Start: SELECT and OPTION (CONSOL bits 1, 2), both
 players'. None is an ordinary key (KBCODE holds one key at a time; SHIFT, in
 SKSTAT, and the console keys, in GTIA's CONSOL, read beside it), so every
 button holds with every other.
*/
void nes_pads(const uint8_t in[6], uint8_t pad[2])
{
	unsigned c = ~in[3] & 7, s = (c & 6) << 1;	// the console keys down; SELECT, OPTION -> bits 2, 3
	pad[0] = (~in[0] & 0x0F) << 4 | s | (~in[4] & 8) >> 2 | (~in[1] & 1);
	pad[1] = (~in[0] & 0xF0) | s | (c & 1) << 1 | (~in[2] & 1);
}

// a key down (SKSTAT bit 2 low) and its code (KBCODE, bits 6-7 SHIFT and CONTROL not looked at): ESC $1C, P $0A
int nes_quit_key(const uint8_t in[6]) { return !(in[4] & 4) && (in[5] & 0x3F) == 0x1C; }
int nes_pause_key(const uint8_t in[6]) { return !(in[4] & 4) && (in[5] & 0x3F) == 0x0A; }
