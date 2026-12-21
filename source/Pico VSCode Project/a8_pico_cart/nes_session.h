/**
 * A NES session's field loop: the emulator (nes/nes_port.cpp) drives, a NES frame a field, on the video
 * player's transport (video.h: the windows, the ring, core 1's emulate_video, the 6502's vplayer). The bodies
 * of its three hooks (nes_video.h: nes_line, nes_sound, nes_frame), static inline over the vid_* state, in one
 * copy for atari_cart.c (the cart's core 0) and tests/video/vsim.c (source=nes: the simulated Atari). The
 * includer has vid_win, vid_ring, vid_seq, vid_ready, vid_stop_req, vid_quit_req, vid_mstd, vid_pic_seq,
 * vid_cur and vid_in as atari_cart.c has them, vt (the video trace, atari_cart.h's vtrace_t: vt_irq's ring;
 * vsim: its model of it), and __wfe(), __dmb() and timer_hw->timerawl (vsim: a scan line of the Atari, nothing,
 * its modelled timer).
 *
 * The picture, field A only for now (GTIA 9, 80 columns, on every field): a drawn frame's lines go, as
 * nes_blend and nes_pack make them (a group of six NES lines five rows, its fifth and sixth blended into one:
 * the fifth waits in ns_keep), into the pair of windows core 1 isn't showing (A into the pair's first, B into its
 * second; rows 0-101 at $A000, 102-191 at $B000), and the field its nes_frame makes shows them (vid_cur).
 * Every record PRIOR VID_PRIOR_LUM, COLBK 0. The sound: the frame's samples (262, one a NES scan line;
 * the first frame's 242) through nes_level, the last held to the field's end (a PAL ANTIC's 312), field 0 up
 * from silence (vid_fade_in). A key (the 6502's VID_REG_STOP): the frame's field, then the fade's
 * (vid_fade_audio, its last record without the marker: the 6502 leaves), then QUIT ends it. A QUIT with no
 * STOP (the 6502 left at a marker it missed, vplayer's gone, and writes QUIT every field until the menu answers)
 * ends it too: every wait here ends on vid_quit_req, and nes_frame then returns 1 at once, publishing nothing.
 * Time: nes_time_t takes the emulator's own busy time a frame, from one nes_frame's end to the next's start,
 * less the wait for the windows in ns_line: with a picture every second frame that wait, not the ring's, is
 * where core 0 idles (counted in, every mean would be the field's 16,683 us).
 * The inputs: nplayer writes PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE raw to $D5F8-$D5FD once a field (LN-4,
 * LN-3), and core 1 keeps none of them: its write chain has no compare for them, so each goes on as any $D5xx
 * write it has no use for, to the video trace (A8_LOG: cart_engines.h's goto trace, VT, the cycle's pins into
 * the inter-core FIFO; vt_irq on this core keeps them in vt's ring, its own entry each). Core 1 is not edited
 * for them: a store of its own there (the plan's Task 6) gave emulate_video's whole loop new registers and moved
 * its read paths (critical_path: the XL/XE's 22 cycles to 19 or 20, the 400/800's 57 to 59 or 61, wherever in
 * the chain), and the cart's timed code stays as the cart compiles it. So the NES has inputs only with A8_LOG
 * (nes_open refuses without). ns_frame takes the newest write of each from the ring's newest NS_SCAN entries,
 * oldest first (the newest wins; one read again changes nothing, a newer one lies nearer the head): a field
 * makes 9 (the marker's reads three, coalesced: the loop's, LN-3's, LN-1's; the six writes), 10 with a resync's
 * VID_START, so the newest of each is always among them; more between two frames (a RESET's sign-in) can hide
 * the last field's before it, and the next field's come a field later. The ring holds 1,024 (113 fields).
 */
#ifndef __NES_SESSION_H__
#define __NES_SESSION_H__

#include <string.h>
#include "atari_cart.h"
#include "video.h"
#include "nes_video.h"

static nes_time_t ns_time;				// /NESTIME.TXT's numbers
static uint32_t ns_t0;					// this frame's start (the timer), the waits for the windows added on
static uint16_t ns_k;					// this frame's samples so far ...
static uint8_t ns_audio[VID_LINES];		// ... as levels
static uint16_t ns_keep[256];			// a shared row's first line (nes_blend), till its second (.bss: 512 bytes)
static const uint8_t ns_colbk[VID_ROWS] = {0};
#define NS_SCAN		16					// the trace's newest entries ns_frame reads for the inputs (a field makes 9)

// a session's start (nes_open): no sample, no time, every input up (PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE)
static inline void ns_open(void)
{
	static const uint8_t idle[6] = {0xFF, 1, 1, 7, 0xFF, 0xFF};
	for (int i = 0; i < 6; i++)
		vid_in[i] = idle[i];
	ns_k = 0;
	memset(&ns_time, 0, sizeof ns_time);
}

// nes_line. At a drawn frame's first shown line (row 0: line 5, never kept), first the wait for core 1 to show
// the last picture: the other pair is free then (video_run's rule)
static inline void ns_line(int y, const uint16_t *px)
{
	int r = nes_blend(y, &px, ns_keep);
	if (r < 0)
		return;
	if (!r) {
		uint32_t w = timer_hw->timerawl;
		while (vid_seq < vid_pic_seq && !vid_quit_req)
			__wfe();
		ns_t0 += timer_hw->timerawl - w;
	}
	int at = r < 102 ? r * VID_LINE_BYTES : 0x1000 + (r - 102) * VID_LINE_BYTES;
	nes_pack(px, vid_win[(vid_cur ^ 1) * 2] + at, vid_win[(vid_cur ^ 1) * 2 + 1] + at);
}

// nes_sound (the lines a field aren't known before the first nes_frame: VID_LINES kept at most)
static inline void ns_sound(int raw)
{
	if (ns_k < VID_LINES)
		ns_audio[ns_k++] = nes_level(raw);
}

// nes_frame: the frame's field (video_run's loop, the emulator the source), a key's fade and QUIT (1); the pads
static inline int ns_frame(uint8_t pad[2], int drawn)
{
	uint32_t t1 = timer_hw->timerawl;
	if (vid_ready)			// (the first frame's time has the session's start in it: not counted)
		nes_time_add(&ns_time, t1 - ns_t0);
	while (!vid_mstd && !vid_quit_req)		// the 6502's first VID_REG_START says the machine
		__wfe();
	int lines = vid_mstd & VID_M_PAL_ANTIC ? VID_LINES_PAL : VID_LINES_NTSC;	// ANTIC's
	for (uint8_t v = ns_k ? ns_audio[ns_k - 1] : 0; ns_k < lines; ns_k++)
		ns_audio[ns_k] = v;
	if (!vid_ready)
		vid_fade_in(ns_audio, lines);
	if (drawn)				// its lines are in the other pair (ns_line waited for core 1 to leave it)
		vid_cur ^= 1, vid_pic_seq = vid_ready;
	for (bool end = false; ; end = true) {
		while (vid_ready >= vid_seq + VID_RING && !vid_quit_req)
			__wfe();
		if (vid_quit_req)	// QUIT with no STOP (the 6502 missed a marker: vplayer's gone): core 1 serves no field more
			return 1;
		vid_field_t *f = &vid_ring[vid_ready % VID_RING];
		vid_build_field(f, lines, ns_colbk, ns_audio, false, false, end);
		f->win = vid_win[vid_cur * 2];
		__dmb();
		vid_ready++;
		if (end) {
			while (!vid_quit_req)
				__wfe();
			return 1;
		}
		if (!vid_stop_req)
			break;
		vid_fade_audio(ns_audio, ns_audio[lines - 1], lines);	// a key: the fade's field next
	}
	// the inputs (above): the head once (vt_irq runs on this core, between instructions, whole: entries to h are
	// complete); an entry's e[1] >> 9 is A0-A12, the byte from bit 13, a write at 21, the window at 22
	uint32_t h = *(volatile uint32_t *)&vt->head;
	for (uint32_t i = h - NS_SCAN + 1; i != h + 1; i++) {
		uint32_t e = vt->e[i % VT_N][1] >> 9, r = (e & 0x601FFF) - (0x201500 | VID_REG_IN);	// a write to $D5F8 + r
		if (r < 6)
			vid_in[r] = e >> 13;
	}
	nes_pads((const uint8_t *)vid_in, pad);
	ns_k = 0;
	ns_t0 = timer_hw->timerawl;
	return 0;
}

#endif
