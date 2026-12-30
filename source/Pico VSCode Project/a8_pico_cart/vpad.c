/**
 * The virtual pad, pure C, no SDK: see vpad.h.
 */
#include "vpad.h"

volatile vpad_irq_t vpad_irq;

/*
 The decoders (vpad_irq.dec's words; vpad_in): entry (o << 2 | n) of an axis's two lines, at bits 2e-2e+1.
 0: a stick (the 1351 in its joystick mode too: 1351 UM 2.2, a move holds a stick line 20 ms): no count.
 0x7070: Atari's CX22 trak-ball in its trak-ball mode (field service manual FD100660, table 1-1 and the dual-mode
 schematic; the CX80 the same, Lee 1995, unless the owner's is the later ST-style one): an axis's first line its
 direction (x 1 right, y 1 down), its second the motion, a square wave a slot of the wheel; its 4013 latches the
 direction at the motion's rising edge, so a count there alone, signed by the direction then: (0, 1) -> 3 +1, -> 2 -1.
 Every edge (the old programs' way, twice the counts) would count a falling edge after a reversal with the old sign.
 0x3443C11C: the CX20 driving controller (HRM 7.8): x's two lines a Gray code, clockwise 00 10 11 01 (bits 1, 0), every
 change a count (16 a turn), clockwise +; a two-step change (no direction) none; y's lines read 11 (unused): none.
 Per-line samples see every count while each half of a motion wave, or each Gray state, lasts over a line: up to about
 7,800 trak-ball counts a second NTSC (7,780 PAL), 15,700 CX20 changes (980 turns)
*/
static const uint32_t vpad_dev[3] = {0, 0x00007070, 0x3443C11C};

/*
 A port's four lines (l, 1 down), once a field, to its ways (Up 1, Down 2, Left 4, Right 8). A trak-ball shows itself, no setting needed: its motion line (Down,
 Right) changes while its direction's (Up, Left) is down, both of a pair that no stick has down together; so from its first roll left or up. Then an axis whose motion
 line changed since the last field was rolled the way its direction's line says: at most speeds every second field or more (an edge late as it turns back). A stick shows
 itself again: a direction's line changes twice (an up, let go) with no motion between. Pots that charge are paddles, whose two buttons are a pair: never a ball.
 A driving controller (D) is a step of its Gray code: Left, Right
*/
unsigned vpad_ways(vpad_t *v, unsigned l)
{
	unsigned o = v->was & 15, e = l ^ o, m = e >> 1 & 5, f = v->was & 0x30;
	if (m)
		f = (f & 16) | (m & l & o && !(v->x & 0xC0)) << 4;
	else if (e)
		f = f & 32 ? 0 : f | 32;
	v->was = f | l;
	if (!(f & 16))
		return l;
	if (v->dev == 2) {
		static const uint8_t g[4] = {2, 1, 3, 0};		// (the lines, down 1, to the quarter clockwise: 00 10 11 01 as they read)
		unsigned d = (g[l & 3] - g[o & 3]) & 3;
		return d == 1 ? 8 : d == 3 ? 4 : 0;
	}
	return (m & 1 ? l & 1 ? 4 : 8 : 0) | (m & 4 ? l & 4 ? 1 : 2 : 0);
}

/*
 The record to both ports' pads (HRM: PORTA, TRIG, CONSOL, SKSTAT, every one 0 = down). Sticks: PORTA's low
 nibble port 1's up, down, left, right, its high nibble port 2's. A: the port's trigger (bit 0). B: its Joy2B+
 button 2, or SHIFT (pad 1) / SPACE (pad 2), vpad_b. NES Select and Start: SELECT and START
 (CONSOL bits 1, 0), both ports'. Joy2B+ (github.com/ascrnet/Joy2Bplus: its wiring picture, TestJ2b.asm;
 E3-facts.md, part 1): buttons 2 and 3 short pin 9 (POT0; port 2 POT2) and pin 5 (POT1; POT3) to ground against a
 330 ohm pull-up from pin 7: up, the line charges at once (a count of about 1); down, never (228). 228 is also a
 line with nothing on it (a plain stick), so a line is a Joy2B+'s only once it has read below 228 this session
 (TestJ2b's rule; ns_open clears it), and then 228 is its button down. A paddle reads as such a line (down at
 228): paddles are paddles only in the 2600 core (the owner). SPACE is the one ordinary key here (POKEY has
 one at a time: ESC and P wait until it is let go), so every button holds with every other. (The owner's words, "228 is open", say the other polarity: the owner's own pad, read in
 BASIC as PADDLE(0) and (1) with each button up and held, settles it before this goes on the cart: E3-design.md 0.4.)
 An encoder's port (dev, vpad_set; Task E4): its d-pad as a stick would push it, each frame the signs of its counts
 since the last over its speed (dx > 0 Right, < 0 Left; dy > 0 Down, < 0 Up), as Atari made the trak-ball a stick
 (the CX22's JS mode holds the direction while pulses come): none of the five games reads a ball, whose pulses read
 as a stick would be random directions; dx, dy stay for a core that reads counts. A stick's port: PORTA's lines,
 the newest sample (the NES's every scan line). A trak-ball there without its setting (vpad_ways): its ways, each held six fields after the last count
 seen (dx, dy count them down): a roll of about a whole number of counts a field looks still for some
*/
void vpad_scan(const uint8_t r[RAW_REGS], const volatile int16_t n[4], vpad_t p[2])
{
	unsigned c = ~r[RAW_CONSOL], s = (c & 2) << 1 | (c & 1) << 3;	// the console keys down; SELECT, START -> bits 2, 3
	unsigned k = vpad_b(r);
	for (int i = 0; i < 2; i++) {
		vpad_t *v = &p[i];
		uint8_t a = r[RAW_POT0 + 2 * i], b = r[RAW_POT0 + 2 * i + 1];
		unsigned x = (v->x | (a < VPAD_POT_OPEN) << 6 | (b < VPAD_POT_OPEN) << 7) & 0xC0;	// lines seen charging
		x |= (a == VPAD_POT_OPEN && x >> 6 & 1) | (b == VPAD_POT_OPEN && x >> 7) << 1;	// such a line at 228: down
		v->x = x;
		int d[2];
		for (int j = 0; j < 2; j++) {		// an encoder axis: the counts since the last scan, all taken, over 2^sp toward
			int q = (int16_t)(n[2 * j + (i ^ v->sw)] - v->c[j]);	// 0 (a rest under a step dropped: a roll slower than the
			v->c[j] += q;								// speed is none, a resting ball's jitter too)
			q = q < 0 ? -(-q >> v->sp) : q >> v->sp;
			d[j] = q > 127 ? 127 : q < -127 ? -127 : q;	// (a fast ball, a late frame: 156 a PAL field at most)
		}
		unsigned l = ~r[RAW_PORTA] >> 4 * i & 0x0F, w = vpad_ways(v, l), ball = v->dev | VPAD_BALL(v);
		if (!v->dev)
			vpad_irq.dec[i ^ v->sw] = ball ? vpad_dev[1] : 0;		// (where the port is read every line the counts say it too: no beat)
		if (!v->dev && ball) {
			d[0] = w & 8 || d[0] > 0 ? 6 : w & 4 || d[0] < 0 ? -6 : v->dx - (v->dx > 0) + (v->dx < 0);
			d[1] = w & 2 || d[1] > 0 ? 6 : w & 1 || d[1] < 0 ? -6 : v->dy - (v->dy > 0) + (v->dy < 0);
		}
		v->dx = d[0], v->dy = d[1];
		unsigned m = ball ? 0u | (d[1] < 0) | (d[1] > 0) << 1 | (d[0] < 0) << 2 | (d[0] > 0) << 3	// an encoder: its signs
			: l;																				// a stick: its lines
		v->b = m << 4 | s | ((k >> i | x) & 1) << 1 | (~r[RAW_TRIG0 + i] & 1);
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

// a setting key newly down (decision 6: for the session; the menu ROM unchanged): J, T, D a port's device (stick,
// trak-ball, driving controller), 1-8 its speed (8: a step a count, each lower half as fast); with CONTROL (KBCODE
// bit 7) port 2's; SHIFT (bit 6) not looked at (SHIFT is port 1's B: a setting works with B held). Each key sets one
// value, no cycling: the last pressed is the setting. Codes (HRM table 11): J $01, T $2D, D $3A; 1 $1F, 2 $1E, 3 $1A,
// 4 $18, 5 $1D, 6 $1B, 7 $33, 8 $35: none ESC's, P's or a NES button's ($FF, no key, none). Port p's decoder word is
// set here too (vid_in_irq reads it: one aligned word store)
// S $3E (the user, 2026-12-25): the two joystick ports changed over, as if their plugs were, and back: all a pad keeps of its port
// goes to the other pad; SHIFT stays pad 1's B, SPACE pad 2's. J, T, D and 1-8 go on naming the ports, not the pads
void vpad_set(uint8_t k, vpad_t p[2])
{
	if ((k & 0x3F) == 0x3E) {
		vpad_t t = p[0];
		p[0] = p[1], p[1] = t;
		p[0].sw = p[1].sw ^= 1;
	}
	vpad_t *v = &p[k >> 7 ^ p->sw];
	static const uint8_t key[11] = {0x01, 0x2D, 0x3A, 0x1F, 0x1E, 0x1A, 0x18, 0x1D, 0x1B, 0x33, 0x35};
	for (int i = 0; i < 11; i++)
		if ((k & 0x3F) == key[i]) {
			if (i < 3)
				v->dev = i, vpad_irq.dec[k >> 7] = vpad_dev[i];
			else
				v->sp = 10 - i;
		}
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
// (bits 6-7, SHIFT and CONTROL, not looked at): ESC $1C, P $0A
int nes_quit_key(const uint8_t r[RAW_REGS]) { return !(r[RAW_SKSTAT] & 4) && (r[RAW_KBCODE] & 0x3F) == 0x1C; }
int nes_pause_key(const uint8_t r[RAW_REGS]) { return !(r[RAW_SKSTAT] & 4) && (r[RAW_KBCODE] & 0x3F) == 0x0A; }
