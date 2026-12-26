/**
 * The core vgm's parts (music.h's x is vgm): vgm_open.c reads a file's header, in flash; vgm.c, in the overlay .ov_vgm, unpacks the list as it plays
 * and plays it on ay.inc's chip, or on the YM2612 (fm.c, there too) and the SN76489.
 */
#ifndef __VGM_H__
#define __VGM_H__

#include "../music.h"

const char *vgm_open(uint8_t *ram, uint32_t n);		// VGM and VGZ (gzip) with an AY-3-8910 or a YM2149, or a YM2612, an SN76489 or both; ram unused
void vgm_song(int k), vgm_play(int32_t *out, int n);

typedef struct {
	uint32_t pack;			// where in the file the packed stream begins, 0: a plain one
	uint32_t data, loop;	// where the list begins, and the part of it that is played again, 0: none
	uint32_t ay, fm, sn;	// the chips' clocks, Hz, 0: not there. The AY-3-8910 or YM2149; the YM2612; the SN76489. The AY never beside the others
	uint8_t dma;			// beside the AY the YM2612's DAC is there: the STE's DMA sound (tools/sndh2vgz)
} vgm_t;
extern vgm_t vgm;
void vgm_seek(uint32_t to);	// the list from its byte `to` on
uint32_t vgm_get(void);		// its next byte; past its end 0x66, the command that ends it
extern uint8_t vgm_over;	// it is past its end
// a command's bytes that aren't played, by its first digit
#define VGM_ARGS(c)	((c) >> 4 == 9 ? "\4\4\5\12\1\4\0"[(c) & 7] : (c) == 0x4F || (c) == 0x50 ? 1 : "\0\0\0\1\2\2\0\0\0\0\2\2\3\3\4\4"[(c) >> 4])

// the YM2612 (fm.c). Its time is in 1/32768 of one of its samples, 144 clocks: a wait of 65,535 VGM samples fits
#define FM_S	32768
#define FM_RUN	192			// samples at a time, at most
typedef struct {
	uint32_t phase, inc;	// 2^32 a turn
	uint16_t vol, tl, sl, msk;		// attenuation, 1,023 the most, 96 dB; its part by register; the decay's end; when it moves
	uint8_t state, sh, sel, am, r[5], ksr, ks, mul, dt, key;		// r: the rates by state, 0-94
} fm_op;
typedef struct {
	fm_op o[4];
	int32_t left, part;		// of the line it is in: what is left; its sum so far
	uint16_t fn[4], at, at_line, cnt, mute;		// block and F-number, the third channel's others first; the field's samples and lines made; the envelopes' count
	int16_t f0, f1, mem;	// the first operator's last two levels; the delayed one
	uint8_t kc[4], alg, fb, ams, pms, pan, dirty, egt, lt, lc;		// lt, lc: samples in the LFO's step, the step
} fm_ch;
typedef struct {
	fm_ch c[6];
	int32_t *out;			// the field's lines, added to: 256 x samples in a line x the levels of both sides, 14 bits each
	int32_t line, n, t, cnt, am, mute;		// a line in FM_S; the run's: samples, those to the envelopes' next count, that, the LFO's attenuation
	uint32_t first, hz;		// where the field's first sample begins; the rate / 64
	uint8_t lfo, mode, dac, high[2];		// samples a step, 0 off; the third channel has four notes; the sixth's FM is off
	int16_t buf[FM_RUN * 3 + 3];
} fm_t;
void fm_song(fm_t *f, uint32_t clk), fm_w(fm_t *f, uint32_t t, int port, int r, int v), fm_end(fm_t *f, uint32_t e);

#endif
