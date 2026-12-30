/**
 * The menu in a console game's pause (osd.h): a table of lines, the controls, the text. In flash, core 0's, in a pause alone: no game's frame runs any of it
 */
#include <string.h>
#include "osd.h"
#include "save.h"
extern const uint8_t font8[96][8];		// (music.c's)

enum { NES = 1 << CV_NES, GB = 1 << CV_GB, VCS = 1 << CV_VCS, A52 = 1 << CV_A52, A78 = 1 << CV_A78, ALL = NES | GB | VCS | A52 | A78 };
enum { VAL, GO, END, SAVE, PORTS, DEV, SPEED, BAND };	// a line's kind: VAL n values of bits sh on in *v; BAND: the equalizer's *v, -6 to 6, shown while that is on; DEV, SPEED: the port sh's (vpad_set's keys)
static const char db[] = "-12dB\0-10dB\0" "-8dB\0" "-6dB\0" "-4dB\0" "-2dB\0" "0dB\0" "+2dB\0" "+4dB\0" "+6dB\0" "+8dB\0" "+10dB\0" "+12dB";
#define EQ(i, name)	{NES | GB, BAND, 13, 0, (uint8_t *)&set.mus.eq[i], name, db}
static const struct { uint8_t m, kind, n, sh, *v; const char *name, *word; } item[] = {		// (word: the values', each after the one before's 0)
	{ALL, GO, 1, 0, 0, "Go on", ""},
	{NES, VAL, 2, 0, &set.sharp, "Picture", "Smooth\0Sharp"},
	{NES, VAL, 2, 0, &set.aspect, "View", "Full\0Aspect"},
	{GB, VAL, 2, 0, &set.gb_size, "View", "Full\0" "1:1"},
	{GB, VAL, 5, 0, &set.gb_light, "Brightness", "1\0" "2\0" "3\0" "4\0" "5"},
	{VCS, VAL, 2, 3, &cv.sw, "Picture", "B & W\0Color"},
	{A78, VAL, 2, 0, &set.grey, "Picture", "Color\0Grey"},
	{VCS, VAL, 2, 6, &cv.sw, "Left difficulty", "B\0A"},
	{VCS, VAL, 2, 7, &cv.sw, "Right difficulty", "B\0A"},
	{VCS | A78, VAL, 2, 0, &set.nocard, "Memory card", "In\0Out"},
	{NES | GB, VAL, 2, 0, &set.mus.on, "Equalizer", "Off\0On"},
	EQ(0, "- 62Hz"), EQ(1, "- 125Hz"), EQ(2, "- 250Hz"), EQ(3, "- 500Hz"), EQ(4, "- 1kHz"), EQ(5, "- 2kHz"), EQ(6, "- 4kHz"),		// (the player's names)
	{NES | GB, VAL, 9, 0, &set.mus.high, "High pass", tone_high},
	{NES | GB, VAL, 8, 0, &set.mus.low, "Low pass", tone_low},
	{NES, DEV, 3, 0, 0, "Port 1", "Stick\0Trak-ball\0Driving"},
	{NES, SPEED, 8, 0, 0, "Speed 1", "1\0" "2\0" "3\0" "4\0" "5\0" "6\0" "7\0" "8"},
	{NES, DEV, 3, 1, 0, "Port 2", "Stick\0Trak-ball\0Driving"},
	{NES, SPEED, 8, 1, 0, "Speed 2", "1\0" "2\0" "3\0" "4\0" "5\0" "6\0" "7\0" "8"},
	{ALL, PORTS, 2, 0, 0, "Ports", "1 2\0" "2 1"},
	{ALL ^ A52, SAVE, 1, 0, 0, "Save prefs", ""},		// (the game's, the memory card, the settings: what a session's end writes)
	{ALL, END, 1, 0, 0, "End the game", ""},
};
#define ITEMS	(int)(sizeof item / sizeof *item)

static int nth(int m, int k)		// the machine's line k, its place in item; past the last: ITEMS
{
	int i = -1;
	for (k++; k; k--)
		while (++i < ITEMS && (!(item[i].m >> m & 1) || (item[i].kind == BAND && !set.mus.on)));
	return i;
}
static int lines(int m)
{
	int n = 0;
	while (nth(m, n) < ITEMS)
		n++;
	return n;
}
static int value(int i, const vpad_t p[2])
{
	const vpad_t *q = &p[item[i].sh ^ p->sw];
	switch (item[i].kind) {
	case VAL: return *item[i].v >> item[i].sh & (item[i].n == 2 ? 1 : 255);
	case BAND: return (int8_t)*item[i].v + 6;
	case PORTS: return p->sw ^ (cv.key == 0x3E);		// (S: as the game goes on, session.h: the 2600's core must see the key)
	case DEV: return q->dev;
	case SPEED: return 7 - q->sp;
	}
	return 0;
}
static void change(int i, int to, vpad_t p[2])
{
	static const uint8_t key[11] = {0x01, 0x2D, 0x3A, 0x1F, 0x1E, 0x1A, 0x18, 0x1D, 0x1B, 0x33, 0x35};		// J T D, 1 to 8
	switch (item[i].kind) {
	case VAL: *item[i].v ^= (value(i, p) ^ to) << item[i].sh; break;
	case BAND: *item[i].v = to - 6; break;
	case PORTS: cv.key = cv.key == 0x3E ? 0xFF : 0x3E; break;
	case DEV: vpad_set(key[to] | item[i].sh << 7, p); break;
	case SPEED: vpad_set(key[3 + to] | item[i].sh << 7, p); break;
	}
}

bool osd_key(uint8_t k) { return k == 0x0E || k == 0x0F || k == 0x06 || k == 0x07 || k == 0x0C || k == 0x21; }

void osd_open(osd_t *o, int m)
{
	int n = lines(m);
	o->n = (n < OSD_ROWS ? n : OSD_ROWS) * OSD_LINE, o->y = 120 - o->n / 2;
	o->sel = o->top = 0, o->held = 0xFF;		// (what is down as it opens counts once it was up)
}

int osd_field(osd_t *o, int m, vpad_t p[2], const uint8_t *in)
{
	uint8_t k = in[RAW_SKSTAT] & 4 ? 0xFF : in[RAW_KBCODE] & 0x3F, now = 0;		// up 1, down 2, left 4, right 8, fire 16
	int roll = 0;
	for (int i = 0; i < 2; i++) {			// (whatever the port is set to: what is in it shows itself, vpad_ways)
		vpad_t *v = &p[i ^ p->sw];
		int w = vpad_ways(v, ~in[RAW_PORTA] >> 4 * i & 15);
		now |= !in[RAW_TRIG0 + i] << 4;
		if (!VPAD_BALL(v))
			now |= w;
		else {
			w >>= v->dev == 2 ? 2 : 0;		// (a driving controller goes up and down, fire is the next value)
			for (int a = 0; a < 2; a++, w >>= 2)
				if ((o->roll[a] += (w >> 1 & 1) - (w & 1)) == OSD_ROLL || o->roll[a] == -OSD_ROLL)
					roll = (o->roll[a] < 0 ? 1 : 2) << 2 * a, o->roll[0] = o->roll[1] = 0;		// (a line on: the other way's drift is forgotten)
		}
	}
	now |= k == 0x0E ? 1 : k == 0x0F ? 2 : k == 0x06 ? 4 : k == 0x07 ? 8 : k == 0x0C || k == 0x21 ? 16 : 0;		// - = + *, RETURN, SPACE
	uint8_t down = (now & ~o->held) | roll;
	bool fire = o->held == 16 && !now;		// (let go: the game mustn't get the press. Not what was down as the menu opened: bit 7, till all are up)
	o->held = now | (now ? o->held & 128 : 0);
	int i = nth(m, o->sel), n = lines(m);
	if (down & 28 && item[i].n > 1) {
		int v = value(i, p), to = down & 4 ? v - 1 : v + 1;
		if (down & 16 && to == item[i].n)
			to = 0;				// (fire: round)
		if (to >= 0 && to < item[i].n)
			change(i, to, p);
	} else if (fire && item[i].kind == SAVE) {
		const char *a = save_close(), *b = set_save();
		o->said = a || b ? "Failed" : "Done";
	} else if (fire && item[i].n == 1)
		return item[i].kind == GO ? 1 : 2;
	else if (down & 3)
		o->sel = (o->sel + (down & 1 ? n - 1 : 1)) % n;
	int rows = o->n / OSD_LINE;
	n = lines(m) - rows;		// (the equalizer turned off takes its bands' lines away)
	o->top = o->top > n ? n : o->top;
	o->top = o->sel < o->top ? o->sel : o->sel >= o->top + rows ? o->sel - rows + 1 : o->top;

	for (int r = 0; r < rows; r++) {
		char t[20];
		uint8_t x = o->top + r == o->sel ? 0xFF : 0;
		i = nth(m, o->top + r);
		const char *w = item[i].kind == SAVE && o->said ? o->said : cv_word(item[i].word, value(i, p));
		memset(t, ' ', sizeof t);
		memcpy(t + 1, item[i].name, strlen(item[i].name)), memcpy(t + 19 - strlen(w), w, strlen(w));
		for (int l = 0; l < OSD_LINE; l++) {
			uint8_t *d = cv_row(o->y + r * OSD_LINE + l);
			for (int c = 0; c < 20; c++) {
				int g = x ^ (l && l < 9 ? font8[t[c] - 32][l - 1] : 0), u;
				for (int h = 4; h >= 0; h -= 4)			// four pixels a byte, each its bit twice: codes 0 and 3
					u = g >> h & 15, u = (u | u << 2) & 0x33, u = (u | u << 1) & 0x55, *d++ = u * 3;
			}
		}
	}
	if (m == CV_VCS)		// (the Game Boy's own row colours hold black and white already, the NES's registers do)
		for (int y = 0; y < o->n; y++)
			cv.col[o->y + y] = 0x0E000000;
	return 0;
}
