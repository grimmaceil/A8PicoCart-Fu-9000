/**
 * GBS, the Game Boy's tunes (music.h's core gbs), all of it, constants too, in the overlay .ov_gbs. gbs_open.c reads the file's header, gbs_mem.h is
 * the machine. The processor and the four channels are the Game Boy core's: gb/peanut_gb.h (Peanut-GB) and gb/gb_apu.c (minigb_apu), MIT, theirs
 * and the changes in gb/UPSTREAM.md, compiled here a second time; the Game Boy's own build keeps its bytes.
 * Time is the Game Boy's: 2^22 / mu.rate of its clocks pass in a line, whatever the Atari is, with their fraction carried on, so a tune keeps its
 * tempo and its pitch on both.
 * The sound: four steps a line, each a channel's mean over it (gb_apu.c), then mos.c's filter. 256 units are a step, so a clock is mu.rate / 4096 of
 * them: a period is rounded to less than one, 2 cents at 4 kHz.
 */
#include <string.h>
#include "gbs.h"

#define TAPS		32
#define APU_LINES	(4 * mu.lines)
#define APU_SAMPLE	256
#define APU_AT(t)	((t) * mu.rate >> 20)
#define APU_T(n, s)	((int32_t)((uint32_t)(n) * mu.rate >> 4 << (s) >> 8))
#define APU_N(t)	((t) >> 8)
#define APU_OUT		snd[0]
#define APU_APART	(4 * VID_LINES)
#define APU_FULL	240			// a channel's 15 * gain 16
#define AMP			256
// (names of their own: engine_identity finds the Game Boy's by theirs)
#define gb_run		gbs_run
#define __gb_run	__gbs_run
#define audio_sync	gbs_audio_sync
#define audio_init	gbs_audio_init
#define audio_read	gbs_audio_read
#define audio_write	gbs_audio_write
static uint8_t snd[4][APU_APART] __attribute__((aligned(4)));	// a channel's steps of this field
#include "../gb/gb_apu.c"
#define GB_MACHINE	"../gbs/gbs_mem.h"
#include "../gb/peanut_gb.h"

gbs_t gbs;
static struct gb_s gb;
static struct apu chip;
static uint32_t clocks, frac;	// a field's, 20.12; the fraction carried on
static int q[TAPS + 8];			// the last steps

static void field(void)			// mu.lines lines of the machine into snd
{
	frac = (frac & 0xFFF) + clocks;
	gb.start = gb.end, gb.end += frac >> 12, gb.loads = 0;
	if ((int32_t)(gb.due - gb.start) < 0)		// (play ran over its time: one call is owed, not all of them)
		gb.due = gb.start;
	memset(snd, 0, sizeof snd), chip.k = 0;
	__gb_run(&gb);
	audio_sync(gb.end + 99 - gb.start);			// (99: past the last step's end)
}

void gbs_song(int k)		// tune k from its start: memory as the first start had it
{
	uintptr_t ram = (uintptr_t)gbs.mem + GBS_RAM_AT, io = (uintptr_t)gb.io;
	uint8_t *p = gb.io;
	memset(&gb, 0, sizeof gb), memset(q, 0, sizeof q), memset(gbs.mem, 0, GBS_RAM);
	clocks = ((uint64_t)mu.lines << 34) / mu.rate, frac = 0;
	gb.bank = 1;
	for (int i = 64; i < 127; i++)
		gb.mem[i] = i < 80 ? (struct piece){ram - 0x8000, 0} :
			i < 112 ? (struct piece){ram - 0xA000, ram - 0xA000} : (struct piece){ram - 0xC000, ram - 0xC000};
	gb.mem[0].r = io, gb.mem[127] = (struct piece){io + 256 - 0xFE00, 0}, gb.mem[128] = (struct piece){io - 0x10000, 0};	// (past $FFFF: RST 0's jump)
	for (int i = 0; i < 64; i += 8)
		p[i] = 0xC3, p[i + 1] = gbs.load + i, p[i + 2] = (gbs.load + i) >> 8;
	const uint8_t prog[9] = {0xCD, gbs.init, gbs.init >> 8, 0x76, 0xCD, gbs.play, gbs.play >> 8, 0x18, 0xFA};	// CALL init; HALT, CALL play, JR to it
	memcpy(p + 0x40, prog, 9);
	p[512 + IO_TMA] = gbs.tma, p[512 + IO_TAC] = gbs.tac, play_rate(&gb);
	audio_init(&chip);
	gb.pc = 0x40, gb.cpu_reg.a = k, gb.cpu_reg.sp = gbs.sp;
	// init, unheard, until it is back or waits: half a second of it at most (0.15 s here), then the rest goes on in gbs_play
	for (gb.due = 1 << 30, k = 30; k-- && !gb.halt; )
		field();
	gb.due = gb.end;
}

static __attribute__((noinline)) int down4(const int *p)	// the 32 newest steps to an output (the numbers: mos/mos_tab.h's)
{
	static const int16_t fir[16] = {-173, -196, -144, 60, 356, 577, 518, 74, -643, -1278, -1348, -473, 1393, 3858, 6193, 7610};
	int s = 0;
#define F(i) s += (p[i] + p[31 - i]) * fir[i];
	F(0) F(1) F(2) F(3) F(4) F(5) F(6) F(7) F(8) F(9) F(10) F(11) F(12) F(13) F(14) F(15)
	return s >> 10;				// (four channels at their loudest, 960: 30,720)
}
void gbs_play(int32_t *out, int n)
{
	field();
	for (int at = 0; at < n / 2 && !mu.skip; at++) {		// two lines: a point of mu.wave
		const uint8_t *p = snd[0] + at * 8;
		for (int i = 0; i < 8; i++)
			q[TAPS + i] = p[i] + p[i + APU_APART] + p[i + APU_APART * 2] + p[i + APU_APART * 3];
		*out++ = down4(q + 4), *out++ = down4(q + 8);
		memmove(q, q + 8, TAPS * 4);
		for (int i = 0; i < 4; i++)
			mu.wave[i][at] = p[APU_APART * i] >> 1;
	}
	for (int i = 0; i < 3; i++) {				// (to 8 kHz, the wave to 4)
		struct apu_chan *c = chip.ch + i;
		mu.note[i] = c->on && c->vol && c->gain && c->freq < 2032 ? mu_note((i == 2 ? 1048576 : 2097152) / (2048 - c->freq)) : 0;
	}
}
