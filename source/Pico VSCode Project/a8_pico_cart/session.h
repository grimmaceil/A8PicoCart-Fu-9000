/**
 * A console game's field loop, one for the three machines (m, cvideo.h's CV_*): the core drives, a frame of its machine a
 * field. The NES's first; what the Game Boy and the 2600 do otherwise: at the end of this.
 *
 * The NES: the emulator (nes/nes_port.cpp) drives, a NES frame a field, on the video
 * player's transport (video.h: the windows, the ring, core 1's emulate_video; the 6502's nplayer: vplayer with the
 * inputs written and no key stop). The bodies of its three hooks (nes_video.h: nes_line, nes_sound, nes_frame),
 * static inline over the vid_* state, in one copy for session.c (the cart's core 0) and tests/video/vsim.c
 * (source=nes: the simulated Atari). The includer has vid_win, vid_ring, vid_seq, vid_ready, vid_underruns,
 * vid_stop_req, vid_quit_req, vid_mstd, vid_cur as atari_cart.c has them, vid_in (its own; the inputs themselves
 * vpad.c's vpad_irq, vt_irq's: vsim's trace model feeds it the same way), and __wfe(), __dmb(), timer_hw->timerawl
 * and xip_ctrl_hw's ctr_acc, ctr_hit (vsim: a scan line of the Atari, nothing, its modelled timer, zeros).
 *
 * The picture, HIP, one to one (Task P2: nes_video.h's lines, NTSC NES 8-231, PAL 0-238, NES line y on scan line
 * y + 8): a drawn frame's lines go, as nes_pack makes them, into the pair of buffers core 1 isn't showing (A, GTIA
 * 9's 80 luminances, into the pair's first; B, GTIA 10's codes, into its second), and the fields from the one its
 * nes_frame makes show them (vid_cur): field n buffer cur * 2 + (n & 1) with PRIOR VID_PRIOR_LUM (even n) or
 * VID_PRIOR_HIP10 (odd), so a picture's two fields are its A and B (nplayer set GTIA 10's eight registers to 2c once,
 * and COLBK 0: the records' COLBKs, ns_colbk's 0, aren't read; v0.0.13: PRIOR once a field, record VID_FIRST's +0
 * after step 0, so the field's blank lines show under it too: $81 on odd n, unread in the records' $41). A buffer is
 * two views: its top (vid_win[i], the 8K window: NES lines 0-191 by NES_AT, the list, the player's start) and its
 * bottom (ns_bot[i]: NES 192-238 at $B6B8, then the player's part; only its block, NES_BOT_SIZE from $B6B8, is
 * its own: the view's $A000-$B6B7 lies over the block before, or the trace, and is never read). A field is two of
 * the ring's slots, a pair: its top (records 0-NES_SPLIT, the window) and its bottom (the field's records
 * NES_SPLIT + 1 to its last as 0 on, ns_bot's view, record 0's +6 and its last's the tag 1). The 6502 takes core 1
 * from one to the next with the engine's own field step (VID_FIELD, cart_engines.h unchanged): in scan line 199 (the
 * split) to the bottom, at the field's end to the next top. A top's next is its bottom, always; a bottom's next is
 * its own top until the next field is published, by one aligned store, NS_TOP(n - 1)[1].next = NS_TOP(n): so a late
 * field (an underrun) plays the same field again from its top (its window, PRIOR and sound with it, never another's
 * half), and core 1, never the underrun branch (vid_ready is held at ~0 from field 0 on), always follows next.
 * Field n is made into pair n & 1 once core 1 has stepped into field n - 1's top (its stamp, f->t: core 1 then can
 * reach that field's two slots and n's top only), so a pair is never written while shown. /VIDTRACE.TXT in a
 * session: core 1's seq (the header's, an entry's field in A8-A12) counts slots, two a field; ready is ns_n,
 * underruns ns_reps() (one too many in the few cycles between core 1's ++seq and its stamp; exact once core 1
 * stops: at QUIT, when ns_frame returns 1, vid_ready and vid_underruns take ns_n and ns_reps() for game_run's
 * /NESTIME.TXT). The sound: the frame's
 * samples (262, one a NES scan line; the first frame's 242) through nes_level, the last held to the field's end
 * (a PAL ANTIC's 312), field 0 and the first after a pause up from silence (vid_fade_in: the rest is level 30). ESC (nes_quit_key, in the inputs below; or a
 * VID_REG_STOP, which nplayer doesn't write): the frame's field, then the fade's (vid_fade_audio, its last record,
 * the bottom's, without the marker: the 6502 leaves), then QUIT ends it. P (nes_pause_key; a press: up at the last
 * read, down now, so P held is one pause): nes_frame keeps making fields until the next press or ESC, the emulator
 * stopped, the same windows, the sound down to 0 over the first (vid_fade_audio from the field before's last level)
 * and silent after (the same fade from 0); fields go on (no underrun, the 6502 never misses its marker), the inputs
 * read after each. A QUIT with no stop (the 6502 left at a marker it missed, nplayer's gone, and writes QUIT every
 * field until the menu answers) ends it too: every wait here ends on vid_quit_req, and nes_frame then returns 1 at
 * once, publishing nothing. Time: nes_time_t takes the emulator's own busy time a frame, from one nes_frame's end to the next's
 * start: core 0 idles in ns_frame's wait for the ring (one field ahead since v0.0.12), counted in, every mean would
 * be the field's 16,683 us; a pause is inside nes_frame.
 * Its split (nes_video.h: misses and parts, frames drawn and not apart) by ns_mark's laps, which cover that time.
 * The inputs: nplayer writes the record (vpad.h's RAW_*: PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE, POT0-3) raw to
 * $D5E0-$D5E9 once a field, one register a blank line from LN-11 to LN-2, POTGO in LN-1 (Task E3), and the sticks,
 * PORTA to $D5E0, every scan line (Task E4: an encoder's samples), and core 1 keeps none of them: its write chain
 * has no compare for them, so each goes on as any $D5xx write it has no use for, to the video trace (A8_LOG:
 * cart_engines.h's goto trace, VT, the cycle's pins into the inter-core FIFO). Core 1 is not edited for them: a
 * store of its own there (the plan's Task 6) gave emulate_video's whole loop new registers and moved its read paths
 * (critical_path: the XL/XE's 22 cycles to 19 or 20, the 400/800's 57 to 59 or 61, wherever in the chain), and the
 * cart's timed code stays as the cart compiles it. So the NES has inputs only with A8_LOG (game_open refuses
 * without). vt_irq on this core keeps them apart, never in vt's ring (decision 5: a write a line would leave it 3.9
 * fields): each into vpad_irq.raw, PORTA's change through its port's decoder into vpad_irq.n, SKSTAT held until the
 * KBCODE written a line after it, then both (vpad.h, vpad_in: a key shown down always with its own code). So
 * a field makes 2 entries (the top's marker reads, the bottom's), 3 with a VID_START; the ring holds 1,024 (512
 * fields). ns_frame takes a snapshot of vpad_irq.raw after each field it makes (vid_in: the record as last written,
 * the sticks under a line old), and a key newly down there (SKSTAT bit 2, KBCODE) goes to vpad_set (J, T, D a port's
 * device, 1-8 its speed, with CONTROL port 2's: decision 6, kept for the session; in a pause too) and, Z, turns the view
 * (nes_aspect: the next picture drawn is packed by nes_pack2, whole; the lists, the lines and the 6502 the same); vpad_scan makes
 * both ports' pads of it and the counts (ns_pad: its Joy2B+ seen bits, devices and speeds the session's, cleared by
 * ns_open: sticks, a step a count, as keys J and 8), the NES's through its map (vpad_nes, the identity; button 3
 * none: the owner). A Joy2B+ press reaches the record a field after a stick's (the scan must run its 228 lines with
 * the line held), its release at once.
 *
 * The Game Boy and the 2600 (cvideo.h: cv is all that passes between a core and here; the 6502's cplayer.asm). The same fields, slots, waits,
 * pause, fade and QUIT; other than the NES's:
 *  - the sticks come once a field, not a line: cplayer's loop has no cycle left, so PORTA is only the record's (LN-11), no newer than
 *    the rest, and a wait that slept over its stamp wakes at step 2's marker read, 3 lines late, not at the next line's stick.
 *  - every frame is drawn, a picture of its own, and a field shows one picture, whole: three pictures in turn (vid_win[i] and ns_bot[i],
 *    i 0-2; picture i of field n + 1 is field n - 2's). Three are enough: the core gets the next one when field n is made, which waits
 *    until core 1 is in field n - 1, so it can show n - 1 and n only.
 *  - a picture's display list goes with it into both its views (cv_dlist), for the rows the core drew: a zoom or a machine changes with a
 *    whole picture, and the 6502 knows nothing of it.
 *  - the records are cv_build_field's: a row's colours, the level's voices (the 2600: two channels, so the hold, the rise and the fade twice).
 *  - a key newly down goes to the core as cv.key, not to vpad_set (J, T, D and the speeds are the NES's), once; in a pause too, for the next
 *    picture, whose P press isn't one. The inputs go raw (cv.raw: the 2600's) and as port 1's pad (cv.pad: the Game Boy's). ESC, P the same.
 *  - the frame's time is all the core's: no part is marked but the wait.
 */
#ifndef __SESSION_H__
#define __SESSION_H__

#include <string.h>
#include "atari_cart.h"
#include "video.h"
#include "nes_video.h"
#include "vpad.h"
#include "cvideo.h"
#include "nplayer.h"

static nes_time_t ns_time;				// /NESTIME.TXT's numbers (/GBTIME.TXT's, /A26TIME.TXT's)
static uint32_t ns_t0;					// this frame's start (the timer)
static uint32_t ns_lap;					// the timer at the split's last mark (ns_mark)
static uint32_t ns_f[NES_SUMS];			// this frame's parts so far (nes_video.h's NES_CPU to NES_WAIT, us)
static uint32_t ns_n;					// fields made (field n in pair n & 1)
static uint8_t *ns_bot[4];				// the bottom views, a buffer's second (NES lines 192-238 at $B6B8; its block: ns_open); of three pictures 0-2
static int32_t ns_m;					// the NES's sound: its running mean (nes_level); its levels cv.snd[0], cv.k so far this frame
static uint8_t ns_in;					// the next field up from silence: the session's first, the first after a pause (its rest is level 30)
static uint8_t ns_p, ns_kd;				// P down at the inputs' last read (a press is P down with this 0); the key down
										// then (KBCODE, $FF none: a setting's press is a new one, vpad_set)
static const uint8_t ns_colbk[VID_ROWS] = {0};
static vpad_t ns_pad[2];				// the two ports (vpad_scan's: their Joy2B+ seen bits, devices and speeds, vpad_set's, the session's)
#define NS_TOP(n)	(&vid_ring[((n) & 1) * 2])	// field n's top slot; its bottom the next

// fields core 1 played again (an underrun, its own top again): its field steps alternate bottom, top (the split, the
// field's end; VID_START steps none, a RESET's tag one more from a bottom), so it has started (vid_seq >> 1) + 1
// plays, of the ns_n fields made the newest entered once its top is stamped. Exact once core 1 is stopped
static inline uint32_t ns_reps(void)
{
	return ns_n ? (vid_seq >> 1) + 1 - ns_n + !NS_TOP(ns_n - 1)->t : 0;
}

// a session's start, after the transport's (game_open: vid_session_open; vsim: core0_open): the four tops are the 8K
// windows it made (zeros and the player's part at $BE10, the ring zeroed, no field), and here the n bottoms, the NES's four or three
// (their blocks only, from bot, NES_BOT_SIZE each: zeros and the player's part, so a RESET that finds a bottom shown
// boots; never 8K through an ns_bot pointer, whose view lies over the block before or the trace), the ring's links
// (each pair top -> bottom -> top), no field, no sample, no time, every input up (vpad_irq: PORTA, TRIG0, TRIG1,
// CONSOL, SKSTAT and its held copy, KBCODE; the pots 228, "nothing there": a 0 would mark a Joy2B+ seen; no count,
// both ports' decoders sticks'; vt_irq takes it later, game_run's), no Joy2B+ seen, both ports sticks at a step a
// count (ns_pad 0: keys J, 8), no key down, cv as a core finds it (cv_start: so after the core's open; the first picture is 1, as vid_cur
// is 0). bin: the player's window part. The display list comes with field 0 (ns_frame: the machine known then)
static inline void ns_open(uint8_t *bot, const uint8_t *bin, int n)
{
	static const vpad_irq_t idle = {.raw = {0xFF, 1, 1, 7, 0xFF, 0xFF, VPAD_POT_OPEN, VPAD_POT_OPEN, VPAD_POT_OPEN, VPAD_POT_OPEN},
		.sk = 0xFF};
	for (int i = 0; i < n; i++, bot += NES_BOT_SIZE) {
		memset(bot, 0, NES_BOT_SIZE);
		memcpy(bot + NES_BOT_SIZE - NP_LEN, bin, NP_LEN);		// (every player's is as long: atari_cart.c)
		ns_bot[i] = bot - NES_BOT_AT;
	}
	for (int i = 0; i < VID_RING; i++)
		vid_ring[i].next = &vid_ring[i ^ 1];
	ns_n = 0;
	memcpy((void *)&vpad_irq, &idle, sizeof idle);
	memset(ns_pad, 0, sizeof ns_pad);
	cv_start(vid_win[1], ns_bot[1]);
	ns_p = 0, ns_m = 0, ns_in = 1, ns_kd = 0xFF, nes_aspect = 0;		// (none down: 0 is L's code; every game starts in the normal view)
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

// nes_line: the picture's part ends (InfoNES_DrawLine, from InfoNES_PreDrawLine's mark), nes_pack's begins: NES line y
// (InfoNES draws nes_y0 on) into the other pair, its view's (top below 192, bottom from it) NES_AT(y). No wait: the
// pair was last shown by the field before the last picture's first, and core 1 has entered the last picture's first
// field (FrameSkip 1, nes_start's, never reset: a drawn frame follows a frame not drawn, whose ns_frame waited for it).
// pack: the view's, nes_pack or nes_pack2 (a constant in each caller, nes_line and nes_line2: a direct call)
static inline void ns_line(int y, const uint16_t *px, void (*pack)(const uint16_t *, uint8_t *, uint8_t *))
{
	ns_mark(NES_PIC);
	uint8_t **v = y < 192 ? vid_win : ns_bot;
	int b = (vid_cur ^ 1) * 2, at = NES_AT(y);
	pack(px, v[b] + at, v[b + 1] + at);
	ns_mark(NES_PACK);
}

// nes_sound (the lines a field aren't known before the first nes_frame: VID_LINES kept at most)
static inline void ns_sound(int raw)
{
	if (cv.k < VID_LINES)
		cv.snd[0][cv.k++] = nes_level(&ns_m, raw);
}

// nes_frame, cv_frame: the frame's field (video_run's loop, the emulator the source), ESC's fade and QUIT (1), a pause; the pads (the
// NES's into pad; the others' cv filled for their next frame).
// The frame into its kind's split (drawn or not): the flash cache's misses since the last read (XIP_CTRL's counters,
// accesses less hits, read and cleared: core 0's, core 1 reads no flash; vsim's read 0), its parts (its last, the
// 6502's, marked here: ns_lap its end), the wait for the ring below (its own field's only: not a pause's or the fade's)
static int ns_frame(int m, uint8_t pad[2], int drawn)
{
	uint32_t a = xip_ctrl_hw->ctr_acc, hit = xip_ctrl_hw->ctr_hit;
	xip_ctrl_hw->ctr_acc = 0, xip_ctrl_hw->ctr_hit = 0;		// (a write clears)
	ns_mark(NES_CPU);
	nes_split_t *s = &ns_time.s[drawn];
	if (ns_n) {		// (the first frame's time has the session's start in it: not counted)
		nes_time_add(&ns_time, ns_lap - ns_t0);
		s->n++, s->sum[NES_MISS] += a - hit;
		for (int k = NES_CPU; k < NES_SUMS; k++)
			s->sum[k] += ns_f[k];
	}
	memset(ns_f, 0, sizeof ns_f);
	while (!vid_mstd && !vid_quit_req)		// the 6502's first VID_REG_START says the machine
		__wfe();
	int pal = vid_mstd & VID_M_PAL_ANTIC, lines = pal ? VID_LINES_PAL : VID_LINES_NTSC;	// ANTIC's
	int nc = m == CV_VCS ? 2 : 1;		// the sound's channels
	for (int c = 0; c < nc; c++) {
		uint8_t *a = cv.snd[c], v = cv.k ? a[cv.k - 1] : 0;
		for (int k = cv.k; k < lines; k++)
			a[k] = v;
		if (ns_in)
			vid_fade_in(a, lines);
	}
	ns_in = 0;
	if (m != CV_NES) {		// the picture drawn, its list in both its views: the one to show
		int n = cv_dlist(cv.top + NES_DL_AT, cv.y0, cv.ny);
		memcpy(cv.bot + NES_DL_AT, cv.top + NES_DL_AT, n);
		vid_cur = (vid_cur + 1) % 3;
	} else if (!ns_n) {		// field 0: the machine's display list into the eight views (DMA off till the 6502's s0 after it)
		uint8_t d[NES_DL_MAX];
		int n = nes_dlist(d, pal);
		for (int i = 0; i < 4; i++)
			memcpy(vid_win[i] + NES_DL_AT, d, n), memcpy(ns_bot[i] + NES_DL_AT, d, n);
	}
	if (m == CV_NES && drawn)	// its lines are in the other pair (ns_line)
		vid_cur ^= 1;
	cv.key = 0xFF;
	for (bool end = false, pause = false; ; ) {
		uint32_t w = timer_hw->timerawl;
		// room: field n = ns_n is made into pair n & 1 once core 1 has stepped into n - 1's top (its stamp: core 1 then
		// reaches only n - 1's two slots and, once published, n's top), fields 0 and 1 at once: one field ahead, as
		// v0.0.12's vid_seq + 2. The inputs read below are then those the 6502 wrote at n - 2's end (when this frame is
		// late, n - 1's written so far, LN-11 to LN-2, and n - 2's rest: a field's mix, harmless for the pads; SKSTAT
		// always with the KBCODE written after it, vpad_in's), the NES's sticks the newest
		// line's: a press in the pads of the frame whose field is 2 or 3 after the one it was written in (vsim), press
		// to screen 2.1-4.1 fields (INFERRED). It covers the windows too (ns_line).
		// The wake: core 1's step does __sev() before its stamp, so this can wake, read t 0 and sleep again; vt_irq
		// (this core's, every NES session: A8_LOG) takes the next traced access, the next line's stick write at its
		// start, whose interrupt ends the WFE: under a line (64 us) late (the other two's: 3 lines, step 2's marker read),
		// inside the field's 262. A stamp of exactly 0 (the timer's, 1 in 2^32 a field) costs one repeat of field
		// n - 1, then the next entry stamps
		while (ns_n > 1 && !NS_TOP(ns_n - 1)->t && !vid_quit_req)
			__wfe();
		if (ns_n && !(end | pause))
			s->sum[NES_WAIT] += timer_hw->timerawl - w;
		if (vid_quit_req)	// QUIT with no stop (the 6502 missed a marker: nplayer's gone): core 1 serves no field more
			goto quit;
		vid_field_t *t = NS_TOP(ns_n), *b = t + 1;
		bool swap = ns_n & 1;		// HIP: field B (GTIA 10) on odd fields
		// the field's records into its top (record VID_FIRST's +0 the field's PRIOR, nplayer's once-a-field read; +6 of
		// record 0 untouched: 0, the tag "top", from the open's zeros), then its records NES_SPLIT + 1 to its last into the
		// bottom as 0 on: the bottom's record 0 has line 200's AUDC2-4 (read after the split write), its last the end
		// marker (0 in the fade's field); the tag 1 at +6 of both (the last's: a field end's $D5F4 core 1 missed leaves it
		// capped there, so the tag read after it says bottom, as record 0's after a missed or doubled split; vsim's
		// missend). The top ends at record NES_SPLIT (the split's WSYNC leaves the cart there: a dupclock in the top is
		// capped there and mended by the split)
		int i = vid_cur;		// the buffer: the picture, or the NES's of the pair
		if (m == CV_NES) {
			i = i * 2 + swap;
			vid_build_field(t, lines, ns_colbk, cv.snd[0], swap ? VID_PRIOR_HIP10 : VID_PRIOR_LUM, false, false, end);
		} else
			cv_build_field(t, lines, m == CV_VCS, end);
		memcpy(b->code, t->code + (NES_SPLIT + 1) * VID_STRIDE, (lines - NES_SPLIT) * VID_STRIDE);
		t->lines = NES_SPLIT, b->lines = lines - NES_SPLIT - 1, b->code[6] = b->code[b->lines * VID_STRIDE + 6] = 1;
		t->win = vid_win[i], b->win = ns_bot[i];
		t->t = !ns_n;		// (0: core 1's stamp as it steps in is the progress; field 0 is entered by VID_START, no stamp)
		b->next = t;		// (it held the last publish: field n - 2's top's)
		__dmb();
		if (ns_n)			// publish: one aligned store core 1 reads at the field's end ...
			NS_TOP(ns_n - 1)[1].next = t;
		else				// ... or, field 0, vid_ready past any seq core 1 reaches (2^32 - 2 steps: 414 days at 120 a
			vid_ready = ~0u;	// second): its VID_START re-arms always, its field steps always follow next
		ns_n++;
		if (end) {
			while (!vid_quit_req)
				__wfe();
			goto quit;
		}
		// the inputs (above): the record as nplayer last wrote it, vt_irq's (never in the trace's ring), a byte at a
		// time (vt_irq runs on this core between them: a stick a line newer at most; SKSTAT copied before KBCODE, so a
		// pair vt_irq stores between them gives the pair before's SKSTAT with the new code: a press a frame late at
		// most, never a key down with another's code); a key newly down there, a setting's (vpad_set), any other nothing; the other
		// machines' own (cv.key), but P's: the press that ends a pause leaves a Z in it for the next picture
		for (int i = 0; i < RAW_REGS; i++)
			vid_in[i] = vpad_irq.raw[i];
		uint8_t kd = vid_in[RAW_SKSTAT] & 4 ? 0xFF : vid_in[RAW_KBCODE], p = nes_pause_key(vid_in);
		if (kd != ns_kd) {
			if (m == CV_NES) {
				vpad_set(kd, ns_pad);
				nes_aspect ^= (kd & 0x3F) == 0x17;	// Z ($17, no setting's): the other view, from the next picture's first line: none is drawn in here
			} else if (kd != 0xFF && !p)
				cv.key = kd & 0x3F;		// (SHIFT is a button)
			ns_kd = kd;
		}
		pause ^= p && !ns_p;	// a P press: paused, or on again
		ns_p = p;
		end = vid_stop_req || nes_quit_key(vid_in);
		if (!end && !pause)
			break;
		ns_in = 1;
		for (int c = 0; c < nc; c++)
			vid_fade_audio(cv.snd[c], cv.snd[c][lines - 1], lines);	// the next field's sound: down to 0, or 0 (from 0)
	}
	if (cv.key == 0x3E)			// S: not the NES's (vpad_set has had it), and here, so that the ports change over in the picture
		vpad_set(0x3E, ns_pad);	// whose core has the key: the 2600's forgets its lines by it
	if (ns_pad[0].sw)
		vpad_ports(vid_in);
	vpad_scan(vid_in, vpad_irq.n, ns_pad);
	if (m == CV_NES)
		pad[0] = vpad_core(&ns_pad[0], vpad_nes), pad[1] = vpad_core(&ns_pad[1], vpad_nes);
	else {		// the next frame's: the inputs, the machine, the third picture (above), its rows black till they are drawn
		int i = (vid_cur + 1) % 3;
		memcpy(cv.raw, vid_in, RAW_REGS);
		cv.pad = vpad_core(&ns_pad[0], vpad_gb), cv.mach = vid_mstd;
		cv.top = vid_win[i], cv.bot = ns_bot[i];
		memset(cv.col, 0, sizeof cv.col);
	}
	cv.k = 0;
	ns_lap = ns_t0 = timer_hw->timerawl;	// (the next frame's parts from here: they add up to its busy time)
	return 0;
quit:	// core 1 has left its loop (QUIT): its count is final. The session's fields and repeats for the time file (game_run)
	vid_ready = ns_n, vid_underruns = ns_reps();
	return 1;
}

#endif
