// Host tests for osd.c, the menu in a console game's pause: each console's lines as text (read back out of the picture by the font), stick, trigger and keys, the values it
// changes, a list longer than the band, the rows around it untouched.
#include <stdio.h>
#include <string.h>
#include "osd.h"
#include "save.h"
#include "font8.h"
#include <stdlib.h>
int cv_frame(void) { return 1; }	// (video.c's)
static int saves; static const char *no;	// (save.c's: how often, what they answer)
const char *save_close(void) { saves++; return no; }
const char *set_save(void) { saves += 16; return 0; }
static uint8_t win[8192], bot[8192], in[RAW_REGS];
static int bad;
#define CHECK(c, ...) do { if (!(c)) bad++, printf("FAIL %d: ", __LINE__), printf(__VA_ARGS__), putchar('\n'); } while (0)
static const char *line(osd_t *o, int r)		// the band's line r as text, * before it: inverse
{
	static char t[4][24]; static int k; char *s = t[++k & 3], *q = s;
	int y = o->y + r * OSD_LINE, x = *cv_row(y) & 1 ? 0xFF : 0;
	if (x) *q++ = '*';
	for (int c = 0; c < 20; c++) {
		int g, l;
		for (g = 0; g < 96; g++) {
			for (l = 0; l < 8; l++) {
				int v = 0;
				for (int i = 0; i < 8; i++) { int two = cv_row(y + 1 + l)[2 * c + i / 4] >> (6 - 2 * (i & 3)) & 3; v = v << 1 | (two & 1); if (two != 3 && two) bad++; }
				if (v != (font8[g][l] ^ x)) break;
			}
			if (l == 8) break;
		}
		*q++ = g < 96 ? g + 32 : '~';
	}
	while (q > s && q[-1] == ' ') q--;
	*q = 0;
	return s;
}
static osd_t o; static vpad_t p[2]; static int m;
static int press(int port, int key)			// a stick's lines (PORTA, active low), or fire (0x100), or a key; then all up
{
	int r;
	in[RAW_PORTA] = 0xFF ^ (port & 0xFF), in[RAW_TRIG0] = !(port & 0x100), in[RAW_SKSTAT] = key < 0 ? 0xFF : 0xFB, in[RAW_KBCODE] = key;
	r = osd_field(&o, m, p, in);
	CHECK(!r, "%d while it is down", r);		// (the game would get the press)
	in[RAW_PORTA] = 0xFF, in[RAW_TRIG0] = in[RAW_TRIG1] = 1, in[RAW_SKSTAT] = 0xFF;
	return osd_field(&o, m, p, in);
}
static void roll(int x, int y)				// a trak-ball's counts (its motion lines rise and fall once each), a field an edge, and it stays as it is
{
	static uint8_t l = 0xFF;
	for (int a = 0; a < 2; a++)
		for (int n = a ? y : x, k = 0; k < abs(n); k++) {
			l &= ~(2 << 2 * a), in[RAW_PORTA] = l, osd_field(&o, m, p, in);
			l = (l & ~(1 << 2 * a)) | (2 | (n > 0)) << 2 * a, in[RAW_PORTA] = l, osd_field(&o, m, p, in);		// (the direction is latched as the motion rises)
		}
}
static int fire(void) { in[RAW_TRIG0] = 0, osd_field(&o, m, p, in), in[RAW_TRIG0] = 1; return osd_field(&o, m, p, in); }
enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, FIRE = 0x100 };
static void start(int mach)
{
	m = mach, memset(&o, 0, sizeof o), memset(p, 0, sizeof p), memset(win, 0x5A, sizeof win), memset(bot, 0x5A, sizeof bot);
	cv.top = win, cv.bot = bot, cv.sw = 0x3F, cv.key = 0xFF;
	memset(in, 0xFF, sizeof in), in[RAW_TRIG0] = in[RAW_TRIG1] = 1;
	in[RAW_SKSTAT] = 0xFB, in[RAW_KBCODE] = 0x0A, in[RAW_PORTA] = 0xFF ^ DOWN;		// (P, a stick already down: nothing of it counts)
	osd_open(&o, m), osd_field(&o, m, p, in);
	in[RAW_SKSTAT] = in[RAW_PORTA] = 0xFF, osd_field(&o, m, p, in);
}
static void is(const char *const *want, int n)
{
	CHECK(o.n == (n < OSD_ROWS ? n : OSD_ROWS) * OSD_LINE && o.y + o.n / 2 == 120, "%d lines from %d", o.n, o.y);
	for (int r = 0; r < o.n / OSD_LINE; r++)
		CHECK(!strcmp(line(&o, r), want[r]), "line %d: \"%s\", not \"%s\"", r, line(&o, r), want[r]);
}

int main(void)
{
	// the Game Boy: every line, the first in hand; a value both ways and no further; fire: the next, round
	start(CV_GB);
	in[RAW_TRIG0] = 0, osd_open(&o, m), osd_field(&o, m, p, in), in[RAW_TRIG0] = 1;
	CHECK(!osd_field(&o, m, p, in), "fire was down as it opened");
	is((const char *[]){"* Go on", " View          Full", " Brightness       4", " Equalizer      Off", " High pass      Off", " Low pass       Off", " Ports          1 2", " Save prefs", " End the game"}, 9);
	for (int y = 0; y < 239; y++)
		CHECK((cv_row(y)[0] == 0x5A) == (y < o.y || y >= o.y + o.n), "row %d", y);
	CHECK(press(FIRE, -1) == 1, "fire on Go on");
	press(DOWN, -1), press(DOWN, -1), press(RIGHT, -1), press(RIGHT, -1);
	CHECK(set.gb_light == 4 && !strcmp(line(&o, 2), "* Brightness       5") && !strcmp(line(&o, 0), " Go on"), "brightness %d, %s", set.gb_light, line(&o, 2));
	press(FIRE, -1);
	CHECK(set.gb_light == 0, "fire at the end: %d", set.gb_light);
	press(LEFT, -1), press(RIGHT, -1);
	CHECK(set.gb_light == 1, "left at the start: %d", set.gb_light);
	set.gb_light = 3;
	// keys: the arrows with CTRL or not, RETURN; up from the first line is the last, whose fire ends the game
	press(0, 0x8E), press(0, 0x06);
	CHECK(set.gb_size == 0, "left");
	press(0, 0x07);
	CHECK(set.gb_size == 1 && !strcmp(line(&o, 1), "* View           1:1"), "%s", line(&o, 1));
	press(0, 0x06), press(UP, -1), press(UP, -1);
	CHECK(o.sel == 8 && press(0, 0x0C) == 2, "RETURN on End the game");
	press(DOWN, -1);
	CHECK(o.sel == 0 && osd_key(0x0E) && osd_key(0x21) && !osd_key(0x17), "round, the keys");
	// held: once
	in[RAW_PORTA] = 0xFF ^ DOWN;
	for (int i = 0; i < 60; i++) osd_field(&o, m, p, in);
	CHECK(o.sel == 1, "held: %d", o.sel);
	in[RAW_PORTA] = 0xFF, osd_field(&o, m, p, in);
	// the sound: the bands' lines are there while the equalizer is on; -12 to +12 dB and no further; the corners, the music player's
	press(DOWN, -1), press(DOWN, -1), press(RIGHT, -1);
	CHECK(set.mus.on == 1 && !strcmp(line(&o, 3), "* Equalizer       On") && !strcmp(line(&o, 4), " - 62Hz         0dB") && !strcmp(line(&o, 7), " - 500Hz        0dB"), "%s,%s", line(&o, 3), line(&o, 4));
	press(DOWN, -1);
	for (int i = 0; i < 8; i++) press(LEFT, -1);
	CHECK(set.mus.eq[0] == -6 && !strcmp(line(&o, 4), "* - 62Hz       -12dB"), "%d %s", set.mus.eq[0], line(&o, 4));
	for (int i = 0; i < 14; i++) press(RIGHT, -1);
	CHECK(set.mus.eq[0] == 6 && !strcmp(line(&o, 4), "* - 62Hz       +12dB"), "%d %s", set.mus.eq[0], line(&o, 4));
	for (int i = 0; i < 6; i++) press(DOWN, -1);
	press(LEFT, -1);
	CHECK(set.mus.eq[6] == -1 && !strcmp(line(&o, 7), "* - 4kHz        -2dB"), "%d %s", set.mus.eq[6], line(&o, 7));
	press(DOWN, -1), press(LEFT, -1), press(RIGHT, -1), press(RIGHT, -1);
	CHECK(set.mus.high == 2 && !strcmp(line(&o, 7), "* High pass     60Hz"), "%d %s", set.mus.high, line(&o, 7));
	press(DOWN, -1), press(FIRE, -1);
	CHECK(set.mus.low == 1 && !strcmp(line(&o, 7), "* Low pass      6kHz"), "%d %s", set.mus.low, line(&o, 7));
	for (int i = 0; i < 9; i++) press(UP, -1);
	press(LEFT, -1);
	CHECK(!set.mus.on && !strcmp(line(&o, 0), " View          Full") && !strcmp(line(&o, 2), "* Equalizer      Off") && !strcmp(line(&o, 7), " End the game"), "the list short again: %s, %s", line(&o, 0), line(&o, 7));
	memset(&set.mus, 0, sizeof set.mus);
	// Save prefs: the game's and the settings, once a fire, the menu stays; left and right are nothing to it
	for (int i = 0; i < 4; i++) press(DOWN, -1);
	press(RIGHT, -1);
	CHECK(!saves && !strcmp(line(&o, 6), "* Save prefs"), "%d %s", saves, line(&o, 6));
	CHECK(!press(FIRE, -1) && saves == 17 && !strcmp(line(&o, 6), "* Save prefs    Done"), "%d %s", saves, line(&o, 6));
	no = "Drive full: not saved", press(0, 0x0C);
	CHECK(saves == 34 && !strcmp(line(&o, 6), "* Save prefs  Failed"), "%d %s", saves, line(&o, 6));
	no = 0;

	// the 2600: its switches, both sticks move the menu; the ports by the key the core must see
	start(CV_VCS);
	is((const char *[]){"* Go on", " Picture      Color", " Left difficulty  B", " Right difficulty B", " Memory card     In", " Ports          1 2", " Save prefs", " End the game"}, 8);
	press(DOWN << 4, -1), press(LEFT << 4, -1), press(DOWN, -1), press(RIGHT, -1);
	CHECK(cv.sw == (0x3F ^ 8 ^ 0x40) && !strcmp(line(&o, 1), " Picture      B & W") && !strcmp(line(&o, 2), "* Left difficulty  A"), "$%02X", cv.sw);
	press(DOWN, -1), press(DOWN, -1), press(FIRE, -1);
	CHECK(set.nocard == 1 && !strcmp(line(&o, 4), "* Memory card    Out"), "%s", line(&o, 4));
	press(LEFT, -1), press(DOWN, -1), press(FIRE, -1);
	CHECK(!set.nocard && cv.key == 0x3E && !strcmp(line(&o, 5), "* Ports          2 1"), "$%02X %s", cv.key, line(&o, 5));
	press(FIRE, -1);
	CHECK(cv.key == 0xFF, "the ports back: $%02X", cv.key);

	cv.key = 0x17, press(FIRE, -1);
	CHECK(cv.key == 0x3E, "after a Z: $%02X", cv.key);

	// the 7800 and the 5200: the same table (their field: test_a78.c, test_a52.c)
	start(CV_A78);
	is((const char *[]){"* Go on", " Picture      Color", " Memory card     In", " Ports          1 2", " Save prefs", " End the game"}, 6);
	press(DOWN, -1), press(RIGHT, -1), press(DOWN, -1), press(RIGHT, -1);
	CHECK(set.grey == 1 && set.nocard == 1 && !strcmp(line(&o, 1), " Picture       Grey") && !strcmp(line(&o, 2), "* Memory card    Out"), "%s", line(&o, 1));
	set.grey = set.nocard = 0;
	start(CV_A52);
	is((const char *[]){"* Go on", " Ports          1 2", " End the game"}, 3);

	// the NES: more lines than the band; a port's device sets its decoder; a stick goes on moving the menu after it, and a trak-ball does: four counts a line, its button is fire
	start(CV_NES);
	is((const char *[]){"* Go on", " Picture     Smooth", " View          Full", " Equalizer      Off", " High pass      Off", " Low pass       Off", " Port 1       Stick", " Speed 1          8"}, 13);
	press(DOWN, -1), press(FIRE, -1), press(DOWN, -1);
	for (int i = 0; i < 4; i++) press(DOWN, -1);
	press(RIGHT, -1);
	CHECK(set.sharp == 1 && p[0].dev == 1 && !p[1].dev && vpad_irq.dec[0] && !vpad_irq.dec[1] && !strcmp(line(&o, 6), "* Port 1   Trak-ball"), "%s", line(&o, 6));
	press(DOWN, -1), press(UP, -1);
	CHECK(o.sel == 6, "the stick after Trak-ball: %d", o.sel);
	roll(0, -3 * OSD_ROLL / 2), roll(0, 3 * OSD_ROLL / 2);		// (its first roll shows what it is)
	o.sel = 6, roll(0, -3 * OSD_ROLL / 2 - 1);		// (- 1: as it turns back an edge has the old way)
	CHECK(o.sel == 3 && !set.mus.on && p[0].dev == 1, "rolled up three: %d", o.sel);
	roll(0, 3 * OSD_ROLL / 2 + 1);
	CHECK(o.sel == 6, "and down: %d", o.sel);
	roll(OSD_ROLL / 2, 0);
	CHECK(p[0].dev == 2, "right: %d", p[0].dev);
	vpad_set(0x2D, p), fire();
	CHECK(p[0].dev == 2, "its button: %d", p[0].dev);
	vpad_set(0x2D, p), roll(0, -3 * OSD_ROLL - 1);
	CHECK(o.sel == 0 && fire() == 1, "its button on Go on: %d", o.sel);
	in[RAW_PORTA] = 0xFF, press(UP, -1), press(UP, -1), o.sel = 0, press(DOWN, -1);
	CHECK(o.sel == 1, "a stick again: %d", o.sel);
	o.sel = 6, vpad_set(0x3A, p);
	for (int i = 1; i <= OSD_ROLL + 2; i++) in[RAW_PORTA] = 0xFC | "\3\1\0\2"[i & 3], osd_field(&o, m, p, in);
	CHECK(o.sel == 7, "a driving controller clockwise: %d", o.sel);
	in[RAW_PORTA] = 0xFF, vpad_set(0x2D, p), o.sel = 6, press(UP, -1), press(UP, -1), o.sel = 6, o.top = 0, press(0, -1);
	press(0, 0x0F), press(0, 0x06);
	CHECK(p[0].sp == 1 && !strcmp(line(&o, 7), "* Speed 1          7"), "speed %d", p[0].sp);
	for (int i = 0; i < 5; i++) press(0, 0x0F);
	CHECK(o.top == 5 && !strcmp(line(&o, 7), "* End the game") && !strcmp(line(&o, 0), " Low pass       Off"), "%d %s", o.top, line(&o, 7));
	press(0, 0x0F);
	CHECK(o.top == 0 && !strcmp(line(&o, 0), "* Go on"), "%s", line(&o, 0));
	printf("test_osd (the lines, stick and keys, the values, the ports, a long list): %s\n", bad ? "FAIL" : "PASS");
	return bad != 0;
}
