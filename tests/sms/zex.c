/**
 * The Master System's Z80 (FW/sms/sms_z80.c as shipped) alone, on the PC, in 64K of RAM behind sms_wr. run_zex.sh builds and runs it
 *   zex             what an exerciser can't see: where a run ends, its clocks, the interrupt's place after EI, HALT, the NMI
 *   zex FILE.cim    zexdoc or zexall, a CP/M program: its two print calls come through OUT. Its output, then the clocks it took
 * Exits 0; 1 a test failed; 2 no file
 */
#include <stdio.h>
#include <string.h>
#include "sms/sms.h"

static uint8_t m[65536];
static sms_t s;
static int left, done, bad;

void sms_wr(sms_t *z, uint32_t a, uint32_t v) { (void)z; m[a] = v; }
uint32_t sms_in(sms_t *z, uint32_t p, int l) { (void)z, (void)p; left = l; return 0xFF; }
int sms_out(sms_t *z, uint32_t p, uint32_t v)
{
	(void)v;
	if (p == 1) {		// CP/M's call: C = 2 prints E, 9 the text at DE up to '$'
		if ((uint8_t)z->bc == 2) putchar((uint8_t)z->de);
		else for (uint16_t a = z->de; m[a] != '$'; a++) putchar(m[a]);
		fflush(stdout);
	}
	return p ? sms_irq(z) : (done = 1);		// port 0 is the end: back at once, so the clocks are exact
}

static void start(void)		// the program at $100, NOPs around it
{
	memset(m, 0, sizeof m), memset(&s, 0, sizeof s);
	for (int i = 0; i < 129; i++) s.map[i] = i < 128 ? m : m - 65536;
	s.pc = 0x100, s.sp = 0xF000, s.bc = 0x0302, s.hl = 0x4000, s.de = 0x5000, s.reg[1] = 0x20;		// (the frame interrupt on)
}
static void is(const char *what, const char *of, int got, int want)
{
	if (got != want) bad++, printf("FAIL %s: %s %d ($%X), want %d ($%X)\n", what, of, got, got, want, want);
}

// One z80_run of t clocks, with an interrupt waiting or not: what it returns, where it stands, and IN's third argument
static const struct { const char *what; uint8_t code[4]; uint8_t irq; int16_t t, back; uint16_t pc; int16_t left; } runs[] = {
	{"EI, one waiting: the next instruction, then back",	{0xFB},				1, 1000, 992, 0x102, 0},
	{"EI, none waiting: the run goes on",					{0xFB},				0, 12, 0, 0x103, 0},
	{"EI at a line's end: the next instruction too",		{0xFB},				0, 4, -4, 0x102, 0},
	{"EI, DI: on or off, the run comes back",				{0xFB, 0xF3},		1, 1000, 992, 0x102, 0},
	{"OUT (n),A raises one: back at once",					{0xD3, 2},			1, 1000, 989, 0x102, 0},
	{"OUT (C),A raises one",								{0xED, 0x79},		1, 1000, 988, 0x102, 0},
	{"OUT raises none",										{0xD3, 2},			0, 15, 0, 0x103, 0},
	{"IN A,(n): the clocks left after it",					{0xDB, 2},			0, 20, -3, 0x105, 9},
	{"IN A,(C)",											{0xED, 0x78},		0, 20, 0, 0x104, 8},
	{"IN past the line's end",								{0xDB, 2},			0, 5, -6, 0x102, -6},
	{"IN behind EI, one waiting: the whole line's",			{0xFB, 0xDB, 2},	1, 100, 85, 0x103, 85},
	{"INI",													{0xED, 0xA2},		0, 16, 0, 0x102, 0},
	{"OTIR, three bytes",									{0xED, 0xB3},		0, 58, 0, 0x102, 0},
	{"LDIR over a line's end: goes on at itself",			{0xED, 0xB0},		0, 30, -12, 0x100, 0},
	{"HALT: the line is over",								{0x76},				0, 100, 0, 0x101, 0},
	{"HALT: in NOPs of 4 clocks",							{0x76},				0, 50, -2, 0x101, 0},
	{"HALT in a line's last clock",							{0x76},				0, 1, -3, 0x101, 0},
	{"HALT behind EI, one waiting",							{0xFB, 0x76},		1, 100, 92, 0x102, 0},
	{"HALT behind a prefix",								{0xDD, 0x76},		0, 100, 0, 0x102, 0},
};

// sms_main's loop, 100 lines, the interrupt held: after the first it must be taken at `back` each time, every `clocks`
static void held(const char *what, const uint8_t handler[4], uint16_t back, int clocks)
{
	int n = 0;
	start(), memcpy(m + 0x38, handler, 4), s.st = 0x80, s.iff = 3;
	for (int line = 0, t = 0; line < 100; line++)
		for (t += 228; t > 0; t = z80_run(&s, t))
			if (sms_irq(&s) && s.iff & 1) {
				if (n++ && s.pc != back) { is(what, "taken at", s.pc, back); return; }
				z80_int(&s, 0x38), t -= 13;
			}
	is(what, "interrupts", n, (22800 + clocks - 1) / clocks);
}

int main(int c, char **v)
{
	if (c > 1) {
		FILE *f = fopen(v[1], "rb");
		start();
		if (!f || !fread(m + 0x100, 1, 0xE000, f)) return 2;
		m[0] = 0xD3, m[1] = 0;						// 0: OUT (0),A: the end
		m[5] = 0xD3, m[6] = 1, m[7] = 0xC9;			// 5: OUT (1),A; RET. The word at 6 is CP/M's top of memory too: the stack, below $C901
		long clocks = 0, t = 0;
		for (s.reg[1] = 0; !done; t = z80_run(&s, t + 1000000)) clocks += 1000000;
		printf("\n%ld clocks\n", clocks - t);
		return 0;
	}
	for (unsigned i = 0; i < sizeof runs / sizeof *runs; i++) {
		start(), memcpy(m + 0x100, runs[i].code, 4), s.st = runs[i].irq << 7, left = 0;
		is(runs[i].what, "returned", z80_run(&s, runs[i].t), runs[i].back);
		is(runs[i].what, "PC", s.pc, runs[i].pc);
		is(runs[i].what, "left", left, runs[i].left);
	}
	held("EI, RETI: nothing between two interrupts", (const uint8_t[4]){0xFB, 0xED, 0x4D}, 0x100, 13 + 4 + 14);
	held("EI, NOP, NOP: one instruction", (const uint8_t[4]){0xFB}, 0x3A, 13 + 4 + 4);
	// HALT stands still until the NMI, whose RETN goes on behind it with the interrupts as they were
	start(), m[0x100] = 0x76, m[0x66] = 0xED, m[0x67] = 0x45, s.iff = 3;
	z80_run(&s, 228), is("HALT", "a line later returned", z80_run(&s, 228), 0), is("HALT", "a line later PC", s.pc, 0x101);
	z80_int(&s, 0x66), is("the NMI", "IFF", s.iff, 2), is("the NMI", "PC", s.pc, 0x66);
	z80_run(&s, 14), is("RETN", "IFF", s.iff, 3), is("RETN", "PC", s.pc, 0x101), is("RETN", "SP", s.sp, 0xF000);
	printf("zex: %zu runs, the held interrupt, HALT and the NMI: %s\n", sizeof runs / sizeof *runs, bad ? "FAILED" : "as they should be");
	return bad != 0;
}
