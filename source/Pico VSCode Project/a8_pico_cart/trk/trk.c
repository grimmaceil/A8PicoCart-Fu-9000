/* The arena, the file, the rows and the samples behind libxmp's own names, and the core's three calls (music.h) for MOD, MED, S3M, XM and IT */
#include "common.h"
#include "player.h"
#include "mixer.h"
#include "virtual.h"
#include "rng.h"
#include "period.h"
#include "loaders/loader.h"
#include <setjmp.h>

const uint8_t trk_nomap[242];
struct context_data *trk_ctx;

/* the arena: up only; free takes back the last block (the loaders' scratch), realloc grows it in place. Four bytes before a block (eight on the
 * PC, for its pointers): its size and the way back to the block before it, in words. Full: trk_open's setjmp */
typedef struct { uint16_t n, back; } __attribute__((aligned(sizeof(void *)))) blk;
#define UP(n) (((n) + sizeof(blk) - 1) & ~(sizeof(blk) - 1))
static uint8_t *brk0, *brk1, *play; static blk *last; static jmp_buf *full;	/* free from brk0 to brk1; play: the voices' place (trk_song) */
#ifdef __SANITIZE_ADDRESS__		/* (the tests: what is no block is out of bounds) */
#include <sanitizer/asan_interface.h>
#define SHUT(p, n) ASAN_POISON_MEMORY_REGION(p, n)
#define OPEN(p, n) ASAN_UNPOISON_MEMORY_REGION(p, n)
#define RAW __attribute__((no_sanitize("address")))
#else
#define SHUT(p, n) ((void)0)
#define OPEN(p, n) ((void)0)
#define RAW
#endif
RAW void *trk_alloc(size_t n)
{
	blk *b = (blk *)brk0;
	uint8_t *p = brk0 + sizeof *b;
	if (n > 262000 || p + UP(n) > brk1) longjmp(*full, 1);
	b->n = UP(n) / 4, b->back = last ? (uint32_t *)b - (uint32_t *)last : 0;
	last = b, brk0 = p + UP(n), OPEN(p, n);
	return memset(p, 0, n);		/* (a multiple of 4 on the cart, or as good as: the odd bytes behind it are nobody's) */
}
RAW void trk_free(void *p)
{
	if (!p || (blk *)p - 1 != last) return;
	SHUT(p, brk0 - (uint8_t *)p), brk0 = (uint8_t *)last, last = last->back ? (blk *)((uint32_t *)last - last->back) : 0;
}
RAW void *trk_realloc(void *p, size_t n)
{
	if (!p) return trk_alloc(n);
	size_t old = ((blk *)p)[-1].n * 4;
	if ((blk *)p - 1 == last) {
		if (n > 262000 || (uint8_t *)p + UP(n) > brk1) longjmp(*full, 1);
		SHUT(p, UP(old)), OPEN(p, n);
		if (n > old) memset((uint8_t *)p + old, 0, n - old);
		last->n = UP(n) / 4, brk0 = (uint8_t *)p + UP(n);
		return p;
	}
	return n <= old ? p : memcpy(trk_alloc(n), p, old);
}

/* the file */
size_t hio_read(void *d, size_t a, size_t n, HIO_HANDLE *f)
{
	uint8_t *o = d; size_t k = a * n, i;
	if (f->pos + (long)k > f->size) k = f->pos < f->size ? f->size - f->pos : 0, f->error = EOF;
	for (i = 0; i < k; i++) o[i] = *mu_at(f->pos++);
	return a ? k / a : 0;
}
uint8_t hio_read8(HIO_HANDLE *f) { if (f->pos >= f->size) { f->error = EOF; return 0xff; } return *mu_at(f->pos++); }
int8_t hio_read8s(HIO_HANDLE *f) { return hio_read8(f); }
uint16_t hio_read16l(HIO_HANDLE *f) { int a = hio_read8(f); return a | hio_read8(f) << 8; }
uint16_t hio_read16b(HIO_HANDLE *f) { int a = hio_read8(f); return a << 8 | hio_read8(f); }
uint32_t hio_read32l(HIO_HANDLE *f) { uint32_t a = hio_read16l(f); return a | (uint32_t)hio_read16l(f) << 16; }
uint32_t hio_read32b(HIO_HANDLE *f) { uint32_t a = hio_read16b(f); return a << 16 | hio_read16b(f); }
int hio_seek(HIO_HANDLE *f, long o, int w)
{
	o += w == SEEK_SET ? 0 : w == SEEK_CUR ? f->pos : f->size;
	return o < 0 ? f->error = EINVAL, -1 : (f->pos = o, 0);	/* (past the end is allowed, as fseek's) */
}
long hio_tell(HIO_HANDLE *f) { return f->pos; }
long hio_size(HIO_HANDLE *f) { return f->size; }
int hio_eof(HIO_HANDLE *f) { return f->pos >= f->size; }
int hio_error(HIO_HANDLE *f) { int e = f->error; f->error = 0; return e; }
uint16 readmem16l(const uint8 *p) { return p[0] | p[1] << 8; }
uint16 readmem16b(const uint8 *p) { return p[0] << 8 | p[1]; }
uint32 readmem32l(const uint8 *p) { return readmem16l(p) | (uint32)readmem16l(p + 2) << 16; }
uint32 readmem32b(const uint8 *p) { return (uint32)readmem16b(p) << 16 | readmem16b(p + 2); }

/* key maps: one a kind (an XM of 128 instruments has few different ones) */
static struct xmp_map keymap[XMP_MAX_KEYS];
void trk_newmap(struct xmp_instrument *x) { if (x->map != keymap) memset(keymap, 0, sizeof keymap), x->map = keymap; }
void trk_sharemap(struct xmp_module *mod, int i)
{
	if (mod->xxi[i].map != keymap) return;
	if (!memcmp(keymap, trk_nomap, sizeof keymap)) { mod->xxi[i].map = (struct xmp_map *)trk_nomap; return; }
	for (int j = i; j--;) if (!memcmp(keymap, mod->xxi[j].map, sizeof keymap)) { mod->xxi[i].map = mod->xxi[j].map; return; }
	mod->xxi[i].map = memcpy(trk_alloc(sizeof keymap), keymap, sizeof keymap);
}

/* a sample: checked as libxmp's sample.c does, and left where it is */
int libxmp_load_sample(struct module_data *m, HIO_HANDLE *f, int flags, struct xmp_sample *x, const void *buffer)
{
	int w = x->flg & XMP_SAMPLE_16BIT ? 2 : 1, ch = x->flg & XMP_SAMPLE_STEREO ? 2 : 1;
	long bytes, left;
	if (x->len <= 0 || x->len > MAX_SAMPLE_SIZE || flags & (SAMPLE_FLAG_ADLIB | SAMPLE_FLAG_NOLOAD)) return 0;
	bytes = (long)x->len * w * ch, left = f->size - f->pos;
	if (left <= 0) return 0;
	x->kind = (w == 2) | (flags & SAMPLE_FLAG_UNS ? TRK_UNS : 0) | (flags & SAMPLE_FLAG_BIGEND && w == 2 ? TRK_BE : 0) | (flags & SAMPLE_FLAG_DIFF ? TRK_DELTA : 0);
	if (flags & (TRK_LOAD_214 | TRK_LOAD_215)) x->kind |= TRK_PACK | (flags & TRK_LOAD_215 ? TRK_215 : 0);
	else if (bytes > left && ~flags & SAMPLE_FLAG_ADPCM) bytes = left - left % (w * ch), x->len = bytes / (w * ch);
	if (x->lps < 0) x->lps = 0;
	if (x->lpe > x->len) x->lpe = x->len;
	if (x->lps >= x->len || x->lps >= x->lpe) x->lps = x->lpe = 0, x->flg &= ~(XMP_SAMPLE_LOOP | XMP_SAMPLE_LOOP_BIDIR);
	if (~x->flg & XMP_SAMPLE_LOOP) x->flg &= ~XMP_SAMPLE_LOOP_BIDIR;
	if (~x->flg & XMP_SAMPLE_SLOOP) x->flg &= ~XMP_SAMPLE_SLOOP_BIDIR;
	if (flags & SAMPLE_FLAG_FULLREP && x->lps == 0 && x->len > x->lpe) x->flg |= XMP_SAMPLE_LOOP_FULL;
	if (flags & SAMPLE_FLAG_ADPCM) x->kind = TRK_DELTA | TRK_ADPCM, f->pos += 16, bytes = (bytes + 1) >> 1;
	x->data = f->pos;
	if (!(x->kind & TRK_PACK)) f->pos += bytes;
	return 0;
}
struct xmp_instrument *libxmp_get_instrument(struct context_data *c, int i) { return (uint32)i < c->m.mod.ins ? c->m.mod.xxi + i : 0; }
struct xmp_sample *libxmp_get_sample(struct context_data *c, int i) { return (uint32)i < c->m.mod.smp ? c->m.mod.xxs + i : 0; }

/* the rows: two kept (MED's hold looks one ahead), the packed formats read on from where they were */
static struct { int pat, row; struct xmp_event ev[XMP_MAX_CHANNELS]; } rows[2];
static struct trk_seq seq;
static void amiga_row(struct module_data *m, uint32_t pos, struct xmp_event *ev, int n, int fmt)
{
	for (; n--; ev++, pos += 4) {
		uint8_t b[4] = { trk_byte(pos), trk_byte(pos + 1), trk_byte(pos + 2), trk_byte(pos + 3) };
		if (fmt == TRKP_PT || fmt == TRKP_UST) libxmp_decode_protracker_event(ev, b);
		else libxmp_decode_noisetracker_event(ev, b);
		if (fmt == TRKP_UST) {			/* Ultimate Soundtracker's 1 is the arpeggio, its 2 both bends */
			if (ev->fxt == 1) ev->fxt = 0;
			else if (ev->fxt == 2 && !(ev->fxp & 0xf0)) ev->fxt = 1;
			else if (ev->fxt == 2 && !(ev->fxp & 0x0f)) ev->fxp >>= 4;
		}
	}
}
struct xmp_event *trk_event(struct module_data *m, int pat, int chn, int row)
{
	int k = row & 1, fmt;
	struct xmp_event *ev = rows[k].ev;
	if (rows[k].pat != pat || rows[k].row != row) {
		const struct xmp_pattern *p = &m->mod.xxp[pat];
		int n = m->mod.chn;
		rows[k].pat = pat, rows[k].row = row, fmt = p->fmt;
		memset(ev, 0, n * sizeof *ev);
		if (!p->pos) ;
		else if (fmt == TRKP_FLT8) {		/* two 4-channel patterns, the second without macros */
			amiga_row(m, p->pos + row * 16, ev, 4, fmt), amiga_row(m, p->pos + 1024 + row * 16, ev + 4, 4, fmt);
			for (int i = 4; i < 8; i++) if (ev[i].fxt == 0x0e) ev[i].fxt = ev[i].fxp = 0;
		} else if (fmt < TRKP_FLT8) amiga_row(m, p->pos + row * 4 * n, ev, n, fmt);
		else if (fmt <= TRKP_MMD1) trk_row_mmd(m, p->pos, row, ev, fmt == TRKP_MMD1);
		else {
			if (seq.pat != pat || seq.row > row) {	/* from the pattern's top */
				memset(&seq, 0, sizeof seq), seq.pat = pat, seq.pos = p->pos;
				if (fmt == TRKP_XM) {		/* its header says how long it is, whatever the version's fields fill */
					uint32_t at = seq.pos + p->head;
					seq.pos += trk_byte(seq.pos) | trk_byte(seq.pos + 1) << 8 | trk_byte(seq.pos + 2) << 16, seq.end = seq.pos + (trk_byte(at - 2) | trk_byte(at - 1) << 8);
				}
				else if (fmt != TRKP_MED4) seq.end = trk_byte(seq.pos) | trk_byte(seq.pos + 1) << 8, seq.pos += fmt == TRKP_S3M ? 2 : 8, seq.end += p->pos + (fmt == TRKP_S3M ? 0 : 8);
			}
			for (; seq.row <= row; seq.row++) {
				if (seq.row < row) memset(ev, 0, n * sizeof *ev);
				if (fmt == TRKP_XM) trk_row_xm(m, &seq, ev); else if (fmt == TRKP_S3M) trk_row_s3m(m, &seq, ev); else if (fmt == TRKP_MED4) trk_row_med4(m, &seq, ev);
				else trk_row_it(m, &seq, ev, fmt == TRKP_ITN);
				if (seq.row < row) memset(ev, 0, n * sizeof *ev);
			}
		}
	}
	return ev + chn;
}

/* tune k from its start: libxmp's start, its blocks in the same places each time (what trk_open put behind them stays) */
static uint32_t left;		/* outputs until the next tick, 16.16: what a tick leaves over goes to the next (cut, BPM 130 ran 0.3% fast) */
void trk_song(int k)
{
	struct context_data *c = trk_ctx;
	struct player_data *p = &c->p;
	uint8_t *top = brk0;
	brk0 = play, last = 0, c->state = XMP_STATE_LOADED, left = 0;
	libxmp_init_random(&c->rng);
	xmp_start_player((xmp_context)c, 15700, XMP_FORMAT_MONO), c->s.freq = mu.rate * 2;	/* (any legal rate: trk_open may come before mu.rate is set) */
	if (top > brk0) brk0 = top;
	memset(trk_two, 0, TRK_PAST * 4);
	if (k) p->sequence = k, p->pos = c->m.seq_data[k].entry_point, p->flow.force_reposition = 1;
	mu.end = 0, mu.len = 0xffff;		/* (end says it: the scan's own time is short where IT delays a pattern, 8.5 s of 65.6) */
}
/* the notes: libxmp's mixer periods are the Amiga's whatever the format, 428 middle C */
#define C4_HZ16	(16 * 261.626f * 428)
void trk_play(int32_t *out, int n)
{
	struct context_data *c = trk_ctx;
	struct player_data *p = &c->p;
	int i, k;
	memset(trk_two + TRK_PAST, 0, n * 8), memset(mu.wave, 0, sizeof mu.wave), mu.beat = MU_BEATS;
	for (i = 0; i < n * 2; i += k, left -= (uint32_t)k << 16) {
		if (left < 65536) {
			if (xmp_play_frame((xmp_context)c)) { mu.end = 1; break; }	/* (no order left to play) */
			if (p->loop_count) mu.end = 1;
			if (!(p->frame | (p->row & 3))) mu.beat |= MU_BEAT;
			left += c->s.ticksize;
		}
		k = MIN(MIN(n * 2 - i, VID_LINES), (int)(left >> 16));
		if (!mu.skip) trk_mix(c, trk_two + TRK_PAST, i, k);
	}
	if (mu.skip) return;
	trk_half(out, n);
	for (i = 0; i < mu.voices; i++) {
		k = p->virt.virt_channel[i].map;
		const struct mixer_voice *v = &p->virt.voice_array[k];
		mu.note[i] = k >= 0 && v->flags & VOICE_RUNS && v->mv ? mu_note(C4_HZ16 / v->period) : 0;
	}
}
void trk_kind(const char *format, int voices)		/* "MOD 4 voices" */
{
	char *o = mu.kind;
	while (*format) *o++ = *format++;
	*o++ = ' ';
	if (voices > 9) *o++ = '0' + voices / 10;
	*o++ = '0' + voices % 10, memcpy(o, " voices", 8);
}
/* PowerPacker, ICE and its kin, SQSH, StoneCracker, MMCMP; Fuzzac, Module Protector, Novotrade, The Player 4 to 6, ProRunner 2, Tracker Packer, FC-M,
 * Promizer; OctaMED's own packing: known by their first four bytes */
static const char packed[] = "PP20PX20ICE!Ice!-CJ-MICKSHE!TMM!TSM!XPKFS404ziRC" "M1.0TRK1MODUP40AP40BP41AP60AP61ASNT!MEXXCPLXFC-M`8`\0MMDC";
const char *trk_open(uint8_t *ram, uint32_t n)
{
	struct context_data *c;
	struct xmp_module *mod;
	struct xmp_sample *x;
	const char *kind = 0;
	HIO_HANDLE f = { mu.size };
	jmp_buf jb;
	int i, need = 0, lim, bad = 1;
	brk0 = ram, brk1 = ram + n, last = 0, full = &jb;
	SHUT(ram, n);
	rows[0].pat = rows[1].pat = seq.pat = -1;
	if (setjmp(jb)) return "Too big for the cart's memory";
	trk_ctx = c = trk_alloc(sizeof *c), mod = &c->m.mod;
	c->m.defpan = 100, c->s.numvoc = 64;		/* xmp_create_context's */
	libxmp_load_prologue(c), c->m.size = mu.size;
#define TRY(x, name) if (!kind && (f.pos = f.error = 0, x##_test(&f, 0, 0)) == 0) f.pos = f.error = 0, kind = name, bad = x##_load(&c->m, &f, 0);
	TRY(xm, "XM") TRY(flt, "MOD") TRY(mod, "MOD") TRY(it, "IT") TRY(s3m, "S3M") TRY(mmd1, "MED") TRY(mmd3, "MED") TRY(med4, "MED") TRY(st, "MOD")
	if (bad) {
		uint8_t b[4];
		f.pos = 0, hio_read(b, 1, 4, &f);
		for (i = 0; i < (int)sizeof packed - 1; i += 4) if (!memcmp(b, packed + i, 4)) kind = "";
		if (b[2] == 0xac && b[3] == 0x1d) kind = "";		/* AC1D */
		return !kind ? "Not a module" : *kind ? "The module is broken" : "Packed module: unpack it first";
	}
	libxmp_load_epilogue(c);
	uint8_t *mark = brk0; blk *l0 = last;		/* the scan's counts go again, its answers stay */
	if (libxmp_prepare_scan(c) < 0 || libxmp_scan_sequences(c) < 0) return "The module is broken";
	struct scan_data *s = c->p.scan;
	i = c->m.num_sequences * sizeof *s;
	OPEN(mark, brk0 - mark), c->m.scan_cnt = 0, brk0 = mark, last = l0;
	c->p.scan = memmove(trk_alloc(0), s, i), brk0 += UP(i), SHUT(brk0, brk1 - brk0);		/* (they may overlap) */
	play = brk0;
	trk_song(0);
	/* packed samples: the small ones unpacked into what the arena has left, the smallest first; the others get their restart points */
#define PACKED(x) ((x)->data && (x)->kind & (TRK_PACK | TRK_DELTA))
#define POINTS(x) (((trk_npoints(x) + 2) * (x->kind & TRK_PACK ? 20 : 2) + 15) & ~7)
	for (i = 0, x = mod->xxs; i < mod->smp; i++, x++) if (PACKED(x)) need += POINTS(x);
	for (lim = 256; lim <= 32768; lim *= 2) for (i = 0, x = mod->xxs; i < mod->smp; i++, x++) if (PACKED(x) && x->len <= lim) {
		if (brk1 - brk0 < need + x->len + 512) goto full_up;
		struct trk_dec d = { 0 };
		d.next = x->data, need -= POINTS(x), x->ck = trk_alloc(x->len);
		if (x->kind & TRK_PACK) trk_it(&d, x->kind, x->ck, x->len); else trk_xm(&d, x, x->ck, x->len);
		if (x->kind & TRK_UNS && ~x->kind & TRK_PACK) for (int b = 0; b < x->len; b++) ((uint8_t *)x->ck)[b] ^= 0x80;
		x->kind = TRK_RAMMED;
	}
full_up:
	for (i = 0; i < mod->smp; i++) trk_points(&c->m, i);
	memcpy(mu.title, mod->name, sizeof mod->name), mu.title[sizeof mod->name] = mu.author[0] = 0, trk_kind(kind, mod->chn);
	mu.songs = c->m.num_sequences, mu.song = 0, mu.voices = MIN(mod->chn, MU_V);
	return 0;
}
void xmp_end_player(xmp_context c) {}
int xmp_play_buffer(xmp_context c, void *b, int n, int l) { return 0; }
