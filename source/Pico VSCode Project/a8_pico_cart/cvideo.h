/**
 * What the Game Boy and the Atari 2600 share: the picture being drawn, its colours, its sound, the inputs (cv), and
 * what the Atari side takes of them (cvideo.c; pure C, no SDK: the firmware's session.c, vsim, tests/cores), and the two
 * cores' interface. Design: docs/superpowers/specs/2026-12-23-gb-2600-design.md.
 *
 * The picture is ANTIC mode E: 160 pixels, 2 bits each, four a byte, the leftmost in bits 7-6; code 0 COLBK, 1 COLPF0,
 * 2 COLPF1, 3 COLPF2. Row y is scan line y + 8, in the NES's views (nes_video.h): 0-101 at $A000, 102-191 at $B000 (ANTIC's
 * counter can't cross $B000), 192-238 at $B6B8 of the bottom view, where the 6502 goes in scan line 199. A core draws
 * every frame, whole, into the picture cv names, one of three in turn: core 1 may show the two before it meanwhile.
 *
 * A scan line's record (video.h: 8 bytes, +0 to +2 read before the 6502's WSYNC and written in that line's blank, +3 to
 * +5 after it, so they are the line before's) holds the six registers cplayer.asm writes a line:
 *            +0      +1      +2      +3 (line k-1)  +4 (k-1)  +5 (k-1)
 *   2600     COLPF0  COLPF1  COLPF2  COLBK          AUDC1     AUDC2      = COLUPF, COLUP0, COLUP1, COLUBK, TIA channels 0, 1
 *   Game Boy COLPF0  COLPF1  AUDC1   AUDC2          AUDC3     AUDC4      = the row's dark and light grey, the level's four voices
 * (the Game Boy's code is 3 - shade: black COLBK, 0, set once by the 6502, and white COLPF2: the +0 of the lines beside the picture, whose
 * own COLPF0 shows nothing: the 6502 takes it in the field's blank lines, the last time in line 0)
 */
#ifndef __CVIDEO_H__
#define __CVIDEO_H__

#include <stdbool.h>
#include <stdint.h>
#include "video.h"
#include "nes_video.h"
#include "vpad.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CV_ROWS			239		// row y is scan line y + 8, its 40 bytes at NES_AT(y) (nes_video.h)
enum { CV_NES, CV_GB, CV_VCS, CV_SMS, CV_A52, CV_A78, CV_MUS, CV_VID };	// the session's machine (the Master System's core: sms/sms.h; music: music.h; a video: video.h)
typedef struct {
	uint32_t col[CV_ROWS];		// row y's GTIA colours, a byte a code, code 0's the lowest: 2600 COLUBK, COLUPF, COLUP0, COLUP1; Game
								// Boy black, dark, light, white (white << 24 | light << 16 | dark << 8; one white a picture). All 0 when a frame starts
	uint8_t *top, *bot;			// the picture to draw into: its two views' starts
	uint8_t y0, ny;				// its rows (the core sets them: zoom, machine); the display list follows them
	uint8_t mach;				// VID_M_* | 0x80 once the 6502 has said the machine; 0 during the first frame (taken as NTSC)
	uint8_t pad;				// Game Boy: port 1, 1 = down: A B Select Start Right Left Up Down from bit 0
	uint8_t raw[RAW_REGS];		// the inputs as read (vpad.h)
	uint8_t key;				// KBCODE & 0x3F of a key newly down since the last frame, else 0xFF
	uint16_t k;					// sound lines written this frame (the core counts; at most VID_LINES)
	union {
		uint8_t snd[2][VID_LINES] __attribute__((aligned(4)));	// a level a scan line, as the field takes them. NES, Game Boy: [0], 0-60. 2600: [0], [1], 0-15 each.
									// (By words: the Game Boy's sound clears four at a time)
		int16_t smp[VID_LINES];		// NES, Master System, Game Boy, till the frame's end (tone_frame): a sample a scan line, less its mean, in 1/128 of a level
	};
	uint32_t t;					// when a field began, the Pico's us: the one before the last made; 0: none yet (a video's clock)
	uint8_t sw;					// the 2600's switches, SWCHB's bits (its core sets them; key and menu turn them)
	uint8_t own;				// music, a video: 1: ESC and P are the core's, as cv.key, and no pause is cv_frame's; 2: this field is the last, its sound gone down to 0
} cv_t;
extern cv_t cv;
static inline uint8_t *cv_row(int y) { return (y < 192 ? cv.top : cv.bot) + NES_AT(y); }

// The sound's filters, by the settings (save.h's set.mus): the high pass, the equalizer's seven bands, the low pass
#define TONES	9
typedef struct { int32_t a1, a2, g, m0, m1, m2, s1, s2; } svf_t;	// a filter's factors, 1/16384 (a1 0: not run), and its state
typedef struct { svf_t f[TONES]; int32_t peak, x[VID_LINES]; } tone_t;	// a console's: all 0, then tone_set
extern const char tone_high[], tone_low[];		// the corners' names, each after the one before's 0
const char *cv_word(const char *w, int n);		// such a list's name n
void tone_set(svf_t *f);			// the factors from the settings
void tone_out(svf_t *f, int32_t *x, int n, int32_t *peak, int least, int sink);
void tone_frame(tone_t *t);			// a console's frame: cv.smp, cv.k of them, to cv.snd[0]

// Before a core's first line (a core draws a whole frame before its first cv_frame): cv cleared (it is .bss, so a second
// session has the last one's), the first picture's views, key 0xFF, raw every input up (active low: 0 is RESET, SELECT
// and all sticks down; the pots 228). ns_open and both harnesses call it, after gb_open / vcs_open: those don't write cv
void cv_start(uint8_t *top, uint8_t *bot);
int  cv_dlist(uint8_t d[NES_DL_MAX], int y0, int ny);	// mode E list for those rows; its length
void cv_build_field(vid_field_t *f, int lines, int vcs, bool end);	// the field's records from cv, for `lines` lines
									// (ANTIC's: VID_LINES_NTSC, _PAL); end: the fade's field, no marker in its last
int  cv_frame(void);				// the core calls it once a console frame, all lines drawn: publishes, waits for room,
									// fills cv for the next frame. 1: quit. (session.c; tests/cores/*.c)

// The cores. Called directly, never through a pointer (stack_room.sh follows only bl). open: NULL, or the menu's message
// (30 characters at most). list[k]: file sector k is at base + list[k] * 512; list and heap stay put for the session
const char *gb_open(void *heap, uint8_t *ram, const uint16_t *list, uintptr_t base, uint32_t size);
uint32_t gb_battery(void);			// after gb_open: the bytes from ram on that the cartridge's battery keeps; 0: it has none
void gb_main(void);					// returns when cv_frame returned 1
const char *vcs_open(void *heap, uint8_t *ram, const uint16_t *list, uintptr_t base, uint32_t size);	// (ram: the memory card's, savekey.h)
void vcs_main(void);
#define CV_HEAP			27440	// heap's bytes; each core asserts its state fits

#ifdef __cplusplus
}
#endif

#endif
