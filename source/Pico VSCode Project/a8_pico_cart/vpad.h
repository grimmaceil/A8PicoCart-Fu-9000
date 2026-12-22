/**
 * The virtual pad: the Atari's inputs as the 6502 writes them raw (nplayer.asm: PORTA, TRIG0, TRIG1, CONSOL, SKSTAT,
 * KBCODE to $D5F8-$D5FD once a field) to a session's buttons and keys (vpad.c; pure C, no SDK: the firmware's
 * nes_session.h, the host tests). The plan's stage E grows it (Task E1: the NES's pad code moved here unchanged).
 */
#ifndef __VPAD_H__
#define __VPAD_H__

#include <stdint.h>

void nes_pads(const uint8_t in[6], uint8_t pad[2]);	// in: what the 6502 writes to $D5F8-$D5FD, raw: PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE
int  nes_quit_key(const uint8_t in[6]);		// ESC down
int  nes_pause_key(const uint8_t in[6]);	// P down

#endif
