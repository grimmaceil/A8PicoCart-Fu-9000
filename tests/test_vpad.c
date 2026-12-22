// Host tests for vpad.c, the virtual pad: the two NES pads and the session's keys from the six input registers the
// 6502 writes raw (moved from test_nes.c with the code, Task D1: the plan's E1)
#include <stdio.h>
#include <string.h>
#include "vpad.h"

static int failures, cases;
#define CHECK(c) do { cases++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

// nes_pads: bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right; all Atari inputs are 0 = down.
// The buttons (the user, 2026-12-20): A = the trigger; B = SHIFT for player 1, the START console key for player 2;
// NES Select = SELECT and NES Start = OPTION, both players'; P pauses, ESC ends the session. No pad button is an
// ordinary key, so every button can be held with every other.
static const uint8_t idle[6] = {0xFF, 1, 1, 7, 0xFF, 0xFF};	// PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE
static uint8_t in[6], pad[2];
static void set(int i, uint8_t v) { memcpy(in, idle, 6); in[i] = v; nes_pads(in, pad); }

static void pad_cases(void)
{
	nes_pads(idle, pad); CHECK(pad[0] == 0 && pad[1] == 0);
	// stick 1: PORTA bits 0-3 up, down, left, right; stick 2: bits 4-7
	set(0, 0xFE); CHECK(pad[0] == 0x10 && pad[1] == 0);
	set(0, 0xFD); CHECK(pad[0] == 0x20);
	set(0, 0xFB); CHECK(pad[0] == 0x40);
	set(0, 0xF7); CHECK(pad[0] == 0x80);
	set(0, 0xEF); CHECK(pad[1] == 0x10 && pad[0] == 0);
	set(0, 0xDF); CHECK(pad[1] == 0x20);
	set(0, 0xBF); CHECK(pad[1] == 0x40);
	set(0, 0x7F); CHECK(pad[1] == 0x80 && pad[0] == 0);
	set(1, 0); CHECK(pad[0] == 0x01 && pad[1] == 0);			// the triggers: A
	set(2, 0); CHECK(pad[1] == 0x01 && pad[0] == 0);
	set(4, 0xF7); CHECK(pad[0] == 0x02 && pad[1] == 0);		// SHIFT (SKSTAT bit 3 low): player 1's B
	set(3, 6); CHECK(pad[1] == 0x02 && pad[0] == 0);			// START (CONSOL bit 0 low): player 2's B
	set(3, 5); CHECK(pad[0] == 0x04 && pad[1] == 0x04);		// SELECT (bit 1): NES Select, both
	set(3, 3); CHECK(pad[0] == 0x08 && pad[1] == 0x08);		// OPTION (bit 2): NES Start, both
	memcpy(in, idle, 6); in[3] = 0; in[4] = 0xF7; in[1] = in[2] = 0; nes_pads(in, pad);
	CHECK(pad[0] == 0x0F && pad[1] == 0x0F);					// everything held at once reads
	memcpy(in, idle, 6); in[0] = 0; nes_pads(in, pad); CHECK(pad[0] == 0xF0 && pad[1] == 0xF0);
	// P ($0A) and ESC ($1C): SKSTAT bit 2 low and the code, bits 6-7 (SHIFT, CONTROL) ignored; never a pad bit
	memcpy(in, idle, 6); in[4] = 0xFB; in[5] = 0x0A; nes_pads(in, pad);
	CHECK(nes_pause_key(in) == 1 && nes_quit_key(in) == 0 && pad[0] == 0 && pad[1] == 0);
	in[5] = 0x4A; CHECK(nes_pause_key(in) == 1);				// with SHIFT
	in[5] = 0x8A; CHECK(nes_pause_key(in) == 1);				// with CONTROL
	in[5] = 0x1C; nes_pads(in, pad); CHECK(nes_quit_key(in) == 1 && nes_pause_key(in) == 0 && pad[0] == 0 && pad[1] == 0);
	in[5] = 0xDC; CHECK(nes_quit_key(in) == 1);
	in[4] = 0xFF; in[5] = 0x0A; CHECK(nes_pause_key(in) == 0);	// the code of a key let go
	in[5] = 0x1C; CHECK(nes_quit_key(in) == 0);
	in[4] = 0xFB; in[5] = 0x17; nes_pads(in, pad); CHECK(nes_pause_key(in) == 0 && nes_quit_key(in) == 0 && pad[0] == 0 && pad[1] == 0);
	// the upper bits of TRIG and CONSOL are not looked at
	set(1, 0xFE); CHECK(pad[0] == 0x01);
	set(3, 0xFE); CHECK(pad[1] == 0x02 && pad[0] == 0);
}

int main(void)
{
	pad_cases();
	printf("test_vpad: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", cases, failures);
	return failures != 0;
}
