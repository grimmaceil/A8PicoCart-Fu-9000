/* The trackers' frame, force-included before every file of trk/ (-include trk.h). libxmp's player counts in float (the RP2040 has it in ROM, no
 * double), the tune stays in flash behind music.h's sector list, memory is the one arena trk_open is given, and what every tick runs lies in the
 * core's overlay (.trk_ram.*, taken by .ov_trk): the pictures empty the flash's cache between two fields. */
#ifndef TRK_H
#define TRK_H
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../music.h"
#define HAVE_POWF
#define LIBXMP_NO_PROWIZARD
#define LIBXMP_NO_DEPACKERS
#define double float
#define pow powf
#define log logf
#define floor floorf
#define ceil ceilf
#define fabs fabsf
#define time(p) 0			/* (the random seed: fixed) */

#define TRK_STR2(x) #x
#define TRK_STR(x) TRK_STR2(x)
#define TRK_RAM __attribute__((section(".trk_ram." TRK_STR(__LINE__))))	/* (a name a function: --gc-sections) */
#define RAMFUNC __attribute__((noinline)) TRK_RAM

void *trk_alloc(size_t n), *trk_realloc(void *p, size_t n), trk_free(void *p);
#define malloc(n) trk_alloc(n)
#define calloc(a, b) trk_alloc((size_t)(a) * (b))	/* (cleared, both) */
#define realloc trk_realloc
#define free trk_free

static inline uint8_t trk_byte(uint32_t pos) { return pos < mu.size ? *mu_at(pos) : 0; }	/* the file's, 0 behind its end */

/* a sample's kind; the loaders' flags for IT's packing */
enum { TRK_16 = 1, TRK_UNS = 2, TRK_BE = 4, TRK_DELTA = 8, TRK_PACK = 16, TRK_215 = 32, TRK_ADPCM = 64, TRK_RAMMED = 128 };
#define TRK_LOAD_214 0x10000
#define TRK_LOAD_215 0x20000
/* a pattern's format: how trk_event reads its rows */
enum { TRKP_PT, TRKP_NT, TRKP_UST, TRKP_FLT8, TRKP_MMD0, TRKP_MMD1, TRKP_MED4, TRKP_XM, TRKP_S3M, TRKP_IT, TRKP_ITN };		/* (to MED4 the Amiga's) */
extern const uint8_t trk_nomap[242];	/* zeros: no key map, no envelope */

struct module_data; struct xmp_event; struct xmp_instrument; struct xmp_module; struct context_data; struct xmp_sample; struct trk_dec;
struct xmp_event *trk_event(struct module_data *m, int pat, int chn, int row);
void trk_newmap(struct xmp_instrument *), trk_sharemap(struct xmp_module *, int i);

/* the packed formats' reader: a row after the other, the place kept */
struct trk_seq { uint32_t pos, end; int pat, row; uint8_t mask[64], fxp[64], last[64][5]; };
void trk_row_xm(struct module_data *, struct trk_seq *, struct xmp_event *), trk_row_s3m(struct module_data *, struct trk_seq *, struct xmp_event *),
	trk_row_it(struct module_data *, struct trk_seq *, struct xmp_event *, int new_fx), trk_row_med4(struct module_data *, struct trk_seq *, struct xmp_event *),
	trk_row_mmd(struct module_data *, uint32_t pos, int row, struct xmp_event *, int v1);

extern struct context_data *trk_ctx;	/* (the tests look in) */
void trk_kind(const char *format, int voices);
/* trk_mix.c. The voices play at twice the field's rate into trk_two + TRK_PAST; trk_half makes the field's n outputs of it */
#define TRK_PAST 14
extern int32_t trk_two[TRK_PAST + 2 * VID_LINES];
void trk_half(int32_t *out, int n);
void trk_mix(struct context_data *, int32_t *out, int at, int n);
extern int32_t trk_was[MU_POINTS];
void trk_wave(int v, const int32_t *o, int at, int n);
/* trk_loop.S: a voice's outputs, a line between its samples (kind: bit 0 of 16 bits, bit 1 unsigned), or the Amiga's steps: signed 8 bits, step 33 to 65535 */
void trk_loop(const uint8_t *b, uint32_t p, int step, int vol, int32_t *o, int n, int kind);
void trk_steps(const uint8_t *b, uint32_t p, int step, int vol, int32_t *o, int n, uint32_t inv);	/* inv 0xffffffff / step */
void trk_points(struct module_data *, int smp), trk_it(struct trk_dec *, int kind, int8_t *o, int n),
	trk_xm(struct trk_dec *, const struct xmp_sample *, int8_t *o, int n);
int trk_npoints(const struct xmp_sample *);
#endif
