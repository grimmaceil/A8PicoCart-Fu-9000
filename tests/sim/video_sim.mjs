/*
 * The video player, the real firmware on a simulated Atari 400/800.
 *
 * Runs the firmware's UF2 in rp2040js (both cores, as bus_sim.mjs's bigcart=
 * does) on a cartridge bus driven the way bus_sim.mjs drives it (pin S =
 * RASTIME, the address garbage until it settles, write data timing), and
 * plays an .A8V from a flash file system image:
 *   the menu: reset sled, READ_CUR_DIR, OPEN_ITEM on the .A8V ($D501 = 6),
 *   ACTIVATE ($FF), the reboot stub's wait for 'A8' at $D5FC, the OS's cold
 *   start (the cartridge's header), then the REAL player (vplayer.h) on a 6502
 *   that runs its bus cycles, with ANTIC's DMA stealing cycles and WSYNC
 *   holding the CPU (tests/video/vsim.c's timing: 114 cycles a line, refresh
 *   at cycles 25-57, display list at 1-3, 40 bytes at 26-104 every other
 *   cycle, WSYNC released at 105), until a key stops it, the sound fades and
 *   the CPU cold starts: the menu must be served again.
 * Core 0 runs video_open and video_run for real, core 1 emulate_video: what the
 * Atari gets is what the firmware drives. Nothing of the firmware is modelled;
 * the checks (vsim.c's) read the bus: the display list as ANTIC fetches it
 * (3 or 6 blank lines, the first picture line 32 or 56, the JVB back to the
 * list's start), each display line's 40 bytes (every other field with the
 * line pair swapped), PRIOR and COLBK written in the horizontal blank before
 * the right line and the sound level of each line (AUDC1-4), all against
 * FILE.expect (tests/video/mkclip.py: the file's records, their sound and
 * pictures). The sound is expected at the rate the firmware measures: core 1
 * stamps each field's start with the timer (rp2040js's), the stamps are read
 * here out of the firmware's ring, checked against the simulated machine's
 * own field times (each within 2 us, the mean period within 0.01%), and the
 * position worked out from them by tests/video/vpos.h's rule in this file's
 * words. A file of the other standard than the machine's has its pictures
 * mapped here through colortab.h's tables, the hue lines' bytes and the
 * luminance lines' COLBK. VID_START's data (130 NTSC, 155 PAL),
 * the field's 262 or 312 blocks, no VID_START after the first, no
 * underruns, the fade and the menu back; and the bus: every cart read driven
 * by 70 ns before PHI2 falls and held to 5 ns after, nothing driven in other
 * cycles.
 *
 * node video_sim.mjs FIRMWARE.uf2 FIRMWARE.elf.map FS.img FILE.A8V [options]
 *   machine=ntsc|pal   the simulated Atari (default ntsc): 262 or 312 lines,
 *                      558.7 or 563.9 ns bus cycle, GTIA's PAL register
 *   period=US          its field time in microseconds instead (the bus cycle
 *                      is that / lines / 114): 16855 is an NTSC machine 1% slow
 *   fields=N           the key goes down at frame N (default 24)
 *   key=option|start|select|key|shift|fire|fire2, keyframes=N (3)
 *   td= tads= maxms=   as bus_sim.mjs (RASTIME's low time, address settle)
 *   expect-fail        a control: exit 0 if it FAILS
 *   ctl=NAME           a control that breaks the firmware's RAM: pal262 (core 0
 *                      builds NTSC fields on a PAL machine), jvb (the PAL patch
 *                      corrupted), dlist (the display list's first blank lines
 *                      changed), badpic (a byte of the picture), or the
 *                      checks: nomap (a file of the other standard expected
 *                      with its own hues), norate (the sound expected a sample a
 *                      line, the step 1.0 whatever the machine), nominal (the
 *                      sound expected at the standard's nominal line rate, not
 *                      the measured one), snd (the
 *                      expected sound +1), wsync (WSYNC releases the
 *                      CPU at cycle 60: the blocks land mid-line)
 */
import { readFileSync } from 'fs';
// rp2040js 1.4.3 with a second core (PR #112) and this repo's fixes: vendor/rp2040js/README.md
import { Simulator, ConsoleLogger, LogLevel } from './vendor/rp2040js/dist/esm/index.js';

const [, , uf2Path, mapPath, fsPath, clipPath, ...opts] = process.argv;
const WALL0 = performance.now();
const opt = (n, d) => { const o = opts.find((x) => x.startsWith(n + '=')); return o ? o.slice(n.length + 1) : d; };
const mpal = opt('machine', 'ntsc') === 'pal', CTL = opt('ctl', ''), KEY = opt('key', 'option');
const KEY_AT = +opt('fields', 24), KEY_FRAMES = +opt('keyframes', 3);

// ---- the machine, the clip (video.h, vplayer.h) ----
const LN = mpal ? 312 : 262, FIRST = mpal ? 56 : 32;
const NOMINAL = mpal ? 1e9 / 1773447.5 : 1e9 / 1789772.5;		// the standard's bus cycle, ns
const T = opt('period') ? +opt('period') * 1000 / (LN * 114) : NOMINAL, HALF = T / 2;
const ROWS = 192, LB = 40, PIC = ROWS * LB, STRIDE = 40, RING = 4;
const REG_QUIT = 0xdf, REG_CLOCK = 0xf0, REG_STOP = 0xf1, REG_START = 0xf2, REG_FIELD = 0xf4;
const WS = CTL === 'wsync' ? 60 : 105;		// WSYNC releases the CPU at cycle 105 (the control: 60, the blocks land mid-line)
const T_AH = 20, T_ADS = +opt('tads', 140), T_MDS = 100, T_HW = 20, RAS_GATE = 10, RAS_LOW = +opt('td', 100), CHECK_EARLY = 70, CHECK_LATE = 5;
const ADDR_MASK = 0x1fff, DATA_SHIFT = 13, CCTL = 21, PIN_S = 22, RW = 23, S4 = 24, S5 = 25, RD4 = 26, RD5 = 27;
const fw = (f) => readFileSync(new URL('../../source/Pico VSCode Project/a8_pico_cart/' + f, import.meta.url), 'latin1');
const vph = fw('vplayer.h');
const VP = Object.fromEntries([...vph.matchAll(/#define\s+(VP_\w+)\s+(0x[0-9A-Fa-f]+|\d+)/g)].map((m) => [m[1], Number(m[2])]));
const vplayer = [...vph.split('{')[1].split('}')[0].matchAll(/0x([0-9a-f]{2})/g)].map((m) => parseInt(m[1], 16));
if (vplayer.length !== VP.VP_LEN) throw new Error('vplayer.h');
if (mpal) vplayer[VP.VP_JVB - VP.VP_BASE] = VP.VP_DLIST_PAL & 0xff;		// (core 0's patch of the JVB)
const romH = fw('rom.h'), rom = [...romH.split('{')[1].split('}')[0].matchAll(/0x([0-9a-f]{2})/g)].map((m) => parseInt(m[1], 16));
const clip = readFileSync(clipPath), fpal = clip[5] === 1;
// FILE.expect: u32 the sound's rate (mHz), u32 records; a record: u8 a picture comes with it, u32 samples, the samples, the picture shown
const expect = readFileSync(clipPath.replace(/\.A8V$/i, '.expect')), RATE = expect.readUInt32LE(0), NEXP = expect.readUInt32LE(4);
const recs = [];		// { start: its first sample's number, n, snd: offset of its sound, pic: of its picture }
let TOTAL = 0;
for (let r = 0, at = 8; r < NEXP; r++) { const n = expect.readUInt32LE(at + 1); recs.push({ start: TOTAL, n, snd: at + 5, pic: at + 5 + n }); TOTAL += n; at += 5 + n + PIC + ROWS; if (r === NEXP - 1 && at !== expect.length) throw new Error('not a .expect file'); }
if (fpal !== mpal && CTL !== 'nomap') {		// the other standard's machine: the firmware maps the hues (video.h), so the expected pictures are mapped here
	const tab = [...fw('colortab.h').split('{').slice(1).join('').matchAll(/0x([0-9A-F]{2})/g)].map((m) => parseInt(m[1], 16)).slice(fpal * 512, fpal * 512 + 512);
	if (tab.length !== 512) throw new Error('colortab.h');
	for (let f = 0; f < NEXP; f++) {
		const p = expect.subarray(recs[f].pic);
		for (let j = 0; j < ROWS; j++) {
			if (j & 1) for (let i = 0; i < LB; i++) p[j * LB + i] = tab[p[j * LB + i]];
			else p[PIC + j] = tab[256 + p[PIC + j]];
		}
	}
}

// ---- the Pico ----
const sim = new Simulator(), mcu = sim.rp2040;
mcu.logger = new ConsoleLogger(LogLevel.Error);
mcu.loadBootrom(new Uint32Array([...readFileSync(new URL('./vendor/rp2040js/demo/bootrom.ts', import.meta.url), 'utf8').matchAll(/0x[0-9a-f]{8}/g)].map((m) => Number(m[0]))));
const uf2 = readFileSync(uf2Path);
for (let off = 0; off + 512 <= uf2.length; off += 512) mcu.flash.set(uf2.subarray(off + 32, off + 32 + uf2.readUInt32LE(off + 16)), uf2.readUInt32LE(off + 12) - 0x10000000);
mcu.core.PC = 0x10000000;
mcu.peripherals[0x40064].readUint32 = (off) => (off === 8 ? 0x10000 : 0);		// CHIP_RESET: the cart's reset button (HAD_RUN): the sled first
mcu.flash.set(readFileSync(fsPath), 1024 * 1024);
mcu.gpio[RD4].setInputValue(false);
const mapText = readFileSync(mapPath, 'utf8');
const symbolAt = (name) => { const m = mapText.match(new RegExp(`^\\s+0x([0-9a-f]+)\\s+${name}(\\s*=.*)?\\s*$`, 'm')); if (!m) throw new Error(`symbol ${name} not in ${mapPath}`); return parseInt(m[1], 16) - 0x20000000; };
const S = Object.fromEntries(['cart_ram', 'cart_d5xx', 'vid_seq', 'vid_ring', 'vid_underruns', 'vid_stop_req', 'vid_mstd'].map((n) => [n, symbolAt(n)]));
const hasSled = /\semulate_reset_sled_ras\s*$/m.test(mapText);
const u32 = (a) => mcu.sramView.getUint32(a, true), u16 = (a) => mcu.sramView.getUint16(a, true);

// core 1 is rp2040js's own (the boot ROM runs the firmware's launch); it has its own SysTick (as bus_sim.mjs's c1: rp2040js has one, shared)
const c1 = { t: 0, core: mcu.core1, cur: false, sbase: 0, rvr: 0 };
const isSyst = (a) => c1.cur && a >= 0xe000e010 && a <= 0xe000e01c;
const syst1 = (a, v) => {
	if (v === undefined) return a === 0xe000e018 ? (0x1000000 - Math.round((c1.t - c1.sbase) * mcu.clkSys / 1e9)) & 0xffffff : a === 0xe000e014 ? c1.rvr : 5;
	if (a === 0xe000e018) c1.sbase = c1.t; else if (a === 0xe000e014) c1.rvr = v;
};
const read32 = mcu.readUint32.bind(mcu), write32 = mcu.writeUint32.bind(mcu);
mcu.readUint32 = (a) => ((a >>>= 0), isSyst(a) ? syst1(a) : read32(a));
mcu.writeUint32 = (a, v) => { a >>>= 0; if (isSyst(a)) syst1(a, v >>> 0); else write32(a, v); };

// ---- checks' bookkeeping ----
const failures = [];
let errors = 0, firstErr = -1, lastErr = -1;
const fail = (m) => { if (failures.length < 12) failures.push(m); };
const err = (m) => { if (firstErr < 0) firstErr = frames; lastErr = frames; if (errors++ < 12) fail(`frame ${frames}: ${m}`); };
const bus = { reads: 0, bad: 0, contention: 0 };

// ---- the Atari's side: RAM, chips, the beam ----
const ram = new Uint8Array(65536), IDLE = 0x600, wr = (a, v) => 0x10000 | a | (v << 17);
let vid = false, line = 0, col = 0, frames = 0, bc = 0;			// the beam, from the 6502's start: line 200, cycle 0
let dmactl = 0, dlistReg = 0, consol = 7, skstat = 0xff, trig0 = 1, trig1 = 1;
let wrEnd = 0, jvbs = 0, snds = 0, accepted = 0, haltUntil = 0, sinceW = 99, opPC = 0, blk = 0, running = false, starts = 0, priorW = 0, lateWsync = 0, fields = 0, quit = false, fadeDone = false;
const setKeys = () => {
	const down = frames >= KEY_AT && frames < KEY_AT + KEY_FRAMES;
	consol = down && KEY === 'option' ? 3 : down && KEY === 'select' ? 5 : down && KEY === 'start' ? 6 : 7;
	skstat = down && KEY === 'key' ? 0xfb : down && KEY === 'shift' ? 0xf7 : 0xff;
	trig0 = down && KEY === 'fire' ? 0 : 1; trig1 = down && KEY === 'fire2' ? 0 : 1;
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
const stamps = [], fx = [];		// field N: its stamp; { snd: its lines' samples, rec: its picture's record, step }
let px = { i: 0, frac: 0 }, stampWorst = 0, fieldAt = 0;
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
			snd[k] = expect[recs[rec].snd + px.i - recs[rec].start];
			px.frac += step; px.i += px.frac >>> 16; px.frac &= 0xffff;
			if (px.i >= TOTAL) px.i = px.frac = 0;
		}
		fx.push({ snd, rec, step });
	}
	return fx[seq];
};
let fcache = { seq: -1 };
const field = () => {		// the field core 1 plays; the fade's last block jumps to QUIT (peeked in the ring, vid_field_t: code[12504], u16 lines, win, next, u32 t)
	const seq = u32(S.vid_seq);
	if (fcache.seq !== seq) {
		const ring = u32(S.vid_ring), base = ring - 0x20000000, size = u32(base + 12512) - ring;	// (its size: where the next field is)
		const f = base + (seq % RING) * size;
		fcache = { seq, fade: u16(f + (u16(f + 12504) - 1) * STRIDE + 0x22) === VP.VP_QUIT };
		if (seq > 0) {		// core 1's stamp of this field's start, against the bus's own time of the write (fieldAt, ns)
			stamps[seq] = u32(f + 12516);
			const d = Math.abs(stamps[seq] - fieldAt / 1000);
			stampWorst = Math.max(stampWorst, d);
			if (d > 2) err(`field ${seq}: stamped ${stamps[seq]} us, its VID_REG_FIELD write was at ${(fieldAt / 1000).toFixed(1)}`);
		}
	}
	return fcache;
};
const expPic = (seq, fade) => expect.subarray(recs[expTo(seq, fade).rec].pic);
const expSnd = (seq, k) => expTo(seq, false).snd[k];

// the 6502's writes to the chips (vsim.c's wr8): the cycle c has its beam position
const audc = [0, 0, 0, 0];
let fadeLevel = 99;
const blockWrite = (a, v, c) => {
	if (!running) return err(`a write to $${a.toString(16)} from $D5xx before a field's first block`);
	const f = field(), seq = f.seq;
	if (a === 0xd01b || a === 0xd01a) {
		const l = c.col === 113 ? c.line + 1 : c.line, cy = c.col === 113 ? 0 : c.col + 1;		// (vsim.c: the position after the cycle)
		const before = (cy >= 100 ? l + 1 : l) % LN, reg = a === 0xd01b ? 'PRIOR' : 'COLBK';
		if (!(cy >= 100 || cy <= 20)) err(`${reg} written mid-line ${l} at cycle ${cy}`);
		if (blk !== before) err(`block ${blk}'s ${reg} lands before line ${before} (cycle ${cy})`);
		if (a === 0xd01b) priorW++;
		const j = blk - FIRST, src = j ^ (seq & 1), shown = j >= 0 && j < ROWS, e = expPic(seq, f.fade);
		const want = a === 0xd01b ? (shown && (src & 1) ? 0xc1 : 0x41) : shown ? e[PIC + src] : 0;
		if (v !== want) err(`field ${seq}, line ${blk}: ${reg} $${v.toString(16)}, the picture's line ${src} wants $${want.toString(16)}`);
		return;
	}
	const voice = [0xd201, 0xd203, 0xd205, 0xd207].indexOf(a);
	if (voice < 0) return err(`a block writes $${a.toString(16)}`);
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
		const s = expSnd(seq, blk), want = Math.floor(s * 60 / 255 + 0.5) + (CTL === 'snd' ? 1 : 0);
		if (level !== want) err(`field ${seq}, line ${blk}: sound level ${level}, the file's sample ${s} wants ${want}`);
	}
};
const coreWrite = (r, v) => {		// $D5xx: core 1's registers
	if (r === REG_CLOCK) { sinceW = 0; if (blk < LN - 1) blk++; }
	else if (r === REG_FIELD) {
		sinceW = 0;
		if (running && blk !== LN - 1) err(`a field of ${blk + 1} blocks, the machine's ${LN} lines`);
		blk = 0; fields++; fieldAt = wrEnd;		// (the write's cycle ends: core 1 has taken it)
	} else if (r === REG_START) {
		const want = mpal ? 155 : 130;
		if (v !== want) err(`VID_START's data ${v}, want ${want}`);
		if (running) err('VID_START after the field had started: the 6502 resynced');
		running = false; starts++; blk = 0;
	} else if (r === REG_QUIT) quit = true;
};

// ---- ANTIC (vsim.c: the display list at line 8 of each frame, then each line's fetches) ----
let aOn = false, dlp = 0, dlStart = 0, aBlank = 0, aMode = false, aNeed = 0, aJvb = false, ctr = 0, pfFirst = -1, pfN = 0, pfLast = -1;
const antic = () => {		// the beam's cycle: an ANTIC cycle [address, kind], or null
	if (col === 0) {
		if (line === 8) { aOn = !!(dmactl & 0x20); dlp = dlStart = dlistReg; aBlank = 0; pfFirst = -1; pfN = 0; }
		aMode = false; aNeed = 0;
		if (aOn) { if (aBlank > 0) aBlank--; else aNeed = 1; }		// (a blank instruction's other lines fetch nothing)
	}
	if (col >= 1 && col <= aNeed) return [dlp, col === 1 ? 'dl' : 'dx'];		// the instruction at 1, its address at 2 and 3
	if (col >= 25 && col <= 57 && ((col - 25) & 3) === 0) return [line & 0xff, 'ref'];
	if (aMode && col >= 26 && col < 106 && !(col & 1)) return [(ctr & 0xf000) | ((ctr + ((col - 26) >> 1)) & 0xfff), 'pf'];
	return null;
};
const pfLine = () => { aMode = true; if (pfFirst < 0) pfFirst = line; pfN++; pfLast = line; };
let lo = 0;
const anticDone = (c) => {		// its byte is in
	const b = c.got < 0 ? 0xff : c.got;
	if (c.kind === 'dl') {
		dlp++;
		const m = b & 15;
		if (m === 0) aBlank = (b >> 4) & 7;
		else if (m === 1) { if (b !== 0x41) err(`display list: $${b.toString(16)}`); aNeed = 3; aJvb = true; }
		else if (m === 15) { if (b & 0x40) aNeed = 3; else pfLine(); }
		else { err(`display list: $${b.toString(16)}`); aOn = false; }
	} else if (c.kind === 'dx') {
		dlp++;
		if (c.col === 2) { lo = b; return; }
		ctr = lo | (b << 8);
		if (!aJvb) return pfLine();
		aJvb = false; aOn = false; dlistReg = ctr; jvbs++;		// the JVB: the list's own start
		if (ctr !== dlStart) err(`display list: JVB to $${ctr.toString(16)}, the list starts at $${dlStart.toString(16)}`);
		if (pfFirst !== FIRST || pfN !== ROWS || pfLast !== FIRST + ROWS - 1) err(`display list: the picture's lines ${pfFirst}-${pfLast} (${pfN}), want ${FIRST}-${FIRST + ROWS - 1}`);
	}
};

// ---- the cycle provider: cycle k, from the 6502's request, or ANTIC's ----
const win = new Map();
let gk = 0, pend = 0, lastC = null, gen = null, want = undefined, done = false;
const regionOf = (a) => (a >= 0xa000 && a < 0xc000 ? 's5' : (a & 0xff00) === 0xd500 ? 'cctl' : a >= 0x8000 && a < 0xa000 ? 's4' : 'ram');
const staticByte = (a) => (a >= VP.VP_BASE && a < VP.VP_BASE + VP.VP_LEN ? vplayer[a - VP.VP_BASE] : undefined);
const regRead = (a, c) => (a === 0xd014 ? (mpal ? 1 : 0x0f) : a === 0xd40b ? c.line >> 1 : a === 0xd20f ? skstat : a === 0xd01f ? consol : a === 0xd010 ? trig0 : a === 0xd011 ? trig1 : ram[a]);

function settle() {		// the last cycle's result: the CPU gets its byte, its write has its effect
	const c = lastC;
	if (!c) return;
	lastC = null;
	if (c.kind) return anticDone(c);
	if (c.halted) return;
	if (c.rw) {
		if (c.cart && sinceW < 3 && vid) err(`cart read $${c.addr.toString(16)} ${sinceW} bus cycles after a clock/field write`);
		sinceW++;
		let v = c.cart ? (c.got >= 0 ? c.got : c.addr >> 8) : regRead(c.addr, c);
		if (c.addr === opPC && c.addr === 0xd500 && vid) { const was = running; running = v === 0xa9; if (running && !was) accepted++; }			// a block's first byte: core 1 has started (not JMP resync)
		step(v);
	} else {
		sinceW++;
		const a = c.addr, v = c.data;
		if (c.cart) { if (vid) { wrEnd = (c.k + 1) * T; coreWrite(a & 0xff, v); } }
		else if (a === 0xd40a) {		// WSYNC: the CPU waits for cycle 105 of this line (of the next, if past it)
			const cy = c.col === 113 ? 0 : c.col + 1;
			if (cy >= WS) { lateWsync++; err(`a block ran past its line (WSYNC at line ${c.line} cycle ${cy})`); haltUntil = c.bc + 1 + (114 - cy) + WS; }
			else haltUntil = c.bc + 1 + (WS - cy);
		} else if (a === 0xd400) dmactl = v;
		else if (a === 0xd402) dlistReg = (dlistReg & 0xff00) | v;
		else if (a === 0xd403) dlistReg = (dlistReg & 0xff) | (v << 8);
		else if (opPC >= 0xd500 && opPC < 0xd500 + STRIDE && vid) blockWrite(a, v, c);
		else if (a < 0xa000) ram[a] = v;
		step();
	}
}
const step = (v) => { const r = gen.next(v); if (r.done) done = true; else pend = r.value; };

function make(k) {
	settle();
	let c = { k, addr: IDLE, rw: 1 }, a;
	if (vid) {
		if (col === 0 && line === 0) setKeys();
		a = antic();
		c.line = line; c.col = col; c.frames = frames; c.bc = bc;
	}
	if (a) {
		c.addr = a[0]; c.kind = a[1]; c.antic = true; c.cart = c.addr >= 0xa000 && c.addr < 0xc000;
		if (a[1] !== 'pf' && c.cart) c.exp = staticByte(c.addr);
		if (a[1] === 'pf') {
			c.i = (col - 26) >> 1;
			const f = field(), seq = f.seq, j = line - FIRST, e = expPic(seq, f.fade);
			if (running && j >= 0 && j < ROWS) c.exp = e[(j ^ (seq & 1)) * LB + c.i];
			if (c.i === 39) ctr = (ctr & 0xf000) | ((ctr + LB) & 0xfff);
		}
	} else {
		const p = pend, w = !!(p & 0x10000);
		c.addr = p & 0xffff; c.rw = w ? 0 : 1; c.data = (p >> 17) & 0xff;
		c.halted = vid && !w && bc < haltUntil;
		c.region = regionOf(c.addr);
		c.cart = c.region === 's5' || c.region === 'cctl';
		if (!w) c.exp = want ?? (c.cart && c.region === 's5' ? staticByte(c.addr) : undefined);
		if (c.halted) c.exp = undefined;		// (the CPU's read repeats: core 1 changes nothing)
		want = undefined;
		if (!w && c.cart && !c.halted && vid) c.opfetch = c.addr === opPC;
	}
	c.region = regionOf(c.addr);
	c.loose = c.cart && (quit || (!vid && c.region === 'cctl'));	// (the menu's commands: the cart is busy, reads float until it answers; after QUIT the menu isn't served yet)
	if (vid) { if (++col === 114) { col = 0; if (++line === LN) { line = 0; frames++; } } bc++; }
	lastC = c;
	return c;
}
const at = (k) => {
	if (k < 0) return { addr: IDLE, rw: 1, region: 'ram' };
	while (gk <= k) { win.set(gk, make(gk)); win.delete(gk - 16); gk++; }
	return win.get(k);
};

// ---- the 6502: the opcodes the player uses; a cycle at a time (addresses; + $10000 and the byte << 17: a write) ----
function* cpu(pc) {
	let A = 0, X = 0, Y = 0, S = 0xff, C = 0, Z = 0, N = 0;
	const nz = (v) => { v &= 255; Z = +!v; N = v >> 7; return v; };
	const ok = (a) => (a >= VP.VP_START && a < VP.VP_BASE + VP.VP_LEN) || (a >= 0xd500 && a < 0xd500 + STRIDE) || (a >= 0x600 && a < 0x623);
	const br = function* (t) { const o = yield pc++; if (t) { yield pc; const to = (pc + (o << 24 >> 24)) & 0xffff; if ((to ^ pc) & 0xff00) yield (pc & 0xff00) | (to & 255); pc = to; } };
	for (;;) {
		opPC = pc;
		if (!ok(pc)) { err(`PC $${pc.toString(16)} out of the player`); throw new Error('the 6502 left the player'); }
		const op = yield pc++;
		let l, h, z, v;
		switch (op) {
		case 0x78: yield pc; break;											// SEI
		case 0xa9: A = nz(yield pc++); break;
		case 0xa2: X = nz(yield pc++); break;
		case 0xa0: Y = nz(yield pc++); break;
		case 0xa5: A = nz(yield (yield pc++)); break;
		case 0xa6: X = nz(yield (yield pc++)); break;
		case 0xad: l = yield pc++; h = yield pc++; A = nz(yield (h << 8 | l)); break;
		case 0xbd: l = yield pc++; h = yield pc++; if (l + X > 255) yield (h << 8) | ((l + X) & 255); A = nz(yield ((h << 8 | l) + X) & 0xffff); break;
		case 0x85: z = yield pc++; yield wr(z, A); break;
		case 0x86: z = yield pc++; yield wr(z, X); break;
		case 0x84: z = yield pc++; yield wr(z, Y); break;
		case 0x8d: l = yield pc++; h = yield pc++; yield wr(h << 8 | l, A); break;
		case 0x8e: l = yield pc++; h = yield pc++; yield wr(h << 8 | l, X); break;
		case 0x8c: l = yield pc++; h = yield pc++; yield wr(h << 8 | l, Y); break;
		case 0x9d: l = yield pc++; h = yield pc++; yield (h << 8) | ((l + X) & 255); yield wr(((h << 8 | l) + X) & 0xffff, A); break;
		case 0x29: A = nz(A & (yield pc++)); break;
		case 0x2d: l = yield pc++; h = yield pc++; A = nz(A & (yield (h << 8 | l))); break;
		case 0xc9: v = yield pc++; C = +(A >= v); nz(A - v); break;
		case 0xc5: v = yield (yield pc++); C = +(A >= v); nz(A - v); break;
		case 0xec: l = yield pc++; h = yield pc++; v = yield (h << 8 | l); C = +(X >= v); nz(X - v); break;
		case 0xe8: yield pc; X = nz(X + 1); break;
		case 0xca: yield pc; X = nz(X - 1); break;
		case 0x8a: yield pc; A = nz(X); break;
		case 0xf0: yield* br(Z); break;
		case 0xd0: yield* br(!Z); break;
		case 0xb0: yield* br(C); break;
		case 0x10: yield* br(!N); break;
		case 0x4c: l = yield pc++; h = yield pc++; pc = h << 8 | l; if (pc === 0xe477) return; break;		// COLDSV: back to the menu
		case 0x20: l = yield pc++; yield 0x100 | S; yield wr(0x100 | S, pc >> 8); S = (S - 1) & 255; yield wr(0x100 | S, pc & 255); S = (S - 1) & 255; h = yield pc; pc = h << 8 | l; break;
		case 0x60: yield pc; yield 0x100 | S; S = (S + 1) & 255; l = yield 0x100 | S; S = (S + 1) & 255; h = yield 0x100 | S; pc = h << 8 | l; yield pc; pc++; break;
		default: throw new Error(`opcode $${op.toString(16)} at $${opPC.toString(16)} isn't in this model`);
		}
	}
}

// ---- the menu's side of it, then the player ----
const rd5 = () => mcu.gpio[RD5].outputEnable && mcu.gpio[RD5].outputValue;
const menuUp = () => mcu.sram[S.cart_d5xx] === 0x11;
const fatal = (m) => { throw new Error(m); };
function* command(cmd) {		// $D5DF, then $D500 reads $11 when the cart is done
	yield wr(0xd5df, cmd);
	for (let n = 0; ; n++) { if ((yield 0xd500) === 0x11) return; if (n > 400000) fatal(`command $${cmd.toString(16)} not answered`); }
}
function* atari() {
	while (!rd5()) yield IDLE;
	if (hasSled) { for (let i = 0; i < 64; i++) yield IDLE; yield wr(0xd5df, 0x8d); }		// the reset sled's code
	while (!menuUp()) yield IDLE;
	for (let i = 0; i < 20; i++) yield IDLE;
	yield* command(0x01);															// READ_CUR_DIR: one file
	if ((yield 0xd501) !== 0 || (yield 0xd502) !== 1) fatal('READ_CUR_DIR');
	yield wr(0xd500, 0);
	yield* command(0x00);															// OPEN_ITEM on it
	const ans = yield 0xd501;
	if (ans !== 6) fatal(`OPEN_ITEM answered ${ans}, want 6 (the video player)${ans === 4 ? ': ' + String.fromCharCode(...mcu.sram.subarray(S.cart_d5xx + 2, S.cart_d5xx + 34)).replace(/\0.*/, '') : ''}`);
	yield wr(0xd5df, 0xff);														// ACTIVATE_CART
	for (let n = 0; ; n++) { if ((yield 0xd5fc) === 0x41 && (yield 0xd5fd) === 0x38) break; if (n > 20000) fatal("the reboot stub's 'A8' at $D5FC never came"); }		// (the Atari reboots: its stub waits for 'A8')
	for (const a of [0xbffc, 0xbffd]) yield a;
	const lo = yield 0xbffa, hi = yield 0xbffb;										// the OS's cold start: CARTCS
	if ((hi << 8 | lo) !== VP.VP_START) err(`CARTCS $${(hi << 8 | lo).toString(16)}, want $${VP.VP_START.toString(16)}`);
	vid = true; bc = 200 * 114; line = 200; col = 0; setKeys();
	yield* cpu(VP.VP_START);
	vid = false;
	// the menu is served again (the player's stub waited for $11 at $D500): its ROM at $A000
	for (let i = 0; i < 20; i++) yield IDLE;
	for (let o = 0; o < 24; o++) { want = rom[o]; yield 0xa000 + o; }
	for (let i = 0; i < 20; i++) yield IDLE;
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
	else data = garbage(k + 7, ph) & 0xff;
	v |= data << DATA_SHIFT;
	if (!(ph >= RAS_GATE && ph < RAS_GATE + RAS_LOW)) v |= 1 << PIN_S;		// RASTIME: low for ~100 ns from just after PHI2 falls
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
		} else if (!c.loose && !(c.cart && !vid) && d.oe !== 0) { bus.contention++; fail(`cycle ${k} ${c.rw ? 'read' : 'write'} $${c.addr.toString(16)} (${c.region}): the cart drives the bus (oe ${d.oe.toString(2)}), stage ${stage}`); }
		next = stage < 2 ? { k, stage: stage + 1 } : { k: k + 1, stage: 0 };
	}
};

// ---- controls: the firmware's RAM broken on purpose, once the player runs ----
let ctlDone = false;
const control = () => {
	if (CTL === 'pal262' && running) mcu.sram[S.vid_mstd] = 1;		// core 0 is told NTSC once the field runs: it builds 262-line fields
	if (ctlDone || !running) return;
	ctlDone = true;
	const win = (w) => S.cart_ram + w * 8192;
	for (let w = 0; w < 4; w++) {
		if (CTL === 'jvb') mcu.sram[win(w) + VP.VP_JVB - 0xa000] ^= 0x10;
		if (CTL === 'dlist') mcu.sram[win(w) + VP.VP_DLIST_PAL - 0xa000] = 0x60;
		if (CTL === 'badpic') mcu.sram[win(w) + 5] ^= 1;
	}
};

// ---- run ----
let c1waits = 0;
const step1 = () => {
	if (mcu.core1InReset || c1.core.waiting) { c1waits++; c1.t = Math.max(c1.t, sim.clock.nanos); return; }
	applyInputs(busInputs(c1.t));
	c1.cur = true; mcu.isCore0Running = false;
	const n = c1.core.executeInstruction();
	mcu.isCore0Running = true; c1.cur = false;
	c1.t += n * 1e9 / mcu.clkSys;
};
const maxNanos = +opt('maxms', 3000) * 1e6;
let doneAt = 0, stopFrame = -1, quitFrame = -1, lastFrame = -1, error = null;
try {
	while (sim.clock.nanos < maxNanos && !(done && sim.clock.nanos > doneAt + 4 * T)) {
		if (done && !doneAt) doneAt = sim.clock.nanos;
		const t = sim.clock.nanos;
		while (c1.t < t) { runChecks(c1.t); step1(); }
		runChecks(t);
		applyInputs(busInputs(t));
		if (vid && frames !== lastFrame) {
			lastFrame = frames;
			if (stopFrame < 0 && mcu.sram[S.vid_stop_req]) { stopFrame = frames; if (frames < KEY_AT) err('stopped before the key'); }
			if (frames > KEY_AT + KEY_FRAMES + 200) { err("didn't go back to the menu"); break; }
		}
		if (CTL) control();
		if (mcu.core.waiting) sim.clock.tick(Math.max(1, Math.min(sim.clock.nanosToNextAlarm, 10)));
		else sim.clock.tick(mcu.core.executeInstruction() * 1e9 / mcu.clkSys);
	}
} catch (e) { error = e.message; }

// ---- the report ----
const underruns = u32(S.vid_underruns), seq = u32(S.vid_seq);
const notes = [];
if (error) notes.push(`stopped: ${error}`);
else if (!done) notes.push('the run ended before the player went back to the menu');
if (underruns) notes.push(`${underruns} underruns`);
if (accepted !== 1) notes.push(`the field started ${accepted} times, want 1`);
if (stopFrame < KEY_AT) notes.push(`no stop after the key (stop request frame ${stopFrame})`);
if (seq < KEY_AT - 3) notes.push(`only ${seq} fields played`);
// a check that never ran passes silently (ANTIC off, no PRIOR or sound writes): each must have seen the fields played, less the first and the fade
if (jvbs < seq - 3) notes.push(`the display list walked ${jvbs} times in ${seq} fields`);
if (priorW < (seq - 3) * LN) notes.push(`only ${priorW} PRIOR writes in ${seq} fields`);
if (snds < (seq - 4) * LN) notes.push(`only ${snds} sound lines checked in ${seq} fields`);
if (!fadeDone) notes.push("the fade didn't end at 0");
// what the firmware measured: the stamps' mean field period against this machine's, and the last step against the file's rate x the machine's line time
const sN = stamps.length - 1, measured = sN > 1 ? ((stamps[sN] - stamps[1]) >>> 0) / (sN - 1) : 0, period = T * 114 * LN / 1000;
const lastStep = (fx.filter((f) => f.snd).pop() ?? {}).step ?? 0, ratio = RATE * period * 65536 / (LN * 1e9);
if (!(Math.abs(measured / period - 1) < 1e-4)) notes.push(`the stamps' field period ${measured.toFixed(2)} us, the machine's ${period.toFixed(2)}`);
if (CTL !== 'norate' && CTL !== 'nominal' && fx.length > 24 && !(Math.abs(lastStep - ratio) < 1)) notes.push(`the step ${lastStep}, the machine's ratio ${ratio.toFixed(2)}`);
if (bus.bad || bus.contention) notes.push(`bus: ${bus.bad} bad cart reads, ${bus.contention} contention`);
const ok = !error && done && errors === 0 && !notes.length && failures.length === 0;
console.log(`${clipPath.split(/[\\/]/).pop()} (${fpal ? 'PAL' : 'NTSC'} file) on a ${mpal ? 'PAL' : 'NTSC'} machine${CTL ? ` [control ${CTL}]` : ''}: ${done ? 'back to the menu' : 'NOT back'}, ${seq} fields played (${frames} frames), ${snds} sound lines checked, the measured field ${measured.toFixed(2)} us (the machine's ${period.toFixed(2)}; a stamp at most ${stampWorst.toFixed(2)} us from its write), the step ${lastStep}/65536 at the end (the machine's ratio ${ratio.toFixed(2)}), VID_START ${starts} time${starts === 1 ? '' : 's'} (${accepted} accepted), underruns ${underruns}, PRIOR writes ${priorW}, late WSYNC ${lateWsync}, errors ${errors}; ${bus.reads} cart reads checked on the bus, wrong ${bus.bad}, contention ${bus.contention}`);
console.log(`  ${(sim.clock.nanos / 1e6).toFixed(1)} ms of the Pico's time simulated in ${((performance.now() - WALL0) / 1000).toFixed(1)} s`);
for (const n of notes) console.log('  ' + n);
for (const f of failures) console.log('    ' + f);
console.log(ok ? 'PASS' : 'FAIL');
process.exit(ok === !opts.includes('expect-fail') ? 0 : 1);
