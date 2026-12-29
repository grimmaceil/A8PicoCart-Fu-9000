/**
 * Music on the cart: one session (session.h's fields, slots, pause, fade and QUIT as the Game Boy's: cv, cv_frame), a tune in place
 * of a game. Design: docs/superpowers/specs/2026-12-25-music-player-design.md. Three parties meet in mu and nowhere else:
 *   a core      a format's player, one overlay set (.ov_*), code and constants in RAM: checks the file, makes the outputs
 *   the session music.c, in flash: the file's sector list, the levels, the text, the keys, the folder's next tune
 *   the pictures vis.c, in flash too (the core leaves the cache to them, but for the tune): draw one field
 * A field: x_play(mu.mix, mu.lines), mus_level (the filters; to cv.snd[0], 0-60), mus_voices, vis_frame, mus_panel, cv_frame.
 *
 * The picture: 192 lines of ANTIC mode F at scan lines 32-223 on NTSC and PAL, 40 bytes each, in one piece ($A010-$BE0F: the
 * player's own display list, mplayer in cplayer.asm). Three buffers in turn; the one cv.top names is drawn whole every field. The first
 * mu.rows lines are the picture's (vis.c), the rest the panel's text; the screen saver's picture has all 192. Every line has its own word
 * mu_line[y] (cv_build_field takes it as it is: the places of a Game Boy row's two greys):
 *   MU_LUM(h)  GTIA 9:  80 pixels, a nibble each (the left one in bits 7-4), luminance 0-15 of hue h
 *   MU_HUE(l)  GTIA 11: 80 pixels, hue 1-15 at luminance l (even, 0-14); 0 is black whatever l
 *   MU_TEXT    GTIA off: 320 pixels, a bit each (bit 7 left), white on black
 *   MU_FINE(c, d) ANTIC's mode E (mus_field puts it in the list): 160 pixels, 2 bits each: 0 colour c, a line's own; 1 colour d, line 0's for the
 *                 whole field; 2 white; 3 black
 * All 80 pixels show (black players lie over the border beside them, not over the picture).
 */
#ifndef __MUSIC_H__
#define __MUSIC_H__

#include "cvideo.h"

#define MU_LUM(h)	((uint32_t)VID_PRIOR_LUM << 8 | (uint32_t)(h) << 20)
#define MU_HUE(l)	((uint32_t)VID_PRIOR_HUE << 8 | (uint32_t)(l) << 16)
#define MU_TEXT		(1u << 8)		// PRIOR $01: the players (the black border) in front, no GTIA mode
#define MU_FINE(c, d)	(0x11u << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)	// (PRIOR's bit 4, the fifth player: none shows, it only marks the line)
#define MU_ROWS		192				// the screen's lines
#define MU_PANEL	64				// the panel's of them, below: seven rows of text
#define MU_BANDS	7				// the equalizer's: 62 Hz to 4 kHz, an octave each
#define mu_row(y)	((uint32_t *)(void *)(cv.top + 16) + 10 * (y))	// line y's 40 bytes, word aligned; y + 1 is 40 on
#define mu_line		(cv.col + 24)	// line y is scan line y + 32, cv's row y + 24 (cv.y0 = 24, cv.ny = 192 for good)
#define MU_V		8				// voices shown at most
#define MU_POINTS	(VID_LINES / 2)	// a voice's points a field: every second output, mu.lines / 2 of them (131 NTSC, 156 PAL)
#define MU_SECTORS	4096			// the biggest file, in 512-byte sectors: 2 MB
#define MU_BEAT		1				// mu.beat's bits
#define MU_BEATS	0x80

typedef struct { int32_t a1, a2, g, m0, m1, m2, s1, s2; } mus_svf_t;	// a filter's factors, 1/16384 (a1 0: not run), and its state
typedef struct {				// what the user has set, for every tune, until the power goes (still: for good, /PLAYER.SAV)
	int8_t eq[MU_BANDS];		// -6 to 6, 2 dB a step
	uint8_t on, high, low, loop, still;	// the equalizer; the two filters' corners, 0 off (music.c's lists); a tune again and again; 1: the phosphor saver off, no roll
} mus_set_t;
extern mus_set_t mus_set;

typedef struct {
	// the session's, before x_open
	uintptr_t base;					// the drive's slots in flash, the cached window
	uint32_t size;					// the file's bytes
	uint16_t rate, lines;			// outputs a second and a field: 15,700 and 262 (NTSC ANTIC), 15,557 and 312 (PAL)
	// the core's: x_open's; x_song may write them again
	char title[40], author[40];		// the file's bytes as they are, NUL-ended; bit 7 ignored, under a space a space
	char kind[16];					// "SID 6581", "MOD 4 voices"
	uint8_t songs, song;			// tunes in the file, 1 at least; the one to start with, then the one playing (from 0)
	uint8_t voices;					// 1-8, those with wave (more in the tune: the first 8, or mixed in pairs); 0: none known, the
									// session puts the whole mix in wave[0] and says 1
	uint16_t len;					// a tune's seconds where the file says, $FFFF: end will come; 0: neither, 3 minutes then
	uint8_t end;					// x_play: 1, and it stays, once the tune is over (its end or its loop's start reached)
	uint8_t skip;					// the session's: 1: these outputs pass unheard: x_play leaves out what only makes sound, and out, wave and note as they are
	uint8_t beat;					// x_play: MU_BEATS the core knows the beat (a tracker's rows), MU_BEAT one begins in this field
	uint8_t note[MU_V];				// x_play: the pitch as a MIDI number (60 middle C, mu_note); 0 none, noise, not known
	int8_t wave[MU_V][MU_POINTS];	// x_play: each voice alone after its volume, 0 its rest, output 2i at [i]
	int32_t mix[VID_LINES];			// x_play's outputs: 32,767 full scale, 2^21 at most, any offset (a high-pass follows, then a gain)
	// the pictures', every field (mus_voices), read only for them, as cv.snd[0] and cv.k are
	uint8_t vol[MU_V];				// 0-63: the highest of |wave|
	uint8_t hit;					// bit v: voice v got louder by an eighth of the scale in this field: a note began
	uint8_t rows, roll;				// the lines to draw, MU_ROWS or MU_ROWS - MU_PANEL; the lines the whole picture is turned up by
	uint8_t band;					// the equalizer's slider in hand
	uint32_t vis[516];				// vis.c's: 2,064 bytes, cleared when the session starts and never again: a tune's change is no
									// change of picture
	// the session's
	int32_t mean, peak;				// mus_level's
	mus_svf_t f[MU_BANDS + 2];		// the high pass, the bands, the low pass
	uint32_t at;					// outputs made of this second
	uint16_t sec, to, idle, tick;	// the tune's seconds; those it is on its way to (seek); fields since a control was used; fields (a long name's walk)
	uint8_t core, quiet, held, whole;	// the core loaded; silent fields in a row; the pad's bits last field; 1: wave[0] is the whole mix
	uint8_t fps, sel, page, rep;	// fields a second; the control in hand; 1: the sliders, 2: the list, 3: the menu's screen saver, no tune; fields a direction is held (255: no more till it is let go)
	uint8_t seek, hold, on, last, fast;	// on the way to mu.to; paused; the last field sounded; its last level; fields in which the gain comes back quickly
	char path[256], name[100];		// the file's: folder and 8.3 name (a playlist's: as it is written there); its long name
	char list[256];					// the playlist's path, or "": the folder's order
	int16_t line;					// ... its entry that plays, from 0
	uint16_t look;					// the picture and the palette while the list has their place (vis_look)
	uint8_t go;						// left from the list: 1: the menu opens lst_at
	char save[12];					// "/PLAYER.SAV", save_open's
} mu_t;
extern mu_t mu;						// the arena, from AR_NES_HEAP on: behind the player's image
extern uint16_t mu_list[MU_SECTORS];	// the arena's fourth window: file sector k is at mu.base + mu_list[k] * 512; an MP3 over 2 MB: the FAT sector of each 2 KB (mp3_at)

// the file's bytes at pos: a pointer good to the next multiple of 512; or n of them copied (a core sees to pos < mu.size)
static inline const uint8_t *mu_at(uint32_t pos) { return (const uint8_t *)(mu.base + ((uintptr_t)mu_list[pos >> 9] << 9) + (pos & 511)); }
void mu_read(void *to, uint32_t pos, uint32_t n);
uint8_t mu_note(uint32_t hz16);		// 16 x Hz to a MIDI number

// A core, x its name; called by name from music.c's switches (no pointers: tests/stack_room.sh). Its static variables lie behind mu in the
// arena (memmap_custom.ld, a NOLOAD section a core), cleared before x_open; ram is what is left behind them, n bytes, word aligned, not
// cleared. Core 1 serves the last, silent field again and again while x_open and x_song run: they may take their time (0.2 s is not
// noticed)
//   const char *x_open(uint8_t *ram, uint32_t n);	the file (mu.size, mu_at) checked, read as far as needed, mu's fields filled; NULL,
//											or the menu's message (30 characters at most)
//   void x_song(int k);					tune k from its start, at mu.rate; again and again
//   void x_play(int32_t *out, int n);		the next n outputs (n = mu.lines); its own tick count inside; wave, note, end, beat
// At most 8.6 ms a field on NTSC, 10.8 on PAL, in the simulator with the cache emptied before each field.
const char *trk_open(uint8_t *ram, uint32_t n);	// MOD, MED, S3M, XM, IT (trk/)
void trk_song(int k), trk_play(int32_t *out, int n);
const char *hvl_open(uint8_t *ram, uint32_t n);	// AHX, Hively (trk/hvl.c), in the same overlay
void hvl_song(int k), hvl_play(int32_t *out, int n);
const char *mos_open(uint8_t *ram, uint32_t n);	// SID, SAP, NSF, the Atari trackers' files (mos/)
void mos_song(int k), mos_play(int32_t *out, int n);
const char *vgm_open(uint8_t *ram, uint32_t n);	// VGM, VGZ with an AY-3-8910 or a YM2149, with a YM2612 and an SN76489 (vgm/)
void vgm_song(int k), vgm_play(int32_t *out, int n);
const char *ay_open(uint8_t *ram, uint32_t n);	// YM, VTX, PT3, AY (ay/); KSS too, which no name in music.c leads to: no real file of it has been played
void ay_song(int k), ay_play(int32_t *out, int n);
const char *gbs_open(uint8_t *ram, uint32_t n);	// GBS (gbs/)
void gbs_song(int k), gbs_play(int32_t *out, int n);
const char *spc_open(uint8_t *ram, uint32_t n);	// SPC (spc/)
void spc_song(int k), spc_play(int32_t *out, int n);
const char *mp3_open(uint8_t *ram, uint32_t n);	// MP3 (mp3/)
void mp3_song(int k), mp3_play(int32_t *out, int n);

extern const uint8_t font8[96][8];	// (font8.h)

// The pictures (vis.c)
void vis_open(unsigned look);		// after cv.mach, and when the list gives mu.vis back: cleared, the picture look & 255, the palette look >> 8 (any number will do)
void vis_any(unsigned r);			// ... of the pictures that need no tune, one by r
unsigned vis_look(void);			// those two as they are
void vis_frame(void);				// a field: the first mu.rows of mu_row and mu_line written, all of them (the buffer has what it had
									// three fields ago)
void vis_eq(void);					// in its place: the equalizer's sliders over the spectrum, MU_ROWS - MU_PANEL lines (their names: music.c)
void vis_next(int dir);				// 1 the next picture, -1 the one before
void vis_colour(int dir);			// ... palette
const char *vis_name(int colour);	// the picture's name, 1: the palette's

// music.c, for session.c (and is_music_file: atari_cart.h)
void mus_entry(char *path);			// fno: path's file, with its long name
const char *mus_open(void);			// mu.path's file: its list, its core loaded and its x_open; NULL or the message
void mus_main(void);				// returns when cv_frame returned 1

#endif
