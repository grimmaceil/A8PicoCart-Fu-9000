/**
 * The virtual pad, pure C, no SDK: see vpad.h.
 */
#include "vpad.h"

volatile vpad_irq_t vpad_irq;

/*
 The record to both ports' pads (HRM: PORTA, TRIG, CONSOL, SKSTAT, every one 0 = down). Sticks: PORTA's low
 nibble port 1's up, down, left, right, its high nibble port 2's. A: the port's trigger (bit 0). B: its Joy2B+
 button 2, or SHIFT (pad 1) / SPACE (pad 2), vpad_b. NES Select and Start: SELECT and START
 (CONSOL bits 1, 0), both ports'. Joy2B+ (github.com/ascrnet/Joy2Bplus: its wiring picture, TestJ2b.asm;
 E3-facts.md, part 1): buttons 2 and 3 short pin 9 (POT0; port 2 POT2) and pin 5 (POT1; POT3) to ground against a
 330 ohm pull-up from pin 7: up, the line charges at once (a count of about 1); down, never (228). 228 is also a
 line with nothing on it (a plain stick), so a line is a Joy2B+'s only once it has read below 228 this session
 (TestJ2b's rule; ns_open clears it), and then 228 is its button down. A paddle reads as such a line (down at
 228): paddles are paddles in the 2600 and 5200 cores and in the NES's Arkanoid. SPACE is the one ordinary key here (POKEY has
 one at a time: ESC and P wait until it is let go), so every button holds with every other. (The owner's words, "228 is open", say the other polarity: the owner's own pad, read in
 BASIC as PADDLE(0) and (1) with each button up and held, settles it before this goes on the cart: E3-design.md 0.4.)
*/
void vpad_scan(const uint8_t r[RAW_REGS], vpad_t p[2])
{
	unsigned c = ~r[RAW_CONSOL], s = (c & 2) << 1 | (c & 1) << 3;	// the console keys down; SELECT, START -> bits 2, 3
	unsigned k = vpad_b(r);
	for (int i = 0; i < 2; i++) {
		vpad_t *v = &p[i];
		uint8_t a = r[RAW_POT0 + 2 * i], b = r[RAW_POT0 + 2 * i + 1];
		unsigned x = (v->x | (a < VPAD_POT_OPEN) << 6 | (b < VPAD_POT_OPEN) << 7) & 0xC0;	// lines seen charging
		x |= (a == VPAD_POT_OPEN && x >> 6 & 1) | (b == VPAD_POT_OPEN && x >> 7) << 1;	// such a line at 228: down
		v->x = x;
		v->b = (~r[RAW_PORTA] >> 4 * i & 0x0F) << 4 | s | ((k >> i | x) & 1) << 1 | (~r[RAW_TRIG0 + i] & 1);
		v->pot[0] = a, v->pot[1] = b;
	}
}

// a core's pad from a port's: bit i of it is vpad bit m[i] (b's 0-7, x's 8-15); 8 bytes of flash a core
uint8_t vpad_core(const vpad_t *p, const uint8_t m[8])
{
	unsigned w = p->b | p->x << 8, r = 0;
	for (int i = 0; i < 8; i++)
		r |= (w >> m[i] & 1) << i;
	return r;
}
const uint8_t vpad_nes[8] = {0, 1, 2, 3, 4, 5, 6, 7};	// the NES: b as it is (button 3, x bit 1, unused: the pad has two)
const uint8_t vpad_gb[8] = {0, 1, 2, 3, 7, 6, 4, 5};	// the Game Boy: as its joypad register has them, A B Select Start, Right Left Up Down

// S (the user, 2026-12-25): the two joystick ports changed over, as if their plugs were, and back: all a pad keeps of its port
// goes to the other pad; SHIFT stays pad 1's B, SPACE pad 2's
void vpad_swap(vpad_t p[2])
{
	vpad_t t = p[0];
	p[0] = p[1], p[1] = t;
	p[0].sw = p[1].sw ^= 1;
}

void vpad_ports(uint8_t r[RAW_REGS])
{
	static const uint8_t a[3] = {RAW_TRIG0, RAW_POT0, RAW_POT0 + 1}, b[3] = {RAW_TRIG1, RAW_POT0 + 2, RAW_POT0 + 3};
	r[RAW_PORTA] = r[RAW_PORTA] << 4 | r[RAW_PORTA] >> 4;
	for (int i = 0; i < 3; i++) {
		uint8_t t = r[a[i]];
		r[a[i]] = r[b[i]], r[b[i]] = t;
	}
}

// a key down (SKSTAT bit 2 low, read a line before KBCODE and taken with it: a down key's own code) and its code
// (bits 6-7, SHIFT and CONTROL, not looked at): ESC $1C, P $0A, M $25
int nes_quit_key(const uint8_t r[RAW_REGS]) { return !(r[RAW_SKSTAT] & 4) && (r[RAW_KBCODE] & 0x3F) == 0x1C; }
int nes_pause_key(const uint8_t r[RAW_REGS])
{
	int k = r[RAW_SKSTAT] & 4 ? 0 : r[RAW_KBCODE] & 0x3F;
	return k == 0x0A ? 1 : k == 0x25 ? 2 : 0;
}
