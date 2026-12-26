/**
 * The core vgm's parts (music.h's x is vgm): vgm_open.c reads a file's header, in flash; vgm.c, in the overlay .ov_vgm, unpacks the list as it plays
 * and plays it on ay.inc's chip.
 */
#ifndef __VGM_H__
#define __VGM_H__

#include "../music.h"

const char *vgm_open(uint8_t *ram, uint32_t n);		// VGM and VGZ (gzip) with an AY-3-8910 or a YM2149; ram unused
void vgm_song(int k), vgm_play(int32_t *out, int n);

typedef struct {
	uint32_t pack;			// where in the file the packed stream begins, 0: a plain one
	uint32_t data, clk;		// where the list begins; the chip's clock, Hz
	uint8_t dma;			// the YM2612's DAC is there: the STE's DMA sound (tools/sndh2vgz)
} vgm_t;
extern vgm_t vgm;
void vgm_seek(uint32_t to);	// the list from its byte `to` on
uint32_t vgm_get(void);		// its next byte; past its end 0x66, the command that ends it
extern uint8_t vgm_over;	// it is past its end

#endif
