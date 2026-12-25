/*
 * The video player, the real firmware on a simulated Atari 400/800.
 *
 * Runs the firmware's UF2 in rp2040js (both cores, as bus_sim.mjs's bigcart=
 * does) on a cartridge bus driven the way bus_sim.mjs drives it (pin S =
 * RASTIME, the address garbage until it settles, write data timing), and
 * plays an .A8V from a flash file system image:
 *   the menu: reset sled, READ_CUR_DIR, OPEN_ITEM on the .A8V ($D501 = 6),
 *   ACTIVATE ($FF), the reboot stub's wait for 'A8' at $D5FC, the OS's cold
 *   start (the cartridge's header), then the REAL player (vplayer.h: v0.3.8's,
 *   in the 6502's RAM: its loader takes the image's 2 pages through $D5xx,
 *   then it reads each line's 8-byte record there as data and the cart moves
 *   to the next at its WSYNC write) on a 6502
 *   that runs its bus cycles, with ANTIC's DMA stealing cycles and WSYNC
 *   holding the CPU (tests/video/vsim.c's timing: 114 cycles a line, refresh
 *   at cycles 25-57, 40 bytes at 26-104 every other cycle, WSYNC released at
 *   105; a display list instruction at cycle 1 and an LMS's or JVB's address
 *   at 6-7, as the MiSTer core's antic.vhdl fetches them), until a key stops
 *   it, the sound fades and the CPU cold starts: the menu must be served again.
 * The machine: its ANTIC (machine=) and its GTIA (gtia=) each NTSC or PAL, the
 * two mixed ones too (HRM ch. 4, "Mixed PAL/NTSC systems": ANTIC makes the
 * frame, 262 or 312 lines; GTIA only $D014 and the hues). VCOUNT as the HRM
 * (4.10, "End-of-frame anomaly") and antic.vhdl have it: the next line's from
 * cycle 111 of the line before; on the last line's cycle 111 131 ($83, NTSC)
 * or 156 ($9C, PAL), 0 from 112. The bus cycle is the GTIA's colour crystal's
 * (vsim.c's choice: a mixed machine's clock isn't documented).
 * Core 0 runs video_open and video_run for real, core 1 emulate_video: what the
 * Atari gets is what the firmware drives. Nothing of the firmware is modelled;
 * the checks (vsim.c's) read the bus: the display list as ANTIC fetches it
 * (3 blank lines of 8, the picture at scan lines 32-223 on both standards, the
 * JVB back to the list's start), each display line's 40 bytes (every other
 * field with the line pair swapped), PRIOR and COLBK written at the end of the
 * line before the right one (cycle 100 on, or 0-20 of its own) and the sound level of each line (AUDC1-4), all
 * against FILE.expect (tests/video/mkclip.py: the file's records, their sound
 * and pictures). The level: of an 8-bit sample s round(s x 60 / 255), of a
 * packed file's (header byte 7 bit 0; its .expect has them) the sample
 * itself; in the first field, where the firmware brings the sound up from
 * silence, floor(level x k / (lines - 1)) at line k, and in no other field
 * (the first again after the file's last included). A mode 2 file (header
 * byte 6: hi-res grey): PRIOR mode 9 on every line, each line its own every
 * field, nothing swapped. The sound is expected at the rate the firmware measures: core
 * 1 stamps each field's start with the timer (rp2040js's), the stamps are read
 * here out of the firmware's ring, checked against the simulated machine's own
 * field times (each within 2 us, the mean period within 0.01%), and the
 * position worked out from them by tests/video/vpos.h's rule in this file's
 * words; the firmware's own step (vid_s->step, read as core 0 finishes each
 * field) must be the rule's, bit for bit, every field. A file of another
 * standard than the GTIA's has its pictures expected through the colour
 * tables (colortab.h's bytes read here, a pixel at a time: the firmware's own
 * table, so its use is checked, not its values), every line and both COLBKs
 * of a row (mode 2: each luminance through tint 0's first slice, each line's
 * tint through its row entry). VID_START's data (the
 * 6502's MACH: bit 0 a PAL ANTIC, bit 2 an NTSC GTIA), ANTIC's 262 or 312
 * lines a field (WSYNC writes on the bus, and the records of each field the
 * firmware built), one VID_START taken (the first comes before core 0 has a
 * field: the sign-in page's WAIT has the player write it again), none once
 * the field runs, no underruns, the fade and the menu back; the 6502 never
 * runs the cart but the window's start and the loader before its RAM image
 * (its loader's reads of $D5xx: the image's bytes); the bus: every cart read
 * driven by 70 ns before PHI2 falls and held to 5 ns after, nothing driven in
 * other cycles; no cart access, the CPU's or ANTIC's, in the 3 bus cycles
 * after a $D5xx write or the WSYNC write (core 1's time for its work) but
 * ANTIC's playfield fetches after the WSYNC write, which a display line can't
 * help: those are counted.
 * The pins, every run, menu to menu: a listener on each GPIO sees every change rp2040js makes (not samples): GPIO
 * 0-12, 21-25, 28 and 29 never outputs; D0-D7 made outputs only in a cycle that is a cart read ($D5xx with /CCTL
 * low, or the window with /S5 low, R/W high; the OS's writes to the window as every engine serves them, reset= and
 * button=), and inputs again by PHI2 + 40 ns of every other cycle, a write of the cart's too (the checks' stage 0;
 * the menu's commands, after QUIT and the button no longer let off); RD5 high and RD4 low on every cycle of the
 * session; D0-D7 inputs as core 0 resets core 1 after VID_QUIT, and 1,000 cycles after the menu's ROM is read
 * again (each of its bytes checked). Printed: "pins: OE ever set on GPIO {...}".
 * A NES game (GAME.NES in FILE's place, .nes any case; tests/README.md): the menu opens it as a video ($D501 =
 * 6), the same launch with the NES player (nplayer.h: its labels and bytes in vplayer's place here; it writes
 * the record, PORTA, TRIG0, TRIG1, CONSOL, SKSTAT, KBCODE and POT0-3, to $D5E0-$D5E9 a field, one a blank line,
 * and POTGO after the pots, and the sticks, PORTA to $D5E0, every scan line: Task E4; no key stop), the emulator on core 0
 * (game_run: the flash at the menu's 62.5 MHz) a field a NES frame, one to one (Task P2: NES line y on scan line y + 8, NTSC's
 * 8-231 on 16-239, PAL's 0-238 on 8-246; the display list ANTIC fetches, every byte, the machine's as nes_dlist
 * makes it, written here from the design's table, the JVB on 240 or 247), a field over two ring slots: the slot core
 * 1 enters at each VID_FIELD the one of the four stamped within 2 us of the write (exactly one), its top for the
 * frame's first display line (never a bottom), the same field's bottom for scan line 200 on (the split: the
 * 6502's VID_FIELD in scan line 199 after 201 WSYNC writes, its field's end after LN), the field's picture read at
 * its top's entry from both views (NES lines below 192 from the top's window, the rest from its bottom's, ns_bot's
 * of the same buffer), in HIP: field n shows window cur * 2 + (n & 1) (A, GTIA
 * 9, on even fields; B, GTIA 10, on odd), PRIOR once a field (nplayer's, after step 0, in line 0, from the
 * field's records: $41 on even n, $81 on odd n; the steps write AUDC1-4 alone), COLBK 0 (rinit's) at each
 * VID_FIELD and VID_START, the sound volume only (the emulator's levels aren't expected here); each display
 * line's 40 bytes those of the window the field names (read out of the firmware's RAM as core 1 starts the
 * field: core 0 writing it while shown is caught); field N's window (host=, nes_host's frame N: field A's
 * fNNN-a.pgm on an even N, B's fNNN-b.pgm on an odd; tests/nes) the host's, and field N - 1's too when N is odd
 * (FrameSkip 1: an odd frame shows the even one's picture again, its A then its B); underruns counted, not
 * failed (the emulator's time in rp2040js isn't the Pico's: not cycle-exact, no flash cache misses). The
 * inputs, the real path end to end (nplayer's writes, core 1's trace pushes through the inter-core FIFO,
 * vt_irq's ring, the session): the emulator's pads (InfoNES's PAD1_Latch, PAD2_Latch, read out of RAM by
 * their map symbols each frame) no button before the key, the key's buttons in the 3 frames it is down and the
 * 3 after (SHIFT, fire and stick 1 pad 1's; SPACE, fire2 and stick 2 pad 2's; SELECT and START both's; joy2,
 * joy2b a Joy2B+'s button 2, port 1's or 2's B; joy3, joy3b its button 3, no NES button); the pots as POKEY
 * scans them (HRM 5.9: POTGO starts a scan, a count a line; a Joy2B+ line whose button is up latches 1 at once,
 * any other 228 at the scan's end: a button held, nothing there; key=joy* puts the Joy2B+ in that port from the
 * start; before the first POTGO the OS's last scan), the player's pot reads after its POTGO's scan has ended; ESC
 * the stop (key=esc, else ESC KEYFRAMES on: no stop before it), the fade field after it, QUIT, no VID_STOP
 * write; the ring itself at the end: each field the 6502 played after the first, 2 entries in two seqs (core 1's
 * seq counts slots: the top's, loop 1's marker reads, one entry; the bottom's, loop 2's with LN-11's, -9's .. -1's,
 * one entry), none at $D5E0-$D5E9 (the real vt_irq keeps nplayer's inputs apart, in vpad_irq: decision 5, Task E4;
 * a write to the ring would split the bottom's entry), the loops' marker reads x99 and x31 NTSC (x56 PAL); core 1's
 * FIFO 3 pushes a line at most (the stick, the record's write, a marker read; 8 deep). pause=F: P down at frame F for 4
 * frames, up 3, down 2 (the press that resumes): one pause, the emulator stopped (InfoNES's frames, nes_time_t's
 * count, as each field is made: none in it), the fields going on with the pair of windows the field before had,
 * the sound faded to 0 over the first and none after. After QUIT /NESTIME.TXT out of the file system (its
 * erases and programs done at their SDK calls while the session lasts): its frames' busy time printed as
 * rp2040js counted it, its fields and underruns the firmware's; its split printed (0 misses: no XIP_CTRL here),
 * its frames drawn and not the frames', its parts before the waits the busy time (ns_time in RAM).
 * A Master System game (GAME.SMS): to the session a NES (session.c: the same player, lists, HIP, inputs), so all of the above but: host= is
 * tests/sms/host.c's picture (rows 8-231: on a PAL machine black above and below); the core draws the odd frames, so a picture shows in fields
 * N - 1 (its B) and N (its A) of an even N, and an odd N has field N alone; the pads are the core's $DC and $DD (sms_t's pad: START, PAUSE, isn't
 * in them, only in what a game makes of it); /SMSTIME.TXT.
 * A Game Boy or Atari 2600 game (GAME.GB, GAME.GBC, GAME.A26, and a 2600's GAME.BIN or .ROM through the Atari cartridges' type list, in FILE's place): the same session with cplayer in RAM (cplayer.h, its third
 * piece at $0500), so the same launch, slots, split, inputs, pause, stop, trace, time file (/GBTIME.TXT, /A26TIME.TXT) and pins; otherwise:
 * ANTIC's mode E, its 40 bytes at 20-98, a list for the picture's own rows; and every line of every field is compared whole (cvLine):
 * its 160 pixels through the four colours the 6502 wrote before it, black beside the picture, and the level AUDC1-4 hold, with frame N of
 * tests/cores' harness (host=DIR: the firmware's own core on the PC, given the same inputs), N the frame the core had made when the field
 * was; a pause's and the fade's as session.h has them. So the runs' inputs count in the pictures: a key down in field K must be in
 * frame K + 3's. No colour written while the picture shows; what cplayer sets once (the players over the borders) still there at each
 * field's end. The Game Boy's pad (cv.pad: port 1's) as the NES's pads; frames count from the first field, so frame N shows field N.
 *
 * node video_sim.mjs FIRMWARE.uf2 FIRMWARE.elf.map FS.img FILE.A8V|GAME.NES|.SMS|.GB|.GBC|.A26|.BIN|.ROM [options]
 *   machine=ntsc|pal   its ANTIC (default ntsc): 262 or 312 lines, VCOUNT
 *   gtia=ntsc|pal      its GTIA (default the ANTIC's): $D014, the hues, the
 *                      bus cycle (558.7 or 563.9 ns)
 *   period=US          the field time in microseconds instead (the bus cycle
 *                      is that / lines / 114): 16855 is an NTSC machine 1% slow
 *   fields=N           the key goes down at frame N (default 24)
 *   key=option|start|select|key|shift|fire|fire2 (a console's also up|down|left|right|up2|down2|left2|right2: the
 *                      sticks; esc, p; joy2, joy3, joy2b, joy3b: a Joy2B+'s buttons 2, 3), keyframes=N (3)
 *   keys=F:KEY,...     (a console's) more keys, 2 frames each: key (Z), minus, equals, l, r, c or any of the above
 *   pause=F            (a console's) P down at frame F for 4 frames, then at F + 7 for 2: a pause and its end
 *   loops=N            the file must have gone round N times (default 0)
 *   td= tads= maxms=   as bus_sim.mjs (RASTIME's low time, address settle)
 *   button=F[:L[:C]]   the cart's button at frame F (from the player's start),
 *   hold=MS            line L, cycle C: the Pico held in reset MS ms (default
 *                      150), every cart read meanwhile a random byte (the bus
 *                      floats; ANTIC's too, its checks off from there), then a
 *                      second Pico (rp2040js) with this one's SRAM and flash,
 *                      CHIP_RESET HAD_RUN (the 400/800's reset sled first, an
 *                      XL's menu at once), the flash's erases and programs done
 *                      at flash_range_erase and _program (its start writes
 *                      /VIDTRACE.TXT). The 6502 must stay in its RAM, POKEY be
 *                      muted within 8 lines (gone's AUDC writes; the steps' AUDC
 *                      writes after the float's start counted) and not written
 *                      again, the hand-back write only CART_CMD_READER_CLOSE to
 *                      the menu, the cold start (COLDSV) with the menu served,
 *                      within 8 fields of the reboot, and the real OS (as reset=)
 *                      then reach the menu's CARTCS; the menu's ROM at $A000
 *   host=DIR/fNNN-a.pgm  (a .NES, .SMS: required) nes_host's field A of frame NNN, field NNN's window's
 *                      picture compared with it (it must not be blank), and field NNN - 1's too
 *                      when NNN is odd; a .SMS: host.c's, and field NNN - 1's too when NNN is even
 *   host=DIR           (a .GB, .GBC, .A26, .BIN, .ROM: required) tests/cores/run.sh's OUTDIR, every frame in SHOTS
 *   miss=F             the 6502's marker reads ($D507) in frame F give 0 (a glitch on its side: the
 *                      cart drove $A8): it leaves the player (gone) and writes VID_QUIT with no
 *                      VID_STOP; no key. The session must end by itself: core 1 reset within two
 *                      fields of the first VID_QUIT, the menu back within 6 fields of the miss;
 *                      a console's time file then times as many frames as fields were made
 *   fault1=F           core 1 faults in frame F: the instruction after the one that makes D0-D7
 *                      outputs for a cart read is a HardFault instead (a bus fault on its load of
 *                      the byte, say: rp2040js raises none itself). D0-D7 must be inputs again
 *                      within 2 us and stay so to the run's end, 3 fields on (the cart serves
 *                      nothing more: from the fault only the pins are checked)
 *   ctl=NAME           a control (CTLS): the firmware's RAM, the 6502's or a
 *                      check broken on purpose once the player runs; exit 0
 *                      only if the run FAILS and its failures include the
 *                      control's own (a run that fails for another reason, out
 *                      of time say, exits 1)
 *   xl                 an 800XL: pin S is PHI2 (the cart's XL/XE engines), no
 *                      sled, no S4 (the MMU's: RD4 is low); RESET as an XL's
 *   reset=F[:L[:C]]    RESET pressed at frame F (from the player's start), line
 *   hold=MS            L, cycle C, held MS ms (default 150). The 6502 is a whole
 *                      one then and runs the real OS (tests/altirra/roms:
 *                      xl_rev2.rom, else osb_ntsc.rom): its cold start into the
 *                      cart instead of the four reads, its warm start after
 *                      RESET (Altirra's simulator.cpp: an XL's key resets the
 *                      6502, ANTIC (its beam to line 0, DMACTL and NMIEN 0, the
 *                      list's address kept) and the PIA (PORTB $FF); a 400/800's
 *                      is ANTIC's RNMI, an NMI at line 248 once two vertical
 *                      blanks in a row have seen it held, NMIST bit 5), the OS's
 *                      VBI (NMIEN bit 6, line 248 cycle 7) and its mode 2 screen
 *                      (DMA only). Then the player again: VID_START mid-clip,
 *                      the field it was in played again, and checked as before
 *   vtrace             the video trace (atari_cart.h's vtrace_t, v0.3.6): at the
 *                      end its header against the firmware's variables and its
 *                      entries in order: the OS's read of $BFFC, the loader's
 *                      VID_IMG $01, VID_START with the machine's data, a field
 *                      of marker reads ($D507 $A8, LN/2 of them, the field in
 *                      A8-A12); with reset= that again after the press, and a
 *                      marker read before it; a VID_STOP after the key (before RESET, in a
 *                      fade's). Its raw ring (v0.3.7): each of its 2,047 cycles
 *                      the one this simulation made at that place (A0-A12, R/W,
 *                      CCTL, S4, S5, D0-D7 where sampled), up to VID_QUIT's cycle
 *                      (or core 1's place at the end), and seen within a turn of
 *                      the newest; printed, the newest, and on an XL with reset=
 *                      how many bytes are the OS ROM's at their address. (So a
 *                      read not the cart's has the memory's or chip's byte on
 *                      D0-D7 from PHI2 + 100 ns.) Then the cart's button: a
 *                      second Pico (rp2040js) with this one's SRAM and flash,
 *                      CHIP_RESET HAD_RUN, the trace's magic as a reset in
 *                      mid-video leaves it (video_run's end clears it), pin S
 *                      running and the bus idle, the flash's erases and programs
 *                      done at flash_range_erase and _program (as bus_sim.mjs's
 *                      fs=): its start must clear the magic and leave
 *                      /VIDTRACE.TXT in the file system (read here: the flash
 *                      map, the MBR, FAT16), a header line and every event and
 *                      raw line as decoded here
 */
import { readFileSync } from 'fs';
// rp2040js 1.4.3 with a second core (PR #112) and this repo's fixes: vendor/rp2040js/README.md
import { Simulator, ConsoleLogger, LogLevel } from './vendor/rp2040js/dist/esm/index.js';

const [, , uf2Path, mapPath, fsPath, clipPath, ...opts] = process.argv;
const WALL0 = performance.now();
const opt = (n, d) => { const o = opts.find((x) => x.startsWith(n + '=')); return o ? o.slice(n.length + 1) : d; };
const std = (n, d) => { const v = opt(n, d); if (v !== 'ntsc' && v !== 'pal') throw new Error(`${n}=${v}?`); return v === 'pal'; };
const mpal = std('machine', 'ntsc'), gpal = std('gtia', mpal ? 'pal' : 'ntsc'), CTL = opt('ctl', ''), KEY = opt('key', 'start');
const MISS = +opt('miss', -1), C1F = +opt('fault1', -1), KEY_AT = MISS >= 0 ? 1e9 : +opt('fields', opts.some((o) => o.startsWith('button=')) ? 1e9 : 24), KEY_FRAMES = +opt('keyframes', 3), LOOPS = +opt('loops', 0);
// a console's session (session.h): a .NES, a .SMS (SMS; what is said of a .NES below is its too), or a .GB, .GBC, .A26, .BIN, .ROM (CV: cplayer.h's
// labels GP_*, AP_*; what is the NES's and the Master System's alone asks !CV)
const SMS = /\.sms$/i.test(clipPath), CV = /\.gbc?$/i.test(clipPath) ? 'GP' : /\.(a26|bin|rom)$/i.test(clipPath) ? 'AP' : '', NES = !!CV || SMS || /\.nes$/i.test(clipPath), CVH = CV && opt('host', '');
const HOST = !CV && opt('host', '') && { path: opt('host'), n: +(opt('host').match(/f(\d+)-a\.pgm$/) ?? fatal('host=fNNN-a.pgm'))[1] };
const TWO = HOST ? (HOST.n ^ SMS) & 1 : 0;		// 1: field N - 1 shows host='s picture too, drawn in frame N - 1 (the NES draws the even frames, the Master System's core the odd)
// the keys (vsim.c's press(): 0 down, HRM): a console key (CONSOL), SHIFT (SKSTAT bit 3), a keyboard key (SKSTAT bit 2,
// its code in KBCODE, kept after it as POKEY keeps the last: Z, ESC, P), a trigger, a stick (PORTA bits 0-7), a Joy2B+'s
// button 2 or 3 (jdown: its pot line never charges); a .NES's buttons each must reach, pad 1's and pad 2's (vpad_t's b:
// A, B, Select, Start, Up, Down, Left, Right, bits 0-7; a Joy2B+'s button 3 none)
const STICK = ['up', 'down', 'left', 'right', 'up2', 'down2', 'left2', 'right2'], KB = { key: 0x17, esc: 0x1c, p: 0x0a, minus: 0x0e, equals: 0x0f, l: 0, r: 0x28, c: 0x12, space: 0x21, s: 0x3e };
const PADS = { ...Object.fromEntries(STICK.map((k, i) => [k, i < 4 ? [0x10 << i, 0] : [0, 0x10 << (i - 4)]])), fire: [1, 0], fire2: [0, 1], shift: [2, 0], start: [8, 8], select: [4, 4], space: [0, 2],
	joy2: [2, 0], joy3: [0, 0], joy2b: [0, 2], joy3b: [0, 0] };
// a .SMS's: the key's bit in $DC (0-7) and $DD (8-15): pad 1's up, down, left, right, buttons 1 and 2, pad 2's, RESET
const PORT = { up: 0, down: 1, left: 2, right: 3, fire: 4, shift: 5, joy2: 5, up2: 6, down2: 7, left2: 8, right2: 9, fire2: 10, space: 11, joy2b: 11, select: 12 };
const JOY = KEY.startsWith('joy') ? 1 << +(KEY[4] === 'b') : 0;	// key=joy*: a Joy2B+ in that port (bit p) from the start
if (!(KEY in PADS || KEY in KB)) fatal(`key=${KEY}?`);
const ESC_AT = KEY === 'esc' ? KEY_AT : KEY_AT + KEY_FRAMES, PAUSE = +opt('pause', -1);	// (a console's: ESC ends it, after any other key)
const KEYS = opt('keys', '').split(',').filter((k) => k).map((k) => k.split(':'));	// (keys=: more presses, 2 frames each)
if (NES && !HOST && !CVH) fatal(`a console's run compares pictures: host=${CV ? "DIR, tests/cores/run.sh's OUTDIR" : 'fNNN-a.pgm'}`);
const XL = opts.includes('xl'), RST = opt('reset', '') && [...opt('reset').split(':').map(Number), 0, 0].slice(0, 3), HOLD = +opt('hold', 150);
const BTN = opt('button', '') && [...opt('button').split(':').map(Number), 0, 0].slice(0, 3);
const OS = (RST || BTN) && readFileSync(new URL(`../altirra/roms/${XL ? 'xl_rev2' : 'osb_ntsc'}.rom`, import.meta.url)), OSB = XL ? 0xc000 : 0xd800;
const OSL = XL ? { cold: 0xc2c8, warm: 0xc290 } : { cold: 0xf125, warm: 0xf11b };	// (the OS's cold and warm starts: the trace's landmarks)
// the controls: each breaks one thing once the player runs; the failure that must be its own
const CTLS = {
	pal262: /lines built, the machine's ANTIC/,	// core 0 told an NTSC ANTIC on a PAL one (vid_mstd bit 0 cleared): 262-block fields
	gtialines: /lines built, the machine's ANTIC/,	// a mixed machine's lines a field from its GTIA (bit 0 := not bit 2: v0.3.1's rule)
	antichues: /COLBK \$\w+, the picture's line \d+ wants|ANTIC read \$\w+ gave/,	// a mixed machine's hues from its ANTIC (bit 2 := not bit 0)
	dlist: /display list: the picture's lines/,	// the display list's first instruction $60: 7 blank lines, the picture from 31
	badpic: /ANTIC read \$a005 gave/,				// a byte of the picture
	step: /the firmware's step/,					// the firmware's step 1/65536 high until its measure (field 21): no sample moves, only the step check sees it
	fromcart: /out of the player|jams/,			// button=: the jump to gone through the window ($AFF0, unused: JMP gone), cart code as before v0.3.8: at the button it runs the floating bus
	nomute: /POKEY (not muted|written after the mute)/,	// button=: gone's AUDC1-4 writes made to RAM ($0601) in the 6502's RAM image
	nohand: /cold start with the menu not served/,	// button=: the hand-back left out (gone's key wait JMP COLDSV)
	snd: /sound level/,								// the checks: the sound expected a level higher
	wsync: /written mid-line/,						// WSYNC releases the CPU at cycle 60: the blocks land mid-line
	nomap: /COLBK \$\w+, the picture's line \d+ wants|ANTIC read \$\w+ gave/,	// a file of another standard than the GTIA's expected with its own hues
	norate: /sound level/,							// the sound expected a sample a line, the step 1.0 whatever the machine
	nominal: /sound level/,							// the sound expected at the standard's nominal line rate, not the measured one
	unpacked: /sound level/,						// a packed file's flag cleared in the firmware's RAM (vid_s->hdr.packed): its sound read a byte a sample
	swapped: /PRIOR \$\w+, the picture's line \d+ wants|ANTIC read \$\w+ gave/,	// a mode 2 file's mode made 1 in the firmware's RAM: played as APAC, lines swapped, mode 11
	nofade: /sound level/,							// the checks: the first field's sound expected as the file has it, not up from silence
	nocart: /the field started 1 times, want 2/,	// reset=: $BFFC made $FF in the windows at RESET: the OS finds no cartridge, the player never comes back
	raw: /the raw ring's cycle -99 is/,				// vtrace: a raw word's A5 flipped in the firmware's RAM before the check
	pin: /D0-D7 made outputs in cycle \d+: .*not a cart read/,	// the pin check's input: D0 made an output in a cycle not the cart's, once the player runs (the firmware untouched)
	nespic: /isn't the host's/,						// a .NES: a byte of field N's window flipped in the firmware's RAM once core 0 has built it, before core 1 shows it
	hip: /PRIOR \$81 once a field, the field wants \$41/,	// a .NES: the checks want GTIA 9 on odd fields too (field A alone, as before HIP)
	pads: /the pads/,								// a .NES: the checks want pad 1's A with the key's buttons (video_run's control: START's, no A)
	nesbot: /from a bottom view/,					// a .NES: field N's bottom's next made itself in the firmware's RAM once N + 1 is published: the frame after begins on a bottom view
	cvpic: /field 10, row 100, pixel 80 is/,		// a .GB, .A26: a byte of field 10's picture turned over in the firmware's RAM once made, before it's shown (what ANTIC reads is still what's there)
	cvcol: /field 10, row 100, pixel \d+ is/,		// ... the three colours of that row's record
	cvsnd: /field 10, line 100: a level/,			// ... an AUDC of line 100's
};
const OWN = CTL && CTLS[CTL];
if (CTL && !OWN) throw new Error(`ctl=${CTL}?`);

// ---- the machine, the clip (video.h, vplayer.h; a .NES: nplayer.h) ----
const LN = mpal ? 312 : 262, FIRST = NES ? (CV || mpal ? 8 : 16) : 32;		// ANTIC's lines; the picture's first line (vplayer.asm's display list, both standards; a .NES's NES line y on y + 8; a .GB's, .A26's row 0, wherever its picture begins)
const MACH = (mpal ? 1 : 0) | (gpal ? 0 : 4);	// VID_START's data (video.h's VID_M_*)
const NOMINAL = gpal ? 1e9 / 1773447.5 : 1e9 / 1789772.5;		// the bus cycle, ns: the GTIA's crystal's
const T = opt('period') ? +opt('period') * 1000 / (LN * 114) : NOMINAL, HALF = T / 2;
const ROWS = NES ? (CV || mpal ? 239 : 224) : 192, LB = 40, PIC = ROWS * LB, STRIDE = 8, RING = 4, CODE = 313 * STRIDE + 256 - STRIDE;		// (video.h: a record, vid_field_t's code[])
// a .NES: NES line y's place in its view (nes_video.h's NES_AT) and the machine's display list as P2's design table has it (nes_dlist's)
const nesAt = (y) => (y < 102 ? y * LB : y < 192 ? 0x1000 + (y - 102) * LB : 0x16b8 + (y - 192) * LB);
// (a .GB's, .A26's: mode E, its picture's own rows, cv_dlist's)
const dlOf = (y0, ny, m) => {
	const d = [];
	for (let b = y0; b > 0; b -= 8) d.push(b < 8 ? (b - 1) << 4 : 0x70);
	for (let y = y0; y < y0 + ny; y++) if (y === y0 || y === 102 || y === 192) d.push(0x40 | m, (0xa000 + nesAt(y)) & 255, (0xa000 + nesAt(y)) >> 8); else d.push(m);
	return [...d, 0x41, 0x10, 0xbe];
};
const NDL = NES && !CV ? dlOf(FIRST - 8, ROWS, 15) : [];
// host=: nes_host's field A and B (PGMs: 80 x 192 luminances x 17, codes x 34, the pixels last) as a window holds them: two a
// byte, high nibble left; a .SMS's 224 rows on a PAL machine: 8 black ones above (UP bytes), 7 below (outside the file: NaN, so 0)
const UP = SMS && mpal ? 8 * LB : 0;
const hostOf = (path, x) => { const g = readFileSync(path).subarray(-2 * (UP ? 224 * LB : PIC)); return Uint8Array.from({ length: PIC }, (_, i) => g[2 * (i - UP)] / x << 4 | g[2 * (i - UP) + 1] / x); };
const hostPic = HOST && hostOf(HOST.path, 17), hostB = HOST && hostOf(HOST.path.replace(/-a\.pgm$/, '-b.pgm'), 34);
// a .GB's, .A26's host=: frame g as tests/cores' harness has it, the firmware's own core and inputs on the PC: ny rows of 160 colours (host.c's picture:
// the Game Boy's a luminance a byte, the 2600's the low halves of R and G), its levels for LN lines a channel, the last held (session.h; four:
// AUDC1-4's, the 2600's 3 and 4 silent; the Game Boy's one level is the four's sum)
const cvK = CV && readFileSync(CVH + '/host.txt', 'latin1').trim().split('\n').map((l) => +l.split(' ')[3]), cvLev = CV && readFileSync(CVH + '/sound.bin');
const cvHost = (g) => {
	const b = readFileSync(`${CVH}/${String(g).padStart(5, '0')}.${CV === 'GP' ? 'pgm' : 'ppm'}`), ny = +b.toString('latin1', 0, 12).split(/\s/)[2], n = CV === 'GP' ? 1 : 3, p = b.subarray(b.length - 160 * ny * n), k = cvK[g];
	const at = cvK.slice(0, g).reduce((a, x) => a + x, 0) * (n === 1 ? 1 : 2), lev = (c) => Uint8Array.from({ length: LN }, (_, i) => (k ? cvLev[at + c * k + Math.min(i, k - 1)] : 0));
	return { ny, y0: (240 - ny) >> 1, px: n === 1 ? p : Uint8Array.from({ length: 160 * ny }, (_, i) => p[3 * i] << 4 | p[3 * i + 1] & 15), snd: n === 1 ? [lev(0)] : [lev(0), lev(1), new Uint8Array(LN), new Uint8Array(LN)] };
};
const REG_QUIT = 0xdf, REG_IMG = 0xf0, REG_STOP = 0xf1, REG_START = 0xf2, REG_FIELD = 0xf4, WSYNC = 0x100;
const REGS = { [REG_QUIT]: 'VID_QUIT', [REG_IMG]: 'VID_IMG', [REG_STOP]: 'VID_STOP', [REG_START]: 'VID_START', [REG_FIELD]: 'VID_FIELD', [WSYNC]: 'WSYNC' };
const STEP_AT = 32;		// vid_stream_t's step (video.h, the ARM's layout): read, seek, ctx (4 each), hdr (12), rec, left (4 each)
const MODE_AT = 22, PACKED_AT = 23;		// hdr's mode and packed: after frames, rate (4 each), ver, pal
const WS = CTL === 'wsync' ? 60 : 105;		// WSYNC releases the CPU at cycle 105 (the control: 60, the blocks land mid-line)
const T_AH = 20, T_ADS = +opt('tads', 140), T_MDS = 100, T_HW = 20, RAS_GATE = 10, RAS_LOW = +opt('td', 100), CHECK_EARLY = 70, CHECK_LATE = 5;
const ADDR_MASK = 0x1fff, DATA_SHIFT = 13, CCTL = 21, PIN_S = 22, RW = 23, S4 = 24, S5 = 25, RD4 = 26, RD5 = 27;
const fw = (f) => readFileSync(new URL('../../source/Pico VSCode Project/a8_pico_cart/' + f, import.meta.url), 'latin1');
const PLH = CV ? 'cplayer.h' : NES ? 'nplayer.h' : 'vplayer.h', vph = fw(PLH);		// (a .NES: nplayer's labels as VP_*, its bytes as vplayer's and vimg; cplayer.h: the Game Boy's two arrays, then the 2600's)
const VP = Object.fromEntries([...vph.matchAll(new RegExp(`#define\\s+${CV || '[VN]P'}_(\\w+)\\s+(0x[0-9A-Fa-f]+|\\d+)`, 'g'))].map((m) => ['VP_' + m[1], Number(m[2])]));
const [vplayer, vimg] = (CV === 'AP' ? [3, 4] : [1, 2]).map((i) => [...vph.split('{')[i].split('}')[0].matchAll(/0x([0-9a-f]{2})/g)].map((m) => parseInt(m[1], 16)));
if (vplayer.length !== VP.VP_LEN || vimg.length !== 512) throw new Error(PLH);
const SW_LEN = NES ? 33 : 39;		// a step's bytes to its last write (AUDC4): vplayer's 13 instructions, nplayer's 11 (no PRIOR, COLBK; the stick's ldy/sty)
const inStep = (pc) => [VP.VP_STEPA, VP.VP_STEPB, VP.VP_STEP].some((a) => pc >= a && pc < a + SW_LEN);
const romH = fw('rom.h'), rom = [...romH.split('{')[1].split('}')[0].matchAll(/0x([0-9a-f]{2})/g)].map((m) => parseInt(m[1], 16));
const MENU_CS = rom[0x1ffa] | rom[0x1ffb] << 8;		// the menu's CARTCS: the OS's cold start reaches it (button=)
const clip = readFileSync(clipPath), fpal = !NES && clip[5] === 1, fgrey = clip[6] === 2, fpacked = clip[7] & 1, SW = NES || fgrey ? 0 : 1;		// SW: APAC's swap, every other field
// FILE.expect: u32 the sound's rate (mHz), u32 records; a record: u8 a picture comes with it, u32 samples, the samples, the picture shown
// (a console's: an empty one; its pictures are the windows the fields name)
const expect = NES ? Buffer.alloc(8) : readFileSync(clipPath.replace(/\.A8V$/i, '.expect')), RATE = expect.readUInt32LE(0), NEXP = expect.readUInt32LE(4);
const recs = [];		// { start: its first sample's number, n, snd: offset of its sound, pic: of its picture }
let TOTAL = 0;
for (let r = 0, at = 8; r < NEXP; r++) { const n = expect.readUInt32LE(at + 1); recs.push({ start: TOTAL, n, snd: at + 5, pic: at + 5 + n }); TOTAL += n; at += 5 + n + PIC + ROWS; if (r === NEXP - 1 && at !== expect.length) throw new Error('not a .expect file'); }
if (!NES && fpal !== gpal && CTL !== 'nomap') {		// another standard's file than the GTIA's: the firmware maps the colours (video.h), the expected pictures are mapped here
	// colortab.h's bytes, read as text: the firmware's own table (shared: 32,768 entries a direction aren't written twice), used a pixel at a
	// time in this file's words, so what is checked is the firmware's lookups, windows and COLBKs; the table's values are test_video.c's and
	// tools/a8video/tests/test_colortab.py's to check
	const ct = fw('colortab.h').split('{').slice(2).map((t) => t.match(/0x[0-9A-F]{2}/g).map(Number));
	if (ct.length !== 2 || ct[0].length !== 32896 || ct[1].length !== 32896) throw new Error('colortab.h');
	const t = ct[+fpal];
	for (let f = 0; f < NEXP; f++) {
		const p = expect.subarray(recs[f].pic);
		if (fgrey) {		// mode 2: every nibble a luminance (row 0's slice, hue 0: l' in the high nibble), every COLBK a tint (its row entry's)
			for (let i = 0; i < PIC; i++) p[i] = (t[128 + (p[i] >> 4) * 16] & 0xf0) | t[128 + (p[i] & 15) * 16] >> 4;
			for (let j = 0; j < ROWS; j++) p[PIC + j] = t[(p[PIC + j] >> 4) * 8] & 0xf0;
			continue;
		}
		for (let j = 0; j < ROWS; j += 2) {		// a row: luminance line j, hue line j + 1
			const row = (p[PIC + j] >> 4) * 8 + ((p[PIC + j + 1] >> 1) & 7);		// its tint and brightness / 2
			p[PIC + j] = t[row] & 0xf0;
			p[PIC + j + 1] = t[row] & 0x0e;
			for (let i = 0; i < LB; i++) {
				const l = j * LB + i, h = l + LB;
				const a = t[128 + row * 256 + (p[l] >> 4) * 16 + (p[h] >> 4)], b = t[128 + row * 256 + (p[l] & 15) * 16 + (p[h] & 15)];		// the two pixels: l' << 4 | h'
				p[l] = (a & 0xf0) | b >> 4;
				p[h] = (a & 15) << 4 | (b & 15);
			}
		}
	}
}

// ---- the Pico ----
const BOOTROM = new Uint32Array([...readFileSync(new URL('./vendor/rp2040js/demo/bootrom.ts', import.meta.url), 'utf8').matchAll(/0x[0-9a-f]{8}/g)].map((m) => Number(m[0])));
let sim, mcu, c1, tOff = 0;
// fault1=: arm, core 1's next instruction a HardFault (pinEvent: it made D0-D7 outputs for a cart read); at, frame: the fault's time (ns,
// -1 none) and frame; off: D0-D7 all inputs again (ns); again: their outputs since; e, bad, con, nf: errors, bad cart reads, contention and
// failures before it
const f1 = { arm: false, at: -1, off: -1, again: 0 };
// a Pico (CHIP_RESET HAD_RUN: the cart's reset button, the sled first): the UF2 and the file system, or (the button in mid-video) the last one's
// SRAM and flash, its timer from 0 again (the bus's time: its clock + tOff); core 1 is rp2040js's own (the boot ROM runs the firmware's
// launch) with its own SysTick (as bus_sim.mjs's c1: rp2040js has one, shared)
const pico = (from) => {
	sim = new Simulator(); mcu = sim.rp2040;
	mcu.logger = new ConsoleLogger(LogLevel.Error);
	mcu.loadBootrom(BOOTROM);
	if (from) { mcu.flash.set(from.flash); mcu.sram.set(from.sram); tOff = from.t; }
	else {
		const uf2 = readFileSync(uf2Path);
		for (let off = 0; off + 512 <= uf2.length; off += 512) mcu.flash.set(uf2.subarray(off + 32, off + 32 + uf2.readUInt32LE(off + 16)), uf2.readUInt32LE(off + 12) - 0x10000000);
		mcu.flash.set(readFileSync(fsPath), 1024 * 1024);
	}
	mcu.core.PC = 0x10000000;
	mcu.peripherals[0x40064].readUint32 = (off) => (off === 8 ? 0x10000 : 0);
	mcu.gpio[RD4].setInputValue(false);
	c1 = { t: sim.clock.nanos, core: mcu.core1, cur: false, sbase: 0, rvr: 0 };
	// the pins: every change rp2040js makes to a GPIO (its listeners), an output's start (Low 0, High 1; the rest are an input's) at the
	// bus's time, the time of the core that made it; core 0's reset of core 1 after VID_QUIT (the PSM's FRCE_OFF): D0-D7 then
	for (let p = 0; p < 30; p++) mcu.gpio[p].addListener((v, was) => {
		const t = (c1.cur ? c1.t : sim.clock.nanos) + tOff;
		if (v < 2 && was > 1) pinEvent(p, t);
		else if (v > 1 && f1.at >= 0 && f1.off < 0 && !driven().oe) f1.off = t;		// (fault1=: D0-D7 inputs again)
	});
	const reset1 = mcu.setCore1Reset.bind(mcu);
	mcu.setCore1Reset = (held) => { if (held && quit && !BTN && !c1r) c1r = { t: sim.clock.nanos + tOff, oe: driven().oe }; reset1(held); };
	const read32 = mcu.readUint32.bind(mcu), write32 = mcu.writeUint32.bind(mcu);
	mcu.readUint32 = (a) => ((a >>>= 0), isSyst(a) ? syst1(a) : read32(a));
	mcu.writeUint32 = (a, v) => { a >>>= 0; if (isSyst(a)) syst1(a, v >>> 0); else write32(a, v); };
};
const isSyst = (a) => c1.cur && a >= 0xe000e010 && a <= 0xe000e01c;
const syst1 = (a, v) => {
	if (v === undefined) return a === 0xe000e018 ? (0x1000000 - Math.round((c1.t - c1.sbase) * mcu.clkSys / 1e9)) & 0xffffff : a === 0xe000e014 ? c1.rvr : 5;
	if (a === 0xe000e018) c1.sbase = c1.t; else if (a === 0xe000e014) c1.rvr = v;
};
pico();
const mapText = readFileSync(mapPath, 'utf8');
const symbolAt = (name) => { const m = mapText.match(new RegExp(`^\\s+0x([0-9a-f]+)\\s+${name}(\\s*=.*)?\\s*$`, 'm')); if (!m) throw new Error(`symbol ${name} not in ${mapPath}`); return parseInt(m[1], 16) - 0x20000000; };
const S = Object.fromEntries(['cart_ram', 'cart_d5xx', 'vid_seq', 'vid_ready', 'vid_ring', 'vid_underruns', 'vid_stop_req', 'vid_mstd'].map((n) => [n, symbolAt(n)]));
const sectionAt = (n) => parseInt((mapText.match(new RegExp(`^ \\.bss\\.${n}\\s+0x([0-9a-f]+)`, 'm')) ?? fatal(`.bss.${n} not in the map`))[1], 16) - 0x20000000;	// (a static: its section)
const AR_VID_STREAM = 44352;	// arena.h: the stream's place in cart_ram (vid_s)
if (NES) Object.assign(S, CV ? { cv: symbolAt('cv') } : SMS ? { pad: S.cart_ram + 44352 + 571 } : { pad1: symbolAt('PAD1_Latch'), pad2: symbolAt('PAD2_Latch') }, { ns_time: sectionAt('ns_time'), ns_n: sectionAt('ns_n'), ns_bot: sectionAt('ns_bot') });	// (InfoNES's pads; arena.h's AR_NES_HEAP, sms_t's pad, 0 down; cv_t; nes_time_t's n first; the fields made; the bottom views)
const hasSled = /\semulate_reset_sled_ras\s*$/m.test(mapText);
const u32 = (a) => mcu.sramView.getUint32(a, true), u16 = (a) => mcu.sramView.getUint16(a, true);
const stepAt = () => S.cart_ram + AR_VID_STREAM + STEP_AT;


// ---- checks' bookkeeping (a control's own failure is counted in every message, shown or not) ----
const failures = [];
let errors = 0, own = 0, ownFirst = '';
function fail(m) { if (OWN && OWN.test(m) && !own++) ownFirst = m; if (failures.length < 12) failures.push(m); }
function err(m) { errors++; fail(`frame ${frames}: ${m}`); }
function fatal(m) { throw new Error(m); }
const bus = { reads: 0, bad: 0, contention: 0 };
// the pins (pico()'s listeners): GPIO p made an output at time t (ns). Only D0-D7 (13-20), RD4 and RD5 ever are; D0-D7 only in a
// cycle that is a cart read (or the OS's write to the window: every engine drives it as for a read, the OS's RAM and cart tests).
// ever: the GPIOs made outputs; d, dBad: the cycles D0-D7 were made outputs in, those not a cart read; sess: the session's cycles
const PINS_OUT = 0xff << DATA_SHIFT | 1 << RD4 | 1 << RD5, pins = { ever: 0, k: -1, d: 0, dBad: 0, sess: 0 };
const set = (m) => { const r = []; for (let p = 0; p < 30; p++) if (m >> p & 1) { const q = p; while (m >> (p + 1) & 1) p++; r.push(p - q > 1 ? `${q}-${p}` : p > q ? `${q}, ${p}` : `${q}`); } return `{${r.join(', ')}}`; };	// (three or more in a row as a-b)
let c1r = null;		// core 1's reset after VID_QUIT: its time, D0-D7's output enables then
function pinEvent(p, t) {
	pins.ever |= 1 << p;
	if (!(PINS_OUT >> p & 1)) return err(`GPIO ${p} made an output`);
	const k = Math.floor(t / T);
	if (p < DATA_SHIFT || p > DATA_SHIFT + 7 || k === pins.k) return;		// (D0-D7 together: a cycle once)
	const c = at(k);
	pins.k = k; pins.d++;
	if (f1.at >= 0) f1.again++;		// fault1=: outputs again after core 1's fault
	else if (C1F >= 0 && vid && frames >= C1F && c1.cur && c.cart && c.rw) f1.arm = true;
	if (!(c.cart && (c.rw || os && c.region === 's5'))) { pins.dBad++; err(`D0-D7 made outputs in cycle ${k}: ${c.kind ? 'ANTIC' : '6502'} ${c.rw ? 'read' : 'write'} $${c.addr.toString(16)} (${c.region}), not a cart read`); }
}

// ---- the Atari's side: RAM, chips, the beam ----
const ram = new Uint8Array(65536), IDLE = 0x600, wr = (a, v) => 0x10000 | a | (v << 17);
let vid = false, line = 0, col = 0, frames = 0, bc = 0;			// the beam, from the 6502's start: line 200, cycle 0
let dmactl = 0, dlistReg = 0, consol = 7, skstat = 0xff, trig0 = 1, trig1 = 1, porta = 0xff, kbcode = 0x0c;	// (KBCODE: the menu's RETURN)
// the pots (HRM 5.9, vsim.c's model): the latched counts (the OS's last scan, final, till the first POTGO: 1 on a Joy2B+
// line, 228 with nothing there), those latched since POTGO (bit i), the last POTGO's bus cycle, the Joy2B+ buttons down
// (bit 2p its button 2, 2p + 1 its button 3, port p); make() latches a line at each scan line's start
const pot = [0, 1, 2, 3].map((i) => (JOY >> (i >> 1) & 1 ? 1 : 228));
let potUp = 15, potgo = -1e9, jdown = 0;
// RESET (reset=): NMIEN, NMIST, the 6502's NMI line; the PIA's port B (ORB, DDRB, PBCTL: an XL's memory, bit 7 the self-test ROM at $5000);
// os: the 6502 is in the OS (no player checks) from the cold start or an NMI to its next block; held: an XL's RESET, bus cycles left;
// rs: the press (at, until: its bus cycles; n: the vertical blanks that saw it held; acc: fields started before it; back, fseq: the
// frame and field the player came back in); ev: what happened, in order; pcs: the OS's last opcode addresses; s5w: its writes to
// $A000-$BFFF; frames0: the player has started (frames count from there, as without reset=)
let nmien = 0, nmist = 0x1f, nmi = false, orb = 0xff, ddrb = 0xff, pbctl = 0x3c, os = false, held = 0, s5w = 0, frames0 = false;
const rs = { at: -1, until: 0, n: 0 }, ev = [], pcs = [];
let wrEnd = 0, jvbs = 0, snds = 0, accepted = 0, haltUntil = 0, opPC = 0, blk = 0, running = false, starts = 0, priorW = 0, lateWsync = 0, fields = 0, quit = false, fadeDone = false;
let pw = 0, bk = -1;		// a .NES: nplayer's PRIOR writes since the last VID_FIELD or VID_START; COLBK as last written (-1: never)
let wk = { k: -9, r: 0 }, qk = 0;		// the last write the cart works on ($D5xx, WSYNC): its bus cycle, its register; VID_QUIT's cycle
let menuBack = false, menuK = 0;		// the 6502 saw the menu's $11 at $D500 after the session; the bus cycle after its ROM's reads
let rec = 0, imgPage = -1, mute = -1;	// the record core 1 serves (WSYNC writes since VID_START or VID_FIELD); the image's page it serves (VID_IMG); gone's mute's bus cycle
// the cart's button (button=): state 1 the Pico in reset (from bus cycle at to end), 2 the second Pico; the steps' AUDC writes
// from at to the mute; the bus cycles of the reboot, of COLDSV (and the menu served then), of the OS at the menu's CARTCS
const btn = { state: 0, at: 0, end: 0, garbage: 0, reboot: -1, cold: -1, served: false, menu: -1, hand: 0 };
let rng = 12345;
const rnd = () => (rng = (Math.imul(rng, 1103515245) + 12345) >>> 0) >>> 24;
const hist = [];		// the last 4,096 cycles made (k & 4095): the raw ring's check (vtrace)
const near = [0, 0, 0], writes = {};	// ANTIC's playfield fetches 1, 2, 3 bus cycles after a WSYNC write; the writes by register
const keyDown = (k) => {
	if (k in KB) { skstat &= 0xfb; kbcode = KB[k]; } else if (STICK.includes(k)) porta &= ~(1 << STICK.indexOf(k)) & 0xff;
	else if (k === 'shift') skstat &= 0xf7; else if (k === 'fire') trig0 = 0; else if (k === 'fire2') trig1 = 0;
	else if (k.startsWith('joy')) jdown |= 1 << ((k[4] === 'b') * 2 + +k[3] - 2);
	else consol &= { option: 3, select: 5, start: 6 }[k];
};
const setKeys = () => {		// every key up, then those down this frame: KEY; a console's ESC (ESC_AT), P (pause=) and keys='s
	consol = 7; skstat = 0xff; trig0 = trig1 = 1; porta = 0xff; jdown = 0;
	if (frames >= KEY_AT && frames < KEY_AT + KEY_FRAMES) keyDown(KEY);
	if (NES && frames >= ESC_AT && frames < ESC_AT + KEY_FRAMES) keyDown('esc');
	for (const [f, k] of KEYS) if (frames >= +f && frames < +f + 2) keyDown(k);
	if (PAUSE >= 0 && ((frames >= PAUSE && frames < PAUSE + 4) || (frames >= PAUSE + 7 && frames < PAUSE + 9))) keyDown('p');
};

// what the file must give (tests/video/vpos.h's rules, from the file's description and the machine's field times, not from video.c):
// the file is a row of records, each a number of sound samples at the file's rate and the picture that shows while they play. The
// machine plays a sample a line; the position goes on by `step` file samples a line (16 bits of fraction, the sample it is in plays),
// after the last sample the first again, the fraction dropped. The step is the machine's, measured: core 1 stamps each field but
// the first when it starts (us, the Pico's timer); before field N (5 on) is made the stamp of field N - 4 comes in. A stamp less the
// one before is a field's time; the last 16 that fit are kept, and with 16 kept the step is rate (mHz) x their sum x 65536 /
// (16 x lines x 1e9) to the nearest, before that what it was (1.0 at first: field 21's is the first measured). A field time fits
// when it is under 65,536 us and, if any are kept, within 1/8 of their mean (|n x d - sum| <= floor(sum / 8)); the first stamp
// has none before it and gives no field time. One that doesn't is left out; the 8th in a row: the kept ones go, the measure starts again.
// (No slip is made in this simulation: vsim.c has the faults. Every field time here fits.) A field shows the picture of the
// record its last line is in. The stamps are the firmware's own (vid_field_t.t, read when the field comes up), each checked against
// this machine's time of the VID_REG_FIELD write. Controls: norate: the step 1.0 always; nominal: the stamps the standard's own
// field times, whatever this machine's
const stamps = [], fx = [], fwStep = [];		// field N: its stamp; { snd: its lines' levels, rec: its picture's record, step }; the firmware's step
let px = { i: 0, frac: 0 }, stampWorst = 0, fieldAt = 0, wraps = 0;
const clk = { last: 0, kept: [], bad: 0, step: 65536 };
const stepOf = (N) => {
	if (CTL === 'norate') return 65536;
	if (N > 4) {
		const t = CTL === 'nominal' ? Math.floor((N - 4) * NOMINAL * 114 * LN / 1000) + 100000 : stamps[N - 4];
		const d = clk.last ? (t - clk.last) >>> 0 : 65536, sum = clk.kept.reduce((a, b) => a + b, 0), n = clk.kept.length;
		clk.last = t;
		if (d >= 65536 || (n && Math.abs(n * d - sum) > Math.floor(sum / 8))) { if (++clk.bad === 8) { clk.kept = []; clk.bad = 0; } }
		else {
			clk.bad = 0;
			if (clk.kept.push(d) > 16) clk.kept.shift();
			if (clk.kept.length === 16) { const den = 16n * BigInt(LN) * 1000000000n; clk.step = Number((BigInt(RATE) * BigInt(clk.kept.reduce((a, b) => a + b, 0)) * 65536n + den / 2n) / den); }
		}
	}
	return clk.step;
};
const recOf = (i) => { let lo = 0, hi = NEXP; while (hi - lo > 1) { const m = (lo + hi) >> 1; if (recs[m].start <= i) lo = m; else hi = m; } return lo; };
const expTo = (seq, fade) => {
	for (let N = fx.length; N <= seq; N++) {
		if (fade && N === seq) { fx.push({ snd: null, rec: fx[N - 1].rec }); break; }		// (the fade shows the field before's picture; nothing of the file plays)
		const step = stepOf(N), snd = new Uint8Array(LN);
		let rec = 0;
		for (let k = 0; k < LN; k++) {
			rec = recOf(px.i);
			const s = expect[recs[rec].snd + px.i - recs[rec].start], lv = fpacked ? s : Math.floor(s * 60 / 255 + 0.5);
			snd[k] = N || CTL === 'nofade' ? lv : Math.floor(lv * k / (LN - 1));		// (field 0: up from silence)
			px.frac += step; px.i += px.frac >>> 16; px.frac &= 0xffff;
			if (px.i >= TOTAL) { px.i = px.frac = 0; wraps++; }
		}
		fx.push({ snd, rec, step });
	}
	return fx[seq];
};
let fcache = { seq: -1, dl: NDL }, hostSeen = [];		// (hostSeen[d]: a .NES's field N - d's picture, host=; d 1: TWO)
// a .NES's fields as core 0 made them: nAt[f] nes_time_t's frames timed then (the emulator's frames), pubAt[f] the Atari's frame;
// winOf[f] the window field f showed. A field made with no frame timed since the one before is a pause's (the stop's fade
// too, the field after its frame's: field() knows it by its missing marker)
const nAt = [], pubAt = [], winOf = [], paused = (f) => f > 1 && nAt[f] === nAt[f - 1] && f !== fadeSeq;
let fadeSeq = -1;
// ring slot i's place (vid_field_t: code[CODE], u16 lines, win, next, u32 t; its size: where ring[0]'s next is, a video's
// and a .NES's alike), field seq's (a video's: seq % RING)
const slotAt = (i) => { const ring = u32(S.vid_ring), base = ring - 0x20000000; return base + i * (u32(base + CODE + 8) - ring); };
const slot = (seq) => slotAt(seq % RING);
// a .NES: core 1's seq counts slots. The slot it entered at a VID_FIELD: the one stamped within 2 us of the write
// (exactly one); VID_START keeps it. A top: a new field (the last top's + 1) or, the same top, the same field again
// (an underrun); its picture read then from both views (NES lines below 192 from its window, the rest from its
// bottom's), its window cur * 2 + (n & 1), its bottom's view ns_bot's of the same buffer, 200 and LN - 201 records,
// the fade by the bottom's last marker. A bottom: entered from its own top only
let cur = 0, curF = 0, splits = 0, afterStart = false;
// A .GB's, .A26's: field f is the harness's frame nAt[f], in the picture that frame was drawn in (of three in turn, frame 0 in the second), its
// levels up from silence after a pause and in field 0; a field with no frame of its own (a pause's, the stop's fade) shows it again, its
// levels down to 0 from the field before's last (video.h's fades). fcache: that frame, its display list, the field's levels
let sndWas = [];		// (the field before's levels)
const cvField = (f) => {
	const h = cvHost(nAt[f]), again = (n) => n > 0 && nAt[n] === nAt[n - 1], w = (nAt[f] + 1) % 3;
	if (winOf[f] !== w) err(`field ${f}, frame ${nAt[f]}, shows picture ${winOf[f]}, want ${w}`);
	if (again(f)) h.snd = sndWas.map((s) => s.map((_, k) => Math.floor(s[LN - 1] * (LN - 1 - k) / (LN - 1))));
	else if (!f || again(f - 1)) h.snd = h.snd.map((s) => s.map((v, k) => Math.floor(v * k / (LN - 1))));
	cvRows.add(`${h.y0 + 8}-${h.y0 + 7 + h.ny}`);
	return { h, g: nAt[f], dl: dlOf(h.y0, h.ny, 14) };
};
const nesField = (seq) => {
	if (seq) {
		const n = [0, 1, 2, 3].filter((i) => Math.abs(u32(slotAt(i) + CODE + 12) - fieldAt / 1000) <= 2);
		if (n.length !== 1) err(`VID_FIELD ${seq}: ${n.length} slots stamped within 2 us of its write (${(fieldAt / 1000).toFixed(1)} us)`);
		else cur = n[0], stampWorst = Math.max(stampWorst, Math.abs(u32(slotAt(cur) + CODE + 12) - fieldAt / 1000));
	}
	if (cur & 1) {
		if (fcache.top !== cur - 1) err(`field ${fcache.f}: the bottom of slot ${cur - 1} entered from slot ${fcache.slot}`);
		return (fcache = { ...fcache, seq, slot: cur });
	}
	curF = !seq ? 0 : curF + (cur !== fcache.top);
	const fld = curF, t = slotAt(cur), b = slotAt(cur + 1), nt = u16(t + CODE), nb = u16(b + CODE);
	const tw = u32(t + CODE + 4) - 0x20000000, bw = u32(b + CODE + 4) - 0x20000000, pic = new Uint8Array(PIC + ROWS);
	for (let j = 0; j < ROWS; j++) { const y = FIRST - 8 + j, a = (y < 192 ? tw : bw) + nesAt(y); pic.set(mcu.sram.subarray(a, a + LB), j * LB); }
	if (fcache.h && fcache.f !== fld) sndWas = fcache.h.snd;		// (not the same field again)
	fcache = { seq, slot: cur, top: cur, f: fld, fade: mcu.sram[b + nb * STRIDE + 7] === 0, pic, dl: NDL };
	if (fcache.fade) fadeSeq = fld;
	if (HOST && HOST.n - fld >= 0 && HOST.n - fld <= TWO) hostSeen[HOST.n - fld] = pic;
	winOf[fld] = (tw - S.cart_ram) / 8192;		// HIP: field n window cur * 2 + (n & 1); a pause's the pair of the field before
	if (CV) Object.assign(fcache, cvField(fld));
	else if ((winOf[fld] & 1) !== (fld & 1)) err(`field ${fld} shows window ${winOf[fld]}`);
	if (bw !== u32(S.ns_bot + 4 * winOf[fld]) - 0x20000000) err(`field ${fld}: its bottom's view isn't ns_bot[${winOf[fld]}]`);
	if (!CV && paused(fld) && fld && winOf[fld - 1] !== undefined && winOf[fld] >> 1 !== winOf[fld - 1] >> 1) err(`field ${fld}, paused, shows window ${winOf[fld]}, the field before ${winOf[fld - 1]}`);
	if (fcache.fade && stopFrame < 0) { stopFrame = frames; if (frames < ESC_AT) err('stopped before ESC'); }		// (the session's stop: its fade)
	if (nt !== 200 || nb !== LN - 201) err(`field ${fld}: ${nt} and ${nb} lines built, the machine's ANTIC has ${LN} lines (200 and ${LN - 201} wanted)`);
	return fcache;
};
const field = () => {		// the field core 1 plays: its records; the fade's last has no marker (a .NES: nesField)
	const seq = u32(S.vid_seq);
	if (fcache.seq !== seq && NES) return nesField(seq);
	if (fcache.seq !== seq) {
		const f = slot(seq), n = u16(f + CODE);
		fcache = { seq, fade: mcu.sram[f + n * STRIDE + 7] === 0 };
		if (fcache.fade) fadeSeq = seq;
		if (n !== LN) err(`field ${seq}: ${n} lines built, the machine's ANTIC has ${LN} lines`);
		if (seq > 0) {		// core 1's stamp of this field's start, against the bus's own time of the write (fieldAt, ns)
			stamps[seq] = u32(f + CODE + 12);
			const d = Math.abs(stamps[seq] - fieldAt / 1000);
			stampWorst = Math.max(stampWorst, d);
			if (d > 2) err(`field ${seq}: stamped ${stamps[seq]} us, its VID_REG_FIELD write was at ${(fieldAt / 1000).toFixed(1)}`);
		}
	}
	return fcache;
};
const expPic = (seq, fade) => (NES ? fcache.pic : expect.subarray(recs[expTo(seq, fade).rec].pic));		// (a .NES: field()'s, just called)
const expSnd = (seq, k) => expTo(seq, false).snd[k];

// the 6502's writes to the chips (vsim.c's wr8): the cycle c has its beam position
const audc = [0, 0, 0, 0];
let fadeLevel = 99, pzLevel = { seq: -1 };
const blockWrite = (a, v, c) => {		// (blk: the step's line, its record's: the one its WSYNC write left, less 1)
	if (btn.state) { if ((a >> 8) === 0xd2 && mute < 0) btn.garbage++; return; }		// (the button: the bytes are anything)
	if (!running) return err(`a step's write to $${a.toString(16)} before the field started`);
	const f = field(), seq = NES ? f.f : f.seq;
	if (!NES && (a === 0xd01b || a === 0xd01a)) {		// (nplayer's steps write neither: a step's write of one fails below)
		const l = c.col === 113 ? c.line + 1 : c.line, cy = c.col === 113 ? 0 : c.col + 1;		// (vsim.c: the position after the cycle)
		const before = (cy >= 100 ? l + 1 : l) % LN, reg = a === 0xd01b ? 'PRIOR' : 'COLBK';
		if (!(cy >= 100 || cy <= 20)) err(`${reg} written mid-line ${l} at cycle ${cy}`);
		if (blk !== before) err(`block ${blk}'s ${reg} lands before line ${before} (cycle ${cy})`);
		if (a === 0xd01b) priorW++;
		const j = blk - FIRST, src = j ^ (seq & SW), shown = j >= 0 && j < ROWS, e = expPic(seq, f.fade);
		const want = a === 0xd01b ? (!shown ? 0x41 : src & SW ? 0xc1 : 0x41) : shown ? e[PIC + src] : 0;	// (GTIA 9, 10, 11)
		if (v !== want) err(`field ${seq}, line ${blk}: ${reg} $${v.toString(16)}, the picture's line ${src} wants $${want.toString(16)}`);
		return;
	}
	const voice = [0xd201, 0xd203, 0xd205, 0xd207].indexOf(a);
	if (voice < 0) return err(`a step writes $${a.toString(16)}`);
	audc[voice] = v;
	if (voice !== 3) return;
	let level = 0;
	for (let i = 0; i < 4; i++) { if ((audc[i] & 0xf0) !== 0x10) err(`field ${seq}, line ${blk}: AUDC${i + 1} $${audc[i].toString(16)} isn't volume only`); level += audc[i] & 15; }
	if (f.fade) {		// the fade: down to 0 by its last line
		if (level > fadeLevel) err(`the fade's level goes up at line ${blk}`);
		fadeLevel = level;
		if (blk === LN - 1) fadeDone = level === 0;
	} else {
		snds++;
		if (NES && paused(seq)) {		// a pause's: the first faded to 0 by its last line, none after (the emulator's levels: not modelled)
			if (pzLevel.seq !== seq) pzLevel = { seq, v: 99 };
			if (paused(seq - 1) ? level : level > pzLevel.v || (blk === LN - 1 && level)) err(`field ${seq}, paused, line ${blk}: sound level ${level}${paused(seq - 1) ? '' : `, the line before ${pzLevel.v}`}`);
			pzLevel.v = level;
		}
		if (NES) return;
		const want = expSnd(seq, blk) + (CTL === 'snd' ? 1 : 0);
		if (level !== want) err(`field ${seq}, line ${blk}: sound level ${level}, the file's sound wants ${want}`);
	}
};
// a .GB, .A26: a line as GTIA and POKEY have it at its cycle 105 (after the split 200's last writes come at 65): the 40 bytes ANTIC fetched (20-98) through the four colours as last
// written, black where it fetched none, a pixel at a time against the harness's; the levels AUDC1-4 hold. A colour written while the picture
// shows (cycles 24-103) is an error of its own. cf: the field, till its last line, where the 6502 has already taken core 1 to the next
const chip = new Uint8Array(0x300), pfb = new Uint8Array(LB), cvRows = new Set();		// GTIA's and POKEY's registers as written ($D000 on); this line's bytes
// what cplayer sets once: four black players in front, quad width, over the borders; no missile, no GTIA mode; the Game Boy's white
const ONCE = Object.entries({ 0: 16, 1: 208, 2: 16, 3: 208, 8: 255, 9: 255, 10: 255, 11: 255, 13: 255, 14: 255, 15: 255, 16: 255, 17: 0, 18: 0, 19: 0, 20: 0, 21: 0, 27: 1, ...(CV === 'GP' ? { 24: 14 } : {}) });
let pfc = 0, cf = null, cvLit = 0;		// this line's bytes so far; the pixels compared that aren't black
const cvLine = () => {
	if (line < LN - 1) cf = field();
	const { f, g, h } = cf, y = line - 8 - h.y0, on = y >= 0 && y < h.ny, col = [0x1a, 0x16, 0x17, 0x18].map((r) => chip[r]);
	if (pfc !== (on ? LB : 0)) err(`field ${f}, line ${line}: ANTIC fetched ${pfc} bytes, want ${on ? LB : 0}`);
	for (let x = 0; x < 160; x++) {
		const v = col[on ? pfb[x >> 2] >> (6 - 2 * (x & 3)) & 3 : 0], w = on ? h.px[y * 160 + x] : 0;
		if (w) cvLit++;
		if (v !== w) { err(`field ${f}, row ${y + h.y0}, pixel ${x} is $${v.toString(16)}, the harness's frame ${g} has $${w.toString(16)}`); break; }
	}
	const au = [1, 3, 5, 7].map((r) => chip[0x200 + r]), lv = au.map((v) => v & 15), got = CV === 'GP' ? [lv.reduce((a, v) => a + v)] : lv;
	if (au.some((v) => v >> 4 !== 1)) err(`field ${f}, line ${line}: AUDC1-4 $${au.map((v) => v.toString(16)).join(' $')}, not volume only`);
	h.snd.forEach((s, c) => { if (got[c] !== s[line]) err(`field ${f}, line ${line}: a level of ${got[c]} in channel ${c}, frame ${g}'s sound wants ${s[line]}`); });
	snds++;
	if (cf.fade && line === LN - 1) fadeDone = !got.some((v) => v);
};
const coreWrite = (r, v, c) => {		// $D5xx: core 1's registers
	writes[r] = (writes[r] ?? 0) + 1;
	const split = NES && r === REG_FIELD && !(field().slot & 1);		// (a .NES: a VID_FIELD from a top, the split: in line 199, the field's checks run on)
	if (CV && r === REG_FIELD && !split && running) for (const [n, w] of ONCE) if (chip[n] !== w) err(`field ${cf && cf.f}: $D0${(+n).toString(16).padStart(2, '0')} holds $${chip[n].toString(16)}, set once to $${w.toString(16)}`);
	if (NES && !CV && (r === REG_FIELD || r === REG_START) && !split) {		// nplayer: its PRIOR once between two field ends (none or one before a VID_START: rinit's, a resync's); COLBK rinit's 0
		if (r === REG_FIELD ? running && pw !== 1 : pw > 1) err(`field ${u32(S.vid_seq)}: PRIOR written ${pw} times before ${REGS[r]}`);
		if (bk !== 0) err(`field ${u32(S.vid_seq)}: COLBK $${bk.toString(16)} at ${REGS[r]}, rinit's 0 wanted`);
		pw = 0;
	}
	if (r === REG_IMG) imgPage = v & 1;
	else if (split) {
		if (rec !== 201 || c.line !== 199) err(`the split's VID_FIELD in line ${c.line} after ${rec} WSYNC writes (line 199, 201 wanted)`);
		splits++; fieldAt = wrEnd;		// (rec and blk run on: the bottom's record 0 is line 200's)
	} else if (r === REG_FIELD) {
		if (running && rec !== LN && !(NES && afterStart && !rec)) err(`a field of ${rec} lines (WSYNC writes), the machine's ${LN}`);		// (a RESET's tag step: 0)
		rec = 0; blk = -1; fields++; fieldAt = wrEnd; afterStart = false;		// (the write's cycle ends: core 1 has taken it)
	} else if (r === REG_START) {
		if (v !== MACH) err(`VID_START's data $${v.toString(16)}, the machine's $${MACH.toString(16)}`);
		if (running) err('VID_START after the field had started: the 6502 resynced');
		running = false; starts++; rec = 0; blk = -1; imgPage = -1; fadeLevel = 99; afterStart = true;		// (after RESET mid-clip: the field from its first record, a fade too)
	} else if (r === REG_QUIT) qk = quit ? qk : wk.k, quit = true;		// (qk: the first; gone writes one a field until the menu answers)
};
const vcount = (c) => { const n = c.line + (c.col >= 111); return (n === LN && c.col > 111 ? 0 : n) >> 1; };		// (the last line's 111: LN / 2)

// ---- ANTIC (vsim.c: the display list from line 8 of each frame, then each line's fetches; antic.vhdl's cycles) ----
let aOn = false, dlp = 0, dlStart = 0, aBlank = 0, aMode = false, aIns = false, aAddr = false, aJvb = false, ctr = 0, pfFirst = -1, pfN = 0, pfLast = -1, aH = 1, aRow = 0;
const PF0 = CV ? 20 : 26;		// a mode line's 40 bytes, every other cycle from here: 20-98 for cplayer, whose loop has no cycle to spare (the MiSTer core's RTL's, as tests/test_cplayer.py and vsim.c have them); a .NES and the videos keep 26-104
const antic = () => {		// the beam's cycle: an ANTIC cycle [address, kind], or null
	if (btn.state) return null;		// (the cart's button: the list is anything from there; gone turns DMA off)
	if (col === 7 && line === 248) {		// vertical blank: the VBI (NMIEN bit 6); a 400/800's RESET, held at two of them in a row (RNMI)
		nmist = (nmist | 0x40) & ~0x80;
		if (nmien & 0x40) nmi = true;
		if (RST && !XL && rs.at >= 0 && (bc < rs.until ? ++rs.n === 2 : (rs.n = 0))) { nmist |= 0x20; nmi = rs.hit = true; ev.push(`frame ${frames}: RNMI (NMIST $${nmist.toString(16)})`); }
	}
	if (col === 0) {
		if (line === 8) { aOn = !!(dmactl & 0x20); dlp = dlStart = dlistReg; aBlank = aRow = 0; pfFirst = -1; pfN = 0; }
		aMode = aIns = aAddr = false;
		if (aOn) { if (aRow > 0) { aRow--; aMode = 'ch'; } else if (aBlank > 0) aBlank--; else aIns = true; }		// (a blank instruction's other lines fetch nothing)
	}
	if (col === 1 && aIns) return [dlp, 'dl'];						// the instruction at 1, an LMS's or JVB's address at 6 and 7
	if ((col === 6 || col === 7) && aAddr) return [dlp, 'dx'];
	if (col >= 25 && col <= 57 && ((col - 25) & 3) === 0) return [line & 0xff, 'ref'];
	if (aMode && col >= PF0 && col < PF0 + 80 && !(col & 1)) return aMode === 'ch' ? [0xe000 | ((col - PF0) >> 1), 'ch'] : [(ctr & 0xf000) | ((ctr + ((col - PF0) >> 1)) & 0xfff), 'pf'];
	return null;
};
// a mode line (aH: its scan lines; mode 2's later ones fetch the OS's characters, here 40 bytes of its ROM: the cart sees none of it)
const pfLine = () => { aMode = true; aRow = aH - 1; if (aH > 1) return; if (pfFirst < 0) pfFirst = line; pfN++; pfLast = line; };
let lo = 0;
const anticDone = (c) => {		// its byte is in
	const b = c.got < 0 ? 0xff : c.got;
	if (c.kind === 'dl') {
		dlp++;
		const m = b & 15;
		if (m === 0) aBlank = (b >> 4) & 7;
		else if (m === 1) { if (b !== 0x41) err(`display list: $${b.toString(16)}`); aAddr = aJvb = true; }
		else if (m === (CV ? 14 : 15) || (m === 2 && dlStart !== VP.VP_DLIST)) { aH = m === 2 ? 8 : 1; if (b & 0x40) aAddr = true; else pfLine(); }		// (2: the OS's screen)
		else { err(`display list: $${b.toString(16)}`); aOn = false; }
	} else if (c.kind === 'dx') {
		dlp++;
		if (c.col === 6) { lo = b; return; }
		ctr = lo | (b << 8);
		if (!aJvb) return pfLine();
		aJvb = false; aOn = false; dlistReg = ctr;		// the JVB: the list's own start (the player's list checked)
		if (dlStart !== VP.VP_DLIST) return;
		jvbs++;
		if (ctr !== dlStart) err(`display list: JVB to $${ctr.toString(16)}, the list starts at $${dlStart.toString(16)}`);
		const p0 = CV ? fcache.h.y0 + 8 : FIRST, pn = CV ? fcache.h.ny : ROWS;
		if (pfFirst !== p0 || pfN !== pn || pfLast !== p0 + pn - 1) err(`display list: the picture's lines ${pfFirst}-${pfLast} (${pfN}), want ${p0}-${p0 + pn - 1}`);
		if (NES && c.line !== p0 + pn) err(`display list: the JVB on scan line ${c.line}, want ${p0 + pn}`);		// (240, 247: not mode F)
	}
};

// ---- the cycle provider: cycle k, from the 6502's request, or ANTIC's ----
const win = new Map();
let gk = 0, pend = 0, lastC = null, gen = null, want = undefined, done = false;
const regionOf = (a) => (a >= 0xa000 && a < 0xc000 ? 's5' : (a & 0xff00) === 0xd500 ? 'cctl' : a >= 0x8000 && a < 0xa000 && !XL ? 's4' : 'ram');
const staticByte = (a) => (NES && a >= 0xbe10 && a < 0xbe10 + fcache.dl.length ? fcache.dl[a - 0xbe10] : a >= (CV ? VP.VP_START : VP.VP_BASE) && a < VP.VP_BASE + VP.VP_LEN ? vplayer[a - VP.VP_BASE] : undefined);	// (a console's: the list, in every view)
// what isn't the cart's: RAM; the OS's ROM (an XL's from $C000, its self-test's 2K at $5000 with PORTB bit 7 low); the chips (TRIG2-3 1:
// an XL's TRIG3 is RD5, the cart's; the keys and sticks setKeys's: SKSTAT, CONSOL, TRIG0-1, PORTA, KBCODE; POKEY's and the PIA's
// others $FF: no IRQ; POT0-3 the pots' model's; GTIA's and ANTIC's others 0)
const portb = () => (orb & ddrb) | (~ddrb & 0xff);
const regRead = (a, c) => (a === 0xd014 ? (gpal ? 1 : 0x0f) : a === 0xd40b ? vcount(c) : a === 0xd20f ? skstat : a === 0xd01f ? consol : a === 0xd010 ? trig0 : a === 0xd011 ? trig1 :
	a === 0xd300 ? porta : a === 0xd209 ? kbcode : (a & 0xfffc) === 0xd200 ? pot[a & 3] :
	a === 0xd40f ? nmist : a === 0xd301 && XL ? portb() : a === 0xd012 || a === 0xd013 ? 1 : (a >> 8) === 0xd2 || (a >> 8) === 0xd3 ? 0xff : (a >> 11) === 0x1a ? 0 :
	OS && (a >= 0xd800 || (XL && a >= 0xc000)) ? OS[a - OSB] : OS && XL && !(portb() & 0x80) && a >= 0x5000 && a < 0x5800 ? OS[a + 0x8000 - OSB] : a >= 0xc000 ? 0xff : ram[a]);

function settle() {		// the last cycle's result: the CPU gets its byte, its write has its effect
	const c = lastC;
	if (!c) return;
	lastC = null;
	const d = c.k - wk.k;
	if (vid && c.cart && d <= 3 && !btn.state) {		// a cart access in the 3 bus cycles after a $D5xx or the WSYNC write: core 1's time; ANTIC's playfield after WSYNC: counted
		if (wk.r === WSYNC && c.kind === 'pf') near[d - 1]++;
		else err(`${c.kind ? 'ANTIC' : '6502'} ${c.rw ? 'read' : 'write'} $${c.addr.toString(16)} ${d} bus cycle${d > 1 ? 's' : ''} after a ${REGS[wk.r]} write`);
	}
	if (c.kind === 'pf') pfb[c.i] = c.got, pfc++;
	if (c.kind) return anticDone(c);
	if (c.halted) return;
	if (c.rw) {
		let v = c.cart ? (c.got >= 0 ? c.got : c.addr >> 8) : regRead(c.addr, c);
		if (c.addr === 0xd507 && vid && !os) { if (c.frames === MISS) v = 0; const was = running; running = v === VP.VP_MARK; if (running && !was && !accepted++ && CV) frames = -1; }		// the marker: core 1 has started (not the sign-in page's WAIT; a .GB's, .A26's frames count from its first field), or the end
		step(v);
	} else {
		const a = c.addr, v = c.data;
		if (CV && a >= 0xd000 && a < 0xd300) {
			chip[a - 0xd000] = v;
			if (a >= 0xd016 && a <= 0xd01a && running && c.col >= 24 && c.col < 104) err(`$${a.toString(16)} written mid-line ${c.line} at cycle ${c.col}`);
		}
		if (c.region === 'cctl') {
			if (vid && !btn.state) { wrEnd = (c.k + 1) * T; wk = { k: c.k, r: a & 0xff }; coreWrite(a & 0xff, v, c); }
			else if (btn.state === 2 && (a & 0xff) === 0xdf) { btn.hand++; quit = true; if (v !== VP.VP_CMD_NOP) err(`the hand-back's write to $D5DF $${v.toString(16)}, not CART_CMD_READER_CLOSE`); }
		}
		else if (c.cart) s5w++;		// (the OS's RAM and cart tests write $A000 and $BFFC: the window drives the bus as for a read, as every engine does at a cold start: not counted as contention)
		else if (a === 0xd40a) {		// WSYNC: the CPU waits for cycle 105 of this line (of the next, if past it); core 1 moves to the next record
			const cy = c.col === 113 ? 0 : c.col + 1;
			if (vid && !btn.state) { wk = { k: c.k, r: WSYNC }; writes[WSYNC] = (writes[WSYNC] ?? 0) + 1; if (rec < LN) rec++; blk = rec - 1; }
			if (cy >= WS) { if (!os) { lateWsync++; err(`a block ran past its line (WSYNC at line ${c.line} cycle ${cy})`); } haltUntil = c.bc + 1 + (114 - cy) + WS; }
			else haltUntil = c.bc + 1 + (WS - cy);
		} else if (a === 0xd400) dmactl = v;
		else if (a === 0xd402) dlistReg = (dlistReg & 0xff00) | v;
		else if (a === 0xd403) dlistReg = (dlistReg & 0xff) | (v << 8);
		else if (a === 0xd40e) nmien = v;
		else if (a === 0xd40f) nmist = 0x1f;
		else if (a === 0xd301) { if (pbctl & 4) orb = v; else ddrb = v; }
		else if (a === 0xd303) pbctl = v;
		else if ((a >> 8) === 0xd2 && opPC >= VP.VP_GONE && opPC < VP.VP_GONE + 14) { if (mute < 0) mute = c.bc; }		// gone's AUDC1-4 $10: POKEY silent
		else if ((a >> 8) === 0xd2 && mute >= 0 && !os) err(`POKEY written after the mute: $${a.toString(16)} at $${opPC.toString(16)}`);		// (to the cold start: the OS's then clears it)
		else if (a === 0xd20b) { potgo = c.bc; potUp = 0; }		// POTGO (the player's, the OS's VBI): the pots' next scan
		else if (vid && !CV && inStep(opPC)) blockWrite(a, v, c);
		else if (NES && !CV && a === 0xd01b && running && !btn.state) {		// nplayer's PRIOR, once a field after step 0 (record 32's +0): line 0, the field's
			const seq = field().f, want = seq & 1 && CTL !== 'hip' ? 0x81 : 0x41;
			priorW++, pw++;
			if (c.line !== 0) err(`field ${seq}: PRIOR written in line ${c.line}, not line 0`);
			if (v !== want) err(`field ${seq}: PRIOR $${v.toString(16)} once a field, the field wants $${want.toString(16)}`);
		} else if (a === 0xd01a) bk = v;		// (a .NES: rinit's, the OS's)
		else if (a < 0xa000) ram[a] = v;
		step();
	}
}
const step = (v) => { const r = gen.next(v); if (r.done) done = true; else pend = r.value; };

// RESET down (reset=): an XL's holds the 6502 (no cycles of its own: the bus idles), ANTIC (no beam, no DMA, no NMI) and the PIA
// in reset until it's let go; a 400/800's is only ANTIC's RNMI (antic())
const press = (k) => {
	rs.at = bc; rs.until = bc + Math.round(HOLD * 1e6 / T); rs.acc = accepted; rs.us = k * T / 1000;		// (us: the Pico's timer then)
	ev.push(`frame ${frames} line ${line} cycle ${col}: RESET down for ${HOLD} ms, the 6502 at $${opPC.toString(16)}${running ? ` (field ${u32(S.vid_seq)}, block ${blk})` : ''}, vid_ready ${u32(S.vid_ready)}`);
	if (!XL) return;
	held = rs.until - bc; rs.hit = true; running = false; os = true; dmactl = nmien = 0; nmi = aOn = aMode = false; line = col = 0; orb = ddrb = pbctl = 0;
};
function make(k) {
	settle();
	if (RST && frames0 && rs.at < 0 && frames === RST[0] && line === RST[1] && col === RST[2]) press(k);
	if (BTN && vid && !btn.state && frames === BTN[0] && line === BTN[1] && col === BTN[2]) {
		btn.state = 1; btn.at = bc; btn.end = bc + Math.round(HOLD * 1e6 / T); btn.seq = u32(S.vid_seq); btn.under = u32(S.vid_underruns);
		ev.push(`frame ${frames} line ${line} cycle ${col}: the cart's button, the Pico in reset ${HOLD} ms, the 6502 at $${opPC.toString(16)}`);
	}
	if (held && --held) return (lastC = hist[k & 4095] = { k, addr: IDLE, rw: 1, region: 'ram', halted: true, rd: ram[IDLE] });
	if (held === 0 && XL && rs.at >= 0 && !rs.up) { rs.up = true; ev.push(`RESET up: the 6502's reset sequence from $${opPC.toString(16)}`); haltUntil = 0; gen = play(opPC, true); pend = gen.next().value; }
	let c = { k, addr: IDLE, rw: 1 }, a;
	if (vid) {
		if (CV && col === 105) { if (!running && line !== LN - 1 || btn.state) cf = null; if (cf || running && !line) cvLine(); pfc = 0; }
		if (col === 0 && line === 0) setKeys();
		if (col === 0 && potUp !== 15) for (let i = 0, n = Math.floor((bc - potgo) / 114); i < 4; i++)		// the pots, a line at a time
			if (!(potUp >> i & 1) && ((JOY >> (i >> 1) & 1 && !(jdown >> i & 1)) || n >= 228)) { pot[i] = n >= 228 ? 228 : Math.max(1, n); potUp |= 1 << i; }
		a = antic();
		c.line = line; c.col = col; c.frames = frames; c.bc = bc;
	}
	if (a) {
		c.addr = a[0]; c.kind = a[1]; c.antic = true; c.cart = c.addr >= 0xa000 && c.addr < 0xc000;
		if (a[1] !== 'pf' && c.cart) c.exp = staticByte(c.addr);
		if (a[1] === 'pf') {
			c.i = (col - PF0) >> 1;
			const j = line - FIRST;
			if (running && j >= 0 && j < ROWS) {
				const f = field();
				if (NES && !c.i && (line !== pfFirst ? line === 200 && f.slot !== f.top + 1 : f.slot & 1))		// (a frame from its top; the split: NES 192 from the bottom)
					err(line !== pfFirst ? `field ${f.f}'s scan line 200 not from its bottom view (slot ${f.slot})` : `field ${f.f}'s first display line (scan line ${line}) from a bottom view (slot ${f.slot})`);
				c.exp = expPic(f.seq, f.fade)[(j ^ (f.seq & SW)) * LB + c.i];
			}
			if (c.i === 39) ctr = (ctr & 0xf000) | ((ctr + LB) & 0xfff);
		}
	} else {
		const p = pend, w = !!(p & 0x10000);
		c.addr = p & 0xffff; c.rw = w ? 0 : 1; c.data = (p >> 17) & 0xff;
		c.halted = vid && !w && bc < haltUntil;
		c.region = regionOf(c.addr);
		c.cart = c.region === 's5' || c.region === 'cctl';
		if (!w) c.exp = want ?? (c.cart && c.region === 's5' ? staticByte(c.addr) : c.region === 'cctl' && imgPage >= 0 ? vimg[imgPage * 256 + (c.addr & 255)] : undefined);
		if (c.halted) c.exp = undefined;		// (the CPU's read repeats: core 1 changes nothing)
		want = undefined;
	}
	c.region = regionOf(c.addr);
	if (vid && c.rw && !c.cart) c.rd = regRead(c.addr, c);		// (a read not the cart's: the memory's or a chip's byte, on D0-D7 late in PHI2)
	if (NES && vid && !os && c.rw && (c.addr & 0xfffc) === 0xd200 && ram[opPC] === 0xa1 && bc - potgo < 229 * 114)		// (the player's LDA (zp,X): not rinit's dummy reads)
		err(`POT${c.addr & 3} read ${Math.floor((bc - potgo) / 114)} lines after POTGO: still counting (HRM 5.9)`);
	if (!quit) hist[k & 4095] = c;		// (the raw ring's check: vtrace; it ends at VID_QUIT, the hand-back runs on after it)
	c.loose = c.cart && ((quit && !menuBack) || btn.state || (!vid && c.region === 'cctl'));	// (the menu's commands: the cart is busy, reads float until it answers; after QUIT the menu isn't served until $D500 says so; the button)
	if (c.cart && btn.state === 1) c.got = rnd();		// (the Pico in reset: the bus floats)
	if (vid) { if (++col === 114) { col = 0; if (++line === LN) { line = 0; frames++; } } bc++; }
	lastC = c;
	return c;
}
const at = (k) => {
	if (k < 0) return { addr: IDLE, rw: 1, region: 'ram' };
	while (gk <= k) { win.set(gk, make(gk)); win.delete(gk - 16); gk++; }
	return win.get(k);
};

// ---- the 6502: every documented opcode (bus_sim.mjs's), the NMI and the RESET sequences; a cycle at a time (addresses; + $10000
// and the byte << 17: a write). Outside the OS (os) its PC must be the player's; a JMP to COLDSV from it ends it (back to the menu)
const MNS = 'BRK ORA ASL PHP BPL CLC JSR AND BIT ROL PLP BMI SEC RTI EOR LSR PHA JMP BVC CLI RTS ADC ROR PLA BVS SEI STA STY STX DEY TXA BCC TYA TXS LDY LDA LDX TAY TAX BCS CLV TSX CPY CMP DEC INY DEX BNE CLD CPX SBC INC INX NOP BEQ SED'.split(' ');
const MN = new Int8Array(256).fill(-1), MD = new Int8Array(256), K = Object.fromEntries(MNS.map((n, i) => [n, i]));
for (const e of ('00 BRK 0,01 ORA 9,05 ORA 3,06 ASL 3,08 PHP 0,09 ORA 2,0a ASL 1,0d ORA 6,0e ASL 6,10 BPL 11,11 ORA 10,15 ORA 4,16 ASL 4,18 CLC 0,19 ORA 8,1d ORA 7,1e ASL 7,' +
	'20 JSR 6,21 AND 9,24 BIT 3,25 AND 3,26 ROL 3,28 PLP 0,29 AND 2,2a ROL 1,2c BIT 6,2d AND 6,2e ROL 6,30 BMI 11,31 AND 10,35 AND 4,36 ROL 4,38 SEC 0,39 AND 8,3d AND 7,3e ROL 7,' +
	'40 RTI 0,41 EOR 9,45 EOR 3,46 LSR 3,48 PHA 0,49 EOR 2,4a LSR 1,4c JMP 6,4d EOR 6,4e LSR 6,50 BVC 11,51 EOR 10,55 EOR 4,56 LSR 4,58 CLI 0,59 EOR 8,5d EOR 7,5e LSR 7,' +
	'60 RTS 0,61 ADC 9,65 ADC 3,66 ROR 3,68 PLA 0,69 ADC 2,6a ROR 1,6c JMP 12,6d ADC 6,6e ROR 6,70 BVS 11,71 ADC 10,75 ADC 4,76 ROR 4,78 SEI 0,79 ADC 8,7d ADC 7,7e ROR 7,' +
	'81 STA 9,84 STY 3,85 STA 3,86 STX 3,88 DEY 0,8a TXA 0,8c STY 6,8d STA 6,8e STX 6,90 BCC 11,91 STA 10,94 STY 4,95 STA 4,96 STX 5,98 TYA 0,99 STA 8,9a TXS 0,9d STA 7,' +
	'a0 LDY 2,a1 LDA 9,a2 LDX 2,a4 LDY 3,a5 LDA 3,a6 LDX 3,a8 TAY 0,a9 LDA 2,aa TAX 0,ac LDY 6,ad LDA 6,ae LDX 6,b0 BCS 11,b1 LDA 10,b4 LDY 4,b5 LDA 4,b6 LDX 5,b8 CLV 0,b9 LDA 8,ba TSX 0,bc LDY 7,bd LDA 7,be LDX 8,' +
	'c0 CPY 2,c1 CMP 9,c4 CPY 3,c5 CMP 3,c6 DEC 3,c8 INY 0,c9 CMP 2,ca DEX 0,cc CPY 6,cd CMP 6,ce DEC 6,d0 BNE 11,d1 CMP 10,d5 CMP 4,d6 DEC 4,d8 CLD 0,d9 CMP 8,dd CMP 7,de DEC 7,' +
	'e0 CPX 2,e1 SBC 9,e4 CPX 3,e5 SBC 3,e6 INC 3,e8 INX 0,e9 SBC 2,ea NOP 0,ec CPX 6,ed SBC 6,ee INC 6,f0 BEQ 11,f1 SBC 10,f5 SBC 4,f6 INC 4,f8 SED 0,f9 SBC 8,fd SBC 7,fe INC 7').split(',')) {
	const [h, mn, md] = e.split(' '); MN[parseInt(h, 16)] = K[mn]; MD[parseInt(h, 16)] = +md;
}
const READS = new Set('ORA AND BIT EOR ADC LDY LDA LDX CPY CMP CPX SBC'.split(' ').map((n) => K[n])), RMW = new Set('ASL ROL LSR ROR DEC INC'.split(' ').map((n) => K[n]));
function* cpu(pc, reset) {
	let A = 0, X = 0, Y = 0, SP = 0xfd, C = 0, Z = 0, I = 1, D = 0, V = 0, N = 0;
	const nz = (v) => { v &= 255; Z = +!v; N = v >> 7; return v; };
	const P = (b) => C | Z << 1 | I << 2 | D << 3 | 0x20 | b | V << 6 | N << 7, setP = (p) => { C = p & 1; Z = p >> 1 & 1; I = p >> 2 & 1; D = p >> 3 & 1; V = p >> 6 & 1; N = p >> 7; };
	const push = (v) => { const a = 0x100 | SP; SP = (SP - 1) & 255; return wr(a, v); }, pull = () => 0x100 | (SP = (SP + 1) & 255);
	const adc = (m) => { if (D) throw new Error(`decimal mode at $${opPC.toString(16)}`); const t = A + m + C; V = (~(A ^ m) & (A ^ t) & 0x80) ? 1 : 0; C = t >> 8; A = nz(t); };
	const ok = (a) => (a >= VP.VP_START && a < VP.VP_LDR_END) || (a >= VP.VP_LDR && a < VP.VP_LDR + VP.VP_LDR_END - VP.VP_LDSRC) || (a >= 0x600 && a < VP.VP_RAM_END) || (a >= VP.VP_L2RAM && a < VP.VP_L2RAM + VP.VP_L2END - VP.VP_L2SRC) ||
		(CTL === 'fromcart' && a >= 0xaff0 && a < 0xaff3);		// (the window's start, the loader, the RAM image, cplayer's third piece)
	if (reset) { yield pc; yield pc; for (let i = 0; i < 3; i++) { yield 0x100 | SP; SP = (SP - 1) & 255; } pc = (yield 0xfffc) | (yield 0xfffd) << 8; }
	for (;;) {
		if (nmi) {		// (taken between instructions; ANTIC's NMIs: the VBI, a 400/800's RESET)
			nmi = false; opPC = 0xfffa; if (running) ev.push(`frame ${frames} line ${line}: NMI, the player left at $${pc.toString(16)}`); running = false; os = true;
			yield pc; yield pc; yield push(pc >> 8); yield push(pc & 255); yield push(P(0)); I = 1; pc = (yield 0xfffa) | (yield 0xfffb) << 8;
		}
		opPC = pc;
		if (os) {		// the OS's landmarks: its cold and warm starts, the player's start, its RAM image (the player back: no longer the OS)
			if (pc === OSL.cold || pc === OSL.warm || pc === VP.VP_START || pc === VP.VP_RINIT || pc === MENU_CS) ev.push(`frame ${frames} line ${line}: the 6502 at $${pc.toString(16)}${pc === OSL.cold ? ' (the OS\'s cold start)' : pc === OSL.warm ? ' (the OS\'s warm start)' : pc === VP.VP_START ? ' (the player\'s start)' : pc === MENU_CS ? ' (the menu\'s CARTCS)' : ` (the player in RAM: field ${u32(S.vid_seq)})`}`);
			if (pc === MENU_CS && BTN) { btn.menu = bc; return; }		// (the button: the OS's cold start reached the menu)
			if (pc === VP.VP_START && !frames0) { frames0 = true; frames = 0; }		// (frames: from the player's first start, as without reset=)
			if (pc === VP.VP_RINIT && !BTN) { os = false; if (rs.at >= 0 && rs.back === undefined) { rs.back = frames; rs.fseq = u32(S.vid_seq); } }
			pcs.push(pc); if (pcs.length > 24) pcs.shift();
		}
		else if (!ok(pc)) { err(`PC $${pc.toString(16)} out of the player`); throw new Error('the 6502 left the player'); }
		const op = yield pc; pc = (pc + 1) & 0xffff;
		const mn = MN[op], md = MD[op], rd = READS.has(mn);
		if (mn < 0) throw new Error(`the 6502 jams: opcode $${op.toString(16)} at $${opPC.toString(16)}`);
		let ea = -1, m = 0, lo, hi, zp, v;
		switch (md) {
		case 0: case 1: if (mn !== K.BRK) yield pc; break;		// implied, accumulator: the next byte read and thrown away
		case 2: case 11: m = yield pc; pc = (pc + 1) & 0xffff; break;
		case 3: ea = yield pc; pc = (pc + 1) & 0xffff; break;
		case 4: case 5: zp = yield pc; pc = (pc + 1) & 0xffff; yield zp; ea = (zp + (md === 4 ? X : Y)) & 0xff; break;
		case 6: lo = yield pc; pc = (pc + 1) & 0xffff; if (mn === K.JSR) { ea = lo; break; } hi = yield pc; pc = (pc + 1) & 0xffff; ea = hi << 8 | lo; break;
		case 7: case 8: lo = yield pc; pc = (pc + 1) & 0xffff; hi = yield pc; pc = (pc + 1) & 0xffff;
			ea = ((hi << 8 | lo) + (md === 7 ? X : Y)) & 0xffff;
			if (!rd || (ea >> 8) !== hi) yield hi << 8 | (ea & 0xff);	// the address before its carry: always for a store or RMW
			break;
		case 9: zp = yield pc; pc = (pc + 1) & 0xffff; yield zp; lo = yield (zp + X) & 0xff; hi = yield (zp + X + 1) & 0xff; ea = hi << 8 | lo; break;
		case 10: zp = yield pc; pc = (pc + 1) & 0xffff; lo = yield zp; hi = yield (zp + 1) & 0xff; ea = ((hi << 8 | lo) + Y) & 0xffff;
			if (!rd || (ea >> 8) !== hi) yield hi << 8 | (ea & 0xff);
			break;
		case 12: lo = yield pc; pc = (pc + 1) & 0xffff; hi = yield pc; ea = hi << 8 | lo; break;
		}
		if (rd && md !== 2) m = yield ea;
		if (RMW.has(mn)) {
			v = md === 1 ? A : yield ea;
			if (md !== 1) yield wr(ea, v);	// the old byte written back first
			if (mn === K.ASL) { C = v >> 7; v <<= 1; } else if (mn === K.LSR) { C = v & 1; v >>= 1; }
			else if (mn === K.ROL) { const c = C; C = v >> 7; v = v << 1 | c; } else if (mn === K.ROR) { const c = C; C = v & 1; v = v >> 1 | c << 7; }
			else v += mn === K.INC ? 1 : -1;
			v = nz(v);
			if (md === 1) A = v; else yield wr(ea, v);
			continue;
		}
		if (md === 11) {		// branches
			if ([!N, N, !V, V, !C, C, !Z, Z][[K.BPL, K.BMI, K.BVC, K.BVS, K.BCC, K.BCS, K.BNE, K.BEQ].indexOf(mn)]) {
				yield pc; const to = (pc + (m << 24 >> 24)) & 0xffff;
				if ((to ^ pc) & 0xff00) yield (pc & 0xff00) | (to & 0xff);
				pc = to;
			}
			continue;
		}
		switch (mn) {
		case K.LDA: A = nz(m); break; case K.LDX: X = nz(m); break; case K.LDY: Y = nz(m); break;
		case K.ORA: A = nz(A | m); break; case K.AND: A = nz(A & m); break; case K.EOR: A = nz(A ^ m); break;
		case K.ADC: adc(m); break; case K.SBC: adc(m ^ 0xff); break;
		case K.CMP: C = +(A >= m); nz(A - m); break; case K.CPX: C = +(X >= m); nz(X - m); break; case K.CPY: C = +(Y >= m); nz(Y - m); break;
		case K.BIT: Z = +!(A & m); N = m >> 7; V = (m >> 6) & 1; break;
		case K.STA: yield wr(ea, A); break; case K.STX: yield wr(ea, X); break; case K.STY: yield wr(ea, Y); break;
		case K.JMP: if (md === 12) { lo = yield ea; hi = yield (ea & 0xff00) | ((ea + 1) & 0xff); pc = hi << 8 | lo; } else { pc = ea; if (pc === 0xe477 && !os) { if (!BTN) return; btn.cold = bc; btn.served = btn.state === 2 && rd5() && menuUp(); if (!btn.served) err('the cold start with the menu not served'); ev.push(`frame ${frames}: COLDSV, the menu ${btn.served ? '' : 'not '}served; the OS's cold start`); os = true; } } break;		// COLDSV: back to the menu (button=: the real OS's cold start on)
		case K.JSR: yield 0x100 | SP; yield push(pc >> 8); yield push(pc & 255); hi = yield pc; pc = hi << 8 | ea; break;
		case K.RTS: yield 0x100 | SP; lo = yield pull(); hi = yield pull(); pc = hi << 8 | lo; yield pc; pc = (pc + 1) & 0xffff; break;
		case K.RTI: yield 0x100 | SP; setP(yield pull()); lo = yield pull(); hi = yield pull(); pc = hi << 8 | lo; break;
		case K.BRK: yield pc; pc = (pc + 1) & 0xffff; yield push(pc >> 8); yield push(pc & 255); yield push(P(0x10)); I = 1; pc = (yield 0xfffe) | (yield 0xffff) << 8; break;
		case K.PHA: yield push(A); break; case K.PHP: yield push(P(0x10)); break;
		case K.PLA: yield 0x100 | SP; A = nz(yield pull()); break; case K.PLP: yield 0x100 | SP; setP(yield pull()); break;
		case K.CLC: C = 0; break; case K.SEC: C = 1; break; case K.CLI: I = 0; break; case K.SEI: I = 1; break;
		case K.CLV: V = 0; break; case K.CLD: D = 0; break; case K.SED: D = 1; break;
		case K.TAX: X = nz(A); break; case K.TXA: A = nz(X); break; case K.TAY: Y = nz(A); break; case K.TYA: A = nz(Y); break;
		case K.TSX: X = nz(SP); break; case K.TXS: SP = X; break;
		case K.INX: X = nz(X + 1); break; case K.INY: Y = nz(Y + 1); break; case K.DEX: X = nz(X - 1); break; case K.DEY: Y = nz(Y - 1); break;
		}
	}
}

// ---- the menu's side of it, then the player ----
const rd5 = () => mcu.gpio[RD5].outputEnable && mcu.gpio[RD5].outputValue, rd4lo = () => mcu.gpio[RD4].outputEnable && !mcu.gpio[RD4].outputValue;
const menuUp = () => mcu.sram[S.cart_d5xx] === 0x11;
function* command(cmd) {		// $D5DF, then $D500 reads $11 when the cart is done
	yield wr(0xd5df, cmd);
	for (let n = 0; ; n++) { if ((yield 0xd500) === 0x11) return; if (n > 4e6) fatal(`command $${cmd.toString(16)} not answered`); }
}
function* atari() {
	while (!rd5()) yield IDLE;
	if (hasSled && !XL) { for (let i = 0; i < 64; i++) yield IDLE; yield wr(0xd5df, 0x8d); }		// the reset sled's code (a 400/800's)
	while (!menuUp()) yield IDLE;
	for (let i = 0; i < 20; i++) yield IDLE;
	yield* command(0x01);															// READ_CUR_DIR: one file
	if ((yield 0xd501) !== 0 || (yield 0xd502) !== 1) fatal('READ_CUR_DIR');
	yield wr(0xd500, 0);
	yield* command(0x00);															// OPEN_ITEM on it
	let ans = yield 0xd501;
	// a 2600 game's .BIN or .ROM: the Atari computer's type list (9), "Atari 2600" its first line (its last if the file has an Atari's start block)
	if (ans === 9 && CV === 'AP' && !/a26$/i.test(clipPath)) {
		const names = [], n = yield 0xd502;
		for (let i = 0; i < n; i++) {
			yield wr(0xd500, i);
			yield* command(0x02);
			let s = '';
			for (let a = 0xd502, c; (c = yield a); a++) s += String.fromCharCode(c);
			names.push(s);
		}
		const i = names.indexOf('Atari 2600');
		if (i && i !== n - 1) fatal(`the type list has no "Atari 2600" in its place: ${names.join(', ')}`);
		console.log(`the type list: ${names.join(', ')}: "${names[i]}" picked`);
		yield wr(0xd500, i);
		yield* command(0x00);
		ans = yield 0xd501;
	}
	if (ans !== 6) fatal(`OPEN_ITEM answered ${ans}, want 6 (the video player)${ans === 4 ? ': ' + String.fromCharCode(...mcu.sram.subarray(S.cart_d5xx + 2, S.cart_d5xx + 34)).replace(/\0.*/, '') : ''}`);
	yield wr(0xd5df, 0xff);														// ACTIVATE_CART
	for (let n = 0; ; n++) { if ((yield 0xd5fc) === 0x41 && (yield 0xd5fd) === 0x38) break; if (n > 20000) fatal("the reboot stub's 'A8' at $D5FC never came"); }		// (the Atari reboots: its stub waits for 'A8')
	const beam = () => { vid = true; bc = 200 * 114; line = 200; col = 0; setKeys(); };
	if (RST) { beam(); os = true; return yield* play(0xe477); }						// reset=: the OS's real cold start (COLDSV)
	for (const a of [0xbffc, 0xbffd]) yield a;
	const lo = yield 0xbffa, hi = yield 0xbffb;										// the OS's cold start: CARTCS
	if ((hi << 8 | lo) !== VP.VP_START) err(`CARTCS $${(hi << 8 | lo).toString(16)}, want $${VP.VP_START.toString(16)}`);
	beam();
	yield* play(VP.VP_START);
}
function* play(pc, reset) {		// the player (from the OS, after RESET), then the menu
	yield* cpu(pc, reset);
	vid = false; menuBack = true;
	// the menu is served again (the player's stub waited for $11 at $D500): its ROM at $A000, each byte checked; then 1,000
	// cycles not the cart's (core 1's reset long past: D0-D7 must stay inputs)
	for (let i = 0; i < 20; i++) yield IDLE;
	for (let o = 0; o < 24; o++) { want = rom[o]; yield 0xa000 + o; }
	menuK = gk;
	for (let i = 0; i < 1000; i++) yield IDLE;
}
gen = atari();
pend = gen.next().value;

// ---- the bus: pins as a function of time (bus_sim.mjs's busInputs) ----
const garbage = (k, t) => {
	let x = (Math.imul(k, 2654435761) ^ Math.imul(Math.floor(t / 10), 40503)) >>> 0;
	x ^= x >>> 13; x = Math.imul(x, 0x5bd1e995) >>> 0; x ^= x >>> 15;
	return x;
};
const selects = (c) => ((c.region === 'cctl' ? 0 : 1) << CCTL) | ((c.region === 's4' ? 0 : 1) << S4) | ((c.region === 's5' ? 0 : 1) << S5) | ((c.rw ?? 1) << RW);
const SELECT_MASK = (1 << CCTL) | (1 << S4) | (1 << S5) | (1 << RW);
function busInputs(t) {
	const k = Math.floor(t / T), ph = t - k * T, cur = at(k), prev = at(k - 1);
	let v;
	if (ph < T_AH) v = (prev.addr & ADDR_MASK) | selects(prev);
	else if (ph < T_ADS) v = garbage(k, ph) & (ADDR_MASK | SELECT_MASK);
	else v = (cur.addr & ADDR_MASK) | selects(cur);
	let data;
	if (prev.rw === 0 && ph < T_HW) data = prev.data;
	else if (cur.rw === 0 && ph >= HALF + T_MDS) data = cur.data;
	else if (cur.rd !== undefined && ph >= HALF + T_MDS) data = cur.rd;		// (RAM, ROM, a chip: as a write's, to PHI2's fall)
	else data = garbage(k + 7, ph) & 0xff;
	v |= data << DATA_SHIFT;
	if (XL ? ph >= HALF : !(ph >= RAS_GATE && ph < RAS_GATE + RAS_LOW)) v |= 1 << PIN_S;		// PHI2 (xl); RASTIME: low for ~100 ns from just after PHI2 falls
	return v >>> 0;
}
let applied = null;
function applyInputs(v) {
	const diff = applied === null ? 0x3ffffff : (applied ^ v) >>> 0;
	if (!diff) return;
	for (let p = 0; p < 26; p++) if (diff & (1 << p)) mcu.gpio[p].setInputValue(!!(v & (1 << p)));
	applied = v;
}
const driven = () => {
	let oe = 0, val = 0;
	for (let b = 0; b < 8; b++) { const g = mcu.gpio[DATA_SHIFT + b]; if (g.outputEnable) oe |= 1 << b; if (g.outputValue) val |= 1 << b; }
	return { oe, val };
};

// ---- the checks, in time order: stage 0 PHI2 + 40 ns, 1 the end - 70 ns (the byte must be on D0-D7: the 6502 takes it), 2 the end + 5 ns ----
// (a cycle not a cart read, a write to the cart's $D5xx or window included: D0-D7 inputs at all three, but for the OS's window writes)
let next = { k: 0, stage: 0 };
const checkTimes = (k) => [k * T + HALF + 40, k * T + T - CHECK_EARLY, k * T + T + CHECK_LATE];
const runChecks = (tt) => {
	while (tt >= checkTimes(next.k)[next.stage]) {
		const { k, stage } = next, c = at(k), d = driven();
		if (c.cart && c.rw) {
			if (stage === 1) {
				c.got = d.oe === 0xff ? d.val : -1;
				if (!c.loose) { bus.reads++; if (c.got < 0) { bus.bad++; fail(`cycle ${k}: ${c.antic ? 'ANTIC' : '6502'} read $${c.addr.toString(16)} not driven at 70 ns before the end (oe ${d.oe.toString(2)})`); } else if (c.exp !== undefined && c.got !== c.exp) { bus.bad++; fail(`cycle ${k}: ${c.antic ? 'ANTIC' : '6502'} read $${c.addr.toString(16)} gave $${c.got.toString(16)}, want $${c.exp.toString(16)} (line ${c.line}, cycle ${c.col})`); } }
			} else if (stage === 2 && !c.loose && c.got >= 0 && !(d.oe === 0xff && d.val === c.got)) { bus.bad++; fail(`cycle ${k}: read $${c.addr.toString(16)}: $${c.got.toString(16)} not held to 5 ns after PHI2's fall (oe ${d.oe.toString(2)}, $${d.val.toString(16)})`); }
		} else if (!(c.cart && os && c.region === 's5') && d.oe !== 0) { bus.contention++; fail(`cycle ${k} ${c.rw ? 'read' : 'write'} $${c.addr.toString(16)} (${c.region}): the cart drives the bus (oe ${d.oe.toString(2)}), stage ${stage}`); }
		if (stage === 1 && vid && !quit && !btn.state) { pins.sess++; if (!rd5() || !rd4lo()) err(`cycle ${k}: RD5 ${rd5() ? 'high' : 'not driven high'}, RD4 ${rd4lo() ? 'low' : 'not driven low'} in the session`); }
		next = stage < 2 ? { k, stage: stage + 1 } : { k: k + 1, stage: 0 };
	}
};

// ---- controls: broken on purpose once the player runs (CTLS) ----
let ctlDone = false;
const control = () => {
	if (CTL === 'nocart') { if (rs.at >= 0 && !ctlDone) { ctlDone = true; for (let w = 0; w < 4; w++) mcu.sram[S.cart_ram + w * 8192 - 0xa000 + 0xbffc] = 0xff; } return; }
	// nespic: row 50's byte 20 of field N's window, as soon as core 0 has built the field (core 1 starts it a VID_FIELD later)
	if (CTL === 'nespic') { if (!ctlDone && u32(S.ns_n) > HOST.n) { ctlDone = true; mcu.sram[u32(slotAt(2 * (HOST.n & 1)) + CODE + 4) - 0x20000000 + 50 * LB + 20] ^= 0x11; } return; }		// (field N's top: NES line 50)
	// nesbot: field N's bottom's next itself once N + 1 is published (core 0 writes it no more): core 1 steps from it to it again
	if (CTL === 'nesbot') { if (!ctlDone && u32(S.ns_n) > HOST.n + 1) { ctlDone = true; const b = slotAt(2 * (HOST.n & 1) + 1); mcu.sramView.setUint32(b + CODE + 8, b + 0x20000000, true); } return; }
	// cvpic, cvcol, cvsnd: field 10's row 100, its record, line 100's third AUDC (record 101's +4), once core 0 has made it
	if (CTL.startsWith('cv')) {
		if (ctlDone || u32(S.ns_n) <= 10) return;
		const t = slotAt(0), p = u32(t + CODE + 4) - 0x20000000 + nesAt(100) + 20, r = t + 108 * STRIDE;
		ctlDone = true;
		if (CTL === 'cvpic') mcu.sram[p] ^= 0xff; else if (CTL === 'cvcol') for (const o of CV === 'GP' ? [0, 1] : [0, 1, 2, STRIDE + 3]) mcu.sram[r + o] ^= 6; else mcu.sram[t + 101 * STRIDE + 4] ^= 1;
		return;
	}
	if (!running) return;
	if (CTL === 'pin') {		// the pin check's input, once: D0 an output now, in a cycle not a cart read
		if (ctlDone) return;
		const t = sim.clock.nanos + tOff, c = at(Math.floor(t / T));
		if (!(c.cart && c.rw)) { ctlDone = true; pinEvent(DATA_SHIFT, t); }
		return;
	}
	const m = mcu.sram[S.vid_mstd];		// (core 1 sets it again at a VID_START: kept broken)
	if (CTL === 'pal262') mcu.sram[S.vid_mstd] = m & ~1;
	else if (CTL === 'gtialines') mcu.sram[S.vid_mstd] = (m & ~1) | (m & 4 ? 0 : 1);
	else if (CTL === 'antichues') mcu.sram[S.vid_mstd] = (m & ~4) | (m & 1 ? 0 : 4);
	else if (CTL === 'unpacked') mcu.sram[stepAt() - STEP_AT + PACKED_AT] = 0;
	else if (CTL === 'swapped') mcu.sram[stepAt() - STEP_AT + MODE_AT] = 1;
	if (ctlDone) return;
	ctlDone = true;
	for (let w = 0; w < 4; w++) {
		const a = S.cart_ram + w * 8192 - 0xa000;		// window w at $A000
		if (CTL === 'dlist') mcu.sram[a + VP.VP_DLIST] = 0x60;
		if (CTL === 'badpic') mcu.sram[a + 0xa005] ^= 1;
		if (CTL === 'fromcart') mcu.sram.set([0x4c, VP.VP_GONE & 255, VP.VP_GONE >> 8], a + 0xaff0);		// JMP gone
	}
	if (CTL === 'fromcart') ram.set([0x4c, 0xf0, 0xaf], VP.VP_GONE2);		// gone2: JMP $AFF0
	if (CTL === 'nomute') for (let i = 3; i < 15; i += 3) ram.set([0x01, 0x06], VP.VP_GONE + i);		// gone's STA AUDCn: STA $0601
	if (CTL === 'nohand') ram.set([0x4c, 0x77, 0xe4], VP.VP_HB);		// the hand-back: JMP COLDSV
	if (CTL === 'step') mcu.sramView.setUint32(stepAt(), u32(stepAt()) ^ 1, true);
};

// ---- run ----
let c1waits = 0;
const step1 = () => {
	if (mcu.core1InReset || c1.core.waiting) { c1waits++; c1.t = Math.max(c1.t, sim.clock.nanos); return; }
	applyInputs(busInputs(c1.t + tOff));
	c1.cur = true; mcu.isCore0Running = false;
	const n = f1.arm ? (Object.assign(f1, { arm: false, at: c1.t + tOff, frame: frames, e: errors, bad: bus.bad, con: bus.contention, nf: failures.length }),
		c1.core.exceptionEntry(3), 16) : c1.core.executeInstruction();		// (fault1=: a HardFault in its place, the M0+'s 16 cycles of entry)
	mcu.isCore0Running = true; c1.cur = false;
	c1.t += n * 1e9 / mcu.clkSys;
};
const maxNanos = +opt('maxms', 3000) * 1e6;
let doneAt = 0, stopFrame = -1, lastFrame = -1, error = null, ready = 0;
const pads = { idle: 0, key: [0, 0] };		// a .NES: the emulator's pads ORed before the key, and in its frames
const er = symbolAt('flash_range_erase') + 0x20000000, pr = symbolAt('flash_range_program') + 0x20000000;		// (rp2040js writes no flash: done at these calls)
try {
	while (sim.clock.nanos + tOff < maxNanos && !(doneAt && sim.clock.nanos + tOff > doneAt + 4 * T)) {		// (4 cycles past the 6502's last)
		if (done && !doneAt) doneAt = sim.clock.nanos + tOff;
		if (btn.state === 1) {		// the cart's button: the Pico in reset, the Atari on (its cycles made in time, the bus floating)
			at(Math.floor((sim.clock.nanos + tOff) / T));
			sim.clock.tick(T);
			if (bc < btn.end) continue;
			pico({ flash: mcu.flash, sram: mcu.sram, t: sim.clock.nanos + tOff });		// the second Pico: CHIP_RESET HAD_RUN, this one's SRAM and flash
			applied = null; btn.state = 2; btn.reboot = bc; next = { k: Math.floor(tOff / T) + 1, stage: 0 };
			ev.push(`frame ${frames}: the Pico's start (its SRAM and flash kept)`);
		}
		if (btn.state === 2 || NES && vid) {		// flash erases and programs (the second Pico's start writes /VIDTRACE.TXT, a console session's end /NESTIME.TXT and the like), done here at their SDK calls (as vtrace's)
			const pc = mcu.core.PC & ~1, r = mcu.core.registers;
			if (pc === er) { mcu.flash.fill(0xff, r[0], r[0] + r[1]); mcu.core.PC = mcu.core.LR & ~1; }
			else if (pc === pr) { for (let i = 0; i < r[2]; i++) mcu.flash[r[0] + i] &= mcu.sram[r[1] - 0x20000000 + i]; mcu.core.PC = mcu.core.LR & ~1; }
		}
		const t = sim.clock.nanos + tOff;
		while (c1.t + tOff < t) { runChecks(c1.t + tOff); step1(); }
		runChecks(t);
		applyInputs(busInputs(t));
		if (vid && frames !== lastFrame) {
			lastFrame = frames;
			if (!NES && stopFrame < 0 && mcu.sram[S.vid_stop_req]) { stopFrame = frames; if (frames < KEY_AT) err('stopped before the key'); }
			if (NES && !quit) {		// the emulator's pads while it plays: none before the key, then its buttons (in the 3 frames after it too: a field late or two)
				const p = CV ? [mcu.sram[S.cv + 967], 0] : SMS ? [mcu.sram[S.pad] ^ 255, mcu.sram[S.pad + 1] ^ 255] : [u32(S.pad1) & 0xff, u32(S.pad2) & 0xff], d = frames - KEY_AT;
				if (d < 0) pads.idle |= p[0] | p[1];
				else if (d < KEY_FRAMES + 3) pads.key[0] |= p[0], pads.key[1] |= p[1];
			}
			if (frames > (MISS >= 0 ? MISS + 6 : (NES ? ESC_AT : KEY_AT) + KEY_FRAMES + 200)) { err("didn't go back to the menu"); break; }
			if (f1.at >= 0 && frames > f1.frame + 3) break;		// fault1=: 3 fields on
		}
		if (CTL && !btn.state) control();
		if (mcu.core.waiting) sim.clock.tick(Math.max(1, Math.min(sim.clock.nanosToNextAlarm, 10)));
		else sim.clock.tick(mcu.core.executeInstruction() * 1e9 / mcu.clkSys);
		const r = u32(NES ? S.ns_n : S.vid_ready);		// core 0 has made field r - 1: its step (vid_stream_clock's, before the next field's); a .NES's frames
		if (r !== ready) { ready = r; if (NES) nAt[r - 1] = u32(S.ns_time), pubAt[r - 1] = frames; else if (r) fwStep[r - 1] = u32(stepAt()); }
	}
} catch (e) { error = e.message; }

// fault1=: its own report. From core 1's fault the cart serves nothing (the 6502 leaves at its next marker read and writes VID_QUIT, which
// nobody takes, a field until the cart's button): only the pins count from there
if (C1F >= 0) {
	const k1 = Math.floor(f1.at / T), ok1 = f1.at >= 0 && !error && !f1.e && !f1.bad && !f1.con && f1.off >= 0 && f1.off - f1.at <= 2000 && !f1.again
		&& bus.contention === f1.con && !driven().oe && !(pins.ever & ~PINS_OUT);
	console.log(`${clipPath.split(/[\\/]/).pop()}: ${f1.at < 0 ? `no fault: core 1 made D0-D7 outputs for no cart read from frame ${C1F}` : `core 1's HardFault in frame ${f1.frame} (bus cycle ${k1}, D0-D7 outputs for a cart read): D0-D7 ${f1.off < 0 ? 'NEVER inputs again' : `inputs ${(f1.off - f1.at).toFixed(0)} ns after it`}, outputs again ${f1.again} times, ${driven().oe ? 'outputs' : 'inputs'} at the end; in the ${next.k - k1} bus cycles checked after it the cart drove the bus in ${bus.contention - f1.con} checks of cycles not its reads; before it errors ${f1.e}, bad cart reads ${f1.bad}, contention ${f1.con}`}`);
	console.log(`  pins: OE ever set on GPIO ${set(pins.ever)}${error ? `; stopped: ${error}` : ''}`);
	for (const f of failures.slice(0, f1.nf ?? failures.length)) console.log('    ' + f);
	console.log(ok1 ? 'PASS' : 'FAIL');
	process.exit(ok1 ? 0 : 1);
}

// ---- the report ----
const underruns = BTN ? btn.under : u32(S.vid_underruns), seq = BTN ? btn.seq : u32(S.vid_seq) >>> NES;		// (button=: the first Pico's, before it;
		// a .NES: core 1's seq counts slots, two a field; vid_underruns ns_reps() since QUIT, session.h)
const notes = [];
if (error) notes.push(`stopped: ${error}`);
else if (!done) notes.push('the run ended before the player went back to the menu');
if (underruns && !NES) notes.push(`${underruns} underruns`);		// (a .NES: counted, not failed: the emulator's time in rp2040js isn't the Pico's)
const acc = rs.acc && rs.hit ? 2 : 1, lost = rs.back - RST[0] || 0;		// (reset=: the field it was in started again; the frames it took)
const LS = 114, played = seq;		// (button=: the fields played before it, checked as before)
if (accepted !== acc && !BTN) notes.push(`the field started ${accepted} times, want ${acc}`);
if (BTN) {		// the cart's button: the 6502 in its RAM all along (the PC check), POKEY muted, the hand-back, the cold start into the menu
	if (btn.state < 2) notes.push('the button: no reboot');
	if (mute < 0 || mute - btn.at > 8 * LS) notes.push(`POKEY not muted within 8 lines of the button (${mute < 0 ? 'never' : ((mute - btn.at) / LS).toFixed(1) + ' lines'})`);
	if (btn.cold < 0) notes.push('no cold start after the button');
	else if (btn.cold - btn.reboot > 8 * LS * LN) notes.push(`the cold start ${((btn.cold - btn.reboot) / (LS * LN)).toFixed(1)} fields after the reboot`);
	if (btn.cold >= 0 && btn.menu < 0) notes.push("the OS's cold start didn't reach the menu's CARTCS");
} else if (MISS >= 0) {		// miss=: VID_QUIT with no VID_STOP ends the session: core 1 reset within two fields of the first
	if (stopFrame >= 0) notes.push(`a stop request (frame ${stopFrame}) with no key`);
	if (c1r && c1r.t - qk * T > 2 * 114 * LN * T) notes.push(`core 1 reset ${((c1r.t - qk * T) / (114 * LN * T)).toFixed(1)} fields after VID_QUIT`);
} else {
	if (stopFrame < (NES ? ESC_AT : KEY_AT)) notes.push(`no stop after ${NES ? 'ESC' : 'the key'} (stop request frame ${stopFrame})`);
	if (!fadeDone) notes.push("the fade didn't end at 0");
}
if (!BTN && seq + (NES ? underruns : 0) < (MISS >= 0 ? MISS - 5 : KEY_AT - 3 - lost)) notes.push(`only ${seq} fields played`);
// a check that never ran passes silently (ANTIC off, no PRIOR or sound writes): each must have seen the fields played, less the first and the fade
if (jvbs < played - 3) notes.push(`the display list walked ${jvbs} times in ${played} fields`);
if (!CV && priorW < (played - 3) * (NES ? 1 : LN)) notes.push(`only ${priorW} PRIOR writes in ${played} fields`);
if (CV && !cvLit) notes.push("the harness's frames are blank: nothing compared");
if (snds < (played - 4) * LN) notes.push(`only ${snds} sound lines checked in ${played} fields`);
if (wraps < LOOPS) notes.push(`the file went round ${wraps} times, want ${LOOPS}`);
// the firmware's own step, field by field, against the rule's (every field the checks played but the fade)
let stepsCmp = 0, stepsBad = 0;
for (let N = 0; N < fx.length; N++) {
	if (fx[N].snd === null || fwStep[N] === undefined) continue;
	stepsCmp++;
	if (fwStep[N] !== fx[N].step && stepsBad++ < 3) fail(`field ${N}: the firmware's step ${fwStep[N]}/65536, the rule's ${fx[N].step}`);
}
if (stepsBad) notes.push(`the firmware's step isn't the rule's in ${stepsBad} of ${stepsCmp} fields`);
if (!NES && stepsCmp < played - 2) notes.push(`the firmware's step compared in ${stepsCmp} fields of ${played}`);		// (a .NES: no stream, no step)
// what the firmware measured: the stamps' mean field period against this machine's, and the last step against the file's rate x the machine's line time
const sN = stamps.length - 1, g = rs.acc && rs.fseq < sN ? 1 : 0, gap = g && stamps[rs.fseq + 1] - stamps[rs.fseq];		// (reset=: less the field time RESET took)
const measured = sN > 1 + g ? ((stamps[sN] - stamps[1] - gap) >>> 0) / (sN - 1 - g) : 0, period = T * 114 * LN / 1000;
const lastStep = (fx.filter((f) => f.snd).pop() ?? {}).step ?? 0, ratio = RATE * period * 65536 / (LN * 1e9);
if (!NES && !(Math.abs(measured / period - 1) < 1e-4)) notes.push(`the stamps' field period ${measured.toFixed(2)} us, the machine's ${period.toFixed(2)}`);
if (CTL !== 'norate' && CTL !== 'nominal' && fx.length > 24 && !BTN && !(Math.abs(lastStep - ratio) < 1)) notes.push(`the step ${lastStep}, the machine's ratio ${ratio.toFixed(2)}`);
if (bus.bad || bus.contention) notes.push(`bus: ${bus.bad} bad cart reads, ${bus.contention} contention`);
// core 1's reset after VID_QUIT (every run but the button's: that Pico was reset whole); a .NES's picture against nes_host's
if (c1r && c1r.oe) notes.push(`D0-D7 outputs (${c1r.oe.toString(2)}) as core 1 was reset`);
if (quit && !BTN && !c1r) notes.push('core 1 not reset after VID_QUIT');
const lit = HOST ? hostPic.reduce((a, b) => a + !!(b >> 4) + !!(b & 15), 0) : 0, picNotes = notes.length;		// (its pixels not 0)
if (HOST && !lit) notes.push(`the host's frame ${HOST.n} is blank: nothing compared (a later frame)`);
else if (HOST) for (let d = 0; d <= TWO; d++) {		// field N's window, and N - 1's (TWO): the host's frame N, A or B
	const w = hostSeen[d], ab = (HOST.n - d) & 1, hp = ab ? hostB : hostPic;
	let bad = 0, first = 0;
	if (w) for (let i = 0; i < PIC; i++) if (w[i] !== hp[i] && !bad++) first = i;
	if (!w) notes.push(`field ${HOST.n - d} never shown: its picture not compared`);
	else if (bad) notes.push(`field ${HOST.n - d}'s window isn't the host's frame ${HOST.n}'s ${ab ? 'B' : 'A'}: ${bad} of ${PIC} bytes, the first row ${first / LB | 0} byte ${first % LB}, $${w[first].toString(16)} where the host's has $${hp[first].toString(16)}`);
}
const picOk = notes.length === picNotes;
// a file out of a flash's file system (flash_fs.c's map at 1 MB: a FAT sector's 512-byte slot each, 0 none; FatFs's MBR and its
// FAT16 volume) by its directory name (8 + 3 characters): its text, or null
const fsFile = (fl, name) => {
	const F0 = 1 << 20, sec = (s) => { const x = fl[F0 + 8 + 2 * s] | fl[F0 + 9 + 2 * s] << 8; return Buffer.from(x ? fl.subarray(F0 + x * 512, F0 + x * 512 + 512) : new Uint8Array(512)); };
	const cat = (s, n) => Buffer.concat(Array.from({ length: n }, (_, i) => sec(s + i)));
	const v0 = sec(0).readUInt32LE(0x1c6), b = sec(v0), spc = b[13], fat = v0 + b.readUInt16LE(14), root = fat + b[16] * b.readUInt16LE(22), ents = b.readUInt16LE(17);
	const FT = cat(fat, b.readUInt16LE(22)), RD = cat(root, ents / 16);
	for (let o = 0; o < RD.length; o += 32) if (RD.toString('latin1', o, o + 11) === name) {
		const parts = [];
		for (let c = RD.readUInt16LE(o + 26); c >= 2 && c < 0xfff8; c = FT.readUInt16LE(c * 2)) parts.push(cat(root + ents / 16 + (c - 2) * spc, spc));
		return Buffer.concat(parts).subarray(0, RD.readUInt32LE(o + 28)).toString('latin1');
	}
	return null;
};
// a .NES's pauses: runs of fields made with no emulator frame between (paused()); pause=F: one, its first field made 1 to 3 frames
// after the press (seen at the next field's start, made at the one after), the emulator on (the next frame's field made) 1 to 3
// after the press that ends it (F + 7); none without. The pads: none before the key but keys='s (ORed), its buttons in its frames
const pz = { n: 0, runs: 0, from: -1, to: -1 };
for (let f = 2; NES && f < u32(S.ns_n); f++) if (paused(f)) { pz.n++; if (!paused(f - 1) && !pz.runs++) pz.from = pubAt[f]; } else if (paused(f - 1) && pz.runs === 1 && pz.to < 0) pz.to = pubAt[f];
if (NES && (pz.runs !== +(PAUSE >= 0) || (PAUSE >= 0 && !(pz.from - PAUSE >= 1 && pz.from - PAUSE <= 3 && pz.to - PAUSE >= 8 && pz.to - PAUSE <= 10))))
	notes.push(`the pauses: ${pz.runs} (${pz.n} fields, the first made at frame ${pz.from}, the emulator on at ${pz.to}), want ${+(PAUSE >= 0)}${PAUSE >= 0 ? ` from P at frame ${PAUSE}, on at ${PAUSE + 7}` : ''}`);
// (a Game Boy's: cv.pad, port 1's alone, its bits' order vpad_gb's; the 2600's pads are its own registers: its pictures show them)
const padsOf = (k) => {
	const b = PADS[k] ?? [0, 0], w = k in PORT ? 1 << PORT[k] : 0;
	return SMS ? [w & 255, w >> 8] : CV ? [CV === 'GP' ? [0, 1, 2, 3, 7, 6, 4, 5].reduce((a, j, i) => a | (b[0] >> j & 1) << i, 0) : 0, 0] : b;
};
const kp = padsOf(KEY), kw = CTL === 'pads' ? [kp[0] | 1, kp[1]] : kp, ki = KEYS.reduce((a, [, k]) => a | padsOf(k)[0] | padsOf(k)[1], 0);
if (NES && CV !== 'AP' && (pads.idle !== ki || (KEY_AT < 1e9 && (pads.key[0] !== kw[0] || pads.key[1] !== kw[1]))))		// (miss=: no key, the pads idle all along)
	notes.push(`the pads: $${pads.idle.toString(16)} before the key (want $${ki.toString(16)}), $${pads.key[0].toString(16)} $${pads.key[1].toString(16)} in its frames, key=${KEY} wants $${kw[0].toString(16)} $${kw[1].toString(16)}`);
// a .NES: /NESTIME.TXT (nes_time_text's), written at the session's end; its frames are the fields less 2 (the first's time has the
// start in it, the fade's field has no frame of its own; miss=: as many, the last frame's made none) less a pause's, its fields and
// underruns the firmware's
let nesTime = '';
const TN = CV === 'GP' ? 'GB' : CV ? 'A26' : SMS ? 'SMS' : 'NES';		// (/GBTIME.TXT, /A26TIME.TXT, /SMSTIME.TXT the same)
if (NES) {
	const t = fsFile(mcu.flash, `${TN}TIME`.padEnd(8) + 'TXT'), m = t && t.match(new RegExp(`^${TN} frames (\\d+), busy us: mean (\\d+) min (\\d+) max (\\d+)\r\nfields (\\d+) underruns (\\d+)\r\n`));
	if (!m) notes.push(`/${TN}TIME.TXT ${t === null ? 'not in the file system' : `not nes_time_text's: "${t.slice(0, 60)}"`}`);
	else {
		nesTime = `/${TN}TIME.TXT: ${m[1]} ${TN} frames, busy (rp2040js's count: not cycle-exact, no flash cache misses) mean ${m[2]} us, min ${m[3]}, max ${m[4]}; fields ${m[5]}, underruns ${m[6]}`;
		if (+m[5] !== u32(S.ns_n) || +m[6] !== underruns || +m[1] !== m[5] - (MISS >= 0 ? 0 : 2) - pz.n) notes.push(`/${TN}TIME.TXT's frames ${m[1]}, fields ${m[5]}, underruns ${m[6]}: the firmware's fields ${u32(S.ns_n)}, underruns ${underruns}, a pause's ${pz.n}`);
		// its split (nes_video.h: lines 3-7, a frame's means drawn / not; XIP_CTRL reads 0xFFFFFFFF here, so 0 misses): the
		// counts the frames', and in RAM (ns_time: n, sum, min, max, hist[33], then s[0] (not drawn) and s[1] (drawn) at +148, +176, {n, sum[6]}: the parts 1-4) every
		// counted frame drawn or not, the parts before the waits its busy time to the microsecond
		const sl = t.split('\r\n').slice(2, 7), c = sl[0].match(/^frames drawn (\d+) \/ not (\d+),/);
		let parts = 0;
		for (let d = 0; d < 2; d++) for (let k = 1; k < 5; k++) parts += u32(S.ns_time + 148 + 28 * d + 4 + 4 * k);
		nesTime += `; the split: ${sl.join('; ')}`;
		if (!c || +c[1] + +c[2] !== +m[1] || u32(S.ns_time + 148) + u32(S.ns_time + 176) !== u32(S.ns_time) || (parts >>> 0) !== u32(S.ns_time + 4))
			notes.push(`/${TN}TIME.TXT's split: "${sl[0]}", in RAM frames ${u32(S.ns_time + 176)} + ${u32(S.ns_time + 148)} of ${u32(S.ns_time)}, parts ${parts >>> 0} us of the busy ${u32(S.ns_time + 4)}`);
	}
}
// ---- vtrace: the video trace (atari_cart.h's vtrace_t: a 36-byte header, 1,024 events, 2,049 raw words; atari_cart.c's vt: arena.h's AR_VT, after the video's file) ----
const RN = 2048, VTA = S.cart_ram + 71792, VT_MAGIC = 0x56545243, vtLines = [];
// a .NES: its entries, a slot each from the marker read that has core 1's seq (A8-A12: it counts slots, two a field): every slot
// the 6502 played after the first, a top loop 1's marker reads (one entry, x the same count each field), a bottom loop 2's with
// LN-11's, -9's .. -1's (likewise; the fade's last $00): 2 entries a field, nplayer's inputs ($D5E0-$D5E9, the sticks a line and
// the record) never in the ring (vt_irq's: Task E4); one there would split the bottom's entry
let ring = '';
if (NES && MISS < 0 && C1F < 0) {
	const g = (o) => u32(VTA + o), h = g(4), fs = [];
	for (let i = h + 1 - Math.min(h, 1024); i !== h + 1; i++) {
		const w = g(36 + (i & 1023) * 8 + 4), x = { w: w >>> 31, wr: (w >>> 30) & 1, a: (w >>> 9) & 0x1fff, d: (w >>> 22) & 0xff, n: (w & 511) + 1 };
		const m = !x.w && !x.wr && (x.a & 0xff) === 7;
		if (m && (!fs.length || x.a >> 8 !== fs[fs.length - 1][0].a >> 8)) fs.push([]);
		if (fs.length) fs[fs.length - 1].push(x);
	}
	const shape = (e) => e.map((x) => (!x.w && !x.wr && (x.a & 0xff) === 7 ? 'M' : !x.w && x.wr && (x.a & 0xff) >= 0xe0 && (x.a & 0xff) <= 0xe9 ? (x.a & 0xff).toString(16)
		: `${x.wr ? 'W' : 'R'}$${(x.w ? 0xa000 + x.a : 0xd500 | (x.a & 0xff)).toString(16)}`)).join(' ');
	// (the last field's bottom may be followed by gone's reads before its QUIT, which ends core 1's loop untraced)
	const W = ['M', 'M'], bot = (e) => (e[0].a >> 8) & 1, last = fs.length > 1 ? shape(fs[fs.length - 1]).slice(W[1].length + 1) : '';
	const loops = [0, 1].map((b) => new Set(fs.slice(1, -1).filter((e) => bot(e) === b).map((e) => e[0].n)));	// (the last: the fade's, its LN-1 read $00)
	const bad = fs.slice(1).findIndex((e, i) => (i < fs.length - 2 ? shape(e) !== W[bot(e)] : !shape(e).startsWith(W[bot(e)])));
	ring = `the trace: ${fs.length - 1} slots after the first, ${bad < 0 ? 'each' : 'NOT each'} its half's (top ${W[0]}, bottom ${W[1]}: 2 entries a field), the loops' marker reads x${[...loops[0]].join(', x')} and x${[...loops[1]].join(', x')}${last && `; after the last, ${last}`}`;
	if (fs.length < 3 || bad >= 0 || [...loops[0]].join() !== '99' || [...loops[1]].join() !== (LN === 312 ? '56' : '31')) notes.push(`${ring}${bad >= 0 ? `; slot ${bad + 1} after the first: ${shape(fs[bad + 1])}` : ''}`);
}
if (opts.includes('vtrace')) {
	const g = (o) => u32(VTA + o), h = g(4), e = [], hx = (v, n) => v.toString(16).toUpperCase().padStart(n, '0');
	for (let i = h + 1 - Math.min(h, 1024); i !== h + 1; i++) { const o = 36 + (i & 1023) * 8, w = g(o + 4); e.push({ t: g(o), w: w >>> 31, wr: (w >>> 30) & 1, a: (w >>> 9) & 0x1fff, d: (w >>> 22) & 0xff, n: (w & 511) + 1 }); }
	const t0 = e.length ? e[e.length - 1].t : 0, adr = (x) => (x.w ? 0xa000 + x.a : 0xd500 | (x.a & 0xff));
	for (const x of e) vtLines.push(`${(x.t - t0) | 0} ${x.w ? 'WIN' : 'CCTL'} ${x.wr ? 'W' : 'R'} $${hx(adr(x), 4)} $${hx(x.d, 2)} x${x.n}${x.n === 512 ? '+' : ''}${x.w || x.wr ? '' : ` f${x.a >> 8}`}`);
	// the header: as the firmware's variables are; the magic gone at video_run's end
	const hdr = { magic: g(0), seq: g(12), mstd: g(16), ready: g(20), underruns: g(24) }, fwv = { magic: 0, seq, mstd: mcu.sram[S.vid_mstd], ready: u32(S.vid_ready), underruns };
	for (const n in hdr) if (hdr[n] !== fwv[n] && (n !== 'magic' || done)) notes.push(`vtrace: the header's ${n} ${hdr[n]}, the firmware's ${fwv[n]}`);
	// the entries in order: the OS's cartridge check, the loader's VID_IMG, VID_START with the machine, a whole field of marker
	// reads ($D507 $A8: every second line, LN / 2 of them); with reset= after the press, and a marker read before it; the stop
	const is = (w, wr, a, d) => (x) => x.w === w && x.wr === wr && adr(x) === a && (d === undefined || x.d === d);
	const order = (list, steps) => { let i = 0; for (const [p, what] of steps) { while (i < list.length && !p(list[i])) i++; if (i++ >= list.length) return what; } return null; };
	const mrk = (x) => !x.w && !x.wr && (x.a & 0xff) === 7 && x.d === VP.VP_MARK, after = RST ? e.filter((x) => x.t >= rs.us) : e;
	const miss = order(after, [[is(1, 0, 0xbffc), "the OS's read of $BFFC"], [is(0, 1, 0xd500 | REG_IMG, 1), "the loader's VID_IMG $01"],
		[is(0, 1, 0xd500 | REG_START, MACH), `VID_START $${hx(MACH, 2)}`], [(x) => mrk(x) && x.n === LN / 2, `a field's ${LN / 2} marker reads`]]);
	if (miss) notes.push(`vtrace: no ${miss} in order${RST ? ' after RESET' : ''}`);
	if (RST && !e.some((x) => x.t < rs.us && mrk(x))) notes.push('vtrace: no marker read before RESET');
	if (stopFrame >= 0 && !e.some(is(0, 1, 0xd500 | REG_STOP))) notes.push('vtrace: no VID_STOP');		// (before RESET, in a fade's)
	if (h > 1024) notes.push(`vtrace: the ring went round (${h} entries)`);
	// the raw ring (v0.3.7): every cycle core 1 saw, the newest before RAW_MARK, oldest first as the dump prints it. It must be
	// the bus as this simulation made it (A0-A12, R/W, CCTL, S4, S5, D0-D7: a cart read's the byte the cart drove, a cycle not
	// the cart's the memory's on an XL/XE, none on a 400/800; a window write's byte is the cart's, not compared), cycle for cycle
	// up to the newest (VID_QUIT's cycle less 1, or where core 1 stood at the end); seen within a turn of the newest's time
	const rr = (i) => { const v = g(36 + 1024 * 8 + 4 * i); return v & (v >>> 31 ? 0x83a01fff : 0x83bfffff); };	// (timing_log.c's RAWW)
	let m = 1;
	while (m < RN && g(36 + 1024 * 8 + 4 * m) !== 0xd0000000) m++;
	if (CTL === 'raw') { const o = VTA + 36 + 1024 * 8 + 4 * ((m + RN - 100) % RN); mcu.sramView.setUint32(o, u32(o) ^ 1 << 5, true); }	// (its A5, 99 before the newest)
	const RV = RN - 1, raw = Array.from({ length: RV }, (_, j) => rr((m + 1 + j) % RN)), rawLines = [`raw: the last ${RV} bus cycles, the newest last; the bus last seen (the ring's last turn) at ${(g(32) - t0) | 0} us from the newest event`];
	for (let i = 0, x; i < RV; i += x) {
		const w = raw[i];
		for (x = 1; i + x < RV && raw[i + x] === w; x++) ;
		if (w) rawLines.push(`${i - (RV - 1)} ${hx(w & 0x1fff, 4)} ${w & 1 << RW ? 'R' : 'W'} ${!(w & 1 << CCTL) ? 'CCTL' : !(w & 1 << S5) ? 'S5' : !(w & 1 << S4) ? 'S4' : '-'} ${w >>> 31 ? '--' : hx((w >>> DATA_SHIFT) & 0xff, 2)}${x > 1 ? ` x${x}` : ''}`);
	}
	const exp = (c) => ((c.addr & ADDR_MASK) | (c.region === 'cctl' ? 0 : 1 << CCTL) | (c.rw ?? 1) << RW | (c.region === 's4' ? 0 : 1 << S4) | (c.region === 's5' ? 0 : 1 << S5)) |
		(!c.cart && !XL ? 1 << 31 : ((c.rw === 0 ? c.data : c.cart ? c.got : c.rd) & 0xff) << DATA_SHIFT);
	const mask = (c) => (c.region === 's5' && c.rw === 0 ? 0x83bfffff & ~(0xff << DATA_SHIFT) : 0x83bfffff);
	const ref = (qk || Math.floor(c1.t / T)) - 1, same = (j, d) => { const c = hist[(ref - d - j) & 4095]; return c && c.k === ref - d - j && (raw[RV - 1 - j] & mask(c)) === (exp(c) & mask(c)); };
	let dd = 0;
	while (dd < 32 && ![...Array(32).keys()].every((j) => same(j, dd))) dd++;
	const bad1 = dd < 32 ? [...Array(RV).keys()].find((j) => raw[RV - 1 - j] && !same(j, dd)) : 0;
	if (dd === 32) notes.push(`vtrace: the raw ring's newest cycles aren't the bus's near cycle ${ref}`);
	else if (bad1 !== undefined) { const c = hist[(ref - dd - bad1) & 4095]; notes.push(`vtrace: the raw ring's cycle ${-bad1} is ${hx(raw[RV - 1 - bad1] >>> 0, 8)}, the bus's (cycle ${c.k}, $${hx(c.addr, 4)}) ${hx((exp(c) & mask(c)) >>> 0, 8)}`); }
	const lastUs = (ref - dd + 1) * T / 1000, seen = g(32);
	if (!(seen <= lastUs + 2 && seen >= lastUs - RN * T / 1000 - 2)) notes.push(`vtrace: seen ${seen} us, the newest raw cycle's time ${lastUs.toFixed(0)} us`);
	// what it shows: of the cycles not the cart's on an XL/XE, those whose byte is the OS ROM's at $C000 or $E000 plus A0-A12
	const osb = (w) => OS && XL && !(w >>> 31) && w & 1 << CCTL && w & 1 << S5 && [0xc000, 0xe000].some((b) => OS[(b | (w & 0x1fff)) - 0xc000] === ((w >>> DATA_SHIFT) & 0xff));
	const cart = raw.filter((w) => w && (!(w & 1 << CCTL) || !(w & 1 << S5))).length, osn = raw.filter(osb).length;
	vtLines.push(`raw: ${raw.filter((w) => w).length} cycles, each the bus's (to cycle ${ref - dd}): the cart's ${cart}${OS && XL ? `, the OS ROM's bytes ${osn}` : ''}; the newest:`, ...rawLines.slice(-12));
	// the cart's button (the RUN pin): a second Pico with this one's SRAM and flash, CHIP_RESET HAD_RUN, the trace's magic as a
	// reset in mid-video leaves it, pin S running and the bus idle, flash erases and programs done at their SDK calls, until its
	// start clears the magic (vtrace_dump: 800 ms at most); then /VIDTRACE.TXT out of its file system
	const s2 = new Simulator(), m2 = s2.rp2040;
	m2.logger = new ConsoleLogger(LogLevel.Error);
	m2.loadBootrom(BOOTROM);
	m2.flash.set(mcu.flash);
	m2.sram.set(mcu.sram);
	m2.sramView.setUint32(VTA, VT_MAGIC, true);
	m2.core.PC = 0x10000000;
	m2.peripherals[0x40064].readUint32 = (off) => (off === 8 ? 0x10000 : 0);
	let pv = -1;
	while (s2.clock.nanos < 800e6 && m2.sramView.getUint32(VTA, true) === VT_MAGIC) {
		const ph = s2.clock.nanos % T, v = (IDLE & ADDR_MASK | selects({ region: 'ram' }) | ((XL ? ph >= HALF : !(ph >= RAS_GATE && ph < RAS_GATE + RAS_LOW)) ? 1 << PIN_S : 0)) >>> 0;
		if (v !== pv) { for (let p = 0; p <= RD4; p++) if (pv < 0 || ((v ^ pv) >>> p) & 1) m2.gpio[p].setInputValue(!!((v >>> p) & 1)); pv = v; }
		const pc = m2.core.PC & ~1, r = m2.core.registers;
		if (pc === er) { m2.flash.fill(0xff, r[0], r[0] + r[1]); m2.core.PC = m2.core.LR & ~1; }
		else if (pc === pr) { for (let i = 0; i < r[2]; i++) m2.flash[r[0] + i] &= m2.sram[r[1] - 0x20000000 + i]; m2.core.PC = m2.core.LR & ~1; }
		if (m2.core.waiting) s2.clock.tick(Math.max(1, Math.min(s2.clock.nanosToNextAlarm, 10)));
		else s2.clock.tick(m2.core.executeInstruction() * 1e9 / m2.clkSys);
	}
	const text = fsFile(m2.flash, 'VIDTRACETXT');
	const ver = fw('../../Atari Boot ROM/version.inc').match(/\.byte\s+"(v[^"]*)"/)[1], fl1 = text ? text.split('\r\n').slice(0, -1) : [];
	const want = `A8PicoCart ${ver} video trace | video ${XL ? 'X' : 'R'} s${u32(symbolAt('ras_sample_delay'))} | core 1: seq ${hdr.seq} mstd $${hx(hdr.mstd, 2)} | core 0: ready ${hdr.ready} underruns ${hdr.underruns} at ${(g(28) - t0) | 0} | this start ${XL ? 'X' : 'R'}`;
	const all = [...e.map((x, i) => vtLines[i]), ...rawLines], bad = fl1.slice(1).findIndex((l, i) => l !== all[i]);
	if (m2.sramView.getUint32(VTA, true) === VT_MAGIC) notes.push(`vtrace: the start after the button left the magic (${(s2.clock.nanos / 1e6).toFixed(0)} ms)`);
	if (text === null) notes.push('vtrace: no /VIDTRACE.TXT after the button');
	else if (!fl1[0].startsWith(want) || !fl1[0].endsWith(`| ${e.length} entries, us from the newest`)) notes.push(`vtrace: /VIDTRACE.TXT's first line "${fl1[0]}", want "${want}..."`);
	else if (fl1.length !== all.length + 1 || bad >= 0) notes.push(`vtrace: /VIDTRACE.TXT has ${fl1.length - 1} lines, the ring ${all.length}${bad >= 0 ? `; line ${bad + 2} "${fl1[bad + 1]}", want "${all[bad]}"` : ''}`);
	vtLines.unshift(`vtrace: ${e.length} entries (head ${h}), the press at ${RST ? ((rs.us - t0) | 0) : '-'} us from the newest; the button: the Pico's start wrote /VIDTRACE.TXT (${text ? text.length : 0} bytes, ${fl1.length} lines) by ${(s2.clock.nanos / 1e6).toFixed(0)} ms: ${fl1[0] ?? ''}`);
}
for (const n of notes) if (OWN && OWN.test(n) && !own++) ownFirst = n;
const ok = !error && done && errors === 0 && !notes.length && failures.length === 0;
const w = (r) => writes[r] ?? 0;
console.log(`${clipPath.split(/[\\/]/).pop()} (${CV || SMS ? `${TN}, ${clip.length >> 10}K` : NES ? `NES, ${clip[4] * 16}K program` : `${fpal ? 'PAL' : 'NTSC'} file`}) on a machine of ${mpal ? 'PAL' : 'NTSC'} ANTIC, ${gpal ? 'PAL' : 'NTSC'} GTIA${CTL ? ` [control ${CTL}]` : ''}: ${MISS >= 0 ? `the marker missed in frame ${MISS} (VID_QUIT with no VID_STOP), ` : ''}${done ? 'back to the menu' : 'NOT back'}, ${seq} fields played (${frames} frames${NES ? '' : `, the file round ${wraps} times`}), ${snds} sound lines checked, ${NES ? `a stamp at most ${stampWorst.toFixed(2)} us from its write` : `the measured field ${measured.toFixed(2)} us (the machine's ${period.toFixed(2)}; a stamp at most ${stampWorst.toFixed(2)} us from its write), the firmware's step the rule's in ${stepsCmp - stepsBad} of ${stepsCmp} fields, ${lastStep}/65536 at the end (the machine's ratio ${ratio.toFixed(2)})`}, VID_START ${starts} time${starts === 1 ? '' : 's'} (${accepted} accepted, data $${MACH.toString(16).padStart(2, '0')}), underruns ${underruns}, PRIOR writes ${priorW}, late WSYNC ${lateWsync}, errors ${errors}; ${bus.reads} cart reads checked on the bus, wrong ${bus.bad}, contention ${bus.contention}`);
console.log(`  cart accesses in the 3 bus cycles after a write the cart works on: ANTIC's playfield fetches after ${w(WSYNC)} WSYNC writes ${near[0] + near[1] + near[2]} (1, 2, 3 cycles after: ${near.join(', ')}), allowed; after ${w(REG_IMG)} VID_IMG, ${w(REG_FIELD)} VID_FIELD, ${w(REG_START)} VID_START, ${w(REG_STOP)} VID_STOP, ${w(REG_QUIT)} VID_QUIT writes, and the CPU's after any, none allowed`);
const c1k = c1r && Math.floor(c1r.t / T);
console.log(`  pins: OE ever set on GPIO ${set(pins.ever)}; D0-D7 made outputs in ${pins.d} bus cycles, ${pins.dBad} of them not a cart read; RD5 high and RD4 low checked on ${pins.sess} cycles of the session; ${c1r ? `core 1 reset ${((c1r.t - qk * T) / 1000).toFixed(0)} us after VID_QUIT, D0-D7 ${c1r.oe ? 'outputs' : 'inputs'} then, ${next.k - c1k} cycles checked after it${menuK ? ` (the menu's ROM read from ${menuK - 24 - c1k} cycles after it, then ${next.k - menuK} more)` : ''}` : BTN ? 'the Pico reset whole (the button)' : 'core 1 not reset after VID_QUIT'}`);
if (HOST) console.log(`  ${TN}: field${TWO ? `s ${HOST.n - 1} and ${HOST.n}` : ` ${HOST.n}`}'s window${TWO ? 's' : ''} ${picOk ? `the host's frame ${HOST.n} (${SMS ? 'sms/host.c' : 'nes_host'})${TWO ? ', its A and B' : ''}, byte for byte` : `NOT the host's frame ${HOST.n} (below)`} (${lit} of ${2 * PIC} pixels lit); ${nesTime || `no /${TN}TIME.TXT`}
  ${TN}: the split ${splits} times; inputs: the pads $${pads.idle.toString(16)} before the key, $${pads.key[0].toString(16)} $${pads.key[1].toString(16)} in its frames (key=${KEY})${KEYS.length ? `, keys=${opt('keys')}` : ''}; ESC at frame ${ESC_AT}, the stop's fade at ${stopFrame}; pauses ${pz.runs} (${pz.n} fields, the first made at frame ${pz.from}, the emulator on at ${pz.to}); ${ring || 'the trace not read'}`);
if (CV) console.log(`  ${TN}: every line's picture and sound the harness's (tests/cores) but where it says below: ${snds} lines, ${cvLit} pixels not black, the picture's scan lines ${[...cvRows].join(', ')}; ${nesTime || `no /${TN}TIME.TXT`}
  ${TN}: the split ${splits} times; inputs: ${CV === 'GP' ? `the pad $${pads.idle.toString(16)} before the key, $${pads.key[0].toString(16)} in its frames (key=${KEY})` : `key=${KEY}`}${KEYS.length ? `, keys=${opt('keys')}` : ''}; ESC at field ${ESC_AT}, the stop's fade at ${stopFrame}; pauses ${pz.runs} (${pz.n} fields, the first made at ${pz.from}, the core on at ${pz.to}); ${ring || 'the trace not read'}`);
if (BTN) console.log(`  the cart's button at frame ${BTN[0]} line ${BTN[1]} cycle ${BTN[2]}, the Pico in reset ${HOLD} ms: the steps' AUDC writes before the mute ${btn.garbage}, the mute ${mute < 0 ? 'never' : ((mute - btn.at) / 114).toFixed(1) + ' lines after it'}; the hand-back's $D5DF writes ${btn.hand}; COLDSV ${btn.cold < 0 ? 'never' : ((btn.cold - btn.reboot) / (114 * LN)).toFixed(1) + ' fields after the reboot, the menu ' + (btn.served ? 'served' : 'NOT served')}; the OS at the menu's CARTCS ${btn.menu < 0 ? 'never' : ((btn.menu - btn.cold) * T / 1e6).toFixed(0) + ' ms after COLDSV'}`);
console.log(`  ${((sim.clock.nanos + tOff) / 1e6).toFixed(1)} ms of the Pico's time simulated in ${((performance.now() - WALL0) / 1000).toFixed(1)} s`);
if (RST || BTN) {		// what RESET or the button did, in order; where everything was at the end
	for (const e of ev) console.log('  ' + e);
	console.log(`  at the end: frame ${frames} line ${line}, the 6502 at $${opPC.toString(16)}${os ? ' (in the OS)' : ''}, last PCs ${pcs.map((p) => p.toString(16)).join(' ')}; vid_seq ${seq}, vid_ready ${u32(S.vid_ready)}, vid_mstd $${mcu.sram[S.vid_mstd].toString(16)}, stop ${mcu.sram[S.vid_stop_req]}; core 0 $${mcu.core.PC.toString(16)}${mcu.core.waiting ? ' (waiting)' : ''}, core 1 $${mcu.core1.PC.toString(16)}; NMIEN $${nmien.toString(16)} DMACTL $${dmactl.toString(16)} DLIST $${dlistReg.toString(16)} PORTB $${portb().toString(16)}; $A000-$BFFF writes ${s5w}`);
}
for (const l of vtLines) console.log('  ' + l);
for (const n of notes) console.log('  ' + n);
for (const f of failures) console.log('    ' + f);
console.log(ok ? 'PASS' : 'FAIL');
if (CTL) console.log(own ? `control ${CTL}: failed for its own reason (${own} times), first: ${ownFirst}` : `control ${CTL}: ${ok ? 'PASSED' : 'failed, but never for its own reason'} (${OWN})`);
process.exit((CTL ? !ok && own > 0 : ok) ? 0 : 1);
