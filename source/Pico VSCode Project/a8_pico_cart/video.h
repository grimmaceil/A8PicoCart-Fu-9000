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
 * COLBK in the horizontal blank before scan line k, and the four voices,
 * then jumps to the stub in the Atari's RAM that writes VID_REG_CLOCK (the
 * next block), or after the last line to the keys and then VID_REG_FIELD
 * (the next field). Those writes are made from RAM so that core 1 has three
 * bus cycles for its work before the 6502 reads the cart again.
 * Screen line j (0-191) is scan line VID_FIRST_LINE + j; line 2r is row
 * r's luminance line (GTIA mode 9), 2r+1 its hue line (mode 11); in a
 * swapped field the other way round (the window's swapped copy, and PRIOR
 * and COLBK to match), so that each scan line shows its row's luminance one
 * field and its colour the next.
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

#define VID_LINES			262		// scan lines a field (NTSC)
#define VID_ROWS			192		// screen lines
#define VID_LINE_BYTES		40
#define VID_SCREEN_BYTES	(VID_ROWS * VID_LINE_BYTES)		// 7,680
#define VID_PAYLOAD			(VID_SCREEN_BYTES + VID_ROWS)	// + a COLBK a line
#define VID_HDR_SIZE		64
#define VID_PIC_MAX			8192	// a picture's deflate stream at most
#define VID_FIRST_LINE		32		// the picture's first scan line
#define VID_WIN_SIZE		8192	// $A000-$BFFF
#define VID_BLOCK			64		// $D5xx's reads: the low 6 bits
#define VID_STRIDE			40		// a scan line's code block
#define VID_RING			4		// fields core 0 keeps ready

#define VID_PRIOR_LUM		0x41	// GTIA mode 9, players over the playfield
#define VID_PRIOR_HUE		0xC1	// GTIA mode 11

// $D5xx writes (the low byte)
#define VID_REG_QUIT		0xDF	// back to the menu
#define VID_REG_CLOCK		0xF0	// the next line's block
#define VID_REG_STOP		0xF1	// a key: fade, then QUIT
#define VID_REG_START		0xF2	// this field's first block
#define VID_REG_SWAP		0xF3	// OPTION pressed: the line swap on or off
#define VID_REG_FIELD		0xF4	// the next field's first block

#define VID_LINE_CODE		0xD500	// where the blocks run

#define VID_OK				0
#define VID_ERR_READ		(-10)
#define VID_ERR_MAGIC		(-11)
#define VID_ERR_VERSION		(-12)
#define VID_ERR_FORMAT		(-13)
#define VID_ERR_DATA		(-14)

// the header's flags (byte 7)
#define VID_FLAG_SWAP		0x01	// start with each row's lines swapping every other field
#define VID_FLAG_OPTION		0x02	// OPTION switches that (FRAME_TOP runs once a field)

typedef struct {
	uint32_t fields, pictures;
	uint8_t flags;
} vid_header_t;

// The 6502's jumps: the stubs in its RAM and the player's routines (vplayer.h)
typedef struct {
	uint16_t clock_stub;	// STA VID_CLOCK / JMP $D500
	uint16_t frame_end;		// after the last line: the keys, then the field stub
	uint16_t frame_top;		// after line 0: OPTION (or clock_stub)
	uint16_t quit;			// after the fade field's last line
} vid_jumps_t;

typedef struct vid_field {
	// line k's block at k * VID_STRIDE (core 1 serves VID_BLOCK bytes from
	// there: the last line's run on into the padding)
	uint8_t code[VID_LINES * VID_STRIDE + VID_BLOCK - VID_STRIDE];
	const uint8_t *win;			// the window this field shows (core 0 picks it)
	struct vid_field *next;		// the ring's next field
	uint8_t swap;				// (core 0's bookkeeping)
} vid_field_t;

int vid_parse_header(const uint8_t b[VID_HDR_SIZE], vid_header_t *h);

// an 8-bit sample -> AUDC1-4 (volume only): level round(s * 60 / 255) over four voices
void vid_audio_voices(uint8_t s, uint8_t audc[4]);

// one scan line's block (VID_STRIDE bytes)
void vid_block(uint8_t *blk, uint8_t prior, uint8_t colbk, const uint8_t audc[4], uint16_t jmp);
// before the 6502 starts the player: nothing but 'A8PC' at $D5FC (the
// menu's reboot stub waits for 'A8' there, as for ATR mode)
void vid_sig_block(uint8_t blk[VID_BLOCK]);

// a field: COLBK from the picture (its 192 values), the field's 262
// samples; swap: each row's two lines the other way round; last: the jump
// after the last line (jp->frame_end, or jp->quit for the fade)
void vid_build_field(vid_field_t *f, const uint8_t colbk[VID_ROWS], const uint8_t audio[VID_LINES],
	bool swap, const vid_jumps_t *jp, uint16_t last);
// the sound from sample `from` down to 0 over a field
void vid_fade_audio(uint8_t audio[VID_LINES], uint8_t from);

// a picture's screen bytes into a window (lines 0-101 at $A000, 102-191 at
// $B000); swap: lines 2r and 2r+1 exchanged
void vid_fill_screen(uint8_t *win, const uint8_t payload[VID_PAYLOAD], bool swap);

typedef struct {
	int (*read)(void *ctx, void *buf, uint32_t n);	// bytes read, < 0 on error
	int (*seek)(void *ctx, uint32_t off);			// 0 ok
	void *ctx;
	vid_header_t hdr;
	uint32_t field;					// the next field's number
	uint8_t payload[VID_PAYLOAD];	// the current picture
	uint8_t scratch[VID_PAYLOAD];
	uint8_t zbuf[VID_PIC_MAX];
	inflate_work_t iw;
} vid_stream_t;

int vid_stream_open(vid_stream_t *s);
// the next field (after the last, the first again): 1 a new picture (in
// s->payload), 0 the same, < 0 an error
int vid_stream_next(vid_stream_t *s, uint8_t audio[VID_LINES]);

#endif
