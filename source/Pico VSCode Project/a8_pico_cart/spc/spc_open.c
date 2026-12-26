/**
 * The core spc's files (spc.h), in flash: it runs once a file and once a start. After snes_spc 0.9.0's SNES_SPC_misc.cpp (ec8ee2b), Copyright (C)
 * 2004-2007 Shay Green, LGPL-2.1-or-later (LICENSE); how the two forms of the text are told apart: Game_Music_Emu's Spc_Emu.cpp, his too.
 */
#include <string.h>
#include "spc.h"

static int byte(uint32_t p) { return *mu_at(p); }
static void text(char *to, uint32_t p)		// a field of 32 bytes
{
	mu_read(to, p, 32), to[32] = 0;
}
static uint32_t number(uint32_t p, int n, int *digits)
{
	uint32_t v = 0;
	for (*digits = 0; n-- && (unsigned)(byte(p) - '0') < 10; p++, ++*digits)
		v = v * 10 + byte(p) - '0';
	return v;
}
const char *spc_open(uint8_t *ram, uint32_t n)
{
	char id[27];
	(void)n;							// (SPC_RAM at least: memmap_custom.ld)
	if (mu.size >= 0x100)
		mu_read(id, 0, 27);
	if (mu.size < 0x100 || memcmp(id, "SNES-SPC700 Sound File Data", 27))
		return "Not an SPC file";
	if (mu.size < 0x10180)				// (what follows may be missing, or be more text)
		return "SPC: cut short";
	spc.ram = ram;
	mu.voices = 8, strcpy(mu.kind, "SPC");
	if (byte(0x23) == 27)				// no text
		return 0;
	text(mu.title, 0x2E);
	// Text or binary: the artist begins at $B1 or at $B0, where the text form has its fade's fifth digit. Length and fade are digits or numbers, a
	// lone digit only where the artist agrees
	int d, f = byte(0xB0), t = f < ' ' || (unsigned)(f - '0') < 10;
	text(mu.author, 0xB0 + t);
	uint32_t s = number(0xA9, 3, &d);
	if (!s || (d == 1 && (f || !byte(0xB1))))
		s = byte(0xA9) | byte(0xAA) << 8, spc.fade = byte(0xAC) | byte(0xAD) << 8 | byte(0xAE) << 16;
	else
		spc.fade = number(0xAC, 5, &d);
	if (!mu.author[0])					// (then the game's name is of more use than none)
		text(mu.author, 0x4E);
	if (s && s < 0x1FFF) {
		if (spc.fade > 99999)
			spc.fade = 0;
		spc.secs = s, mu.len = s + (spc.fade + 999) / 1000;
	}
	return 0;
}

// The machine as the file has it. The file has no word on what the DSP was in the middle of: its voices are silent until their next note
void spc_song(int k)
{
	uint8_t h[8];
	(void)k;
	memset(&cpu, 0, sizeof cpu), memset(&dsp, 0, sizeof dsp);
	mu_read(h, 0x25, 7);
	cpu.pc = h[0] | h[1] << 8, cpu.a = h[2], cpu.x = h[3], cpu.y = h[4], cpu.psw = h[5], cpu.sp = h[6];
	mu_read(spc.ram, 0x100, 65536), memset(spc.ram + 65536, 0, 4);
	mu_read(dsp.reg, 0x10100, 128);
	memcpy(cpu.reg, spc.ram + 0xF0, 16), memcpy(cpu.in + 4, cpu.reg + 4, 6);		// (the others read as 0, the timers' counts are theirs)
	for (int i = 0; i < 3; i++)
		cpu.t[i] = (T){1, (uint8_t)(cpu.reg[10 + i] - 1) + 1, i == 2 ? 4 : 7, 0, cpu.reg[13 + i] & 15, cpu.reg[1] >> i & 1};
	cpu.dsp = 33;
	for (int i = 0; i < 8; i++)
		dsp.v[i].off = 1, dsp.v[i].at = dsp.v[i].buf;
	dsp.konw = dsp.reg[KON], dsp.lfsr = 0x4000, dsp.odd = 1, dsp.now = 1, dsp.have = TAPS + 3;
	if (!(dsp.reg[FLG] & 0x20)) {		// the echo of what played before
		uint32_t a = dsp.reg[ESA] << 8, n = (dsp.reg[EDL] & 15) << 11;
		memset(spc.ram + a, 0, a + n > 65536 ? 65536 - a : n);
	}
	spc.step = (32000u << 16) / mu.rate, spc.pos = spc.out = 0;
	spc.end = spc.secs * mu.rate, spc.fall = spc.fade * mu.rate / 256000 + 1;
}
