/*
 * Atari cartridge bus simulation for the A8PicoCart firmware.
 *
 * Runs a real firmware UF2 in rp2040js (Wokwi's RP2040 emulator) and drives
 * the cartridge port pins the way an Atari does, in nanoseconds:
 *
 *   - XL/XE: pin S is PHI2 (high for the second half of each bus cycle).
 *   - 400/800: pin S is RASTIME = NAND(PHI1, PHI2 delayed ~100ns): low for
 *     ~100ns starting just after PHI2 falls, high the rest of the cycle.
 *
 * Address, S4/S5, CCTL and R/W hold for 20ns after PHI2 falls, then are
 * GARBAGE (pseudo-random) until the address settles 140ns into PHI1 (6502A
 * worst case), so firmware that samples the bus too early fails loudly.
 * Write data is valid from PHI2 + 100ns until 20ns after PHI2 falls.
 *
 * It checks that the cart drives the right byte on cartridge ($A000) and
 * CCTL ($D5xx) reads from 70ns before PHI2 falls (6502 setup + the 800's
 * 74LS243 buffer) until 5ns after, that it never drives the bus during
 * other cycles, that CCTL writes are captured, and that the menu's command
 * handshake ($D5DF write, then polling $D500 for $11) works.
 *
 * The bus script starts once the cart serves the menu: with a map file, when
 * the menu loop has started (cart_d5xx[0] = $11); without one (upstream),
 * when RD5 goes high. RD5 must then have stayed high since it first rose:
 * the firmware raises it first thing in main(), long before the menu, and a
 * drop in between would make an 800 skip the cartridge. readyby=ms fails a
 * menu served later than that, rd5by=ms an RD5 raised later than that, and
 * readyonly stops once the menu is served (for runs with no Atari clock).
 *
 * After the RUN pin (reset=run, the default: the cart's reset button) on a
 * 400/800 bus the firmware first serves the reset sled (reset_sled.h), and
 * the menu once the 6502 writes $D5DF. So those runs start with the sled:
 * RD5 must stay low until the sled is served (not before 1ms), the sled's
 * bytes are read at $A000-$BFFF and $D5xx, other CCTL writes change nothing
 * (the menu's commands at $D5DF among them),
 * then $D5DB is written and the menu must be served within 20 bus cycles (the
 * OS's cold start reads $BFFC 26 cycles on). "sled" makes that part long, and
 * forces it: after a power-on (reset=por) it must then fail, as the firmware
 * serves the menu at once.
 *
 * The bus timing scan's sample point is kept in the Pico's RAM through a
 * reset that isn't a power-on (bus_timing.h, bus_keep_t), so the sled and
 * the menu's start are served at it, not at the starting point:
 *   keep=DELAY:LOW:PERIOD  puts such a record in RAM before the firmware
 *     starts, as an earlier scan on a machine with that pin S measurement
 *     would have left it (rp2040js starts with RAM zeroed);
 *   startdelay=N  the sample delay must be N when the sled is first served
 *     and when the menu is;
 *   scan  also checks the record the scan leaves;
 *   scan2  the scan twice, as after RESET in the menu: the second must
 *     start where the first did and choose the same delay;
 *   scanabort  the menu's echo loop stops part way (RESET during the scan):
 *     the sample point must stay as it was, and no record be left. Plain,
 *     the 6502 is in RAM afterwards. scanabort=os: it reads the cartridge as
 *     the OS's warm start does ($BFFC, $BFFD, ...) from the next bus cycle
 *     on, and then the menu's ROM and the window: every read but the very
 *     first must be right (the scan goes back to the old sample point at
 *     the first one), with no gap up to the menu's next command, which must
 *     be answered. scanabort=late: the same, leaving at a delay past the
 *     late edge; scanabort=early: leaving in the scan's warm-up.
 *   glitch=NS:PCT  a marginal sample point, as a real 800's starting point
 *     was before its first scan: in PCT% of the bus cycles the address and
 *     selects settle only NS into the cycle (tads= for the rest), so a
 *     sample point before that misreads them. Only RAM cycles and
 *     ScanLoop's own, not the cycles this script checks or its commands:
 *     the 6502 here doesn't run code, and can't send a command again.
 *     (tads= alone has such a band too, around 236 to 250 ns, but a few
 *     ns wide and elsewhere with every build: it depends on how the
 *     cart's polling of the pins happens to fall. One build's marginal
 *     tads is the next one's clean one.)
 *   marginal  (with scan and glitch=) the starting sample point misreads
 *     addresses: the cart drives some RAM cycles and misses some polls,
 *     which are counted but forgiven up to the scan's end. The scan must
 *     run to its end all the same (those misreads look like the 6502
 *     leaving for RESET), choose another point and leave its record, and
 *     from then on nothing may go wrong. With scanabort they are forgiven
 *     all through (the starting point stays): a scan really left must
 *     still be seen as left.
 *
 * Usage: node bus_sim.mjs <firmware.uf2> <xl|ras> [expect-pass|expect-fail] [map file]
 * The bootrom comes from rp2040js's demo/bootrom.ts (see README.md).
 */
import { readFileSync } from 'fs';
import { Simulator, ConsoleLogger, LogLevel } from 'rp2040js';

const [, , uf2Path, mode = 'ras', expectation = 'expect-pass', mapPath, ...opts] = process.argv;
const optNum = (name, def) => {
	const o = opts.find((x) => x.startsWith(name + '='));
	return o ? Number(o.split('=')[1]) : def;
};

// ---- timing (ns) ----
const T = optNum('period', 1e9 / 1789773);	// NTSC bus cycle, 558.7ns (PAL 564)
const HALF = T / 2;
const T_AH = 20;		// address hold after PHI2 falls
const T_ADS = optNum('tads', 140);
const GLITCH = (opts.find((x) => x.startsWith('glitch=')) || 'glitch=0:0').slice(7).split(':').map(Number);	// [ns, percent]
const glitched = (k, c) => GLITCH[1] > 0 && (c.region === 'ram' || c.glitchy) && (Math.imul(k, 2246822519) >>> 16) % 100 < GLITCH[1];
const CCTL_LATE = optNum('cctl', 0);	// extra ns before CCTL is valid	// address (and decoded S4/S5/CCTL) valid after PHI2 falls
const T_MDS = 100;		// CPU write data valid after PHI2 rises
const T_HW = 20;		// CPU write data hold after PHI2 falls
const RAS_GATE = 10;	// RASTIME falls this long after PHI2 falls
const RAS_LOW = optNum('td', 100);	// LC delay line: RASTIME low time
const CHECK_EARLY = optNum('setup', 70);	// data must be on the bus this long before PHI2 falls
const CHECK_LATE = 5;	// ... and still there this long after

// ---- pins (A8PicoCart PCB) ----
const ADDR_MASK = 0x1fff, DATA_SHIFT = 13, CCTL = 21, PIN_S = 22, RW = 23, S4 = 24, S5 = 25, RD4 = 26, RD5 = 27;

// ---- load firmware ----
const sim = new Simulator();
const mcu = sim.rp2040;
mcu.logger = new ConsoleLogger(LogLevel.Error);
const bootromSrc = readFileSync(new URL('./bootrom.ts', import.meta.url), 'utf8');
mcu.loadBootrom(new Uint32Array([...bootromSrc.matchAll(/0x[0-9a-f]{8}/g)].map((m) => Number(m[0]))));
const uf2 = readFileSync(uf2Path);
for (let off = 0; off + 512 <= uf2.length; off += 512) {
	const target = uf2.readUInt32LE(off + 12), size = uf2.readUInt32LE(off + 16);
	mcu.flash.set(uf2.subarray(off + 32, off + 32 + size), target - 0x10000000);
}
mcu.core.PC = 0x10000000;
// reset=por|run|wd: what CHIP_RESET says about the last reset (the firmware
// waits for the Atari to settle, and starts what Remember has, only after a
// power-on). rp2040js doesn't model the register: it reads as all ones, i.e.
// HAD_RUN, unless set here. wd: a watchdog reboot some time after a power-on
// (CHIP_RESET still says power-on; the watchdog's reason register is set).
const resetOpt = (opts.find((x) => x.startsWith('reset=')) || 'reset=run').slice(6);
mcu.peripherals[0x40064].readUint32 = (offset) => (offset === 8 ? (resetOpt === 'run' ? 0x10000 : 0x100) : 0);
if (resetOpt === 'wd') mcu.peripherals[0x40058].reason = 1;
// keep=DELAY:LOW:PERIOD: a kept scan result in RAM (bus_timing.h, bus_keep_t)
const KEEP_MAGIC = 0x54533841;
const keepCheck = (low, period, delay) => {
	let c = 0x811c9dc5;
	for (const w of [KEEP_MAGIC, low, period, delay]) c = Math.imul(c ^ w, 0x01000193) >>> 0;
	return ~c >>> 0;
};
const keepOpt = opts.find((x) => x.startsWith('keep='));
const pokeKeep = () => {
	if (!keepOpt) return;
	const [delay, low, period] = keepOpt.slice(5).split(':').map(Number);
	const m = readFileSync(mapPath, 'utf8').match(/^\s+0x([0-9a-f]+)\s+bus_kept\s*$/m);
	if (!m) throw new Error(`symbol bus_kept not in ${mapPath}`);
	const at = parseInt(m[1], 16) - 0x20000000;
	[KEEP_MAGIC, low, period, delay, keepCheck(low, period, delay)].forEach((w, i) => mcu.sramView.setUint32(at + 4 * i, w, true));
};
pokeKeep();
const START_DELAY = optNum('startdelay', null);
const scanAbortOpt = opts.find((x) => x === 'scanabort' || x.startsWith('scanabort='));
const marginal = opts.includes('marginal');
const scanTwice = opts.includes('scan2'), scanAbort = !!scanAbortOpt, scanAbortHow = scanAbort ? scanAbortOpt.slice(10) : '';
// fs=<image>: a flash file system (tests/mkflashfs.c) at HW_FLASH_STORAGE_BASE
const fsOpt = opts.find((x) => x.startsWith('fs='));
if (fsOpt) mcu.flash.set(readFileSync(fsOpt.slice(3)), 1024 * 1024);

// optional: firmware globals from the map file, for the report
const symbols = {};
if (mapPath) {
	const map = readFileSync(mapPath, 'utf8');
	for (const name of ['ras_mode', 'ras_sample_delay', 'measured_s_low', 'measured_s_period', 'cart_ram', 'boot_rom']) {
		const m = map.match(new RegExp(`^\\s+0x([0-9a-f]+)\\s+${name}\\s*$`, 'm'));
		if (m) symbols[name] = parseInt(m[1], 16);
	}
}
const readRam32 = (addr) => mcu.sramView.getUint32(addr - 0x20000000, true);
const symbolAt = (name) => {
	const m = readFileSync(mapPath, 'utf8').match(new RegExp(`^\\s+0x([0-9a-f]+)\\s+${name}(\\s*=.*)?\\s*$`, 'm'));
	if (!m) throw new Error(`symbol ${name} not in ${mapPath}`);
	return parseInt(m[1], 16);
};

// ---- the menu ROM, for expected cartridge read data ----
// rom=<rom.h>: the firmware's own menu ROM, when it isn't this tree's (upstream)
const romOpt = opts.find((x) => x.startsWith('rom='));
const romH = readFileSync(romOpt ? romOpt.slice(4) : new URL('../../source/Pico VSCode Project/a8_pico_cart/rom.h', import.meta.url), 'utf8');
const rom = [...romH.split('{')[1].split('}')[0].matchAll(/0x([0-9a-f]{2})/g)].map((m) => parseInt(m[1], 16));

// ---- bus script ----
let seed = 12345;
const rnd = () => ((seed = (seed * 1103515245 + 12345) >>> 0) >>> 8) & 0xffff;
const idle = (i) => ({ addr: 0x0600 + (i & 0xff), region: 'ram', rw: 1 });
let script = [];
const add = (c) => script.push(c);

// ---- the reset sled, as the firmware builds it from the menu ROM
// (reset_sled.c): NOPs, JMP $BFC0 at each page's end, the ROM's sled code at
// $BFC0, JMP $BFC0 at $BFF7, the ROM's cartridge vectors ----
const SLED = (() => {
	const len = rom[0x1fbf];
	if (rom[0x1fbd] !== 0x53 || rom[0x1fbe] !== 2 || len < 6 || 0x1fc0 + len > 0x1ff7) return null;
	const s = new Array(8192).fill(0xea);
	const jmp = (at) => { s[at] = 0x4c; s[at + 1] = 0xc0; s[at + 2] = 0xbf; };
	for (let p = 0; p + 256 < 8192; p += 256) jmp(p + 253);
	for (let i = 0; i < len; i++) s[0x1fc0 + i] = rom[0x1fc0 + i];
	jmp(0x1ff7);
	for (let i = 0x1ffa; i < 0x2000; i++) s[i] = rom[i];
	s[0x1ffa] = s[0x1ffe] = 0xc0; s[0x1ffb] = s[0x1fff] = 0xbf;	// start and init: the code
	return s;
})();
const sledForced = opts.includes('sled');
const hasSled = SLED !== null && mode === 'ras' && !!mapPath && (sledForced ||
	(resetOpt === 'run' && /\semulate_reset_sled_ras\s*$/m.test(readFileSync(mapPath, 'utf8'))));
const sledScript = [];
if (hasSled) {
	const sadd = (c) => sledScript.push(c);
	const s5 = (off) => sadd({ addr: 0xa000 | off, region: 's5', rw: 1, expect: SLED[off], what: `sled read $${(0xa000 | off).toString(16)}` });
	const win = (a) => sadd({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect: SLED[a], what: `sled read $d5${a.toString(16).padStart(2, '0')}` });
	// the first read comes as soon as RD5 is high; then where the 6502 comes
	// in: the SIO trap's hooks, the cartridge's init and start addresses
	s5(0x0123);
	win(0x00); win(0xc0);
	s5((rom[0x1ffe] | rom[0x1fff] << 8) & 0x1fff); s5((rom[0x1ffa] | rom[0x1ffb] << 8) & 0x1fff);
	// a page's end and its JMP, the sled's code, the last JMP and the vectors
	for (let off = 0x00f8; off < 0x0104; off++) s5(off);
	for (let off = 0x1fb8; off < 0x2000; off++) s5(off);
	for (let a = 0xf8; a < 0x100; a++) win(a);
	for (let i = 0; i < (sledForced ? 600 : 60); i++) {
		const r = rnd() % 10, o = rnd() & 0x1fff;
		if (r < 4) s5(o);
		else if (r < 5) s5((o & 0x1f00) | (0xfd + (rnd() % 3)));	// the JMPs
		else if (r < 7) win(o & 0xff);
		else if (r < 8) {	// a write that isn't the sled's ($D5DB): nothing changes,
			// also at $D5DF, the menu's commands (every fourth one here)
			let a = rnd() & 0xff;
			if (a === 0xdb || (rnd() & 3) === 0) a = 0xdf;
			sadd({ addr: 0xd500 | a, region: 'cctl', rw: 0, data: rnd() & 0xff });
			win(a);
		}
		else sadd({ addr: 0x0100 + (o & 0xff), region: 'ram', rw: r === 8 ? 0 : 1, data: rnd() & 0xff });
	}
	// the sled's code, from the stack page: STA $D5DB, then JMP COLDSV
	for (let i = 0; i < 3; i++) sadd({ addr: 0x0100 + i, region: 'ram', rw: 1 });
	sadd({ addr: 0xd5db, region: 'cctl', rw: 0, data: 0x8d });
}
const SLED_TO_MENU = 20;	// bus cycles from that write to the menu being served, at most
// the firmware writes its bus measurement into the menu's blank credits space
// ($A802-$A817, before "Electrotrains 2023"), so those bytes differ from rom.h
const BANNER_GAP = (() => {
	const credit = [...'Electrotrains 2023'].map((c) => { const a = c.charCodeAt(0); return a >= 0x20 && a < 0x60 ? a - 0x20 : a; });
	for (let i = 22; i + credit.length <= rom.length; i++)
		if (credit.every((b, j) => rom[i + j] === b)) return [i - 22, i];
	return [0x2000, 0x2000];
})();
const cartRead = (off) => {
	if (off >= BANNER_GAP[0] && off < BANNER_GAP[1]) off = BANNER_GAP[1];
	add({ addr: 0xa000 | off, region: 's5', rw: 1, expect: rom[off], what: `read $${(0xa000 | off).toString(16)}` });
};

/*
 * engine=NAME[:arg] — white-box test of one cartridge emulation loop: once the
 * menu is up, fill cart_ram with PAT(i), jump the CPU into NAME (the *_ras
 * variant on a 400/800 bus) and check its reads against a model of the cart.
 */
const engineOpt = opts.find((x) => x.startsWith('engine='));
const PAT = (i) => (i * 37 + (i >> 8) * 11 + 5) & 0xff;
const WIN = (a) => (a * 13 + 0x5a) & 0xff;	// emulate_atr400: atr_win
const BUF = (i) => (i * 29 + 0x33) & 0xff;	// emulate_atr400: atr_buf
let engine = null;
if (engineOpt) {
	const [name, arg] = engineOpt.split('=')[1].split(':');
	engine = { name, arg: Number(arg || 0) };
	const ram = (what, addr) => add({ addr, region: 'ram', rw: what === 'w' ? 0 : 1, data: rnd() & 0xff });
	const s4 = (off, expect) => add(expect === null ? { addr: 0x8000 | off, region: 's4', rw: 1 } : { addr: 0x8000 | off, region: 's4', rw: 1, expect, what: `S4 read $${(0x8000 | off).toString(16)}` });
	const s5 = (off, expect) => add(expect === null ? { addr: 0xa000 | off, region: 's5', rw: 1 } : { addr: 0xa000 | off, region: 's5', rw: 1, expect, what: `S5 read $${(0xa000 | off).toString(16)}` });
	const cctlW = (a, data) => add({ addr: 0xd500 | a, region: 'cctl', rw: 0, data });
	const cctlR = (a, expect) => add(expect === undefined ? { addr: 0xd500 | a, region: 'cctl', rw: 1 } : { addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what: `CCTL read $d5${a.toString(16).padStart(2, '0')}` });
	for (let i = 0; i < 8; i++) ram('r', 0x0600 + i);	// let the loop start
	if (name === 'emulate_standard_8k') {
		for (let i = 0; i < 200; i++) { const o = rnd() & 0x1fff; s5(o, PAT(o)); if (i % 3 === 0) ram('w', 0x0700 + i); }
	} else if (name === 'emulate_XEGS_32k') {
		let bank = 0;
		for (let i = 0; i < 300; i++) {
			const r = rnd() % 10, o = rnd() & 0x1fff;
			if (r < 4) s4(o, PAT(bank * 8192 + o));
			else if (r < 7) s5(o, PAT(0x6000 + o));
			else if (r < 8) { const d = rnd() & 0x7f; cctlW(rnd() & 0xff, d); bank = d & 3; }
			else ram(r === 8 ? 'w' : 'r', 0x0600 + (o & 0xff));
		}
	} else if (name === 'emulate_atarimax_128k') {
		let bank = 0, on = true;
		for (let i = 0; i < 300; i++) {
			const r = rnd() % 10, o = rnd() & 0x1fff;
			if (r < 6) s5(o, on ? PAT(bank * 8192 + o) : null);
			else if (r < 8) {
				const a = rnd() & (r === 6 ? 0x1f : 0xff);	// mostly bank registers
				if (rnd() & 1) cctlW(a, rnd() & 0xff); else cctlR(a);
				if ((a & 0xe0) === 0) { bank = a & 0xf; on = !(a & 0x10); }
			} else ram(r === 8 ? 'w' : 'r', 0x0600 + (o & 0xff));
		}
	} else if (name === 'emulate_megacart') {
		const mask = { 16: 0, 32: 1, 64: 3, 128: 7 }[engine.arg];
		let bank = 0, on = true;
		for (let i = 0; i < 300; i++) {
			const r = rnd() % 10, o = rnd() & 0x1fff;
			if (r < 4) s4(o, on ? PAT(16384 * bank + o) : null);
			else if (r < 7) s5(o, on ? PAT(16384 * bank + 0x2000 + o) : null);
			else if (r < 8) { const d = (rnd() & 0x07) | (rnd() % 6 === 0 ? 0x80 : 0); cctlW(rnd() & 0xff, d); bank = d & mask; on = !(d & 0x80); }
			else ram(r === 8 ? 'w' : 'r', 0x0600 + (o & 0xff));
		}
	} else if (name === 'feed_XEX_loader') {
		let bank = 0;
		for (let i = 0; i < 300; i++) {
			const r = rnd() % 10, a = rnd() & 0xff;
			if (r < 5) cctlR(a, PAT(256 * (bank & 0x1ff) + a));
			else if (r < 6) { const d = rnd() & 0xff; cctlW(0, d); bank = (bank & 0xff00) | d; }
			else if (r < 7) { const d = rnd() & 0x01; cctlW(1, d); bank = (bank & 0x00ff) | (d << 8); }
			else ram(r === 7 ? 'w' : 'r', 0x0600 + a);
		}
	} else if (name === 'emulate_atr400') {
		// 400/800 ATR mode, core 1's loop (atari_cart.c, "400/800 ATR mode").
		// atr_win and atr_buf start as WIN() and BUF() (set when the loop
		// starts); this script plays core 0 too, through 'action' cycles that
		// poke the firmware's RAM, as core 0 would after an AW_GO.
		// The window: $00-$E7 code (core 0 rewrites its work area; the 6502
		// can't write it), $E8-$F7 plain registers (saved vectors, the DCB).
		const AW_REGS = 0xe8, AW_DATA = 0xf8, AW_GO = 0xf9, AW_SHOW = 0xfa, AW_REWIND = 0xfb;
		const reg = () => AW_REGS + rnd() % (AW_DATA - AW_REGS);
		const win = Array.from({ length: 256 }, (_, a) => WIN(a));
		win[AW_GO] = 0;
		const buf = Array.from({ length: 1024 }, (_, i) => BUF(i));
		let show = true, idx = 0, seq = 0;
		const act = (fn) => add({ addr: 0x0600, region: 'ram', rw: 1, action: fn });
		const sym = (n) => symbolAt(n) - 0x20000000;
		const rd5 = () => act(((want) => () => (mcu.gpio[RD5].outputValue === want ? null : `RD5 ${mcu.gpio[RD5].outputValue ? 'high' : 'low'}, want ${want ? 'high' : 'low'}`))(show));
		for (let i = 0; i < 600; i++) {
			const r = rnd() % 24, o = rnd() & 0x1fff;
			if (r < 5) s5(o, show ? rom[o] : null);	// hidden: RAM's, the cart must keep off
			else if (r < 8) { const a = rnd() % AW_REGS; cctlR(a, win[a]); }	// the trap's code
			else if (r < 9) { const a = reg(), d = rnd() & 0xff; cctlW(a, d); win[a] = d; }
			else if (r < 10) { const a = [reg(), AW_SHOW, AW_REWIND, 0xfc + (rnd() & 3)][rnd() & 3]; cctlR(a, win[a]); }
			else if (r < 11) cctlW(rnd() % AW_REGS, rnd() & 0xff);	// code: not writable
			else if (r < 12) cctlW(0xfc + (rnd() & 3), rnd() & 0xff);	// signature: not writable
			// AW_SHOW: 1 the boot ROM, 2 the 400/800's BASIC (none loaded here: the
			// boot ROM again), 0 neither
			else if (r < 13) { const d = rnd() & 0xff; cctlW(AW_SHOW, d); show = (d & 3) !== 0; ram('r', 0x0601); rd5(); }
			else if (r < 14) { cctlW(AW_REWIND, rnd() & 0xff); idx = 0; }
			else if (r < 17) { cctlR(AW_DATA, buf[idx & 1023]); idx++; }
			else if (r < 19) { const d = rnd() & 0xff; cctlW(AW_DATA, d); buf[idx & 1023] = d; idx++; }
			else if (r < 20) {
				// a command: busy until "core 0" answers, then the status and its buffer.
				// The byte written (CONSOL | $80: a new command, here with no key and
				// with SELECT held; 0: its data is in) is kept for core 0
				const arg = [0x87, 0x85, 0x00, rnd() & 0xff][rnd() & 3];
				cctlW(AW_GO, arg);
				idx = 0; seq++; win[AW_GO] = 0;
				for (let j = 0; j < 4; j++) cctlR(AW_GO, 0);
				const status = [0x01, 0x8b, 0x90][rnd() % 3], fill = rnd() & 0xff;
				act(((s, f, n, want) => () => {
					const got = mcu.sramView.getUint32(sym('atr_go_seq'), true);
					if (got !== n) return `atr_go_seq ${got}, want ${n}`;
					const a = mcu.sram[sym('atr_go_arg')];
					if (a !== want) return `atr_go_arg $${a.toString(16)}, want $${want.toString(16)}`;
					for (let k = 0; k < 1024; k++) mcu.sram[sym('atr_buf') + k] = (f + 3 * k) & 0xff;
					mcu.sram[sym('atr_win') + AW_GO] = s;
					return null;
				})(status, fill, seq, arg));
				for (let k = 0; k < 1024; k++) buf[k] = (fill + 3 * k) & 0xff;
				win[AW_GO] = status;
				cctlR(AW_GO, status);
				for (let j = 0; j < 6; j++) { cctlR(AW_DATA, buf[idx & 1023]); idx++; }
			}
			else ram(r < 22 ? 'r' : 'w', 0x0600 + (o & 0xff));
		}
		act(() => {	// the data port's writes reached atr_buf
			for (let k = 0; k < 1024; k++) {
				const v = mcu.sram[sym('atr_buf') + k];
				if (v !== buf[k]) return `atr_buf[${k}] $${v.toString(16)}, want $${buf[k].toString(16)}`;
			}
			return null;
		});
	} else throw new Error(`no model for ${name}`);
}

/*
 dirtest=N:NAME — with fs=, do what the menu does first: READ_CUR_DIR ($01),
 poll $D500 for $11, check status 0 and N entries, then GET_DIR_ENTRY 0 ($02)
 and check the first (sorted) name. Each command's polls are a separate group.
*/
const dirOpt = opts.find((x) => x.startsWith('dirtest='));
let pollGroup = 0;
const command = (cmd, polls = 40000) => {
	add({ addr: 0xd5df, region: 'cctl', rw: 0, data: cmd });
	pollGroup++;
	for (let i = 0; i < polls; i++) add({ addr: 0xd500, region: 'cctl', rw: 1, poll: 0x11, group: pollGroup });
};
if (dirOpt && !engine) {
	const [count, first] = dirOpt.slice(8).split(':');
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	command(0x01);	// CART_CMD_READ_CUR_DIR
	add({ addr: 0xd501, region: 'cctl', rw: 1, expect: 0, what: 'READ_CUR_DIR status' });
	add({ addr: 0xd502, region: 'cctl', rw: 1, expect: Number(count), what: 'READ_CUR_DIR entries' });
	add({ addr: 0xd500, region: 'cctl', rw: 0, data: 0 });
	command(0x02, 4000);	// CART_CMD_GET_DIR_ENTRY 0
	add({ addr: 0xd501, region: 'cctl', rw: 1, expect: 0, what: 'entry 0 is a file' });
	[...first].forEach((ch, i) => add({ addr: 0xd502 + i, region: 'cctl', rw: 1, expect: ch.charCodeAt(0), what: `entry 0 name[${i}]` }));
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}

/*
 drivetest — with fs= (run_tests.sh's image: LONG_NAME and SHORT.ATR are its
 entries 3 and 4), the menu's commands for names and drives against the real
 file system: GET_DIR_ENTRY's short name and margin ($D522), GET_LONG_NAME
 ($06), ADD_DRIVE ($07), REMOVE_DRIVE ($08), and MOUNT_ATR_400 ($24) with the
 drive list and without (num_drives and mountedATRs' paths, in the
 firmware's RAM). Then the BASIC switch (BASIC, $09: $D500 = 1 switches it
 over, 0 asks; kept through directory reads), and X=Boot (NO_CART, $FE):
 the cart answers 3 (ATR mode follows) with no drive mounted.
*/
const LONG_NAME = 'Long name test disk - a name over 31 characters - Disk 1.atr';
if (opts.includes('drivetest') && !engine) {
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	const cmdN = (cmd, n, polls = 4000) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, polls); };
	const entry = (n, name, margin, what) => {
		cmdN(0x02, n);
		rd(0x01, 0, `${what}: a file`);
		text(0x02, name + '\0', `${what}: name`);
		text(0x22, margin + '\0', `${what}: margin`);
	};
	const drive = (cmd, n, changed, count, what) => {
		cmdN(cmd, n);
		rd(0x01, changed, `${what}: list changed`);
		rd(0x02, count, `${what}: drives`);
	};
	const mounted = (paths) => add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
		const n = readRam32(symbolAt('num_drives'));
		if (n !== paths.length) return `num_drives ${n}, want ${paths.length}`;
		// (the map's line before the symbol has the array's size: four drives)
		const size = parseInt(readFileSync(mapPath, 'utf8').match(/0x[0-9a-f]+\s+0x([0-9a-f]+)\s+\S.*\r?\n\s+0x[0-9a-f]+\s+mountedATRs\s*$/m)[1], 16) / 4;
		const at = symbolAt('mountedATRs') - 0x20000000;
		for (let i = 0; i < paths.length; i++) {
			let p = '';
			for (let k = at + i * size; mcu.sram[k]; k++) p += String.fromCharCode(mcu.sram[k]);
			if (p !== paths[i]) return `D${i + 1}: is "${p}", want "${paths[i]}"`;
		}
		return null;
	} });
	const mount = (n, paths, what) => {
		cmdN(0x00, n, 4000);
		rd(0x01, 3, `${what}: OPEN_ITEM says a disk image`);
		command(0x24);
		rd(0x01, 0, `${what}: MOUNT_ATR_400 status`);
		mounted(paths);
	};
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	command(0x01);
	rd(0x01, 0, 'READ_CUR_DIR status');
	rd(0x02, 5, 'READ_CUR_DIR entries');
	// names: 31 characters with the extension; the whole name on request
	entry(3, 'Long name test disk - a~k 1.atr', '', 'entry 3');
	entry(4, 'SHORT.ATR', '', 'entry 4');
	cmdN(0x06, 3, 40000);
	rd(0x01, LONG_NAME.length, 'GET_LONG_NAME 3: length');
	text(0x02, LONG_NAME + '\0', 'GET_LONG_NAME 3: name');
	cmdN(0x06, 4);
	rd(0x01, 9, 'GET_LONG_NAME 4: length (nothing to scroll)');
	// the drive list: disk images only, no duplicates
	drive(0x07, 3, 1, 1, 'ADD_DRIVE 3');
	drive(0x07, 3, 0, 1, 'ADD_DRIVE 3 again');
	drive(0x07, 0, 0, 1, 'ADD_DRIVE 0 (a CAR)');
	drive(0x07, 200, 0, 1, 'ADD_DRIVE 200 (no such entry)');
	drive(0x07, 4, 1, 2, 'ADD_DRIVE 4');
	entry(3, 'Long name test disk - a~k 1.atr', 'D1:', 'entry 3 in the list');
	entry(4, 'SHORT.ATR', 'D2:', 'entry 4 in the list');
	entry(0, 'ALPHA.CAR', '', 'entry 0');
	// ... kept when the directory is read again
	command(0x01);
	rd(0x02, 5, 'READ_CUR_DIR entries');
	entry(4, 'SHORT.ATR', 'D2:', 'entry 4 after READ_CUR_DIR');
	// RETURN on any disk image mounts the list, D1: first
	mount(4, ['/LONGNA~1.ATR', '/SHORT.ATR'], 'two drives');
	drive(0x08, 0, 1, 1, 'REMOVE_DRIVE');
	entry(4, 'SHORT.ATR', '', 'entry 4 removed');
	mount(4, ['/LONGNA~1.ATR'], 'one drive, another highlighted');
	drive(0x08, 0, 1, 0, 'REMOVE_DRIVE');
	drive(0x08, 0, 0, 0, 'REMOVE_DRIVE, empty list');
	entry(3, 'Long name test disk - a~k 1.atr', '', 'entry 3 removed');
	// ... and with an empty list, that image as D1:
	mount(4, ['/SHORT.ATR'], 'empty list');
	// the BASIC switch: off at power-on, kept by the cart
	const basic = (n, on, what) => { cmdN(0x09, n); rd(0x01, on, what); };
	basic(0, 0, 'BASIC asked: off at power-on');
	basic(1, 1, 'BASIC switched over: on');
	basic(0, 1, 'BASIC asked: still on');
	command(0x01);
	rd(0x02, 5, 'READ_CUR_DIR entries');
	basic(0, 1, 'BASIC asked after READ_CUR_DIR: on');
	basic(1, 0, 'BASIC switched over: off');
	basic(2, 0, 'BASIC with another parameter: left as it is');
	basic(1, 1, 'BASIC switched over: on');
	// X=Boot: ATR mode with no drives
	command(0xfe, 40000);
	rd(0x01, 3, 'NO_CART: ATR mode follows');
	mounted([]);
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}

/*
 rtest=NAME � Remember (remember.h), with fs=: a record (or two) placed in
 its flash sectors at $0FE000 and $0FF000 before the firmware starts, then
 the menu's commands: REMEMBER ($0A: $D500 = 1 switches it over, 0 asks;
 $D501 bit 0 Remember, bit 1 BASIC, bit 2 auto-start pending with the item's
 name at $D502) and RESUME ($0B: starts it, answering as OPEN_ITEM, or 5 for
 X=Boot).
   cart, xex, disks, xboot (with reset=por): the record's item must be
     pending, once, and RESUME start it: the cartridge's or the XEX loader's
     bytes on the bus after ACTIVATE_CART, the drive list mounted, NO_CART
     answering 3. Nothing may be written (the state is the one in flash).
     cart has a newer record cut short in the other sector, xex an older
     valid one: the right one must win.
   missing (reset=por): the item's file and folder aren't there: an error,
     Remember stays on, the menu opens in the root.
   notpower (reset=wd): a watchdog reboot: nothing pending, RESUME refused,
     but Remember, BASIC and the drive list are back, and nothing is written.
   button (reset=run, fs=flashfs-r.img): the cart's button forgets. With
     Remember on in flash (BASIC, two drives, an item in a folder) nothing
     is written before the menu asks; REMEMBER then answers off, no BASIC,
     nothing pending, and both records are struck out, the older first (a
     page programmed over each one's first byte, no erase: neither sector
     then holds a record); RESUME is refused, the menu is in the root with
     no drives; R switches it on again (the one erase and write: a first
     record, in sector 0).
   off (reset=run and reset=por): Remember off in flash: the plain menu,
     and nothing written (after the button too: it's off already).
   folder (reset=wd, fs=flashfs-r.img): the menu opens in the item's folder,
     also when ROOT_DIR comes first (RESET after the reboot); RETURN on the
     same item writes nothing.
   write (reset=run, flash erased): nothing is written for the button with
     nothing in flash; each change with Remember on goes to the other sector
     with the next sequence number, an unchanged state and everything with
     Remember off to neither.
 rp2040js can't write flash, so the simulation stands in for the firmware's
 flash_remember_write(sector, record): it puts the record in the flash
 image, as erase and program would, and says it read back (the first time
 in "write": that it didn't, and the firmware must write it again); and for
 flash_remember_strike(sector, page): the page's zero bits are cleared in
 the image, as a program without an erase would.
*/
const rOpt = opts.find((x) => x.startsWith('rtest='));
const rWrites = [];	// [sector, the 1536 bytes]
const rStrikes = [];	// the sectors struck out, in order
let rCalls = 0, rFailFirst = false;
const R_BASE = 0xfe000, R_SECTOR = 4096, R_SIZE = 1300, R_PROGRAM = 1536;
const crc32 = (bytes) => {
	let c = 0xffffffff;
	for (const b of bytes) { c ^= b; for (let i = 0; i < 8; i++) c = (c >>> 1) ^ (c & 1 ? 0xedb88320 : 0); }
	return ~c >>> 0;
};
// the record, as remember.h has it
const rRecord = ({ on = true, basic = false, kind = 0, item = '', drives = [] }, seq) => {
	const r = new Uint8Array(R_PROGRAM).fill(0xff);
	r.fill(0, 0, R_SIZE);
	const v = new DataView(r.buffer);
	r.set([...'A8RM'].map((c) => c.charCodeAt(0)), 0);
	v.setUint16(4, 1, true); v.setUint16(6, R_SIZE, true); v.setUint32(8, seq, true);
	r[12] = (on ? 1 : 0) | (basic ? 2 : 0); r[13] = kind; r[14] = drives.length;
	r.set([...item].map((c) => c.charCodeAt(0)), 16);
	drives.forEach((d, i) => r.set([...d].map((c) => c.charCodeAt(0)), 272 + 256 * i));
	v.setUint32(1296, crc32(r.subarray(0, 1296)), true);
	return r;
};
const rParse = (r) => {
	const v = new DataView(r.buffer, r.byteOffset), str = (at) => { let t = ''; for (let k = at; r[k]; k++) t += String.fromCharCode(r[k]); return t; };
	if (String.fromCharCode(...r.subarray(0, 4)) !== 'A8RM' || v.getUint32(1296, true) !== crc32(r.subarray(0, 1296))) return null;
	return { seq: v.getUint32(8, true), on: !!(r[12] & 1), basic: !!(r[12] & 2), kind: r[13], item: str(16), drives: Array.from({ length: r[14] }, (_, i) => str(272 + 256 * i)) };
};
const K_NOTHING = 0, K_NO_CART = 1, K_CART = 2, K_XEX = 3, K_DISKS = 4;
if (rOpt && !engine) {
	const name = rOpt.slice(6);
	const place = (n, state, seq, cut = R_PROGRAM) => mcu.flash.set(rRecord(state, seq).subarray(0, cut), R_BASE + n * R_SECTOR);
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	const cmdN = (cmd, n, polls = 4000) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, polls); };
	const act = (fn) => add({ addr: 0x0600, region: 'ram', rw: 1, action: fn });
	const sramAt = (sym) => symbolAt(sym) - 0x20000000;
	// REMEMBER: bits, and the name if pending
	const remember = (n, bits, title, what) => {
		cmdN(0x0a, n, 40000);
		rd(0x01, bits, `${what}: $D501`);
		if (title !== undefined) text(0x02, title + '\0', `${what}: name`);
	};
	const resume = (answer, what, message) => {
		command(0x0b, 40000);
		rd(0x01, answer, `${what}: RESUME answers`);
		if (message) text(0x02, message + '\0', `${what}: message`);
	};
	const entry = (n, shown, margin, what) => {
		cmdN(0x02, n);
		text(0x02, shown + '\0', `${what}: name`);
		text(0x22, margin + '\0', `${what}: margin`);
	};
	const readDir = (count, what) => { command(0x01); rd(0x01, 0, `${what}: READ_CUR_DIR status`); rd(0x02, count, `${what}: entries`); };
	const mounted = (paths) => act(() => {
		const n = readRam32(symbolAt('num_drives'));
		if (n !== paths.length) return `num_drives ${n}, want ${paths.length}`;
		const size = parseInt(readFileSync(mapPath, 'utf8').match(/0x[0-9a-f]+\s+0x([0-9a-f]+)\s+\S.*\r?\n\s+0x[0-9a-f]+\s+mountedATRs\s*$/m)[1], 16) / 4;
		for (let i = 0; i < paths.length; i++) {
			let p = '';
			for (let k = sramAt('mountedATRs') + i * size; mcu.sram[k]; k++) p += String.fromCharCode(mcu.sram[k]);
			if (p !== paths[i]) return `D${i + 1}: is "${p}", want "${paths[i]}"`;
		}
		return null;
	});
	// the writes so far: their number, and the last one's sector and state
	const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
	const writes = (count, sector, state, what) => act(() => {
		if (rWrites.length !== count) return `${what}: ${rWrites.length} flash writes, want ${count}`;
		if (sector === undefined) return null;
		const [n, bytes] = rWrites[count - 1], got = rParse(bytes);
		if (n !== sector) return `${what}: sector ${n} written, want ${sector}`;
		const want = { seq: count, on: true, basic: false, kind: K_NOTHING, item: '', drives: [], ...state };
		if (!got || !same(got, want)) return `${what}: wrote ${JSON.stringify(got)}, want ${JSON.stringify(want)}`;
		for (let k = R_SIZE; k < R_PROGRAM; k++) if (bytes[k] !== 0xff) return `${what}: byte ${k} after the record isn't $FF`;
		// ... and that is what the firmware now finds in flash
		const f = rParse(mcu.flash.subarray(R_BASE + n * R_SECTOR, R_BASE + n * R_SECTOR + R_PROGRAM));
		return f && same(f, want) ? null : `${what}: the flash sector doesn't hold it`;
	});
	const noWrites = (what) => writes(0, undefined, undefined, what);
	// the records struck out so far: these sectors, in this order, and none
	// of them holds a record any more
	const strikes = (sectors, what) => act(() => {
		if (rStrikes.join(' ') !== sectors.join(' ')) return `${what}: sectors struck out: ${rStrikes.join(' ') || 'none'}, want ${sectors.join(' ') || 'none'}`;
		for (const n of sectors)
			if (rParse(mcu.flash.subarray(R_BASE + n * R_SECTOR, R_BASE + n * R_SECTOR + R_PROGRAM))) return `${what}: sector ${n} still holds a record`;
		return null;
	});
	const activate = () => { add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0xff }); for (let i = 0; i < 64; i++) add(idle(i)); };
	const LONG_SHORT = 'Long name test disk - a~k 1.atr', LONG_PATH = '/LONGNA~1.ATR';
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	if (name === 'cart') {
		place(0, { kind: K_CART, item: '/ALPHA.CAR' }, 5);
		place(1, { kind: K_XEX, item: '/GAMMA.XEX' }, 6, 512);	// newer, cut short
		remember(0, 5, 'ALPHA.CAR', 'asked after a power-on');
		remember(0, 1, '', 'asked again: no longer pending');
		resume(1, 'a cartridge');
		noWrites('a cartridge started again');
		// ... and it really is the cartridge: its bytes at $A000 (run_tests.sh's ALPHA.CAR)
		activate();
		for (let i = 0; i < 48; i++) { const o = rnd() & 0x1fff; add({ addr: 0xa000 | o, region: 's5', rw: 1, expect: 'A8PC\n'.charCodeAt(o % 5), what: `cartridge read $${(0xa000 | o).toString(16)}` }); }
	} else if (name === 'xex') {
		place(0, { kind: K_CART, item: '/ALPHA.CAR' }, 8);	// older
		place(1, { basic: true, kind: K_XEX, item: '/GAMMA.XEX' }, 9);
		remember(0, 7, 'GAMMA.XEX', 'asked after a power-on');
		cmdN(0x09, 0); rd(0x01, 1, 'the BASIC switch is on again');
		resume(2, 'an XEX');
		noWrites('an XEX started again');
		// ... and the loader gets the file: its length, then its bytes (bank 0)
		activate();
		[300 & 0xff, 300 >> 8, 0, 0, ...[...'XEX\nXEX\n'].map((c) => c.charCodeAt(0))].forEach((b, i) => rd(i, b, `XEX loader byte ${i}`));
	} else if (name === 'disks') {
		place(0, { kind: K_DISKS, item: '/SHORT.ATR', drives: [LONG_PATH, '/SHORT.ATR'] }, 3);
		remember(0, 5, LONG_SHORT, 'asked after a power-on');	// D1:'s name, as the list shows it
		resume(3, 'the drive list');
		command(0x24, 40000);
		rd(0x01, 0, 'MOUNT_ATR_400 status');
		mounted([LONG_PATH, '/SHORT.ATR']);
		noWrites('the drive list started again');
		readDir(5, 'after the mount');
		entry(3, LONG_SHORT, 'D1:', 'entry 3');
		entry(4, 'SHORT.ATR', 'D2:', 'entry 4');
	} else if (name === 'xboot') {
		place(1, { basic: true, kind: K_NO_CART }, 2);
		remember(0, 7, 'no cartridge (X=Boot)', 'asked after a power-on');
		resume(5, 'X=Boot');
		command(0xfe, 40000);
		rd(0x01, 3, 'NO_CART: ATR mode follows');
		mounted([]);
		noWrites('X=Boot started again');
	} else if (name === 'missing') {
		place(0, { kind: K_CART, item: '/GAMES/NOPE.CAR' }, 1);
		remember(0, 5, 'NOPE.CAR', 'asked after a power-on');
		resume(4, 'a file that is gone', 'Remembered file not found');
		remember(0, 1, '', 'Remember stays on');
		resume(4, 'RESUME a second time', 'Nothing remembered to start');
		readDir(5, 'the folder is gone too: the root');
		entry(0, 'ALPHA.CAR', '', 'entry 0');
		noWrites('a missing file');
	} else if (name === 'notpower') {
		place(0, { basic: true, kind: K_DISKS, item: '/SHORT.ATR', drives: [LONG_PATH, '/SHORT.ATR'] }, 3);
		remember(0, 3, '', 'asked after a watchdog reboot');
		resume(4, 'RESUME with nothing pending', 'Nothing remembered to start');
		cmdN(0x09, 0); rd(0x01, 1, 'the BASIC switch is on again');
		readDir(5, 'the root');
		entry(3, LONG_SHORT, 'D1:', 'entry 3');
		entry(4, 'SHORT.ATR', 'D2:', 'entry 4');
		noWrites('no power-on');
	} else if (name === 'button') {
		place(1, { kind: K_CART, item: '/ALPHA.CAR' }, 2);	// older
		place(0, { basic: true, kind: K_DISKS, item: '/GAMES/DISK1.ATR', drives: ['/GAMES/DISK1.ATR', '/GAMES/DISK2.ATR'] }, 3);
		command(0x04);	// ROOT_DIR first, as RESET in the menu sends it
		noWrites('before the menu asks');
		strikes([], 'before the menu asks');
		remember(0, 0, '', 'asked after the button');
		strikes([1, 0], 'the button');	// the older record (sector 1) first
		noWrites('the button');
		resume(4, 'RESUME after the button', 'Nothing remembered to start');
		cmdN(0x09, 0); rd(0x01, 0, 'the BASIC switch is off');
		readDir(2, 'the root');
		entry(0, 'GAMES', 'DIR', 'entry 0');
		remember(0, 0, '', 'asked again');
		strikes([1, 0], 'asked again');
		noWrites('asked again');
		cmdN(0x00, 0); rd(0x01, 0, 'OPEN_ITEM on the folder');
		readDir(3, 'the folder');
		entry(0, 'DISK1.ATR', '', 'entry 0: no drive');
		entry(1, 'DISK2.ATR', '', 'entry 1: no drive');
		cmdN(0x00, 2, 40000); rd(0x01, 1, 'OPEN_ITEM on a cartridge, Remember off');
		noWrites('a start with Remember off');
		remember(1, 1, '', 'R: on again');
		writes(1, 0, {}, 'R: on again');	// a first record again: sector 0, number 1
		act(() => (rStrikes.length === 2 ? null : `R: on again: ${rStrikes.length} records struck out by now, want 2`));
	} else if (name === 'off') {
		place(0, { on: false }, 7);
		remember(0, 0, '', 'asked, Remember off in flash');
		resume(4, 'RESUME with Remember off', 'Nothing remembered to start');
		readDir(5, 'the root');
		entry(0, 'ALPHA.CAR', '', 'entry 0');
		noWrites('Remember off already');
	} else if (name === 'folder') {
		place(0, { kind: K_CART, item: '/GAMES/PACMAN.CAR' }, 1);
		command(0x04);	// ROOT_DIR first: RESET after the reboot
		readDir(3, 'the item\'s folder');
		entry(2, 'PACMAN.CAR', '', 'entry 2');
		command(0x04);	// RESET in the menu: the root, as ever
		readDir(2, 'the root');
		entry(0, 'GAMES', 'DIR', 'entry 0');
		cmdN(0x00, 0); rd(0x01, 0, 'OPEN_ITEM on the folder');
		readDir(3, 'the folder');
		cmdN(0x00, 2, 40000); rd(0x01, 1, 'OPEN_ITEM on the remembered cartridge');
		noWrites('the same item started from the menu');
		readDir(3, 'the folder again');	// (a loaded file is where the directory was, in cart_ram)
		cmdN(0x00, 0, 4000); rd(0x01, 3, 'OPEN_ITEM on a disk image');
		command(0x24, 40000); rd(0x01, 0, 'MOUNT_ATR_400 status');
		writes(1, 1, { seq: 2, kind: K_DISKS, item: '/GAMES/DISK1.ATR' }, 'another item started');
	} else if (name === 'write') {
		rFailFirst = true;
		remember(0, 0, '', 'nothing in flash: off');
		cmdN(0x09, 1); rd(0x01, 1, 'BASIC on');
		noWrites('BASIC with Remember off');
		remember(1, 3, '', 'R: on');
		writes(1, 0, { basic: true }, 'R: on');
		act(() => (rCalls === 2 ? null : `flash_remember_write called ${rCalls} times for a write that didn't read back, want 2`));
		remember(0, 3, '', 'asked');
		readDir(5, 'the root');
		const add1 = (n, changed, count, what) => { cmdN(0x07, n); rd(0x01, changed, `${what}: list changed`); rd(0x02, count, `${what}: drives`); };
		add1(3, 1, 1, 'ADD_DRIVE 3');
		writes(2, 1, { basic: true, drives: [LONG_PATH] }, 'a drive added');
		add1(3, 0, 1, 'ADD_DRIVE 3 again');
		writes(2, 1, { basic: true, drives: [LONG_PATH] }, 'no drive added');
		cmdN(0x09, 1); rd(0x01, 0, 'BASIC off');
		writes(3, 0, { drives: [LONG_PATH] }, 'BASIC off');
		cmdN(0x00, 0, 40000); rd(0x01, 1, 'OPEN_ITEM on a cartridge');
		writes(4, 1, { kind: K_CART, item: '/ALPHA.CAR', drives: [LONG_PATH] }, 'a cartridge started');
		readDir(5, 'the root again');	// (a loaded file is where the directory was, in cart_ram)
		cmdN(0x00, 0, 40000); rd(0x01, 1, 'OPEN_ITEM on it again');
		writes(4, 1, { kind: K_CART, item: '/ALPHA.CAR', drives: [LONG_PATH] }, 'the same cartridge again');
		readDir(5, 'the root again');
		cmdN(0x00, 2, 40000); rd(0x01, 2, 'OPEN_ITEM on an XEX');
		writes(5, 0, { kind: K_XEX, item: '/GAMMA.XEX', drives: [LONG_PATH] }, 'an XEX started');
		readDir(5, 'the root again');
		cmdN(0x00, 4); rd(0x01, 3, 'OPEN_ITEM on a disk image');
		writes(5, 0, { kind: K_XEX, item: '/GAMMA.XEX', drives: [LONG_PATH] }, 'a disk image not mounted yet');
		command(0x24, 40000); rd(0x01, 0, 'MOUNT_ATR_400 status');
		writes(6, 1, { kind: K_DISKS, item: '/SHORT.ATR', drives: [LONG_PATH] }, 'the drive list started');
		command(0xfe, 40000); rd(0x01, 3, 'NO_CART');
		writes(7, 0, { kind: K_NO_CART, drives: [LONG_PATH] }, 'X=Boot');
		cmdN(0x08, 0); rd(0x01, 1, 'REMOVE_DRIVE'); rd(0x02, 0, 'REMOVE_DRIVE: drives');
		writes(8, 1, { kind: K_NO_CART }, 'the drive removed');
		remember(1, 0, '', 'R: off');
		writes(9, 0, { on: false }, 'R: off');
		readDir(5, 'the root again');
		cmdN(0x00, 0, 40000); rd(0x01, 1, 'OPEN_ITEM with Remember off');
		readDir(5, 'the root again');
		cmdN(0x09, 1); rd(0x01, 1, 'BASIC on with Remember off');
		cmdN(0x07, 3); rd(0x01, 1, 'ADD_DRIVE with Remember off');
		writes(9, 0, { on: false }, 'Remember off');
		remember(1, 3, '', 'R: on again');	// what the menu has now is kept from here
		writes(10, 1, { basic: true, drives: [LONG_PATH] }, 'R: on again');
	} else throw new Error(`no Remember test ${name}`);
	if (name !== 'button') act(() => (rStrikes.length ? `records struck out (sectors ${rStrikes.join(' ')}) without the cart's button and Remember on` : null));
	if (name !== 'cart' && name !== 'xex') for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}

// 1. menu ROM reads in a 6502-like stream, with RAM reads and writes between
if (!engine && !dirOpt && !opts.includes('drivetest') && !rOpt) {
for (let i = 0; i < 64; i++) {
	cartRead(rnd() & 0x1fff);
	if (i % 3 === 0) add({ addr: 0x0600 + i, region: 'ram', rw: 0, data: rnd() & 0xff });	// CPU write to RAM
	if (i % 4 === 0) add(idle(i));
}
// sequential code fetch from the cart, back to back
for (let off = 0x0000; off < 0x0040; off++) cartRead(off);
// 2. CCTL: $D500 reads $11 (cart ready)
add({ addr: 0xd500, region: 'cctl', rw: 1, expect: 0x11, what: 'read $d500' });
// 3. CCTL writes captured and read back
const written = [];
for (let a = 0x01; a <= 0x20; a++) {
	const v = rnd() & 0xff;
	written.push([a, v]);
	add({ addr: 0xd500 | a, region: 'cctl', rw: 0, data: v });
	if (a % 5 === 0) add(idle(a));
}
for (const [a, v] of written) add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect: v, what: `read back $d5${a.toString(16).padStart(2, '0')}` });
// 4. command handshake: write $D5DF (CART_CMD_ROOT_DIR), poll $D500 until $11
add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0x04 });
for (let i = 0; i < 4000; i++) add({ addr: 0xd500, region: 'cctl', rw: 1, poll: 0x11 });
// 5. and the menu ROM still reads correctly afterwards
for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
// scan: the menu's bus timing scan (CART_CMD_BUS_SCAN, then ScanLoop in RAM):
// each echo write carries what the cart drove in the read before it, so a
// bad sample point shows as a bad echo, as on the real machine
if (opts.includes('scan') || scanTwice || scanAbort) {
	const ramr = (n) => { for (let j = 0; j < n; j++) add({ addr: 0x0600 + (j & 0x1f), region: 'ram', rw: 1 }); };
	const act = (fn) => add({ addr: 0x0600, region: 'ram', rw: 1, action: fn });
	const fw = (name) => readRam32(symbolAt(name));
	const scanMap = () => { const d5 = symbolAt('cart_d5xx') - 0x20000000; return String.fromCharCode(...mcu.sram.subarray(d5 + 0x60, d5 + 0x60 + 40)).trim(); };
	const hasKept = /\sbus_kept\s*$/m.test(readFileSync(mapPath, 'utf8'));	// (firmware before the kept sample point has none)
	const kept = () => { if (!hasKept) return [0, 0, 0, 0, 0]; const at = symbolAt('bus_kept') - 0x20000000; return Array.from({ length: 5 }, (_, i) => mcu.sramView.getUint32(at + 4 * i, true)); };
	const hex = (a) => a.map((w) => w.toString(16)).join(' ');
	const seen = {};
	act(() => { seen.delay0 = fw('ras_sample_delay'); seen.kept0 = kept(); return null; });
	const scanRun = (loops) => {
	command(0x30, 400);
	const echo = (readAddr, region, writeAddr) => {
		const w = { addr: writeAddr, region: 'cctl', rw: 0, data: 0, glitchy: true };
		add({ addr: readAddr, region, rw: 1, cartread: true, capture: w, glitchy: true });
		ramr(3);
		add({ addr: writeAddr, region: 'cctl', rw: 1, cartread: true, glitchy: true });	// STA abs,X's dummy read
		add(w);
	};
	for (let loop = 0; loop < loops; loop++) {
		for (let i = 15; i >= 0; i--) {
			ramr(3); echo(0xd5a0 + i, 'cctl', 0xd5b0 + i);
			ramr(3); echo(0xbf00 + i, 's5', 0xd5c0 + i);
			ramr(5);
		}
		ramr(3); add({ addr: 0xd5d0, region: 'cctl', rw: 1, cartread: true, glitchy: true }); ramr(5);
	}
	};
	// the record the scan leaves in RAM for the next start after the cart's
	// button: this measurement, the delay now in use
	const keptNow = (what) => act(() => {
		if (mode === 'xl') return hex(kept()) === hex(seen.kept0) ? null : `${what}: an XL/XE left a record: ${hex(kept())}`;
		const low = fw('measured_s_low'), period = fw('measured_s_period'), delay = fw('ras_sample_delay');
		const want = [KEEP_MAGIC, low, period, delay, keepCheck(low, period, delay)], got = kept();
		return hex(got) === hex(want) ? null : `${what}: bus_kept is ${hex(got)}, want ${hex(want)}`;
	});
	const FULL = 1520;	// loops of 377 bus cycles: > (16384 + 33 * 16384 + 64), the warm-up, 32 delays, the chosen one again
	if (scanAbort) {
		// 3.7 delays' worth of echoes, then the 6502 is elsewhere (in RAM
		// here) while the cart goes on to the end of its scan: the counts
		// are of a scan cut short, and the sample point must stay
		// (the warm-up is 16384 bus cycles from the command, then 16384 per
		// delay; the 13th delay is the first past the late edge here)
		const upTo = { '': 4.7, os: 4.7, late: 14.5, early: 0.2 }[scanAbortHow];
		if (upTo === undefined) throw new Error(`no scanabort=${scanAbortHow}`);
		scanRun(Math.floor((16384 * upTo - 400) / 377));
		if (scanAbortHow) {
			// RESET: the OS's look for a diagnostic cartridge (LDA $BFFC, INC
			// $BFFC, LDA $BFFC, LDA $BFFD), then more of the ROM and the
			// window, with RAM cycles between as code in ROM has
			const osRead = (off, checked) => add(checked ? { addr: 0xa000 | off, region: 's5', rw: 1, expect: rom[off], what: `OS read $${(0xa000 | off).toString(16)} after leaving the scan` }
				: { addr: 0xa000 | off, region: 's5', rw: 1, cartread: true });
			osRead(0x1ffc, false);	// (at the delay the scan had got to)
			ramr(2);
			osRead(0x1ffc, true); ramr(1);
			osRead(0x1ffc, true); ramr(3);
			osRead(0x1ffd, true); ramr(2);
			osRead(0x1ffe, true); osRead(0x1fff, true);
			for (let i = 0; i < 400; i++) {
				const r = rnd() % 4;
				if (r < 2) cartRead(rnd() & 0x1fff);
				else if (r < 3) add({ addr: 0xd5dd, region: 'cctl', rw: 1, cartread: true });
				else ramr(1 + (rnd() & 3));
			}
			for (let i = 0; i < 2000; i++) add(idle(i));
			for (let i = 0; i < 64; i++) cartRead(rnd() & 0x1fff);
		} else
			for (let i = 0; i < 4 * 16384; i++) add(idle(i));
		if (scanAbortHow) command(0x04);	// the menu, started again: its RESET routine's ROOT_DIR
		act(() => {
			const d = fw('ras_sample_delay'), map = scanMap();
			if (d !== seen.delay0) return `after a scan cut short the sample delay is ${d}, was ${seen.delay0} (map "${map}")`;
			if (map.includes('*')) return `a scan cut short chose a delay: "${map}"`;
			if (hex(kept()) !== hex(seen.kept0)) return `a scan cut short left a record: ${hex(kept())}`;
			return null;
		});
		// ... and the menu, started again, is served as before
		if (!scanAbortHow) command(0x04);
		command(0x01);
	} else {
		scanRun(FULL);
		add({ addr: 0xd5d0, region: 'cctl', rw: 1, expect: 0xa5, what: 'scan done ($D5D0 = $A5)' });
		act(() => { seen.delay1 = fw('ras_sample_delay'); seen.map1 = scanMap(); return mode === 'xl' || seen.map1.includes('*') ? null : `the scan chose nothing: "${seen.map1}"`; });
		if (marginal) act(() => {
			forgive();
			if (!forgiven.contention) return `not a marginal start: no RAM cycle driven before the scan's end`;
			return seen.delay1 !== seen.delay0 ? null : `the scan left the marginal starting point (${seen.delay0}) in use: "${seen.map1}"`;
		});
		keptNow('after the scan');
		if (scanTwice) {
			// RESET in the menu: its RESET routine's ROOT_DIR, then the scan again
			for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
			command(0x04);
			scanRun(FULL);
			add({ addr: 0xd5d0, region: 'cctl', rw: 1, expect: 0xa5, what: 'second scan done ($D5D0 = $A5)' });
			act(() => {
				const d = fw('ras_sample_delay'), map = scanMap();
				if (d !== seen.delay1) return `the second scan chose ${d}, the first ${seen.delay1} ("${seen.map1}", then "${map}")`;
				if (map.split(' ')[0] !== seen.map1.split(' ')[0]) return `the second scan started at ${map.split(' ')[0]}, the first at ${seen.map1.split(' ')[0]}`;
				return null;
			});
			keptNow('after the second scan');
		}
	}
	for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
}
// badcmd: ACTIVATE_CART ($FF) with no cart chosen and no NO_CART before it,
// as a misread command byte would be: the cart must stay and say so
if (opts.includes('badcmd')) {
	command(0xff, 4000);
	add({ addr: 0xd501, region: 'cctl', rw: 1, expect: 1, what: 'bad command: error flag' });
	[...'Ignored cmd FF'].forEach((ch, i) => add({ addr: 0xd502 + i, region: 'cctl', rw: 1, expect: ch.charCodeAt(0), what: `bad command: message[${i}]` }));
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}
}

// ---- bus state as a function of time ----
let kStart = Infinity;		// script starts when the cart serves the menu (see the top)
const cycleAt = (k) => (k >= kStart && k - kStart < script.length ? script[k - kStart] : idle(k));
const garbage = (k, t) => {
	let x = (Math.imul(k, 2654435761) ^ Math.imul(Math.floor(t / 10), 40503)) >>> 0;
	x ^= x >>> 13; x = Math.imul(x, 0x5bd1e995) >>> 0; x ^= x >>> 15;
	return x;
};
const selects = (c) => ((c.region === 'cctl' ? 0 : 1) << CCTL) | ((c.region === 's4' ? 0 : 1) << S4) | ((c.region === 's5' ? 0 : 1) << S5) | (c.rw << RW);
const SELECT_MASK = (1 << CCTL) | (1 << S4) | (1 << S5) | (1 << RW);

// clockstart=ms: pin S held high (Atari clock not running yet) until then;
// wobble=ms: then that long at 1.6x the bus period (oscillator settling)
const CLOCK_START = optNum('clockstart', 0) * 1e6, WOBBLE = optNum('wobble', 0) * 1e6;
function busInputs(t) {
	if (t < CLOCK_START) return ((0x0600 & ADDR_MASK) | selects(idle(0)) | (1 << PIN_S)) >>> 0;
	if (t < CLOCK_START + WOBBLE) {
		const ph = (t - CLOCK_START) % (T * 1.6);
		return ((0x0600 & ADDR_MASK) | selects(idle(0)) | ((mode === 'xl' ? ph >= T * 0.8 : !(ph >= RAS_GATE && ph < RAS_GATE + RAS_LOW)) ? 1 << PIN_S : 0)) >>> 0;
	}
	const k = Math.floor(t / T), ph = t - k * T;
	const cur = cycleAt(k), prev = cycleAt(k - 1);
	let v;
	if (ph < T_AH) v = (prev.addr & ADDR_MASK) | selects(prev);
	else if (ph < (glitched(k, cur) ? GLITCH[0] : T_ADS)) v = garbage(k, ph) & (ADDR_MASK | SELECT_MASK);
	else v = (cur.addr & ADDR_MASK) | selects(cur);
	// cctl=ns: CCTL settles this much later than the address (on the 800 it
	// comes through the personality board's 74LS138 after the 74LS42's S6);
	// until then it reads inactive (high)
	if (ph >= T_ADS && ph < T_ADS + CCTL_LATE) v |= 1 << CCTL;
	let data;
	if (prev.rw === 0 && ph < T_HW) data = prev.data;
	else if (cur.rw === 0 && ph >= HALF + T_MDS) data = cur.data;
	else data = garbage(k + 7, ph) & 0xff;
	v |= data << DATA_SHIFT;
	const pinS = mode === 'xl' ? ph >= HALF : !(ph >= RAS_GATE && ph < RAS_GATE + RAS_LOW);
	if (pinS) v |= 1 << PIN_S;
	return v >>> 0;
}

// ---- run ----
let applied = null;	// nothing applied yet: the first call sets every pin
function applyInputs(v) {
	const diff = applied === null ? 0x3ffffff : (applied ^ v) >>> 0;
	if (!diff) return;
	for (let p = 0; p < 26; p++) if (diff & (1 << p)) mcu.gpio[p].setInputValue(!!(v & (1 << p)));
	applied = v;
}
const driven = () => {
	let oe = 0, val = 0;
	for (let b = 0; b < 8; b++) {
		const g = mcu.gpio[DATA_SHIFT + b];
		if (g.outputEnable) oe |= 1 << b;
		if (g.outputValue) val |= 1 << b;
	}
	return { oe, val };
};

const results = { readsOk: 0, readsBad: 0, contention: 0, pollAnswered: false, pollBad: 0, pollCycles: 0, actionsBad: 0 };
const failures = [];
const fail = (msg) => { if (failures.length < 12) failures.push(msg); };
// marginal: what a starting sample point that misreads addresses does
const forgiven = { contention: 0, pollBad: 0 };
const forgive = () => {
	forgiven.contention += results.contention; forgiven.pollBad += results.pollBad;
	results.contention = results.pollBad = 0;
	for (let i = failures.length - 1; i >= 0; i--) if (/cart drives the bus|poll \$d500 after ready/.test(failures[i])) failures.splice(i, 1);
};
const pollDone = new Set();	// poll groups answered with $11

const END_SLACK = 50;
let nextCheck = { k: 0, stage: 0 };
const checkTimes = (k) => [k * T + HALF + 40, k * T + T - CHECK_EARLY, k * T + T + CHECK_LATE];
let readyAt = null, rd5At = null, rd5Up = false, rd5Drops = 0;
const READY_BY = optNum('readyby', Infinity) * 1e6, RD5_BY = optNum('rd5by', Infinity) * 1e6;
const readyOnly = opts.includes('readyonly');
// the menu loop sets cart_d5xx[0] = $11 as it starts (emulate_boot_rom)
let menuFlag = null;
if (mapPath) { try { menuFlag = symbolAt('cart_d5xx') - 0x20000000; } catch { menuFlag = null; } }
const maxNanos = optNum('maxms', 400) * 1e6;	// 400ms of simulated time is plenty
// rtest: the firmware's flash_remember_write(sector, record), done here
let rHook = null, rStrikeHook = null;
if (rOpt && mapPath) {
	rHook = symbolAt('flash_remember_write') & ~1;
	rStrikeHook = symbolAt('flash_remember_strike') & ~1;
}
let sledState = 0, mainScript = null, sledEnd = null;	// 0 not yet, 1 the sled's script runs, 2 done
let startDelayOk = true;
const checkStartDelay = (what) => {
	if (START_DELAY === null) return;
	const d = readRam32(symbolAt('ras_sample_delay'));
	if (d !== START_DELAY) { startDelayOk = false; fail(`sample delay ${d} when ${what} is first served, want ${START_DELAY}`); }
};

while (sim.clock.nanos < maxNanos) {
	if (rHook !== null && (mcu.core.PC & ~1) === rHook) {
		const n = mcu.core.registers[0], at = mcu.core.registers[1] - 0x20000000;
		rCalls++;
		let ok = 0;
		if (!(rFailFirst && rCalls === 1)) {
			const bytes = mcu.sram.slice(at, at + R_PROGRAM);
			mcu.flash.fill(0xff, R_BASE + n * R_SECTOR, R_BASE + (n + 1) * R_SECTOR);
			mcu.flash.set(bytes, R_BASE + n * R_SECTOR);
			rWrites.push([n, bytes]);
			ok = 1;
		}
		mcu.core.registers[0] = ok;
		mcu.core.PC = mcu.core.LR & ~1;
	}
	if (rStrikeHook !== null && (mcu.core.PC & ~1) === rStrikeHook) {
		const n = mcu.core.registers[0], at = mcu.core.registers[1] - 0x20000000;
		for (let i = 0; i < 256; i++) mcu.flash[R_BASE + n * R_SECTOR + i] &= mcu.sram[at + i];
		rStrikes.push(n);
		mcu.core.registers[0] = 1;
		mcu.core.PC = mcu.core.LR & ~1;
	}
	const t = sim.clock.nanos;
	applyInputs(busInputs(t));
	const rd5High = mcu.gpio[RD5].outputEnable && mcu.gpio[RD5].outputValue;
	if (rd5At === null && rd5High) rd5At = t;
	if (rd5Up && !rd5High && readyAt === null) {
		rd5Drops++;
		fail(`RD5 ${mcu.gpio[RD5].outputEnable ? 'driven low' : 'not driven'} at ${(t / 1e6).toFixed(3)}ms, after rising at ${(rd5At / 1e6).toFixed(3)}ms and before the menu was served`);
	}
	rd5Up = rd5High;
	// the reset sled first: from RD5's rise to the write to $D5DF
	if (hasSled && sledState === 0 && rd5High) {
		sledState = 1;
		checkStartDelay('the sled');
		mainScript = script;
		script = sledScript;
		kStart = Math.floor(t / T) + 2;
		nextCheck = { k: kStart, stage: 0 };
	}
	if (sledState === 1 && Math.floor(t / T) >= kStart + script.length) {
		sledState = 2;
		sledEnd = (kStart + script.length) * T;
		script = mainScript;
		kStart = Infinity;
	}
	if (sledState !== 1 && kStart === Infinity && rd5High && (menuFlag === null || mcu.sram[menuFlag] === 0x11)) {
		readyAt = t;
		checkStartDelay('the menu');
		if (readyOnly) break;
		kStart = Math.floor(t / T) + 20;
		nextCheck = { k: kStart, stage: 0 };
		if (engine) {
			// the firmware copies .ram_deferred at the menu's first command, which
			// this test skips: do that copy here
			const dStart = symbolAt('__ram_deferred_start__'), dEnd = symbolAt('__ram_deferred_end__'), dSrc = symbolAt('__ram_deferred_source__');
			mcu.sram.set(mcu.flash.subarray(dSrc - 0x10000000, dSrc - 0x10000000 + (dEnd - dStart)), dStart - 0x20000000);
			const base = symbolAt('cart_ram') - 0x20000000;
			for (let i = 0; i < 131072; i++) mcu.sram[base + i] = PAT(i);
			if (engine.name === 'emulate_atr400') {
				const win = symbolAt('atr_win') - 0x20000000, buf = symbolAt('atr_buf') - 0x20000000;
				for (let a = 0; a < 256; a++) mcu.sram[win + a] = a === 0xf9 ? 0 : WIN(a);
				for (let i = 0; i < 1024; i++) mcu.sram[buf + i] = BUF(i);
				mcu.sramView.setUint32(symbolAt('atr_go_seq') - 0x20000000, 0, true);
			}
			const ras = readRam32(symbolAt('ras_mode')) & 0xff;
			const forced = opts.find((x) => x.startsWith('fn='));	// control runs: force a variant
			const fn = forced ? forced.split('=')[1] : engine.name === 'emulate_standard_8k' || !ras ? engine.name : engine.name + '_ras';
			engine.fn = fn;
			mcu.core.registers[0] = engine.arg;
			mcu.core.PC = symbolAt(fn);
		}
	}
	// script actions (engine models): run as their cycle starts
	if (kStart !== Infinity) {
		const c = script[Math.floor(t / T) - kStart];
		if (c && c.action && !c.done) {
			c.done = true;
			const msg = c.action();
			if (msg) { results.actionsBad++; fail(`cycle ${Math.floor(t / T) - kStart}: ${msg}`); }
		}
	}
	// checks, in time order
	while (kStart !== Infinity && t >= checkTimes(nextCheck.k)[nextCheck.stage]) {
		const k = nextCheck.k, c = cycleAt(k), stage = nextCheck.stage, d = driven();
		if (k - kStart >= script.length) break;
		// scan: what the 6502 got in this read is what it writes back
		if (c.capture && stage === 1) c.capture.data = d.oe === 0xff ? d.val : garbage(k, 3) & 0xff;
		if (c.expect !== undefined && stage > 0) {
			if (d.oe === 0xff && d.val === c.expect) results.readsOk++;
			else { results.readsBad++; fail(`cycle ${k - kStart} ${c.what}: ${stage === 1 ? 'before' : 'after'} PHI2 fall data ${d.oe === 0xff ? '$' + d.val.toString(16) : 'not driven (oe ' + d.oe.toString(2) + ')'}, want $${c.expect.toString(16)}`); }
		} else if (c.poll !== undefined && stage === 1) {
			// while the cart is busy the 6502 reads an undriven bus and polls
			// again; any value but $11 is fine then (re-entering the menu loop
			// mid-cycle can leave the previous byte on the pins briefly)
			const g = c.group ?? 0;
			if (!pollDone.has(g)) {
				results.pollCycles++;
				if (d.oe === 0xff && d.val === c.poll) { pollDone.add(g); results.pollAnswered = true; }
			} else if (!(d.oe === 0xff && d.val === c.poll)) { results.pollBad++; fail(`cycle ${k - kStart} poll $d500 after ready: oe ${d.oe.toString(2)} val $${d.val.toString(16)}`); }
		} else if (c.expect === undefined && c.poll === undefined && !c.cartread && stage === 0 && d.oe !== 0) {
			results.contention++;
			fail(`cycle ${k - kStart} ${c.rw ? 'read' : 'write'} $${c.addr.toString(16)} (${c.region}): cart drives the bus (oe ${d.oe.toString(2)})`);
		}
		nextCheck = stage < 2 ? { k, stage: stage + 1 } : { k: k + 1, stage: 0 };
	}
	if (kStart !== Infinity && Math.floor(t / T) > kStart + script.length + END_SLACK) break;
	if (mcu.core.waiting) sim.clock.tick(Math.max(1, Math.min(sim.clock.nanosToNextAlarm, 10)));
	else sim.clock.tick(mcu.core.executeInstruction() * 1e9 / mcu.clkSys);
}

if (sledState === 1) script = mainScript;	// (the sled's script never ended)
if (marginal && scanAbort) forgive();
const all = hasSled ? [...sledScript, ...script] : script;
const reads = all.filter((c) => c.expect !== undefined).length;
const groups = new Set(script.filter((c) => c.poll !== undefined).map((c) => c.group ?? 0));
if ([...groups].some((g) => !pollDone.has(g))) results.pollAnswered = false;
const actions = script.filter((c) => c.action).length, actionsRun = script.filter((c) => c.done).length;
let sledOk = true;
if (hasSled) {
	const gap = readyAt !== null && sledEnd !== null ? (readyAt - sledEnd) / T : null;
	if (sledState !== 2) { sledOk = false; fail('the reset sled was not served to its end'); }
	else if (gap === null || gap > SLED_TO_MENU) { sledOk = false; fail(`menu served ${gap === null ? 'never' : gap.toFixed(1) + ' bus cycles'} after the sled's write to $D5DF, want within ${SLED_TO_MENU}`); }
	if (rd5At !== null && rd5At < 1e6 && !sledForced) { sledOk = false; fail(`RD5 high at ${(rd5At / 1e6).toFixed(3)}ms after the RUN pin, before the cart could serve`); }
}
const timingOk = sledOk && startDelayOk && readyAt !== null && readyAt <= READY_BY && rd5At !== null && rd5At <= RD5_BY && rd5Drops === 0;
if (readyAt !== null && readyAt > READY_BY) fail(`menu served at ${(readyAt / 1e6).toFixed(2)}ms, want by ${READY_BY / 1e6}ms`);
if (rd5At !== null && rd5At > RD5_BY) fail(`RD5 high at ${(rd5At / 1e6).toFixed(2)}ms, want by ${RD5_BY / 1e6}ms`);
const ok = timingOk && (readyOnly || (results.readsBad === 0 && results.contention === 0 && results.actionsBad === 0 && actionsRun === actions && (engine || results.pollAnswered) && results.pollBad === 0 && results.readsOk === 2 * reads));
const g = (n) => (symbols[n] !== undefined ? readRam32(symbols[n]) : '?');
const ms = (t) => (t === null ? 'never' : (t / 1e6).toFixed(2) + 'ms');
console.log(`${uf2Path.split(/[\\/]/).pop()}${engine ? `  ${engine.fn}(${engine.arg})` : ''}  pin S = ${mode === 'xl' ? 'PHI2 (XL/XE)' : `RASTIME (400/800, low ${RAS_LOW}ns)`}  period ${T.toFixed(1)}ns  tADS ${T_ADS}ns${CLOCK_START ? `  clock from ${CLOCK_START / 1e6}ms` : ''}  ${resetOpt === 'por' ? 'power-on' : 'RUN pin'} reset`);
console.log(`  RD5 high at ${ms(rd5At)}${rd5Drops ? `, dropped ${rd5Drops}x` : ''}; menu served at ${ms(readyAt)} simulated;  firmware: ras_mode=${g('ras_mode') === '?' ? '?' : g('ras_mode') & 0xff} measured low/period=${g('measured_s_low')}/${g('measured_s_period')} cycles, sample delay ${g('ras_sample_delay')}`);
if (hasSled) console.log(`  reset sled: ${sledScript.filter((c) => c.expect !== undefined).length} reads checked, ${sledState === 2 ? `menu served ${readyAt === null ? 'never' : ((readyAt - sledEnd) / T).toFixed(1) + ' bus cycles'} after the write to $D5DF` : 'not left'}`);
if (!readyOnly) {
console.log(`  cart/CCTL reads correct: ${results.readsOk / 2}/${reads}  (wrong ${results.readsBad})`);
console.log(`  bus driven during other cycles: ${results.contention}`);
if (marginal) console.log(`  marginal start, forgiven ${scanAbort ? 'all through' : "up to the scan's end"}: bus driven during ${forgiven.contention} other cycles, ${forgiven.pollBad} bad polls`);
if (actions) console.log(`  firmware state checks: ${actionsRun - results.actionsBad}/${actions} passed`);
if (rOpt) console.log(`  Remember test "${rOpt.slice(6)}": ${rWrites.length} flash write(s)${rWrites.length ? ' to sectors ' + rWrites.map((w) => w[0]).join(' ') : ''}${rStrikes.length ? `, records struck out in sectors ${rStrikes.join(' ')}` : ''}`);
if (rOpt && failures.length && menuFlag !== null) console.log(`  $D501 = ${mcu.sram[menuFlag + 1]}, $D502: "${[...mcu.sram.subarray(menuFlag + 2, menuFlag + 34)].map((c) => (c >= 32 && c < 127 ? String.fromCharCode(c) : '.')).join('')}"`);
if (!engine) console.log(`  $D5DF command -> $D500 = $11 handshake: ${results.pollAnswered ? `answered after ${results.pollCycles} polls` : 'NO ANSWER'}${results.pollBad ? `, ${results.pollBad} bad polls` : ''}`);
}
if (symbols.boot_rom !== undefined && !engine) {
	const b = symbols.boot_rom - 0x20000000, toAscii = (c) => String.fromCharCode(c < 0x40 ? c + 0x20 : c < 0x60 ? c - 0x40 : c);
	console.log(`  menu credits line: "${[...mcu.sram.subarray(b + BANNER_GAP[0], b + BANNER_GAP[1] + 18)].map(toAscii).join('')}"`);
}
if ((opts.includes('scan') || scanTwice || scanAbort) && mapPath) {
	const d5 = symbolAt('cart_d5xx') - 0x20000000, ok = symbolAt('scan_ok') - 0x20000000;
	console.log(`  scan map: "${String.fromCharCode(...mcu.sram.subarray(d5 + 0x60, d5 + 0x60 + 40))}"`);
	console.log(`  good echoes per delay: ${Array.from({ length: 32 }, (_, i) => mcu.sramView.getUint32(ok + 4 * i, true)).join(' ')}`);
	// (a count of the scan's own: how often an access that isn't ScanLoop's took it back to the old sample point)
	if (/\sscan_suspects\s*$/m.test(readFileSync(mapPath, 'utf8'))) console.log(`  accesses that weren't the scan loop's: ${readRam32(symbolAt('scan_suspects'))}`);
}
for (const f of failures) console.log('    ' + f);
console.log(`  => ${ok ? 'PASS' : 'FAIL'}`);
const wantPass = expectation !== 'expect-fail';
process.exit(ok === wantPass ? 0 : 1);
