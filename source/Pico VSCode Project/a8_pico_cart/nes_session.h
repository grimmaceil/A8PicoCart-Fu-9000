/**
 * A NES session's field loop: the emulator (nes/nes_port.cpp) drives, a NES frame a field, on the video
 * player's transport (video.h: the windows, the ring, core 1's emulate_video; the 6502's nplayer: vplayer with the
 * inputs written and no key stop). The bodies of its three hooks (nes_video.h: nes_line, nes_sound, nes_frame),
 * static inline over the vid_* state, in one copy for atari_cart.c (the cart's core 0) and tests/video/vsim.c
 * (source=nes: the simulated Atari). The includer has vid_win, vid_ring, vid_seq, vid_ready, vid_stop_req,
 * vid_quit_req, vid_mstd, vid_pic_seq, vid_cur and vid_in as atari_cart.c has them, vt (the video trace,
 * atari_cart.h's vtrace_t: vt_irq's ring; vsim: its model of it), and __wfe(), __dmb(), timer_hw->timerawl and
 * xip_ctrl_hw's ctr_acc, ctr_hit (vsim: a scan line of the Atari, nothing, its modelled timer, zeros).
 *
 * The picture, HIP: a drawn frame's lines go, as nes_blend and nes_pack make them (a group of six NES lines five
 * rows, its fifth and sixth blended into one: the fifth waits in ns_keep), into the pair of windows core 1 isn't
 * showing (A, GTIA 9's 80 luminances, into the pair's first; B, GTIA 10's codes, into its second; rows 0-101 at
 * $A000, 102-191 at $B000), and the fields from the one its nes_frame makes show them (vid_cur): field n window
 * cur * 2 + (n & 1) with PRIOR VID_PRIOR_LUM (even n) or VID_PRIOR_HIP10 (odd) on the picture's lines, so a
 * picture's two fields are its A and B (nplayer set GTIA 10's eight registers to 2c once, and COLBK 0: the
 * records' COLBKs, ns_colbk's 0, aren't read; v0.0.13: PRIOR once a field, record VID_FIRST's +0 after step 0,
 * so the field's blank lines show under it too: $81 on odd n, where the records say $41, unread). Core 1 plays
 * a field again when this one is late (an underrun: the same record block and window, cart_engines.h): that
 * field shows twice, its PRIOR with its own window, never the other's. The sound: the frame's samples (262, one a
 * NES scan line; the first frame's 242) through nes_level, the last held to the field's end (a PAL ANTIC's 312),
 * field 0 up from silence (vid_fade_in). ESC (nes_quit_key, in the inputs below; or a VID_REG_STOP, which nplayer
 * doesn't write): the frame's field, then the fade's (vid_fade_audio, its last record without the marker: the
 * 6502 leaves), then QUIT ends it. P (nes_pause_key; a press: up at the last read, down now, so P held is one
 * pause): nes_frame keeps making fields until the next press or ESC, the emulator stopped, the same windows, the
 * sound down to 0 over the first (vid_fade_audio from the field before's last level) and silent after (the same
 * fade from 0); fields go on (no underrun, the 6502 never misses its marker), the inputs read after each. A QUIT
 * with no stop (the 6502 left at a marker it missed, nplayer's gone, and writes QUIT every field until the menu
 * answers) ends it too: every wait here ends on vid_quit_req, and nes_frame then returns 1 at once, publishing
 * nothing. Time: nes_time_t takes the emulator's own busy time a frame, from one nes_frame's end to the next's
 * start, less the wait for the windows in ns_line: core 0 idles in ns_frame's wait for the ring (vid_seq + 2 since
 * v0.0.12; at + VID_RING it idled in ns_line's), counted in, every mean would be the field's 16,683 us; a pause is
 * inside nes_frame.
 * Its split (nes_video.h: misses and parts, frames drawn and not apart) by ns_mark's laps, which cover that time.
 * The inputs: nplayer writes PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE raw to $D5F8-$D5FD once a field (LN-4,
 * LN-3), and core 1 keeps none of them: its write chain has no compare for them, so each goes on as any $D5xx
 * write it has no use for, to the video trace (A8_LOG: cart_engines.h's goto trace, VT, the cycle's pins into
 * the inter-core FIFO; vt_irq on this core keeps them in vt's ring, its own entry each). Core 1 is not edited
 * for them: a store of its own there (the plan's Task 6) gave emulate_video's whole loop new registers and moved
 * its read paths (critical_path: the XL/XE's 22 cycles to 19 or 20, the 400/800's 57 to 59 or 61, wherever in
 * the chain), and the cart's timed code stays as the cart compiles it. So the NES has inputs only with A8_LOG
 * (nes_open refuses without). ns_frame takes the newest write of each from the ring's newest NS_SCAN entries,
 * oldest first (the newest wins; one read again changes nothing, a newer one lies nearer the head), after each
 * field it makes: a field makes 9 (the marker's reads three, coalesced: the loop's, LN-3's, LN-1's; the six
 * writes), 10 with a resync's VID_START, so the newest of each is always among them; more between two frames (a
 * RESET's sign-in) can hide the last field's before it, and the next field's come a field later. The ring holds
 * 1,024 (113 fields).
 */
#ifndef __NES_SESSION_H__
#define __NES_SESSION_H__

#include <string.h>
#include "atari_cart.h"
#include "video.h"
#include "nes_video.h"

static nes_time_t ns_time;				// /NESTIME.TXT's numbers
static uint32_t ns_t0;					// this frame's start (the timer), the waits for the windows added on
static uint32_t ns_lap;					// the timer at the split's last mark (ns_mark)
static uint32_t ns_f[NES_SUMS];			// this frame's parts so far (nes_video.h's NES_CPU to NES_WAIT, us)
static uint16_t ns_k;					// this frame's samples so far ...
static uint8_t ns_audio[VID_LINES];		// ... as levels
static uint16_t ns_keep[256] __attribute__((aligned(4)));	// a shared row's first line (nes_blend), till its second
										// (.bss: 512 bytes; nes_pack reads words)
static uint8_t ns_p;					// P down at the inputs' last read: a press is P down with this 0
static const uint8_t ns_colbk[VID_ROWS] = {0};
#define NS_SCAN		16					// the trace's newest entries ns_frame reads for the inputs (a field makes 9)

// a session's start (nes_open): no sample, no time, every input up (PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE)
static inline void ns_open(void)
{
	static const uint8_t idle[6] = {0xFF, 1, 1, 7, 0xFF, 0xFF};
	for (int i = 0; i < 6; i++)
		vid_in[i] = idle[i];
	ns_k = ns_p = 0;
	memset(&ns_time, 0, sizeof ns_time);
}

// the split's mark (nes_video.h; nes_mark, the emulator's): the time since the last mark into part k of this frame,
// and that time. A timer read (APB) and four RAM words: about 16 cycles inline, 36 a call of nes_mark (counted at
// the disassembly); 2 calls a line, a call and 2 inline more a drawn line: about 0.08 ms a frame at 250 MHz, 0.14 a
// drawn one (1.5% and 0.9%), booked to the parts they fall in
static inline uint32_t ns_mark(int k)
{
	uint32_t t = timer_hw->timerawl, d = t - ns_lap;
	ns_f[k] += d;
	ns_lap = t;
	return d;
}

// nes_line: the picture's part ends (InfoNES_DrawLine, from InfoNES_PreDrawLine's mark), nes_blend and nes_pack's
// begins. At a drawn frame's first shown line (row 0: line 5, never kept), first the wait for core 1 to show the
// last picture: the other pair is free then (video_run's rule); the wait is its own part, out of the busy time
static inline void ns_line(int y, const uint16_t *px)
{
	ns_mark(NES_PIC);
	int r = nes_blend(y, &px, ns_keep);
	if (r >= 0) {
		if (!r) {
			ns_mark(NES_PACK);
			while (vid_seq < vid_pic_seq && !vid_quit_req)
				__wfe();
			ns_t0 += ns_mark(NES_WAIT);
		}
		int at = r < 102 ? r * VID_LINE_BYTES : 0x1000 + (r - 102) * VID_LINE_BYTES;
		nes_pack(px, vid_win[(vid_cur ^ 1) * 2] + at, vid_win[(vid_cur ^ 1) * 2 + 1] + at);
	}
	ns_mark(NES_PACK);
}

// nes_sound (the lines a field aren't known before the first nes_frame: VID_LINES kept at most)
static inline void ns_sound(int raw)
{
	if (ns_k < VID_LINES)
		ns_audio[ns_k++] = nes_level(raw);
}

// nes_frame: the frame's field (video_run's loop, the emulator the source), ESC's fade and QUIT (1), a pause; the pads.
// The frame into its kind's split (drawn or not): the flash cache's misses since the last read (XIP_CTRL's counters,
// accesses less hits, read and cleared: core 0's, core 1 reads no flash; vsim's read 0), its parts (its last, the
// 6502's, marked here: ns_lap its end), the wait for the ring below (its own field's only: not a pause's or the fade's)
static inline int ns_frame(uint8_t pad[2], int drawn)
{
	uint32_t a = xip_ctrl_hw->ctr_acc, hit = xip_ctrl_hw->ctr_hit;	// (hit: the field loop's h is the trace's head)
	xip_ctrl_hw->ctr_acc = 0, xip_ctrl_hw->ctr_hit = 0;		// (a write clears)
	ns_mark(NES_CPU);
	nes_split_t *s = &ns_time.s[drawn];
	if (vid_ready) {		// (the first frame's time has the session's start in it: not counted)
		nes_time_add(&ns_time, ns_lap - ns_t0);
		s->n++, s->sum[NES_MISS] += a - hit;
		for (int k = NES_CPU; k < NES_SUMS; k++)
			s->sum[k] += ns_f[k];
	}
	memset(ns_f, 0, sizeof ns_f);
	while (!vid_mstd && !vid_quit_req)		// the 6502's first VID_REG_START says the machine
		__wfe();
	int lines = vid_mstd & VID_M_PAL_ANTIC ? VID_LINES_PAL : VID_LINES_NTSC;	// ANTIC's
	for (uint8_t v = ns_k ? ns_audio[ns_k - 1] : 0; ns_k < lines; ns_k++)
		ns_audio[ns_k] = v;
	if (!vid_ready)
		vid_fade_in(ns_audio, lines);
	if (drawn)				// its lines are in the other pair (ns_line waited for core 1 to leave it)
		vid_cur ^= 1, vid_pic_seq = vid_ready;
	for (bool end = false, pause = false; ; ) {
		uint32_t w = timer_hw->timerawl;
		// room: field n = vid_ready is made once core 1 plays n - 1 (vid_seq + 2, not + VID_RING's 4: its slots stay,
		// emulate_video and the arena have them; core 1 never passes the newest field, so vid_seq is n - 1 here, bar
		// fields 0 and 1, made at once). The inputs read below are then those the 6502 wrote at n - 2's end (at
		// n - 1's, past its LN-4 writes, when this frame is late): every sample used, a press in the pads of the frame
		// whose field is 2 or 3 after the one it was written in (vsim; was 4 or 5), press to screen 2.1-4.1 fields
		// (INFERRED; was 3.1-5.1). The cost: one field ahead at most, a frame starts no sooner than the start of the
		// field two before its own (a drawn one's first 26 NES lines, ~0.7 ms, now after it; with a picture every
		// second frame this wait covers ns_line's), and a very slow frame pair repeats a field sooner than four would
		while (vid_ready >= vid_seq + 2 && !vid_quit_req)
			__wfe();
		if (vid_ready && !(end | pause))
			s->sum[NES_WAIT] += timer_hw->timerawl - w;
		if (vid_quit_req)	// QUIT with no stop (the 6502 missed a marker: nplayer's gone): core 1 serves no field more
			return 1;
		vid_field_t *f = &vid_ring[vid_ready % VID_RING];
		bool swap = vid_ready & 1;		// HIP: field B (GTIA 10) on odd fields
		vid_build_field(f, lines, ns_colbk, ns_audio, swap ? VID_PRIOR_HIP10 : VID_PRIOR_LUM, false, false, end);
		f->win = vid_win[vid_cur * 2 + swap];
		__dmb();
		vid_ready++;
		if (end) {
			while (!vid_quit_req)
				__wfe();
			return 1;
		}
		// the inputs (above): the head once (vt_irq runs on this core, between instructions, whole: entries to h are
		// complete); an entry's e[1] >> 9 is A0-A12, the byte from bit 13, a write at 21, the window at 22
		uint32_t h = *(volatile uint32_t *)&vt->head;
		for (uint32_t i = h - NS_SCAN + 1; i != h + 1; i++) {
			uint32_t e = vt->e[i % VT_N][1] >> 9, r = (e & 0x601FFF) - (0x201500 | VID_REG_IN);	// a write to $D5F8 + r
			if (r < 6)
				vid_in[r] = e >> 13;
		}
		uint8_t p = nes_pause_key(vid_in);
		pause ^= p && !ns_p;	// a P press: paused, or on again
		ns_p = p;
		end = vid_stop_req || nes_quit_key(vid_in);
		if (!end && !pause)
			break;
		vid_fade_audio(ns_audio, ns_audio[lines - 1], lines);	// the next field's sound: down to 0, or 0 (from 0)
	}
	nes_pads(vid_in, pad);
	ns_k = 0;
	ns_lap = ns_t0 = timer_hw->timerawl;	// (the next frame's parts from here: they add up to its busy time)
	return 0;
}

#endif
