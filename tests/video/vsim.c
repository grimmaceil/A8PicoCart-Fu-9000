// Video player simulation: the real 6502 player (vplayer.h) on a small 6502
// with scan-line timing (WSYNC, mode F DMA), core 1's engine logic (copied
// from cart_engines.h emulate_video), core 0's loop (copied from
// atari_cart.c video_run) with the real video.c, playing an .A8V.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "video.h"
#include "vplayer.h"

// ---------------- the cart's side ----------------
static uint8_t cart_ram[128 * 1024];
static uint8_t *vid_win[4];
static vid_field_t *vid_ring;
static uint8_t vid_sig[VID_BLOCK];
static uint32_t vid_seq, vid_ready, vid_underruns, vid_swap_req = 0;
static uint8_t vid_stop_req, vid_quit_req;

// core 1 (emulate_video)
static uint32_t seq1;
static const vid_field_t *f1;
static const uint8_t *win, *lp, *lp_last;
static long starts, frames;
static const char *fault = "";
static int fault_done;
static long since_write = 99;	// CPU bus cycles since the last clock or field write
static void core1_start(void)
{
	seq1 = vid_seq;
	f1 = &vid_ring[seq1 % VID_RING];
	win = f1->win;
	lp = vid_sig;
}
static void core1_write(uint8_t addr)
{
	if (addr == VID_REG_CLOCK) {
		since_write = 0;
		if (!fault_done && frames >= 500 && !strcmp(fault, "dropclock")) { fault_done = 1; return; }
		if (lp != lp_last) lp += VID_STRIDE;
		if (!fault_done && frames >= 500 && !strcmp(fault, "dupclock")) { fault_done = 1; if (lp != lp_last) lp += VID_STRIDE; }
	}
	else if (addr == VID_REG_FIELD) {
		if (seq1 + 1 < vid_ready) { vid_seq = ++seq1; f1 = f1->next; win = f1->win; }
		else vid_underruns++;
		lp = f1->code; lp_last = lp + (VID_LINES - 1) * VID_STRIDE;
		since_write = 0;
	}
	else if (addr == VID_REG_START) { if (!fault_done && !strcmp(fault, "missstart")) { fault_done = 1; return; } lp = f1->code; lp_last = lp + (VID_LINES - 1) * VID_STRIDE; starts++; }
	else if (addr == VID_REG_STOP) vid_stop_req = 1;
	else if (addr == VID_REG_QUIT) vid_quit_req = 1;
}

// core 0 (video_open + video_run), as steps: returns where the real one would __wfe()
static FILE *fp;
static vid_stream_t *vs;
static uint32_t pic_seq;
static int pair0, stopping;
static vid_jumps_t jumps;
static bool alternate = true;
static uint8_t last_sample;
static uint32_t swaps_seen;
static int waiting_pic;		// a new picture decoded, waiting for its windows
static uint8_t wait_audio[VID_LINES];
static bool wait_swap;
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
	if (r == 0) r = vid_stream_next(vs, audio);
	if (r != 1) { printf("open: %d\n", r); exit(2); }
	for (int w = 0; w < 4; w++) {
		memset(vid_win[w], 0, VID_WIN_SIZE);
		memcpy(vid_win[w] + (VP_BASE - 0xA000), vplayer_bin, VP_LEN);
	}
	vid_fill_screen(vid_win[0], vs->payload, false);
	vid_fill_screen(vid_win[1], vs->payload, true);
	jumps = (vid_jumps_t){ .clock_stub = VP_CLOCK_STUB, .frame_end = VP_FRAME_END, .frame_top = VP_FRAME_TOP, .quit = VP_QUIT };
	for (int i = 0; i < VID_RING; i++) vid_ring[i].next = &vid_ring[(i + 1) % VID_RING];
	vid_build_field(&vid_ring[0], vs->payload + VID_SCREEN_BYTES, audio, false, &jumps, VP_FRAME_END);
	vid_ring[0].win = vid_win[0];
	last_sample = audio[VID_LINES - 1];
	vid_sig_block(vid_sig, VP_RESYNC);
	vid_seq = 0; vid_ready = 1; pic_seq = 0; pair0 = 0;
}

static void core0_step(int budget)
{
	uint8_t audio[VID_LINES];
	while (budget-- > 0 && !vid_quit_req) {
		if (stopping == 0 && vid_stop_req)
			stopping = 1;
		bool swap = vid_ready & 1;
		if (vid_ready >= vid_seq + VID_RING || stopping == 2)
			return;
		vid_field_t *f = &vid_ring[vid_ready % VID_RING];
		if (stopping == 1 && !waiting_pic) {
			vid_fade_audio(audio, last_sample);
			vid_build_field(f, vs->payload + VID_SCREEN_BYTES, audio, swap, &jumps, VP_QUIT);
			f->win = vid_win[pair0 * 2 + swap];
			stopping = 2;
		} else {
			int r;
			if (waiting_pic) {
				r = 1;
				memcpy(audio, wait_audio, VID_LINES);
			} else
				r = vid_stream_next(vs, audio);
			if (r < 0) { printf("stream error %d\n", r); stopping = 1; continue; }
			if (r == 1) {
				if (vid_seq < pic_seq) {		// the real one: __wfe() until core 1 gets there
					waiting_pic = 1;
					memcpy(wait_audio, audio, VID_LINES);
					return;
				}
				waiting_pic = 0;
				pair0 ^= 1;
				vid_fill_screen(vid_win[pair0 * 2], vs->payload, false);
				vid_fill_screen(vid_win[pair0 * 2 + 1], vs->payload, true);
				pic_seq = vid_ready;
			}
			vid_build_field(f, vs->payload + VID_SCREEN_BYTES, audio, swap, &jumps, VP_FRAME_END);
			f->win = vid_win[pair0 * 2 + swap];
			last_sample = audio[VID_LINES - 1];
		}
		vid_ready++;
	}
}

// ---------------- the Atari's side ----------------
static uint8_t ram[0x10000];
static long line = 200, cyc = 0;	// beam: scan line 0-261, cycle 0-113
static int consol = 7, skstat_key = 0, trig0 = 1;
static long errors;
static uint8_t prior_reg, colbk_reg;
static long prior_writes, late_wsync;

static bool display_line(long l) { return l >= VID_FIRST_LINE && l < VID_FIRST_LINE + VID_ROWS; }
static bool dma(long l, long c)
{
	if (display_line(l)) {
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
		if (++cyc == 114) { cyc = 0; if (++line == 262) { line = 0; frames++; } }
		if (!d) break;
	}
}
static void wsync(void)		// the CPU waits for cycle 105 of this line (of the next, if past it)
{
	if (cyc >= 105) {
		late_wsync++;
		do { if (++cyc == 114) { cyc = 0; if (++line == 262) { line = 0; frames++; } } } while (cyc != 0);
	}
	while (cyc != 105)
		if (++cyc == 114) { cyc = 0; if (++line == 262) { line = 0; frames++; } }
}
static uint8_t rd8(uint16_t a)
{
	tick();
	bool cart = (a >= 0xA000 && a < 0xC000) || (a & 0xFF00) == 0xD500;
	if (cart && since_write < 3) { if (errors++ < 10) printf("frame %ld: cart read $%04X %ld bus cycles after a clock/field write\n", frames, a, since_write); }
	since_write++;
	if (a >= 0xA000 && a < 0xC000) return win[a - 0xA000];
	if ((a & 0xFF00) == 0xD500) return vid_quit_req ? (a == 0xD500 ? 0x11 : 0) : lp[a & (VID_BLOCK - 1)];	// (after quit: the menu's engine)
	if (a == 0xD40B) return (uint8_t)(line >> 1);
	if (a == 0xD20F) return skstat_key ? 0xFB : 0xFF;
	if (a == 0xD01F) return (uint8_t)consol;
	if (a == 0xD010) return (uint8_t)trig0;
	return ram[a];
}
static void wr8(uint16_t a, uint8_t v)
{
	tick();
	since_write++;
	if ((a & 0xFF00) == 0xD500) { core1_write(a & 0xFF); return; }
	if (a == 0xD40A) { wsync(); return; }
	if (a == 0xD01B || a == 0xD01A) {
		// the line this lands before: horizontal blank is cycles 105-113 and 0-~20
		long l = cyc >= 100 ? (line + 1) % 262 : line;
		if (!(cyc >= 100 || cyc <= 20)) { if (errors++ < 10) printf("frame %ld: %s written mid-line %ld at cycle %ld\n", frames, a == 0xD01B ? "PRIOR" : "COLBK", line, cyc); }
		// which block wrote it: where core 1's block pointer is
		long blk = (lp - f1->code) / VID_STRIDE;
		if (blk != l && v != 0) { if (errors++ < 10 || frames > 498) printf("frame %ld: block %ld's %s lands before line %ld (cycle %ld)\n", frames, blk, a == 0xD01B ? "PRIOR" : "COLBK", l, cyc); }
		if (a == 0xD01B) { prior_reg = v; prior_writes++; } else colbk_reg = v;
		return;
	}
	if (a < 0xC000) ram[a] = v;
}

// ---------------- a small 6502 (the opcodes the player uses) ----------------
static uint16_t pc;
static uint8_t A, X, Y, P_N, P_Z, P_C;
static void nz(uint8_t v) { P_Z = v == 0; P_N = v >> 7; }
static uint16_t abs16(void) { uint16_t l = rd8(pc++); return l | rd8(pc++) << 8; }
static void branch(bool t) { int8_t o = (int8_t)rd8(pc++); if (t) { tick(); pc += o; } }
static int step(void)
{
	uint16_t at = pc;
	if (!((pc >= 0xBEDA && pc < 0xBFF5) || (pc >= 0xD500 && pc < 0xD524) || (pc >= 0x0600 && pc < 0x0627))) {
		printf("frame %ld line %ld: PC $%04X out of the player\n", frames, line, pc);
		return -1;
	}
	uint8_t op = rd8(pc++), v;
	uint16_t a;
	switch (op) {
	case 0x78: case 0xD8: tick(); break;					// SEI, CLD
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
	case 0xC9: v = rd8(pc++); P_C = A >= v; nz(A - v); break;
	case 0xC5: v = rd8(rd8(pc++)); P_C = A >= v; nz(A - v); break;
	case 0xF0: branch(P_Z); break;
	case 0xD0: branch(!P_Z); break;
	case 0xB0: branch(P_C); break;
	case 0x10: branch(!P_N); break;
	case 0xCA: tick(); X--; nz(X); break;
	case 0x4C: pc = abs16(); if (pc == 0xE477) return 1; break;	// COLDSV: back to the menu
	default: printf("frame %ld: opcode $%02X at $%04X\n", frames, op, at); return -1;
	}
	return 0;
}

int main(int argc, char **argv)
{
	if (argc > 3) fault = argv[3];
	core0_open(argc > 1 ? argv[1] : "SAMPLE.A8V");
	core0_step(10);
	core1_start();
	pc = VP_START;
	long last_line = -1, seen_seq = 0, pics = 0, run_frames = argc > 2 ? atol(argv[2]) : 2000;
	int r = 0;
	while ((r = step()) == 0) {
		if (line != last_line) {			// core 0 gets time every scan line
			last_line = line;
			core0_step(1);
			if (vid_seq != (uint32_t)seen_seq) {
				seen_seq = vid_seq;
				pics++;
			}
		}
		// keys: OPTION pressed at frame 300 for 10 frames, a key at frame run_frames
		consol = (frames >= run_frames && frames < run_frames + 5) ? 3 : 7;	// OPTION stops it
		skstat_key = 0;
		if (frames > run_frames + 200) { printf("didn't quit\n"); r = -1; break; }
	}
	printf("fault '%s' done %d; VID_START written %ld times\n", fault, fault_done, starts);
	printf("%s after %ld frames: fields played %u, pictures %ld, underruns %u, swaps %u, PRIOR writes %ld, late WSYNC %ld, errors %ld\n",
		r == 1 ? "quit to the menu" : "STOPPED", frames, vid_seq, pics, vid_underruns, vid_swap_req, prior_writes, late_wsync, errors);
	return r == 1 && !errors ? 0 : 1;
}
