/**
 * The core spc's parts (music.h's x is spc): spc_open.c, in flash, reads the file and sets the machine to where the file was taken; spc.c plays, in the
 * overlay .ov_spc with its tables (spc_tab.h) and the processor (spc700.h). After snes_spc, by Shay Green (UPSTREAM.md, LICENSE).
 */
#ifndef __SPC_H__
#define __SPC_H__

#include "../music.h"

#define SPC_RAM		(65536 + 4)		// what spc_open takes of its ram: the machine's 64K, and what an instruction at its end reads past it
#define TAPS		16				// spc_tab.h's fir
#define RUN			64				// samples a voice makes at once at most
#define PCM			(TAPS + 642 + 6)	// a PAL field's samples, those the filter still needs, the few the DSP is ahead

enum { MVOLL = 0x0C, MVOLR = 0x1C, EVOLL = 0x2C, EVOLR = 0x3C, KON = 0x4C, KOFF = 0x5C, FLG = 0x6C, ENDX = 0x7C, EFB = 0x0D, PMON = 0x2D, NON = 0x3D, EON = 0x4D,
	DIR = 0x5D, ESA = 0x6D, EDL = 0x7D, FIR = 0x0F };
enum { RELEASE, ATTACK, DECAY, SUSTAIN };		// V.mode; released and at 0 a voice is over until its next KON

typedef struct {
	int32_t buf[24], *at;			// the last 12 samples decoded, twice, so that four in a row never wrap; where the next four go, and playing begins
	int32_t pos;					// from there on, 4,096 a sample; over 16,384 the first four are done with
	uint32_t was;					// the envelope before it was held between 0 and $7FF
	uint16_t brr, env;				// the block of nine bytes; 0-$7FF
	uint8_t off, kon, mode;			// the place in it; samples to a note's beginning
} V;
typedef struct { int next; uint16_t per; uint8_t shift, div, cnt, on; } T;		// next: the time of its next step, 1 << shift clocks each

typedef struct {
	int time, dsp;					// clocks (1,024,000 a second) to the field's end: the processor's, the DSP's next sample's
	uint16_t pc; uint8_t a, x, y, sp, psw;
	uint8_t reg[16], in[16];		// $F0-$FF as written, as read
	T t[3];
} cpu_t;
typedef struct {
	uint8_t reg[128];
	V v[8];
	int32_t mix[RUN * 4], hist[32];	// a sample: left, right, both for the echo; the echo's last 8, twice
	int32_t pcm[PCM];				// 32,000 a second
	int32_t was[RUN / 4 + 1];		// the mix at mu.wave's points before a voice
	int16_t pm[RUN], noise[RUN];	// the voice before, for PMON; the noise
	uint16_t have, eo, elen, lfsr, now;	// samples in pcm; the echo's place, its length; the counters' sample, up to 30,720
	uint8_t kon, konw, odd, h;		// KON as last looked at, as written; samples looked at, unlooked at in turn; the echo's newest
	uint32_t wave; int wi;			// mu.wave's next point: samples from now, 16.16, and its number
} dsp_t;
typedef struct {
	uint8_t *ram;
	uint32_t step, pos;				// samples an output; the next output's place in pcm, 16.16
	uint16_t secs; uint32_t fade;	// the file's: the tune's length (0: not known) and the ms it fades from there
	uint32_t out, end, fall;		// the outputs so far; where the fade begins, outputs a 256th of it
} spc_t;
extern cpu_t cpu; extern dsp_t dsp; extern spc_t spc;

#endif
