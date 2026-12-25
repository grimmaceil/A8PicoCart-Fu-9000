// The video player on a simulated Atari: the real 6502 player (vplayer.h:
// the RAM player since v0.3.8) on a small 6502 with the scan line's timing
// (WSYNC, mode F DMA, refresh, the display list's fetches), core 1's engine
// (as cart_engines.h emulate_video: the records at $D5xx, the next at the
// 6502's WSYNC write, the image's pages on VID_REG_IMG; the trace's pushes,
// kept as vt_irq keeps them: the session's inputs) and core 0's loop (as
// atari_cart.c video_run) with the real video.c and inflate.c, playing an
// .A8V until a key stops it and the player goes back to the menu.
//
//   vsim FILE.A8V [FRAMES] [fault=missstart|dropclock|dupclock[@FRAME[:LINE]]]
//        [key=option|start|select|key|shift|fire|fire2] [held] [machine=ntsc|pal]
//        [gtia=ntsc|pal] [period=US] [noexpect] [at=CYCLE]
//        [float=FRAME.LINE.CYCLE [floatn=FIELDS] [ret=menu|sled|video] [fdma] [floatcyc=CYCLES]]
//   vsim GAME.NES [FRAMES] source=nes [reset=FRAME[.LINE]] [pause=FRAME] [slow=US] [quit=FRAME] [key=...] [held] [machine=...]
//        [gtia=...] [at=CYCLE] [float=...] [fault=dropclock|dupclock|slip|missplit|dupsplit|missend[@FRAME[:LINE]]]
//        [enc=t:X:Y[@F]|d:R[@F]] [enc2=...] [set=KEYS]
//        (key= also up|down|left|right|up2|down2|left2|right2: the sticks; esc, p; joy2, joy3, joy2b, joy3b: a
//        Joy2B+'s buttons 2 and 3, port 1's, port 2's)
//   vsim GAME.SMS [FRAMES] source=sms [as source=nes]
//   vsim GAME.GB|GAME.A26 [FRAMES] source=gb|a26 [as source=nes, but enc=] [set=KEYS[@FRAME]]
//
// source=nes: the NES cartridge's session (FW/session.h, the cart's one copy of it) on the same
// transport, the NES player (nplayer.h: no margin-mask players, GTIA 10's eight registers set once, no key stop,
// the Atari's inputs raw to $D5E0-$D5E9, one a blank line, the sticks every line) in vplayer's place: the emulator (nes/infones, nes/nes_port.cpp, built
// as the firmware has them) plays the file (NES_ROM: never in the repo; an empty name: SKIP) and drives, as on
// the cart's core 0: its waits run the simulated Atari a scan line each (__wfe()), so the emulator itself takes
// no Atari time. NES Start is down at Atari frames 310-319 (START, its CONSOL: the game's tune; a title screen
// is silent). Core 1 keeps none of the inputs: each goes as the firmware's does, its trace's push (VT: every
// $D5xx write but VID_REG_FIELD's and QUIT's, and the marker reads) to vt_irq's model (vt_push: core 0 takes each
// push at once here): nplayer's inputs ($D5E0-$D5E9) through vpad.h's vpad_in, the firmware's own inline, into
// vpad_irq (never the ring: decision 5), the rest into the ring (vt, atari_cart.h's vtrace_t); the session takes
// its snapshot of vpad_irq.
// Checked, besides the rest below: a field published for every NES frame; the picture one to one (Task P2): NES line
// y on scan line y + 8, NTSC's 8-231 on 16-239, PAL's 0-238 on 8-246 (the display list core 0 writes, nes_dlist's, in
// all eight views at every field's publish; ANTIC's from line 8: those lines and no other, the JVB on 240 or 247), a
// field over two ring slots: every frame begun on a top slot (tag 0, never a bottom, faults or not), scan line 199
// (NES 191) from the top view and 200 (NES 192) on from the same field's bottom (the split: the 6502's VID_FIELD in
// line 199 at cycle 108, its 201st WSYNC write of the field; its step's AUDC1 at line 200's cycle 2), the field's end
// from the bottom in line LN-1 after LN WSYNC writes, a RESET that finds a bottom (reset=FRAME.LINE) one tag's step
// there and a field of DMA off, core 1's repeats of a top (underruns) ns_reps()'s and /NESTIME.TXT's, each field's 2
// trace entries (Task E4: the top's marker reads, the bottom's, the inputs apart; 3 with a VID_START); HIP: field n
// shows buffer cur * 2 + (n & 1), what nes_pack gives for the lines delivered (field A's on
// even n, B's on odd, on every display line as the Atari reads it: a picture's two fields its A and B; both of the
// pair, by NES line in its view, when its picture is published), PRIOR once a field (nplayer's write after step 0,
// in line 0, the field's from its records; none from the steps, none at the split, once between two field ends) and
// the field's on every line but its last and 0, the blank ones too: $41 (GTIA 9) on even n, $81 (GTIA 10) on odd n,
// on a field played again (an underrun) and after a VID_START (RESET) as well; COLBK 0 (rinit's, below); the steps'
// AUDC1 at cycle 108 of the line before theirs; field n's sound frame n's samples (from the bottom's records from
// line 200, its record 0 line 200's AUDC2-4) through nes_level, the last held to the field's end (a PAL ANTIC's 312
// lines: 50 held), field 0 up from silence (vid_fade_in's rule; a game's first frame is silent, so
// frame 0's samples are made full scale: the ramp shows); the emulator's RAM NES_HEAP bytes; nes_time_t's busy
// time the producer's own, 0 here (the waits for the Atari not in it), its split (nes_video.h) every counted frame
// drawn or not, the parts before the waits that time to the microsecond, no misses (xip_ctrl_hw zeros). The inputs: at each VID_REG_FIELD and
// VID_REG_START GRAFP0-3 and GRAFM 0, $D012-$D019 $00,$02,...,$0E and COLBK 0 (rinit's); before each VID_REG_FIELD
// the record (Task E3: PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE, POT0-3) each read and written to VID_REG_IN +
// 0-9 once, one a line, the value the LDA before it loaded, in a blank line, from RAM, the next three bus cycles not
// the cart's, and POTGO once, after the four pots, in a blank line, from RAM; no pot read within 229 lines of a
// POTGO (HRM 5.9: still counting); every scan line the sticks (Task E4): a step's write of PORTA to VID_REG_IN, the
// value its LDY loaded from $D300, one a line, by cycle 16 (the HRM's mode F fetches from 20: line 200's at 16),
// from RAM, LN of them between two plain field ends (no VID_START between); no cart read in the bus cycle before a
// write core 1 takes data or a step from (VID_REG_IMG, FIELD, START, the record, the sticks: STA abs,X's dummy read
// of its uncorrected address would be one); at every NES frame vid_in the ten as the 6502 last read them (PORTA:
// the newest line's; SKSTAT with the KBCODE read after it, as vpad_in pairs them), the session's ports (ns_pad) vpad_scan's of those and vpad_irq's counts as a model scans
// them with the session's devices and speeds (its Joy2B+ seen bits and counts taken carried), the pads the emulator
// gets vpad_core's with vpad_nes (the Atari's inputs at the last field's end: a field late at most; the sticks
// newer), with no Joy2B+ no x bit ever (a plain stick: its pot lines
// 228, never a B from them), and a press in the pads of the frame whose field is 2 or 3 after
// the one core 1 played as the 6502 wrote it (session.h's wait: field n made as core 1 starts n - 1; 3 when
// core 0 is ahead, 2 when late; v0.0.11's four-field wait gave 4 or 5), the sticks' the same (their write a line or
// so fresher); key= (at FRAMES for 10 frames; held: from the start to frame
// 60 too) must reach the pads (SHIFT, fire and stick 1 pad 1's B, A and its directions; SPACE, fire2 and stick 2
// pad 2's; SELECT and START both pads' Select and Start; joy2, joy2b a Joy2B+'s button 2, port 1's or port 2's
// B; joy3, joy3b its button 3, no NES button: ns_pad's x bit 1), key's KBCODE $17 (Z, after the menu's RETURN, $0C,
// as POKEY keeps the last) the session's inputs. The pots (HRM 5.9): POTGO starts a scan, a count a line; a Joy2B+
// line whose button is up latches at once (1), any other 228 at the scan's end (its button held, nothing there);
// before the first POTGO the OS's last scan (final); key=joy* puts the Joy2B+ in that port from the start (held:
// its button down till frame 60, its line first seen charging then), so its press reaches the record a field after
// a stick's (the age below counts from the write). The encoders (Task E4): enc= puts one in port 1, enc2= in port
// 2, its lines into PORTA's nibble at each instruction from the beam's time t (the run's cycles at the CPU's clock,
// mirrored at frame F: reversed there), from frame 0: t:X:Y a CX22 trak-ball in its trak-ball mode, X and Y counts
// a second (+ right, down): an axis at u = X t, its motion line (the second) frac(u) >= .5, its direction line (the
// first) latched at each rising edge of it to the velocity's sign (the 4013: FSM table 1-1), a count there; d:R a
// CX20 driving controller, R changes a second (+ clockwise): its Gray code at floor(R t), clockwise 00 10 11 01,
// its y lines 11. set=KEYS presses the setting keys, each down 10 frames from frame 30, the next at 40, ... (j t d
// a port's device, 1-8 its speed; ^ before one: with CONTROL, port 2's; KBCODE and SKSTAT bit 2): each port's device
// and speed in ns_pad the last pressed key's within 3 frames of it, and kept (none: stick and a step a count, as
// keys j and 8); z the view, the zoomed one (nes_line2, nes_pack2) and back: every picture whole in the view the presses 5 frames
// before it or by now leave, a pause's too (key=key the same). Once a port's device is its encoder's: every frame at speed 0 the sum of its dx (dy) since then the
// model's counts within 1 (no drift, no wrong sign, a reversal too), at speed sp its dx the frame's counts (one
// more or less: an edge at either end) over 2^sp toward 0, its d-pad their signs (a frame of 2 counts or more: Right, Down for +; Left, Up for -); a CX20's
// dy 0. Before it the port is a stick: its lines the d-pad (the model scan). The stop: ESC alone (key=esc at FRAMES; any other key= at FRAMES,
// then ESC 10 frames on: that key mustn't stop it), the frame's field, the fade (from where the field before
// ended), QUIT; never a VID_REG_STOP write. The pause: a P press (pause=FRAME: P down there for 100 frames, then
// up 20 and down again, the press that resumes; key=p: P at FRAMES, ESC then ends it paused) keeps the session in
// nes_frame (the emulator doesn't run), publishing fields as the ring has room: the same picture, the sound
// faded to 0 over the first (from where the field before ended: vid_fade_audio's rule), then none; one pause a
// press, its first field made within 3 frames of it, nes_frame back within 2 of the next. slow=US: the producer's frame US longer (the Atari
// runs meanwhile): a busy time of US (within two scan lines), underruns wanted over a field's time and none under
// it (one field ahead holds a frame of up to a field: 16,000 and 16,600 none; over, the lead goes at US less a field
// a frame: 16,800 4 in 600 frames, 20,000 99; v0.0.11's four the same counts: its windows' wait held core 0 as close).
// quit=FRAME: the player's
// marker reads in that frame give 0 (a glitch): it leaves (gone) and writes VID_QUIT with no stop; the
// emulator must be back (nes_frame 1, nes_main returned) within two fields of the QUIT, no field made after
// it, the menu then by itself (the OS's cold start ends the run: a session still waiting there fails).
// reset=FRAME: RESET at that frame's first instruction as the 6502 sees the OS's warm start, CARTCS again (pc
// NP_START, S $F0: the in-RAM latch cleared, the PC's start checked again), the RAM image, the record's pointers in
// zero page (RD's 40) and the registers above spoilt; no picture due until s0 turns DMA on. Wanted: the image again through VID_REG_IMG (4 writes in the
// run), the registers written again, two VID_STARTs (three when it found a bottom: reset=FRAME.LINE, from that line,
// the tag's step and a field of DMA off between; the pads' field 4 on once then), the fields going on from the one
// RESET hit (vid_seq), no error. fault= (dropclock, dupclock: core 1's record a line off, mended by the split or the
// field's end; slip: the 6502 held a line in frame FRAME's loop 1, so its split in line 200 and its field end in
// line 0, a resync, one VID_START more; missplit, dupsplit: core 1 misses the split's $D5F4 or counts it twice, so
// the field's end leaves it on a bottom; missend: it misses the field end's, capped on the bottom's last record: the
// tag's check there (record 0's tag or the last's), one step more to a top, a resync, one VID_START more, never a
// frame begun on a bottom): errors in that frame and the next only. The summary ends with
// /NESTIME.TXT's text. float= as a video's (below), the run's end at the OS's cold start. RESET before the split: the
// rest of that frame's picture isn't due.
//
// source=sms: the Master System's session, source=nes's in all of the above, the player, HIP, the inputs and the checks, but for the
// emulator: its real core (FW/sms: sms_open, sms_main), the state and the cartridge's RAM full of $A5 before the open, as a second
// session finds the last one's. It draws the odd frames, not the even: field 0 shows black, a picture's fields are its B, then its A.
// Its 192 lines are rows 24-215, its 224 rows 8-231; the rows a picture leaves out must be black, whatever the one before had there.
// In frames 310-319 fire is down (button 1, most games' start), not START, its PAUSE. What the core draws and plays: tests/sms, not here.
//
// source=gb, source=a26: the Game Boy's and the 2600's sessions, the same session.h with their real cores (FW/gb, FW/vcs) and
// the colour player's two images (cplayer.h: mode E, six colour and sound writes a line). The core state, the cartridge's RAM and
// cv are full of $A5 before the open, as a second session finds the last one's; cv must then be cv_start's. As source=nes, but:
// ANTIC takes the picture on cycles 20-98 (the RTL's), so a WSYNC write after 103 fails here on any line; a picture is one of
// three, its rows (the core's cv.y0, cv.ny: checked against the machine and the Z's given to it) from line y0 + 8, its list
// cv_dlist's in its own two views; the bytes ANTIC reads are the rows as the core left them, each picture striped with $A5 as it is
// handed out, and that one never a picture a field from core 1's on shows. Every line of every field gets its registers (six; the
// last 11 and line 0 the four that step writes), each once, in order, by value (cv.col's row, both channels' levels
// with the session's hold, rise and fade worked out here) and on a picture's line on exactly the design's cycle (section 2's
// table: reg_write), in blank lines the colours outside 24-104. The registers rinit sets once (HPOSP, SIZEP, GRAFP, GRAFM, COLPM,
// COLPF2, COLBK, PRIOR) at each field's end. POTGO in line 0, no stick a line. The core's inputs: cv.raw the record as the 6502
// read it, cv.pad port 1's; the Game Boy's greys follow - and =. set=KEYS: the core's keys, z - = l r c, 10 frames each from FRAME (30):
// each must reach the core once, in a pause for the next picture (pause=400 set=z@505). The 6502 may also run at $0500-$0580
// (cplayer's loop 2 and step); slip there too. The sector list stays whole in the fourth window's place.
//
// The cart's button (float=): from that beam position the cart answers
// nothing for FIELDS fields (default 3: the Pico in reset), every cart read
// ($D5xx and the window) a random byte; then it comes back as the menu ($11
// at $D500, every $D5xx write kept, a write to $D5DF a command: only
// CART_CMD_READER_CLOSE allowed), the reset sled (NOPs at $D5xx, JMP $BFC0
// at $D5FD; a write to $D5DF: the menu) or the video still playing (its
// engine saw the bus all along). fdma: in the float ANTIC steals 3 cycles in
// 4 (a garbage display list). Checked: the 6502 never leaves its RAM image
// from its first instruction there to the OS's cold start, POKEY isn't
// written after the mute (gone's AUDC writes), the cold start comes only
// with the menu served and every key up, within 8 fields of the cart's
// return; reported: the steps' AUDC writes between the float's start and the
// mute. floatcyc=N: the float is a glitch of N CPU cycles instead, the video
// still playing after it, and the run is checked as a normal one, errors
// only in the glitch's frame and the next (one on a marker read ends the
// video into the menu: a FAIL here, said so).
//
// machine: the simulated Atari's ANTIC, its lines a field and VCOUNT (default:
// the file's standard); gtia: its GTIA, $D014 and the hues (default: the
// machine's). Either chip can be either standard in one machine, ANTIC
// making the frame (HRM ch. 4, "Mixed PAL/NTSC systems"). VCOUNT as the HRM
// (4.10) and the MiSTer core's antic.vhdl have it: the next line's from
// cycle 111 of the line before; on the last line's cycle 111 it reads 131
// ($83, NTSC) or 156 ($9C, PAL), from cycle 112 0. period: the field time in
// microseconds of the Pico's timer (default: its lines of 114 CPU cycles at
// the GTIA's clock, the colour crystal's: 1,789,772.5 Hz NTSC, 1,773,447.5
// PAL; 16855 is an NTSC machine 1% slow). The Pico's 1 MHz timer is modelled
// (the beam's cycles x the cycle's time, whole microseconds, going round its
// 32 bits early in the run): core 1 stamps each VID_REG_FIELD write with it
// as the real one does, core 0 takes the machine's rate from the stamps
// (vid_stream_clock) and feeds the machine's fields from the file's sound, a
// line a sample, at that rate. What the Atari must get is vpos.h's position,
// worked out from the stamps (a resync makes a field take twice: that
// field time is left out of the measure, and the measured step may not move
// by more than a scan line in 16 fields' worth in the whole run, 18 of
// 65,536, faults or not: without them it stays in its last bit); a file of the
// other standard than the GTIA's also has its colours mapped: FILE.expect's
// pictures mapped here by vpos.h's vmap_pic, a pixel at a time, with the
// firmware's own table (colortab.h is shared: what is checked is that every
// line of both windows and every COLBK is the mapped picture's, not the
// table's values: test_video.c and test_colortab.py have those). A mode 2
// file (hi-res grey) the same with vpos.h's vmap_grey: its luminances and
// tints.
//
// FRAMES (default 2000): the key goes down then, for 10 frames. A fault
// (missstart: the first VID_START lost; dropclock, dupclock: a WSYNC write
// the cart misses or counts twice, at the first after scan line LINE of
// frame FRAME, default 100:0) must be mended within the frame after it (a
// slip of the cart's records: the next VID_REG_FIELD; no resync). held: the key is also down from the
// start until frame 60, as when the menu's RETURN is still held: it mustn't
// stop the video. at: the 6502 starts on that cycle (0-113) of scan line 200
// (default 0), so its VCOUNT reads fall on other cycles (run_tests.sh starts
// it on every one: the measure must hold whatever cycle a read lands on, the
// last line's cycle 111 included).
//
// The DMA, from the display list ANTIC reads at line 8 when its DMA is on
// (DMACTL bit 5) and the list is in the window, else none but refresh: a
// line's instruction (cycle 1), an LMS's or the JVB's address (6, 7), a mode
// F line's 40 bytes (26-104, even); refresh (25-57, every 4). vplayer's list:
// 3 x 8 blank lines (8, 16, 24), mode F on 32-223 (LMS on 32, 134), the JVB
// on 224. Checked: no window fetch of ANTIC's (and no CPU cart read) in the 3
// bus cycles after a $D5xx write the cart works on (the WSYNC write's
// playfield after it allowed: a display line can't help it); each line's
// step (stepa, stepb, step(): the record its
// WSYNC write moved the cart to, less one) writes PRIOR and COLBK at the end
// of the line before its own (cycles 100-113, or 0-20 of its own; the real
// core's are 107-108 and 111-112: the right-hand overscan and ANTIC's
// horizontal blank, 111-16, tests/ghdl), PRIOR, COLBK and AUDC1 at cycles
// 108, 112 and 116 (the next line's 2; 3 where ANTIC takes its cycle 1)
// exactly, the player's own timing (source=nes: AUDC1 at 108, no PRIOR or
// COLBK from a step); no 6502 cart read in its three bus
// cycles after a write the cart works on (a $D5xx write, the WSYNC write:
// core 1's time, as on a 400/800); no WSYNC write past cycle 103 (late:
// the step ran past its line); the 6502 only in the window's start and the
// loader at $0100 until its RAM image, then only there; no underruns; one
// VID_START; the display list (read from the cart as ANTIC reads it) and
// its DMA on in every frame from the first field to the player's quit (a
// frame that shows no display line fails); the stop only after the key, the
// menu only when every key is up, with the sound faded to 0 first. That is
// all with noexpect (any .A8V). Else FILE.expect beside the .A8V
// (tests/video/mkclip.py makes both): what the Atari gets is the file's,
// field by field and in order: each display line's 40 bytes where the
// display list points, PRIOR (mode 9 or 11) and COLBK for each line, every
// other field with each row's two lines the other way round (a mode 2 file:
// mode 9 on every line, each line its own every field, nothing swapped),
// and the sound's level (AUDC1-4) for each line: the file's (of an 8-bit
// sample s round(s x 60 / 255), of a packed file's sample itself), but in
// the first field, where it comes up from silence: line k of the field's n
// has floor(level x k / (n - 1)); no other field is faded, the first again
// after the file's last included. (noexpect: the first field's first line 0.)
// Exit 0 if all of it holds.
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "atari_cart.h"
#include "video.h"
#include "vplayer.h"
#include "nplayer.h"
#include "cplayer.h"
#include "cvideo.h"
#include "sms/sms.h"
#include "vpos.h"
#include "vpad.h"

static int ses, nes, sms, cvm;			// a console game's session (0: a video); on the NES's path (HIP, nplayer): source=nes, sms; source=sms; the
										// colour path's machine (cvideo.h: CV_GB, CV_VCS), else CV_NES, 0, as session.c gives it for both
#define PL(n)	(cvm == CV_GB ? GP_##n : cvm ? AP_##n : nes ? NP_##n : VP_##n)	// its player's image and labels
static const char *who = "NES";			// ... its name, in the time file too
static long frames, line = 200, cyc = 0;	// the beam: scan line 0-261 (PAL 0-311), cycle 0-113
static uint64_t ncyc;					// its cycles since the start
static double cyc_us;					// a cycle in the Pico's microseconds
static uint32_t timer_now(void) { return (uint32_t)(uint64_t)(4294960000.0 + ncyc * cyc_us); }	// TIMERAWL
static int mpal, gpal;					// the machine's ANTIC, its GTIA: 1 PAL
static long LN;							// its lines a field (ANTIC's)
static int fpal, fgrey, fpacked;		// the file's standard; its mode is 2 (hi-res grey); its sound is packed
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
static struct { uint8_t snd[VID_LINES]; uint32_t rec; } *xf;	// field N: its lines' levels, its picture's record
static uint32_t xn;								// fields worked out
static uint32_t stamp[MAXF];					// when each field started (the timer at its VID_REG_FIELD write)
static uint32_t fade_seq = UINT32_MAX;		// the fade's field, once core 0 makes it
// source=nes: what the emulator gave: picture p in xp[p & 7] (field A's window as a grey file's payload, its
// COLBKs 0) and xb[p & 7] (B's), field n's picture and levels in xpic[n & 7] and xs[n & 7] (core 1 plays a
// field at most VID_RING behind the newest)
static long slow, miss_f = -1;		// slow=; quit=: the frame whose marker reads give 0
static uint8_t xp[8][240 * VID_LINE_BYTES], xb[8][240 * VID_LINE_BYTES], xs[2][8][VID_LINES];	// (by NES line; xs[1]: the 2600's channel 1)
static uint32_t xpic[8];
static struct { uint8_t y0, ny, win; uint32_t col[CV_ROWS]; } xc[8];	// source=gb, a26: picture p's rows, its buffer (0-2), the rows' colours (cv.col)
static uint32_t vfield[4];			// source=nes: the field each ring slot holds (a pair a field: its top, its bottom)
static long pfirst = VID_FIRST, prows = VID_ROWS;	// the picture's scan lines (source=nes: NTSC 16-239, PAL 8-246)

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
			xf[xn].snd[k] = (uint8_t)(xn ? vexp_lvl(&ex, i) : vexp_lvl(&ex, i) * k / (LN - 1));	// (field 0: up from silence)
		}
	}
}
static uint8_t map_pic[VID_PAYLOAD];
static const uint8_t *exp_pic(uint32_t seq)	// the picture field `seq` shows (a file of the other standard than the GTIA's: its colours mapped)
{
	static uint32_t mapped = UINT32_MAX;
	if (ses)		// (HIP: field A's window on even fields, B's on odd)
		return (nes && seq & 1 ? xb : xp)[xpic[seq & 7] & 7];
	exp_to(seq);
	const uint8_t *p = vexp_pic(&ex, xf[seq].rec);
	if (fpal == gpal)
		return p;
	if (mapped != xf[seq].rec) {
		mapped = xf[seq].rec;
		(fgrey ? vmap_grey : vmap_pic)(map_pic, p, vid_colortab[fpal]);
	}
	return map_pic;
}
static int exp_snd(uint32_t seq, long k)		// its sound at line k
{
	if (nes)
		return xs[0][seq & 7][k];
	exp_to(seq);
	return xf[seq].snd[k];
}

// ---------------- the cart's side ----------------
enum { C_VIDEO, C_FLOAT, C_MENU, C_SLED };
static int cart = C_VIDEO;				// what answers the cart's addresses
static long float_f = -1, float_l, float_c, float_n = 3;	// the float: from frame.line.cycle, fields
static uint64_t floatcyc, float_ncyc;	// ... or that many cycles (a glitch: ret=video, the run goes on and is checked as a normal one)
static int ret_to = C_MENU, fdma;		// what comes back after it; random DMA in it
static bool floated;					// the float has begun (from then: the data isn't checked)
static long float_frame = -1, ret_frame = -1, errs_at_float;
static long garbage_audc, mute_line = -1, safety, menu_cmds;	// AUDC writes from a step after the float, before the mute
static bool muted, muted_early;
static uint8_t menu_d5[256];
static uint32_t rng = 12345;
static uint8_t rnd8(void) { rng = rng * 1103515245u + 12345u; return (uint8_t)(rng >> 16); }
static void serr(const char *what, long a)	// a safety failure: always counted
{
	if (safety++ < 8) printf("frame %ld line %ld cycle %ld: %s ($%04lX)\n", frames, line, cyc, what, a);
}
static void menu_init(void)		// the menu's engine: cart_d5xx as it may be, $11 at $D500 (signals it's here)
{
	cart = C_MENU;
	for (int i = 0; i < 256; i++) menu_d5[i] = (uint8_t)(i * 37 + 11);
	menu_d5[0] = 0x11; menu_d5[0xDF] = 0xFF;
	for (int i = 0; i < 4; i++) menu_d5[(PL(TOKEN_AT) & 0xFF) + i] = 0;
}
static uint8_t cart_ram[128 * 1024];
static uint8_t *vid_win[4];
static vid_field_t *vid_ring;
static const uint8_t *vid_img = vplayer_img, *vid_bin = vplayer_bin;	// the RAM image's 2 pages (page 0: the sign-in page, WAIT at +7), the
																// window's part; a session's: its player's
static uint32_t vid_seq, vid_ready, vid_underruns;
static uint8_t vid_stop_req, vid_quit_req, vid_mstd;

// the trace (A8_LOG): core 1's pushes (VT, the FIFO's word: A0-A12, D0-D7 at 13-20, CCTL 21, R/W 23) as vt_irq
// keeps them (core 0 takes each at once here): nplayer's inputs ($D5E0-$D5E9 written: CCTL, R/W low) into vpad_irq
// through vpad_in, the firmware's own inline (the sticks a line, the record; never the ring: decision 5), the rest
// in vt's ring
static vtrace_t vtr;
#define vt	(&vtr)
static void vt_push(uint32_t v)
{
	uint32_t r = (v & (1u << 23 | 1u << 21 | 0x1FFF)) - (0x1500 | VID_REG_IN);
	if (r < RAW_REGS) {
		vpad_in(r, (uint8_t)(v >> 13));
		return;
	}
	uint32_t *e = vt->e[vt->head % VT_N], k = (v & 0x1FFFFF) << 9 | (~v & 1u << 23) << 7 | (v & 1u << 21) << 10;
	if ((e[1] ^ k) >> 9)
		e = vt->e[++vt->head % VT_N], e[0] = timer_now(), e[1] = k;
	else if ((e[1] + 1) & 511)
		e[1]++;
}

// core 1 (emulate_video)
static uint32_t seq1;
static vid_field_t *f1;
static const uint8_t *win, *lp, *lp_last;
static long starts, imgs;		// VID_STARTs served; VID_REG_IMG writes (two a load)
static bool resetting;			// reset=: from RESET to s0's DMA on (no picture due: a RESET on a bottom has a field of DMA off)
// source=nes: core 1 on a bottom slot; the field it plays (seq1 counts slots, two a field); VID_STARTs served on a
// bottom (a RESET's: the tag's step follows); a VID_START the last $D5F4 or $D5F2 write; the newest top entered, the
// tops entered again (underruns: ns_reps must say as many); the 6502's WSYNC writes since its field's start
#define BOT		(ses && (f1 - vid_ring) & 1)
#define FLD		(ses ? vfield[f1 - vid_ring] : seq1)
static long rb, last_top = -1, reps, wsn;
static bool after_start;
static const char *fault = "";
static long fault_at = 100, fault_line = 0, fault_frame = -1, fault_frame_line;
static long since_write = 99;	// bus cycles (the CPU's, ANTIC's) since the last clock or field write
static bool wsync_w;			// that write the WSYNC write (ANTIC's playfield after it: a display line can't help it)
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
	lp = vid_img;
	lp_last = lp;
}
static void core1_write(uint8_t addr, uint8_t data)
{
	if (addr == VID_REG_IMG) {		// the image's page (the data) at $D5xx
		lp = vid_img + ((data & 1) << 8);
		lp_last = lp;
		since_write = 0, wsync_w = false;
		imgs++;
	} else if (addr == VID_REG_FIELD) {
		if (ses && (BOT ? fault_now("missend") : fault_now("missplit")))
			return;		// (fault=missplit: the split's write unseen; missend: the field end's)
		for (int n = ses && !BOT && fault_now("dupsplit") ? 2 : 1; n--; )	// (fault=dupsplit: counted twice)
			if (seq1 + 1 < vid_ready) {
				vid_seq = ++seq1;
				f1 = f1->next;
				win = f1->win;
			} else
				vid_underruns++;
		stamp[seq1 % MAXF] = f1->t = timer_now();
		lp = f1->code;
		lp_last = lp + f1->lines * VID_STRIDE;
		since_write = 0, wsync_w = false;
		if (ses && !BOT && (long)FLD <= last_top)
			reps++;		// (a top entered again: core 0 late, the field played again)
		else if (ses && !BOT)
			last_top = FLD;
		after_start = false;
	} else if (addr == VID_REG_START) {
		if (fault_now("missstart"))
			return;
		vid_mstd = 0x80 | data;
		if (seq1 < vid_ready) {
			win = f1->win;
			lp = f1->code;
			lp_last = lp + f1->lines * VID_STRIDE;
			starts++;
			rb += BOT;				// (on a bottom: the tag's step, a field of DMA off, then the top's VID_START)
			after_start = true;
			if (ses && !BOT && (long)FLD > last_top)
				last_top = FLD;
		}
	} else if (addr == VID_REG_STOP)
		vid_stop_req = 1;
	else if (addr == VID_REG_QUIT)
		vid_quit_req = 1;
	else if (addr >= VID_REG_IN && addr < VID_REG_IN + RAW_REGS)
		since_write = 0, wsync_w = false;		// (nplayer's record: core 1 keeps none, the trace below passes them on; the three bus cycles after each checked all the same)
	if (addr != VID_REG_FIELD && addr != VID_REG_QUIT)
		vt_push(0x1500 | addr | data << 13);	// VT: every write but a field's (and QUIT's: the loop's end), after its work
}
// the WSYNC write on the bus (A0-A12 $140A, a write, no CCTL/S4/S5): the next record
static void core1_wsync(void)
{
	since_write = 0, wsync_w = true;
	wsn++;
	if (fault_now("dropclock"))
		return;
	if (lp != lp_last)
		lp += VID_STRIDE;
	if (fault_now("dupclock") && lp != lp_last)
		lp += VID_STRIDE;
}

// core 0 (video_open + video_run), as steps: it returns where the real one
// would __wfe()
static FILE *fp;
static vid_stream_t *vs;
static uint32_t vid_pic_seq;
static int vid_cur, stopping;
static uint8_t last_sample;
static uint8_t map_colbk[VID_ROWS];
static int waiting_pic;		// a new picture decoded, waiting for its windows
static uint8_t wait_audio[VID_LINES];
static int rd(void *c, void *b, uint32_t n) { return (int)fread(b, 1, n, (FILE *)c); }
static int sk(void *c, uint32_t o) { return fseek((FILE *)c, o, SEEK_SET); }

static void core0_open(const char *path)	// (source=nes: NULL, no stream)
{
	for (int w = 0; w < 4; w++)
		vid_win[w] = &cart_ram[w * VID_WIN_SIZE];
	vid_ring = (vid_field_t *)&cart_ram[4 * VID_WIN_SIZE];
	if (path) {
		fp = fopen(path, "rb");
		if (!fp) { perror(path); exit(2); }
		size_t at = (4 * VID_WIN_SIZE + VID_RING * sizeof(vid_field_t) + 3) & ~3u;
		vs = (vid_stream_t *)&cart_ram[at];
		memset(vs, 0, sizeof(*vs));
		vs->read = rd; vs->seek = sk; vs->ctx = fp;
		uint8_t audio[VID_LINES];
		int r = vid_stream_open(vs);
		if (r == 0) r = vid_stream_next(vs, audio, 1);
		if (r != 1 || vid_stream_open(vs)) { printf("open: %d\n", r); exit(2); }
	}
	for (int w = 0; w < 4; w++) {
		memset(vid_win[w], 0, VID_WIN_SIZE);
		memcpy(vid_win[w] + (PL(BASE) - 0xA000), vid_bin, PL(LEN));
	}
	for (int i = 0; i < VID_RING; i++) vid_ring[i].next = &vid_ring[(i + 1) % VID_RING];
	vid_ring[0].win = vid_win[0];
	vid_seq = 0; vid_ready = 0; vid_pic_seq = 0; vid_cur = 0;
}

static uint32_t step_lo = UINT32_MAX, step_hi;
static void core0_step(int budget)
{
	uint8_t audio[VID_LINES];
	while (budget-- > 0 && !vid_quit_req) {
		if (!vid_mstd)
			return;
		int lines = vid_mstd & VID_M_PAL_ANTIC ? VID_LINES_PAL : VID_LINES_NTSC;
		const uint8_t *map = vs->hdr.pal == !(vid_mstd & VID_M_NTSC_GTIA) ? NULL : vid_colortab[vs->hdr.pal];
		const uint8_t *colbk = map ? map_colbk : vs->payload + VID_SCREEN_BYTES;
		if (stopping == 0 && vid_stop_req)
			stopping = 1;
		bool apac = vs->hdr.mode == VID_MODE_APAC, swap = apac & vid_ready;
		if (vid_ready >= vid_seq + VID_RING || stopping == 2)
			return;
		vid_field_t *f = &vid_ring[vid_ready % VID_RING];
		if (stopping == 1 && !waiting_pic) {
			vid_fade_audio(audio, last_sample, lines);
			vid_build_field(f, lines, colbk, audio, VID_PRIOR_LUM, apac, swap, true);
			f->win = vid_win[vid_cur * 2 + swap];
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
				if (vid_seq < vid_pic_seq) {		// the real one: __wfe() until core 1 gets there
					waiting_pic = 1;
					memcpy(wait_audio, audio, VID_LINES);
					return;
				}
				waiting_pic = 0;
				vid_cur ^= 1;
				if (!apac)
					vid_fill_grey(vid_win[vid_cur * 2], map_colbk, vs->payload, map);
				else {
					vid_fill_screen(vid_win[vid_cur * 2], vid_win[vid_cur * 2 + 1], vs->payload, map);
					if (map)
						vid_map_colbk(map_colbk, vs->payload + VID_SCREEN_BYTES, map);
				}
				vid_pic_seq = vid_ready;
			}
			if (!vid_ready)
				vid_fade_in(audio, lines);
			vid_build_field(f, lines, colbk, audio, VID_PRIOR_LUM, apac, swap, false);
			f->win = vid_win[vid_cur * 2 + swap];
			last_sample = audio[lines - 1];
		}
		__sync_synchronize();
		vid_ready++;
	}
}

// source=nes: core 0 is the emulator, as session.c's game_run, the session's field loop the cart's own
// (session.h, over the names above); where the cart's core 0 waits it runs the Atari a scan line
static void atari_line(void);
#define __wfe()		atari_line()
#define __dmb()		((void)0)
#define timer_hw	(&(struct { uint32_t timerawl; }){ timer_now() })	// TIMERAWL: the modelled timer
#define xip_ctrl_hw	(&(struct { uint32_t ctr_hit, ctr_acc; }){ 0, 0 })	// XIP_CTRL's counters: no flash cache, zeros
static uint8_t vid_in[RAW_REGS];
#include "session.h"
static uint8_t lv[VID_LINES];		// this frame's levels so far
static int32_t lvm;					// (nes_level's mean, the model's own)
static bool rise = true;			// the next field up from silence: the first, the first after a pause
static int nlv;
static uint32_t npic;				// pictures delivered: the next one's lines go to xp[npic & 7]
static long nframes, heap, loud;	// nes_frame's calls; nes_alloc's bytes; frames with sound
static uint8_t in_val[RAW_REGS], in_sk = 0xFF;	// the record as the 6502 last read it (ns_open's idle till then; SKSTAT
												// in in_sk till the KBCODE read after it, as vpad_in)
static long in_seq = -1, age_lo = 99, age_hi;	// the field core 1 played as the 6502 last wrote them (-1: not yet); fields
									// from it to the one the frame that takes them makes, fewest and most
static long st_seq = -1, st_lo = 99, st_hi;	// ... the sticks' the same (st_seq: the field core 1 played at the last)
// enc=, enc2= (Task E4): a port's encoder, its lines into PORTA's nibble at each instruction (atari_step): kind 't' a
// CX22 trak-ball in its trak-ball mode (v: X, Y counts a second, + right, down), 'd' a CX20 (v[0]: changes a second, +
// clockwise); rev the frame it reverses at (-1 never: the time mirrored from trev, the time then); the model: the
// trak-ball's direction lines as its 4013 latched them, its motion lines, the CX20's position g; cnt its counts (x, y),
// signed, every rising edge (a CX20's change) since the start. The checks (nes_frame): on, the port's device the
// encoder's at the last frame, at speed sp; base, last the counts then, sum the dx (dy) since; nf frames checked,
// worst the largest |sum - counts| at sp 0
static struct enc_s { char kind; double v[2]; long rev; double trev; int dir[2], mot[2]; long g, cnt[2];
	bool on; int sp; long base[2], last[2], sum[2], nf, worst; const char *arg; } enc[2] = {{.rev = -1, .trev = -1}, {.rev = -1, .trev = -1}};
// set=: the setting keys, each down 10 frames from frame 30 (KBCODE, CONTROL bit 7: port 2's), and what each sets as
// the HRM's key table has them (j, t, d a port's device 0-2, 1-8 its speed 7-0; -1 the other); source=gb, a26: the core's
// keys, -1 both
static struct { uint8_t code; int8_t dev, sp; } set_k[16];
static int set_n;
static long set_at = 30;			// (set=KEYS@FRAME)
static void set_state(long f, int q, int *dev, int *sp)		// port q's device and speed after the keys down by frame f
{
	*dev = *sp = 0;
	for (int i = 0; i < set_n && set_at + 10 * i <= f; i++)
		if (set_k[i].code >> 7 == q) {
			if (set_k[i].dev >= 0) *dev = set_k[i].dev;
			if (set_k[i].sp >= 0) *sp = set_k[i].sp;
		}
}
static int swaps(long f)			// the S presses by frame f, odd: the ports changed over
{
	int z = 0;
	for (int i = 0; i < set_n && set_at + 10 * i <= f; i++)
		z += set_k[i].code == 0x3E;
	return z & 1;
}
static uint8_t kpad[2];				// key='s NES buttons, pad 1's and pad 2's (none: key, esc, p)
static uint8_t kc;					// key='s code where a core gets it as a key of its own, once a press (cv.key): key=key, space; 0 none
static bool kz, held;				// key=key: its KBCODE ($17) must reach the session's inputs; held: key='s key also down from the start to frame 60
static long key_at;					// FRAMES: key='s key down for 10 frames
static int kx, joy;					// key=joy3, joy3b: port 1, 2 (+1), its button 3 must reach ns_pad's x bit 1; a Joy2B+ in port p: bit p
static long key_on;					// NES frames whose pads had key='s buttons (key=key: whose inputs had $17)
static long esc_at, stop_frame = -1;	// ESC down from frame esc_at for 10; the frame the session made the stop's fade in
static uint32_t xmade, paused;		// the fields whose picture and sound are set (xpic, xs); those a pause made
static long pauses, pz_from = -1, pz_to = -1;	// the pauses; the first's frames: its first field made, nes_frame back after it
static bool in_pause;
// the fields ns_frame made past its frame's own (that one nes_frame sets): the stop's fade (its last record without
// the marker) or a pause's, the same picture, the sound faded to 0 over the first from where the field before ended,
// then none (vid_fade_audio's rule: from 0 the second time); the fade's levels are checked as such (block_write)
// Each field published: its pair's slots named (vfield), the display list in all eight views nes_dlist's (ANTIC reads
// a top's at line 8, a bottom's from line 200: a wrong one would pass the parse); source=gb, a26: the picture's own list, in its
// two views
static uint32_t vmade;
static long dl_bad;
static void made(void)
{
	for (uint8_t d[NES_DL_MAX]; vmade < ns_n; vmade++) {
		vfield[(vmade & 1) * 2] = vfield[(vmade & 1) * 2 + 1] = vmade;
		int p = npic & 7, i = cvm ? xc[p].win = vid_cur : 0, e = cvm ? i + 1 : 4, n = cvm ? cv_dlist(d, xc[p].y0, xc[p].ny) : nes_dlist(d, mpal), bad = 0;
		for (; i < e; i++)
			bad |= memcmp(vid_win[i] + NES_DL_AT, d, n) || memcmp(ns_bot[i] + NES_DL_AT, d, n);
		if (bad)
			dl_bad++, err("field %u published: a view's display list isn't %s's", vmade, cvm ? "cv_dlist" : "nes_dlist");
	}
	for (; xmade < ns_n; xmade++) {
		xpic[xmade & 7] = xpic[(xmade - 1) & 7];
		for (int c = 0; c < 2; c++)
			vid_fade_audio(xs[c][xmade & 7], xs[c][(xmade - 1) & 7][LN - 1], (int)LN);
		if (!NS_TOP(xmade)[1].code[(LN - NES_SPLIT - 1) * VID_STRIDE + 7]) {	// (the bottom's last record)
			if (frames < esc_at)
				err("stopped before ESC");
			stop_frame = frames, fade_seq = xmade;
		} else {
			paused++;
			if (!in_pause && pauses++ == 0)
				pz_from = frames;
			in_pause = true;
		}
	}
}
// the emulator's ends (nes_video.h): session.c's, each noting what it was given for the checks
void *nes_alloc(unsigned n) { heap += n; return calloc(1, n); }
static uint8_t views;				// the views this picture's lines came in so far: 1 the normal one, 2 the zoomed; a black line's 0: it is the same in both
static long zpics;					// zoomed pictures
static int lit(const uint16_t *px)
{
	int v = 0;
	for (int x = 0; x < 256; x++)
		v |= px[x] & 15;
	return v != 0;
}
void nes_line(int y, const uint16_t *px)
{
	views |= lit(px);
	nes_pack(px, xp[npic & 7] + y * VID_LINE_BYTES, xb[npic & 7] + y * VID_LINE_BYTES);		// (by NES line)
	ns_line(y, px, nes_pack);
}
void nes_line2(int y, const uint16_t *px)
{
	views |= lit(px) << 1;
	nes_pack2(px, xp[npic & 7] + y * VID_LINE_BYTES, xb[npic & 7] + y * VID_LINE_BYTES);
	ns_line(y, px, nes_pack2);
}
static int view(long f)				// the view the Z presses by frame f leave, as views has it (key=key: held from frame 0, down again at FRAMES)
{
	int z = kz * ((held && f >= 0) + (f >= key_at));
	for (int i = 0; i < set_n && set_at + 10 * i <= f; i++)
		z += set_k[i].code == 0x17;
	return 1 << (z & 1);
}
void nes_mark(int part) { ns_mark(part); }
void nes_sound(int raw)
{
	if (!nframes)		// frame 0 full scale, to the checks and the session alike: a game's first frame is silent, vid_fade_in's ramp would never show
		raw = NES_RAW_FULL;
	if (nlv < VID_LINES)
		lv[nlv++] = nes_level(&lvm, raw);
	ns_sound(raw);
}
static int frame(uint8_t pad[2], int drawn)		// every machine's
{
	for (uint32_t t = timer_now(); timer_now() - t < (uint32_t)slow; )	// slow=: the producer's frame that much longer
		atari_line();
	uint32_t n = ns_n;			// the field this frame makes (a stop's fade or a pause's after it: made())
	int s = 0, nk = cvm ? cv.k : nlv;
	for (int c = 0; c <= (cvm == CV_VCS); c++)
		for (long k = 0; k < LN; k++) {
			const uint8_t *a = cvm ? cv.snd[c] : lv;
			int v = k < nk ? a[k] : nk ? a[nk - 1] : 0;
			xs[c][n & 7][k] = (uint8_t)(rise ? v * k / (LN - 1) : v);
			s |= v;
		}
	rise = false;
	loud += s != 0;
	xpic[n & 7] = npic - !drawn;
	xmade = n + 1;
	nlv = 0;
	if (nes && drawn) {			// the picture whole in one view, the keys'
		if (views && views != view(frames - 5) && views != view(frames))
			err("%s frame %ld: the picture's views %d, the keys' %d or by now %d", who, nframes, views, view(frames - 5), view(frames));
		zpics += views == 2, views = 0;
	}
	int r = ns_frame(cvm, pad, drawn);
	made();
	if (in_pause && !r) {		// (the press that ended it: the emulator on)
		if (pauses == 1)
			pz_to = frames;
		in_pause = false, rise = true;
	}
	if (ns_n == n && !vid_quit_req)		// (QUIT with no stop: none)
		err("%s frame %ld made no field", who, nframes);
	// what the session took from the trace: the record as the 6502 last read it, both ports scanned of it (the model's
	// own, one scan a frame as the session's: their seen bits carried), the NES's pads through vpad_nes; with no
	// Joy2B+ no x bit ever (a plain stick: 228, never B from the pots); key='s there
	static vpad_t mp[2];
	if (!r) {
		uint8_t rec[RAW_REGS];
		memcpy(rec, in_val, RAW_REGS);
		if (mp[0].sw != ns_pad[0].sw)	// (S: within 3 frames of the press, the ports' lines and seen bits with it)
			vpad_set(0x3E, mp);
		if (mp[0].sw != swaps(frames) && mp[0].sw != swaps(frames - 3))
			err("%s frame %ld: the ports changed over %d", who, nframes, mp[0].sw);
		if (mp[0].sw)
			vpad_ports(rec);
		for (int q = 0; q < 2; q++)		// (the session's devices and speeds: checked on their own below)
			mp[q].dev = ns_pad[q].dev, mp[q].sp = ns_pad[q].sp;
		vpad_scan(rec, vpad_irq.n, mp);
		uint8_t w[2] = {vpad_core(&mp[0], vpad_nes), vpad_core(&mp[1], vpad_nes)};
		if (cvm)		// (the Game Boy's from it, port 1's: A B Select Start, Right Left Up Down; the 2600's inputs are the record itself)
			w[0] = (w[0] & 15) | (w[0] & 0x80) >> 3 | (w[0] & 0x40) >> 1 | (w[0] & 0x30) << 2, w[1] = 0, pad[0] = cv.pad;
		const uint8_t *in = cvm ? cv.raw : vid_in;
		if (memcmp(in, rec, RAW_REGS) || memcmp(ns_pad, mp, sizeof mp) || pad[0] != w[0]
				|| pad[1] != w[1] || (!joy && (mp[0].x | mp[1].x))) {
			char t[2][3 * RAW_REGS + 1];
			for (int i = 0; i < RAW_REGS; i++)
				sprintf(t[0] + 3 * i, " %02X", in[i]), sprintf(t[1] + 3 * i, " %02X", rec[i]);
			err("%s frame %ld: pads $%02X $%02X (x $%02X $%02X) of$%s, the 6502 read$%s (pads $%02X $%02X, x $%02X $%02X)", who, nframes,
				pad[0], pad[1], ns_pad[0].x, ns_pad[1].x, t[0], t[1], mp[0].b, mp[1].b, mp[0].x, mp[1].x);
		}
	}
	if (!r && in_seq >= 0) {	// a press in field in_seq is in the pads of the next frame, which makes field ns_n
		long a = (long)ns_n - in_seq;
		age_lo = a < age_lo ? a : age_lo, age_hi = a > age_hi ? a : age_hi;
	}
	if (!r && st_seq >= 0) {	// (the sticks')
		long a = (long)ns_n - st_seq;
		st_lo = a < st_lo ? a : st_lo, st_hi = a > st_hi ? a : st_hi;
	}
	for (int q = 0; q < 2 && !r; q++) {
		// set=: each port's device and speed the last key's within 3 frames of it, and kept (none: a stick, a step a count)
		int d0, s0, d1, s1;
		vpad_t *v = &ns_pad[q ^ ns_pad[0].sw];
		set_state(frames - 3, q, &d0, &s0), set_state(frames, q, &d1, &s1);
		if (!((v->dev == d0 && v->sp == s0) || (v->dev == d1 && v->sp == s1)))
			err("%s frame %ld: port %d's device %d, speed %d (the keys': %d, %d or by now %d, %d)", who, nframes, q + 1, v->dev, v->sp, d0, s0, d1, s1);
		// an encoder once its port's device is its own: at speed 0 the sum of dx (dy) the model's counts since within 1
		// (the decoder's last sample under a line old: an edge or none at either end; every edge seen, each level over
		// a line), at sp its dx within a count at either end of the frame's over 2^sp toward 0, its d-pad their signs
		// (2 or more: the + way alone, Right or Down; the - way, Left or Up); a CX20's dy 0
		struct enc_s *e = &enc[q];
		bool on = e->kind && v->dev == (e->kind == 't' ? 1 : 2);
		if (!on || !e->on || v->sp != e->sp) {		// (from here: the counts' baseline, the decoder set in this frame)
			e->on = on, e->sp = v->sp;
			for (int j = 0; j < 2; j++)
				e->base[j] = e->last[j] = e->cnt[j], e->sum[j] = 0;
			continue;
		}
		e->nf++;
		for (int j = 0; j < 2; j++) {
			long d = e->cnt[j] - e->last[j], dx = j ? v->dy : v->dx, w = 0;
			e->last[j] = e->cnt[j];
			if (e->kind == 'd' && j) {
				if (dx)
					err("%s frame %ld: port %d's CX20 dy %ld", who, nframes, q + 1, dx);
				continue;
			}
			if (!v->sp) {
				e->sum[j] += dx, w = labs(e->sum[j] - (e->cnt[j] - e->base[j]));
				e->worst = w > e->worst ? w : e->worst;
			} else
				for (long k = -1, ok = 0; k <= 1 && !ok; k++, w = !ok)
					ok = dx == (d + k < 0 ? -(-(d + k) >> v->sp) : (d + k) >> v->sp);
			unsigned b = v->b >> 4 & (j ? 3 : 12), pl = j ? 2 : 8, mi = j ? 1 : 4;
			if (w > (v->sp ? 0 : 1) || (!v->sp && ((d >= 2 && b != pl) || (d <= -2 && b != mi))))
				err("%s frame %ld: port %d's %c (%s) %s %ld (sum %ld), the model's %ld this frame (%ld since), its d-pad $%X", who, nframes, q + 1,
					j ? 'y' : 'x', e->arg, j ? "dy" : "dx", dx, e->sum[j], d, e->cnt[j] - e->base[j], b);
		}
	}
	key_on += !r && (kz ? vid_in[RAW_KBCODE] == 0x17 : kx ? ns_pad[kx - 1].x >> 1 & 1
		: (kpad[0] | kpad[1]) && (ns_pad[0].b & kpad[0]) == kpad[0] && (ns_pad[1].b & kpad[1]) == kpad[1]);	// (the NES's pads, checked above)
	for (int y = nes_y0; nes && drawn && y < nes_y0 + nes_ny; y++) {		// the pair the field shows: its lines as delivered, each in its view
		uint8_t **v = y < 192 ? vid_win : ns_bot;
		if (memcmp(v[vid_cur * 2] + NES_AT(y), xp[npic & 7] + y * VID_LINE_BYTES, VID_LINE_BYTES)
				|| memcmp(v[vid_cur * 2 + 1] + NES_AT(y), xb[npic & 7] + y * VID_LINE_BYTES, VID_LINE_BYTES)) {
			err("%s frame %ld: NES line %d isn't in its views", who, nframes, y);
			break;
		}
	}
	npic += drawn;
	if (drawn)			// (the next one's rows black till the core draws them)
		memset(xp[npic & 7], 0, sizeof *xp), memset(xb[npic & 7], 0, sizeof *xb);
	nframes++;
	return r;
}
int nes_frame(uint8_t pad[2], int drawn) { return frame(pad, drawn); }

// source=gb, a26: a picture's rows $A5 before the core draws it (tests/cores' rule): one drawn while it still shows is seen as
// stripes, a still picture or not. A row the core leaves out isn't: xp gets the stripes too (tests/gb and tests/vcs see that one)
static void stripes(void)
{
	for (int y = 0; y < CV_ROWS; y++)
		memset(cv_row(y), 0xA5, VID_LINE_BYTES);
}
// The core's frame: what it gave, noted for the checks (its rows as this side's own model of its keys and the machine has them; both
// channels' levels, frame 0's full scale); then what the session gives it for the next: the inputs and the pad (frame(), above), a key newly down
// once, its colours and lines 0, the machine, a picture that no field from the one core 1 plays on shows
static uint8_t zoom, grey = 2, nkeys;		// Z's, the brightness; the keys it got
int cv_frame(void)
{
	static const uint8_t greys[5][2] = {{2, 6}, {2, 8}, {4, 10}, {6, 10}, {8, 12}};
	uint8_t pad[2] = {0};
	int p = npic & 7, big = cvm == CV_VCS && nframes && mpal, y0 = cvm == CV_GB ? zoom ? 48 : 12 : big ? 0 : 8, ny = cvm == CV_GB ? zoom ? 144 : 216 : big ? 239 : 224;
	if (cv.y0 != y0 || cv.ny != ny || (cvm == CV_GB && cv.col[y0] != (0x0E000000u | greys[grey][1] << 16 | greys[grey][0] << 8)))
		err("%s frame %ld: %d rows from %d, the first's colours $%08X: %d from %d wanted, brightness %d", who, nframes, cv.ny, cv.y0, cv.col[cv.y0], ny, y0, grey);
	xc[p].y0 = cv.y0, xc[p].ny = cv.ny;
	memset(xc[p].col, 0, sizeof xc[p].col);
	for (int y = cv.y0; y < cv.y0 + cv.ny; y++)
		memcpy(xp[p] + y * VID_LINE_BYTES, cv_row(y), VID_LINE_BYTES), xc[p].col[y] = cv.col[y];
	if (!nframes)
		memset(cv.snd, cvm == CV_GB ? 60 : 15, sizeof cv.snd);
	if (frame(pad, 1))
		return 1;
	int i = (int)((cv.top - cart_ram) / VID_WIN_SIZE);
	uint32_t left = 0;
	for (int y = 0; y < CV_ROWS; y++)
		left |= cv.col[y];
	if (left || cv.k || cv.mach != (0x80 | mpal * VID_M_PAL_ANTIC | !gpal * VID_M_NTSC_GTIA) || cv.bot != ns_bot[i])
		err("%s frame %ld starts with %d sound lines, machine $%02X, colours left over $%08X, the bottom %d", who, nframes, cv.k, cv.mach, left, cv.bot == ns_bot[i]);
	for (uint32_t n = FLD; n < ns_n; n++)
		if (xc[xpic[n & 7] & 7].win == i)
			err("picture %d is given to the core while field %u shows it (core 1 plays field %u)", i, n, FLD);
	stripes();
	if (cv.key != 0xFF) {
		if (cv.key != (nkeys < set_n ? set_k[nkeys].code : kc ? kc : 0xFF))
			err("%s frame %ld: key %d given to the core is $%02X", who, nframes, nkeys + 1, cv.key);
		nkeys++, zoom ^= cv.key == 0x17;
		grey += cv.key == 0x0F ? grey < 4 : -(cv.key == 0x0E && grey);
	}
	return 0;
}

// ---------------- the Atari's side ----------------
static uint8_t ram[0x10000];
static int consol = 7, skstat = 0xFF, trig0 = 1, trig1 = 1;	// (trig1: port 2's fire)
static int porta = 0xFF, kbcode = 0x0C;	// the sticks (0 = pushed); POKEY's last key code: the menu's RETURN
static uint8_t gtia[32];				// GTIA's registers as last written ($D000-$D01F)
static uint16_t in_w;					// source=nes: the record's registers written since the field's end, a bit each ...
static long in_line = -1;				// ... the line of the last (one a line)
static int pg;							// ... POTGOs since (one a field, after the four pots)
// the pots (HRM 5.9, 14.4): POTGO starts a scan, a count each scan line (SKCTL 3, the slow scan); a line latches
// the count it charges in: a Joy2B+ line whose button is up at once (1, its first line), any other 228 at the scan's
// end (a button held, nothing there: a plain stick). Before the first POTGO the OS's last scan, final (main)
static uint8_t pot[4], pot_up = 15, jdown;	// the latched counts; latched since POTGO (bit i); Joy2B+ buttons down now
										// (bit 2p its button 2, 2p + 1 its button 3, port p)
static uint64_t potgo;					// the last POTGO's ncyc (0: none yet)
static bool cart_rd;					// the CPU's last read a cart read ($D5xx, the window)
static uint16_t lda_at;					// the last LDA abs's address and value (what an input register's write copies)
static uint8_t lda_v;
static uint8_t dmactl;
static uint16_t dlist;
static long prior_writes, late_wsync;
static int pw;							// source=nes: nplayer's PRIOR writes since the last VID_REG_FIELD or VID_REG_START
static long pblank;						// ... and the blank lines of GTIA 10 fields seen with its $81
static long line_addr[VID_LINES_PAL];	// each scan line's screen address (ANTIC), -1 none
static uint8_t dl_f[VID_LINES_PAL];		// each scan line's fetches (ANTIC): bit 0 an instruction (cycle 1), 1 an address (6, 7), 2 40 bytes
static bool dl_ok, must_show, quitting;	// this frame: the display list read, a picture due (from the first start to the player's quit); the quit run
static long shown, checked, hues;		// display lines shown (and checked against the file): this frame, in all; those of a mapped picture among them

static uint8_t cart_byte(uint16_t a) { return win[a - 0xA000]; }

// ANTIC: the display list from the cart, at line 8 of each frame, with its DMA on (DMACTL bit 5) and the list in
// the window: each line's fetches for dma() (the list's instruction, an LMS's or JVB's address, the playfield), with
// no list none but refresh. Checked when a picture is due: 3 x 8 blank lines, then 192 lines of mode F (with LMS),
// then JVB. Before the first start the window is the empty one; with DMA off ANTIC shows nothing (a frame that
// should show the picture and shows no line: an error at its end)
static vid_field_t *top8;	// source=nes: the slot core 1 began this frame's picture in
static long bot8;			// ... frames begun on a bottom slot (never, faults or not: a RESET's black fields have DMA off)
static void antic_frame(void)
{
	dl_ok = false;
	for (int l = 0; l < LN; l++)
		line_addr[l] = -1, dl_f[l] = 0;
	must_show = starts && !quitting && !floated && !resetting;
	shown = 0;
	if (ses && must_show && dmactl & 0x20) {	// a field's lines from its top slot (tag 0), the NES's its window cur * 2 + (n & 1) (HIP)
		top8 = f1;
		if (BOT || f1->code[6])
			bot8++, err("field %u: the frame begins on a bottom view (slot %d)", FLD, (int)(f1 - vid_ring));
		else if (nes && (win != f1->win || ((win - cart_ram) / VID_WIN_SIZE & 1) != (FLD & 1)))
			err("field %u shows window %d", FLD, (int)((win - cart_ram) / VID_WIN_SIZE));
	}
	if (cvm)		// (each picture's own rows)
		pfirst = xc[xpic[FLD & 7] & 7].y0 + 8, prows = xc[xpic[FLD & 7] & 7].ny;
	bool chk = must_show && dmactl == 0x22;		// (the checks: a picture due; the fetches: whenever ANTIC reads a list)
	if (!(dmactl & 0x20) || dlist < 0xA000 || dlist >= 0xC000) {
		if (chk)
			err("display list at $%04X, not the cart's", dlist);
		return;
	}
	uint16_t pc = dlist, ctr = 0, top = dlist;
	long l = 8, jvb = -1;
	for (int n = 0; n < 300 && l < LN; n++) {
		uint8_t ins = cart_byte(pc++);
		dl_f[l] = 1;
		if ((ins & 0x0F) == 0) {
			l += ((ins >> 4) & 7) + 1;		// (a blank instruction's other lines fetch nothing)
		} else if ((ins & 0x0F) == 0x01) {
			if (ins != 0x41) { if (chk) err("display list: $%02X", ins); return; }
			dl_f[l] = 3, jvb = l;		// the JVB: its address, then nothing to vertical blank
			if (chk && (cart_byte(pc) | cart_byte(pc + 1) << 8) != top)		// the JVB: the list's own start
				err("display list: JVB to $%04X, the list starts at $%04X", cart_byte(pc) | cart_byte(pc + 1) << 8, top);
			break;
		} else if ((ins & 0x0F) == (cvm ? 0x0E : 0x0F)) {
			if (ins & 0x40) { ctr = cart_byte(pc) | cart_byte(pc + 1) << 8; pc += 2; dl_f[l] = 3; }
			dl_f[l] |= 4;
			line_addr[l++] = ctr;
			ctr = (ctr & 0xF000) | ((ctr + VID_LINE_BYTES) & 0x0FFF);	// (4K counter)
		} else { if (chk) err("display list: $%02X", ins); return; }
	}
	if (!chk)
		return;
	for (l = 0; l < LN; l++)
		if ((line_addr[l] >= 0) != (l >= pfirst && l < pfirst + prows)) {
			err("display list: scan line %ld %s", l, line_addr[l] >= 0 ? "shown" : "not shown");
			return;
		}
	if (ses && jvb != pfirst + prows)		// (NTSC 240, PAL 247: not a mode F line, HRM 4.6)
		err("display list: the JVB on scan line %ld", jvb);
	dl_ok = true;
}

// ANTIC's DMA for a display line: its 40 bytes must be the field's
static void antic_line(long l)
{
	if (!dl_ok || line_addr[l] < 0 || floated)
		return;
	const uint8_t *e = expect ? exp_pic(FLD) : NULL;
	int j = (int)(l - VID_FIRST), src = ses ? (int)l - 8 : j ^ (int)(seq1 & !fgrey);	// (a session: NES line, row l - 8)
	for (int i = 0; e && i < VID_LINE_BYTES; i++) {
		long a = (line_addr[l] & 0xF000) | ((line_addr[l] + i) & 0x0FFF);
		if (a < 0xA000 || a >= 0xC000 || cart_byte((uint16_t)a) != e[src * VID_LINE_BYTES + i]) {
			err("field %u, scan line %ld: byte %d at $%04lX isn't the picture's line %d", FLD, l, i, a, src);
			return;
		}
	}
	shown++;
	checked++;
	hues += e && fpal != gpal;
}

static void next_cycle(void)
{
	ncyc++;
	if (++cyc == 114) {
		cyc = 0;
		if (++line == LN) {
			if (must_show && !shown)
				err("field %u: no display line checked (DMACTL $%02X)", FLD, dmactl);
			line = 0;
			frames++;
		}
		if (line == 8)
			antic_frame();
		if (ses && line == NES_SPLIT && dl_ok && (f1 != top8 + 1 || win != ns_bot[(top8->win - cart_ram) / VID_WIN_SIZE]))
			err("field %u: scan line %d not from its bottom view (slot %d)", FLD, NES_SPLIT, (int)(f1 - vid_ring));	// (the split: NES 191 top, 192 bottom)
		antic_line(line);
		if (nes && line && line < LN - 1 && must_show && !quitting && !resetting && !floated) {	// nplayer: the field's PRIOR, blank lines too
			if (gtia[0x1B] != (FLD & 1 ? 0x81 : 0x41))
				err("field %u, line %ld: PRIOR $%02X, not the field's", FLD, line, gtia[0x1B]);
			else
				pblank += FLD & 1 && (line < pfirst || line >= pfirst + prows);
		}
	}
	if (float_f >= 0 && !floated && frames == float_f && line == float_l && cyc == float_c) {
		floated = true; cart = C_FLOAT; float_frame = frames; errs_at_float = errors; float_ncyc = ncyc;
	} else if (floatcyc && floated && cart == C_FLOAT && ncyc >= float_ncyc + floatcyc) {
		cart = C_VIDEO; floated = false; ret_frame = frames;	// (the checks again: errors only in the float's frame and the next)
	} else if (!floatcyc && floated && cart == C_FLOAT && frames == float_frame + float_n && line == float_l && cyc == float_c) {
		ret_frame = frames;
		if (ret_to == C_MENU) menu_init(); else cart = ret_to;
	}
}
// ANTIC's cycle: 2 a fetch from the window (the list's instruction at 1, an LMS's or JVB's address at 6 and 7, 40
// playfield bytes at 26-104 even, source=gb and a26 20-98, the core's RTL's: antic_frame's list), 1 refresh (25-57, every 4: not the
// cart's), 0 the CPU's
static int dma(long l, long c)
{
	if (cart == C_FLOAT && fdma)
		return (rnd8() & 3) != 0;			// ANTIC on a garbage list: 3 cycles in 4 (any)
	long f = cvm ? 20 : 26;
	if ((c == 1 && dl_f[l] & 1) || ((c == 6 || c == 7) && dl_f[l] & 2) || (dl_f[l] & 4 && c >= f && c < f + 80 && !(c & 1)))
		return 2;
	return c >= 25 && c <= 57 && ((c - 25) & 3) == 0;
}
static long aline, acyc;	// the CPU's last bus cycle: its scan line and cycle
static void tick(void)		// one CPU cycle, after ANTIC's (each a bus cycle: since_write; a window fetch in the 3 after a $D5xx write
{							// the cart works on is core 1's time taken, as a CPU read's is; vsim's RESET skips the OS's own screen)
	for (;;) {
		int d = dma(line, cyc);
		aline = line;
		acyc = cyc;
		next_cycle();
		if (!d) break;
		if (d == 2 && since_write < 3 && !wsync_w && cart == C_VIDEO && !resetting)
			err("ANTIC's fetch at line %ld cycle %ld %ld bus cycles after a write the cart works on", aline, acyc, since_write);
		since_write++;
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
static long block_of(void) { return lp >= f1->code && lp <= lp_last ? (lp - f1->code) / VID_STRIDE + (BOT ? NES_SPLIT : -1) : -1; }	// the step whose
	// WSYNC moved the cart here (source=nes: a bottom's record j is its field's NES_SPLIT + 1 + j)
// a step's bytes to its last write (AUDC4): vplayer's 13 instructions, 39; nplayer's 11, 33 (no PRIOR, COLBK; the
// stick's ldy/sty)
static bool in_step(uint16_t p) { int n = nes ? 33 : 39; return (p >= PL(STEPA) && p < PL(STEPA) + n) || (p >= PL(STEPB) && p < PL(STEPB) + n) || (p >= PL(STEP) && p < PL(STEP) + n); }
static void block_write(uint16_t a, uint8_t v)
{
	long k = block_of();
	if (k < 0) { err("a step's write to $%04X outside a field's records", a); return; }
	if (nes && (a == 0xD01B || a == 0xD01A)) { err("block %ld writes $%04X: nplayer's steps write AUDC1-4 alone", k, a); return; }
	if ((a == 0xD01B || a == 0xD01A || a == 0xD201) && acyc != (nes ? (k == NES_SPLIT ? 2 : 108) : a == 0xD01B ? 108 : a == 0xD01A ? 112 : 2 + !!dma(aline, 1)))
		err("block %ld writes $%04X at cycle %ld (PRIOR, COLBK, AUDC1: 108, 112, 116; nplayer's AUDC1: 108, the split step's 2)", k, a, acyc);
	if (nes && a == 0xD201 && k != (acyc > 100 ? (aline + 1) % LN : aline))		// (the line it lands before: the split's at its line's 5)
		err("block %ld's AUDC1 lands before line %ld", k, acyc > 100 ? (aline + 1) % LN : aline);
	if (a == 0xD01B || a == 0xD01A) {
		// the line it lands before: the line's end (cycle 100 on: overscan, ANTIC's blank from 111) and 0-~20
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
		int j = (int)(k - VID_FIRST), src = j ^ (int)(seq1 & !fgrey);
		bool pic = j >= 0 && j < VID_ROWS;
		uint8_t want = a == 0xD01B ? (!pic ? 0x41 : (src & 1) && !fgrey ? 0xC1 : 0x41)	// GTIA 9, 11
			: pic ? exp_pic(seq1)[VID_SCREEN_BYTES + src] : 0;
		if (v != want)
			err("field %u, line %ld: %s $%02X, the picture's line %d wants $%02X", seq1, k, reg, v, src, want);
		return;
	}
	int voice = a == 0xD201 ? 0 : a == 0xD203 ? 1 : a == 0xD205 ? 2 : a == 0xD207 ? 3 : -1;
	if (voice < 0) { err("a block writes $%04X", a); return; }
	audc[voice] = v;
	if (voice != 3)
		return;
	int level = 0;
	for (int i = 0; i < 4; i++) {
		if ((audc[i] & 0xF0) != 0x10)
			err("field %u, line %ld: AUDC%d $%02X isn't volume only", FLD, k, i + 1, audc[i]);
		level += audc[i] & 15;
	}
	if (FLD == fade_seq) {			// the fade: down to 0 by its last line
		if (level > fade_level)
			err("the fade's level goes up at line %ld", k);
		if (nes && !k && level != xs[0][(FLD - 1) & 7][LN - 1])	// (source=nes: from where the field before ended)
			err("the fade starts at %d, the field before ends at %d", level, xs[0][(FLD - 1) & 7][LN - 1]);
		fade_level = level;
		if (k == LN - 1)
			fade_done = level == 0;
	} else if (expect) {
		int want = exp_snd(FLD, k);
		if (level != want)
			err("field %u, line %ld: sound level %d, the file's sound wants %d", FLD, k, level, want);
	} else if (seq1 == 0 && k == 0 && level)
		err("the first field starts at level %d, not from silence", level);
}

// source=gb, a26: a step's write to register i of the six (a record's +i, cvideo.h's table), for scan line l: the value the field's
// row l - 8 or its sound's line l gives; on a picture's line on exactly the design's cycle (its section 2: all before the picture shows,
// 24), a blank line's colours outside 24-104. Lines 1 to LN-12 get all six, in order, the others (step) the last four, no line left out
static const uint16_t six[3][6] = {{0}, {0xD016, 0xD017, 0xD201, 0xD203, 0xD205, 0xD207}, {0xD016, 0xD017, 0xD018, 0xD01A, 0xD201, 0xD203}};
static long wl = -1, landed;	// the line of the last such write (-1: none since a VID_START); the lines that had theirs
static int wm;					// its registers so far, a bit each
static bool ram_pc(uint16_t p)	// the player's RAM: the image, cplayer's third piece at $0500
{
	return (p >= 0x0600 && p < PL(RAM_END)) || (cvm && p >= GP_L2RAM && p < GP_L2RAM + GP_L2END - GP_L2SRC);
}
static void reg_write(int i, uint8_t v)
{
	static const uint8_t at[3][6] = {{108, 112, 3, 11, 19, 47}, {108, 112, 3, 13, 23, 55}, {112, 3, 9, 17, 39, 65}};	// a line, with ANTIC's address, 200's
	int n = FLD & 7, vcs = cvm == CV_VCS, colour = i < (vcs ? 4 : 2);
	long l = acyc > 104 ? (aline + 1) % LN : aline;
	uint32_t c = l >= 8 && l < 8 + CV_ROWS ? xc[xpic[n] & 7].col[l - 8] : 0;
	uint8_t want = colour ? (uint8_t)(c >> (i + 1) % 4 * 8) : 0x10 | (vcs ? xs[i - 4][n][l] : (xs[0][n][l] + i - 2) >> 2);
	if (l != wl) {
		if (wl >= 0 && (l != (wl + 1) % LN || wm != (wl && wl < LN - 11 ? 0x3F : 0x3C)))
			err("field %u: line %ld had registers $%02X, then line %ld", FLD, wl, wm, l);
		landed += wl >= 0, wl = l, wm = 0;
	}
	if (v != want || wm >> i)
		err("field %u, line %ld: $%04X gets $%02X, $%02X wanted (registers so far $%02X)", FLD, l, six[cvm][i], v, want, wm);
	wm |= 1 << i;
	if (line_addr[l] >= 0 ? acyc != at[l == NES_SPLIT ? 2 : dl_f[l] >> 1 & 1][i] : colour && acyc >= 24 && acyc <= 104)
		err("field %u, line %ld: $%04X written at cycle %ld", FLD, l, six[cvm][i], acyc);
	if (FLD == fade_seq && l == LN - 1)
		fade_done = v == 0x10;
}

static uint8_t rd8(uint16_t a)
{
	tick();
	bool isc = (a >= 0xA000 && a < 0xC000) || (a & 0xFF00) == 0xD500;
	cart_rd = isc;
	if (isc && cart == C_VIDEO && since_write < 3)
		err("cart read $%04X %ld bus cycles after a write the cart works on", a, since_write);
	since_write++;
	if (isc && cart == C_FLOAT) return rnd8();
	if (isc && cart == C_SLED) return (a & 0xFF00) == 0xD500 && (a & 0xFF) >= 0xFD ? (uint8_t[]){ 0x4C, 0xC0, 0xBF }[(a & 0xFF) - 0xFD] : 0xEA;
	if (isc && cart == C_MENU) return (a & 0xFF00) == 0xD500 ? menu_d5[a & 0xFF] : 0xFF;	// (the menu's ROM: not read)
	if (a >= 0xA000 && a < 0xC000) return cart_byte(a);
	if ((a & 0xFF00) == 0xD500) {
		if (a == 0xD507)		// VT: the marker, the field in A8-A12, the byte the cart drove (a field's reads one entry)
			vt_push((seq1 & 31) << 8 | 7 | lp[7] << 13 | 1u << 23);
		return a == 0xD507 && frames == miss_f ? 0 : lp[a & 0xFF];	// (quit=: the marker missed)
	}
	if (a == 0xD40B) {		// VCOUNT: the next line's from cycle 111; on the last line's 131/156 ($83/$9C), from 112 0
		long n = aline + (acyc >= 111);
		return (uint8_t)((n == LN && acyc > 111 ? 0 : n) >> 1);
	}
	if (a == 0xD014) return gpal ? 0x01 : 0x0F;		// GTIA's PAL register
	if (a == 0xD20F) return (uint8_t)skstat;
	if (a == 0xD01F) return (uint8_t)consol;
	if (a == 0xD010) return (uint8_t)trig0;
	if (a == 0xD011) return (uint8_t)trig1;
	if (a == 0xD300) return (uint8_t)porta;
	if (a == 0xD209) return (uint8_t)kbcode;
	if ((a & 0xFFFC) == 0xD200) return pot[a & 3];		// POT0-3: the latched counts (a dummy read too: rinit's sta AUDC1,x)
	return ram[a];
}
// source=nes: a $D5xx write r as the video engine sees it. Those core 1 takes data or a step from (IMG, FIELD, START,
// the record): no cart read in the bus cycle before (sta abs,X's dummy read of its uncorrected address would be one).
// The split (VID_REG_FIELD from a top): in scan line 199 at cycle 108 (the hardware's 107/108), after its playfield,
// the 6502's 201st WSYNC write of the field; the field's checks run on. A RESET's tag step (VID_REG_FIELD from a
// bottom right after a VID_REG_START): in line LN-1, nothing of the field since. A field's end's tag step (from a
// bottom, no WSYNC write since a VID_REG_FIELD from a top: a split core 1 missed or counted twice), counted (ftags).
// A field's end (from a bottom) or start (VID_REG_START): rinit's registers still there, the field's ten inputs all
// written and POTGO once (or, at a VID_REG_START, none: rinit's, or RESET's), the end in line LN-1 after the field's
// LN WSYNC writes, the trace's entries since the last end 17 (18 with a VID_START; none counted across a
// VID_REG_IMG); an input register v: its own register's value (the LDA before it, the value it loaded), once a
// field, one a line, in a blank line, from RAM; the sticks (a step's VID_REG_IN: Task E4) PORTA's value (the LDY
// before it), one a line, by cycle 16 (the HRM's playfield from 20; line 200's at 16), from RAM, LN between two plain
// field ends; never a stop
static long splits, tags, ftags, tr_n, tr_bad, tr_starts, split_wsn = -1;
static long st_line = -1, st_n, st_ends, st_all;	// the sticks: the last write's line (in the run), writes since the last field end
static bool st_plain;								// (a plain one: no VID_START since), field ends checked, writes
static uint32_t tr_head;
static bool tr_on, tr_img;
static void np_write(uint8_t r, uint8_t v)
{
	static const uint8_t regs[14] = {0, 0, 0, 0, 0, 0, 2, 4, 6, 8, 10, 12, 14, 0};	// $D00D-$D01A: GRAFP0-3, GRAFM, COLPM0-3, COLPF0-3, COLBK
	static const uint8_t cregs[28] = {16, 208, 16, 208, 0x55, 0x55, 0x55, 0x55, 255, 255, 255, 255, 0x55, 255, 255, 255, 255, 0, 0, 0, 0, 0, 0x55, 0x55, 14, 0x55, 0, 1};
		// cplayer's, set once ($D000-$D01B): four black players, quad, over the border, COLPF2 $0E, COLBK 0, PRIOR 1; $55: not set by it
	static const uint16_t src[RAW_REGS] = {0xD300, 0xD010, 0xD011, 0xD01F, 0xD20F, 0xD209, 0xD200, 0xD201, 0xD202, 0xD203};	// vpad.h's RAW_*
	tr_starts += r == VID_REG_START, tr_img |= r == VID_REG_IMG;
	if (cart_rd && (r == VID_REG_IMG || r == VID_REG_FIELD || r == VID_REG_START || (r >= VID_REG_IN && r < VID_REG_IN + RAW_REGS)))
		err("a cart read right before $D5%02X (the bus cycle before the write) by $%04X", r, op_pc);
	if (r == VID_REG_FIELD && !BOT) {
		if (aline != NES_SPLIT - 1 || acyc != 108 || wsn != NES_SPLIT + 1)
			err("field %u: the split's VID_FIELD in line %ld cycle %ld after %ld WSYNC writes (199, 108, 201 wanted)", FLD, aline, acyc, wsn);
		splits++, split_wsn = wsn;
	} else if (r == VID_REG_FIELD && after_start) {
		if (aline != LN - 1 || in_w || pw || pg)
			err("field %u: the tag's VID_FIELD in line %ld, inputs $%03X, PRIOR %d, POTGO %d", FLD, aline, in_w, pw, pg);
		tags++, in_w = pw = pg = 0, wsn = 0, in_line = -1, st_n = 0, st_plain = false;
	} else if (r == VID_REG_FIELD && !wsn)		// (missend: the field end's tag step, core 1 left on the bottom's last record)
		ftags++;
	else if (r == VID_REG_FIELD || r == VID_REG_START) {
		if (r == VID_REG_FIELD && (aline != LN - 1 || wsn != LN))
			err("field %u: its end's VID_FIELD in line %ld after %ld WSYNC writes (%ld, %ld wanted)", FLD, aline, wsn, LN - 1, LN);
		ftags += r == VID_REG_FIELD && wsn == split_wsn;
		if (nes && r == VID_REG_FIELD && st_plain && st_n != LN)
			err("field %u: %ld stick writes since the field before's end, %ld wanted (one a line)", FLD, st_n, LN);
		st_ends += r == VID_REG_FIELD && st_plain, st_n = 0, st_plain = r == VID_REG_FIELD;
		if (r == VID_REG_FIELD && tr_on && !tr_img && !floated && vt->head - tr_head != 2u + tr_starts)
			tr_bad++, err("field %u: %u trace entries since the field before's end, %ld wanted", FLD, vt->head - tr_head, 2 + tr_starts);
		if (r == VID_REG_FIELD)
			tr_n += tr_on && !tr_img, tr_on = true, tr_head = vt->head, tr_starts = 0, tr_img = false;
		wsn = 0;
		for (int i = 0; cvm && i < 28; i++)
			if (gtia[i] != cregs[i] && cregs[i] != 0x55)
				err("field %u: $%04X is $%02X", FLD, 0xD000 + i, gtia[i]);
		if (r == VID_REG_START)
			wl = -1;
		if (nes && memcmp(gtia + 0x0D, regs, sizeof regs))
			err("field %u: GRAFP0-3, GRAFM, $D012-$D019, COLBK not 0, $00,$02,...,$0E, 0", FLD);
		if (in_w != 0x3FF && (in_w || r == VID_REG_FIELD))
			err("field %u: the inputs written $%03X of $3FF", FLD, in_w);
		if (r == VID_REG_FIELD ? pw != nes : pw > 1)		// (a VID_START: none since rinit, or one before a resync)
			err("field %u: PRIOR written %d times before VID_REG_%s", FLD, pw, r == VID_REG_FIELD ? "FIELD" : "START");
		if (r == VID_REG_FIELD ? pg != 1 : pg > 1)		// (a VID_START: none since rinit, or one before a resync)
			err("field %u: POTGO written %d times before VID_REG_%s", FLD, pg, r == VID_REG_FIELD ? "FIELD" : "START");
		in_w = pw = pg = 0, in_line = -1;
	} else if (nes && r == VID_REG_IN && in_step(op_pc)) {
		if (lda_at != 0xD300 || v != lda_v || frames * LN + aline == st_line || acyc > 16 || op_pc < 0x0600 || op_pc >= NP_RAM_END)
			err("the sticks: $D5%02X written $%02X from $%04X ($%02X) in line %ld at cycle %ld by $%04X: PORTA's, its value, one a line, by cycle 16, from RAM",
				r, v, lda_at, lda_v, aline, acyc, op_pc);
		st_line = frames * LN + aline, st_n++, st_all++, in_val[0] = lda_v, st_seq = FLD;
	} else if (r >= VID_REG_IN && r < VID_REG_IN + RAW_REGS) {
		int i = r - VID_REG_IN;
		if (lda_at != src[i] || v != lda_v || in_w >> i & 1 || aline == in_line || (aline >= pfirst && aline < pfirst + prows)
				|| !ram_pc(op_pc))
			err("$D5%02X written $%02X from $%04X ($%02X) in line %ld by $%04X: $%04X's, its value, once a field, one a line, in a blank line, from RAM",
				r, v, lda_at, lda_v, aline, op_pc, src[i]);
		in_w |= 1 << i, in_line = aline, in_seq = FLD;
		if (i == RAW_SKSTAT)
			in_sk = lda_v;
		else
			in_val[i] = lda_v;
		if (i == RAW_KBCODE)
			in_val[RAW_SKSTAT] = in_sk;
	} else if (r == VID_REG_STOP)
		err("a write to VID_REG_STOP");
}
static void wr8(uint16_t a, uint8_t v)
{
	tick();
	since_write++;
	bool seen = cart == C_VIDEO || (cart == C_FLOAT && ret_to == C_VIDEO);	// the video engine sees the bus
	if ((a & 0xFF00) == 0xD500) {
		if (seen) { if (ses) np_write(a & 0xFF, v); core1_write(a & 0xFF, v); if (vid_quit_req && cart == C_VIDEO) menu_init(); }
		else if (cart == C_SLED && a == 0xD5DF) menu_init();
		else if (cart == C_MENU) {
			menu_d5[a & 0xFF] = v;
			if (a == 0xD5DF && (menu_cmds++, v != PL(CMD_NOP))) serr("a menu command not the harmless one", v);
		}
		return;
	}
	if ((a & 0xFF00) == 0xD200 && muted && !(op_pc >= PL(GONE) && op_pc < PL(GONE) + 14))
		serr("POKEY written after the mute", a);
	if (a == 0xD20B) {		// POTGO: the pots' next scan; source=nes: nplayer's, once a field after its four pot writes, in a blank line, from RAM
		if (ses && ((in_w & 0x3C0) != (nes ? 0x3C0 : 0) || pg || (nes ? aline >= pfirst && aline < pfirst + prows : aline != 0) || !ram_pc(op_pc)))	// (cplayer's in line 0)
			err("POTGO in line %ld by $%04X (the pots written $%X, POTGO %d before): once a field, after the four pots, in a blank line, from RAM",
				aline, op_pc, in_w >> 6, pg);
		pg++, potgo = ncyc, pot_up = 0;
	}
	if (a == 0xD40A) {
		if (seen) core1_wsync();
		wsync();
		return;
	}
	if ((a == 0xD201 || a == 0xD203 || a == 0xD205 || a == 0xD207) && op_pc >= PL(GONE) && op_pc < PL(GONE) + 14 && !muted) {
		muted = true; mute_line = (frames - float_frame) * LN + line;
		muted_early = vid_stop_req == 0;			// (the mute before any key's fade: the marker missed)
	}
	int i = cvm && op_pc < PL(RINIT) ? 5 : -1;		// (cplayer's loops and step are all of its RAM below rinit)
	while (i >= 0 && six[cvm][i] != a)
		i--;
	if (cvm ? i >= 0 : in_step(op_pc)) {
		if (floated && !muted && (a & 0xFF00) == 0xD200) garbage_audc++;
		if (floated) { if (a == 0xD01B) prior_writes++; return; }	// (the data is anything now)
		if (cvm)
			reg_write(i, v);
		else
			block_write(a, v);
		return;
	}
	if (nes && a == 0xD01B && !quitting && !floated) {	// nplayer's PRIOR, once a field after step 0 (record 32's +0): line 0, the field's
		prior_writes++, pw++;
		if (aline || v != (FLD & 1 ? 0x81 : 0x41))
			err("field %u: PRIOR $%02X in line %ld, the field's in line 0 wanted", FLD, v, aline);
	}
	if (a == 0xD400) dmactl = v, resetting &= !v;		// (s0's: the picture due from the next frame)
	if (a == 0xD402) dlist = (dlist & 0xFF00) | v;
	if (a == 0xD403) dlist = (dlist & 0x00FF) | v << 8;
	if ((a & 0xFF00) == 0xD000) gtia[a & 31] = v;
	if (a < 0xC000) ram[a] = v;
}

// ---------------- a small 6502 (the opcodes the player uses) ----------------
static uint16_t pc;
static uint8_t A, X, Y, P_N, P_Z, P_C, P_V, S = 0xFF;
static bool inram;			// the PC has been in the RAM image: from there never anywhere else (RESET clears it)
static void nz(uint8_t v) { P_Z = v == 0; P_N = v >> 7; }
static uint16_t abs16(void) { uint16_t l = rd8(pc++); return l | rd8(pc++) << 8; }
static void branch(bool t) { int8_t o = (int8_t)rd8(pc++); if (t) { tick(); if ((pc ^ (pc + o)) & 0xFF00) tick(); pc += o; } }	// (+1 crossing a page)
static int step(void)
{
	op_pc = pc;
	quitting |= pc == PL(GONE);		// (the screen off: no picture from here)
	bool in_ram = ram_pc(pc);
	inram |= in_ram;
	if (!(in_ram || (!inram && ((pc >= PL(START) && pc < PL(LDR_END)) || (pc >= PL(LDR) && pc < PL(LDR) + PL(LDR_END) - PL(LDSRC)))))) {
		serr("PC out of the RAM player", pc);
		return -1;
	}
	uint8_t op = rd8(pc++), v;
	uint16_t a;
	switch (op) {
	case 0x78: tick(); break;								// SEI
	case 0xA6: X = rd8(rd8(pc++)); nz(X); break;			// LDX zp
	case 0x86: wr8(rd8(pc++), X); break;					// STX zp
	case 0xEC: v = rd8(abs16()); P_C = X >= v; nz(X - v); break;	// CPX abs
	case 0xE8: tick(); X++; nz(X); break;					// INX
	case 0x4A: tick(); P_C = A & 1; A >>= 1; nz(A); break;	// LSR A
	case 0x2A: tick(); v = A >> 7; A = (uint8_t)(A << 1 | P_C); P_C = v; nz(A); break;	// ROL A
	case 0x0A: tick(); P_C = A >> 7; A = (uint8_t)(A << 1); nz(A); break;	// ASL A
	case 0x8A: tick(); A = X; nz(A); break;					// TXA
	case 0xA9: A = rd8(pc++); nz(A); break;
	case 0xA2: X = rd8(pc++); nz(X); break;
	case 0xA0: Y = rd8(pc++); nz(Y); break;
	case 0xAD: lda_at = abs16(); A = lda_v = rd8(lda_at); nz(A); break;
	case 0xA1: v = rd8(pc++); rd8(v); a = rd8((uint8_t)(v + X)); a |= rd8((uint8_t)(v + X + 1)) << 8;	// LDA (zp,X): the pointer's reads in order
		if ((a & 0xFFFC) == 0xD200 && ncyc - potgo < 229 * 114)		// a real pot read (no dummy) within the scan's 228 lines
			err("POT%d read %llu lines after POTGO: still counting (HRM 5.9)", a & 3, (unsigned long long)((ncyc - potgo) / 114));
		lda_at = a; A = lda_v = rd8(a); nz(A); break;
	case 0x81: v = rd8(pc++); rd8(v); a = rd8((uint8_t)(v + X)); a |= rd8((uint8_t)(v + X + 1)) << 8; wr8(a, A); break;	// STA (zp,X)
	case 0x95: v = rd8(pc++); rd8(v); wr8((uint8_t)(v + X), A); break;	// STA zp,X
	case 0xA5: A = rd8(rd8(pc++)); nz(A); break;
	case 0xBD: a = abs16(); if ((a ^ (a + X)) & 0xFF00) tick(); A = rd8(a + X); nz(A); break;
	case 0xEA: tick(); break;								// NOP
	case 0x25: A &= rd8(rd8(pc++)); nz(A); break;			// AND zp
	case 0x69: { v = rd8(pc++); unsigned t = A + v + P_C; P_V = (~(A ^ v) & (A ^ t) & 0x80) != 0; P_C = t > 255; A = (uint8_t)t; nz(A); } break;	// ADC # (binary: CLD at start)
	case 0xD8: tick(); break;								// CLD
	case 0xDD: a = abs16(); if ((a ^ (a + X)) & 0xFF00) tick(); v = rd8(a + X); P_C = A >= v; nz(A - v); break;	// CMP abs,X
	case 0xAC: lda_at = abs16(); Y = lda_v = rd8(lda_at); nz(Y); break;	// LDY abs (the stick's read, checked as an LDA's)
	case 0xAE: X = rd8(abs16()); nz(X); break;				// LDX abs
	case 0x09: A |= rd8(pc++); nz(A); break;				// ORA #
	case 0xC6: a = rd8(pc++); v = rd8(a); wr8(a, v); v--; wr8(a, v); nz(v); break;	// DEC zp
	case 0x20: a = rd8(pc++); tick(); wr8(0x100 | S--, pc >> 8); wr8(0x100 | S--, pc & 0xFF); pc = a | rd8(pc) << 8; break;	// JSR
	case 0x60: tick(); tick(); a = rd8(0x100 | ++S); a |= rd8(0x100 | ++S) << 8; tick(); pc = a + 1; break;	// RTS
	case 0x8D: wr8(abs16(), A); break;
	case 0x8E: wr8(abs16(), X); break;
	case 0x8C: wr8(abs16(), Y); break;
	case 0x85: wr8(rd8(pc++), A); break;
	case 0x9D: a = abs16(); rd8((a & 0xFF00) | (uint8_t)(a + X)); wr8(a + X, A); break;	// STA abs,X: its 4th cycle reads the uncorrected address
	case 0x29: A &= rd8(pc++); nz(A); break;
	case 0x2D: A &= rd8(abs16()); nz(A); break;				// AND abs
	case 0x2C: v = rd8(abs16()); P_Z = (A & v) == 0; P_N = v >> 7; P_V = v >> 6 & 1; break;	// BIT abs
	case 0xE9: { v = rd8(pc++); unsigned t = A - v - !P_C; P_V = ((A ^ v) & (A ^ t) & 0x80) != 0; P_C = t < 256; A = (uint8_t)t; nz(A); } break;	// SBC # (binary)
	case 0xB8: tick(); P_V = 0; break;						// CLV
	case 0x70: branch(P_V); break;							// BVS
	case 0xC9: v = rd8(pc++); P_C = A >= v; nz(A - v); break;
	case 0xC5: v = rd8(rd8(pc++)); P_C = A >= v; nz(A - v); break;
	case 0xF0: branch(P_Z); break;
	case 0xD0: branch(!P_Z); break;
	case 0x90: branch(!P_C); break;							// BCC
	case 0x10: branch(!P_N); break;
	case 0x30: branch(P_N); break;							// BMI
	case 0xB0: branch(P_C); break;							// BCS
	case 0xCA: tick(); X--; nz(X); break;
	case 0x4C: pc = abs16(); if (pc == 0xE477) return 1; break;	// COLDSV: back to the menu
	default: err("opcode $%02X at $%04X", op, op_pc); return -1;
	}
	return 0;
}

// ---------------- the run ----------------
static const char *key = "option";
static bool keys_down(void) { return consol != 7 || (skstat & 0x0C) != 0x0C || trig0 == 0 || trig1 == 0; }
// a key down (the Atari's inputs, 0 down: HRM): a console key (CONSOL), SHIFT (SKSTAT bit 3), a keyboard key
// (SKSTAT bit 2 and its code, KBCODE, kept after it as POKEY keeps the last: Z, ESC, P), a trigger, a stick
// (PORTA bits 0-7), a Joy2B+'s button 2 or 3 (jdown: port 1's joy2, joy3, port 2's joy2b, joy3b; its pot line then
// never charges: 228 at the scan's end); false: no such key
static bool press(const char *k)
{
	static const char stick[8][7] = {"up", "down", "left", "right", "up2", "down2", "left2", "right2"};
	static const struct { char k[6]; uint8_t code; } kb[4] = {{"key", 0x17}, {"esc", 0x1C}, {"p", 0x0A}, {"space", 0x21}};
	if (!strcmp(k, "option")) consol &= 3;
	else if (!strcmp(k, "select")) consol &= 5;
	else if (!strcmp(k, "start")) consol &= 6;
	else if (!strcmp(k, "shift")) skstat &= 0xF7;
	else if (!strcmp(k, "fire")) trig0 = 0;
	else if (!strcmp(k, "fire2")) trig1 = 0;			// (port 2's)
	else if (!strncmp(k, "joy", 3) && (k[3] == '2' || k[3] == '3') && (!k[4] || (k[4] == 'b' && !k[5])))
		jdown |= 1 << ((k[4] == 'b') * 2 + k[3] - '2');
	else {
		for (int i = 0; i < 4; i++)
			if (!strcmp(k, kb[i].k))
				return skstat &= 0xFB, kbcode = kb[i].code, true;
		for (int i = 0; i < 8; i++)
			if (!strcmp(k, stick[i]))
				return porta &= ~(1 << i), true;
		return false;
	}
	return true;
}
// a session: the NES buttons a key must reach, pad 1's and pad 2's (vpad_t's b: A, B, Select, Start, Up, Down,
// Left, Right, bits 0-7; a Joy2B+'s button 2 B; its button 3 none: kx)
static const struct { char k[7]; uint8_t p[2]; } pk[16] = {{"up", {0x10, 0}}, {"down", {0x20, 0}}, {"left", {0x40, 0}},
	{"right", {0x80, 0}}, {"up2", {0, 0x10}}, {"down2", {0, 0x20}}, {"left2", {0, 0x40}}, {"right2", {0, 0x80}}, {"fire", {1, 0}},
	{"fire2", {0, 1}}, {"shift", {2, 0}}, {"start", {8, 8}}, {"select", {4, 4}}, {"space", {0, 2}}, {"joy2", {2, 0}}, {"joy2b", {0, 2}}};

// a 6502 instruction and the checks after it: 0, or the run's end (1 the OS's cold start, -1 stopped)
static long release, quit_frame = -1, back_frame = -1;	// (back: source=nes, nes_main returned)
static long reset_f = -1, reset_l, reset_at = -1;	// reset=: the frame and line asked for; the frame RESET came in
static long pause_f = -1;				// pause=: P down there for 100 frames, then up 20 and down 10 (the press that resumes)
static uint32_t reset_seq;				// the field it hit
static int atari_step(void)
{
	if (frames == reset_f && line >= reset_l && reset_at < 0) {		// RESET: the OS's warm start, as the 6502 sees it
		reset_at = frames; reset_seq = vid_seq; resetting = true; in_w = 0; pg = 0; in_line = -1;
		pc = PL(START); S = 0xF0; inram = false;
		if (line < NES_SPLIT)						// (hit before the split, the frame has no bottom view: the rest of its picture isn't due)
			dl_ok = must_show = false;
		memset(ram + 0x0600, 0xFF, 512);			// (the image must come again: $FF is no opcode here)
		if (cvm)
			memset(ram + GP_L2RAM, 0xFF, GP_L2END - GP_L2SRC);
		if (ses)
			memset(ram + (cvm ? GP_RD : NP_RD), 0xFF, 40);	// (and the record's pointers: rinit's rz copies them again)
		memset(gtia + (cvm ? 0 : 0x0D), 0x55, cvm ? 28 : 15);	// (and rinit write GRAFP0-3, GRAFM, $D012-$D019, COLBK again, s0 PRIOR; cplayer's all)
	}
	if (ses && (pc == PL(STEPB) ? line > 20 && line < 190 : cvm && pc == GP_L2RAM) && fault_now("slip"))
		for (int i = 0; i < 114; i++)		// fault=slip: the 6502 held a line in loop 1, cplayer's in loop 2 too (a line behind the beam from here)
			next_cycle();
	int r = step();
	if (r == 1 && keys_down())
		serr("the OS's cold start with a key down", 0);
	if (r == 1 && cart != C_MENU)
		serr("the OS's cold start with the menu not served (the bus floats, or the sled, or the video)", cart);
	if (r)
		return r;
	consol = 7; skstat = 0xFF; trig0 = trig1 = 1; porta = 0xFF; jdown = 0;		// every input up, then those down now
	if ((frames >= key_at && frames < release) || (held && frames < 60))
		press(key);
	if (ses && frames >= esc_at && frames < esc_at + 10)
		press("esc");
	if (pause_f >= 0 && ((frames >= pause_f && frames < pause_f + 100) || (frames >= pause_f + 120 && frames < pause_f + 130)))
		press("p");
	if (nes && frames >= 310 && frames < 320)
		sms ? (trig0 = 0) : (consol &= 6);		// (the game's start: button 1, fire; NES Start: START, the Atari's)
	if (frames >= set_at && (frames - set_at) / 10 < set_n)		// set=: a setting key down, 10 frames
		skstat &= 0xFB, kbcode = set_k[(frames - set_at) / 10].code;
	for (int q = 0; q < 2; q++) {		// enc=, enc2=: the encoders' lines now, from the beam's time (mirrored at rev)
		struct enc_s *e = &enc[q];
		if (!e->kind)
			continue;
		double t = ncyc * cyc_us * 1e-6;
		if (e->rev >= 0 && frames >= e->rev && e->trev < 0)
			e->trev = t;
		int back = e->trev >= 0;
		unsigned nib;
		if (back)
			t = 2 * e->trev - t;
		if (e->kind == 't') {		// the motion line frac(u) >= .5; at its rise the direction latched, a count
			for (int j = 0; j < 2; j++) {
				double u = e->v[j] * t;
				int m = u - floor(u) >= 0.5;
				if (m && !e->mot[j])
					e->dir[j] = (e->v[j] > 0) != back, e->cnt[j] += e->dir[j] ? 1 : -1;
				e->mot[j] = m;
			}
			nib = e->dir[0] | e->mot[0] << 1 | e->dir[1] << 2 | e->mot[1] << 3;
		} else {					// the Gray code at floor(R t): clockwise 00 10 11 01, y's lines 11
			long g = (long)floor(e->v[0] * t);
			e->cnt[0] += g - e->g, e->g = g;
			nib = 0xC | (unsigned)"\0\2\3\1"[g & 3];
		}
		porta = (porta & ~(0xF << 4 * q)) | nib << 4 * q;
	}
	if (pot_up != 15)		// the pots as the beam passes: a Joy2B+ line, its button up, latches its line's count (1 at least), any other 228 at the scan's end
		for (long i = 0, n = (long)((ncyc - potgo) / 114); i < 4; i++)
			if (!(pot_up >> i & 1) && ((joy >> i / 2 & 1 && !(jdown >> i & 1)) || n >= 228))
				pot[i] = (uint8_t)(n >= 228 ? 228 : n > 1 ? n : 1), pot_up |= 1 << i;
	if (vid_stop_req && stop_frame < 0) {		// (a video's VID_REG_STOP; nplayer has none: the session's stop, made())
		stop_frame = frames;
		if (frames < key_at)
			err("stopped before the key");
	}
	if (vid_quit_req && quit_frame < 0) {
		quit_frame = frames;
		if (keys_down())
			err("back to the menu with a key down");
	}
	if (frames > (ses ? esc_at : key_at) + 210) {
		err("didn't go back to the menu");
		return -1;
	}
	return 0;
}

// the cart's button (float=, at the OS's cold start): the 6502 in RAM all along, POKEY muted, the menu by itself
static const char *file;
static int float_end(int r)
{
	bool fok = r == 1 && safety == 0 && errs_at_float == 0 && floated && muted && ret_frame >= 0 && frames - ret_frame <= 8;
	printf("%s float from frame %ld line %ld cycle %ld for %ld fields, back as %s%s: %s; garbage AUDC writes before the mute %ld, "
		"the mute %ld lines after the float's start; COLDSV %ld fields after the return; menu commands %ld; safety failures %ld; "
		"data errors before the float %ld\n%s\n", file, float_f, float_l, float_c, float_n,
		ret_to == C_MENU ? "the menu" : ret_to == C_SLED ? "the reset sled" : "the video still playing", fdma ? " (random DMA in it)" : "",
		r == 1 ? "COLDSV" : "STOPPED", garbage_audc, mute_line - float_l, frames - ret_frame, menu_cmds, safety, errs_at_float, fok ? "PASS" : "FAIL");
	return !fok;
}

// a session: the run's report, at its end (atari_line). 0 if all of it holds
static int ses_end(int r)
{
	if (float_f >= 0)
		return float_end(r);
	uint32_t mean = ns_time.n ? ns_time.sum / ns_time.n : 0, parts = 0;
	bool busy = ns_time.n && mean >= (uint32_t)slow && mean < slow + 2 * 114 * cyc_us;
	// the split (nes_video.h): every counted frame drawn or not, the four parts before the waits its busy time to the
	// microsecond (ns_mark's laps cover it: here slow='s and the nothing the emulator takes), no misses (no cache)
	for (int d = 0; d < 2; d++)
		for (int k = NES_CPU; k < NES_WAIT; k++)
			parts += ns_time.s[d].sum[k];
	bool split = ns_time.s[0].n + ns_time.s[1].n == ns_time.n && parts == ns_time.sum
		&& !(ns_time.s[0].sum[NES_MISS] | ns_time.s[1].sum[NES_MISS]);
	bool back = back_frame >= 0 && back_frame <= quit_frame + 2;		// nes_main returned within two fields of the QUIT
	int rs = reset_f >= 0;		// reset=: a second start and load, the fields on from the one it hit, two frames without one
	// fault=: errors in its frame and the next only (dropclock, dupclock: core 1's record a line off, mended by the split
	// or the field's end; slip: the 6502 a line late, the split in line 200, the end in line 0, a resync: one start more,
	// sl); a RESET that found a bottom (rb): the tag's step and a field of DMA off, one start more. In every run: no
	// frame begun on a bottom view, the eight views' lists nes_dlist's, each field's 2 trace entries (3 with a
	// VID_START), core 1's repeats of a top (reps) what ns_reps says and /NESTIME.TXT has (vid_underruns, at QUIT)
	bool fok = !*fault ? errors == 0 : fault_frame >= 0 && (errors == 0 || (first_err >= fault_frame && last_err <= fault_frame + 1));
	long sl = !strcmp(fault, "slip") && fault_frame >= 0;
	// missplit, dupsplit, missend (the split's $D5F4 unseen or counted twice, the field end's unseen): the field's end
	// leaves core 1 on a bottom (its record 0, or its last), its tag check steps it once more, to a top, and a resync
	// follows (sp: one start more, one field end's tag step; ms: the missed split's field one trace entry short, the
	// others' none)
	long sp = (!strcmp(fault, "missplit") || !strcmp(fault, "dupsplit") || !strcmp(fault, "missend")) && fault_frame >= 0;
	long ms = !strcmp(fault, "missplit") && fault_frame >= 0;
	bool tok = !bot8 && !dl_bad && tr_n > 0 && tr_bad == ms && ftags == sp && reps == (long)ns_reps() && vid_underruns == ns_reps() && vid_ready == ns_n
		&& splits >= (long)(vid_seq >> 1) - 1;
	// key='s buttons in the pads (key=key: $17 in the inputs); the pauses: one a P press, its first field made 1 to 3
	// frames after it (seen at the next field's start, made at the one after), nes_frame back 0 to 2 after the press
	// that ends it (pause=: 120 frames on; key=p: none, ESC ends the session paused)
	bool kok = (!(kpad[0] | kpad[1] | kz | kx) || key_on > 0 || miss_f >= 0) && (cvm || view(esc_at - 60) == 1 || zpics);
	long pp = pause_f >= 0 ? pause_f : key_at;
	bool pok = pauses == (pause_f >= 0 || !strcmp(key, "p")) && (!pauses || (pz_from > pp && pz_from <= pp + 3
		&& (pause_f >= 0 ? pz_to >= pp + 120 && pz_to <= pp + 122 : pz_to < 0)));
	// a press in the pads of the frame whose field is 2 or 3 after the one the 6502 wrote it in (ns_frame's wait: the
	// field it makes the next core 1 plays), slow or not, underruns or not; slow=: underruns over a field's time only
	bool aok = age_lo >= 2 && age_hi <= 3 + (rb > 0 || (sp && !strcmp(fault, "dupsplit"))) && (cvm || (st_lo >= 2 && st_hi <= 3 + (rb > 0 || (sp && !strcmp(fault, "dupsplit")))
		&& st_ends > 0)), under = slow > LN * 114 * cyc_us;	// (rb, dupsplit:
										// 4 once, the tag's step or the split's second enters the next top a field before it shows, so
										// core 0 makes the one after a field early)
	// an encoder whose device the keys set: checked (enc=, set=)
	bool eok = true;
	char et[2][128];
	for (int q = 0; q < 2; q++) {
		int d, k;
		set_state(LONG_MAX, q, &d, &k);
		eok &= !enc[q].kind || d != (enc[q].kind == 't' ? 1 : 2) || enc[q].nf > 0;
		if (enc[q].kind)
			snprintf(et[q], sizeof et[q], "enc=%s (device %d, speed %d at the end): %ld frames checked, at speed 0 the counts within %ld",
				enc[q].arg, ns_pad[q ^ ns_pad[0].sw].dev, ns_pad[q ^ ns_pad[0].sw].sp, enc[q].nf, enc[q].worst);
		else
			snprintf(et[q], sizeof et[q], "a stick (device %d, speed %d)", ns_pad[q ^ ns_pad[0].sw].dev, ns_pad[q ^ ns_pad[0].sw].sp);
	}
	// source=gb, a26: every key given to the core once, the file's list in the fourth window's place as it was put there
	int keys = set_n + !!kc * (1 + held), listed = 1;
	for (int k = 0; cvm && k < VID_WIN_SIZE / 2; k++)
		listed &= ((uint16_t *)vid_win[3])[k] == k;
	bool ok = r == 1 && safety == 0 && fok && (cvm ? landed && checked && nkeys == keys && listed : pblank && (sms || heap == NES_HEAP)) && back && starts == 1 + rs + rb + sl + sp && imgs == 2 + 2 * rs && (!rs || (reset_at >= 0 && vid_seq > reset_seq))
		&& busy && (miss_f < 0 ? stop_frame >= esc_at && fade_done : stop_frame < 0 && quit_frame >= miss_f)
		&& (under ? reps > 0 : reps == 0 && (long)(vid_seq >> 1) >= (miss_f < 0 ? key_at - 3 - 2 * (rs + rb + sl + sp) : miss_f - 5))	// (quit=: field 0 starts in frame 3 or 4)
		&& kok && pok && aok && split && tok && eok;
	char t[NES_TIME_TEXT], q[48] = "still in its session", rst[80] = "", pd[768];
	nes_time_text(who, &ns_time, ns_n, ns_reps(), t, sizeof t);
	if (back_frame >= 0)
		snprintf(q, sizeof q, "back %ld fields after it", back_frame - quit_frame);
	if (rs)
		snprintf(rst, sizeof rst, " (RESET at frame %ld in slot step %u; VID_REG_IMG written %ld times)", reset_at, reset_seq, imgs);
	snprintf(pd, sizeof pd, "; key=%s in %ld (%s); pauses %ld (%u fields, the first from frame %ld to %ld)%s; a press in the pads of the "
		"frame whose field is %ld to %ld on%s", key, key_on, kz ? "frames with KBCODE $17" : kx ? "frames with its button 3, x bit 1" : kpad[0] | kpad[1] ? "frames with its buttons" : "no button",
		pauses, paused, pz_from, pz_to, kok && pok ? "" : " (not as wanted)", age_lo, age_hi, aok ? "" : " (not 2 to 3; 4 once after a RESET on a bottom or a split counted twice)");
	if (cvm) {
		printf("%s on a machine of %s ANTIC, %s GTIA%s: %s, %ld frames (%ld with sound%s), %u fields made, %u played (%ld frames), %ld display lines checked, "
			"%ld lines' registers by value and cycle; %d keys given to the core (%d wanted), the list %s; VID_START %ld%s (%ld on a bottom), the split %ld times, "
			"a tag's step %ld (at a field's end %ld), underruns %ld%s (ns_reps %u), frames begun on a bottom %ld, lists wrong %ld, trace entries a field right %ld "
			"(not %ld), late WSYNC %ld, errors %ld; busy %u us a frame%s%s; QUIT at frame %ld, the core %s\n%s%s%s\n", who, mpal ? "PAL" : "NTSC", gpal ? "PAL" : "NTSC",
			slow ? " (slow)" : "", r == 1 ? "back to the menu" : "STOPPED", nframes, loud, pd, ns_n, vid_seq >> 1, frames, checked, landed, nkeys, keys,
			listed ? "whole" : "WRITTEN OVER", starts, rst, rb, splits, tags, ftags, reps, under ? " (wanted)" : "", ns_reps(), bot8, dl_bad, tr_n, tr_bad, late_wsync, errors,
			mean, busy ? "" : " (not the producer's own)", split ? "" : ", the split NOT its parts", quit_frame, q, fade_done || miss_f >= 0 ? "" : "(the fade didn't end at 0)\n",
			t, ok ? "PASS" : "FAIL");
		if (*fault)
			printf("fault %s at frame %ld line %ld: errors in frames %ld-%ld%s\n", fault, fault_frame, fault_frame_line, first_err, last_err, fok ? "" : " (not within a frame of it)");
		return !ok;
	}
	snprintf(pd + strlen(pd), sizeof pd - strlen(pd), "; the sticks %ld writes, one a line (%ld field ends of %ld), in the pads of the frame whose "
		"field is %ld to %ld on; set=%d keys, %ld pictures zoomed; port 1 %s; port 2 %s%s", st_all, st_ends, LN, st_lo, st_hi, set_n, zpics, et[0], et[1], eok ? "" : " (an encoder NOT checked)");
	char hp[64] = "";
	if (!sms)
		snprintf(hp, sizeof hp, "the emulator's RAM %ld bytes (%d wanted); ", heap, NES_HEAP);
	printf("%s on a machine of %s ANTIC, %s GTIA%s: %s, %ld %s frames (%ld with sound%s), %u fields made, %u played (%ld frames), %ld "
		"display lines checked; VID_START %ld time%s%s (%ld on a bottom), the split %ld times, a tag's step %ld (at a field's end %ld), underruns %ld%s (ns_reps %u), "
		"frames begun on a bottom %ld, views' lists wrong %ld, trace entries a field right %ld (not %ld), PRIOR writes %ld (once a field: the "
		"field's on every line, %ld blank lines of GTIA 10 fields at $81), late WSYNC %ld, errors %ld; %s"
		"busy %u us a frame%s%s; QUIT at frame %ld%s, the emulator %s\n%s%s%s\n", who, mpal ? "PAL" : "NTSC",
		gpal ? "PAL" : "NTSC", slow ? " (slow)" : "", r == 1 ? "back to the menu" : "STOPPED", nframes, who, loud, pd, ns_n, vid_seq >> 1, frames,
		checked, starts, starts == 1 ? "" : "s", rst, rb, splits, tags, ftags, reps, under ? " (wanted)" : "", ns_reps(), bot8, dl_bad, tr_n, tr_bad,
		prior_writes, pblank, late_wsync, errors, hp,
		mean, busy ? "" : " (not the producer's own)", split ? ", the split its parts" : ", the split NOT its parts", quit_frame, miss_f < 0 ? "" : " with no STOP (quit=: the marker missed)", q,
		fade_done || miss_f >= 0 ? "" : "(the fade didn't end at 0)\n", t, ok ? "PASS" : "FAIL");
	if (*fault)
		printf("fault %s at frame %ld line %ld: errors in frames %ld-%ld%s\n", fault, fault_frame, fault_frame_line, first_err, last_err, fok ? "" : " (not within a frame of it)");
	return !ok;
}

// a session: core 0's __wfe(), a scan line of the Atari (the fields made before it noted first: made()); the run's
// end ends the program with the report
static void atari_line(void)
{
	made();
	for (long l = line; line == l; ) {
		int r = atari_step();
		if (r)
			exit(ses_end(r));
	}
}

static void slurp_expect(const char *a8v)
{
	char path[1024];
	snprintf(path, sizeof path, "%.*s.expect", (int)(strlen(a8v) > 4 ? strlen(a8v) - 4 : 0), a8v);
	FILE *f = fopen(path, "rb");
	if (!f) { printf("%s: none (noexpect checks the structure alone)\n", path); exit(2); }
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(n);
	if (n <= 0 || fread(b, 1, n, f) != (size_t)n || vexp_load(&ex, b, n, fpacked)) { printf("%s: not an expect file\n", path); exit(2); }
	fclose(f);
	xf = calloc(MAXF, sizeof *xf);
	expect = true;
}

int main(int argc, char **argv)
{
	file = argc > 1 ? argv[1] : "SAMPLE.A8V";
	key_at = argc > 2 ? atol(argv[2]) : 2000;
	bool noexpect = false;
	const char *machine = "", *gtia = "";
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
		else if (!strcmp(argv[i], "machine=ntsc") || !strcmp(argv[i], "machine=pal"))
			machine = argv[i] + 8;
		else if (!strcmp(argv[i], "gtia=ntsc") || !strcmp(argv[i], "gtia=pal"))
			gtia = argv[i] + 5;
		else if (!strcmp(argv[i], "noexpect"))
			noexpect = true;
		else if (!strncmp(argv[i], "period=", 7))
			period = atof(argv[i] + 7);
		else if (!strncmp(argv[i], "float=", 6)) {
			if (sscanf(argv[i] + 6, "%ld.%ld.%ld", &float_f, &float_l, &float_c) != 3) { printf("float=FRAME.LINE.CYCLE\n"); return 2; }
			rng = (uint32_t)(float_f * 1000003 + float_l * 131 + float_c);
		} else if (!strncmp(argv[i], "floatcyc=", 9))
			floatcyc = (uint64_t)atol(argv[i] + 9), ret_to = C_VIDEO;
		else if (!strncmp(argv[i], "floatn=", 7))
			float_n = atol(argv[i] + 7);
		else if (!strcmp(argv[i], "ret=menu") || !strcmp(argv[i], "ret=sled") || !strcmp(argv[i], "ret=video"))
			ret_to = argv[i][4] == 'm' ? C_MENU : argv[i][4] == 's' ? C_SLED : C_VIDEO;
		else if (!strcmp(argv[i], "fdma"))
			fdma = 1;
		else if (!strncmp(argv[i], "at=", 3))
			cyc = atol(argv[i] + 3) % 114;
		else if (!strcmp(argv[i], "source=nes"))
			ses = nes = 1, vid_img = nplayer_img, vid_bin = nplayer_bin;
		else if (!strcmp(argv[i], "source=sms"))
			ses = nes = sms = 1, who = "SMS", vid_img = nplayer_img, vid_bin = nplayer_bin;
		else if (!strcmp(argv[i], "source=gb"))
			ses = 1, cvm = CV_GB, who = "GB", vid_img = gplayer_img, vid_bin = gplayer_bin;
		else if (!strcmp(argv[i], "source=a26"))
			ses = 1, cvm = CV_VCS, who = "A26", vid_img = aplayer_img, vid_bin = aplayer_bin;
		else if (!strncmp(argv[i], "slow=", 5))
			slow = atol(argv[i] + 5);
		else if (!strncmp(argv[i], "quit=", 5))
			miss_f = atol(argv[i] + 5);
		else if (!strncmp(argv[i], "reset=", 6)) {
			reset_f = atol(argv[i] + 6);
			const char *d = strchr(argv[i] + 6, '.');
			reset_l = d ? atol(d + 1) : 0;
		}
		else if (!strncmp(argv[i], "pause=", 6))
			pause_f = atol(argv[i] + 6);
		else if (!strncmp(argv[i], "enc=", 4) || !strncmp(argv[i], "enc2=", 5)) {		// t:X:Y[@F], d:R[@F]
			struct enc_s *e = &enc[argv[i][3] == '2'];
			const char *a = e->arg = strchr(argv[i], '=') + 1, *at = strchr(a, '@');
			int n = sscanf(a, "%c:%lf:%lf", &e->kind, &e->v[0], &e->v[1]);
			if (!((e->kind == 't' && n == 3) || (e->kind == 'd' && n >= 2))) { printf("%s?\n", argv[i]); return 2; }
			if (e->kind == 'd')
				e->v[1] = 0;
			if (at)
				e->rev = atol(at + 1);
		} else if (!strncmp(argv[i], "set=", 4)) {		// j t d 1-8, ^ before one: CONTROL (HRM key table)
			static const char dg[] = "\x1F\x1E\x1A\x18\x1D\x1B\x33\x35", jtd[] = "jtd", core[] = "z-=lrcs";		// (the cores' keys: the design's sections 4, 5)
			for (const char *k = argv[i] + 4; *k && set_n < 16; k++) {
				const char *q = strchr(core, *k);
				if (*k == '@') {
					set_at = atol(k + 1);
					break;
				}
				if (q) {
					set_k[set_n].code = (uint8_t)"\x17\x0E\x0F\0\x28\x12\x3E"[q - core], set_k[set_n].dev = -1, set_k[set_n++].sp = -1;
					continue;
				}
				int c = *k == '^' ? (k++, 0x80) : 0;
				const char *w = *k ? strchr(jtd, *k) : NULL;
				if (w)
					set_k[set_n].code = (uint8_t)(c | "\x01\x2D\x3A"[w - jtd]), set_k[set_n].dev = (int8_t)(w - jtd), set_k[set_n++].sp = -1;
				else if (*k >= '1' && *k <= '8')
					set_k[set_n].code = (uint8_t)(c | dg[*k - '1']), set_k[set_n].dev = -1, set_k[set_n++].sp = (int8_t)('8' - *k);
				else { printf("%s?\n", argv[i]); return 2; }
			}
		}
		else { printf("%s?\n", argv[i]); return 2; }
	}
	if (!press(key)) { printf("key=%s?\n", key); return 2; }
	joy = strncmp(key, "joy", 3) ? 0 : 1 << (key[4] == 'b');		// key=joy*: a Joy2B+ in that port from the start
	kx = strncmp(key, "joy3", 4) ? 0 : 1 + (key[4] == 'b');
	for (int i = 0; i < 4; i++)		// before the first POTGO the OS's last scan, final: 1 on a Joy2B+ line whose button is up, 228 held (held), 228 with nothing there
		pot[i] = joy >> i / 2 & 1 && !(held && jdown >> i & 1) ? 1 : 228;
	consol = 7; skstat = 0xFF; porta = 0xFF; trig0 = trig1 = 1; kbcode = 0x0C; jdown = 0;		// (the name checked: every input up again)
	for (int i = 0; i < (int)(sizeof pk / sizeof *pk); i++)
		if (!strcmp(key, pk[i].k))
			memcpy(kpad, pk[i].p, 2);
	if (swaps(LONG_MAX) && strcmp(key, "shift") && strcmp(key, "space"))	// (S down before it: the other pad, but for the keyboard's)
		kpad[0] ^= kpad[1], kpad[1] ^= kpad[0], kpad[0] ^= kpad[1];
	kz = !strcmp(key, "key");
	kc = kz ? 0x17 : !strcmp(key, "space") ? 0x21 : 0;
	if (nes && !*file) {
		printf("SKIP vsim source=%s_ROM\n", sms ? "sms: set SMS" : "nes: set NES");
		return 0;
	}
	if (!ses) {
		uint8_t h[8];
		FILE *hf = fopen(file, "rb");
		if (!hf || fread(h, 1, 8, hf) != 8) { printf("%s: no header\n", file); return 2; }
		fclose(hf);
		fpal = h[5] == 1;
		fgrey = h[6] == 2;
		fpacked = h[7] & 1;
	}
	mpal = *machine ? !strcmp(machine, "pal") : fpal;
	gpal = *gtia ? !strcmp(gtia, "pal") : mpal;
	LN = mpal ? VID_LINES_PAL : VID_LINES_NTSC;
	cyc_us = period ? period / (LN * 114) : 2e6 / (gpal ? 3546895 : 3579545);	// (twice the CPU clocks, Hz)
	release = key_at + 10;
	esc_at = strcmp(key, "esc") ? release : key_at;		// (a session: ESC after any other key)
	if (ses) {		// as game_open and game_run: the file's sectors (in one piece here, list k = k: nes_host has them scattered)
		static uint8_t g[(2 << 20) + 1];
		static uint16_t list[NES_SECTORS];
		static uint8_t state[CV_HEAP] __attribute__((aligned(8))), cram[32768] __attribute__((aligned(8)));	// (a core's; the Game Boy cartridge's RAM)
		static cv_t w;
		uint8_t *bot = cart_ram + 4 * VID_WIN_SIZE + VID_RING * sizeof(vid_field_t);
		FILE *gf = fopen(file, "rb");
		if (!gf) { perror(file); return 2; }
		uint32_t size = (uint32_t)fread(g, 1, sizeof g, gf);
		const char *m = cvm | sms ? NULL : nes_check(g, size);
		fclose(gf);
		if (m) { printf("%s: %s\n", file, m); return 2; }
		for (int k = 0; k < NES_SECTORS; k++)
			list[k] = k;
		fgrey = expect = true;		// (mode 9 on every line, nothing swapped; the grey shown as it is on either GTIA)
		fpal = gpal;
		pfirst = mpal ? 8 : 16, prows = mpal ? 239 : 224;		// (NES line y on scan line y + 8: NTSC 8-231, PAL 0-238)
		core0_open(NULL);			// (vid_session_open's model: the windows, the ring, no field)
		memset(state, 0xA5, sizeof state), memset(cram, 0xA5, sizeof cram), memset(&cv, 0xA5, sizeof cv), nes_aspect = 1;	// as a second session finds them: the last one's
		if (sms)
			m = sms_open(state, cram, list, (uintptr_t)g, size);
		if (cvm) {
			uint16_t *l = (uint16_t *)(void *)vid_win[3];
			for (int k = 0; k < VID_WIN_SIZE / 2; k++)
				l[k] = k;
			m = cvm == CV_GB ? gb_open(state, cram, l, (uintptr_t)g, size) : vcs_open(state, l, (uintptr_t)g, size);
		}
		if (m) { printf("%s: %s\n", file, m); return 2; }
		ns_open(bot, vid_bin, cvm ? 3 : 4);
		memcpy(in_val, (const void *)vpad_irq.raw, RAW_REGS);	// (nothing read yet: ns_open's idle record)
		if (cvm) {
			w.top = vid_win[1], w.bot = ns_bot[1], w.key = 0xFF;
			memcpy(w.raw, in_val, RAW_REGS);
			if (memcmp(&cv, &w, sizeof w)) { printf("%s: cv isn't as the core's first frame needs it (cv_start)\nFAIL\n", file); return 1; }
			stripes();
		} else if (!sms && nes_start(g, list, (uintptr_t)g)) { printf("%s: nes_start failed\n", file); return 2; }
		core1_start();
		pc = PL(START);
		S = 0xF0;
		cvm == CV_GB ? gb_main() : cvm ? vcs_main() : sms ? sms_main() : nes_main();	// back once the session has seen QUIT
		back_frame = frames;
		for (;;)
			atari_line();		// on to the OS's cold start: the report
	}
	if (!noexpect)
		slurp_expect(file);
	core0_open(file);
	core0_step(10);
	core1_start();
	pc = PL(START);
	S = 0xF0;		// (the OS's stack)
	int r;
	while ((r = atari_step()) == 0) {
		static long last_line = -1;
		if (line != last_line) {			// core 0 gets time every scan line
			last_line = line;
			core0_step(1);
		}
	}
	if (floatcyc) {			// a glitch: plays on, errors only in its frame and the next, as a fault's
		bool gok = r == 1 && safety == 0 && float_frame >= 0 && ret_frame >= 0 && (errors == 0 || (first_err >= float_frame && last_err <= float_frame + 1))
			&& vid_underruns == 0 && stop_frame >= key_at && fade_done && starts == 1 && !muted_early;
		printf("%s glitch of %lu cycles at frame %ld line %ld cycle %ld: %s, %u fields played, VID_START %ld, errors %ld (frames %ld-%ld), safety %ld%s\n%s\n",
			file, (unsigned long)floatcyc, float_f, float_l, float_c, r == 1 ? "back to the menu" : "STOPPED", vid_seq, starts, errors, first_err, last_err, safety,
			muted_early ? ", left the video at the glitch" : "", gok ? "PASS" : "FAIL");
		return gok ? 0 : 1;
	}
	if (float_f >= 0)
		return float_end(r);
	bool fault_ok = !*fault || (fault_frame >= 0 && (errors == 0 || (first_err >= fault_frame && last_err <= fault_frame + 1)));
	long errs_outside = *fault ? (fault_ok ? 0 : errors) : errors;
	long want_starts = 1;	// (a slip of the cart's: mended by the next VID_FIELD, no resync)
	bool ok = r == 1 && safety == 0 && fault_ok && errs_outside == 0 && vid_underruns == 0 && stop_frame >= key_at
		&& (long)vid_seq >= key_at - 3 && fade_done && starts == want_starts;
	// what the cart made of the machine: the step at the end against the file's rate x the machine's line time
	double ratio = vs->hdr.rate * cyc_us * 114 * 65536 / 1e9;
	// (a clock counted twice ends its field a line early: a real field time, a line in 16 fields off: 16 of 65,536)
	if (vid_seq > 2 * VID_AVG && (fabs(vs->step - ratio) >= 1 || step_hi - step_lo > ratio / (VID_AVG * LN) + 2)) {
		errors++; ok = false;
		printf("the step %u (%u to %u in the run), the machine's ratio is %.2f\n", vs->step, step_lo, step_hi, ratio);
	}
	printf("%s on a machine of %s ANTIC, %s GTIA (a field %.1f us): %s, %u fields played (%ld frames), ",
		file, mpal ? "PAL" : "NTSC", gpal ? "PAL" : "NTSC", cyc_us * 114 * LN, r == 1 ? "back to the menu" : "STOPPED", vid_seq, frames);
	if (expect)
		printf("%ld display lines checked against the file (%ld of them mapped for the other standard's GTIA)", checked, hues);
	else
		printf("the structure alone (noexpect: %ld display lines shown, not checked)", checked);
	printf(", the step %u to %u/65536 (the machine's ratio %.2f); VID_START %ld time%s (%ld wanted), underruns %u, PRIOR writes %ld, late WSYNC %ld, errors %ld",
		step_lo, step_hi, ratio, starts, starts == 1 ? "" : "s", want_starts, vid_underruns, prior_writes, late_wsync, errors);
	if (*fault)
		printf(" (%s at frame %ld line %ld%s)", fault, fault_frame, fault_frame_line, fault_frame < 0 ? ": never happened" : !fault_ok ? ", not mended within a frame" : errors ? ", mended" : "");
	if (!fade_done)
		printf(" (the fade didn't end at 0)");
	printf("\n%s\n", ok ? "PASS" : "FAIL");
	return ok ? 0 : 1;
}
