// The video player on a simulated Atari: the real 6502 player (vplayer.h)
// on a small 6502 with the scan line's timing (WSYNC, mode F DMA, refresh),
// core 1's engine (as cart_engines.h emulate_video) and core 0's loop (as
// atari_cart.c video_run) with the real video.c and inflate.c, playing an
// .A8V until a key stops it and the player goes back to the menu.
//
//   vsim FILE.A8V [FRAMES] [fault=missstart|dropclock|dupclock[@FRAME[:LINE]]]
//        [key=option|start|select|key|shift|fire|fire2] [held] [machine=ntsc|pal]
//        [period=US]
//
// machine: the simulated Atari's standard (default: the file's). period: its
// field time in microseconds of the Pico's timer (default: the standard's,
// 262 or 312 lines of 114 CPU cycles at 1,789,772.5 or 1,773,447.5 Hz;
// 16855 is an NTSC machine 1% slow). The Pico's 1 MHz timer is modelled
// (the beam's cycles x the cycle's time, whole microseconds, going round its
// 32 bits early in the run): core 1 stamps each VID_REG_FIELD write with it
// as the real one does, core 0 takes the machine's rate from the stamps
// (vid_stream_clock) and feeds the machine's fields from the file's sound, a
// line a sample, at that rate. What the Atari must get is vpos.h's position,
// worked out from the stamps (a slip's resync makes a field take twice: that
// field time is left out of the measure, and the measured step may not move
// by more than a scan line in 16 fields' worth in the whole run, 18 of
// 65,536, faults or not: without them it stays in its last bit); a file of the
// other standard also has its hues
// through vid_colortab: FILE.expect's pictures mapped here, by the rule and
// not by video.c's code (a hue line's byte, a luminance line's COLBK;
// nothing else).
//
// FRAMES (default 2000): the key goes down then, for 10 frames. A fault
// (missstart: the first VID_START lost; dropclock, dupclock: a VID_CLOCK
// write lost or counted twice, at the first after scan line LINE of frame
// FRAME, default 100:0) must be mended by the player within the frame after
// it. held: the key is also down from the
// start until frame 60, as when the menu's RETURN is still held: it mustn't
// stop the video.
//
// Checked: each line's block writes PRIOR and COLBK in the horizontal blank
// before its line; no cart read in the three bus cycles after a VID_CLOCK or
// VID_FIELD write (core 1's time for its work, as on a 400/800); no block
// runs past its line; no underruns; the stop only after the key, the menu
// only when every key is up, with the sound faded to 0 first. With
// FILE.expect beside the .A8V (tests/video/mkclip.py makes both): what the
// Atari gets is the file's, field by field and in order: each display line's
// 40 bytes where the display list (read from the cart as ANTIC reads it)
// points, PRIOR (mode 9 or 11) and COLBK for each line, every other field
// with each row's two lines the other way round, and the sound's level
// (AUDC1-4) for each line. Exit 0 if all of it holds.
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "video.h"
#include "vplayer.h"
#include "vpos.h"

static long frames, line = 200, cyc = 0;	// the beam: scan line 0-261 (PAL 0-311), cycle 0-113
static uint64_t ncyc;					// its cycles since the start
static double cyc_us;					// a cycle in the Pico's microseconds
static uint32_t timer_now(void) { return (uint32_t)(uint64_t)(4294960000.0 + ncyc * cyc_us); }	// TIMERAWL
static int mpal;						// the machine: 1 PAL
static long LN, FIRST;					// its lines a field, its picture's first line
static int fpal;						// the file's standard
static long errors, first_err = -1, last_err = -1;
static void err(const char *fmt, ...)
{
	if (first_err < 0)
		first_err = frames;
	last_err = frames;
	if (errors++ < 12) {
		va_list a;
		va_start(a, fmt);
		printf("frame %ld: ", frames);
		vprintf(fmt, a);
		printf("\n");
		va_end(a);
	}
}

// ---------------- what the file must give (FILE.expect) ----------------
// vpos.h: the file's records (their sound, the picture each shows) and the
// position. Machine field N takes the file's sound as a stream, a sample a
// line at the step its stamps give (field N's from the stamps of fields
// N - 20 and N - 4, 1.0 before), and shows the picture of the record its
// last line is in. Worked out a field at a time, in order, when the Atari
// gets to it (the stamps it needs are 4 fields old by then)
#define MAXF 8192
static vexp_t ex;
static bool expect;
static vpos_t vp;
static struct { uint8_t snd[VID_LINES]; uint32_t rec; } *xf;	// field N: its lines' samples, its picture's record
static uint32_t xn;								// fields worked out
static uint32_t stamp[MAXF];					// when each field started (the timer at its VID_REG_FIELD write)
static uint32_t fade_seq = UINT32_MAX;		// the fade's field, once core 0 makes it

static void exp_to(uint32_t seq)
{
	if (seq >= MAXF) { printf("over %d fields\n", MAXF); exit(2); }
	for (; xn <= seq; xn++) {
		if (xn == 0)
			vpos_start(&vp);
		if (xn == fade_seq) {		// (the fade: the picture stays, nothing of the file is played)
			xf[xn].rec = xf[xn - 1].rec;
			continue;
		}
		if (xn > VID_RING)
			vpos_stamp(&vp, stamp[xn - VID_RING], ex.rate, (uint32_t)LN);
		for (long k = 0; k < LN; k++) {
			uint32_t i = vpos_line(&vp, ex.total);
			xf[xn].rec = vexp_rec(&ex, i);
			xf[xn].snd[k] = vexp_snd(&ex, i);
		}
	}
}
static uint8_t map_pic[VID_PAYLOAD];
static const uint8_t *exp_pic(uint32_t seq)	// the picture field `seq` shows (a file of the other standard: its hues mapped)
{
	static uint32_t mapped = UINT32_MAX;
	exp_to(seq);
	const uint8_t *p = vexp_pic(&ex, xf[seq].rec);
	if (fpal == mpal)
		return p;
	if (mapped != xf[seq].rec) {
		mapped = xf[seq].rec;
		memcpy(map_pic, p, VID_PAYLOAD);
		for (int j = 0; j < VID_ROWS; j++)
			if (j & 1)
				for (int i = 0; i < VID_LINE_BYTES; i++)
					map_pic[j * VID_LINE_BYTES + i] = vid_colortab[fpal][p[j * VID_LINE_BYTES + i]];
			else
				map_pic[VID_SCREEN_BYTES + j] = vid_colortab[fpal][256 + p[VID_SCREEN_BYTES + j]];
	}
	return map_pic;
}
static int exp_snd(uint32_t seq, long k)		// its sound at line k
{
	exp_to(seq);
	return xf[seq].snd[k];
}

// ---------------- the cart's side ----------------
static uint8_t cart_ram[128 * 1024];
static uint8_t *vid_win[4];
static vid_field_t *vid_ring;
static uint8_t vid_sig[VID_BLOCK];
static uint32_t vid_seq, vid_ready, vid_underruns;
static uint8_t vid_stop_req, vid_quit_req, vid_mstd;

// core 1 (emulate_video)
static uint32_t seq1;
static vid_field_t *f1;
static const uint8_t *win, *lp, *lp_last;
static long starts;
static const char *fault = "";
static long fault_at = 100, fault_line = 0, fault_frame = -1, fault_frame_line;
static long since_write = 99;	// CPU bus cycles since the last clock or field write
static bool fault_now(const char *name)
{
	if (fault_frame >= 0 || strcmp(fault, name) || (strcmp(name, "missstart") && (frames < fault_at || line < fault_line)))
		return false;
	fault_frame = frames;
	fault_frame_line = line;
	return true;
}
static void core1_start(void)
{
	seq1 = vid_seq;
	f1 = &vid_ring[seq1 % VID_RING];
	win = f1->win;
	lp = vid_sig;
	lp_last = lp;
}
static void core1_write(uint8_t addr, uint8_t data)
{
	if (addr == VID_REG_CLOCK) {
		since_write = 0;
		if (fault_now("dropclock"))
			return;
		if (lp != lp_last)
			lp += VID_STRIDE;
		if (fault_now("dupclock") && lp != lp_last)
			lp += VID_STRIDE;
	} else if (addr == VID_REG_FIELD) {
		if (seq1 + 1 < vid_ready) {
			vid_seq = ++seq1;
			f1 = f1->next;
			win = f1->win;
		} else
			vid_underruns++;
		stamp[seq1 % MAXF] = f1->t = timer_now();
		lp = f1->code;
		lp_last = lp + (f1->lines - 1) * VID_STRIDE;
		since_write = 0;
	} else if (addr == VID_REG_START) {
		if (fault_now("missstart"))
			return;
		vid_mstd = 1 + (data > 140);
		if (seq1 < vid_ready) {
			win = f1->win;
			lp = f1->code;
			lp_last = lp + (f1->lines - 1) * VID_STRIDE;
			starts++;
		}
	} else if (addr == VID_REG_STOP)
		vid_stop_req = 1;
	else if (addr == VID_REG_QUIT)
		vid_quit_req = 1;
}

// core 0 (video_open + video_run), as steps: it returns where the real one
// would __wfe()
static FILE *fp;
static vid_stream_t *vs;
static uint32_t pic_seq;
static int pair0, stopping;
static vid_jumps_t jumps;
static uint8_t last_sample;
static uint8_t map_colbk[VID_ROWS];
static int waiting_pic;		// a new picture decoded, waiting for its windows
static uint8_t wait_audio[VID_LINES];
static int rd(void *c, void *b, uint32_t n) { return (int)fread(b, 1, n, (FILE *)c); }
static int sk(void *c, uint32_t o) { return fseek((FILE *)c, o, SEEK_SET); }

static void core0_open(const char *path)
{
	fp = fopen(path, "rb");
	if (!fp) { perror(path); exit(2); }
	for (int w = 0; w < 4; w++)
		vid_win[w] = &cart_ram[w * VID_WIN_SIZE];
	vid_ring = (vid_field_t *)&cart_ram[4 * VID_WIN_SIZE];
	size_t at = (4 * VID_WIN_SIZE + VID_RING * sizeof(vid_field_t) + 3) & ~3u;
	vs = (vid_stream_t *)&cart_ram[at];
	memset(vs, 0, sizeof(*vs));
	vs->read = rd; vs->seek = sk; vs->ctx = fp;
	uint8_t audio[VID_LINES];
	int r = vid_stream_open(vs);
	if (r == 0) r = vid_stream_next(vs, audio, 1);
	if (r != 1 || vid_stream_open(vs)) { printf("open: %d\n", r); exit(2); }
	for (int w = 0; w < 4; w++) {
		memset(vid_win[w], 0, VID_WIN_SIZE);
		memcpy(vid_win[w] + (VP_BASE - 0xA000), vplayer_bin, VP_LEN);
	}
	jumps = (vid_jumps_t){ .clock_stub = VP_CLOCK_STUB, .frame_end = VP_FRAME_END, .frame_top = VP_FRAME_TOP, .quit = VP_QUIT };
	for (int i = 0; i < VID_RING; i++) vid_ring[i].next = &vid_ring[(i + 1) % VID_RING];
	vid_ring[0].win = vid_win[0];
	vid_sig_block(vid_sig, VP_RESYNC);
	vid_seq = 0; vid_ready = 0; pic_seq = 0; pair0 = 0;
}

static bool patched;
static uint32_t step_lo = UINT32_MAX, step_hi;
static void core0_step(int budget)
{
	uint8_t audio[VID_LINES];
	while (budget-- > 0 && !vid_quit_req) {
		if (!vid_mstd)
			return;
		int pal = vid_mstd - 1, lines = pal ? VID_LINES_PAL : VID_LINES_NTSC;
		const uint8_t *map = vs->hdr.pal != pal ? vid_colortab[vs->hdr.pal] : NULL;
		const uint8_t *colbk = map ? map_colbk : vs->payload + VID_SCREEN_BYTES;
		if (!patched) {
			patched = true;
			for (int w = 0; w < 4 && pal; w++)
				vid_win[w][VP_JVB - 0xA000] = VP_DLIST_PAL & 0xFF;
		}
		if (stopping == 0 && vid_stop_req)
			stopping = 1;
		bool swap = vid_ready & 1;
		if (vid_ready >= vid_seq + VID_RING || stopping == 2)
			return;
		vid_field_t *f = &vid_ring[vid_ready % VID_RING];
		if (stopping == 1 && !waiting_pic) {
			vid_fade_audio(audio, last_sample, lines);
			vid_build_field(f, pal, colbk, audio, swap, &jumps, VP_QUIT);
			f->win = vid_win[pair0 * 2 + swap];
			fade_seq = vid_ready;
			stopping = 2;
		} else {
			int r;
			if (waiting_pic) {
				r = 1;
				memcpy(audio, wait_audio, VID_LINES);
			} else {
				if (vid_ready > VID_RING)		// (field vid_ready - VID_RING was here: when it started)
					vid_stream_clock(vs, f->t, lines);
				if (vs->tn >= VID_AVG) {		// the measured step, all the run: a slip's long field mustn't move it
					if (vs->step < step_lo) step_lo = vs->step;
					if (vs->step > step_hi) step_hi = vs->step;
				}
				r = vid_stream_next(vs, audio, lines);
			}
			if (r < 0) { err("stream error %d", r); stopping = 1; continue; }
			if (r == 1) {
				if (vid_seq < pic_seq) {		// the real one: __wfe() until core 1 gets there
					waiting_pic = 1;
					memcpy(wait_audio, audio, VID_LINES);
					return;
				}
				waiting_pic = 0;
				pair0 ^= 1;
				vid_fill_screen(vid_win[pair0 * 2], vs->payload, false, map);
				vid_fill_screen(vid_win[pair0 * 2 + 1], vs->payload, true, map);
				if (map)
					vid_map_colbk(map_colbk, vs->payload + VID_SCREEN_BYTES, map);
				pic_seq = vid_ready;
			}
			vid_build_field(f, pal, colbk, audio, swap, &jumps, VP_FRAME_END);
			f->win = vid_win[pair0 * 2 + swap];
			last_sample = audio[lines - 1];
		}
		__sync_synchronize();
		vid_ready++;
	}
}

// ---------------- the Atari's side ----------------
static uint8_t ram[0x10000];
static int consol = 7, skstat = 0xFF, trig0 = 1, trig1 = 1;	// (trig1: port 2's fire)
static uint8_t dmactl;
static uint16_t dlist;
static long prior_writes, late_wsync;
static long line_addr[VID_LINES_PAL];	// each scan line's screen address (ANTIC), -1 none
static bool dl_ok;

static uint8_t cart_byte(uint16_t a) { return win[a - 0xA000]; }

// ANTIC: the display list from the cart, at line 8 of each frame: 3 x 8
// blank lines, then 192 lines of mode F (with LMS), then JVB
static void antic_frame(void)
{
	dl_ok = false;
	for (int l = 0; l < LN; l++)
		line_addr[l] = -1;
	if (!expect || !starts || dmactl != 0x22 || vid_quit_req)	// (before the first start: the window is the empty one)
		return;
	if (dlist < 0xA000 || dlist >= 0xC000) { err("display list at $%04X, not the cart's", dlist); return; }
	uint16_t pc = dlist, ctr = 0, top = dlist;
	long l = 8;
	for (int n = 0; n < 300; n++) {
		uint8_t ins = cart_byte(pc++);
		if ((ins & 0x0F) == 0) {
			l += ((ins >> 4) & 7) + 1;
		} else if ((ins & 0x0F) == 0x01) {
			if (ins != 0x41) { err("display list: $%02X", ins); return; }
			if ((cart_byte(pc) | cart_byte(pc + 1) << 8) != top)		// the JVB: the list's own start
				err("display list: JVB to $%04X, the list starts at $%04X", cart_byte(pc) | cart_byte(pc + 1) << 8, top);
			break;
		} else if ((ins & 0x0F) == 0x0F) {
			if (ins & 0x40) { ctr = cart_byte(pc) | cart_byte(pc + 1) << 8; pc += 2; }
			if (l < LN)
				line_addr[l] = ctr;
			l++;
			ctr = (ctr & 0xF000) | ((ctr + VID_LINE_BYTES) & 0x0FFF);	// (4K counter)
		} else { err("display list: $%02X", ins); return; }
	}
	for (l = 0; l < LN; l++)
		if ((line_addr[l] >= 0) != (l >= FIRST && l < FIRST + VID_ROWS)) {
			err("display list: scan line %ld %s", l, line_addr[l] >= 0 ? "shown" : "not shown");
			return;
		}
	dl_ok = true;
}

// ANTIC's DMA for a display line: its 40 bytes must be the field's
static void antic_line(long l)
{
	if (!dl_ok || line_addr[l] < 0)
		return;
	const uint8_t *e = exp_pic(seq1);
	int j = (int)(l - FIRST), src = j ^ (int)(seq1 & 1);
	for (int i = 0; i < VID_LINE_BYTES; i++) {
		long a = (line_addr[l] & 0xF000) | ((line_addr[l] + i) & 0x0FFF);
		if (a < 0xA000 || a >= 0xC000 || cart_byte((uint16_t)a) != e[src * VID_LINE_BYTES + i]) {
			err("field %u, scan line %ld: byte %d at $%04lX isn't the picture's line %d", seq1, l, i, a, src);
			return;
		}
	}
}

static void next_cycle(void)
{
	ncyc++;
	if (++cyc == 114) {
		cyc = 0;
		if (++line == LN) { line = 0; frames++; }
		if (line == 8)
			antic_frame();
		antic_line(line);
	}
}
static bool dma(long l, long c)
{
	if (l >= FIRST && l < FIRST + VID_ROWS) {
		if (c == 1) return true;					// display list
		if (c >= 26 && c < 106 && !(c & 1)) return true;	// 40 playfield bytes
	}
	if (c >= 25 && c <= 57 && ((c - 25) & 3) == 0) return true;	// refresh
	return false;
}
static void tick(void)		// one CPU cycle
{
	for (;;) {
		bool d = dma(line, cyc);
		next_cycle();
		if (!d) break;
	}
}
static void wsync(void)		// the CPU waits for cycle 105 of this line (of the next, if past it)
{
	if (cyc >= 105) {
		late_wsync++;
		err("a block ran past its line (WSYNC at line %ld cycle %ld)", line, cyc);
		do next_cycle(); while (cyc != 0);
	}
	while (cyc != 105)
		next_cycle();
}

// the block the 6502 runs: which line's, and its writes
static uint16_t op_pc;		// the instruction's address
static uint8_t audc[4];
static int fade_level = 99;
static bool fade_done;
static long block_of(void) { return lp >= f1->code && lp <= lp_last ? (lp - f1->code) / VID_STRIDE : -1; }
static void block_write(uint16_t a, uint8_t v)
{
	long k = block_of();
	if (k < 0) { err("a write to $%04X from $D5xx outside a field's blocks", a); return; }
	if (a == 0xD01B || a == 0xD01A) {
		// the line it lands before: horizontal blank is cycles 105-113 and 0-~20
		long l = cyc >= 100 ? (line + 1) % LN : line;
		const char *reg = a == 0xD01B ? "PRIOR" : "COLBK";
		if (!(cyc >= 100 || cyc <= 20))
			err("%s written mid-line %ld at cycle %ld", reg, line, cyc);
		if (k != l)
			err("block %ld's %s lands before line %ld (cycle %ld)", k, reg, l, cyc);
		if (a == 0xD01B)
			prior_writes++;
		if (!expect)
			return;
		int j = (int)(k - FIRST), src = j ^ (int)(seq1 & 1);
		bool shown = j >= 0 && j < VID_ROWS;
		uint8_t want = a == 0xD01B ? (shown && (src & 1) ? 0xC1 : 0x41)		// GTIA mode 11 or 9
			: shown ? exp_pic(seq1)[VID_SCREEN_BYTES + src] : 0;
		if (v != want)
			err("field %u, line %ld: %s $%02X, the picture's line %d wants $%02X", seq1, k, reg, v, src, want);
		return;
	}
	int voice = a == 0xD201 ? 0 : a == 0xD203 ? 1 : a == 0xD205 ? 2 : a == 0xD207 ? 3 : -1;
	if (voice < 0) { err("a block writes $%04X", a); return; }
	audc[voice] = v;
	if (voice != 3 || !expect)
		return;
	int level = 0;
	for (int i = 0; i < 4; i++) {
		if ((audc[i] & 0xF0) != 0x10)
			err("field %u, line %ld: AUDC%d $%02X isn't volume only", seq1, k, i + 1, audc[i]);
		level += audc[i] & 15;
	}
	if (seq1 == fade_seq) {			// the fade: down to 0 by its last line
		if (level > fade_level)
			err("the fade's level goes up at line %ld", k);
		fade_level = level;
		if (k == LN - 1)
			fade_done = level == 0;
	} else {
		int s = exp_snd(seq1, k);
		int want = (int)floor(s * 60.0 / 255.0 + 0.5);
		if (level != want)
			err("field %u, line %ld: sound level %d, the file's sample %d wants %d", seq1, k, level, s, want);
	}
}

static uint8_t rd8(uint16_t a)
{
	tick();
	bool cart = (a >= 0xA000 && a < 0xC000) || (a & 0xFF00) == 0xD500;
	if (cart && since_write < 3)
		err("cart read $%04X %ld bus cycles after a clock/field write", a, since_write);
	since_write++;
	if (a >= 0xA000 && a < 0xC000) return cart_byte(a);
	if ((a & 0xFF00) == 0xD500) return vid_quit_req ? (a == 0xD500 ? 0x11 : 0) : lp[a & (VID_BLOCK - 1)];	// (after quit: the menu's engine)
	if (a == 0xD40B) return (uint8_t)(line >> 1);
	if (a == 0xD014) return mpal ? 0x01 : 0x0F;		// GTIA's PAL register
	if (a == 0xD20F) return (uint8_t)skstat;
	if (a == 0xD01F) return (uint8_t)consol;
	if (a == 0xD010) return (uint8_t)trig0;
	if (a == 0xD011) return (uint8_t)trig1;
	return ram[a];
}
static void wr8(uint16_t a, uint8_t v)
{
	tick();
	since_write++;
	if ((a & 0xFF00) == 0xD500) { core1_write(a & 0xFF, v); return; }
	if (a == 0xD40A) { wsync(); return; }
	if (op_pc >= 0xD500 && op_pc < 0xD500 + VID_STRIDE) { block_write(a, v); return; }
	if (a == 0xD400) dmactl = v;
	if (a == 0xD402) dlist = (dlist & 0xFF00) | v;
	if (a == 0xD403) dlist = (dlist & 0x00FF) | v << 8;
	if (a < 0xC000) ram[a] = v;
}

// ---------------- a small 6502 (the opcodes the player uses) ----------------
static uint16_t pc;
static uint8_t A, X, Y, SP = 0xFF, P_N, P_Z, P_C;
static void nz(uint8_t v) { P_Z = v == 0; P_N = v >> 7; }
static uint16_t abs16(void) { uint16_t l = rd8(pc++); return l | rd8(pc++) << 8; }
static void branch(bool t) { int8_t o = (int8_t)rd8(pc++); if (t) { tick(); pc += o; } }
static int step(void)
{
	op_pc = pc;
	if (!((pc >= VP_START && pc < VP_BASE + VP_LEN) || (pc >= 0xD500 && pc < 0xD500 + VID_STRIDE) || (pc >= 0x0600 && pc < 0x0623))) {
		err("line %ld: PC $%04X out of the player", line, pc);
		return -1;
	}
	uint8_t op = rd8(pc++), v;
	uint16_t a;
	switch (op) {
	case 0x78: tick(); break;								// SEI
	case 0x20: {											// JSR
		uint16_t lo = rd8(pc++);
		tick();
		wr8(0x100 + SP--, pc >> 8);
		wr8(0x100 + SP--, pc & 0xFF);
		pc = lo | rd8(pc) << 8;
		break;
	}
	case 0x60:												// RTS
		tick();
		a = rd8(0x100 + ++SP);
		a |= rd8(0x100 + ++SP) << 8;
		tick();
		pc = a + 1;
		break;
	case 0xA6: X = rd8(rd8(pc++)); nz(X); break;			// LDX zp
	case 0x86: wr8(rd8(pc++), X); break;					// STX zp
	case 0x84: wr8(rd8(pc++), Y); break;					// STY zp
	case 0xEC: v = rd8(abs16()); P_C = X >= v; nz(X - v); break;	// CPX abs
	case 0xE8: tick(); X++; nz(X); break;					// INX
	case 0x8A: tick(); A = X; nz(A); break;					// TXA
	case 0xA9: A = rd8(pc++); nz(A); break;
	case 0xA2: X = rd8(pc++); nz(X); break;
	case 0xA0: Y = rd8(pc++); nz(Y); break;
	case 0xAD: A = rd8(abs16()); nz(A); break;
	case 0xA5: A = rd8(rd8(pc++)); nz(A); break;
	case 0xBD: a = abs16(); A = rd8(a + X); nz(A); break;
	case 0x8D: wr8(abs16(), A); break;
	case 0x8E: wr8(abs16(), X); break;
	case 0x8C: wr8(abs16(), Y); break;
	case 0x85: wr8(rd8(pc++), A); break;
	case 0x9D: a = abs16(); tick(); wr8(a + X, A); break;
	case 0x29: A &= rd8(pc++); nz(A); break;
	case 0x2D: A &= rd8(abs16()); nz(A); break;				// AND abs
	case 0xC9: v = rd8(pc++); P_C = A >= v; nz(A - v); break;
	case 0xC5: v = rd8(rd8(pc++)); P_C = A >= v; nz(A - v); break;
	case 0xF0: branch(P_Z); break;
	case 0xD0: branch(!P_Z); break;
	case 0xB0: branch(P_C); break;
	case 0x10: branch(!P_N); break;
	case 0xCA: tick(); X--; nz(X); break;
	case 0x4C: pc = abs16(); if (pc == 0xE477) return 1; break;	// COLDSV: back to the menu
	default: err("opcode $%02X at $%04X", op, op_pc); return -1;
	}
	return 0;
}

// ---------------- the run ----------------
static const char *key = "option";
static bool keys_down(void) { return consol != 7 || (skstat & 0x0C) != 0x0C || trig0 == 0 || trig1 == 0; }
static void set_keys(bool down)
{
	consol = 7; skstat = 0xFF; trig0 = trig1 = 1;
	if (!down) return;
	if (!strcmp(key, "option")) consol = 3;
	else if (!strcmp(key, "select")) consol = 5;
	else if (!strcmp(key, "start")) consol = 6;
	else if (!strcmp(key, "key")) skstat = 0xFB;		// SKSTAT bit 2: a key
	else if (!strcmp(key, "shift")) skstat = 0xF7;		// bit 3: SHIFT
	else if (!strcmp(key, "fire")) trig0 = 0;
	else if (!strcmp(key, "fire2")) trig1 = 0;			// port 2's
	else { printf("key=%s?\n", key); exit(2); }
}

static void slurp_expect(const char *a8v)
{
	char path[1024];
	snprintf(path, sizeof path, "%.*s.expect", (int)(strlen(a8v) > 4 ? strlen(a8v) - 4 : 0), a8v);
	FILE *f = fopen(path, "rb");
	if (!f)
		return;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(n);
	if (n <= 0 || fread(b, 1, n, f) != (size_t)n || vexp_load(&ex, b, n)) { printf("%s: not an expect file\n", path); exit(2); }
	fclose(f);
	xf = calloc(MAXF, sizeof *xf);
	expect = true;
}

int main(int argc, char **argv)
{
	const char *file = argc > 1 ? argv[1] : "SAMPLE.A8V";
	long key_at = argc > 2 ? atol(argv[2]) : 2000;
	bool held = false;
	const char *machine = "";
	double period = 0;
	for (int i = 3; i < argc; i++) {
		if (!strncmp(argv[i], "fault=", 6)) {
			static char f[32];
			snprintf(f, sizeof f, "%s", argv[i] + 6);
			char *at = strchr(f, '@');
			if (at) { *at = 0; fault_at = atol(at + 1); char *c = strchr(at + 1, ':'); if (c) fault_line = atol(c + 1); }
			fault = f;
		} else if (!strncmp(argv[i], "key=", 4))
			key = argv[i] + 4;
		else if (!strcmp(argv[i], "held"))
			held = true;
		else if (!strncmp(argv[i], "machine=", 8))
			machine = argv[i] + 8;
		else if (!strncmp(argv[i], "period=", 7))
			period = atof(argv[i] + 7);
		else { printf("%s?\n", argv[i]); return 2; }
	}
	set_keys(false);
	{
		uint8_t h[8];
		FILE *hf = fopen(file, "rb");
		if (!hf || fread(h, 1, 8, hf) != 8) { printf("%s: no header\n", file); return 2; }
		fclose(hf);
		fpal = h[5] == 1;
	}
	mpal = *machine ? !strcmp(machine, "pal") : fpal;
	LN = mpal ? VID_LINES_PAL : VID_LINES_NTSC;
	FIRST = mpal ? VID_FIRST_PAL : VID_FIRST_NTSC;
	cyc_us = period ? period / (LN * 114) : 2e6 / (mpal ? 3546895 : 3579545);	// (twice the CPU clocks, Hz)
	slurp_expect(file);
	core0_open(file);
	core0_step(10);
	core1_start();
	pc = VP_START;
	long stop_frame = -1, quit_frame = -1, release = key_at + 10;
	int r;
	while ((r = step()) == 0) {
		static long last_line = -1;
		if (line != last_line) {			// core 0 gets time every scan line
			last_line = line;
			core0_step(1);
		}
		set_keys((frames >= key_at && frames < release) || (held && frames < 60));
		if (vid_stop_req && stop_frame < 0) {
			stop_frame = frames;
			if (frames < key_at)
				err("stopped before the key");
		}
		if (vid_quit_req && quit_frame < 0) {
			quit_frame = frames;
			if (keys_down())
				err("back to the menu with a key down");
		}
		if (frames > release + 200) { err("didn't go back to the menu"); r = -1; break; }
	}
	if (r == 1 && keys_down())
		err("the OS's cold start with a key down");
	bool fault_ok = !*fault || (fault_frame >= 0 && (errors == 0 || (first_err >= fault_frame && last_err <= fault_frame + 1)));
	long errs_outside = *fault ? (fault_ok ? 0 : errors) : errors;
	bool ok = r == 1 && fault_ok && errs_outside == 0 && vid_underruns == 0 && stop_frame >= key_at
		&& (long)vid_seq >= key_at - 3 && (!expect || fade_done);
	// what the cart made of the machine: the step at the end against the file's rate x the machine's line time
	double ratio = vs->hdr.rate * cyc_us * 114 * 65536 / 1e9;
	// (a clock counted twice ends its field a line early: a real field time, a line in 16 fields off: 16 of 65,536)
	if (vid_seq > 2 * VID_AVG && (fabs(vs->step - ratio) >= 1 || step_hi - step_lo > ratio / (VID_AVG * LN) + 2)) {
		errors++; ok = false;
		printf("the step %u (%u to %u in the run), the machine's ratio is %.2f\n", vs->step, step_lo, step_hi, ratio);
	}
	printf("%s on a %s machine (a field %.1f us): %s, %u fields played (%ld frames)%s, the step %u to %u/65536 (the machine's ratio %.2f); VID_START %ld time%s, underruns %u, PRIOR writes %ld, late WSYNC %ld, errors %ld",
		file, mpal ? "PAL" : "NTSC", cyc_us * 114 * LN, r == 1 ? "back to the menu" : "STOPPED", vid_seq, frames, expect ? ", checked against the file" : "", step_lo, step_hi, ratio,
		starts, starts == 1 ? "" : "s", vid_underruns, prior_writes, late_wsync, errors);
	if (*fault)
		printf(" (%s at frame %ld line %ld%s)", fault, fault_frame, fault_frame_line, fault_frame < 0 ? ": never happened" : !fault_ok ? ", not mended within a frame" : errors ? ", mended" : "");
	if (expect && !fade_done)
		printf(" (the fade didn't end at 0)");
	printf("\n%s\n", ok ? "PASS" : "FAIL");
	return ok ? 0 : 1;
}
