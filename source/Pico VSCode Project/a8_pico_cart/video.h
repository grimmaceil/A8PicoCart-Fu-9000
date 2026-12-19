/**
 * The video player, core 0's side without the SDK (the file, the pictures,
 * the scan lines' code blocks). atari_cart.c has the rest: opening the file
 * at OPEN_ITEM, core 1's engine (cart_engines.h, emulate_video) and the
 * streaming loop (video_run).
 *
 * What the Atari sees while a video plays (RD5 high, RD4 low):
 *   $A000-$AFEF  screen lines 0-101, 40 bytes each   } a window (four of
 *   $B000-$BE0F  screen lines 102-191                } them: two pictures,
 *   $BE10-$BFFF  the player (vplayer.h): display     } each as is and
 *                list, code, cartridge header        } swapped)
 *   $D5xx        the current scan line's code block (VID_STRIDE bytes;
 *                $D5xx's low 6 bits index it); writes: VID_REG_*
 * A field is VID_LINES blocks, one a scan line; block k writes PRIOR and
 * COLBK at the end of scan line k - 1 (the right-hand overscan, cycles
 * 107-108, and ANTIC's horizontal blank, 111-112), and the four voices,
 * then jumps to the stub in the Atari's RAM that writes VID_REG_CLOCK (the
 * next block), or after the last line to the keys and then VID_REG_FIELD
 * (the next field). Those writes are made from RAM so that core 1 has three
 * bus cycles for its work before the 6502 reads the cart again (ANTIC
 * reads the window in them on a display line: 1 and 3 after VID_REG_CLOCK).
 * Screen line j (0-191) is scan line VID_FIRST + j; line 2r is row
 * r's luminance line (GTIA mode 9), 2r+1 its hue line (mode 11). Every
 * other field they're the other way round (the window's swapped copy, and
 * PRIOR and COLBK to match): each scan line shows its row's luminance one
 * field and its colour the next, so the eye mixes them in time as well as
 * in space, and the colour rows' dark lines don't show as bands.
 * That is the file's mode 1, APAC. Mode 2, hi-res grey: every picture line
 * is GTIA mode 9, 80 luminances with its own COLBK (its tint, hue << 4; the
 * converter writes 0), 192 rows where APAC has 96; nothing is swapped (the
 * swap is for APAC's two-line pixels), every field shows the plain window.
 * A file's colours are its standard's (NTSC's and PAL's palettes differ: PAL's
 * hue n is about NTSC's n + 1, and its luminances are lighter). On a machine
 * whose GTIA is the other standard's the picture goes through vid_colortab on
 * its way out of the stream (its ANTIC, whichever, says only the lines a
 * field): what is converted is the colour a row shows, its two lines mixed,
 * so all four of a row's parts change: tint, brightness, and each pixel's
 * luminance and hue. Mode 2: each pixel's luminance and each line's tint
 * (vid_fill_grey).
 *
 * Sound: a level 0-60 a scan line, the four voices' volumes added (all that
 * POKEY's volume-only mode has). A file has 8-bit samples, played as level
 * (s * 60 + 127) / 255, or (version 2, flags bit 0: packed) the levels
 * themselves, four in three bytes; the stream hands out levels either way.
 *
 * Time: the file's sound is the clock. A file has its own sample rate and
 * each record (a picture and the sound until the next) its own number of
 * samples; the machine plays a sample a scan line, at whatever line rate it
 * really has. Core 1 stamps each VID_REG_FIELD write with the 1 MHz timer
 * (vid_field_t.t), core 0 takes the field period from those and with it the
 * file samples a machine line (vid_stream_clock): one calculation, no table
 * of standards, a machine or a crystal that is off included.
 *
 * Design: docs/superpowers/specs/2026-11-29-video-player-design.md; the
 * file: tools/a8video/a8v.py.
 */
#ifndef __VIDEO_H__
#define __VIDEO_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "inflate.h"

#define VID_LINES_NTSC		262		// scan lines a field
#define VID_LINES_PAL		312
#define VID_LINES			VID_LINES_PAL	// the most
#define VID_ROWS			192		// screen lines
#define VID_LINE_BYTES		40
#define VID_SCREEN_BYTES	(VID_ROWS * VID_LINE_BYTES)		// 7,680
#define VID_PAYLOAD			(VID_SCREEN_BYTES + VID_ROWS)	// + a COLBK a line
#define VID_HDR_SIZE		64
#define VID_PIC_MAX			8192	// a picture's deflate stream at most
#define VID_FIRST			32		// the picture's first scan line (8 + 3 blank lines of 8), both standards: the OS's screen's
#define VID_WIN_SIZE		8192	// $A000-$BFFF
#define VID_BLOCK			64		// $D5xx's reads: the low 6 bits
#define VID_STRIDE			40		// a scan line's code block
#define VID_RING			4		// fields core 0 keeps ready
#define VID_AVG				16		// fields the machine's field period is measured over (a power of 2)
#define VID_REJ				8		// field times in a row that don't fit the measure: it starts again

#define VID_PRIOR_LUM		0x41	// GTIA mode 9, players over the playfield
#define VID_PRIOR_HUE		0xC1	// GTIA mode 11

// $D5xx writes (the low byte)
#define VID_REG_QUIT		0xDF	// back to the menu
#define VID_REG_CLOCK		0xF0	// the next line's block
#define VID_REG_STOP		0xF1	// a key: fade, then QUIT
#define VID_REG_START		0xF2	// this field's first block; the data: the machine, VID_M_* (vplayer.asm's MACH)
#define VID_REG_FIELD		0xF4	// the next field's first block
// VID_REG_START's data: the 6502 measures ANTIC (VCOUNT) and reads GTIA ($D014) apart, as either can be
// either standard (HRM ch. 4: ANTIC makes the frame, GTIA the colours). Core 1 keeps 0x80 | it in vid_mstd
#define VID_M_PAL_ANTIC		0x01	// 312 lines a field (else 262)
#define VID_M_NTSC_GTIA		0x04	// NTSC's hues (else PAL's): $D014 bit 1, shifted

#define VID_LINE_CODE		0xD500	// where the blocks run

#define VID_OK				0
#define VID_ERR_READ		(-10)
#define VID_ERR_MAGIC		(-11)
#define VID_ERR_VERSION		(-12)
#define VID_ERR_FORMAT		(-13)
#define VID_ERR_DATA		(-14)

#define VID_MODE_APAC		1		// header byte 6: 96 rows of a luminance and a hue line
#define VID_MODE_GREY		2		// 192 lines of GTIA mode 9 (version 2)

typedef struct {
	uint32_t frames;		// the file's records (version 1: its fields)
	uint32_t rate;			// its sound: samples in 1,000 s (mHz: a line rate isn't a whole number of Hz)
	uint8_t ver;			// 1: release v0.3's file (a record a field of its standard); 2
	uint8_t pal;			// the file's standard: 0 NTSC, 1 PAL (version 2: its hues' and its sound rate's; the rate is in the header)
	uint8_t mode;			// VID_MODE_*
	uint8_t packed;			// header byte 7 bit 0 (version 2): the sound is levels 0-60, four in three bytes
} vid_header_t;

// The 6502's jumps: the stubs in its RAM and the player's routines (vplayer.h)
typedef struct {
	uint16_t clock_stub;	// STA VID_CLOCK / JMP $D500
	uint16_t frame_end;		// after the last line: a sync check, the keys, then the field stub
	uint16_t frame_top;		// after line 0: a sync check, the display list and its DMA again
	uint16_t quit;			// after the fade field's last line
} vid_jumps_t;

typedef struct vid_field {
	// line k's block at k * VID_STRIDE (core 1 serves VID_BLOCK bytes from
	// there: the last line's run on into the padding)
	uint8_t code[VID_LINES * VID_STRIDE + VID_BLOCK - VID_STRIDE];
	uint16_t lines;				// its blocks: VID_LINES_NTSC or VID_LINES_PAL
	const uint8_t *win;			// the window this field shows (core 0 picks it)
	struct vid_field *next;		// the ring's next field
	volatile uint32_t t;		// core 1: the 1 MHz timer at the VID_REG_FIELD write that started it
} vid_field_t;

// VID_ERR_VERSION (the menu: "A8V: a newer version") for a version, a mode or
// a flag bit this doesn't know: version 1 has mode 1 and no flags, version 2
// modes 1 and 2 and flag bit 0. (v0.3.1 as first built looked at no flags and
// called another mode a bad header; it was never released.)
int vid_parse_header(const uint8_t b[VID_HDR_SIZE], vid_header_t *h);

// a level 0-60 -> AUDC1-4 (volume only): the four voices' volumes, level / 4 each and the remainder one more on the last ones
void vid_audio_voices(uint8_t level, uint8_t audc[4]);

// one scan line's block (VID_STRIDE bytes)
void vid_block(uint8_t *blk, uint8_t prior, uint8_t colbk, const uint8_t audc[4], uint16_t jmp);
// before VID_START reaches the cart: JMP resync at $D500 (the 6502 tries
// the start again), and 'A8PC' at $D5FC (the menu's reboot stub waits for
// 'A8' there, as for ATR mode)
void vid_sig_block(uint8_t blk[VID_BLOCK], uint16_t resync);

// a field of `lines` blocks (the machine's ANTIC's: VID_LINES_NTSC or
// VID_LINES_PAL), the picture at VID_FIRST on both: COLBK from the picture
// (its 192 values), the field's sound (a level a line); apac: mode 1, odd
// picture lines GTIA mode 11 (else mode 9 on all: hi-res grey); swap (APAC's):
// each row's two lines the other way round; last: the jump after the last
// line (jp->frame_end, or jp->quit for the fade)
void vid_build_field(vid_field_t *f, int lines, const uint8_t colbk[VID_ROWS], const uint8_t audio[VID_LINES],
	bool apac, bool swap, const vid_jumps_t *jp, uint16_t last);
// the sound from level `from` down to 0 over n lines: the last field, after a key
void vid_fade_audio(uint8_t audio[VID_LINES], uint8_t from, int n);
// a field's sound up from 0 to what it is over its n lines: a video's first
// field, the one start from silence (a file's sound starts and ends at the
// middle level, so going round it is seamless and gets no fade)
void vid_fade_in(uint8_t audio[VID_LINES], int n);

// colortab.h (tools/a8video/mkcolortab.py makes it, and has the criterion: the
// nearest shown colour in Lab), 2 x 32,896 bytes of flash: [the file's
// standard], for a machine whose GTIA is the other standard's (`map` below;
// NULL on the file's own: nothing is mapped, the bytes are the file's).
// A row is tint t (its luminance line's COLBK >> 4) and brightness 2 * ci
// (its hue line's COLBK; ci 0-7), a pixel luminance l and hue h:
//   map[t * 8 + ci] = t' << 4 | ci' << 1: the row's two COLBKs, & 0xF0, & 0x0E
//   map[VID_CT_ROWS + (t * 8 + ci) * 256 + l * 16 + h] = l' << 4 | h'
// (COLBK's other bits, 0 in a file, don't choose and come out 0.) A grey
// (tint 0, hue 0) stays one.
#define VID_CT_ROWS			128
extern const uint8_t vid_colortab[2][VID_CT_ROWS + VID_CT_ROWS * 256];

// a picture's screen bytes into its two windows (lines 0-101 at $A000,
// 102-191 at $B000): win as the file has them, swp lines 2r and 2r+1
// exchanged. map: 2 lookups a byte of a row (its luminance byte's and its
// hue byte's nibbles paired), 4 stores: 7,680 lookups a new picture, both
// windows from one pass so a row's slice is fetched once. As compiled for
// the Pico (-O2, Cortex-M0+, objdump: the byte's loop is 32 instructions, 5
// loads, 4 stores and the branch at 2 cycles: 42) 3,840 x 42 = 161,000
// cycles, 0.65 ms at 250 MHz, plus the flash: the table is read in place
// through XIP's 16 KB cache (taken as 8-byte lines: a row's slice is 32, a
// picture 96 x 32 = 3,072 line fetches at the very most, about 0.5 us each
// at the flash's 62.5 MHz: 28 clocks and the chip select; under 2 ms). So
// under 3 ms of the 33 a picture has at the fastest, by count: not measured
// on a Pico. A field that shows the same picture again has none. A copy in
// RAM (32,896 bytes) has no room: 12 KB of cart_ram are free beside the
// windows, the ring and the stream, and 18 KB outside it
void vid_fill_screen(uint8_t *win, uint8_t *swp, const uint8_t payload[VID_PAYLOAD], const uint8_t *map);
// a picture's 192 COLBKs for vid_build_field on the other standard's GTIA:
// each row's tint (line 2r) and brightness (2r+1), both from the row's entry
void vid_map_colbk(uint8_t out[VID_ROWS], const uint8_t colbk[VID_ROWS], const uint8_t *map);
// mode 2's picture into its one window (no swapped copy). map (the other
// standard's GTIA, else NULL: the file's bytes, colbk untouched): each
// luminance through tint 0's first slice, map[VID_CT_ROWS + l * 16] >> 4 (a
// grey pixel over a black hue line: the nearest grey, hue 0 kept), and each
// line's tint through its row entry, map[t * 8] & 0xF0, into colbk (0 stays
// 0: greys stay grey). The palettes' greys differ (NTSC's luminance 4 is L*
// 21, PAL's 36): over the 16 levels the mean Lab distance is 9.7 as the file
// has them, 4.0 (an NTSC file on PAL) and 4.6 mapped. No table of its own:
// the slice gives the nearest L* for all 16 levels NTSC to PAL and 14 of 16
// the other way (the two a level off). 7,680 bytes, 2 lookups each in 256
// bytes of flash: under 1 ms by the count above
void vid_fill_grey(uint8_t *win, uint8_t colbk[VID_ROWS], const uint8_t payload[VID_PAYLOAD], const uint8_t *map);

typedef struct {
	int (*read)(void *ctx, void *buf, uint32_t n);	// bytes read, < 0 on error
	int (*seek)(void *ctx, uint32_t off);			// 0 ok
	void *ctx;
	vid_header_t hdr;
	uint32_t rec;					// the next record's number
	uint32_t left;					// sound samples of the record being played still in the file (packed: 3 bytes for 4)
	uint32_t step;					// file samples a machine line, 16.16 (vid_stream_clock)
	uint32_t t0, sum;				// the last field's start, us (core 1's stamp; 0: none yet); the kept field times' sum
	uint16_t dt[VID_AVG];			// the last VID_AVG field times that fit, us (a field is under 65 ms)
	uint8_t chunk[VID_LINES];		// the piece of the record's sound being played, as levels 0-60...
	uint16_t at, len;				// ...from sample `at` of `len`
	uint16_t acc;					// `at`'s fraction, 16 bits
	uint8_t tn;						// field times kept: the next goes to dt[tn & (VID_AVG - 1)]; VID_AVG and over: dt is full
	uint8_t rej;					// field times in a row that didn't fit
	uint8_t payload[VID_PAYLOAD];	// the current picture, as the file has it (never mapped: the next one is XORed with it)
	uint8_t scratch[VID_PAYLOAD];
	uint8_t zbuf[VID_PIC_MAX];
	inflate_work_t iw;
} vid_stream_t;

int vid_stream_open(vid_stream_t *s);
// The machine's clock: t is when a field started (us, core 1's stamp of its
// VID_REG_FIELD write), called once a field in order; lines: the machine's a
// field. t less the stamp before is a field's time as the Pico's timer saw
// it; the last VID_AVG of them that fit are kept and their sum is the
// measure, a moving average, from which the step follows:
//   file samples a machine line = the file's rate x the time of VID_AVG
//   fields / (VID_AVG x lines)
//   step (16.16) = rate (mHz) x sum (us) x 65536 / (VID_AVG x lines x 1e9),
//   to the nearest
// A stamp is whole microseconds, so the sum is up to a microsecond out in
// 267,010 (NTSC) or 320,894 (PAL): 3.7 or 3.1 ppm, where a step's last bit is
// 15 ppm: a steady machine gives a steady step (two neighbours at most). A
// step rounds to 1.0 within half a bit (7.6 ppm), so a file of the machine's
// own standard gets exactly 1.0 where the machine's clock is within about 3.9
// (NTSC) or 4.5 ppm (PAL) of its standard's as the Pico's crystal sees it. After a change of the machine's rate the step is the new one
// VID_AVG fields on. Until VID_AVG field times are kept the step stays what
// it was, 1.0 at first, a sample a line: right for the file's own standard,
// under 1% off for the other, for a third of a second.
// What fits: a field time within 1/8 of the mean of those kept (n x d
// against their sum: no division), any under 65 ms when none is kept. One
// that doesn't is left out, the kept ones and the step as they were: the
// field that took twice (the 6502's resync after a slip, an underrun: the
// same sound again, nothing to catch up); the first stamp has none before
// it and gives no field time (t0 0). VID_REJ in a row that don't fit: the measure starts again from
// nothing, the next field time its first, so a machine that really changed
// by more than 1/8 has its step VID_REJ + VID_AVG fields on, and a run of
// odd field times shorter than VID_REJ + VID_AVG never moves the step.
void vid_stream_clock(vid_stream_t *s, uint32_t t, int lines);
// The sound of the next n machine lines (a field), a level 0-60 a line, and the
// pictures that start on the way. One model for both versions: the file is a
// row of records, each a number of sound samples at the file's rate
// (hdr.rate) and, at its first sample, a picture (version 1: a record a
// field of its standard, 262 or 312 samples at that standard's line rate,
// the picture or none; version 2: a record a source frame, its picture and
// the samples until the next). The position goes on by `step` a machine
// line (16.16 in at:acc) and plays the sample it is in: one skipped or
// played twice now and then, never more than a sample out of place. A
// record's picture comes in with its first sample played, so the pictures
// keep the sound's time whatever the frame rate and the machine: shown for
// as many fields as their samples last, a field more or less at times.
// After the last record the first again, from its sample 0 (the fraction
// dropped). 1: a picture came in (the latest in s->payload; every one is
// decoded, the XOR chain needs them), 0 none, < 0 an error
int vid_stream_next(vid_stream_t *s, uint8_t audio[VID_LINES], int n);

#endif
