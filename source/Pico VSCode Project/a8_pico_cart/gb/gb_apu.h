/**
 * The Game Boy's sound for POKEY: gb_apu.c, which has the use. From minigb_apu, (c) 2017 Alex Baines, (c) 2019 Mahyar Koshkouei,
 * https://github.com/baines/MiniGBS, in pico-gameboy's version, (c) 2023 Ilya Maslennikov,
 * https://github.com/xrip/pico-gameboy ef43fce. MIT: LICENSE. Modified 2026 for A8PicoCart
 */
#ifndef __GB_APU_H__
#define __GB_APU_H__

#include <stdint.h>

#ifndef APU_LINES			// (the music player's gbs/gbs.c compiles gb_apu.c a second time, with numbers of its own)
#define APU_GAME
#define APU_LINES	262		// levels a frame, one an NTSC field's scan line
#define APU_SAMPLE	268		// clocks of 4,194,304 Hz each: 70,216 of a frame's 70,224
#define APU_AT(t)	((t) * 489 >> 17)		// the level at clock t: / 268
#define APU_T(n, s)	((n) << (s))			// n << s clocks in APU_SAMPLE's unit
#define APU_N(t)	((t) * 244 >> 16)		// ... and back in levels: / 268
#define APU_OUT		cv.snd[0]
#define APU_APART	0		// from a channel's levels to the next one's: all in one
// The levels are added up in quarters: a channel's 15 * gain 16 / 4 is 60, four 240. AMP turns volume * gain * clocks of a
// sample into them: 65,536 / (4 * 268), rounded up, that full volume is 60
#define APU_FULL	60
#define AMP			62
#endif

struct apu_chan {
	uint8_t on;				// NR52's bit: started, and stopped by neither its length nor its sweep nor its DAC
	uint8_t vol;			// 0-15, the envelope's now; the wave's: NR32's 0-3
	uint8_t env;			// envelope steps until the next change
	uint8_t pos;			// the duty's step, 0-7; the wave's, 0-31
	uint8_t gain;			// 0-16: NR50's and NR51's share of it, both sides added
	uint16_t len;			// 256 Hz ticks left
	uint16_t freq;			// NR13 and NR14's 11 bits; the noise's NR43
	int32_t left;			// clocks until its next step
};
struct apu {
	uint8_t reg[0x30];		// $FF10-$FF3F as written
	struct apu_chan ch[4];
	uint16_t k;				// levels made of this frame
	uint16_t seq_left;		// clocks until the 512 Hz sequencer's next step
	uint8_t seq;			// its step, 0-7
	uint8_t sweep, sweep_on;	// channel 1's: steps left, running
	uint16_t sweep_freq;
	uint16_t lfsr;
	int32_t mean;			// of the levels, x 64 (audio_frame)
};

void audio_init(struct apu *mem);
// t: clocks since the frame began. r: $FF00's register, 0x10-0x3F
uint8_t audio_read(uint32_t t, uint8_t r);
void audio_write(uint32_t t, uint8_t r, uint8_t v);
void audio_frame(void);		// the frame's last levels, then cv.snd[0] and cv.k are ready
void audio_begin(void);		// the next frame's cv is filled

#endif
