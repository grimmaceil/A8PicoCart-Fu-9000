/**
 * Raw deflate (RFC 1951) decoder, memory to memory, no allocation: the
 * video player's pictures (video.c). An altered version of
 * Mark Adler's puff.c (zlib's contrib/puff; its licence: inflate.c). No SDK headers.
 */
#ifndef __INFLATE_H__
#define __INFLATE_H__

#include <stddef.h>
#include <stdint.h>

#define INFLATE_OK			0
#define INFLATE_ERR_INPUT	(-1)	// the stream ended early
#define INFLATE_ERR_OUTPUT	(-2)	// more output than dst_cap
#define INFLATE_ERR_DATA	(-3)	// not a valid stream

#define INFLATE_FAST		9		// codes up to these bits are looked up, longer ones decoded a bit at a time

typedef struct {
	short count[16];		// codes of each length
	short symbol[288];		// symbols in canonical order
	uint16_t fast[1 << INFLATE_FAST];	// by the stream's next bits: symbol << 4 | its code's length; 0: a longer code, or none
} inflate_huff_t;

// the decoder's tables (~4K), wherever the caller keeps them: a block's literals and lengths (its code lengths' code before), its distances
typedef struct {
	inflate_huff_t len, dist;
	short lengths[288 + 30];
} inflate_work_t;

// Inflates src into dst (at most dst_cap bytes); *dst_len = bytes made.
int inflate_raw(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap, size_t *dst_len,
	inflate_work_t *w);

#endif
