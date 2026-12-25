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

typedef struct {
	short count[16];		// codes of each length
	short symbol[288];		// symbols in canonical order
} inflate_huff_t;

// the decoder's tables (~3K), wherever the caller keeps them
typedef struct {
	inflate_huff_t fix_len, fix_dist, dyn_len, dyn_dist;
	short lengths[286 + 30];
	int fix_built;			// 0 the first time
} inflate_work_t;

// Inflates src into dst (at most dst_cap bytes); *dst_len = bytes made.
int inflate_raw(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap, size_t *dst_len,
	inflate_work_t *w);

#endif
