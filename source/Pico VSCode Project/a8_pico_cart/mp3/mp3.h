/**
 * The core mp3's parts (music.h's x is mp3): mp3_open.c, in flash, reads the tags and finds the first frame; mp3.c decodes and plays, in the overlay .ov_mp3
 * with its tables (mp3_tab.h). After minimp3, by lieff and others, CC0 (UPSTREAM.md, LICENSE).
 */
#ifndef __MP3_H__
#define __MP3_H__

#include "../music.h"

#define TAPS		32				// mp3_tab.h's fir
#define KEEP		511				// a frame's main data may begin so many bytes before it
#define PAST		40				// bytes behind a frame's main data that a lying length reads: 39 scale factors of 4 bits, two lines
#define MAIN		(KEEP + 1441 + PAST)	// ... and a frame's (320 kbit at 32 kHz)

typedef struct {					// a granule of a channel, as the side information has it
	uint16_t bits, big, comp;		// its bits; its pairs of lines from the big tables; how long its scale factors are
	uint8_t gain, type, mixed;		// type: 0 long, 1 long before short, 2 short, 3 long after short; mixed: the bands that are long all the same
	uint8_t table[3], bands[3];		// a table for so many scale factor bands + 1
	uint8_t sub[3], pre, scale, four, share;	// a short window's gain; more for the upper bands; the factors' step; the small tables; factors as the granule before
} gr_t;

typedef struct {
	uint32_t first;					// mp3_open's: the first frame's place
	uint32_t pos, head;				// the next frame's; the last one's header, 0: out of step
	uint32_t at, step;				// the next output's place in pcm, 16.16; samples an output
	const uint8_t *bs; uint32_t bit;	// what bits() reads
	uint16_t hz, res, lim, have;	// the rate; bytes in main; the lines decoded; samples in pcm
	uint8_t sr, nb, n;				// mp3_tab.h's row; the bands of 18 lines in use; outputs a time slot: 16 (half the rate) or 32
	uint8_t v1, two, ext;			// MPEG 1; two channels; joint stereo: 2 middle and side, 1 intensity
	uint8_t left, gr, ok;			// granules of this frame still to come, the next; 0: nothing to decode, silence
	gr_t g[2][2];
	uint8_t ist[2][40];				// a channel's scale factors as read: the next granule may share them; the right one's are places for intensity
	int8_t top[3];					// the last band with anything in it, a window
	uint8_t main[MAIN];
	int16_t pcm[TAPS + 576];		// 8,192 full scale
	int16_t s[18][32];				// the bands' samples, a time slot a row, 8,192 full scale
	int16_t v[15 + 18][64];			// the synthesis' memory: a slot's 32 values for an even age, 32 for an odd one
	int32_t ov[32][18];				// the second half of the blocks before, << 19
	int32_t x[2][576];				// the lines, << 21
} mp3_t;
extern mp3_t mp3;

// The byte at pos. Up to 2 MB mu_list has the file's sectors, as every core's; for a bigger file the FAT sectors of its 2 KB pieces, and the drive's map, in
// RAM all session, where each lies (flash_fs.c's fs_map: 8 bytes, then a FAT sector's place each)
extern uint16_t fs_map[];
static inline const uint8_t *mp3_at(uint32_t pos)
{
	uint32_t k = pos >> 9;
	k = mu.size > MU_SECTORS * 512 ? fs_map[4 + mu_list[k >> 2] + (k & 3)] : mu_list[k];
	return (const uint8_t *)(mu.base + (k << 9) + (pos & 511));
}
uint32_t mp3_head(uint32_t p), mp3_hz(uint32_t h), mp3_kbit(uint32_t h), mp3_len(uint32_t h);
int mp3_sync(uint32_t n);			// to the next frame, within n bytes
uint32_t mp3_tag(uint32_t p);		// (mp3_open.c) the bytes of an ID3v2 tag at p, 0: none there

#endif
