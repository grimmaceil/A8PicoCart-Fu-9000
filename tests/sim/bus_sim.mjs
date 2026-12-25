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
 * RD5 must stay low until the sled is served (it rises with core 0 in the
 * sled's loop, emulate_reset_sled_ras, whose first act it is: no time bound,
 * as v0.0.6's shorter crt0 copy reaches the sled before 1ms), the sled's
 * bytes are read at $A000-$BFFF and $D5xx, other CCTL writes change nothing,
 * then $D5DF is written and the menu must be served within 20 bus cycles (the
 * OS's cold start reads $BFFC 26 cycles on). "sled" makes that part long, and
 * forces it: after a power-on (reset=por) it must then fail, as the firmware
 * serves the menu at once.
 *
 * Usage: node bus_sim.mjs <firmware.uf2> <xl|ras> [expect-pass|expect-fail] [map file]
 * replay=TRACE: a cycle trace of the diag repo's Atari simulator played to the firmware in place of a
 * script, cycle by cycle (trace.mjs reads it; "replay=" below; tests/README.md, "The replay").
 * lockstep: the same records from the standard input as that simulator makes them, and on the standard
 * output what the cart did in each cycle it asks about: the Atari reads the byte the Pico drove
 * ("lockstep" below; tests/README.md, "The lockstep"). The report then goes to the standard error.
 * rp2040js and its boot ROM (demo/bootrom.ts) are kept in vendor/rp2040js (see its README.md).
 */
import { readFileSync, writeFileSync, writeSync } from 'fs';
// rp2040js 1.4.3 with a second core (PR #112) and this repo's fixes, kept here: vendor/rp2040js/README.md
import { Simulator, ConsoleLogger, LogLevel } from './vendor/rp2040js/dist/esm/index.js';
import { TraceReader } from './trace.mjs';	// (replay=: the Atari simulator's cycle trace)

const [, , uf2Path, mode = 'ras', expectation = 'expect-pass', mapPath, ...opts] = process.argv;
const tapeOpt = opts.find((x) => x.startsWith('tapetest'));
// tapelog, with fs= and reset=run: the tape session's numbers (tape_log_t, in cart_ram; tapetest checks their place) as
// the cart's button leaves them: their line must be in the flash at the end, in /TAPE.TXT; reset=por: must fail
const TAPE_LOG = 19020;
const WALL0 = performance.now();	// (the report's last line: the Pico's time simulated, and how long that took here)
// bigcart=: core 1 is rp2040js's own (vendor/rp2040js), from the boot ROM on. echoc1, to compare: the hand-played
// core 1 of before (the boot ROM's side of the launch echoed here, a core of this file's). (realc1, the spike's
// name for the default, is taken and changes nothing)
const ECHOC1 = opts.includes('echoc1');
const PPBSYST = opts.includes('ppbsystick');	// (to compare: core 1's SysTick is rp2040js's one PPB SysTick, shared, counting with core 0's time, not this file's per-core model)
const optNum = (name, def) => {
	const o = opts.find((x) => x.startsWith(name + '='));
	return o ? Number(o.split('=')[1]) : def;
};
// lockstep ("lockstep" below): the standard output carries the answers, so all that is printed goes to the
// standard error
const LOCKSTEP = opts.includes('lockstep');
if (LOCKSTEP) { console.log = console.error; console.info = console.error; console.debug = console.error; }

// ---- timing (ns) ----
const T = optNum('period', 1e9 / 1789773);	// NTSC bus cycle, 558.7ns (PAL 564)
const HALF = T / 2;
const T_AH = 20;		// address hold after PHI2 falls
const T_ADS = optNum('tads', 140);
const CCTL_LATE = optNum('cctl', 0);	// extra ns before CCTL is valid	// address (and decoded S4/S5/CCTL) valid after PHI2 falls
const T_MDS = 100;		// CPU write data valid after PHI2 rises
const T_HW = 20;		// CPU write data hold after PHI2 falls
const RAS_GATE = 10;	// RASTIME falls this long after PHI2 falls
const RAS_LOW = optNum('td', 100);	// LC delay line: RASTIME low time
const WARM = optNum('warm', 0) * 114 * 262;	// (bcrun=: bus cycles of ANTIC's that may read wrong: a cache's first frames)
const CHECK_EARLY = optNum('setup', 70);	// data must be on the bus this long before PHI2 falls
const CHECK_LATE = 5;	// ... and still there this long after

// ---- pins (A8PicoCart PCB) ----
const ADDR_MASK = 0x1fff, DATA_SHIFT = 13, CCTL = 21, PIN_S = 22, RW = 23, S4 = 24, S5 = 25, RD4 = 26, RD5 = 27;

// ---- load firmware ----
const sim = new Simulator();
const mcu = sim.rp2040;
// The blocks whose clocks the firmware takes away for the Atari (CLOCKS WAKE_EN0/1, atari_cart_main): on the chip an access to one hangs the bus, here
// it ends the run. clk_sys's gate is each block's here; the two PLLs' and the memories' are not looked at. "gates": the run fails if none was taken away
{
	const at = [[2, 0x4004c], [5, 0x50000], [6, 0x40044], [7, 0x40048], [12, 0x50200], [13, 0x50300], [15, 0x4002c], [17, 0x40050], [20, 0x40060], [22, 0x4005c], [25, 0x4003c], [27, 0x40040],
		[36, 0x4006c], [39, 0x40034], [41, 0x40038], [42, 0x50110], [3, 0x40030], [8, 0x40014], [8, 0x40018], [10, 0x40064], [11, 0x4001c], [11, 0x40020], [14, 0x40028], [16, 0x40010],
		[18, 0x4000c], [34, 0x40004], [35, 0x40000], [37, 0x40054], [44, 0x40058], [46, 0x40024]];
	const ck = mcu.clocks, write = ck.writeUint32.bind(ck);
	let off = 0;
	ck.writeUint32 = (offset, value) => {
		if (offset !== 0xa0 && offset !== 0xa4) return write(offset, value);
		for (const [bit, addr] of at) if (bit >> 5 === (offset & 4) >> 2 && !(value >>> (bit & 31) & 1)) {
			const dead = () => { throw new Error(`the firmware touched the block at 0x${addr.toString(16)}000, whose clock it had taken away (PC 0x${mcu.core.PC.toString(16)})`); };
			const p = mcu.peripherals[addr];
			p.readUint32 = p.writeUint32 = p.writeUint32Atomic = dead, off++;
		}
	};
	if (opts.includes('gates')) process.on('exit', () => { if (!off) console.log('  FAIL: no unused block was switched off'), process.exitCode = 1; else console.log(`  ${off} unused blocks off`); });
}
mcu.logger = new ConsoleLogger(LogLevel.Error);
const bootromSrc = readFileSync(new URL('./vendor/rp2040js/demo/bootrom.ts', import.meta.url), 'utf8');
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
// diag=fault|hang (with reset=wd): the watchdog reboot came from the
// firmware's own diagnosis (diag_reboot, cmd_watch), which it left in the
// watchdog's scratch registers: the menu's re-sent command gets it as its
// error instead of running
const diagOpt = (opts.find((x) => x.startsWith('diag=')) || '').slice(5);
if (diagOpt) {
	const wd = mcu.peripherals[0x40058];
	wd.scratchData[0] = (0xa8d1a000 | (diagOpt === 'fault' ? 1 : 2)) >>> 0;
	wd.scratchData[1] = 0x10001234;
	wd.scratchData[2] = 17;
}
// prnkeep=on|off|bad: the printer switch as kept in RAM (remember.h,
// printer_keep_t) before the firmware starts, as the firmware that ran
// before this reset would have left it; bad: its magic and a value that is
// neither (RAM that didn't survive: zeros, without the option, are that too)
const PRN_MAGIC = 0x52503841, PRN_ON = 0x4e4f5f50, PRN_OFF = 0x46464f50;
const prnKeepOpt = (opts.find((x) => x.startsWith('prnkeep=')) || '').slice(8);
const prnKeptAt = () => {
	const m = readFileSync(mapPath, 'utf8').match(/^\s+0x([0-9a-f]+)\s+printer_kept\s*$/m);
	if (!m) throw new Error(`symbol printer_kept not in ${mapPath}`);
	return parseInt(m[1], 16) - 0x20000000;
};
if (opts.includes('tapelog')) {
	const m = readFileSync(mapPath, 'utf8').match(/^\s+0x([0-9a-f]+)\s+cart_ram\s*$/m);
	mcu.sram.set([0x45, 0x50, 0x41, 0x54, 9, 0, 7, 0, 134, 0, 4, 0x8a, 0x60, 0, 0x52, 0x40, 0xfd, 3, 3, 0, 131, 0, 0, 0], parseInt(m[1], 16) - 0x20000000 + TAPE_LOG);
}
if (prnKeepOpt) {
	const value = { on: PRN_ON, off: PRN_OFF, bad: 0x12345678 }[prnKeepOpt];
	if (value === undefined) throw new Error(`no prnkeep=${prnKeepOpt}`);
	mcu.sramView.setUint32(prnKeptAt(), PRN_MAGIC, true);
	mcu.sramView.setUint32(prnKeptAt() + 4, value, true);
}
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
// cart_ram's length, arena.h's ARENA_SIZE (its section's in the map): the white boxes stay inside it (boot_rom after it)
const arenaSize = () => parseInt(readFileSync(mapPath, 'utf8').match(/^ \.uninitialized_data\.cart_ram\s+0x[0-9a-f]+\s+0x([0-9a-f]+)/m)[1], 16);
// RAM code by state (memmap_custom.ld, v0.0.7): f's input section (.ram_deferred.<f>, .time_critical.<f>) and the
// output section it is in. A set (.ov_*) shares its slot's addresses with the slot's other sets: a pc in f's range
// names f only while f's set is the one in the slot, its bytes there those at its load address (setIn). An older
// build's .ram_deferred alike; .data (resident: crt0's copy, its variables written since) always
const ramFn = (f) => {
	const map = readFileSync(mapPath, 'utf8'), m = map.match(new RegExp(`^ \\.(?:ram_deferred|time_critical)\\.${f}\\s+0x([0-9a-f]+)\\s+0x([0-9a-f]+)`, 'm'));
	if (!m) return null;
	const o = [...map.slice(0, m.index).matchAll(/^(\.\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)(?: load address 0x([0-9a-f]+))?/gm)].pop(), lo = parseInt(m[1], 16);
	return { lo, hi: lo + parseInt(m[2], 16), set: o[1] !== '.data' && o[4] ? { name: o[1], vma: parseInt(o[2], 16), size: parseInt(o[3], 16), lma: parseInt(o[4], 16) } : null };
};
const setIn = (s) => !s || mcu.sram.subarray(s.vma - 0x20000000, s.vma - 0x20000000 + s.size).every((b, i) => b === mcu.flash[s.lma - 0x10000000 + i]);
const inFn = (f, pc) => { const r = ramFn(f); return !!r && pc >= r.lo && pc < r.hi && setIn(r.set); };

// Without bigcart=: a cartridge made ready starts core 1 (bigcart_park), and so does an XEX (v0.3.14:
// the feed's read-ahead): the boot ROM's side of the start sequence is answered here (each word comes back); no
// second core runs, and the feed's pages written to its FIFO go nowhere. (An XL/XE bus: only in the runs that
// make one ready or start ATR mode, cart16, tapetest and rtest=cart, tape, button, write, pickwrite: its other runs keep core 0 waiting in
// multicore_launch_core1. From v0.2.19 an XL/XE's cartridge is parked too: rtest=button and write never got
// OPEN_ITEM's answer there until this list had them)
if ((mode !== 'xl' || opts.includes('cart16') || tapeOpt || ['cart', 'tape', 'button', 'write', 'pickwrite'].some((n) => opts.includes('rtest=' + n))) && !opts.some((x) => x.startsWith('bigcart='))) {
	const sio = mcu.sio, srd = sio.readUint32.bind(sio), swr = sio.writeUint32.bind(sio), echo = [];
	sio.readUint32 = (off) => (off === 0x50 ? (echo.length ? 1 : 0) | 2 : off === 0x58 ? (echo.length ? echo.shift() : 0) : srd(off));
	sio.writeUint32 = (off, v) => (off === 0x54 ? void echo.push(v >>> 0) : swr(off, v));
}

// rightslot: RD4 (the cart reads it once at its start, as an input) is high
const rightSlot = opts.includes('rightslot');
mcu.gpio[RD4].setInputValue(rightSlot);

// ---- the menu ROM, for expected cartridge read data ----
// rom=<rom.h>: the firmware's own menu ROM, when it isn't this tree's (upstream)
const romOpt = opts.find((x) => x.startsWith('rom='));
const romH = readFileSync(romOpt ? romOpt.slice(4) : new URL('../../source/Pico VSCode Project/a8_pico_cart/rom.h', import.meta.url), 'utf8');
const rom = [...romH.split('{')[1].split('}')[0].matchAll(/0x([0-9a-f]{2})/g)].map((m) => parseInt(m[1], 16));

// ---- bus script ----
let seed = 12345;
const scanChoices = [];	// scan with rescans=N: [sample delay, map] after each scan
const rnd = () => ((seed = (seed * 1103515245 + 12345) >>> 0) >>> 8) & 0xffff;
const idle = (i) => ({ addr: 0x0600 + (i & 0xff), region: 'ram', rw: 1 });
let script = [];
const add = (c) => script.push(c);

// ---- the reset sled, as the firmware builds it from the menu ROM
// (reset_sled.c): NOPs, JMP $BFC0 at each page's end, the ROM's sled code at
// $BFC0, JMP $BFC0 at $BFF7, the ROM's cartridge vectors ----
const SLED = (() => {
	const len = rom[0x1fbf];
	if (rom[0x1fbd] !== 0x53 || rom[0x1fbe] !== 1 || !len || 0x1fc0 + len > 0x1ff7) return null;
	const s = new Array(8192).fill(0xea);
	const jmp = (at) => { s[at] = 0x4c; s[at + 1] = 0xc0; s[at + 2] = 0xbf; };
	for (let p = 0; p + 256 < 8192; p += 256) jmp(p + 253);
	for (let i = 0; i < len; i++) s[0x1fc0 + i] = rom[0x1fc0 + i];
	jmp(0x1ff7);
	for (let i = 0x1ffa; i < 0x2000; i++) s[i] = rom[i];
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
		else if (r < 8) {	// a write that isn't $D5DF: nothing changes
			let a = rnd() & 0xff;
			if (a === 0xdf) a = 0xde;
			sadd({ addr: 0xd500 | a, region: 'cctl', rw: 0, data: rnd() & 0xff });
			win(a);
		}
		else sadd({ addr: 0x0100 + (o & 0xff), region: 'ram', rw: r === 8 ? 0 : 1, data: rnd() & 0xff });
	}
	// the sled's code, from the stack page: STA $D5DF, then JMP COLDSV
	for (let i = 0; i < 3; i++) sadd({ addr: 0x0100 + i, region: 'ram', rw: 1 });
	sadd({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0x8d });
}
const SLED_TO_MENU = 20;	// bus cycles from that write to the menu being served, at most
// the firmware writes its bus measurement into the menu's diag_text (its 22
// blanks: rom.h's A8PicoCart_rom_diag_text, tools/mkrom.py), so those bytes
// differ from rom.h; a rom.h without it (upstream's) has none
const BANNER_GAP = (() => {
	const m = romH.match(/#define A8PicoCart_rom_diag_text 0x([0-9A-Fa-f]+)/);
	return m ? [parseInt(m[1], 16), parseInt(m[1], 16) + 22] : [0x2000, 0x2000];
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
const RD_PAGE = 0x1400, RD_PAGE_SIZE = 960, RD_REG_MOVE = 0xe0;	// emulate_reader: the page in boot_rom, the move register
const PG = (i) => (i * 7 + 0x83) & 0xff;	// emulate_reader: the page
const D5 = (a) => (a * 5 + 0x21) & 0xff;	// emulate_reader: cart_d5xx
// fault0 (engine=feed_XEX_loader or emulate_bank3:1): core 0 faults where it serves D0-D7 itself (the branch review's
// pins finding 1). The fault made here is the old CAS feed's, the one a file could cause (tapes left the feed since; the
// handler is what's tested): base cart_ram, a list of 64 entries, past them the arena's stale words, a video ring
// record's (AUDC1 $18, AUDC2 $1A: list[64-255] 0x1A18, a page past SRAM); diag_in_menu
// false, as ACTIVATE leaves it. The program reads pages 0-127, writes $82 to $D500 as a cartridge-aware program's
// bank write ($D501 0: list[65]), then reads $D5xx: the feed makes D0-D7 outputs, then loads its byte past SRAM. The
// RP2040 raises a bus error there (datasheet 2.2: "Unmapped address ranges raise a bus error when accessed"; the M0+'s
// HardFault); rp2040js reads ones, so here a read between SRAM's end and its alias (0x20042000-0x20FFFFFF) is a
// HardFault in place of its instruction (its PC stacked, 16 cycles of entry). Wanted: the fault taken, D0-D7 driven
// at no point of any cycle after its read (hardfault_report lets them go on either core), core 0 in hardfault_report
// at the end. at, off, pc: the fault's time, D0-D7 inputs again (ns), the faulting PC
const F0 = engineOpt && opts.includes('fault0') ? { at: -1, off: -1, pc: 0 } : null;
if (F0) { const r32 = mcu.readUint32.bind(mcu); mcu.readUint32 = (a) => { if ((a >>>= 0) >= 0x20042000 && a < 0x21000000) throw F0; return r32(a); }; }
const f0step = () => {
	const pc = mcu.core.PC;
	try { const n = mcu.core.executeInstruction(); if (F0.at >= 0 && F0.off < 0 && !driven().oe) F0.off = sim.clock.nanos; return n; }
	catch (e) { if (e !== F0) throw e; mcu.core.PC = pc; F0.at = sim.clock.nanos; F0.pc = pc; mcu.core.exceptionEntry(3); return 16; }
};
let engine = null;
if (engineOpt) {
	const [name, arg] = engineOpt.split('=')[1].split(':');
	engine = { name, arg: Number(arg || 0) };
	// a feed register's value ($D500, hi: $D501) that keeps the page below FEED_PAGES, cart_ram's whole pages: past
	// them lies boot_rom. One draw, as the 0-255 or 0-1 it replaces
	const FEED_PAGES = arenaSize() >> 8;
	const feedReg = (hi, bank) => (hi ? rnd() & ((bank & 0xff) < FEED_PAGES - 256 ? 1 : 0) : rnd() % (bank >> 8 ? FEED_PAGES - 256 : 256));
	const ram = (what, addr) => add({ addr, region: 'ram', rw: what === 'w' ? 0 : 1, data: rnd() & 0xff });
	const s4 = (off, expect) => add(expect === null ? { addr: 0x8000 | off, region: 's4', rw: 1 } : { addr: 0x8000 | off, region: 's4', rw: 1, expect, what: `S4 read $${(0x8000 | off).toString(16)}` });
	const s5 = (off, expect) => add(expect === null ? { addr: 0xa000 | off, region: 's5', rw: 1 } : { addr: 0xa000 | off, region: 's5', rw: 1, expect, what: `S5 read $${(0xa000 | off).toString(16)}` });
	const cctlW = (a, data) => add({ addr: 0xd500 | a, region: 'cctl', rw: 0, data });
	const cctlR = (a, expect) => add(expect === undefined ? { addr: 0xd500 | a, region: 'cctl', rw: 1 } : { addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what: `CCTL read $d5${a.toString(16).padStart(2, '0')}` });
	for (let i = 0; i < 8; i++) ram('r', 0x0600 + i);	// let the loop start
	if (F0) {	// (above: pages 0-127, the bank write past the list, the faulting read, then nothing driven)
		let bank = 0;
		for (let i = 0; i < 100; i++) {
			const r = rnd() % 8, a = rnd() & 0xff;
			if (r < 4) cctlR(a, PAT(256 * bank + a));
			else if (r < 5) { bank = rnd() & 0x7f; cctlW(0, bank); }
			else ram(r === 5 ? 'w' : 'r', 0x0600 + a);
		}
		cctlW(0, 0x82);
		ram('r', 0x0700);
		add({ addr: 0xd540, region: 'cctl', rw: 1, cartread: true });
		for (let i = 0; i < 200; i++) { const r = rnd() % 4, a = rnd() & 0xff; add(r < 2 ? { addr: 0xd500 | a, region: 'cctl', rw: r, data: a, nodrive: true } : { addr: 0x0600 | a, region: 'ram', rw: 1, nodrive: true }); }
		add({ addr: 0x0600, region: 'ram', rw: 1, action: () => (F0.at < 0 ? 'no fault: core 0 read nothing past SRAM' : inFn('hardfault_report', mcu.core.PC) ? null : `core 0 at 0x${mcu.core.PC.toString(16)}, not in hardfault_report`) });
	} else if (name === 'emulate_standard_8k') {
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
			else if (r < 6) { const d = feedReg(0, bank); cctlW(0, d); bank = (bank & 0xff00) | d; }
			else if (r < 7) { const d = feedReg(1, bank); cctlW(1, d); bank = (bank & 0x00ff) | (d << 8); }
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
	} else if (name === 'emulate_bank3' || name === 'emulate_atr400_b3') {
		// Bank 3 RAM served (bank3_engines.h; 400/800 only): emulate_bank3:MODE (0
		// nothing else, 1 the XEX feed) and emulate_atr400_b3. The cart is the RAM at
		// $8000-$BFFF. Its 16K is in cart_ram at 68,928 (arena.h's AR_BANK3, right
		// after the cartridge engine), so it starts as PAT there.
		// Reads must give the model's byte, writes must be latched (the RAM is
		// compared with the model at the end, all 16K), a write cycle is never
		// driven (nodrive: checked at all three points of the cycle), and RD4 and
		// RD5 are high throughout. Read-modify-write (three cycles in a row), a
		// write read straight back, and runs of reads as ANTIC makes them are in
		// the mix. With the menu's ROM shown (ATR mode) $A000-$BFFF is the ROM:
		// reads give it, writes change nothing and aren't driven.
		const B3 = 68928, b3 = Array.from({ length: 16384 }, (_, i) => PAT(B3 + i));
		const act = (fn) => add({ addr: 0x0600, region: 'ram', rw: 1, action: fn });
		const rdHigh = () => act(() => ([RD4, RD5].every((g) => mcu.gpio[g].outputEnable && mcu.gpio[g].outputValue) ? null : 'RD4 and RD5 must be driven high while the cart is bank 3'));
		// emulate_bank3:2 and :3: under a cartridge (its image is cart_ram's start,
		// PAT): an 8K one, ROM at $A000 always; Williams, whose $D50x accesses
		// (read or write, never driven) pick the 8K bank or, with bit 3, switch
		// the cartridge off: the RAM's upper half then, with what it held
		const atr = name === 'emulate_atr400_b3', xex = !atr && engine.arg === 1, cart8k = !atr && engine.arg === 2, williams = !atr && engine.arg === 3;
		let show = atr || cart8k || williams, bank = 0, wbank = 0;
		// (ATR mode with the 400/800's BASIC image, as load_basic_rom leaves it in
		// cart_ram at 21,860 (arena.h's AR_BASIC, after the disks' state): AW_SHOW = 2
		// shows it at $A000-$BFFF instead of the menu's ROM: basicShown)
		let basicShown = false;
		const BASIC_AT = 21860;
		const romByte = (o) => (atr ? (basicShown ? PAT(BASIC_AT + o) : rom[o]) : PAT(wbank * 8192 + o));
		const isRom = (off) => show && off >= 0x2000;
		const b3r = (off) => add({ addr: 0x8000 | off, region: off < 0x2000 ? 's4' : 's5', rw: 1, expect: isRom(off) ? romByte(off - 0x2000) : b3[off], what: `${isRom(off) ? 'ROM' : 'RAM'} read $${(0x8000 | off).toString(16)}` });
		const b3w = (off, d) => { add({ addr: 0x8000 | off, region: off < 0x2000 ? 's4' : 's5', rw: 0, data: d, nodrive: true }); if (!isRom(off)) b3[off] = d; };
		// (not the 22 bytes of the menu's ROM the firmware writes its banner over)
		const where = () => { const w = rnd() % 4 ? rnd() & 0x3fff : [0x0000, 0x1fff, 0x2000, 0x3fff, 0x3c40, 0x1c20][rnd() % 6]; return w >= 0x2000 + BANNER_GAP[0] && w < 0x2000 + BANNER_GAP[1] ? 0x2000 + BANNER_GAP[1] : w; };
		rdHigh();
		for (let i = 0; i < 1500; i++) {
			const r = rnd() % 20, off = where(), d = rnd() & 0xff;
			if (r < 5) b3r(off);
			else if (r < 9) b3w(off, d);
			else if (r < 11) { b3r(off); b3w(off, isRom(off) ? d : b3[off]); b3w(off, d); }	// INC, ASL...: read, the old byte, the new one
			else if (r < 12) { for (let j = 0; j < 8; j++) b3r((off + j) & 0x3fff); }
			else if (r < 13) { b3w(off, d); b3r(off); }
			else if (r < 15) ram(r === 13 ? 'w' : 'r', 0x0600 + (off & 0xff));
			else if (r < 16) rdHigh();
			else if (xex) {
				// the loader's feed: the bank registers, and the file's page in $D5xx
				if (r < 18) { const a = rnd() & 0xff, at = 256 * (bank & 0x1ff) + a; cctlR(a, at >= B3 && at < B3 + 16384 ? b3[at - B3] : PAT(at)); }
				// (the loader, in RAM at $0700, writes them: its next cycle isn't the cart's)
				else { const a = rnd() & 1, v = feedReg(a, bank); cctlW(a, v); bank = a ? (bank & 0xff) | (v << 8) : (bank & 0xff00) | v; if (rnd() & 1) ram('r', 0x0700); else b3r(where()); }	// (pages below cart_ram's end, as feed_XEX_loader's script: the feed reads its list, v0.3.14. The next cycle the 6502's opcode, or ANTIC's DMA from the screen in this RAM: the write's page and FIFO work must leave that read in time)
			} else if (atr) {
				// the trap's window is still served; AW_SHOW shows and hides the ROM
				// The trap runs in the window, so the cycle after one of its writes
				// is the cart's again: a register written and read straight back,
				// AW_GO (busy at once), then the RAM
				if (r < 17) { const a = rnd() % 0xe8; cctlR(a, WIN(a)); }
				else if (r < 18) { const a = 0xe8 + (rnd() & 15); cctlW(a, d); cctlR(a, d); cctlW(a, d ^ 0xff); b3r(off); }
				else if (r < 19) { cctlW(0xf9, 0x87); cctlR(0xf9, 0); b3r(off); }
				else { const v = rnd() % 3; cctlW(0xfa, v); show = v !== 0; basicShown = v === 2; ram('r', 0x0601); rdHigh(); }
			} else if (williams) {
				const a = rnd() & (r < 18 ? 0x0f : 0xff);
				add({ addr: 0xd500 | a, region: 'cctl', rw: rnd() & 1, data: d, nodrive: true });
				if ((a & 0xf0) === 0) { wbank = a & 7; show = !(a & 8); }
			} else {
				// nothing but the RAM: $D5xx isn't the cart's
				if (r < 18) add({ addr: 0xd500 | (rnd() & 0xff), region: 'cctl', rw: 1, nodrive: true });
				else add({ addr: 0xd500 | (rnd() & 0xff), region: 'cctl', rw: 0, data: d, nodrive: true });
			}
		}
		for (let i = 0; i < 4; i++) ram('r', 0x0600 + i);
		act(() => {
			const base = symbolAt('cart_ram') - 0x20000000 + B3;
			for (let i = 0; i < 16384; i++) if (mcu.sram[base + i] !== b3[i]) return `bank 3 RAM at $${(0x8000 + i).toString(16)} is $${mcu.sram[base + i].toString(16)}, the 6502 wrote $${b3[i].toString(16)}`;
			return null;
		});
	} else if (name === 'emulate_reader') {
		// The text reader, core 1's loop (atari_cart.c, "The text reader"):
		// the menu's ROM at $A000 with the page in it (filled with PG() when
		// the loop starts), cart_d5xx at $D5xx (D5()), the 6502's writes kept
		// there but for the move register's, which add up in rd_moves; a read
		// of the page's last byte counts in rd_frames, and no other read
		// does; a write to $D5DF ends the loop with the command in rd_cmd and
		// rd_closed set, and from then on nothing is driven (the loop's
		// return address is a parking loop here: no core 0 to go back to).
		// 'tail': the cart read or write right after the cycle in question,
		// which the 6502 doesn't do after a move (it writes from RAM) but
		// ANTIC and the menu's code do after reads.
		const d5 = Array.from({ length: 256 }, (_, a) => D5(a));
		d5[0] = 0x11;
		const sym = (n) => symbolAt(n) - 0x20000000;
		const act = (fn) => add({ addr: 0x0600, region: 'ram', rw: 1, action: fn });
		let frames = 0, moves = 0;
		// wdcheck (with fn=reader_core1, core 1's whole routine): while it
		// serves, the 6502 runs from the cart's ROM, and a reboot would take
		// the ROM away: the watchdog must be off. After the $D5DF write the
		// 6502 is in RAM: core 1 must have armed the watchdog with "a
		// command stalled" (DIAG_MAGIC | DIAG_HANG), for a core 0 that
		// doesn't take the command
		const wdcheck = opts.includes('wdcheck'), wd = mcu.peripherals[0x40058];
		const counts = () => act(((f, m) => () => {
			if (wdcheck && wd.timer.enable) return 'the watchdog is armed while the reader serves';
			const gf = mcu.sramView.getUint32(sym('rd_frames'), true), gm = mcu.sramView.getInt32(sym('rd_moves'), true);
			if (gf !== f) return `rd_frames ${gf}, want ${f}`;
			if (gm !== m) return `rd_moves ${gm}, want ${m}`;
			if (mcu.sram[sym('rd_closed')] !== 0) return 'rd_closed set before any $D5DF write';
			return null;
		})(frames, moves));
		const inPage = (o) => o >= RD_PAGE && o < RD_PAGE + RD_PAGE_SIZE;
		const rd = (o) => { if (o >= BANNER_GAP[0] && o < BANNER_GAP[1]) o = BANNER_GAP[1]; s5(o, inPage(o) ? PG(o - RD_PAGE) : rom[o]); if (o === RD_PAGE + RD_PAGE_SIZE - 1) frames++; };
		const win = (a) => cctlR(a, d5[a]);
		const tail = () => { if (rnd() & 1) rd(rnd() & 0x1fff); else win(rnd() & 0xff); };
		win(0);		// "we are here", as emulate_boot_rom
		for (let i = 0; i < 700; i++) {
			const r = rnd() % 24, o = rnd() & 0x1fff;
			if (r < 5) rd(o);
			else if (r < 8) rd(RD_PAGE + rnd() % RD_PAGE_SIZE);	// the page, anywhere
			else if (r < 9) { rd(RD_PAGE + RD_PAGE_SIZE - 2 + (rnd() & 1) * 2 - (rnd() & 1)); }	// around its last byte
			else if (r < 10) {
				// ANTIC's last row: 40 fetches in a row, the last one the frame's
				// signal, then the 6502 again at once; then the counts
				for (let c = 0; c < 40; c++) rd(RD_PAGE + RD_PAGE_SIZE - 40 + c);
				tail();
				ram('r', 0x0600); counts();
			}
			else if (r < 13) win(rnd() & 0xff);
			else if (r < 15) {	// a write the menu makes (a parameter, a sequence number): kept
				let a = rnd() & 0xff;
				if (a === 0xdf || a === RD_REG_MOVE) a = 0xde;
				const d = rnd() & 0xff;
				cctlW(a, d); d5[a] = d;
				if (rnd() & 1) win(a);
			}
			else if (r < 18) {
				// a move, as the 6502 makes it (from RAM: RAM cycles follow), or
				// with the cart's next cycle right behind it
				const d = [0x01, 0xff, 0x01, 0xff, 0x17, 0xe9, 0x7f, 0x80][rnd() & 7];
				cctlW(RD_REG_MOVE, d);
				moves += d < 128 ? d : d - 256;
				if (rnd() & 3) { ram('r', 0x0664); ram('r', 0x0665); ram('r', 0x01f0); } else tail();
				ram('r', 0x0600); counts();
				win(RD_REG_MOVE);	// (the register isn't kept in the window)
			}
			else if (r < 19) { ram('r', 0x0600); counts(); }
			else ram(r < 22 ? 'r' : 'w', 0x0600 + (o & 0xff));
		}
		// the end: a menu command (its parameter, sequence number and the
		// command byte, as wait_for_cart writes them)
		cctlW(0x00, 0x05); d5[0] = 0x05;
		cctlW(0xdc, 0x00); d5[0xdc] = 0;
		cctlW(0xde, 0x4e); d5[0xde] = 0x4e;
		const cmd = 0x0d;
		cctlW(0xdf, cmd); d5[0xdf] = cmd;
		for (let i = 0; i < 4; i++) ram('r', 0x0680 + i);
		act(() => {
			if (mcu.sram[sym('rd_closed')] !== 1) return 'rd_closed not set after the $D5DF write';
			if (wdcheck && (!wd.timer.enable || wd.scratchData[0] !== 0xa8d1a002))
				return `after the $D5DF write the watchdog is ${wd.timer.enable ? 'armed' : 'off'}, scratch 0 = $${wd.scratchData[0].toString(16)}: want armed, $a8d1a002`;
			if (mcu.sram[sym('rd_cmd')] !== cmd) return `rd_cmd $${mcu.sram[sym('rd_cmd')].toString(16)}, want $${cmd.toString(16)}`;
			for (let a = 0; a < 256; a++) {
				const v = mcu.sram[sym('cart_d5xx') + a];
				if (v !== d5[a]) return `cart_d5xx[$${a.toString(16)}] $${v.toString(16)}, want $${d5[a].toString(16)}`;
			}
			return null;
		});
		// ... and core 1 has left the bus: nothing is answered any more
		for (let i = 0; i < 60; i++) {
			const r = rnd() % 3, o = rnd() & 0x1fff;
			if (r === 0) s5(o, null); else if (r === 1) cctlR(o & 0xff); else cctlW(o & 0xff, rnd() & 0xff);
		}
		act(((f, m) => () => {
			const gf = mcu.sramView.getUint32(sym('rd_frames'), true), gm = mcu.sramView.getInt32(sym('rd_moves'), true);
			return gf === f && gm === m ? null : `after the end: rd_frames ${gf}, rd_moves ${gm}, want ${f}, ${m}`;
		})(frames, moves));
	} else throw new Error(`no model for ${name}`);
	// cardreads: then reads at $8000-$9FFF that a RAM card answers (a 48K
	// machine): a loop that drives them fails the run. The control for the
	// "never drive where a RAM card answers" check
	if (opts.includes('cardreads')) for (let i = 0; i < 8; i++) { ram('r', 0x0600 + i); add({ addr: 0x8000 | (rnd() & 0x1fff), region: 's4', rw: 1, bus: rnd() & 0xff }); }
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
// A cartridge image is what its bytes say (bigcart.h; docs/superpowers/specs/2026-12-18-cart-type-pick-design.md).
// One without a CAR header: OPEN_ITEM answers 9 and lists the types of its size this machine serves, in the folder's
// place: the guess first (the first type whose start block the file has, startIn; with none "Atari 2600" leads, then BC_GUESS,
// the spec's, by K, as its group's row), the rest in the order of bigcart.h's table (v0.3.25: the most common first)
// (BC_TYPES: each row's CAR number, size, whether it shows $8000-$9FFF (bc_lo), its group's row (as, v0.3.9: the row
// listed and served in its place), name), each row as its group's, each once. Left out: what shows $8000-$9FFF on an
// 800 with a right slot cartridge; Right slot 8K and 4K (21, 59) on an XL/XE (the group's row's refusal). Controls:
// pickcar, the CAR numbers' order expected; nostart, the size's guess expected first whatever the bytes; pickall, nothing left out. The menu's lines
// (v0.3.10, bigcart_lines): each group's members, each on its own line by its own name, in the table's order; then, up to 512K,
// "Atari 2600", nestest's to pick
const BC_H = readFileSync(new URL('../../source/Pico VSCode Project/a8_pico_cart/bigcart.h', import.meta.url), 'latin1');
const VCS_LINE = { name: 'Atari 2600' };
const BC_TYPES = (() => {
	return [...BC_H.split('bigcart_types[] = {')[1].split('\n};')[0].matchAll(/^\s*\{\s*(\d+),([^\n]*)\}/gm)].map((m) => {
		const k = m[2].match(/BC_(?:K8|K16|XEGS)\((\d+)\)/), x = m[2].match(/^\s*\w+,\s*\w+,\s*(\d+),\s*(\d+),/), as = m[2].match(/\.as = (\d+)/), nm = m[2].match(/\.name = "([^"]*)"/);
		return { type: Number(m[1]), size: k ? k[1] * 1024 : Number(x[2]), lo: /BC_K16\(|BC_XEGS\(|BC_LBB|BC_LLO/.test(m[2]), as: as ? Number(as[1]) : 0, name: nm && nm[1] };
	});
})();
const BC_GUESS = { 2: 57, 4: 58, 8: 1, 16: 2, 32: 12, 40: 18, 64: 8, 128: 14, 256: 23, 512: 24, 1024: 42, 2048: 64, 4096: 63 };
const bcGroup = (t) => (t && t.as ? BC_TYPES.find((x) => x.type === t.as) : t);
const bcGuess = (k) => (bcGroup(BC_TYPES.find((t) => t.type === BC_GUESS[k])) || { type: 0 }).type;	// (0: no type that size)
// flashfs-pick.img (run_tests.sh), as the menu lists it (sorted by name)
const PICK_NAMES = ['H33.ROM', 'H45.BIN', 'R002.BIN', 'R003.ROM', 'R008.BIN', 'R016.CAR', 'R040.ROM', 'R256.ROM', 'W016.CAR', 'W064.ROM'];
const bigPat = (p) => (((p * 131) ^ ((p >> 9) * 29) ^ ((p >> 13) * 7)) + 0x35) & 0xff;	// (the made-up files' bytes, run_tests.sh's pat)
const R008 = { 0x1ffc: 0, 0x1ffe: 0x10, 0x1fff: 0x80 };
// The six bytes the Atari's OS reads at power-on at $BFFA (a right slot's image: $9FFA), where a group's row has them in its file, by hand; are they a
// start: 0 at $BFFC, the init address, and with $BFFD's D2 the run address, in what the type shows (at: the file's byte at a place)
const startAt = (t) => ([15, 44].includes(t.type) ? 4090 : t.type === 63 ? 254 * 16384 + 16378 : [26, 27, 28, 29, 30, 31, 32, 40, 54, 55, 56, 61, 64].includes(t.type) ? 16378
	: t.size < 8192 || [3, 45, 18, 33, 34, 35, 36, 37, 38, 42].includes(t.type) ? t.size - 6 : 8186);
const startIn = (t, at) => {
	const b = [0, 1, 2, 3, 4, 5].map((i) => at(startAt(t) + i)), shown = (i) => { const a = b[i] | b[i + 1] << 8; return a >= (t.lo ? 0x8000 : 0xa000) && a < ([53, 59].includes(t.type) ? 0xa000 : 0xc000); };
	return !b[2] && shown(4) && (!(b[3] & 4) || shown(0));
};
const pickCands = (size, at) => {
	const ok = (t) => opts.includes('pickall') || !(rightSlot && mode !== 'xl' && t.lo) && !(mode === 'xl' && (t.type === 21 || t.type === 59));
	const g = BC_TYPES.find((t) => t.type === bcGuess(size >> 10) && ok(t)), sized = BC_TYPES.filter((t) => t.size === size);
	if (opts.includes('pickcar')) sized.sort((a, b) => a.type - b.type);
	const l = [...new Set([...(g ? [g] : []), ...sized.map(bcGroup).filter(ok)])];
	const i = opts.includes('nostart') ? 0 : l.findIndex((t) => startIn(t, at));
	if (i > 0) l.unshift(...l.splice(i, 1));
	l.vcs = i < 0 && size <= 524288;	// (no start block: "Atari 2600" the first line)
	return l;
};
const pickLines = (cands) => [...(cands.vcs ? [VCS_LINE] : []), ...cands.flatMap((g) => BC_TYPES.filter((t) => bcGroup(t) === g)), ...(!cands.vcs && cands[0].size <= 524288 ? [VCS_LINE] : [])];
const pickLine = (cands, type) => pickLines(cands).findIndex((t) => bcGroup(t).type === type);	// a group's first line: OPEN_ITEM's n
// ... that list, after the OPEN_ITEM just sent: 9, its lines' count, the menu's back_ok 1; each line as GET_DIR_ENTRY
// gives it ($D501 1 on a group's line after its first, the menu's bar over them; the type's name, no margin); no whole
// name to scroll (GET_LONG_NAME 0); ADD_DRIVE takes none of them (drives: how many the drive list has). nolist: a
// control, the image expected to open at once; pickmark: a control, every $D501 expected 0
const pickList = (list, what, drives = 0) => {
	const rd = (a, expect, w) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what: `${what}: ${w}` });
	const cmdN = (cmd, n) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, 4000); };
	if (opts.includes('nolist')) return rd(0x01, 1, 'OPEN_ITEM: opened at once (a control)');
	const lines = pickLines(list);
	rd(0x01, 9, 'OPEN_ITEM answers the type list'); rd(0x02, lines.length, 'its lines'); rd(0x03, 1, 'back_ok');
	lines.forEach((t, i) => {
		cmdN(0x02, i);
		const mark = i && !opts.includes('pickmark') && bcGroup(t) === bcGroup(lines[i - 1]) ? 1 : 0;
		rd(0x01, mark, `row ${i}: ${mark ? "the line above's group" : "a group's first line"}`);
		[...t.name + '\0'].forEach((ch, j) => rd(0x02 + j, ch.charCodeAt(0), `row ${i}: "${t.name}"[${j}]`));
		rd(MARGIN, 0, `row ${i}: no margin`);
	});
	cmdN(0x06, 0); rd(0x01, 0, 'GET_LONG_NAME: nothing to scroll');
	cmdN(0x07, 0); rd(0x01, 0, 'ADD_DRIVE: nothing added'); rd(0x02, drives, 'ADD_DRIVE: the drives');
};
if (dirOpt && !engine) {
	// (dirtest=N:NAME:I: entry I's name, not the first's: flashfs-pick.img's H45.BIN, a .BIN the menu lists)
	const [count, first, at = 0] = dirOpt.slice(8).split(':');
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	command(0x01);	// CART_CMD_READ_CUR_DIR
	add({ addr: 0xd501, region: 'cctl', rw: 1, expect: 0, what: 'READ_CUR_DIR status' });
	add({ addr: 0xd502, region: 'cctl', rw: 1, expect: Number(count), what: 'READ_CUR_DIR entries' });
	add({ addr: 0xd500, region: 'cctl', rw: 0, data: Number(at) });
	command(0x02, 4000);	// CART_CMD_GET_DIR_ENTRY I
	add({ addr: 0xd501, region: 'cctl', rw: 1, expect: 0, what: `entry ${at} is a file` });
	[...first].forEach((ch, i) => add({ addr: 0xd502 + i, region: 'cctl', rw: 1, expect: ch.charCodeAt(0), what: `entry ${at} name[${i}]` }));
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}

/*
 bannertest: the menu's banner as the menu asks for it at its start
 (CART_CMD_BANNER, $0E: A8PicoCart.asm banner_load), chunk after chunk: each
 one's length at $D501, its address less 1 at $D502, its bytes from $D504,
 against banner.h with version.inc's version drawn in (as banner.c), then a
 length of 0 after the last. bannertest=ctl expects one byte wrong (a
 control: it must fail).
*/
const bannerOpt = opts.find((x) => x === 'bannertest' || x === 'bannertest=ctl');
if (bannerOpt && !engine) {
	const h = readFileSync(new URL('../../source/Pico VSCode Project/a8_pico_cart/banner.h', import.meta.url), 'utf8');
	const def = (n) => Number(h.match(new RegExp(`#define ${n}\\s+(\\w+)`))[1]);
	const blob = [...h.split('banner_bin[BANNER_LEN]')[1].matchAll(/0x([0-9a-f]{2})/g)].map((m) => parseInt(m[1], 16));
	const font = h.match(/BANNER_GLYPHS\s+"([^"]*)"/)[1];
	const glyphs = [...h.matchAll(/\{ (\d+, 0x[^}]*) \}/g)].map((m) => m[1].split(', ').map(Number));
	const ver = readFileSync(new URL('../../source/Atari Boot ROM/version.inc', import.meta.url), 'utf8').match(/\.byte "\s*(v[^"]*)"/)[1];
	const x0 = def('BANNER_VER_X'), w = def('BANNER_VER_W'), val = def('BANNER_VER_VALUE'), base = def('BANNER_ADDR');
	for (let y = 0; y < 5; y++) {
		let x = x0;
		for (const c of ver.toUpperCase()) {
			const k = font.indexOf(c);
			if (k < 0) continue;
			const f = glyphs[k];
			for (let i = 0; i < f[0]; i++, x++)
				if ((f[1 + y] >> (f[0] - 1 - i)) & 1 && x < x0 + w) blob[y * 40 + (x >> 2)] |= val << (6 - 2 * (x & 3));
			x++;
		}
	}
	if (bannerOpt === 'bannertest=ctl') blob[100] ^= 1;
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	for (let n = 0, at = 0; ; n++) {
		const len = Math.min(216, blob.length - at);
		add({ addr: 0xd500, region: 'cctl', rw: 0, data: n });
		command(0x0e, 4000);
		add({ addr: 0xd501, region: 'cctl', rw: 1, expect: len, what: `banner chunk ${n}: its length` });
		if (!len) break;
		add({ addr: 0xd502, region: 'cctl', rw: 1, expect: (base + at - 1) & 0xff, what: `banner chunk ${n}: its address` });
		add({ addr: 0xd503, region: 'cctl', rw: 1, expect: (base + at - 1) >> 8, what: `banner chunk ${n}: its address` });
		for (let i = 0; i < len; i++) add({ addr: 0xd504 + i, region: 'cctl', rw: 1, expect: blob[at + i], what: `banner byte $${(base + at + i).toString(16)}` });
		at += len;
	}
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}

/*
 drivetest — with fs= (run_tests.sh's image: LONG_NAME and SHORT.ATR are its
 entries 3 and 4), the menu's commands for names and drives against the real
 file system: GET_DIR_ENTRY's short name and margin ($D528), GET_LONG_NAME
 ($06), ADD_DRIVE ($07), REMOVE_DRIVE ($08), and MOUNT_ATR_400 ($24) with the
 drive list and without (num_drives and mountedATRs' paths, in the
 firmware's RAM). Then the BASIC switch (BASIC, $09: $D500 = 1 switches it
 over, 0 asks; kept through directory reads), and X=Boot (NO_CART, $FE):
 the cart answers 3 (ATR mode follows) with no drive mounted.
 activate=on|off: then the printer switch so, RETURN on SHORT.ATR (the one
 image as D1:) and ACTIVATE_CART ($FF): ATR mode, where the firmware
 patches the trap's operands in atr_win before core 1 serves it
 (atr400_run). pdrv must be 1, and pprn $40 with the printer on, $FF with
 it off. No core 1 runs here (only bigcart= runs one), so this reads atr_win in the Pico's RAM
 (the offsets from the boot ROM's routines' table, as the firmware takes
 them), and nothing serves the bus after ACTIVATE.
*/
const LONG_NAME = 'Long name test disk - a name over 31 characters - Disk 1.atr';
const LONG_LISTED = 'Long name test disk - a name~k 1.atr';	// as the list has it: 36 characters (menu_short_name)
const MARGIN = 0x28;	// GET_DIR_ENTRY: the 3 characters left of the name (MENU_MARGIN_OFFSET)
// MOUNT_ATR_400's work, in the firmware's RAM: num_drives, and each
// mountedATRs entry's file (its first field: a pointer to the path, which is
// the drive list's or OPEN_ITEM's). The entries are in cart_ram at 18,380
// (arena.h's AR_ATRS, above the menu's list), 60 bytes a disk (MountedATR: the
// path's pointer, the geometry, the FIL of 40 with FF_FS_TINY, two flags)
const mountedProblem = (paths) => {
	const n = readRam32(symbolAt('num_drives'));
	if (n !== paths.length) return `num_drives ${n}, want ${paths.length}`;
	for (let i = 0; i < paths.length; i++) {
		const ptr = readRam32(symbolAt('cart_ram') + 18380 + i * 60);
		if (ptr < 0x20000000 || ptr >= 0x20042000) return `disk ${i + 1}: its path is at $${ptr.toString(16)}, not in RAM`;
		let p = '';
		for (let k = ptr - 0x20000000; mcu.sram[k]; k++) p += String.fromCharCode(mcu.sram[k]);
		if (p !== paths[i]) return `disk ${i + 1} is "${p}", want "${paths[i]}"`;
	}
	return null;
};
let sioFifoReads = 0;	// (activate=: see there)
/*
 searchtest (fs=flashfs-s.img: ALPHA.CAR, GAMES/ with PACMAN.CAR, DISK1.ATR and LONG_NAME): SEARCH ($05, the text at
 $D500) "disk" from the root: two results, both in /GAMES (a result names its folder by its offset in search_dirs,
 the RAM design's step 1): DISK1.ATR first (the name starts with it), then LONG_NAME's short form; GET_LONG_NAME 1
 reads the whole name in /GAMES; RETURN on it with an empty drive list mounts /GAMES/LONGNA~1.ATR (OPEN_ITEM's path);
 ADD_DRIVE 0 puts /GAMES/DISK1.ATR in the list ("D1:" by its name). SEARCH "zzz": none. searchtest=ctl: a control,
 the long name expected missing (as if looked for in the root)
*/
const searchOpt = opts.find((x) => x === 'searchtest' || x === 'searchtest=ctl');
if (searchOpt && !engine) {
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	const cmdN = (cmd, n, polls = 4000) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, polls); };
	const search = (s, count, what) => {
		[...s + '\0'].forEach((ch, i) => add({ addr: 0xd500 + i, region: 'cctl', rw: 0, data: ch.charCodeAt(0) }));
		command(0x05, 40000);
		rd(0x01, 0, `${what}: SEARCH status`);
		rd(0x02, count, `${what}: results`);
	};
	const entry = (n, name, margin, what) => {
		cmdN(0x02, n);
		text(0x02, name + '\0', `${what}: name`);
		text(MARGIN, margin + '\0', `${what}: margin`);
	};
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	command(0x01);
	rd(0x01, 0, 'READ_CUR_DIR status');
	rd(0x02, 2, 'READ_CUR_DIR entries (GAMES, ALPHA.CAR)');
	search('disk', 2, '"disk"');
	entry(0, 'DISK1.ATR', '', 'result 0');
	entry(1, LONG_LISTED, '', 'result 1');
	cmdN(0x06, 1, 40000);
	if (searchOpt === 'searchtest=ctl') rd(0x01, 0, 'GET_LONG_NAME 1: none (a control)');
	else { rd(0x01, LONG_NAME.length, 'GET_LONG_NAME 1: length'); text(0x02, LONG_NAME + '\0', 'GET_LONG_NAME 1: name'); }
	cmdN(0x00, 1, 4000);
	rd(0x01, 3, 'OPEN_ITEM 1: a disk image');
	command(0x24);
	rd(0x01, 0, 'MOUNT_ATR_400 status');
	add({ addr: 0x0600, region: 'ram', rw: 1, action: () => mountedProblem(['/GAMES/LONGNA~1.ATR']) });
	search('disk', 2, '"disk" again');
	cmdN(0x07, 0);
	rd(0x01, 1, 'ADD_DRIVE 0: list changed');
	rd(0x02, 1, 'ADD_DRIVE 0: drives');
	entry(0, 'DISK1.ATR', 'D1:', 'result 0 in the list');
	cmdN(0x00, 0, 4000);
	rd(0x01, 3, 'OPEN_ITEM 0: a disk image');
	command(0x24);
	rd(0x01, 0, 'MOUNT_ATR_400 (the list) status');
	add({ addr: 0x0600, region: 'ram', rw: 1, action: () => mountedProblem(['/GAMES/DISK1.ATR']) });
	search('zzz', 0, '"zzz"');
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}
if (opts.includes('drivetest') && !engine) {
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	const cmdN = (cmd, n, polls = 4000) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, polls); };
	const entry = (n, name, margin, what) => {
		cmdN(0x02, n);
		rd(0x01, 0, `${what}: a file`);
		text(0x02, name + '\0', `${what}: name`);
		text(MARGIN, margin + '\0', `${what}: margin`);
	};
	const drive = (cmd, n, changed, count, what) => {
		cmdN(cmd, n);
		rd(0x01, changed, `${what}: list changed`);
		rd(0x02, count, `${what}: drives`);
	};
	const mounted = (paths) => add({ addr: 0x0600, region: 'ram', rw: 1, action: () => mountedProblem(paths) });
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
	// names: 36 characters with the extension; the whole name on request
	entry(3, LONG_LISTED, '', 'entry 3');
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
	entry(3, LONG_LISTED, 'D1:', 'entry 3 in the list');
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
	entry(3, LONG_LISTED, '', 'entry 3 removed');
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
	// the printer switch: on at power-on, kept by the cart
	const printer = (n, on, what) => { cmdN(0x0c, n); rd(0x01, on, what); };
	printer(0, 1, 'PRINTER asked: on at power-on');
	// X=Boot: ATR mode with no drives
	command(0xfe, 40000);
	rd(0x01, 3, 'NO_CART: ATR mode follows');
	mounted([]);
	printer(1, 0, 'PRINTER switched over: off');
	printer(0, 0, 'PRINTER asked: still off');
	printer(2, 0, 'PRINTER with another parameter: left as it is');
	basic(0, 1, 'BASIC asked: the printer switch didn\'t change it');
	// X=Boot with the printer off and no BASIC image (BASIC is on, but
	// /BASIC-ROM is empty): nothing for the cart to do on a 400/800, so it
	// goes off (answer 0); on an XL/XE it stays (its own BASIC)
	command(0xfe, 40000);
	rd(0x01, mode === 'xl' ? 3 : 0, mode === 'xl' ? 'NO_CART, printer off, XL/XE: ATR mode follows' : 'NO_CART, printer off, 400/800: the cart goes off');
	printer(1, 1, 'PRINTER switched over: on');
	command(0xfe, 40000);
	rd(0x01, 3, 'NO_CART, printer on again: ATR mode follows');
	mounted([]);
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	const actOpt = (opts.find((x) => x.startsWith('activate=')) || '').slice(9);
	if (actOpt) {
		if (actOpt !== 'on' && actOpt !== 'off') throw new Error('activate=on|off');
		// after ACTIVATE core 0 waits in multicore_launch_core1 for a core 1
		// that doesn't run here (WFE). (rp2040js without a core 1 had no FIFO
		// and warned at each read of it, millions: those warnings are
		// counted, not printed)
		const warn = console.warn;
		console.warn = (...a) => {
			if (typeof a[0] === 'string' && a[0].startsWith('Read from invalid SIO address')) sioFifoReads++;
			else warn(...a);
		};
		if (actOpt === 'off') printer(1, 0, 'PRINTER switched over: off, for ATR mode');
		mount(4, ['/SHORT.ATR'], 'the image for ATR mode');
		add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0xff });	// ACTIVATE_CART: the menu is gone
		for (let i = 0; i < 20000; i++) add({ addr: 0x0600, region: 'ram', rw: 1 });
		add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
			const rom = symbolAt('boot_rom') - 0x20000000, win = symbolAt('atr_win') - 0x20000000;
			const pdrv = mcu.sram[rom + 0x1d04], pprn = mcu.sram[rom + 0x1d05];	// (ATR_TPL_ROM_OFFSET; atr_tpl.h)
			const h = (v) => '$' + v.toString(16).toUpperCase().padStart(2, '0');
			// the ROM's own window: CMP #$40 at pprn, CMP #1 at pdrv (the offsets are right)
			if (mcu.sram[rom + 0x1e00 + pprn - 1] !== 0xc9 || mcu.sram[rom + 0x1e00 + pprn] !== 0x40 || mcu.sram[rom + 0x1e00 + pdrv - 1] !== 0xc9)
				return `the boot ROM's window has no CMP at pprn (${h(pprn)}) or pdrv (${h(pdrv)})`;
			const want = actOpt === 'on' ? 0x40 : 0xff;
			if (mcu.sram[win + pprn] !== want) return `ATR mode, printer ${actOpt}: pprn's operand ($D5${h(pprn).slice(1)}) is ${h(mcu.sram[win + pprn])}, want ${h(want)}`;
			if (mcu.sram[win + pdrv] !== 1) return `ATR mode: pdrv's operand ($D5${h(pdrv).slice(1)}) is ${h(mcu.sram[win + pdrv])}, want $01`;
			// (core 1's entry, atr400_core1, and its loops: the disks' set in the run slot, loaded by MOUNT_ATR_400 or NO_CART)
			if (!setIn(ramFn('atr400_core1').set)) return 'ATR mode: the disks\' set (atr400_core1, core 1\'s entry) is not the one in the run slot';
			return null;
		} });
	}
}

/*
 readertest - with fs=flashfs-t.img (run_tests.sh: ALPHA.CAR and NOTES.TXT)
 and page=reader-page.bin (the page reader.c gives for that file, made on
 the PC by tests/test_reader): the menu lists the text file, and OPEN_ITEM
 on it must leave that page, byte for byte, in the firmware's copy of the
 menu's ROM ($B400: boot_rom + $1400), with the answer 7 in the window:
 the file read through FatFs and the flash layer and wrapped by the ARM
 build. The answer itself comes from core 1 (emulate_reader), which
 doesn't run here (only bigcart= runs a core 1): nothing serves the bus after the command, as after
 ACTIVATE above, and the page and the window are read from the Pico's RAM.
 The directory list must still be in cart_ram (the reader keeps its state
 above it). And with the file open nothing may reboot the Pico: the
 watchdog must be off and diag_in_menu clear.
*/
const pageOpt = opts.find((x) => x.startsWith('page='));
if (opts.includes('readertest') && !engine) {
	if (!pageOpt || !fsOpt) throw new Error('readertest needs fs= and page=');
	const page = readFileSync(pageOpt.slice(5));
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	command(0x01);	// READ_CUR_DIR
	rd(0x01, 0, 'READ_CUR_DIR status');
	rd(0x02, 2, 'READ_CUR_DIR entries: the cartridge and the text file');
	add({ addr: 0xd500, region: 'cctl', rw: 0, data: 1 });
	command(0x02, 4000);	// GET_DIR_ENTRY 1
	rd(0x01, 0, 'entry 1 is a file');
	text(0x02, 'NOTES.TXT\0', 'entry 1 name');
	const warn = console.warn;	// (as for activate=: core 0 waits for a core 1 that isn't there)
	console.warn = (...a) => {
		if (typeof a[0] === 'string' && a[0].startsWith('Read from invalid SIO address')) sioFifoReads++;
		else warn(...a);
	};
	add({ addr: 0xd500, region: 'cctl', rw: 0, data: 1 });
	add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0x00 });	// OPEN_ITEM 1
	for (let i = 0; i < 40000; i++) add({ addr: 0x0600, region: 'ram', rw: 1 });
	add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
		const romAt = symbolAt('boot_rom') - 0x20000000, win = symbolAt('cart_d5xx') - 0x20000000, cram = symbolAt('cart_ram') - 0x20000000;
		const h = (v) => '$' + v.toString(16).toUpperCase().padStart(2, '0');
		if (mcu.sram[win + 1] !== 7) return `OPEN_ITEM on the text file answered ${h(mcu.sram[win + 1])} in $D501, want $07`;
		// with the file open the 6502 runs from the cart's ROM: nothing may
		// reboot the Pico (it would take the ROM away): the command watchdog
		// off, and a fault not a reboot (diag_in_menu)
		if (mcu.peripherals[0x40058].timer.enable) return 'the watchdog is armed with the text file open';
		if (mcu.sram[symbolAt('diag_in_menu') - 0x20000000] !== 0) return 'diag_in_menu is set with the text file open: a fault would reboot the Pico';
		for (let i = 0; i < page.length; i++)
			if (mcu.sram[romAt + 0x1400 + i] !== page[i])
				return `the page at row ${Math.floor(i / 40)}, column ${i % 40} has ${h(mcu.sram[romAt + 0x1400 + i])}, want ${h(page[i])}`;
		// the menu's ROM around the page is as it was
		for (const o of [0x13ff, 0x17c0, 0x17c1, 0x1cff])
			if (mcu.sram[romAt + o] !== rom[o]) return `the menu's ROM at ${h(o >> 8)}${h(o & 0xff).slice(1)} changed`;
		// the directory list is still there: entry 1's 8.3 name (DIR_ENTRY: 54 bytes, the name from byte 1: v0.3.11)
		const name = String.fromCharCode(...mcu.sram.subarray(cram + 54 + 1, cram + 54 + 10));
		if (name !== 'NOTES.TXT') return `the directory list's entry 1 is "${name}" after the file was opened`;
		return null;
	} });
}

/*
 nestest (fs=flashfs-n.img, run_tests.sh's made-up files, no game of anyone's): the consoles' games in the menu. Listed, seventeen
 entries: GAME.NES and tiny.nes (iNES files of a 16K program and 8K of graphics), GAME.GB and GAME.GBC (32K, a Game Boy's
 header), GAME.A26 (4K), GAME.SMS (32K without a header: by its name alone), a bad one of each, GAME.ROM and GAME.BIN (8K without a header), GAME12.ROM (12K), NES.BIN, GB.ROM and SMS.BIN
 (a NES, a Game Boy and a Master System game by their headers alone: 6 at once); not GAME.FDS or GAME.NSF. Then
 OPEN_ITEM on each, the folder read again before it as the menu does (a session's open takes cart_ram, the list's place, even
 when the core then refuses the file): a good one answers 6, the video's launch (game_open: its sectors found, its core opened
 on them), a bad one 4 with its core's message, nothing started. The ROM and the BIN 9, the Atari loader's type list, its line "Atari 2600" 6; the 12K,
 a size no Atari cartridge has, 6 at once. A 2600's plays on the board the core finds (its state's first byte), nothing asked (the user, 2026-12-23).
 nestest=ctl: a control, the FDS expected listed (eighteen entries); nestest=board: a control, the A26's board expected CommaVid's
*/
const nesOpt = opts.find((x) => /^nestest(=ctl|=board)?$/.test(x));
if (nesOpt && !engine) {
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	const cmdN = (cmd, n, polls = 4000) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, polls); };
	// (the board by hand, vcs.h's K_*: 4K, F8, FA)
	const items = [['BAD.A26', 4, "Not a 2600 cartridge's size"], ['BAD.GB', 4, 'GB: bad header checksum'], ['BAD.GBC', 4, 'GB: for Game Boy Color only'],
		['BAD.NES', 4, 'Not an iNES file'], ['BAD.SMS', 4, "SMS: not a cartridge's size"], ['GAME.A26', 6, , nesOpt === 'nestest=board' ? 14 : 1], ['GAME.BIN', 9, , 2], ['GAME.GB', 6], ['GAME.GBC', 6], ['GAME.NES', 6], ['GAME.ROM', 9, , 2],
		['GAME.SMS', 6], ['GAME12.ROM', 6, , 5], ['GB.ROM', 6], ['NES.BIN', 6], ['SMS.BIN', 6], ['tiny.nes', 6]];
	const kind = () => mcu.sram[symbolAt('cart_ram') - 0x20000000 + 44352];	// (arena.h's AR_NES_HEAP: the core's state, the board its first byte)
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	items.forEach(([name, answer, message, board], n) => {
		command(0x01, 8000);
		rd(0x01, 0, `before ${name}: READ_CUR_DIR status`);
		rd(0x02, items.length + (nesOpt === 'nestest=ctl'), `before ${name}: entries, ${items.map((x) => x[0]).join(' ')}`);
		cmdN(0x02, n);
		rd(0x01, 0, `entry ${n}: a file`);
		text(0x02, name + '\0', `entry ${n}: name`);
		cmdN(0x00, n, 100000);
		rd(0x01, answer, `OPEN_ITEM on ${name}: ${{ 4: 'an error', 6: 'the launch', 9: 'a type list' }[answer]}`);
		if (message) text(0x02, message + '\0', `${name}'s message`);
		if (answer === 9) { const l = pickCands(8192, bigPat); pickList(l, name); cmdN(0x00, pickLines(l).indexOf(VCS_LINE), 100000); rd(0x01, 6, `${name} as a 2600's: the launch`); }		// (8K: nine boards' byte patterns looked for)
		if (board) add({ addr: 0x0600, region: 'ram', rw: 1, action: () => (kind() === board ? null : `${name}: the core's board is ${kind()}, want ${board}`) });
	});
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}

/*
 rtest=NAME � Remember (remember.h), with fs=: a record (or two) placed in
 its flash sectors at $0FE000 and $0FF000 before the firmware starts, then
 the menu's commands: REMEMBER ($0A: $D500 = 1 switches it over, 0 asks;
 $D501 bit 0 Remember, bit 1 BASIC, bit 2 auto-start pending with the item's
 name at $D502, bit 3 the printer switch) and RESUME ($0B: starts it,
 answering as OPEN_ITEM, or 5 for X=Boot).
   cart, xex, disks, xboot (with reset=por): the record's item must be
     pending, once, and RESUME start it: the cartridge's or the XEX loader's
     bytes on the bus after ACTIVATE_CART, the drive list mounted, NO_CART
     answering 3. Nothing may be written (the state is the one in flash).
     cart has a newer record cut short in the other sector, xex an older
     valid one: the right one must win.
   tape (reset=por, fs=flashfs-f.img): TAPE.CAS remembered: RESUME answers 8,
     and after ACTIVATE the ATR mode's window starts with the tape's piece.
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
   pickwrite (reset=run, flash erased, fs=flashfs-pick.img): Remember on,
     then R008.BIN, 8K without a header: the type list; the type picked is
     in the record's byte 15 (the same one again: nothing written; another,
     the guess: a change); then H45.BIN, whose CAR header says its type: 0
     there. pickrec=N: a control, N expected there after each pick.
   printer (flash erased): the printer switch (PRINTER, $0C: $D500 = 1
     switches it over, 0 asks; $D501 = 1 if on). It starts as prnkeep= has
     it in RAM (above) unless the reset is a power-on, else on; REMEMBER's
     bit 3 follows it; nothing is written with Remember off; with Remember
     on each change is written, off as the record's flags bit 2. X=Boot
     with it off answers 0 on a 400/800 (the cart goes off: no BASIC image
     here), 3 on an XL/XE. At the end the switch is in RAM for the next
     start. want=on|off: what it must start as.
   prnrec (reset=por or wd): Remember on in flash with the printer off: the
     switch starts off, with nothing written.
   prnbutton (reset=run): the cart's button with that record: Remember is
     forgotten (the record struck out before the menu sends anything), the
     printer switch isn't: it is what RAM kept (prnkeep=), and without that
     what the record had (off: main() keeps it in RAM before it strikes the
     record out).
     R then writes a record with the printer as it is.
 rp2040js can't write flash, so the simulation stands in for the firmware's
 flash_remember_write(sector, record): it puts the record in the flash
 image, as erase and program would, and says it read back (the first time
 in "write": that it didn't, and the firmware must write it again); and for
 flash_remember_strike(sector, page): the page's zero bits are cleared in
 the image, as a program without an erase would.
*/
const rOpt = opts.find((x) => x.startsWith('rtest='));
const rWrites = [];	// [sector, the 3072 bytes]
const rStrikes = [];	// the sectors struck out, in order
let rCalls = 0, rFailFirst = false;
const R_BASE = 0xfe000, R_SECTOR = 4096, R_SIZE = 2836, R_PROGRAM = 3072;
const R_V1_SIZE = 1300;	// version 1, from before the ten-disk list: 4 paths
const rOld = opts.includes('v1');	// the records placed in flash are version 1
const crc32 = (bytes) => {
	let c = 0xffffffff;
	for (const b of bytes) { c ^= b; for (let i = 0; i < 8; i++) c = (c >>> 1) ^ (c & 1 ? 0xedb88320 : 0); }
	return ~c >>> 0;
};
// the record, as remember.h has it (version 2; or 1)
const rRecord = ({ on = true, basic = false, printer = true, bank3Off = false, bank3Old = false, kind = 0, item = '', drives = [], carType = 0 }, seq, version = 2) => {
	const r = new Uint8Array(R_PROGRAM).fill(0xff), size = version === 1 ? R_V1_SIZE : R_SIZE;
	if (drives.length > (version === 1 ? 4 : 10)) throw new Error('too many drives for a version ' + version + ' record');
	r.fill(0, 0, size);
	const v = new DataView(r.buffer);
	r.set([...'A8RM'].map((c) => c.charCodeAt(0)), 0);
	v.setUint16(4, version, true); v.setUint16(6, size, true); v.setUint32(8, seq, true);
	r[12] = (on ? 1 : 0) | (basic ? 2 : 0) | (printer ? 0 : 4) | (bank3Old ? 8 : 0) | (bank3Off ? 16 : 0); r[13] = kind; r[14] = drives.length;	// (bit 2: the printer is OFF; bit 3 bank 3 on in the bank3 builds up to 1c9f8aa, ignored now; bit 4 bank 3 switched off with K)
	r[15] = carType;	// (the type picked from the list for an image without a header: a cartridge's alone; 0 none)
	r.set([...item].map((c) => c.charCodeAt(0)), 16);
	drives.forEach((d, i) => r.set([...d].map((c) => c.charCodeAt(0)), 272 + 256 * i));
	v.setUint32(size - 4, crc32(r.subarray(0, size - 4)), true);
	return r;
};
const rParse = (r) => {
	const v = new DataView(r.buffer, r.byteOffset), str = (at) => { let t = ''; for (let k = at; r[k]; k++) t += String.fromCharCode(r[k]); return t; };
	const version = v.getUint16(4, true), size = version === 1 ? R_V1_SIZE : R_SIZE;
	if (String.fromCharCode(...r.subarray(0, 4)) !== 'A8RM' || (version !== 1 && version !== 2) || v.getUint16(6, true) !== size
		|| v.getUint32(size - 4, true) !== crc32(r.subarray(0, size - 4))) return null;
	return { seq: v.getUint32(8, true), on: !!(r[12] & 1), basic: !!(r[12] & 2), printer: !(r[12] & 4), bank3Off: !!(r[12] & 16), kind: r[13], item: str(16), drives: Array.from({ length: r[14] }, (_, i) => str(272 + 256 * i)), carType: r[15] };
};
const K_NOTHING = 0, K_NO_CART = 1, K_CART = 2, K_XEX = 3, K_DISKS = 4;
// b3rem=on|off|old|k (b3launch, below): Remember's record, in place before
// the cart starts: on, the XEX to start; bank 3 switched off with K in it
// (off), or not (on, k: the default), or a record of the bank3 builds up to
// 1c9f8aa with their bank 3 "on" bit 3 (old: ignored now, so the default)
const b3remOpt = opts.find((x) => x.startsWith('b3rem='));
if (b3remOpt && !engine) mcu.flash.set(rRecord({ on: true, bank3Off: b3remOpt === 'b3rem=off', bank3Old: b3remOpt === 'b3rem=old', kind: K_XEX, item: '/GAMMA.XEX' }, 1), R_BASE);
if (rOpt && !engine) {
	const name = rOpt.slice(6);
	const place = (n, state, seq, cut = R_PROGRAM) => mcu.flash.set(rRecord(state, seq, rOld ? 1 : 2).subarray(0, cut), R_BASE + n * R_SECTOR);
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	const cmdN = (cmd, n, polls = 4000) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, polls); };
	const act = (fn) => add({ addr: 0x0600, region: 'ram', rw: 1, action: fn });
	const sramAt = (sym) => symbolAt(sym) - 0x20000000;
	// REMEMBER: bits (0-2; bit 3 is the printer switch: prn), and the name if pending
	const remember = (n, bits, title, what, prn = true) => {
		cmdN(0x0a, n, 40000);
		rd(0x01, bits | (prn ? 8 : 0), `${what}: $D501`);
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
		text(MARGIN, margin + '\0', `${what}: margin`);
	};
	const readDir = (count, what) => { command(0x01); rd(0x01, 0, `${what}: READ_CUR_DIR status`); rd(0x02, count, `${what}: entries`); };
	const mounted = (paths) => act(() => mountedProblem(paths));
	// the writes so far: their number, and the last one's sector and state
	const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
	const writes = (count, sector, state, what) => act(() => {
		if (rWrites.length !== count) return `${what}: ${rWrites.length} flash writes, want ${count}`;
		if (sector === undefined) return null;
		const [n, bytes] = rWrites[count - 1], got = rParse(bytes);
		if (n !== sector) return `${what}: sector ${n} written, want ${sector}`;
		const want = { seq: count, on: true, basic: false, printer: true, bank3Off: false, kind: K_NOTHING, item: '', drives: [], carType: 0, ...state };
		if (!got || !same(got, want)) return `${what}: wrote ${JSON.stringify(got)}, want ${JSON.stringify(want)}`;
		if (bytes[4] !== 2 || (bytes[6] | bytes[7] << 8) !== R_SIZE) return `${what}: wrote a version ${bytes[4]} record of ${bytes[6] | bytes[7] << 8} bytes, want version 2, ${R_SIZE}`;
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
	// (after "Starting " the name has 31 characters; in the list 34)
	const LONG_TITLE = 'Long name test disk - a~k 1.atr', LONG_SHORT = LONG_LISTED, LONG_PATH = '/LONGNA~1.ATR';
	const TEN = Array.from({ length: 10 }, (_, i) => `/DISK${String(i + 1).padStart(2, '0')}.ATR`);
	const TAGS = ['D1:', 'D2:', 'D3:', 'D4:', ' 5:', ' 6:', ' 7:', ' 8:', ' 9:', ' 0:'];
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
		{
			// the cartridge runs on the engine's two cores (bc800.S, both machines; bigcart= has a second core and
			// reads its bytes on the bus): here, that core 0 is at the engine's start with this file's view in the
			// shared pointer: its word 4 ($A000's first piece) names the file's first sector in flash, 16 bytes of header in
			for (let i = 0; i < 400; i++) add(idle(i));
			add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
				const pc = mcu.core.PC;
				// (no second core here: core 0 waits in bc8_enter for core 1's answer, the flash at the engine's divider)
				if (!inFn('bc8_enter', pc) && !inFn('bc_read', pc)) return `the remembered cartridge: core 0 isn't in the engine's start or its read loop (PC 0x${pc.toString(16)})`;
				const view = mcu.sramView.getUint32(0x41000, true), w0 = mcu.sramView.getUint32(view + 16 - 0x20000000, true);
				// (the power-on view is in the buffer, v0.2.17: the word names RAM)
				const at = (o) => ((w0 >>> 24) === 0x13 || (w0 >>> 24) === 0x10 ? mcu.flash[(w0 & 0xffffff) + o] : mcu.sramView.getUint8(w0 - 0x20000000 + o));
				for (let o = 0; o < 40; o++) if (at(o) !== 'A8PC'.charCodeAt(o % 5) && !(o % 5 === 4 && at(o) === 10)) return 'the view in the shared pointer is not the file of ALPHA.CAR';
				return null;
			} });
		}
	} else if (name === 'xex') {
		place(0, { kind: K_CART, item: '/ALPHA.CAR' }, 8);	// older
		place(1, { basic: true, kind: K_XEX, item: '/GAMMA.XEX' }, 9);
		remember(0, 7, 'GAMMA.XEX', 'asked after a power-on');
		cmdN(0x09, 0); rd(0x01, 1, 'the BASIC switch is on again');
		resume(2, 'an XEX');
		[300 & 0xff, 300 >> 8, 0, 0].forEach((b, i) => rd(2 + i, b, `RESUME: the XEX's size[${i}]`));	// (v0.3.14: the menu gives it to the loader)
		noWrites('an XEX started again');
		// ... and the loader gets the file: page 0 its first bytes, from flash (no size in front, v0.3.14)
		activate();
		[...'XEX\nXEX\n'].map((c) => c.charCodeAt(0)).forEach((b, i) => rd(i, b, `XEX loader byte ${i}`));
	} else if (name === 'tape') {
		place(0, { kind: K_XEX, item: '/TAPE.CAS' }, 3);
		remember(0, 5, 'TAPE.CAS', 'asked after a power-on');
		resume(8, 'a tape');
		noWrites('a tape started again');
		activate();
		for (let i = 0; i < 20000; i++) add(idle(i));
		act(() => { const w = sramAt('atr_win'), p = parseInt(romH.match(/TapeHeadAt 0x([0-9A-F]+)/)[1], 16), i = rom.slice(p, p + 16).findIndex((b, k) => mcu.sram[w + k] !== b); return i < 0 ? null : `the window's byte ${i} isn't TapeVbi's`; });
	} else if (name === 'disks') {
		place(0, { kind: K_DISKS, item: '/SHORT.ATR', drives: [LONG_PATH, '/SHORT.ATR'] }, 3);
		remember(0, 5, LONG_TITLE, 'asked after a power-on');	// D1:'s name, shortened to the row's rest
		resume(3, 'the drive list');
		command(0x24, 40000);
		rd(0x01, 0, 'MOUNT_ATR_400 status');
		mounted([LONG_PATH, '/SHORT.ATR']);
		noWrites('the drive list started again');
		readDir(5, 'after the mount');
		entry(3, LONG_SHORT, 'D1:', 'entry 3');
		entry(4, 'SHORT.ATR', 'D2:', 'entry 4');
	} else if (name === 'ten') {
		// (fs=flashfs-m.img: DISK01.ATR to DISK11.ATR) the whole list, ten
		// disks, back after a power-on and mounted: ten files open
		place(0, { kind: K_DISKS, item: TEN[6], drives: TEN }, 3);
		remember(0, 5, 'DISK01.ATR', 'asked after a power-on');
		resume(3, 'the drive list');
		command(0x24, 40000);
		rd(0x01, 0, 'MOUNT_ATR_400 status');
		mounted(TEN);
		noWrites('the drive list started again');
		readDir(11, 'after the mount');
		TAGS.forEach((tag, i) => entry(i, TEN[i].slice(1), tag, `entry ${i}`));
		entry(10, 'DISK11.ATR', '', 'entry 10: not in the list');
	} else if (name === 'tenwrite') {
		// (fs=flashfs-m.img, flash erased) Remember on, then '>' ten times:
		// each disk is written with the list so far, an eleventh isn't taken
		const add1 = (n, changed, count, what) => { cmdN(0x07, n, 40000); rd(0x01, changed, `${what}: list changed`); rd(0x02, count, `${what}: disks`); };
		remember(1, 1, '', 'R: on');
		writes(1, 0, {}, 'R: on');
		readDir(11, 'the root');
		for (let i = 0; i < 10; i++) {
			add1(i, 1, i + 1, `ADD_DRIVE ${i}`);
			if (i === 4 || i === 9) writes(i + 2, (i + 1) % 2, { drives: TEN.slice(0, i + 1) }, `disk ${i + 1} added`);
		}
		add1(10, 0, 10, 'ADD_DRIVE for an eleventh');
		writes(11, 0, { drives: TEN }, 'no eleventh disk');
		TAGS.forEach((tag, i) => entry(i, TEN[i].slice(1), tag, `entry ${i}`));
		entry(10, 'DISK11.ATR', '', 'entry 10: not in the list');
		// RETURN on any of them mounts all ten
		cmdN(0x00, 10, 4000); rd(0x01, 3, 'OPEN_ITEM says a disk image');
		command(0x24, 40000); rd(0x01, 0, 'MOUNT_ATR_400 status');
		mounted(TEN);
		writes(12, 1, { kind: K_DISKS, item: '/DISK11.ATR', drives: TEN }, 'the list started');
		// '<': the last one goes, and its tag
		cmdN(0x08, 0, 40000); rd(0x01, 1, 'REMOVE_DRIVE'); rd(0x02, 9, 'REMOVE_DRIVE: disks');
		writes(13, 0, { kind: K_DISKS, item: '/DISK11.ATR', drives: TEN.slice(0, 9) }, 'the tenth removed');
		entry(9, 'DISK10.ATR', '', 'entry 9 removed');
		entry(8, 'DISK09.ATR', ' 9:', 'entry 8 still the ninth');
	} else if (name === 'oldrec') {
		// (v1, reset=wd) a record of the older firmware, two drives: it reads
		// and stays as it is; a change is written as a version 2 record, in
		// the other sector, with the next number
		place(0, { basic: true, kind: K_DISKS, item: '/SHORT.ATR', drives: [LONG_PATH, '/SHORT.ATR'] }, 3);
		act(() => (mcu.flash[R_BASE + 4] === 1 && (mcu.flash[R_BASE + 6] | mcu.flash[R_BASE + 7] << 8) === R_V1_SIZE ? null : 'the record placed isn\'t version 1 (run this with v1)'));
		remember(0, 3, '', 'asked');
		readDir(5, 'the root');
		entry(3, LONG_SHORT, 'D1:', 'entry 3');
		entry(4, 'SHORT.ATR', 'D2:', 'entry 4');
		noWrites('an old record, nothing changed');
		cmdN(0x08, 0, 40000); rd(0x01, 1, 'REMOVE_DRIVE'); rd(0x02, 1, 'REMOVE_DRIVE: disks');
		writes(1, 1, { seq: 4, basic: true, kind: K_DISKS, item: '/SHORT.ATR', drives: [LONG_PATH] }, 'a change after an old record');
		act(() => (mcu.flash[R_BASE + 4] === 1 ? null : 'the old record in sector 0 was touched'));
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
		// struck out at once, first thing after the button (main(): atari_cart_button_forget),
		// before the menu sends anything: whether or not the menu ever comes back
		strikes([1, 0], 'at the button, before any command');	// the older record (sector 1) first
		command(0x04);	// ROOT_DIR first, as RESET in the menu sends it
		noWrites('before the menu asks');
		remember(0, 0, '', 'asked after the button');
		strikes([1, 0], 'the button');	// nothing more to strike when the menu asks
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
	} else if (name === 'pickwrite') {
		// (fs=flashfs-pick.img: PICK_NAMES.) R008.BIN has no header: the type list (pickList), the type picked in the
		// record's byte 15; H45.BIN's header says its type: 0 there
		const b8 = pickCands(8192, (p) => R008[p] ?? bigPat(p)), pr = opts.some((x) => x.startsWith('pickrec=')), nf = PICK_NAMES.length;
		remember(1, 1, '', 'R: on');
		writes(1, 0, {}, 'R: on');
		const pick = (t, count, sector, what) => {
			readDir(nf, 'the root');	// (a loaded file is where the directory was, in cart_ram)
			cmdN(0x00, PICK_NAMES.indexOf('R008.BIN'), 40000); pickList(b8, `R008.BIN, ${what}`);
			cmdN(0x00, pickLine(b8, t), 40000); rd(0x01, 1, `${what}: opened`);
			writes(count, sector, { kind: K_CART, item: '/R008.BIN', carType: pr ? optNum('pickrec', 0) : t }, what);
		};
		pick(44, 2, 1, 'OSS 8K picked');
		pick(44, 2, 1, 'OSS 8K picked again');
		pick(1, 3, 0, 'the guess picked');
		readDir(nf, 'the root');
		cmdN(0x00, PICK_NAMES.indexOf('H45.BIN'), 40000); rd(0x01, 1, 'OPEN_ITEM on H45.BIN: opened at once');
		writes(4, 1, { kind: K_CART, item: '/H45.BIN' }, 'a CAR named .BIN started: no type in byte 15');
	} else if (name === 'printer' || name === 'prnrec' || name === 'prnbutton') {
		const printer = (n, on, what) => { cmdN(0x0c, n); rd(0x01, on ? 1 : 0, what); };
		// the switch as it is in RAM now, for the next start
		const keptIs = (on, what) => act(() => {
			const at = prnKeptAt(), got = [mcu.sramView.getUint32(at, true), mcu.sramView.getUint32(at + 4, true)];
			return got[0] === PRN_MAGIC && got[1] === (on ? PRN_ON : PRN_OFF) ? null
				: `${what}: printer_kept is ${got.map((w) => w.toString(16)).join(' ')}, want "${on ? 'on' : 'off'}"`;
		});
		const wantOpt = (opts.find((x) => x.startsWith('want=')) || '').slice(5);
		if (name === 'printer') {
			if (wantOpt !== 'on' && wantOpt !== 'off') throw new Error('rtest=printer needs want=on|off');
			let p = wantOpt === 'on';
			keptIs(p, 'at the start');
			remember(0, 0, '', 'asked: Remember off', p);
			printer(0, p, `PRINTER asked: ${wantOpt} at the start`);
			p = !p; printer(1, p, 'PRINTER switched over');
			keptIs(p, 'switched over');
			printer(0, p, 'PRINTER asked: as it was left');
			printer(2, p, 'PRINTER with another parameter: left as it is');
			remember(0, 0, '', 'asked: bit 3 follows the switch', p);
			cmdN(0x09, 0); rd(0x01, 0, 'the BASIC switch is still off');
			noWrites('the printer switch with Remember off');
			remember(1, 1, '', 'R: on', p);
			writes(1, 0, { printer: p }, 'R: on');
			p = !p; printer(1, p, 'PRINTER switched over, Remember on');
			writes(2, 1, { printer: p }, 'the printer switched over');
			printer(0, p, 'PRINTER asked');
			writes(2, 1, { printer: p }, 'the printer asked for');
			if (p) { p = !p; printer(1, p, 'PRINTER switched off'); writes(3, 0, { printer: p }, 'the printer switched off'); }
			keptIs(false, 'off at the end');
			// X=Boot with the printer off and no BASIC image
			command(0xfe, 40000);
			rd(0x01, mode === 'xl' ? 3 : 0, mode === 'xl' ? 'NO_CART, printer off, XL/XE: ATR mode follows' : 'NO_CART, printer off, 400/800: the cart goes off');
			act(() => (rWrites.length && rParse(rWrites[rWrites.length - 1][1]).kind === K_NO_CART && !rParse(rWrites[rWrites.length - 1][1]).printer
				? null : 'X=Boot not remembered with the printer off'));
		} else if (name === 'prnrec') {
			place(0, { basic: true, printer: false }, 4);
			place(1, { basic: true }, 3);	// older: the printer still on
			remember(0, 3, '', 'asked', false);
			printer(0, false, 'PRINTER asked: off, as Remember has it');
			keptIs(false, 'from the record');
			noWrites('the record\'s state');
			printer(1, true, 'PRINTER switched over: on');
			writes(1, 1, { seq: 5, basic: true }, 'the printer switched on');
			keptIs(true, 'switched on');
		} else {
			// what the record has, and what RAM kept (which wins)
			const p = prnKeepOpt === 'on' ? true : false;
			place(0, { basic: true, printer: false, kind: K_CART, item: '/ALPHA.CAR' }, 3);
			strikes([0], 'at the button, before any command');	// (main(): atari_cart_button_forget)
			command(0x04);	// ROOT_DIR first, as RESET in the menu sends it
			noWrites('before the menu asks');
			remember(0, 0, '', 'asked after the button', p);
			strikes([0], 'the button');
			printer(0, p, 'PRINTER asked after the button');
			keptIs(p, 'after the button');
			cmdN(0x09, 0); rd(0x01, 0, 'the BASIC switch is off');
			resume(4, 'RESUME after the button', 'Nothing remembered to start');
			noWrites('the button');
			remember(1, 1, '', 'R: on again', p);
			writes(1, 0, { printer: p }, 'R: on again');
		}
	} else throw new Error(`no Remember test ${name}`);
	if (name !== 'button' && name !== 'prnbutton') act(() => (rStrikes.length ? `records struck out (sectors ${rStrikes.join(' ')}) without the cart's button and Remember on` : null));
	if (!['cart', 'xex', 'tape'].includes(name)) for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}

/*
 bigcart=30|42|75 - carts over 128K (bigcart.h), with fs=flashfs-big.img
 (run_tests.sh: BIG30.CAR, BIG42.CAR, BIG75.CAR, each byte of a payload
 BIGPAT of its place). bigcart=63 with fs=flashfs-4m.img: BIG63.CAR, Flash
 MegaCart 4 MB, alone in its image (its preflight is one pass; OPEN_ITEM's
 answer, whose time every run prints, must come within 2 s for it). The menu's READ_CUR_DIR and OPEN_ITEM on the CAR, as
 RETURN does. What must come of it:
   run       (an XL/XE bus, the engine in the build): OPEN_ITEM answers 1
             after the preflight, ACTIVATE starts the engine, and the bus
             is then the cartridge's: bytes of banks kept in RAM and of
             banks read from flash, bank switches with a read in the very
             next cycle, the cart switched off and on, writes to its
             addresses, sequential reads over a file sector's and a bank's
             end, an address that changes while a hot byte is driven (the
             new byte must follow), and stale reads: the address leaves
             the cartridge while a flash byte is being read, the byte must
             never be driven and the engine's counter must say so.
             bchot: only banks kept in RAM (for a bus with the address as
             late as the 6502A's worst case, where a flash byte is late).
   noengine  (the engine not in the build): the preflight runs, OPEN_ITEM
             answers 4 with BIGCART_MSG_NO_ENGINE.
   check     (bcbad: the flash model reads a wrong bit now and then at the
             fast divider): OPEN_ITEM answers 4 with BIGCART_MSG_CHECK.
   slot      (a 400/800 bus with rightslot, a cartridge in the 800's right
             slot): 4 with BIGCART_MSG_SLOT, the SSI untouched.
   On a 400/800 bus (ras) the same run, on the 400/800 engines (bc800.S):
   the read loop on core 0 (bc_read; it writes GPIO_OE_CLR and INTERP0 too) and the bank side on core
   1 (bc8_bank). Core 1 is real: rp2040js's own second core
   (vendor/rp2040js), in the boot ROM from power-on, started by the
   firmware's own launch (the inter-core FIFO, SEV and WFE) and reset by
   the PSM (multicore_reset_core1); each core has its time here, and the
   earlier one steps. c1delay=us holds it that much longer at its entry.
   echoc1 (to compare): the start sequence played here instead, the core
   a second one of this file's. delay=N: the sample point a real machine's bus timing scan
   chose, set before ACTIVATE (the user's 800: td=148 delay=53). What
   differs there: nothing of the image is kept in RAM (every byte is a
   flash read: the preflight reads the whole image), the check and the run
   are at the menu's clk_sys, 250 MHz, with the core at 1.15 V (one
   clock: nothing switches it), OPEN_ITEM leaves the menu a line at $D5A0;
   the engines answer S4/S5 low as a ROM does, a write too; a byte whose
   address left the cart during its load is on the bus for some cycles
   before it is let go (checked after the fall only); every bank of the
   tour has pairs of cycles on one address, with nothing on the bus moving
   between them; there are no counters. From their first instructions on
   the two loops must run alone: each PC in its code, interrupts off; core
   0 reads GPIO_IN, RAM and the flash window and writes GPIO_OUT alone;
   core 1 reads GPIO_IN, its SysTick and RAM (buf16: and the flash window,
   never while core 0 has a flash read in flight or waits for one) and
   writes GPIO_OE_SET/CLR (D0-D7 are outputs while the cart is selected),
   the shared pointer, its SysTick, its parameters, RD4's and RD5's pad
   control (buf16: the buffer and its own row). buf16: the UF2 is the
   build with the 16K buffer.
 bcwant=NAME asks for another of these than the run would bring (a control).
 Whenever the cart isn't started the menu must go on, the SSI as before.
 The file's flash sectors are scattered first (the map rewritten), so the
 table has to find each. rp2040js's SSI is a stub: a model of the flash
 interface as usb_sim.mjs's stands in (the registers; an uncached XIP read
 takes 20 flash clocks times the divider and 13 cycles; standard SPI for
 boot2). Checked in every run: the fast divider only inside the preflight
 and after ACTIVATE, and never with flash code running; every image byte
 the preflight reads from flash is read at the fast divider, once.
 bigstats (with scan, no bigcart=): the engine's counters, placed in RAM as
 a big cart left them, must be on the menu's row 6 after the cart's button
 (reset=run), and not after a power-on.
*/
/*
 bcrun=N (with bigcart=T bcimg=FILE on a 400/800 bus) - after ACTIVATE the
 cartridge's own program runs on the bus: a 6502 (every documented opcode,
 each bus cycle as the chip makes it, the dummy reads and writes too),
 started at the cartridge's start vector, with 64K of RAM around the
 cartridge and ANTIC's fetches (nodma: none; anticcart: the screen all the
 cartridge's, its display list, rows, character set and players, as sf2's
 text screens; on an XL/XE S4 and S5 are the MMU's: low only while RD4 or
 RD5 is high, and the RAM under a cartridge that is off is the 6502's;
 anticads=ns: ANTIC's cycles have their address that long after PHI2's
 fall, the 6502's after tads; noref: no refresh cycles: the 6502 has them,
 as on a machine whose refresh cycles are no free cycles for the cart's
 buffer; anticfrom=N: no screen in the first N frames, the time a new
 bank's fill may take; warm=N: what ANTIC reads wrong or late in the first
 N frames is counted and no failure: the frames in which the XIP cache
 gets a screen's bytes; cachemiss: every read through the cache a miss):
 eight lines of 40 bytes from
 $B800 of the bank in sight a frame, as BIGRAND's display list asks, every
 other cycle, and nine refresh cycles a line; ANTIC's cycles stop the 6502.
 Every byte the 6502 or ANTIC reads from the cartridge is what the
 firmware has on D0-D7 70 ns before the cycle's end (the 6502 runs on with
 it, right or wrong), and it is checked against the image and the bank the
 program has set. The run ends when the program's pass count ($86/$87, as
 tests/bigtest/bigrand.asm keeps it) reaches N: its error counts
 ($88-$8D) must be 0, and no read wrong. The report has the least time a
 byte was on the bus before the cycle's end, by kind of read.
*/
let cpuRun = null;
// A cartridge of a CAR type, from the rules of upstream's loops (cart_engines.h) and atari800's DOC/cart.txt
// (tests/test_bigcart.c has the same model in C, against bigcart.h's descriptions): what an access to $D5xx
// does (cctl), Bounty Bob's bank reads (s4), and what it shows at a place of $8000-$9FFF (half 0) or
// $A000-$BFFF: src: the image's offset, -1: $FF, -2: not the cartridge's. patch: a 400/800 serves $FF for a 0
// at $9FFC of the view at power-on (docs/DEVELOPMENT.md, "Compatibility patches")
const cartModel = (type, size, pat, patch) => {
	const XEGS = [3, 7, 15, 31, 63, 127];
	const m = { type, size, bank: type === 42 ? 127 : type === 63 ? 254 : type === 15 || type === 44 ? 1 : 0, b2: 0, cnt: 0, hi: true,
		lo: type === 2 || (type >= 12 && type <= 14) || (type >= 23 && type <= 38) || type === 18 || type === 40 || type === 64 || type === 61 || type === 67 || type === 63 };
	if (type === 21 || type === 53 || type === 59) { m.lo = true; m.hi = false; patch = false; }	// an image at $8000 only (right slot 8K, low bank 8K, right slot 4K): never patched
	const start = { bank: m.bank, b2: 0 };
	m.cctl = (a, w, d) => {
		const t = m.type;
		if (t === 8 || t === 22) { if (!(a & 0xf0)) { m.bank = a & (t === 8 ? 7 : 3); m.hi = !(a & 8); } }
		else if (t === 9 || t === 10 || t === 11) { if ((a & 0xf0) === (t === 9 ? 0x70 : t === 10 ? 0xd0 : 0xe0)) { m.bank = ~a & 7; m.hi = !(a & 8); } }
		else if (t === 43) { if ((a & 0xe0) === 0xe0) { m.bank = (~a & 7) + (a & 0x10 ? 0 : 8); m.hi = !(a & 8); } }
		else if ((t >= 12 && t <= 14) || (t >= 23 && t <= 25)) { if (w) m.bank = d & XEGS[t < 20 ? t - 12 : t - 20]; }
		else if (t >= 33 && t <= 38) { if (w) { m.bank = d & XEGS[t - 33]; m.lo = m.hi = !(d & 0x80); } }
		else if (t === 67) { if (w) m.bank = d & 7; }
		else if (t >= 104 && t <= 111) { m.bank = a & (size / 8192 - 1); m.hi = !(a & 0x80); }
		else if (t === 69 || t === 70) m.bank = (m.bank + 1) & (size / 8192 - 1);
		else if (t === 17) { if (w) { m.bank = d & 15; m.hi = !(d & 0x80); } }
		else if ((t >= 26 && t <= 32) || t === 64) { if (w) { m.bank = d & (size / 16384 - 1); m.lo = m.hi = !(d & 0x80); } }
		else if (t === 61) { m.bank = a & 127; m.lo = m.hi = !(a & 0x80); }
		else if (t === 63) { if (w && !(a & 0xe0)) { if (d === 0xff) m.lo = m.hi = false; else { m.bank = d; m.lo = m.hi = true; } } }
		else if (t === 39 || t === 46) m.hi = false;
		else if (t === 40) m.lo = m.hi = false;
		else if (t === 41) { if (!(a & 0xe0)) { m.bank = a & 15; m.hi = !(a & 0x10); } }
		else if (t === 42 || t === 75) { m.bank = a & 127; m.hi = !(a & 0x80); }
		else if (t === 50 || t === 51) { m.bank = a & (t === 50 ? 7 : 15); m.hi = !(a & 0x10); }
		else if (t === 52) { if (++m.cnt === 5) m.cnt = 0; m.bank = m.cnt & 3; m.hi = m.cnt !== 4; }
		else if (t >= 54 && t <= 56) { if (w && !(a & 0xe0)) { m.bank = d & (size / 16384 - 1); m.hi = !(d & 0x40); m.lo = (d & 0x20) !== 0; } }
		else if (t === 15 || t === 44) {
			if ((a & 8) && !(a & 1)) m.hi = false;
			else { m.hi = true; m.bank = (!(a & 8) ? ((a & 1) ? 3 : 1) : 2) & (t === 44 ? 1 : 3); }
		} else if (t === 3 || t === 45) {
			if (a & 8) m.hi = false;
			else if ((a & 15) === 0) { m.hi = true; m.bank = 0; }
			else if ((a & 15) === 3 || (a & 15) === 7) { m.hi = true; m.bank = t === 3 ? 1 : 2; }
			else if ((a & 15) === 4) { m.hi = true; m.bank = t === 3 ? 2 : 1; }
		}
	};
	m.s4 = (a) => { if (m.type === 18 && (a & 0xfff) >= 0xff6 && (a & 0xfff) <= 0xff9) { if (a & 0x1000) m.b2 = (a & 15) - 6; else m.bank = (a & 15) - 6; } };
	m.src = (half, a) => {
		const t = m.type;
		if (!(half ? m.hi : m.lo)) return -2;
		if (t === 2 || t === 40 || (t >= 26 && t <= 32) || t === 64 || t === 61 || t === 63 || (t >= 54 && t <= 56)) return m.bank * 16384 + half * 8192 + a;
		if ((t >= 12 && t <= 14) || (t >= 23 && t <= 25) || (t >= 33 && t <= 38) || t === 67) return half ? size - 8192 + a : m.bank * 8192 + a;
		if (t === 18) return half ? 0x8000 + a : a < 4096 ? m.bank * 4096 + a : 0x4000 + m.b2 * 4096 + a - 4096;
		if (t === 15 || t === 44) return a < 4096 ? m.bank * 4096 + a : a - 4096;
		if (t === 3 || t === 45) return a < 4096 ? m.bank * 4096 + a : 0x3000 + a - 4096;
		if (t === 58) return a < 4096 ? -1 : a - 4096;
		if (t === 57) return a < 6144 ? -1 : a - 6144;
		if (t === 46) return a & 4095;
		if (t === 21 || t === 53 || t === 59) return a < 8192 - size ? -1 : a - (8192 - size);
		return m.bank * 8192 + a;
	};
	// the byte the 6502 must get at addr, or -1: not the cartridge's
	m.byte = (addr) => {
		if (addr < 0x8000 || addr >= 0xc000) return -1;
		const half = (addr >> 13) & 1, a = addr & 0x1fff, src = m.src(half, a);
		if (src === -2) return -1;
		const v = src < 0 ? 0xff : pat(src);
		return patch && !half && a === 0x1ffc && !v && src >= 0 && (m.type === 18 ? m.b2 === start.b2 : m.bank === start.bank) ? 0xff : v;
	};
	m.state = () => `${m.bank}${m.type === 18 ? '/' + m.b2 : ''}${m.lo ? '' : ' lo off'}${m.hi ? '' : ' hi off'}`;
	return m;
};
const makeCpuRun = (o) => {
	const mem = new Uint8Array(65536);
	let bank = o.start, on = true;
	const st = { cycles: 0, cpuCycles: 0, cartReads: 0, anticReads: 0, switches: 0, floats: 0, done: false, err: null, passes: 0, leads: {}, t0: Date.now() };
	const cartByte = (addr) => {
		if (o.model) return o.model.byte(addr);
		if (!on) return -1;
		if (addr >= 0xa000 && addr < 0xc000) return o.img(bank * o.bankSize + (o.two ? 8192 : 0) + (addr & 0x1fff));
		if (o.two && addr >= 0x8000 && addr < 0xa000) return o.img(bank * o.bankSize + (addr & 0x1fff));
		return -1;
	};
	const regionOf = (addr) => (addr >= 0xa000 && addr < 0xc000 ? 's5' : addr >= 0x8000 && addr < 0xa000 ? 's4' : (addr & 0xff00) === 0xd500 ? 'cctl' : 'ram');
	const proto = { get what() { return `${this.dma ? 'ANTIC' : '6502'} bank ${this.bank} read $${this.addr.toString(16)} (cycle ${this.n})`; } };
	// a bus cycle: what the pins show, and for a read of the cartridge what must come back
	const cycle = (addr, rw, data, dma) => {
		const c = Object.create(proto);
		c.addr = addr; c.region = regionOf(addr); c.rw = rw; c.cpu = true; c.n = st.cycles; c.bank = bank; c.dma = dma;
		c.cartOn = cartByte(addr) >= 0;
		if (rw) {
			const b = cartByte(addr);
			if (b >= 0) { c.expect = b; if (dma) st.anticReads++; else st.cartReads++; }
			else if (c.region !== 'ram') c.quiet = true;	// (a select low and the cartridge off or not there: it must not drive)
		} else {
			c.data = data;
			if (cartByte(addr) >= 0) c.quiet = c.rom = true;	// (a write to the cartridge's addresses: a ROM, and never driven)
		}
		// a $D5xx access: the bank, for the cycles after this one
		if (o.model) {
			if (c.region === 'cctl') { o.model.cctl(addr & 0xff, !rw, data); st.switches++; }
			else if (c.region === 's4') o.model.s4(addr);
			bank = o.model.bank;
		} else if (c.region === 'cctl') {
			const v = o.byAddr ? addr & 0xff : rw ? -1 : data;
			if (v >= 0) { st.switches++; if (v & 0x80) on = false; else { on = true; bank = v & (o.banks - 1); } }
		}
		return c;
	};
	// ---- the 6502: a generator of bus cycles (the address, + $10000 and the byte << 17 for a write); it is
	// sent what each read brought
	const T = 'BRK ORA ASL PHP BPL CLC JSR AND BIT ROL PLP BMI SEC RTI EOR LSR PHA JMP BVC CLI RTS ADC ROR PLA BVS SEI STA STY STX DEY TXA BCC TYA TXS LDY LDA LDX TAY TAX BCS CLV TSX CPY CMP DEC INY DEX BNE CLD CPX SBC INC INX NOP BEQ SED'.split(' ');
	const M = 'imp acc imm zp zpx zpy abs abx aby izx izy rel ind'.split(' ');
	const table = '00 BRK imp,01 ORA izx,05 ORA zp,06 ASL zp,08 PHP imp,09 ORA imm,0a ASL acc,0d ORA abs,0e ASL abs,10 BPL rel,11 ORA izy,15 ORA zpx,16 ASL zpx,18 CLC imp,19 ORA aby,1d ORA abx,1e ASL abx,' +
		'20 JSR abs,21 AND izx,24 BIT zp,25 AND zp,26 ROL zp,28 PLP imp,29 AND imm,2a ROL acc,2c BIT abs,2d AND abs,2e ROL abs,30 BMI rel,31 AND izy,35 AND zpx,36 ROL zpx,38 SEC imp,39 AND aby,3d AND abx,3e ROL abx,' +
		'40 RTI imp,41 EOR izx,45 EOR zp,46 LSR zp,48 PHA imp,49 EOR imm,4a LSR acc,4c JMP abs,4d EOR abs,4e LSR abs,50 BVC rel,51 EOR izy,55 EOR zpx,56 LSR zpx,58 CLI imp,59 EOR aby,5d EOR abx,5e LSR abx,' +
		'60 RTS imp,61 ADC izx,65 ADC zp,66 ROR zp,68 PLA imp,69 ADC imm,6a ROR acc,6c JMP ind,6d ADC abs,6e ROR abs,70 BVS rel,71 ADC izy,75 ADC zpx,76 ROR zpx,78 SEI imp,79 ADC aby,7d ADC abx,7e ROR abx,' +
		'81 STA izx,84 STY zp,85 STA zp,86 STX zp,88 DEY imp,8a TXA imp,8c STY abs,8d STA abs,8e STX abs,90 BCC rel,91 STA izy,94 STY zpx,95 STA zpx,96 STX zpy,98 TYA imp,99 STA aby,9a TXS imp,9d STA abx,' +
		'a0 LDY imm,a1 LDA izx,a2 LDX imm,a4 LDY zp,a5 LDA zp,a6 LDX zp,a8 TAY imp,a9 LDA imm,aa TAX imp,ac LDY abs,ad LDA abs,ae LDX abs,b0 BCS rel,b1 LDA izy,b4 LDY zpx,b5 LDA zpx,b6 LDX zpy,b8 CLV imp,b9 LDA aby,ba TSX imp,bc LDY abx,bd LDA abx,be LDX aby,' +
		'c0 CPY imm,c1 CMP izx,c4 CPY zp,c5 CMP zp,c6 DEC zp,c8 INY imp,c9 CMP imm,ca DEX imp,cc CPY abs,cd CMP abs,ce DEC abs,d0 BNE rel,d1 CMP izy,d5 CMP zpx,d6 DEC zpx,d8 CLD imp,d9 CMP aby,dd CMP abx,de DEC abx,' +
		'e0 CPX imm,e1 SBC izx,e4 CPX zp,e5 SBC zp,e6 INC zp,e8 INX imp,e9 SBC imm,ea NOP imp,ec CPX abs,ed SBC abs,ee INC abs,f0 BEQ rel,f1 SBC izy,f5 SBC zpx,f6 INC zpx,f8 SED imp,f9 SBC aby,fd SBC abx,fe INC abx';
	const MN = new Int8Array(256).fill(-1), MD = new Int8Array(256);
	for (const e of table.split(',')) { const [h, mn, md] = e.split(' '); MN[parseInt(h, 16)] = T.indexOf(mn); MD[parseInt(h, 16)] = M.indexOf(md); if (T.indexOf(mn) < 0 || M.indexOf(md) < 0) throw new Error(e); }
	const KIND = {};	// 1: reads its operand; 2: stores; 3: reads, changes and writes it
	for (const n of 'ORA AND BIT EOR ADC LDY LDA LDX CPY CMP CPX SBC'.split(' ')) KIND[T.indexOf(n)] = 1;
	for (const n of 'STA STY STX'.split(' ')) KIND[T.indexOf(n)] = 2;
	for (const n of 'ASL ROL LSR ROR DEC INC'.split(' ')) KIND[T.indexOf(n)] = 3;
	const I = Object.fromEntries(T.map((n, i) => [n, i]));
	const start = cartByte(0xbffa) | cartByte(0xbffb) << 8;
	function* cpu() {
		let pc = start, a = 0, x = 0, y = 0, s = 0xff, C = 0, Z = 0, IF = 1, D = 0, V = 0, N = 0;
		const wr = (addr, v) => 0x10000 | (addr & 0xffff) | ((v & 0xff) << 17);
		const nz = (v) => { v &= 0xff; Z = v === 0 ? 1 : 0; N = v >> 7; return v; };
		const getP = () => C | Z << 1 | IF << 2 | D << 3 | 0x30 | V << 6 | N << 7;
		const setP = (p) => { C = p & 1; Z = (p >> 1) & 1; IF = (p >> 2) & 1; D = (p >> 3) & 1; V = (p >> 6) & 1; N = (p >> 7) & 1; };
		const adc = (m) => { if (D) throw new Error('decimal mode'); const t = a + m + C; V = (~(a ^ m) & (a ^ t) & 0x80) ? 1 : 0; C = t >> 8; a = nz(t); };
		const cmp = (r, m) => { C = r >= m ? 1 : 0; nz(r - m); };
		for (;;) {
			const at = pc, op = yield pc; pc = (pc + 1) & 0xffff;
			const mn = MN[op], md = MD[op], kind = KIND[mn] | 0;
			if (mn < 0) throw new Error(`the 6502 jams: opcode $${op.toString(16)} at $${at.toString(16)}, bank ${bank}`);
			let ea = -1, m = 0, lo, hi, zp;
			switch (md) {
			case 0: case 1: yield pc; break;	// implied, accumulator: the next byte read and thrown away
			case 2: m = yield pc; pc = (pc + 1) & 0xffff; break;
			case 3: ea = yield pc; pc = (pc + 1) & 0xffff; break;
			case 4: case 5: zp = yield pc; pc = (pc + 1) & 0xffff; yield zp; ea = (zp + (md === 4 ? x : y)) & 0xff; break;
			case 6: lo = yield pc; pc = (pc + 1) & 0xffff; if (mn === I.JSR) { ea = lo; break; } hi = yield pc; pc = (pc + 1) & 0xffff; ea = hi << 8 | lo; break;
			case 7: case 8: lo = yield pc; pc = (pc + 1) & 0xffff; hi = yield pc; pc = (pc + 1) & 0xffff;
				ea = ((hi << 8 | lo) + (md === 7 ? x : y)) & 0xffff;
				if (kind !== 1 || (ea >> 8) !== hi) yield hi << 8 | (ea & 0xff);	// the address before its carry: always for a store
				break;
			case 9: zp = yield pc; pc = (pc + 1) & 0xffff; yield zp; lo = yield (zp + x) & 0xff; hi = yield (zp + x + 1) & 0xff; ea = hi << 8 | lo; break;
			case 10: zp = yield pc; pc = (pc + 1) & 0xffff; lo = yield zp; hi = yield (zp + 1) & 0xff;
				ea = ((hi << 8 | lo) + y) & 0xffff;
				if (kind !== 1 || (ea >> 8) !== hi) yield hi << 8 | (ea & 0xff);
				break;
			case 11: m = yield pc; pc = (pc + 1) & 0xffff; break;
			case 12: lo = yield pc; pc = (pc + 1) & 0xffff; hi = yield pc; ea = hi << 8 | lo; break;
			}
			if (kind === 1 && md !== 2) m = yield ea;
			switch (mn) {
			case I.LDA: a = nz(m); break;
			case I.LDX: x = nz(m); break;
			case I.LDY: y = nz(m); break;
			case I.ORA: a = nz(a | m); break;
			case I.AND: a = nz(a & m); break;
			case I.EOR: a = nz(a ^ m); break;
			case I.ADC: adc(m); break;
			case I.SBC: adc(m ^ 0xff); break;
			case I.CMP: cmp(a, m); break;
			case I.CPX: cmp(x, m); break;
			case I.CPY: cmp(y, m); break;
			case I.BIT: Z = (a & m) === 0 ? 1 : 0; N = m >> 7; V = (m >> 6) & 1; break;
			case I.STA: yield wr(ea, a); break;
			case I.STX: yield wr(ea, x); break;
			case I.STY: yield wr(ea, y); break;
			case I.ASL: case I.LSR: case I.ROL: case I.ROR: case I.INC: case I.DEC: {
				let v = md === 1 ? a : yield ea;
				if (md !== 1) yield wr(ea, v);	// the old byte written back first
				if (mn === I.ASL) { C = v >> 7; v = v << 1; }
				else if (mn === I.LSR) { C = v & 1; v = v >> 1; }
				else if (mn === I.ROL) { const c = C; C = v >> 7; v = v << 1 | c; }
				else if (mn === I.ROR) { const c = C; C = v & 1; v = v >> 1 | c << 7; }
				else if (mn === I.INC) v++; else v--;
				v = nz(v);
				if (md === 1) a = v; else yield wr(ea, v);
				break;
			}
			case I.BPL: case I.BMI: case I.BVC: case I.BVS: case I.BCC: case I.BCS: case I.BNE: case I.BEQ: {
				const taken = mn === I.BPL ? !N : mn === I.BMI ? N : mn === I.BVC ? !V : mn === I.BVS ? V : mn === I.BCC ? !C : mn === I.BCS ? C : mn === I.BNE ? !Z : Z;
				if (taken) {
					yield pc;
					const to = (pc + (m < 128 ? m : m - 256)) & 0xffff;
					if ((to >> 8) !== (pc >> 8)) yield (pc & 0xff00) | (to & 0xff);
					pc = to;
				}
				break;
			}
			case I.JMP: if (md === 12) { lo = yield ea; hi = yield (ea & 0xff00) | ((ea + 1) & 0xff); pc = hi << 8 | lo; } else pc = ea; break;
			case I.JSR: yield 0x100 | s; yield wr(0x100 | s, pc >> 8); s = (s - 1) & 0xff; yield wr(0x100 | s, pc & 0xff); s = (s - 1) & 0xff; hi = yield pc; pc = hi << 8 | ea; break;
			case I.RTS: yield 0x100 | s; s = (s + 1) & 0xff; lo = yield 0x100 | s; s = (s + 1) & 0xff; hi = yield 0x100 | s; pc = hi << 8 | lo; yield pc; pc = (pc + 1) & 0xffff; break;
			case I.RTI: yield 0x100 | s; s = (s + 1) & 0xff; setP(yield 0x100 | s); s = (s + 1) & 0xff; lo = yield 0x100 | s; s = (s + 1) & 0xff; hi = yield 0x100 | s; pc = hi << 8 | lo; break;
			case I.PHA: yield wr(0x100 | s, a); s = (s - 1) & 0xff; break;
			case I.PHP: yield wr(0x100 | s, getP()); s = (s - 1) & 0xff; break;
			case I.PLA: yield 0x100 | s; s = (s + 1) & 0xff; a = nz(yield 0x100 | s); break;
			case I.PLP: yield 0x100 | s; s = (s + 1) & 0xff; setP(yield 0x100 | s); break;
			case I.CLC: C = 0; break; case I.SEC: C = 1; break; case I.CLI: IF = 0; break; case I.SEI: IF = 1; break;
			case I.CLV: V = 0; break; case I.CLD: D = 0; break; case I.SED: D = 1; break;
			case I.TAX: x = nz(a); break; case I.TXA: a = nz(x); break; case I.TAY: y = nz(a); break; case I.TYA: a = nz(y); break;
			case I.TSX: x = nz(s); break; case I.TXS: s = x; break;
			case I.INX: x = nz(x + 1); break; case I.INY: y = nz(y + 1); break; case I.DEX: x = nz(x - 1); break; case I.DEY: y = nz(y - 1); break;
			case I.NOP: break;
			default: throw new Error(`the 6502: ${T[mn]} (opcode $${op.toString(16)} at $${at.toString(16)}) isn't in this model`);
			}
		}
	}
	const gen = cpu();
	let pending = gen.next().value, lastCpu = null;
	// ANTIC: cycle n of the run is its fetch? (114 cycles a line, 262 lines a frame: lines 96 to 159 are the
	// eight rows of 40 bytes from $B800: on each row's first line a byte from the cartridge and a character's
	// line from the OS's set in turn, 80 cycles running; on the others the character's lines; and nine
	// refresh cycles on every line)
	const antic = (n) => {
		if (!o.dma) return null;
		const col = n % 114, line = Math.floor(n / 114) % 262;
		// anticcart: a screen that is the cartridge's own, as sf2's (Street Fighter II) text screens: on the same
		// eight rows the display list's byte ($8000 on), the rows' bytes ($8100 on) and each character's lines
		// from a set in the cartridge ($9C00 on the even rows, $B400 on the odd ones: the character is what the
		// row's byte reads, a cartridge that is off: 0), and four player bytes a line ($B000 on): $8000-$9FFF and
		// $A000-$BFFF in turn, 80 cycles running
		if (n < o.anticFrom * 114 * 262) return !o.noRef && col >= 25 && col < 61 && (col - 25) % 4 === 0 ? [0x0000 | (line & 0xff), 1] : null;
		if (o.anticCart && line >= 96 && line < 160) {
			const row = (line - 96) >> 3, i = (col - 10) >> 1, at = 0x8100 + 40 * row + i;
			if (col >= 10 && col < 90) {
				if (!((col - 10) & 1)) return ((line - 96) & 7) === 0 ? [at, 1] : null;
				const ch = cartByte(at);
				return [(row & 1 ? 0xb400 : 0x9c00) + (((ch < 0 ? 0 : ch) & 0x7f) << 3 | (line & 7)), 1];
			}
			if (col === 1 && ((line - 96) & 7) === 0) return [0x8000 + row, 1];
			if (col >= 2 && col < 6) return [0xb000 + (col - 2) * 0x100 + (line & 0xff), 1];
		}
		if (line >= 96 && line < 160 && col >= 10 && col < 90) {
			const row = (line - 96) >> 3, i = (col - 10) >> 1;
			if (((line - 96) & 7) === 0 && !((col - 10) & 1)) return [0xb800 + 40 * row + i, 1];
			return (col - 10) & 1 ? [0xe000 + ((row * 40 + i) & 0x3ff), 1] : null;
		}
		if (!o.noRef && col >= 25 && col < 61 && (col - 25) % 4 === 0) return [0x0000 | (line & 0xff), 1];
		return null;
	};
	const win = new Map();
	let gened = 0;
	const finish = () => {	// the 6502 gets what its last cycle read; then its next cycle is known
		const c = lastCpu;
		let v = 0;
		const cart = c.mmuCart === undefined ? c.rw ? c.expect !== undefined : !!c.rom : c.mmuCart;
		if (c.rw) {
			if (cart) { v = c.got; if (v === undefined || v < 0) { st.floats++; v = c.addr >> 8; } }
			else v = c.addr === 0xd40b ? (Math.floor(c.n / 114) % 262) >> 1 : mem[c.addr];	// (VCOUNT: the line ANTIC is in, as antic() counts them)
		} else if (!cart && c.region !== 'cctl') mem[c.addr] = c.data;
		lastCpu = null;
		try { pending = gen.next(v).value; } catch (e) { st.err = e.message; st.done = true; pending = 0x0600; }
		const pass = mem[0x86] | mem[0x87] << 8;
		if (pass !== st.passes) {
			st.passes = pass;
			console.log(`    pass ${pass}: ${st.cycles} bus cycles, ${st.cartReads} + ${st.anticReads} reads of the cartridge, ${st.switches} bank writes, errors ${mem[0x88] | mem[0x89] << 8} ${mem[0x8a] | mem[0x8b] << 8} ${mem[0x8c] | mem[0x8d] << 8}, ${((Date.now() - st.t0) / 1000).toFixed(0)} s`);
			if (pass >= o.passes) st.done = true;
		}
	};
	st.at = (n) => {
		while (gened <= n) {
			const d = antic(gened);
			let c;
			if (d) c = cycle(d[0], 1, 0, true);
			else {
				if (lastCpu) finish();
				c = cycle(pending & 0xffff, pending & 0x10000 ? 0 : 1, (pending >> 17) & 0xff, false);
				lastCpu = c; st.cpuCycles++;
			}
			win.set(gened, c); win.delete(gened - 6);
			if (o.max && gened >= o.max) st.done = st.cut = true;	// (bcmax=: a look at the first cycles only)
			if ((gened & 0xfffff) === 0xfffff) console.error(`    ... ${gened + 1} bus cycles, ${((Date.now() - st.t0) / 1000).toFixed(0)} s`);
			gened++; st.cycles++;
		}
		return win.get(n) || { addr: 0x0600, region: 'ram', rw: 1 };
	};
	// the least time a read's byte was on the bus before the cycle's end, by what the cycle before was
	st.lead = (c, prev, ns) => {
		const key = (c.dma ? 'ANTIC ' : '6502 ') + (prev && prev.expect !== undefined ? 'after a read' : 'first') + (c.region === 's4' ? ' $8000' : ' $A000');
		const e = st.leads[key] || (st.leads[key] = [Infinity, 0, 0]);
		if (ns < e[0]) e[0] = ns;
		e[1]++; if (ns < 70) e[2]++;
	};
	st.errors = () => [mem[0x88] | mem[0x89] << 8, mem[0x8a] | mem[0x8b] << 8, mem[0x8c] | mem[0x8d] << 8];
	return st;
};

/*
 replay=TRACE - a cycle trace of the Atari simulator's (the diag repo, atari-diag-cassettes: tools/sim.py --cycles
 --cycletrace FILE; trace.mjs reads it) played to the firmware in place of a script, cycle by cycle, with this
 file's waveforms and options (tads=, td=, settle=, s5clean, ...). No feedback: the Atari's cycles are the
 trace's whatever the cart drives. Checked on every cycle:
   - a read of the cartridge's (the model below says it shows that address): the trace's byte on D0-D7 in the
     check window, 70 ns before PHI2's fall and 5 ns after: right; at the second point only: late; else wrong.
     The 6502's and ANTIC's alike;
   - any other cycle: D0-D7 not driven at any of the three points (out of turn);
   - every access to $8000-$BFFF: RD4 and RD5 as the cartridge holds them (high where it shows ROM);
   - the trace's bytes and selects against the model's (a line of the report: not a failure by itself).
 The cartridge's model, switched by the trace's $D5xx accesses as it runs (cartModel):
   - the menu ROM (no bigcart=; a trace of sim.py with an 8K .car of rom.h's bytes, from power-on to the menu's
     first $D5DF write; reset=por): the trace's clock 0 is the Pico's power-on. Its reads are rom.h's bytes,
     but for diag_text's 22, the firmware's own line (driven: not compared). Reads before the menu is served
     are let off in the 2 ms after the reset hold if nothing wrong is driven: a 400/800's OS reads $BFFC and
     sizes RAM ~0.25 ms after its 6502 starts, where on the machine the bus floats (atari_cart.c, "Power-on,
     RD5 first"); a later one is checked as any other (readyby= holds the menu's time too). $D5xx reads are
     the menu's (not compared: the trace's 8K cartridge has no $D5xx). At the end the firmware must have taken
     the trace's command: cmd_count 1, cmd_last4's byte the trace's.
   - a big cart (bigcart=T bcimg=FILE, fs= an image of FILE alone; a trace of sim.py with FILE): the scripted
     menu (READ_CUR_DIR, OPEN_ITEM, ACTIVATE) as in every bigcart= run, then the menu's own way to the
     cartridge, RebootToSelectedCartCode at $0630 (STA $D5DF, JMP COLDSV) and COLDSV's JMP, then the trace from
     its first fetch of coldstart=HEX, COLDSV's target in the OS it ran: f125 for the 400/800's rev B (its reset
     vector too); c2c8 for the XL/XE's rev 2 (its reset at $C2AA first waits ~0.1 s and looks for a warm start).
     So the reset hold, the reset and that wait are left out: after ACTIVATE the machine has no reset, the
     menu jumps to the cold start. $D5xx reads must not be driven. At the end the engines' state as the bigcart
     runs check it (the SSI, the clock, both loops in their code, core 1 at pin S's fall).
 s5writes (the menu ROM): the 6502's writes to $A000-$BFFF that the cart drives D0-D7 in are counted apart and let
   off. The menu loop (emulate_boot_rom, upstream's) answers every S5 cycle without looking at R/W, so it drives
   the OS's writes there: a 400/800's rev B clears 64 bytes past its screen, $A000-$A03F, at its first screen
   (~374 ms); an XL/XE's rev 2 writes $A000 as it looks for RAM (~417 ms). A fight with the 6502's write and
   nothing more: the write's target is the cartridge's own ROM, which keeps nothing, with RD5 high no RAM is
   there, and nothing reads the bus in a write cycle (the co-sim leaves bus fights out: its spec's non-goals).
   Without it they are driven out of turn as any other.
 replaypoke=CLOCK: the trace's byte at that clock complemented as it is read (a control: such a run must fail).
 The report: the counts, the trace against the image, the time the byte was on the bus before each kind of
 read's end at the least, and the Pico's ms per wall second while the trace played.
*/
const replayOpt = opts.find((x) => x.startsWith('replay='));
const replayCold = () => {
	const o = opts.find((x) => x.startsWith('coldstart='));
	if (!o) throw new Error("replay= with bigcart=: coldstart=HEX, COLDSV's target in the OS the trace ran (f125: the 400/800's rev B; c2c8: the XL/XE's rev 2)");
	return parseInt(o.slice(10), 16);
};
// the menu ROM as a cartridge: an 8K at $A000, always on (rom.h)
const menuModel = { lo: false, hi: true, byte: (a) => (a >= 0xa000 && a < 0xc000 ? rom[a & 0x1fff] : -1), cctl: () => {}, s4: () => {}, state: () => 'on' };
const makeReplay = (o) => {
	if (!mapPath) throw new Error('replay=: the map file is needed (the menu flag, cmd_count)');
	const file = replayOpt.slice(7), r = new TraceReader(file), M = o.model;
	if (r.machine !== (mode === 'xl' ? 'xl' : 'ras')) throw new Error(`${file}: a trace of ${r.machine === 'xl' ? 'an XL/XE' : 'a 400/800'}, and this bus is ${mode}`);
	const poke = optNum('replaypoke', -1), hex = (v, n = 4) => v.toString(16).padStart(n, '0');
	const s5writes = opts.includes('s5writes');
	if (s5writes && !o.menu) throw new Error('s5writes: the menu ROM\'s replay only (a big cart\'s engines never drive a write)');
	const st = { replay: true, menu: !!o.menu, done: false, err: null, cut: false, passes: 0, floats: 0, leads: {}, cycles: 0, gaps: 0,
		right: 0, wrong: 0, late: 0, antic: 0, bad: 0, stopped: false, line: 0, lineBad: 0, early: 0, earlyFloat: 0, earlyRight: 0, earlyWrong: 0,
		menuReads: 0, out: 0, rd: 0, romw: 0, romwDriven: 0, imageDiffers: 0, imageFirst: [], selDiffers: 0, selFirst: [], switches: 0, offs: 0, cmd: null, cmdAt: null, poked: null,
		t0: null, t1: null, wall0: null, wall1: null };
	st.errors = () => [0, 0, 0];
	// where it starts: power-on (the menu ROM), or the trace's first fetch of the cold start's entry (a big cart)
	let rec = r.next();
	if (o.from !== undefined) while (rec && !(rec.n >= r.hold && rec.who === 'cpu' && rec.rw && rec.addr === o.from)) rec = r.next();
	if (!rec) throw new Error(`${file}: ${o.from !== undefined ? `no fetch of $${hex(o.from)} after the reset hold (coldstart=: COLDSV's target in the OS the trace ran)` : 'no records'}`);
	const first = rec.n, freeTo = r.hold + Math.round(2 * 1789.773);	// (the menu ROM: the 2 ms after the reset hold, above)
	const desc = (c) => `replay clock ${c.n} (${(c.n / 1789.773).toFixed(3)} ms) ${c.dma ? 'ANTIC' : '6502'} ${c.rw ? 'read' : 'write'} $${hex(c.addr)}`;
	const lineAt = (a) => o.menu && a >= 0xa000 + BANNER_GAP[0] && a < 0xa000 + BANNER_GAP[1];
	let prev = null, endAt = null;
	const stop = () => { if (st.t1 === null) { st.t1 = sim.clock.nanos; st.wall1 = performance.now(); } st.done = true; };
	// a record: the bus cycle the pins show, and what the cart must do in it
	const cycle = (x) => {
		const c = { rp: true, cpu: true, n: x.n, addr: x.addr, rw: x.rw, dma: x.who === 'dma', idle: x.who === 'idle', region: x.s5 ? 's5' : x.s4 ? 's4' : x.cctl ? 'cctl' : 'ram' };
		let data = x.data;
		if (x.n === poke) { st.poked = { n: x.n, addr: x.addr, rw: x.rw, was: data }; data ^= 0xff; }
		c.on4 = !!M.lo; c.on5 = !!M.hi;	// (RD4 and RD5 as the cartridge holds them in this cycle)
		const img = x.who === 'idle' ? -1 : M.byte(x.addr);
		if (x.rw && img >= 0) {
			if (lineAt(x.addr)) c.kind = 'line';
			else {
				c.kind = 'read'; c.expect = data;
				if (img !== data && st.imageDiffers++ < 3) st.imageFirst.push(`clock ${x.n} $${hex(x.addr)}: the trace $${hex(data, 2)}, the image $${hex(img, 2)}`);
			}
		} else if (x.rw && x.cctl && o.menu) { c.kind = 'menu'; c.cartread = true; }
		else { c.kind = 'quiet'; if (x.rw) c.bus = data; }
		if (!x.rw) c.data = data;
		if (!x.rw && img >= 0) { c.romw = true; st.romw++; }	// (a write to the cartridge's own ROM: s5writes)
		// the trace's selects against the model's: CCTL at $D5xx; S4 and S5 by the address on a 400/800, on an XL/XE
		// only where the cartridge shows that 8K (its MMU, with RD4 and RD5)
		const a = x.addr, w4 = a >= 0x8000 && a < 0xa000 && (mode !== 'xl' || c.on4), w5 = a >= 0xa000 && a < 0xc000 && (mode !== 'xl' || c.on5);
		if (x.who !== 'idle' && (x.s4 !== w4 || x.s5 !== w5 || x.cctl !== ((a & 0xff00) === 0xd500)) && st.selDiffers++ < 3)
			st.selFirst.push(`clock ${x.n} $${hex(a)}: S4 ${x.s4 ? 1 : 0} S5 ${x.s5 ? 1 : 0} CCTL ${x.cctl ? 1 : 0}`);
		// a $D5xx access switches the cartridge for the cycles after it (the AtariMax: any access); a read of
		// $8000-$9FFF Bounty Bob's banks
		if (x.cctl && x.who !== 'idle') {
			const was = M.state();
			M.cctl(a & 0xff, !x.rw, data);
			if (M.state() !== was) { st.switches++; if (!M.hi && !M.lo) st.offs++; }
		}
		if (x.s4) M.s4(a);
		if (o.menu && x.cctl && !x.rw && a === 0xd5df && st.cmd === null) { st.cmd = data; st.cmdAt = x.n; }
		// (the same address from the same chip: no line moves. From ANTIC to the 6502 or back the bus changes
		// hands, and its lines are let go and driven again, whatever the address)
		if (prev && prev.addr === c.addr && prev.region === c.region && prev.rw === c.rw && prev.dma === c.dma && prev.idle === c.idle) c.hold = true;
		prev = c;
		return c;
	};
	const WIN = 1024, win = new Array(WIN);
	let gened = 0;
	st.at = (n) => {
		if (st.t0 === null) { st.t0 = sim.clock.nanos; st.wall0 = performance.now(); }
		if (n <= gened - WIN) throw new Error(`replay: cycle ${n} asked for after ${gened}`);
		while (gened <= n) {
			let c;
			if (rec && rec.n === first + gened) { c = cycle(rec); st.cycles++; st.last = rec.n; rec = r.next(); }
			else if (rec) { c = cycle({ n: first + gened, addr: 0xffff, data: 0xff, rw: 1, s4: false, s5: false, cctl: false, who: 'idle' }); st.gaps++; }	// (a clock the trace skipped: SIOV's)
			else {	// after the trace: nothing checked; done once its last cycle's checks are
				if (endAt === null) { endAt = gened; if (!r.complete) st.err = `${file}: no end mark: the trace was cut short`; }
				c = { addr: 0x0600 + (gened & 0xff), region: 'ram', rw: 1 };
				if (gened >= endAt + (o.menu ? END_SLACK : 4)) stop();
			}
			win[gened % WIN] = c; gened++;
		}
		return win[n % WIN];
	};
	const bad = (msg) => { st.bad++; fail(msg); if (st.bad >= 20) { st.stopped = true; stop(); } };
	const pin = (p) => !!(mcu.gpio[p].outputEnable && mcu.gpio[p].outputValue);
	// runChecks: each of the replay's cycles at its three points (stage 0: 40 ns into PHI2; 1: 70 ns before its
	// fall; 2: 5 ns after)
	st.check = (c, k, stage, d) => {
		if (stage === 1 && c.addr >= 0x8000 && c.addr < 0xc000 && (pin(RD4) !== c.on4 || pin(RD5) !== c.on5) && st.rd++ < 3)
			fail(`${desc(c)}: RD4 ${pin(RD4) ? 'high' : 'low'}, RD5 ${pin(RD5) ? 'high' : 'low'}; the cartridge holds RD4 ${c.on4 ? 'high' : 'low'}, RD5 ${c.on5 ? 'high' : 'low'}`);
		if (c.kind === 'read' || c.kind === 'line') {
			if (stage === 0) return;
			const good = d.oe === 0xff && (c.kind === 'line' || d.val === c.expect);
			const said = (x) => (x.oe === 0xff ? '$' + hex(x.val, 2) : `not driven (oe ${x.oe.toString(2)})`);
			if (stage === 1) { c.s1 = good; c.d1 = d; c.early = readyAt === null && o.menu; return; }
			if (c.early && c.n < freeTo) {	// before the menu is served, in the 2 ms after the reset hold
				st.early++;
				if (!c.d1.oe && !d.oe) st.earlyFloat++;
				else if (good && c.s1) st.earlyRight++;
				else { st.earlyWrong++; bad(`${desc(c)} before the menu was served: ${said(c.d1)} and ${said(d)}, want nothing or $${hex(c.expect, 2)}`); }
				return;
			}
			if (c.kind === 'line') { if (good && c.s1) st.line++; else { st.lineBad++; bad(`${desc(c)} (diag_text, the firmware's line): ${said(c.d1)}, then ${said(d)}`); } return; }
			if (good && c.s1) { st.right++; if (c.dma) st.antic++; }
			else if (good) { st.late++; bad(`${desc(c)} late: ${said(c.d1)} 70 ns before PHI2's fall, $${hex(c.expect, 2)} only after it`); }
			else { st.wrong++; bad(`${desc(c)}: ${said(c.d1)} 70 ns before PHI2's fall, ${said(d)} after it, want $${hex(c.expect, 2)}`); }
		} else if (c.kind === 'menu') { if (stage === 1) st.menuReads++; }
		else if (d.oe !== 0 && c.romw && s5writes) { if (!c.drove) { c.drove = true; st.romwDriven++; } }
		else if (d.oe !== 0) {
			results.contention++;
			if (!c.drove) { c.drove = true; if (st.out++ < 4) fail(`${desc(c)} (${c.region}): the cart drives D0-D7 (oe ${d.oe.toString(2)}) at the ${['first', 'second', 'third'][stage]} point`); }
		}
	};
	// the least time a read's byte was on the bus before the cycle's end, by kind of read
	st.lead = (c, p, ns) => {
		if (c.early && c.n < freeTo) return;
		const key = (c.dma ? 'ANTIC ' : '6502 ') + (p && p.expect !== undefined ? 'after a read' : 'first') + (c.region === 's4' ? ' $8000' : ' $A000');
		const e = st.leads[key] || (st.leads[key] = [Infinity, 0, 0]);
		if (ns < e[0]) e[0] = ns;
		e[1]++; if (ns < 70) e[2]++;
	};
	// the verdict, once the run is over (its own failures added to the run's)
	let verdict = null;
	st.passed = () => {
		if (verdict !== null) return verdict;
		const why = [];
		if (st.err) why.push(st.err);
		if (!st.done) why.push('the trace was not played to its end');
		if (o.menu) {
			st.fw = { count: readRam32(symbolAt('cmd_count')), last: readRam32(symbolAt('cmd_last4')) & 0xff };
			if (st.cmd === null) why.push('the trace has no write to $D5DF (the menu\'s first command)');
			else if (st.fw.count !== 1 || st.fw.last !== st.cmd) why.push(`the trace's command $${hex(st.cmd, 2)}: the firmware took ${st.fw.count} command(s), the last $${hex(st.fw.last, 2)}`);
		}
		if (o.endCheck) { const m = o.endCheck(); if (m) why.push(m); }
		why.forEach((w) => fail(w));
		verdict = why.length === 0 && !st.stopped && !st.wrong && !st.late && !st.earlyWrong && !st.lineBad && !st.out && !st.rd;
		return verdict;
	};
	st.report = () => {
		const reads = st.right + st.wrong + st.late, wall = ((st.wall1 ?? performance.now()) - (st.wall0 ?? WALL0)) / 1000, pico = ((st.t1 ?? sim.clock.nanos) - (st.t0 ?? 0)) / 1e6;
		console.log(`  replay of ${file.split(/[\\/]/).pop()} (${r.machine === 'xl' ? 'an XL/XE' : 'a 400/800'}, "${r.name}", reset hold ${r.hold} clocks): ${o.menu ? 'from power-on' : `from clock ${first}, its first fetch of $${hex(o.from)} (the cold start COLDSV jumps to), after ACTIVATE and the menu's two JMPs`}; ${st.cycles} cycles played, to clock ${st.last}${st.gaps ? `; ${st.gaps} clocks the trace skipped (played as idle)` : ''}${r.complete ? '' : st.stopped ? '; stopped there, before the trace\'s end (its end mark not read)' : '; NO END MARK (cut short)'}`);
		if (st.poked) console.log(`    replaypoke: clock ${st.poked.n}, a ${st.poked.rw ? 'read' : 'write'} of $${hex(st.poked.addr)}: the trace's $${hex(st.poked.was, 2)} played as $${hex(st.poked.was ^ 0xff, 2)}`);
		console.log(`    the cartridge's reads: ${reads} checked: right ${st.right}, wrong ${st.wrong}, late ${st.late} (ANTIC's: ${st.antic} right)${st.stopped ? '; STOPPED after 20 bad' : ''}`);
		if (o.menu) {
			console.log(`    before the menu was served, in the 2 ms after the reset hold (the bus floats there on the machine): ${st.early} reads: ${st.earlyFloat} not driven, ${st.earlyRight} driven right, ${st.earlyWrong} driven wrong`);
			console.log(`    diag_text (the firmware's own line, not compared): ${st.line} reads driven${st.lineBad ? `, ${st.lineBad} not` : ''}; $D5xx reads the menu answers (not compared: the trace's 8K cartridge has none): ${st.menuReads}`);
		}
		console.log(`    the bus driven out of turn: ${st.out} cycles; RD4/RD5 not as the cartridge holds them: ${st.rd} accesses`);
		if (st.romw) console.log(`    the 6502's writes to the cartridge's ROM: ${st.romw}${s5writes ? `; the cart drove D0-D7 in ${st.romwDriven} of them (s5writes: let off, a fight with the 6502's write: the menu loop answers every S5 cycle)` : ' (checked as the other cycles)'}`);
		console.log(`    the trace against the model: ${st.imageDiffers} cartridge bytes differ${st.imageDiffers ? ` (${st.imageFirst.join('; ')})` : ''}, ${st.selDiffers} cycles' selects${st.selDiffers ? ` (${st.selFirst.join('; ')})` : ''}${o.menu ? '' : `; ${st.switches} bank switches, ${st.offs} off`}`);
		if (o.menu && st.fw) console.log(`    the trace's command: $D5DF = ${st.cmd === null ? 'none' : `$${hex(st.cmd, 2)} at clock ${st.cmdAt}`}; the firmware took ${st.fw.count}, the last $${hex(st.fw.last, 2)}`);
		console.log(`    the replay: ${pico.toFixed(1)} ms of the Pico's time in ${wall.toFixed(1)} s: ${(pico / wall).toFixed(1)} Pico ms per wall second`);
		for (const [key, [least, n, under]] of Object.entries(st.leads).sort()) console.log(`    ${key}: ${n} reads, the byte on the bus ${least.toFixed(0)} ns before the cycle's end at the least${under ? `, ${under} under 70 ns` : ''}`);
	};
	return st;
};

/*
 lockstep - the Atari simulator and this one run cycle by cycle together (the diag repo, atari-diag-cassettes:
 tools/sim.py --cycles --pico UF2 --picofs IMG starts this file with it; its docs/design/cycle-trace-format.md,
 "The lockstep's pipe"). The standard input is the cycle trace as the simulator makes it, from power-on (the
 header, a record a cycle, the end mark: trace.mjs reads it as a stream); the trace's clock 0 is the Pico's
 power-on (reset=por). Each record is played on the pins with this file's waveforms and options. No script: the
 real OS and the menu's own 6502 code run there, and what they read from the cartridge is what the Pico drove.
   - A record with bit 6 of its flags set (ask) is answered on the standard output, 4 bytes, once its cycle's
     last check point has passed (5 ns after PHI2's fall): the clock's low 8 bits; the byte; the flags; 0.
     The flags: bit 0 the cart drove all of D0-D7 with one byte at both check points (70 ns before PHI2's fall
     and 5 ns after: the byte is it); bit 1 RD4 high, bit 2 RD5 high (at the first of those points); bit 3 late:
     the byte was not there at the first point and was at the second (the byte is that one), or was there and
     gone, or only some lines were driven; bit 4 the big cart's read loop runs (the cartridge is the image now,
     no longer the menu). The simulator sends the next record only after it has the answer, so this side holds
     the next cycle's first instants (the last cycle's address is still on the bus then) until it has sent it.
   - The simulator asks for every access to $8000-$BFFF, every read of $D5xx, and an XL/XE's reads of TRIG3.
     Its S4 and S5 flags are by the address alone on both machines: on an XL/XE the MMU is here, S4 and S5 low
     only while the Pico holds RD4 and RD5 high, as the pins are at each instant.
   - Nothing is a wrong byte for the Atari: it reads what came. This side still compares, for the report and
     the verdict: the cartridge's model is the menu ROM (rom.h; diag_text's 22 bytes are the firmware's own
     line, $D5xx reads the menu's: not compared), and from the read loop's start the image (bigcart=T
     bcimg=FILE fs=IMG: the image the menu opens; cartModel, switched by the $D5xx accesses). A read the model
     says is the cartridge's: right, wrong, late, or not driven; any other cycle: D0-D7 not driven (out of
     turn). While the menu's bus scan runs (from its $D5DF write of $30 to the $D5D0 read that gives $A5) the
     firmware tries sample points that can't work, on purpose: those cycles are counted apart and fail nothing.
     Reads before the menu is served that nothing drives are counted apart too (the bus floats there).
   - s5writes: as in the replay (the menu loop drives the 6502's writes to $A000-$BFFF: counted apart, let off
     only with the option).
   - b3on (a 400/800 with 32K, where the firmware turns bank 3's RAM on by itself): the engines' read loop is
     the 16K one (as in every b3on run), and from the menu's command $33 on the cart is RAM where the model shows
     no ROM at $8000-$BFFF and the Pico holds that half's RD line high: a read there must give the byte last
     written there over the bus (a place not written before is learnt), in time; counted apart, and wrong, late
     or not driven fails the run.
   - pollchange: a poll of $D500 by the menu in whose cycle the cart's answer began or changed (nothing driven, or
     one byte, 70 ns before PHI2's fall, and another byte 5 ns after it) is counted apart and let off, only with
     the option: the cart goes back to serving $D5xx, or sets its status, at an instant of its own, and the
     menu's wait takes any byte but $11 as "not yet" and polls again. Seen once a run with bank 3's RAM on, at the
     end of the command $33 ($06, then $11), and in some XL/XE runs at the end of the command $31 (not driven,
     then $06): whether a poll meets that instant depends on how long the Pico's start took.
   - lateat=CLOCK (a control): the first asked read from that clock on that the cart answers is judged at the
     first check point's place 40 ns into PHI2 in place of 70 ns before its fall, where the byte isn't there
     yet: it is answered as late.
 The verdict: the end mark read; outside the scan no read wrong, late or missing after the menu is served and
 nothing out of turn; with a big cart started, the engines' state at the end as the bigcart runs check it.
*/
const makeLockstep = (o) => {
	if (!mapPath) throw new Error('lockstep: the map file is needed (the menu flag)');
	if (resetOpt !== 'por') throw new Error('lockstep: the trace starts at power-on, so reset=por');
	const r = new TraceReader(0, 1 << 16);
	if (r.machine !== (mode === 'xl' ? 'xl' : 'ras')) throw new Error(`lockstep: the simulator's machine is ${r.machine === 'xl' ? 'an XL/XE' : 'a 400/800'}, and this bus is ${mode}`);
	const hex = (v, n = 4) => v.toString(16).padStart(n, '0');
	const s5writes = opts.includes('s5writes'), lateAt = optNum('lateat', -1);
	// b3on (a 400/800 with 32K: the firmware turns bank 3's RAM on by itself, the menu's command $33): from that
	// command on, where the model shows no ROM at $8000-$BFFF and the Pico holds that half's RD line high, the
	// cart is RAM: a read must give the byte last written there over the bus (a place not written yet: learnt)
	// pollchange: a poll of $D500 by the menu in whose cycle the cart's answer began or changed (nothing, or one byte,
	// 70 ns before PHI2's fall and another 5 ns after it) is counted apart and let off: the menu's wait takes any
	// byte but $11 as "not yet" and polls again
	const pollchange = opts.includes('pollchange');
	const b3opt = opts.includes('b3on') && mode !== 'xl', b3ram = new Int16Array(0x4000).fill(-1);
	let M = menuModel, menu = true;	// (the cartridge's model: the menu ROM, then the image once its read loop runs)
	// xexcheck=FILE: the XEX feed from ACTIVATE ($D5DF = $FF) on: the page from the loader's $D500/$D501 writes (as the
	// feed has it), each $D5xx read the file's byte there (past its end: not compared)
	const xf = (opts.find((x) => x.startsWith('xexcheck=')) || '') ? readFileSync(opts.find((x) => x.startsWith('xexcheck=')).slice(9)) : null;
	let xon = false, xpage = 0;
	const st = { replay: true, lockstep: true, menu: true, done: false, err: null, cut: false, passes: 0, floats: 0, leads: {}, cycles: 0, gaps: 0, asks: 0, bad: 0,
		right: 0, wrong: 0, late: 0, none: 0, antic: 0, line: 0, early: 0, menuReads: 0, menuNone: 0, out: 0, rd: 0, rdFirst: [], romw: 0, romwDriven: 0,
		scan: { on: false, runs: 0, right: 0, wrong: 0, late: 0, none: 0, out: 0, from: null, to: null }, b3: { on: false, at: null, right: 0, wrong: 0, late: 0, none: 0, learnt: 0, writes: 0 }, cmds: [], switches: 0, offs: 0, engAt: null, lated: null, pollChange: [],
		t0: null, t1: null, wall0: null, wall1: null, last: -1 };
	st.errors = () => [0, 0, 0];
	const desc = (c) => `clock ${c.n} (${(c.n / 1789.773).toFixed(3)} ms) ${c.dma ? 'ANTIC' : '6502'} ${c.rw ? 'read' : 'write'} $${hex(c.addr)}`;
	const lineAt = (a) => a >= 0xa000 + BANNER_GAP[0] && a < 0xa000 + BANNER_GAP[1];
	const pin = (p) => !!(mcu.gpio[p].outputEnable && mcu.gpio[p].outputValue);
	// the bus scan's map as the cart leaves it for the menu, $D560's 40 characters
	const scanMap = () => { const d5 = symbolAt('cart_d5xx') - 0x20000000; return [...mcu.sram.subarray(d5 + 0x60, d5 + 0x60 + 40)].map((v) => (v >= 32 && v < 127 ? String.fromCharCode(v) : v ? '?' : ' ')).join('').trimEnd(); };
	let prev = null, ended = false, endAt = null, held = null;
	const stop = () => { if (st.t1 === null) { st.t1 = sim.clock.nanos; st.wall1 = performance.now(); } st.done = true; };
	// a record: the bus cycle the pins show, and what the model says of it
	const cycle = (x) => {
		if (menu && o.big && o.big.on()) { menu = false; M = o.big.model; st.engAt = x.n; }
		const c = { rp: true, cpu: true, n: x.n, addr: x.addr, rw: x.rw, dma: x.who === 'dma', idle: x.who === 'idle', ask: x.ask, menu, scan: st.scan.on,
			region: x.s5 ? 's5' : x.s4 ? 's4' : x.cctl ? 'cctl' : 'ram' };
		c.on4 = !!M.lo; c.on5 = !!M.hi;
		const img = c.idle ? -1 : M.byte(x.addr);
		const xi = xf && xon && x.cctl && x.rw && !c.idle ? (xpage & 0xffff) * 256 + (x.addr & 0xff) : -1;
		if (xi >= 0 && xi < xf.length) { c.kind = 'xex'; c.expect = xf[xi]; c.xi = xi; }
		else if (x.rw && img >= 0) { if (menu && lineAt(x.addr)) c.kind = 'line'; else { c.kind = 'read'; c.expect = img; } }
		else if (x.rw && x.cctl && menu && !c.idle) { c.kind = 'menu'; c.cartread = true; }
		else { c.kind = 'quiet'; if (x.rw) c.bus = x.data; }
		if (st.b3.on && c.kind === 'quiet' && !c.idle && (x.s4 || x.s5) && img < 0) c.b3 = true;	// (bank 3's RAM, if its RD line is high)
		if (!x.rw) c.data = x.data;
		if (!x.rw && img >= 0) { c.romw = true; st.romw++; }	// (a write to the cartridge's own ROM: s5writes)
		if (x.cctl && !c.idle) {
			if (!menu) { const was = M.state(); M.cctl(x.addr & 0xff, !x.rw, x.data); if (M.state() !== was) { st.switches++; if (!M.hi && !M.lo) st.offs++; } }
			else if (!x.rw && x.addr === 0xd5df) c.cmd = x.data;	// (a command of the menu's)
			if (xf && !x.rw) { if (x.addr === 0xd5df && x.data === 0xff) xon = true; else if (xon && (x.addr & 0xff) === 0) xpage = (xpage & 0xff00) | x.data; else if (xon && (x.addr & 0xff) === 1) xpage = (xpage & 0xff) | (x.data << 8); }
		}
		if (x.s4 && !menu) M.s4(x.addr);
		if (prev && prev.addr === c.addr && prev.region === c.region && prev.rw === c.rw && prev.dma === c.dma && prev.idle === c.idle) c.hold = true;
		prev = c;
		return c;
	};
	// the next cycle from the pipe (a read of it waits for the simulator)
	const next = (n) => {
		if (!held && !ended) { held = r.next(); if (!held) { ended = true; endAt = n; if (!r.complete) st.err = 'the pipe ended with no end mark (the simulator stopped early)'; } }
		if (ended) return { after: true, rp: true, addr: 0x0600 + (n & 0xff), region: 'ram', rw: 1, kind: 'quiet' };	// after the trace: nothing checked
		if (held.n < n) throw new Error(`lockstep: the record's clock ${held.n} after cycle ${n}`);
		if (held.n > n) { st.gaps++; return cycle({ n, addr: 0xffff, data: 0xff, rw: 1, s4: false, s5: false, cctl: false, who: 'idle', ask: false }); }	// (a clock the simulator skipped: SIOV's)
		const c = cycle(held);
		held = null; st.cycles++; st.last = c.n;
		return c;
	};
	const WIN = 1024, win = new Array(WIN);
	let gened = 0, asked = null, slot = null;	// (asked: the cycle whose answer isn't sent yet; slot: the cycle after it, its record still to come)
	st.at = (n) => {
		if (st.t0 === null) { st.t0 = sim.clock.nanos; st.wall0 = performance.now(); }
		if (n <= gened - WIN) throw new Error(`lockstep: cycle ${n} asked for after ${gened}`);
		while (gened <= n) {
			let c;
			if (asked) {
				// the simulator waits for the answer before it sends this cycle: until then the last cycle's address
				// stays (as it does on the bus in a cycle's first instants)
				if (slot) throw new Error(`lockstep: cycle ${gened} wanted before cycle ${asked.n}'s answer was sent`);
				c = slot = { pending: true, rp: true, addr: asked.addr, region: asked.region, rw: asked.rw, hold: true, kind: 'quiet' };
			} else {
				c = next(gened);
				if (c.ask) asked = c;
				if (c.after && gened >= endAt + 4) stop();
			}
			win[gened % WIN] = c; gened++;
		}
		return win[n % WIN];
	};
	const out = Buffer.alloc(4);
	const answer = (c, a) => {
		out[0] = c.n & 0xff; out[1] = a.data >= 0 ? a.data : 0;
		out[2] = (a.data >= 0 ? 1 : 0) | (c.r4 ? 2 : 0) | (c.r5 ? 4 : 0) | (a.late ? 8 : 0) | (o.big && o.big.on() ? 16 : 0); out[3] = 0;
		for (let done = 0; done < 4;) {
			try { done += writeSync(1, out, done, 4 - done); } catch (e) { if (e.code !== 'EAGAIN') throw e; }
		}
		st.asks++;
		asked = null;
		if (slot) {	// the cycle after it was begun already: its record now
			const p = slot, k = gened - 1;
			slot = null;
			const real = next(k);
			for (const key of Object.keys(p)) delete p[key];
			Object.assign(p, real);
			if (prev === real) prev = p;
			if (p.ask) asked = p;
			if (p.after && k >= endAt + 4) stop();
		}
	};
	const bad = (msg) => { st.bad++; fail(msg); };
	const said = (x) => (x.oe === 0xff ? '$' + hex(x.val, 2) : x.oe ? `half driven (oe ${x.oe.toString(2)})` : 'not driven');
	// runChecks: each cycle at its three points (stage 0: 40 ns into PHI2; 1: 70 ns before its fall; 2: 5 ns after)
	st.check = (c, k, stage, d) => {
		if (c.pending) throw new Error(`lockstep: cycle ${k} checked before its record came`);
		if (c.after) return;
		if (stage === 0) c.d0 = d;
		if (stage === 1) {
			c.d1 = d; c.r4 = pin(RD4); c.r5 = pin(RD5);
			// (an XL/XE's MMU: the cartridge's 8K is selected only while its RD line is high)
			c.sel = c.region === 'cctl' || (c.region === 's5' && (mode !== 'xl' || c.r5)) || (c.region === 's4' && (mode !== 'xl' || c.r4));
			if (c.cmd !== undefined) {
				st.cmds.push(c.cmd);
				if (st.scan.to !== null && st.scan.map === undefined) st.scan.map = scanMap();	// (the menu has read it; its later commands use the window)
				if (c.cmd === 0x30) { st.scan.on = true; st.scan.runs++; if (st.scan.from === null) st.scan.from = c.n; }
				if (c.cmd === 0xff && o.big) o.big.activate();
				if (c.cmd === 0x33 && b3opt && !st.b3.on) { st.b3.on = true; st.b3.at = c.n; }
			}
			c.ram = !!c.b3 && (c.region === 's4' ? c.r4 : c.r5);
			if (c.ram && !c.rw) { b3ram[c.addr - 0x8000] = c.data; st.b3.writes++; }
			if ((c.region === 's4' || c.region === 's5') && readyAt !== null && (c.r4 !== c.on4 || c.r5 !== c.on5) && st.rd++ < 3)
				st.rdFirst.push(`${desc(c)}: RD4 ${c.r4 ? 'high' : 'low'}, RD5 ${c.r5 ? 'high' : 'low'}`);
			// lateat=: this read judged at the first point's place (40 ns into PHI2)
			if (lateAt >= 0 && c.n >= lateAt && st.lated === null && c.ask && c.rw && c.sel && c.kind !== 'quiet' && d.oe === 0xff && c.d0.oe !== 0xff) {
				st.lated = { n: c.n, addr: c.addr, val: d.val };
				c.d1 = c.d0;
			}
		}
		const ramRead = !!c.b3 && c.rw && (stage === 0 || c.ram);
		const cart = c.kind !== 'quiet' && (stage === 0 || c.sel);
		if (!cart && !ramRead && d.oe !== 0 && !c.drove) {
			// D0-D7 driven in a cycle that isn't a read of the cartridge's
			c.drove = true;
			if (c.romw && s5writes) st.romwDriven++;
			else if (c.scan) st.scan.out++;
			else { results.contention++; if (st.out++ < 4) fail(`${desc(c)} (${c.region}): the cart drives D0-D7 (oe ${d.oe.toString(2)}) at the ${['first', 'second', 'third'][stage]} point`); }
		}
		if (stage !== 2) return;
		// what the cart did in this cycle: the byte at both points; late; or nothing
		const d1 = c.d1, a = { data: -1, late: false };
		if (d1.oe === 0xff && d.oe === 0xff && d1.val === d.val) a.data = d.val;
		else if (d.oe === 0xff) { a.data = d.val; a.late = true; }
		else if (d1.oe || d.oe) a.late = true;
		if (ramRead) {
			const t = st.b3, want = b3ram[c.addr - 0x8000];
			if (a.late) { t.late++; bad(`${desc(c)} (bank 3's RAM) late: ${said(d1)} 70 ns before PHI2's fall, ${said(d)} after it`); }
			else if (a.data < 0) { t.none++; bad(`${desc(c)} (bank 3's RAM): not driven`); }
			else if (want < 0) { t.learnt++; b3ram[c.addr - 0x8000] = a.data; }
			else if (a.data === want) t.right++;
			else { t.wrong++; bad(`${desc(c)} (bank 3's RAM): $${hex(a.data, 2)}, last written $${hex(want, 2)}`); }
		} else if (c.kind === 'xex') {
			const t = st.xex || (st.xex = { right: 0, wrong: 0, late: 0, none: 0 });
			const bad = (m) => { if (t.wrong + t.late + t.none <= 12) fail(m); };	// (the first 12; the counts all)
			if (a.late) { t.late++; bad(`${desc(c)} (the XEX's byte ${c.xi}) late: ${said(d1)} 70 ns before PHI2's fall, ${said(d)} after it`); }
			else if (a.data < 0) { t.none++; bad(`${desc(c)} (the XEX's byte ${c.xi}): not driven`); }
			else if (a.data === c.expect) t.right++;
			else { t.wrong++; bad(`${desc(c)}: $${hex(a.data, 2)}, the XEX's byte ${c.xi} is $${hex(c.expect, 2)}`); }
		} else if (c.kind === 'menu') {
			st.menuReads++;
			if (a.late && pollchange && !c.scan && c.addr === 0xd500) st.pollChange.push(`clock ${c.n}: ${said(d1)} then ${said(d)}`);
			else if (a.late) { (c.scan ? st.scan : st).late++; if (!c.scan) bad(`${desc(c)} late: ${said(d1)} 70 ns before PHI2's fall, ${said(d)} after it`); }
			else if (a.data < 0) st.menuNone++;
			else if (c.addr === 0xd5d0 && a.data === 0xa5 && st.scan.on) { st.scan.on = false; st.scan.to = c.n; }	// (the scan is over)
		} else if (cart) {
			const t = c.scan ? st.scan : st;
			if (readyAt === null && c.menu && a.data < 0 && !a.late) st.early++;	// (before the menu is served: the bus floats)
			else if (a.late) { t.late++; if (!c.scan) bad(`${desc(c)} late: ${said(d1)} 70 ns before PHI2's fall, ${said(d)} after it${st.lated && st.lated.n === c.n ? ' (lateat=: the first point taken 40 ns into PHI2)' : ''}`); }
			else if (a.data < 0) { t.none++; if (!c.scan) bad(`${desc(c)}: not driven, want $${hex(c.kind === 'line' ? 0 : c.expect, 2)}${c.kind === 'line' ? ' (diag_text)' : ''}`); }
			else if (c.kind === 'line') st.line++;
			else if (a.data === c.expect) { t.right++; if (c.dma && !c.scan) st.antic++; }
			else { t.wrong++; if (!c.scan) bad(`${desc(c)}: $${hex(a.data, 2)}, the ${c.menu ? 'menu ROM' : 'image'} has $${hex(c.expect, 2)}`); }
		}
		if (c.ask) answer(c, a);
	};
	// the least time a read's byte was on the bus before the cycle's end, by kind of read (outside the scan)
	st.lead = (c, p, ns) => {
		if (c.scan || !c.sel || (readyAt === null && c.menu)) return;
		const key = (c.dma ? 'ANTIC ' : '6502 ') + (p && p.expect !== undefined ? 'after a read' : 'first') + (c.region === 's4' ? ' $8000' : ' $A000') + (c.menu ? ' (the menu)' : '');
		const e = st.leads[key] || (st.leads[key] = [Infinity, 0, 0]);
		if (ns < e[0]) e[0] = ns;
		e[1]++; if (ns < 70) e[2]++;
	};
	let verdict = null;
	st.passed = () => {
		if (verdict !== null) return verdict;
		const why = [];
		if (st.err) why.push(st.err);
		if (!st.done) why.push('the run did not come to its end mark');
		if (o.big && st.engAt !== null) { const m = o.big.endCheck(); if (m) why.push(m); }
		why.forEach((w) => fail(w));
		verdict = why.length === 0 && !st.wrong && !st.late && !st.none && !st.out && !st.b3.wrong && !st.b3.late && !st.b3.none && !(st.xex && (st.xex.wrong || st.xex.late || st.xex.none)) && !(xf && !st.xex);
		return verdict;
	};
	st.report = () => {
		const wall = ((st.wall1 ?? performance.now()) - (st.wall0 ?? WALL0)) / 1000, pico = ((st.t1 ?? sim.clock.nanos) - (st.t0 ?? 0)) / 1e6, sc = st.scan;
		console.log(`  lockstep with the Atari simulator (${r.machine === 'xl' ? 'an XL/XE' : 'a 400/800'}, "${r.name}", reset hold ${r.hold} clocks): from power-on; ${st.cycles} cycles, to clock ${st.last}${st.gaps ? `; ${st.gaps} clocks the simulator skipped (played as idle)` : ''}; ${st.asks} answered${r.complete ? '' : '; NO END MARK (the simulator stopped early)'}`);
		if (st.lated) console.log(`    lateat: clock ${st.lated.n}, the read of $${hex(st.lated.addr)}: $${hex(st.lated.val, 2)} was there 70 ns before PHI2's fall; judged 40 ns into PHI2, where it wasn't: answered as late`);
		console.log(`    the menu's commands ($D5DF): ${st.cmds.length ? st.cmds.map((v) => hex(v, 2)).join(' ') : 'none'}; the firmware's cmd_count ${readRam32(symbolAt('cmd_count'))}`);
		console.log(`    the cartridge's reads, outside the bus scan: right ${st.right} (ANTIC's: ${st.antic}), wrong ${st.wrong}, late ${st.late}, not driven ${st.none}; diag_text (not compared) ${st.line}; before the menu was served and not driven ${st.early}`);
		console.log(`    $D5xx reads of the menu's (not compared): ${st.menuReads}, ${st.menuNone} of them not driven (the cart at work on a command)`);
		if (xf) console.log(`    the XEX feed (xexcheck=, ${xf.length} bytes): ${st.xex ? `right ${st.xex.right}, wrong ${st.xex.wrong}, late ${st.xex.late}, not driven ${st.xex.none}` : 'never read'}; core 0's flash loads: ${big && big.guard ? `${big.guard.fromCache} cache hits, ${big.guard.fromFlash} misses` : '?'}; core 1's lines ${big && big.c1 ? big.c1.lines | 0 : '?'}`);
		if (pollchange || st.pollChange.length) console.log(`    $D500 polls of the menu's in whose cycle the answer began or changed (pollchange: let off, the menu polls again): ${st.pollChange.length}${st.pollChange.length ? ` (${st.pollChange.slice(0, 4).join('; ')})` : ''}`);
		console.log(`    the bus scan: ${sc.runs ? `${sc.runs} run${sc.runs > 1 ? 's' : ''}, clock ${sc.from} to ${sc.to === null ? '(not ended)' : sc.to}${sc.to === null ? '' : ` (${((sc.to - sc.from) / 1789.773).toFixed(0)} ms)`}: the model's reads right ${sc.right}, wrong ${sc.wrong}, late ${sc.late}, not driven ${sc.none}; ${sc.out} other cycles driven (its sample points on trial: nothing fails)` : 'none'}`);
		if (sc.runs) console.log(`    the scan's map ($D560): "${sc.map ?? (sc.to === null ? '' : scanMap())}"`);
		console.log(`    the bus driven out of turn, outside the scan: ${st.out} cycles; RD4/RD5 not as the model holds them, once the menu was served: ${st.rd} accesses${st.rd ? ` (${st.rdFirst.join('; ')}; reported, not a failure)` : ''}`);
		if (st.romw) console.log(`    the 6502's writes to the cartridge's ROM: ${st.romw}${s5writes ? `; the cart drove D0-D7 in ${st.romwDriven} of them (s5writes: let off, a fight with the 6502's write: the menu loop answers every S5 cycle)` : ' (checked as the other cycles)'}`);
		if (b3opt) console.log(`    bank 3's RAM (b3on): ${st.b3.at === null ? 'never turned on (no command $33)' : `from clock ${st.b3.at} (the menu's command $33): ${st.b3.writes} writes; reads right ${st.b3.right}, wrong ${st.b3.wrong}, late ${st.b3.late}, not driven ${st.b3.none}; ${st.b3.learnt} of places not written before (learnt)`}`);
		console.log(`    the cartridge: ${st.engAt === null ? 'the menu to the end' : `the image from clock ${st.engAt} (${(st.engAt / 1789773).toFixed(4)} s: the read loop running); ${st.switches} bank switches, ${st.offs} off`}`);
		console.log(`    the lockstep: ${pico.toFixed(1)} ms of the Pico's time in ${wall.toFixed(1)} s: ${(pico / wall).toFixed(1)} Pico ms per wall second`);
		for (const [key, [least, n, under]] of Object.entries(st.leads).sort()) console.log(`    ${key}: ${n} reads, the byte on the bus ${least.toFixed(0)} ns before the cycle's end at the least${under ? `, ${under} under 70 ns` : ''}`);
	};
	return st;
};

const bigOpt = opts.find((x) => x.startsWith('bigcart='));
const BIG_DIV = 2;
let big = null, bigExtra = 0, bigCyc = 0;
if (bigOpt && !engine) {
	const type = Number(bigOpt.slice(8));
	// bigcart=xex (fs=flashfs-x.img: BIGXEX.XEX, 135,468 bytes of BIGPAT, alone): THE FEED from flash (bigcart.h; the RAM
	// design's step 3, v0.3.14): OPEN_ITEM's preflight and answer 2 with the size; ACTIVATE; core 0 in the feed's loop
	// (feed_XEX_loader, its _ras), core 1 in xex_ahead reading the next page into the XIP cache model; the loader's
	// pages read as ReadBuffer reads them (the script below). Every byte core 0 loads must be a cache hit, none
	// waiting behind core 1's read
	const xexMode = bigOpt === 'bigcart=xex';
	// (idx: the CAR's place in the image's directory, BIG30.CAR to BIG75.CAR by name; byAddr: the bank from the
	// address of any $D5xx access, else from the byte written there)
	const BT0 = { 30: { idx: 0, size: 262144, bank: 16384, banks: 16, start: 0, fam: 's4s5', fn: 'bc_run_s4s5' },
		31: { idx: 1, size: 524288, bank: 16384, banks: 32, start: 0, fam: 's4s5', fn: 'bc_run_16k' },
		32: { idx: 2, size: 1048576, bank: 16384, banks: 64, start: 0, fam: 's4s5', fn: 'bc_run_16k' },
		42: { idx: 3, size: 1048576, bank: 8192, banks: 128, start: 127, fam: 's5', fn: 'bc_run_s5', byAddr: true },
		61: { idx: 4, size: 2097152, bank: 16384, banks: 128, start: 0, fam: 's4s5', fn: 'bc_run_16k', byAddr: true },
		63: { idx: 0, size: 4194304, bank: 16384, banks: 256, start: 254, fam: 's4s5', fn: 'bc_run_16k' },	// (fs=flashfs-4m.img: BIG63.CAR alone)
		64: { idx: 5, size: 2097152, bank: 16384, banks: 128, start: 0, fam: 's4s5', fn: 'bc_run_16k' },
		75: { idx: 6, size: 1048576, bank: 8192, banks: 128, start: 0, fam: 's5', fn: 'bc_run_s5', byAddr: true } }[type];
	let NFILES = type === 63 || xexMode ? 1 : 7;
	const ras = mode !== 'xl', buf16 = true;	// (the one engine, with its buffer, on both machines; ras: a 400/800: bank 3, the $9FFC patch, the scan's sample point)
	// famfs: fs=flashfs-fam.img (run_tests.sh: a CAR of every type up to 128K and of the new larger ones, F01.CAR
	// to F111.CAR, then files without a header, R016.ROM to R128.ROM), or fs=flashfs-pick.img (PICK_NAMES: a CAR named
	// .BIN, H45.BIN, and one named .ROM, H33.ROM: each opened at once as its header says; files without one: R008.BIN, 8K,
	// made as a Low bank 8K image; R002.BIN, 2K; R003.ROM, 3K; R016.CAR, R016.ROM's bytes named .CAR; R040.ROM, 40K;
	// R256.ROM, 256K; W064.ROM, 64K with its start block in its first 8K; and W016.CAR, 16K that starts with type 2's CAR header): bigcart= that type, or the file's key: rom16,
	// wil64, rom32, rom64, rom128, rom256, bin8, bin2, rom3, car16, rom40, wcar16; hbin45, hrom33. A file without a header: with
	// a type of its size here the type list (pickList: its rows' names, "Atari 2600" the last), then OPEN_ITEM of the row of pick=T
	// (default the first: the guess; rom256 with rightslot: J(atari)Cart 256K, the one allowed), and the cartridge must be that
	// type; with none the guess's refusal (rightslot on a 400/800, BIGCART_MSG_SLOT: rom40's Bounty Bob), or with no type of the
	// size, no 2600's either (rom3), "Unsupported ROM size ";
	// wcar16 "CAR file is wrong size". pickesc: ESC in the list first (below). resume (with reset=por): Remember's record
	// has the file and pickrec=T in its byte 15 (default pick='s): RESUME must start it as that type if it is one of the
	// size's list here, else as the guess, its group's row (an older record's member type, 13 or 2, is 34 or 26; its
// refusal: a 16K remembered as 2 with rightslot), no list; pick=T: the type
	// expected. bcas=T: a control, the script's model type T whatever the firmware was asked for
	const FAM = [[1, 8], [2, 16], [3, 16], [8, 64], [9, 64], [10, 64], [11, 64], [12, 32], [13, 64], [14, 128], [15, 16], [17, 128], [18, 40], [22, 32], [23, 256], [24, 512], [25, 1024],
		[26, 16], [27, 32], [28, 64], [29, 128], [33, 32], [34, 64], [35, 128], [36, 256], [37, 512], [38, 1024], [39, 8], [40, 16], [41, 128], [43, 128], [44, 8], [45, 16], [46, 4],
		[50, 64], [51, 128], [52, 32], [54, 128], [55, 256], [56, 512], [57, 2], [58, 4],
		[21, 8], [53, 8], [59, 4], [67, 64], [69, 32], [70, 64], [104, 8], [105, 16], [106, 32], [107, 64], [108, 128], [109, 256], [110, 512], [111, 1024]];
	const RAW = { bin2: [2, 'R002.BIN'], bin8: [8, 'R008.BIN'], rom3: [3, 'R003.ROM'], rom16: [16, 'R016.ROM'], car16: [16, 'R016.CAR'], wcar16: [16, 'W016.CAR'],
		rom32: [32, 'R032.ROM'], rom40: [40, 'R040.ROM'], rom64: [64, 'R064.ROM'], wil64: [64, 'W064.ROM'], rom128: [128, 'R128.ROM'], rom256: [256, 'R256.ROM'] };
	const HDR = { hbin45: [45, 16, 'H45.BIN'], hrom33: [33, 32, 'H33.ROM'] };
	// (the menu's directory is sorted by name: F104.CAR comes after F10.CAR)
	const famNames = (fsOpt && fsOpt.endsWith('flashfs-pick.img') ? PICK_NAMES
		: [...FAM.map((f) => `F${String(f[0]).padStart(2, '0')}.CAR`), 'R016.ROM', 'R032.ROM', 'R064.ROM', 'R128.ROM']).sort();
	let famBT = null, bcHdr = 16;
	const resume = opts.includes('resume'), esc = (opts.find((x) => x.startsWith('pickesc')) || '').slice(8) || opts.includes('pickesc');
	if (esc && !famNames.includes('F01.CAR')) throw new Error('pickesc: fs=flashfs-fam.img (F01.CAR opened after ESC)');
	if (opts.includes('famfs')) {
		const name = bigOpt.slice(8), at = (file) => { const i = famNames.indexOf(file); if (i < 0) throw new Error(`no ${file} in ${fsOpt}`); return i; };
		NFILES = famNames.length;
		for (const [t, k] of FAM) if ((BC_TYPES.find((x) => x.type === t) || {}).size !== k * 1024) throw new Error(`bigcart.h's table as read here: type ${t} isn't ${k}K`);
		if (RAW[name]) {
			// (its bytes: the pattern, 0 at the place the OS reads as $9FFC; R008.BIN a start address there, $8010 at $9FFE.)
			// None here: no list (cands null), the guess's refusal (want below), or no type: 'size'.
			// RESUME: no list, pickrec's type if one of the size's here, else the guess
			// The start block ($A010, 0, 4, $A010) at the end of R016 to R128, of W064.ROM's first 8K; the others have none
			const [k, file] = RAW[name], raw = k === 8 ? R008 : { 0x1ffc: 0 };
			if (/^(rom16|car16|rom32|rom64|wil64|rom128)$/.test(name)) [0x10, 0xa0, 0, 4, 0x10, 0xa0].forEach((b, i) => { raw[(name === 'wil64' ? 8192 : k * 1024) - 6 + i] = b; });
			const cands = name === 'wcar16' ? [] : pickCands(k * 1024, (p) => raw[p] ?? bigPat(p)), rec = (bcGroup(BC_TYPES.find((t) => t.type === optNum('pickrec', 0))) || { type: 0 }).type;
			const pick = optNum('pick', resume && cands.some((t) => t.type === rec) ? rec : !resume && cands.length ? cands[0].type : bcGuess(k)), row = cands.length ? pickLine(cands, pick) : -1;
			if (!resume && cands.length && row < 0) throw new Error(`pick=${pick}: not in ${file}'s type list here`);
			famBT = { idx: at(file), file, size: k * 1024, type: pick, pick, cands: cands.length ? cands : null, row, raw,
				want: name === 'wcar16' ? 'carsize' : pick ? '' : 'size' };
			bcHdr = 0;
		} else if (HDR[name]) famBT = { idx: at(HDR[name][2]), file: HDR[name][2], size: HDR[name][1] * 1024, type: HDR[name][0], car: HDR[name][0] };
		else { const i = FAM.findIndex((f) => f[0] === Number(name)); if (i < 0) throw new Error(`no type ${name} in flashfs-fam.img`); famBT = { idx: famNames.indexOf(`F${String(name).padStart(2, '0')}.CAR`), size: FAM[i][1] * 1024, type: FAM[i][0], car: FAM[i][0] }; }
		if (opts.some((x) => x.startsWith('bcas='))) famBT.type = optNum('bcas', 0);
	}
	// (bcimg= with a type that isn't one of the seven: the file's own size)
	const bcImg0 = (opts.find((x) => x.startsWith('bcimg=')) || '').slice(6);
	// (xexcheck=FILE with bigcart=xex and lockstep: the XEX in fs= is that file: its size and bytes)
	const XCHK = (opts.find((x) => x.startsWith('xexcheck=')) || '') ? readFileSync(opts.find((x) => x.startsWith('xexcheck=')).slice(9)) : null;
	const BT = xexMode ? { idx: 0, file: 'BIGXEX.XEX', size: XCHK ? XCHK.length : 135468, type: 0 } : famBT || BT0 || (bcImg0 ? { idx: 0, size: readFileSync(bcImg0).length - 16 } : null);
	if (xexMode) bcHdr = 0;
	if (!BT) throw new Error(`no big cart type ${type}`);
	BT.type ??= type;	// (famfs's always has one: 0 for rom3, no type 3K)
	const hdr = readFileSync(new URL('../../source/Pico VSCode Project/a8_pico_cart/bigcart.h', import.meta.url), 'latin1');
	const def = (name) => { const m = hdr.match(new RegExp(`#define\\s+${name}\\s+"?([^"\\r\\n\\t]+)"?`)); if (!m) throw new Error(`${name} not in bigcart.h`); return m[1]; };
	const hasSym = (name) => new RegExp(`\\s${name}\\s*$`, 'm').test(readFileSync(mapPath, 'utf8'));
	// b3on (a 400/800): bank 3's RAM is on for this launch: the probe's verdict "free" and K's switch are set here
	const b3on = opts.includes('b3on');
	const M = xexMode ? { lo: false, hi: false } : cartModel(BT.type, BT.size, (p) => BIGPAT(p), ras);
	const everLo = M.lo || (BT.type >= 54 && BT.type <= 56), lo0 = M.lo, hi0 = M.hi;	// (what it shows at power-on)
	BT.fn = xexMode ? (b3on ? 'emulate_bank3' : ras ? 'feed_XEX_loader_ras' : 'feed_XEX_loader') : 'bc_read';
	if (!BT.fam) { BT.fam = everLo ? 's4s5' : 's5'; BT.bank = 8192; BT.banks = 1; BT.start = 0; }
	const want = (opts.find((x) => x.startsWith('bcwant=')) || '').slice(7) || BT.want || (mode !== 'xl' && opts.includes('rightslot') && everLo ? (BT.size > 131072 ? 'slot' : 'slot16') : mode === 'xl' && (BT.type === 21 || BT.type === 59) ? 'right' : opts.includes('bcbad') ? 'check' : hasSym(BT.fn) ? 'run' : 'noengine');
	const refused = ['slot', 'slot16', 'right', 'size', 'carsize'].includes(want);	// (load_file's message, nothing loaded)
	const RX_DELAY = Number(def('BIGCART_RX_DELAY')), PASSES = Number(def(BT.size > 2097152 ? 'BIGCART_PREFLIGHT_PASSES_BIG' : 'BIGCART_PREFLIGHT_PASSES'));
	// bcreuse: READ_CUR_DIR between OPEN_ITEM and ACTIVATE
	const reuse = opts.includes('bcreuse');
	// bcimg=FILE: the CAR in the file system is this file (your own image, with fs= an image of your own made by
	// mkflashfs from it alone): its bytes are what the bus must show, and it is the directory's entry bcidx= (0)
	const bcImg = (opts.find((x) => x.startsWith('bcimg=')) || '').slice(6);
	const bcFile = bcImg ? readFileSync(bcImg) : null;
	if (bcFile) { BT.idx = optNum('bcidx', 0); if (bcFile[7] !== BT.type || bcFile.length !== BT.size + 16) throw new Error(`${bcImg} isn't a CAR of type ${BT.type}`); }
	// (flashfs-fam.img's images have 0 at the place the OS reads as $9FFC at power-on, where the type shows $8000-$9FFF then)
	// (... and the images for $8000 only a start address there, $8010 or $9010, at $9FFE: the OS's JMP ($9FFE))
	const llo = [21, 53, 59].includes(BT.type);
	// (the file's own bytes: a CAR's as run_tests.sh made it for its header's type, car; a file without a header's: raw)
	const car = famBT ? famBT.car : 0, carLlo = [21, 53, 59].includes(car);
	const zeroAt = car && cartModel(car, BT.size, () => 0, false).lo ? (car === 18 ? 0x4ffc : carLlo ? BT.size - 4 : 0x1ffc) : -1;
	const BIGPAT = bcFile ? (p) => bcFile[16 + p] : XCHK ? (p) => XCHK[p] ?? 0 : famBT && famBT.raw ? (p) => famBT.raw[p] ?? bigPat(p)
		: (p) => (p === zeroAt ? 0 : carLlo && p === zeroAt + 2 ? 0x10 : carLlo && p === zeroAt + 3 ? 0xa0 - (BT.size >> 8) : bigPat(p));
	// (nothing of the image is kept in RAM: every byte the preflight reads is a flash read)
	const nSect = (BT.size + bcHdr + 511) >> 9, flashBytes = BT.size;

	// scatter the file system's flash sectors (the map: 8 bytes, then one
	// 16-bit entry per FAT sector: flash sector << 3 | 512-byte slot)
	{
		const FS = 1024 * 1024, MAP = 15, SECTORS = 3840, ENTRIES = 30716;
		const view = new DataView(mcu.flash.buffer, mcu.flash.byteOffset + FS);
		const used = new Set();
		for (let i = 0; i < ENTRIES; i++) { const e = view.getUint16(8 + 2 * i, true); if (e) used.add(e >> 3); }
		const pool = Array.from({ length: SECTORS - MAP }, (_, i) => i + MAP);
		for (let i = pool.length - 1; i > 0; i--) { const j = rnd() % (i + 1); [pool[i], pool[j]] = [pool[j], pool[i]]; }
		const to = new Map([...used].sort((a, b) => a - b).map((sct, i) => [sct, pool[i]]));
		const old = mcu.flash.slice(FS + MAP * 4096, FS + SECTORS * 4096);
		mcu.flash.fill(0xff, FS + MAP * 4096, FS + SECTORS * 4096);
		for (const [a, b] of to) mcu.flash.set(old.subarray((a - MAP) * 4096, (a - MAP + 1) * 4096), FS + b * 4096);
		for (let i = 0; i < ENTRIES; i++) { const e = view.getUint16(8 + 2 * i, true); if (e) view.setUint16(8 + 2 * i, (to.get(e >> 3) << 3) | (e & 7), true); }
	}

	// ---- the flash interface (as usb_sim.mjs's) ----
	const ssi = { ctrlr0: 0, ctrlr1: 0, ssienr: 0, baudr: 0, dly: 0, spi: 0, edge: 0, fifo: [], last: 0 };
	big = { type: BT.type, want, ssi, normal: null, fast: 0, slowDuring: 0, active: false, flashCode: 0, writes: 0, bad: 0, };
	const ssiDev = mcu.peripherals[0x18000];
	ssiDev.readUint32 = (offset) => {
		switch (offset) {
		case 0x00: return ssi.ctrlr0;
		case 0x04: return ssi.ctrlr1;
		case 0x08: return ssi.ssienr;
		case 0x14: return ssi.baudr;
		case 0x28: return 0x06 | (ssi.fifo.length ? 0x08 : 0);	// TFE, TFNF, RFNE; never busy
		case 0x58: return 0x51535049;
		case 0x5c: return 0x3430312a;
		case 0x60: return ssi.fifo.length ? ssi.fifo.shift() : 0;
		case 0xf0: return ssi.dly;
		case 0xf4: return ssi.spi;
		case 0xf8: return ssi.edge;
		}
		return 0;
	};
	ssiDev.writeUint32 = (offset, value) => {
		value >>>= 0;
		if (big.normal) big.writes++;
		switch (offset) {
		case 0x00: ssi.ctrlr0 = value; break;
		case 0x04: ssi.ctrlr1 = value; break;
		case 0x08:
			if (big.normal && !mcu.core.PM) fail(`the SSI ${value ? 'enabled' : 'disabled'} with interrupts on (PC 0x${mcu.core.PC.toString(16)})`);
			ssi.ssienr = value & 1; ssi.fifo = [];
			break;
		case 0x14: ssi.baudr = value; break;
		case 0xf0: ssi.dly = value & 0xff; break;
		case 0xf4: ssi.spi = value; break;
		case 0xf8: ssi.edge = value & 0xff; break;
		case 0x60:	// boot2's standard SPI: a byte back for each written
			if (!ssi.ssienr) break;
			ssi.fifo.push(ssi.last === 0x35 ? 0x02 : 0);
			ssi.last = value;
			break;
		}
	};
	// uncached XIP reads: what the preflight and the engine read flash with
	const read8 = mcu.readUint8.bind(mcu), read32 = mcu.readUint32.bind(mcu);
	// (one read at a time: a read that finds the interface busy waits for it. c1: the second core, below)
	// xip=N: the SSI's own cycles in an uncached XIP read, beside its 20 flash clocks: 13 as measured in phase 0's
	// timing loop (55 cycles a byte with the load's own 2); 7: phase 0's engine-shaped path on the user's board
	// (docs/measurements/2026-11-29-flash-M.txt: 74-75 cycles with 26 of its own around the load: 48-49 a byte)
	// the cartridges' own clock: the 1500 MHz VCO / 7 (bigcart.c, bc_clk); the feed's and the menu's 250 MHz
	const CART_CLK = 1500e6 / 7, clkIs = (hz, want) => Math.abs(hz - want) < 1e5;
	const XIP_OWN = optNum('xip', 13);
	// the SSI while the loops run: a cartridge's own setup; the feed's (v0.3.31) is the menu's, 62.5 MHz
	const runSsi = () => { const [d, y] = xexMode ? [big.normal.baudr, big.normal.dly] : [BIG_DIV, RX_DELAY];
		return ssi.baudr !== d || ssi.dly !== y || ssi.ssienr !== 1 ? `the loops' SSI: divider ${ssi.baudr}, RX delay ${ssi.dly}, want ${d} and ${y}` : null; };
	const c1 = { on: false, core: null, t: 0, extra: 0, cur: false, sbase: 0, rvr: 0, flash: 0, waits: 0, c0waits: 0, lo: 0x20040000, hi: 0, bad: 0, reads: 0, writes: 0, ptr: [],
		pinS: 1, rerefs: 0, rerefMax: 0, rerefLate: 0, rel: 0, relMax: 0, rel100: 0, rel150: 0, x0max: -1, x1min: Infinity, x1max: -1, x1end: -1 };
	let flashFree = 0;
	const xip = (address, bytes) => {
		if (ssi.ssienr !== 1) fail(`a flash read at 0x${address.toString(16)} with the SSI off (PC 0x${(c1.cur ? c1.core : mcu.core).PC.toString(16)})`);
		const cyc = 1e9 / mcu.clkSys, now = c1.cur ? c1.t : sim.clock.nanos, start = Math.max(now, flashFree);
		if (start > now) { if (c1.cur) c1.waits++; else if (!c1.c0waits++) fail(`core 0's flash read at 0x${address.toString(16)} waits ${((start - now) / cyc).toFixed(0)} cycles for core 1's`); }
		flashFree = start + (20 * (ssi.baudr || 4) + XIP_OWN) * cyc;
		if (c1.cur) { c1.extra += Math.round((flashFree - now) / cyc); c1.flash++; } else bigExtra += Math.round((flashFree - now) / cyc);
		// (where in the bus cycle, from PHI2's fall: core 0's loads start, core 1's reads start and end, past the cycle's end too)
		if (guard.on && c1.on) { const k0 = Math.floor(now / T), ph = now - k0 * T; if (c1.cur) { if (ph < c1.x1min) c1.x1min = ph; if (ph > c1.x1max) c1.x1max = ph; if (flashFree - k0 * T > c1.x1end) c1.x1end = flashFree - k0 * T; } else if (ph > c1.x0max) c1.x0max = ph; }
		let v = bytes === 4 ? mcu.flashView.getUint32(address & 0xffffff, true) : mcu.flash[address & 0xffffff];
		if (ssi.baudr === BIG_DIV) {
			big.fast++;
			big.fastClk = mcu.clkSys; big.fastVreg = (big.vreg >> 4) & 15;
			if (opts.includes('bcbad') && (Math.imul(big.fast, 2654435761) >>> 24) < 5) { v ^= 0x04; big.bad++; }
		} else if (big.active && !xexMode) big.slowDuring++;
		return v >>> 0;
	};
	// The 400/800 engines (bc800.S), once the cores are in them. Core 0, the read loop: GPIO_IN, RAM and the
	// uncached XIP window read, GPIO_OUT written and nothing else; its PC stays in its code, interrupts
	// stay off (the loop checks). Core 1, the bank side, in the RAM bank at 0x20040000: GPIO_IN, its SysTick
	// and RAM read (buf16: the flash window too), GPIO_OE_SET and _CLR (D0-D7's direction), the shared pointer
	// (0x20041000), its SysTick, its own bank, RD4's and RD5's pad control written (buf16: the buffer and its
	// own row, at cart_ram's start)
	const guard = { on: false, lo: 0, hi: 0, bad: 0, reads: 0, writes: 0, fromBuf: 0, fromFlash: 0, fromCache: 0 };
	// The read loop's bytes through the XIP cache (the views' words in the cached window, 0x10......): the RP2040's
	// cache as its datasheet has it: 16 KB, 2 ways, lines of 8 bytes (1024 sets; which way is replaced isn't said:
	// here in turn). A hit: the load's own 2 cycles, as from RAM (the user's board: 4 with the measurement's 2); a
	// miss: the uncached read's time and 3 cycles (the board: 56-57 for 52-55), and the line is in. The bank
	// side's reads go around it (0x13......) and change nothing in it. cachemiss: every such read a miss (the
	// worst case: nothing ever found in the cache). A write to XIP_CTRL's FLUSH empties it. A miss fills only the WORD
	// read (4 bytes), not its line: measured on the user's 800XL (v0.3.18, the XIP counters: word 0 a miss, its next
	// byte a hit, word 1 a miss); w: each way's valid words (bit 0 word 0, bit 1 word 1)
	const xc = { line: new Int32Array(2048).fill(-1), w: new Uint8Array(2048), next: new Uint8Array(1024), all: opts.includes('cachemiss') };
	// the way that has address's word: its index, or -1; way: the way to fill (the line's own, or the next in turn)
	const xcFind = (address) => { const line = (address & 0xffffff) >>> 3, set = line & 1023, bit = 1 << ((address >>> 2) & 1);
		for (const i of [set * 2, set * 2 + 1]) if (xc.line[i] === line) return { hit: (xc.w[i] & bit) !== 0, i, line, bit };
		const i = set * 2 + xc.next[set]; xc.next[set] ^= 1; xc.line[i] = line; xc.w[i] = 0; return { hit: false, i, line, bit }; };
	const cached = (address) => {
		const f = xcFind(address);
		if (!xc.all && f.hit) {
			guard.fromCache++;
			if (xexMode) { const ph = sim.clock.nanos % T; if (!(ph > guard.c0min)) guard.c0min = ph; }
			if (xexMode && sim.clock.nanos < flashFree) c1.hitWaits = (c1.hitWaits | 0) + 1;	// (a hit waits behind a read on the XIP port)
			return mcu.flash[address & 0xffffff];
		}
		guard.fromFlash++; xc.w[f.i] |= f.bit;
		const v = xip(address, 1);
		bigExtra += 3; flashFree += 3e9 / mcu.clkSys;
		return v;
	};
	// bigcart=xex: core 1's reads through the cached window (xex_ahead's line ahead) put the line in, a miss's time on
	// the XIP port as the uncached read's and 3 (as core 0's miss)
	const fill1 = (address) => {
		const f = xcFind(address);
		c1.lines = (c1.lines | 0) + 1;
		if (f.hit) return mcu.flashView.getUint32(address & 0xffffff, true);
		xc.w[f.i] |= f.bit;
		const v = xip(address, 4);
		c1.extra += 3; flashFree += 3e9 / mcu.clkSys;
		return v;
	};
	big.guard = guard; big.c1 = c1;
	const cartRam = symbolAt('cart_ram') >>> 0;
	const guardFail = (what, address) => { const g = c1.cur ? c1 : guard; if (!g.bad++) fail(`${c1.cur ? 'core 1' : 'the read loop'} ${what} 0x${(address >>> 0).toString(16)} (PC 0x${(c1.cur ? c1.core : mcu.core).PC.toString(16)})`); };
	const isRam = (a) => a >= 0x20000000 && a < 0x20042000;
	// (bigcart=xex: core 1 reads the inter-core FIFO and the cached window; core 0's feed loop reads GPIO_OUT (its
	// masked put) and on a 400/800 its SysTick, and writes GPIO_OUT_XOR, D0-D7's direction and the FIFO)
	const okRead = (a) => (c1.cur ? a === 0xd0000004 || a === 0xe000e018 || isRam(a) || (buf16 && (a >>> 24) === 0x13) || (xexMode && (a === 0xd0000050 || a === 0xd0000058 || (a >>> 24) === 0x10))
		: a === 0xd0000004 || (!xexMode && a === 0xd00000a8) || (a >>> 24) === 0x13 || (a >>> 24) === 0x10 || isRam(a) || (xexMode && (a === 0xd0000010 || a === 0xe000e018)));
	// (core 1 writes the buffer and its own view: 16384 + 160 bytes, bigcart.h's BC8_LIVE_WORDS 40, v0.3.12)
	const okWrite = (a) => (c1.cur ? a === 0x20041000 || a === 0xd0000024 || a === 0xd0000028 || (a >= 0xe000e010 && a <= 0xe000e018) || (a >= c1.lo && a < c1.hi) || a === 0x400140d4 || a === 0x400140dc || (buf16 && a >= cartRam && a < cartRam + 16384 + 160)
		: a === 0xd0000010 || (!xexMode && (a === 0xd0000028 || a === 0xd0000080 || a === 0xd0000090 || a === 0xd00000b4)) || (xexMode && (a === 0xd0000014 || a === 0xd0000018 || a === 0xd000001c || a === 0xd0000024 || a === 0xd0000028 || a === 0xd0000054 || (a >= 0x20041000 && a < 0x20042000))));	// (the feed's loop is C: its stack, SCRATCH_Y)
	// core 1's own SysTick (rp2040js has one, shared, counting with core 0's time): its value written: it counts down from 0 at the core's clock
	const syst1 = (a, v) => {
		if (v === undefined) return a === 0xe000e018 ? (0x1000000 - Math.round((c1.t - c1.sbase) * mcu.clkSys / 1e9)) & 0xffffff : a === 0xe000e014 ? c1.rvr : 5;
		if (a === 0xe000e018) {
			c1.sbase = c1.t;
			// (how long after pin S's fall: the fall is RAS_GATE into the bus cycle; not the loop's first three: its start)
			// (a fall: its last GPIO_IN had pin S low; else its time set without seeing the fall: a step's flash read that ran past it)
			if (c1.falls !== undefined) { const late = (((c1.t - (ras ? RAS_GATE : 0)) % T) + T) % T * mcu.clkSys / 1e9; if (c1.pinS) { if (c1.falls > 3) { c1.rerefs++; if (late > c1.rerefMax) c1.rerefMax = late; if (late > REREF_LATE) c1.rerefLate++; } } else { c1.falls++; if (c1.falls > 3 && late > c1.fallMax) c1.fallMax = late; if (c1.falls > 3 && late > FALL_LATE) { c1.fallLate++; c1.fallAt.push(c1.falls + ':' + late.toFixed(0) + '@' + c1.core.PC.toString(16)); } } }
		} else if (a === 0xe000e014) { c1.rvr = v; c1.falls = 0; c1.fallMax = 0; c1.fallLate = 0; c1.fallAt = []; }
		return 0;
	};
	// (core 1 at the fall: a 400/800's pin S is low for 32 cycles, an XL/XE's PHI2 for 60. Its time set without the
	// fall, after a step whose flash read ran past it: by 48 cycles, 224 ns, before PHI2's rise at 279 (core 0 has let D0-D7 go at the
	// fall); the next sample point is reckoned from the cycle's length)
	const FALL_LATE = ras ? 26 : 40, REREF_LATE = 48;
	// stay=N: the bus cycles a view stays before the buffer is its (bc800.S, BC8_STAY 2048: movs r3, #8; lsls r3, r3, #8), 255 at most: the
	// scripts switch every few dozen cycles, so with 8 the fill runs among their switches. In core 1's copy, as it starts
	const STAY = optNum('stay', 0), stayPatch = () => { for (let a = 0x40000, n = 0; ; a += 2) {
		if (a >= 0x40000 + c1.hi - c1.lo) { if (n !== 1) throw new Error(`stay=: ${n} places in core 1's code`); return; }
		if (mcu.sramView.getUint32(a, true) === 0x021b2308) { n++; mcu.sramView.setUint32(a, 0x46c02300 | STAY, true); }
	} };
	const isSyst = (a) => c1.cur && a >= 0xe000e010 && a <= 0xe000e01c;
	const guarded = () => (c1.cur ? c1.on : guard.on);
	const read16 = mcu.readUint16.bind(mcu), write8 = mcu.writeUint8.bind(mcu), write16 = mcu.writeUint16.bind(mcu), write32 = mcu.writeUint32.bind(mcu);
	mcu.readUint8 = (address) => { address >>>= 0; if (guarded()) { (c1.cur ? c1 : guard).reads++; if (!okRead(address)) guardFail('reads', address); if (buf16 && !c1.cur) { if (address >= cartRam && address < cartRam + 16384) guard.fromBuf++; else if ((address >>> 24) === 0x13) guard.fromFlash++; } if (!c1.cur && (address >>> 24) === 0x10) return cached(address); } return (address >>> 24) === 0x13 ? xip(address, 1) : read8(address); };
	mcu.readUint16 = (address) => { address >>>= 0; return read16(address); };	// (the instructions themselves: the loop checks the PCs)
	mcu.readUint32 = (address) => {
		address >>>= 0; if (guarded()) { (c1.cur ? c1 : guard).reads++; if (!okRead(address)) guardFail('reads', address); }
		if (isSyst(address) && !PPBSYST) return syst1(address);
		if ((address >>> 24) === 0x13) return xip(address, 4);
		if (xexMode && c1.cur && c1.on && (address >>> 24) === 0x10) return fill1(address);
		const v = read32(address);
		if (c1.cur && address === 0xd0000004) c1.pinS = v & (1 << PIN_S);	// (core 1's last look at pin S: syst1)
		return v;
	};
	mcu.writeUint8 = (address, value) => { address >>>= 0; if (guarded() && (c1.cur || big.b3 === undefined || address < big.b3.lo || address >= big.b3.hi)) guardFail('writes a byte to', address); write8(address, value); };	// (b3rows: the read loop's stores to the RAM a row names)
	mcu.writeUint16 = (address, value) => { address >>>= 0; if (guarded()) guardFail('writes a half word to', address); write16(address, value); };
	mcu.writeUint32 = (address, value) => {
		address >>>= 0;
		if (guarded()) { (c1.cur ? c1 : guard).writes++; if (!okWrite(address)) guardFail('writes to', address); }
		if (address === 0x14000004) { xc.line.fill(-1); return; }	// (XIP_CTRL's FLUSH)
		if (c1.cur && address === 0x20041000) c1.ptr.push([c1.t, value >>> 0]);	// (the shared pointer: when, and to what)
		if (c1.cur && c1.on && cpuRun && (address === 0x400140d4 || address === 0x400140dc)) rdEdge(address === 0x400140d4 ? 1 : 2, ((value >>> 8) & 3) === 3, c1.t);	// (RD4, RD5: their pads' output override)
		if (c1.cur && c1.on && address === 0xd0000028 && (value & (1 << DATA_SHIFT)) && mcu.gpio[DATA_SHIFT].outputEnable) { const ph = c1.t % T; c1.rel++; if (ph > c1.relMax) c1.relMax = ph; if (ph > 100) c1.rel100++; if (ph > 150) c1.rel150++; }	// (D0-D7 let go: when, from PHI2's fall)
		if (isSyst(address)) { syst1(address, value >>> 0); if (PPBSYST) write32(address, value); } else write32(address, value);
	};
	// the core's regulator (VREG_AND_CHIP_RESET's VREG: rp2040js has none): what the firmware writes is kept
	{
		const vr = mcu.peripherals[0x40064], other = vr.readUint32.bind(vr);
		big.vreg = 0xb1;
		vr.readUint32 = (offset) => (offset === 0 ? big.vreg : other(offset));
		vr.writeUint32 = (offset, value) => { if (offset === 0) big.vreg = value >>> 0; };
	}
	if (hasSym(BT.fn)) {
		const map = readFileSync(mapPath, 'utf8');
		// (the bank side: in flash, bc8_bank for a 400/800 and bc8_bankx for an XL/XE; bigcart_park copies the machine's to 0x20040000)
		const m = ramFn(BT.fn), b = map.match(new RegExp(`\\.text\\.${xexMode ? 'xex_ahead' : ras ? 'bc8_bank' : 'bc8_bankx'}\\s+0x([0-9a-f]+)\\s+0x([0-9a-f]+)`));
		if (!m || !b) throw new Error(`${BT.fn}'s or the bank side's section not in ${mapPath}`);
		guard.lo = m.lo; guard.hi = m.hi; guard.set = m.set; guard.fn = BT.fn;
		c1.hi = c1.lo + parseInt(b[2], 16);
		// core 1: rp2040js's own second core (vendor/rp2040js: 1.4.3 with PR #112). It runs the boot ROM from
		// power-on and answers bigcart_park's start sequence itself (the inter-core FIFO, SEV and WFE); the PSM's
		// FRCE_OFF resets it (multicore_reset_core1). Its time is its own (c1.t): held in reset or asleep in WFE it
		// follows core 0's. c1delay=us: held at its entry that much longer, as a real core's reset and start may take.
		// echoc1 (to compare, below): the boot ROM's side played here (each word core 0 sends comes back; after 0, 0,
		// 1, a vector table, a stack and an entry the core starts there), the core a second CortexM0Core of this
		// file's on the same memory and pins
		if (!ECHOC1) {
			if (!mcu.core1) throw new Error('this rp2040js has no core 1 (bigcart= needs vendor/rp2040js; echoc1 plays one)');
			c1.core = mcu.core1; c1.real = true; c1.t = 0; c1.started = 0; c1.resets = 0; c1.wakes = 0; c1.delay = optNum('c1delay', 0) * 1000;
			let held = false;
			const fifo = { w: [0, 0], r: [0, 0] };
			const srd = mcu.sio.readUint32.bind(mcu.sio), swr = mcu.sio.writeUint32.bind(mcu.sio);
			mcu.sio.readUint32 = (off, core) => { if (off === 0x58) fifo.r[mcu.isCore0Running ? 0 : 1]++; return srd(off, core); };
			mcu.sio.writeUint32 = (off, v, core) => { if (off === 0x54) { fifo.w[mcu.isCore0Running ? 0 : 1]++; if (!mcu.isCore0Running && c1.trace) console.log(`  [core 1] FIFO_WR 0x${(v >>> 0).toString(16)} at ${(c1.t / 1e6).toFixed(4)} ms`); } return swr(off, v, core); };
			c1.fifo = fifo;
			c1.trace = opts.includes('c1trace');
			c1.held = () => { const h = mcu.core1InReset; if (h && !held) { c1.resets++; if (c1.on) console.log(`  [core 1] reset (PSM) at ${(sim.clock.nanos / 1e6).toFixed(4)} ms, out of its code`); c1.on = false; } held = h; return h; };
		} else {
		const sio = mcu.sio, srd = sio.readUint32.bind(sio), swr = sio.writeUint32.bind(sio), echo = [], seq = [];
		sio.readUint32 = (off) => (off === 0x50 ? (echo.length ? 1 : 0) | 2 : off === 0x58 ? (echo.length ? echo.shift() : 0) : srd(off));
		sio.writeUint32 = (off, v) => {
			if (off !== 0x54) return swr(off, v);
			echo.push(v >>> 0); seq.push(v >>> 0); if (seq.length > 6) seq.shift();
			if (seq.length === 6 && seq[0] === 0 && seq[1] === 0 && seq[2] === 1) {
				if ((seq[5] & ~1) !== c1.lo) fail(`core 1 started at 0x${seq[5].toString(16)}, want 0x${c1.lo.toString(16)}`);
				c1.core = new mcu.core.constructor(mcu);
				c1.core.VTOR = seq[3]; c1.core.SP = seq[4]; c1.core.PC = seq[5] & ~1;
				c1.t = sim.clock.nanos + 2000 + optNum('c1delay', 0) * 1000;	// (the boot ROM's own way to the entry: microseconds; c1delay=us: more)
				c1.on = true;
			}
		};
		}
	}
	// one instruction of core 1, at its own time, with the bus as it is then
	big.step1 = () => {
		// (the real core: held in reset, or asleep in WFE: its time follows core 0's)
		if (c1.real) {
			if (c1.held() || c1.core.waiting) { c1.wasWaiting = true; c1.t = Math.max(c1.t, sim.clock.nanos); return; }
			if (c1.wasWaiting) { c1.wasWaiting = false; c1.wakes++; }
		}
		applyInputs(busInputs(c1.t));
		const pc = c1.core.PC;
		if (c1.real && !c1.on) {
			if (pc >= c1.lo && pc < c1.hi) {
				c1.on = true; c1.started++;
				if (STAY) stayPatch();
				console.log(`  [core 1] reached its entry 0x${pc.toString(16)} at ${(c1.t / 1e6).toFixed(4)} ms (VTOR 0x${c1.core.VTOR.toString(16)}, SP 0x${c1.core.SP.toString(16)}; FIFO words: core 0 wrote ${c1.fifo.w[0]}, read ${c1.fifo.r[0]}; core 1 wrote ${c1.fifo.w[1]}, read ${c1.fifo.r[1]}; core 1 reset ${c1.resets}x, resumed from WFE or reset ${c1.wakes}x)${c1.delay ? `; held there ${c1.delay / 1000} us more (c1delay)` : ''}`);
				if (pc !== c1.lo) fail(`core 1 started at 0x${pc.toString(16)}, want 0x${c1.lo.toString(16)}`);
				if (c1.delay) { c1.t += c1.delay; return; }	// (its first instruction once core 0's time is there)
			} else if (pc >= 0x4000 && !c1.bad++) fail(`core 1 left the boot ROM for 0x${pc.toString(16)}, not its entry 0x${c1.lo.toString(16)}`);
		}
		if (c1.on && !(pc >= c1.lo && pc < c1.hi) && !c1.bad++) fail(`core 1 left its code: PC 0x${pc.toString(16)}`);
		c1.cur = true; if (c1.real) mcu.isCore0Running = false;
		const n = c1.core.executeInstruction() + c1.extra;
		if (c1.real) mcu.isCore0Running = true;
		c1.cur = false; c1.extra = 0;
		if (!c1.on) { c1.t += n * 1e9 / mcu.clkSys; return; }
		if (!c1.core.PM && pc !== c1.lo && !c1.bad++) fail(`interrupts on in core 1's loop (PC 0x${pc.toString(16)})`);
		c1.t += n * 1e9 / mcu.clkSys;
	};

	// lockstep: no script (the menu's own code sends the commands): the image's model, and the engines' state
	// at the end as the script's last check has it
	if (LOCKSTEP) {
		if (!bcFile && !xexMode) throw new Error('lockstep with bigcart=: bcimg=FILE, the image in fs= that the menu opens');
		// (b3on: the read loop stores the 6502's writes to bank 3's RAM, in cart_ram as in the script's runs)
		if (b3on) { const ramAt = cartRam + 68928; big.b3 = { lo: ramAt, hi: ramAt + 16384 }; }
		big.lock = { model: xexMode ? { byte: () => -1, cctl() {}, s4() {}, state: () => 'the feed', lo: false, hi: false } : cartModel(BT.type, BT.size, BIGPAT, ras), on: () => guard.on, activate: () => { big.active = true; },
			endCheck: () => {
				if (!guard.on || !c1.on) return `the loops never ran: core 0 ${guard.on ? 'in' : 'not in'} ${BT.fn}, core 1 ${c1.on ? 'started' : 'not started'}`;
				if (big.slowDuring) return `${big.slowDuring} flash reads at the menu's divider after ACTIVATE`;
				if (runSsi()) return runSsi();
				if (!clkIs(mcu.clkSys, xexMode ? 250e6 : CART_CLK) || ((big.vreg >> 4) & 15) !== 0xc) return `the engines' clk_sys ${mcu.clkSys / 1e6} MHz, VSEL ${(big.vreg >> 4) & 15}: want ${xexMode ? 250 : 214.3} MHz and 12 (1.15 V)`;
				if (big.flashCode) return 'flash code ran at the fast divider';
				if (guard.bad || c1.bad) return 'a loop left its code or its memory';
				if (c1.c0waits) return `core 0 waited ${c1.c0waits} times for core 1's flash read`;
				if (c1.fallLate) return `core 1 took pin S's fall more than ${FALL_LATE} cycles late ${c1.fallLate} times (${c1.fallAt.slice(0, 8).join(' ')}): pin S is low for ${ras ? 37 : 70}`;
				return null;
			} };
	} else {
	// ---- the script ----
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	const act = (fn) => add({ addr: 0x0600, region: 'ram', rw: 1, action: fn });
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	// resume (reset=por): Remember's record, placed here, has the file pending: REMEMBER answers so (on, pending, the
	// printer) with its name, and RESUME (below, in OPEN_ITEM's place) starts it. No READ_CUR_DIR, no OPEN_ITEM
	if (resume) {
		mcu.flash.set(rRecord({ kind: K_CART, item: '/' + BT.file, carType: optNum('pickrec', BT.pick) }, 1), R_BASE);
		add({ addr: 0xd500, region: 'cctl', rw: 0, data: 0 }); command(0x0a, 40000);
		rd(0x01, 13, 'REMEMBER: on, pending, the printer'); text(0x02, BT.file + '\0', 'REMEMBER: the name');
	} else {
		command(0x01);
		rd(0x01, 0, 'READ_CUR_DIR status');
		rd(0x02, bcFile ? optNum('bcfiles', 1) : NFILES, 'READ_CUR_DIR entries');
	}
	act(() => { big.normal = { ...ssi }; big.clk0 = mcu.clkSys; return ssi.baudr === 4 && ssi.ssienr === 1 ? null : `the menu's flash clock divider is ${ssi.baudr}, want 4`; });
	// (before OPEN_ITEM: core 1 gets the sample point when the cartridge is made ready)
	if (ras && opts.find((x) => x.startsWith('delay='))) act(() => {
		const dl = optNum('delay', 0), per = readRam32(symbolAt('measured_s_period'));
		mcu.sramView.setUint32(symbolAt('ras_sample_delay') - 0x20000000, dl, true);
		mcu.sramView.setUint32(symbolAt('ras_late_delay') - 0x20000000, Math.max(dl, Math.min(dl + 30, per - 45)), true);
		return null;
	});
	if (b3on) act(() => {
		if (!ras) return 'b3on: a 400/800 bus';
		mcu.sramView.setUint8(symbolAt('bank3_verdict') - 0x20000000, 1);	// BANK3_FREE
		mcu.sramView.setUint8(symbolAt('bank3_wanted') - 0x20000000, 1);
		return null;
	});
	// (the file as the folder lists it: a .BIN among them)
	if (BT.file && !resume) { add({ addr: 0xd500, region: 'cctl', rw: 0, data: BT.idx }); command(0x02, 4000); text(0x02, BT.file + '\0', `entry ${BT.idx}`); }
	if (BT.cands && !resume) {
		const open = () => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: BT.idx }); command(0x00, 40000); };
		open();
		pickList(BT.cands, BT.file);
		if (esc) {
			// pickesc: ESC (B, the stick left on the first row): the menu reads the folder again, its names are back;
			// ACTIVATE is refused (nothing chosen), nothing read at the fast divider, neither loop started; then the file
			// again: the list. pickesc=ctl: a control, the first row picked instead of ESC (the cart ready): must fail
			if (esc === 'ctl') { add({ addr: 0xd500, region: 'cctl', rw: 0, data: 0 }); command(0x00, Math.round(BT.size / 1048576 * 700000 * PASSES) + 80000); rd(0x01, 1, 'OPEN_ITEM of the first row (a control)'); }
			else {
				command(0x01); rd(0x01, 0, 'ESC: READ_CUR_DIR status'); rd(0x02, NFILES, 'ESC: READ_CUR_DIR entries');
				add({ addr: 0xd500, region: 'cctl', rw: 0, data: BT.idx }); command(0x02, 4000); text(0x02, BT.file + '\0', `ESC: entry ${BT.idx}`);
			}
			command(0xff, 4000);
			rd(0x01, 1, 'ACTIVATE after ESC: refused');
			text(0x02, 'Ignored cmd FF', 'ACTIVATE refused: message');
			for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
			act(() => (big.fast || ssi.baudr !== big.normal.baudr || guard.on || c1.on ? `after ESC: ${big.fast} flash reads at divider ${BIG_DIV}, the divider ${ssi.baudr}, the read loop ${guard.on ? 'on' : 'off'}, core 1 ${c1.on ? 'in its code' : 'not'}: want nothing started` : null));
			// ... and another entry opened is itself: the folder's F01.CAR (Standard 8K, a header), answer 1, its preflight
			// 8K's. (The pick flag left set by READ_CUR_DIR: the entry's name's first letter, 'F', taken for a type and the
			// list's file kept in path: its list again, 9.) Its reads at the fast divider aren't counted for the pick below
			if (esc !== 'ctl') {
				add({ addr: 0xd500, region: 'cctl', rw: 0, data: famNames.indexOf('F01.CAR') }); command(0x00, Math.round(8192 / 1048576 * 700000 * PASSES) + 80000);
				rd(0x01, 1, 'ESC, then OPEN_ITEM on F01.CAR: opened');
				act(() => { const n = big.fast; big.fast = 0; return n === 8192 * PASSES ? null : `ESC, then F01.CAR: its preflight read ${n} bytes at divider ${BIG_DIV}, want ${PASSES} passes of its 8K`; });
				// (the image is where the list was: the menu reads the folder again, as after RESET; it never opens an
				// entry of a list a load overwrote)
				command(0x01); rd(0x01, 0, 'READ_CUR_DIR after F01.CAR: status');
			}
			open(); rd(0x01, 9, 'OPEN_ITEM after ESC: the list again'); rd(0x02, pickLines(BT.cands).length, 'OPEN_ITEM after ESC: its lines');
		}
	}
	add({ addr: 0xd500, region: 'cctl', rw: 0, data: BT.cands && !resume ? BT.row : BT.idx });
	act(() => { big.polls0 = results.pollCycles; return null; });
	// OPEN_ITEM: the views, the preload, the preflight (as command(), but its polls are one object: millions of them for 2 MB)
	add({ addr: 0xd5df, region: 'cctl', rw: 0, data: resume ? 0x0b : 0x00 });
	pollGroup++;
	{
		const poll = { addr: 0xd500, region: 'cctl', rw: 1, poll: 0x11, group: pollGroup };
		const polls = refused ? 4000 : want === 'check' ? Math.round(BT.size / 1048576 * 820000) + 80000 : Math.round(BT.size / 1048576 * 820000 * PASSES) + 80000;	// (bus cycles a MB, at 214 MHz)
		for (let i = 0; i < polls; i++) add(poll);
	}	// OPEN_ITEM: the views, the preload, the preflight
	const msg = { noengine: 'BIGCART_MSG_NO_ENGINE', check: 'BIGCART_MSG_CHECK', slot: 'BIGCART_MSG_SLOT', right: 'BIGCART_MSG_RIGHT' }[want];
	const msgText = { slot16: def('BIGCART_MSG_SLOT'), size: 'Unsupported ROM size ', carsize: 'CAR file is wrong size' }[want] ?? (msg ? def(msg) : '');	// (load_file's own two)
	if (want === 'run' && xexMode) { rd(0x01, 2, 'OPEN_ITEM: an XEX'); [0, 8, 16, 24].forEach((s, i) => rd(2 + i, (BT.size >> s) & 0xff, `OPEN_ITEM: the XEX's size[${i}]`)); }
	else if (want === 'run') rd(0x01, 1, 'OPEN_ITEM: a cartridge, ready to start');
	// the menu's line before the start (bigcart.h's BC8_MSG_RUN, at $D5A0), on both machines
	if (want === 'run' && !xexMode) text(0xa0, def('BC8_MSG_RUN') + '\0', 'OPEN_ITEM: the launch line');
	else if (!xexMode) { rd(0x01, 4, `OPEN_ITEM: an error (${want})`); text(0x02, msgText + '\0', 'OPEN_ITEM: message'); }
	if (resume) act(() => (rWrites.length || rStrikes.length ? `RESUME: Remember's record written ${rWrites.length} times, struck out ${rStrikes.length}: want neither` : null));
	act(() => {
		if (ssi.baudr !== big.normal.baudr || ssi.dly !== big.normal.dly || ssi.ssienr !== 1 || ssi.ctrlr0 !== big.normal.ctrlr0 || ssi.spi !== big.normal.spi)
			return `after OPEN_ITEM the SSI isn't as before: divider ${ssi.baudr}, RX delay ${ssi.dly}`;
		// the menu waits for OPEN_ITEM's answer, and the command's watchdog is 4 s: an image over 2 MB must answer
		// within 2 s (4 MB: the file's 8193 sectors found, 257 views made, one pass of the preflight: 1.23 s; a 2 MB
		// image's four passes take 2.18 s, as in v0.2.20)
		big.openMs = (results.pollCycles - big.polls0) * T / 1e6;
		console.log(`  OPEN_ITEM answered after ${big.openMs.toFixed(0)} ms (${(BT.size / 1024) | 0}K, ${want})`);
		if (BT.size > 2097152 && big.openMs > 2000) return `OPEN_ITEM took ${big.openMs.toFixed(0)} ms, want 2000 at most`;
		if (refused) return big.fast || big.writes ? `refused (${want}): ${big.fast} fast flash reads, ${big.writes} SSI writes, want none` : null;
		const timed = 0;
		const passes = (big.fast - timed) / flashBytes;
		// the check ran at the run clock and voltage, and the menu has its own again
		if (want !== 'slot' && (!clkIs(big.fastClk, CART_CLK) || big.fastVreg !== 0xc)) return `the preflight's reads at clk_sys ${big.fastClk / 1e6} MHz, VREG's VSEL ${big.fastVreg}: want 214.3 MHz and 12 (1.15 V)`;
		if ((mcu.clkSys !== 250e6 || big.clk0 !== 250e6 || ((big.vreg >> 4) & 15) !== 0xc)) return `after OPEN_ITEM clk_sys ${mcu.clkSys / 1e6} MHz (the menu's ${big.clk0 / 1e6}), VSEL ${(big.vreg >> 4) & 15}: want 250 MHz and 12 (1.15 V)`;
		if (want === 'check' ? !(passes >= 1 && passes <= PASSES && Number.isInteger(passes)) : passes !== PASSES) return `the preflight read ${big.fast} bytes from flash at divider ${BIG_DIV}, want ${PASSES} passes of ${flashBytes} (the image's bytes)${timed ? ` and ${timed} timed` : ''}`;
		if (want === 'check' && !big.bad) return 'bcbad: no read was spoiled';
		return null;
	});
	if (want === 'run' && reuse) {
		// the directory is read again before ACTIVATE: cart_ram no longer has the cart's table, so nothing may start
		command(0x01);
		rd(0x02, NFILES, 'READ_CUR_DIR entries, after OPEN_ITEM');
		command(0xff, 4000);
		rd(0x01, 1, 'ACTIVATE after the directory was read again: refused');
		text(0x02, 'Ignored cmd FF', 'ACTIVATE refused: message');
		for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
		act(() => (ssi.baudr === big.normal.baudr && big.fast === flashBytes * PASSES ? null : `the cart was started: divider ${ssi.baudr}`));
	} else if (want !== 'run') {
		// the menu goes on, at its own divider
		for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
		command(0x01);
		rd(0x02, bcFile ? optNum('bcfiles', 1) : NFILES, 'READ_CUR_DIR entries, after the refusal');
		act(() => (ssi.baudr === big.normal.baudr && !big.flashCode ? null : `the menu at divider ${ssi.baudr}`));
	} else {
		const fam = BT.fam;
		let switches = 0;
		const h4 = (v) => v.toString(16).padStart(4, '0');
		const ram = (w) => add({ addr: 0x0600 + (rnd() & 0xff), region: 'ram', rw: w ? 0 : 1, data: rnd() & 0xff });
		activate: {
			// delay=N: the scan's sample point, as set_ras_delay sets it (the engine takes it at its start)
			if (ras && opts.find((x) => x.startsWith('delay='))) act(() => {
				const dl = optNum('delay', 0), per = readRam32(symbolAt('measured_s_period'));
				mcu.sramView.setUint32(symbolAt('ras_sample_delay') - 0x20000000, dl, true);
				mcu.sramView.setUint32(symbolAt('ras_late_delay') - 0x20000000, Math.max(dl, Math.min(dl + 30, per - 45)), true);
				return null;
			});
			add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0xff });
			// replay=: the menu goes on as RebootToSelectedCartCode does from $0636 (JMP COLDSV), then COLDSV's own JMP
			// to the OS's cold start (coldstart=): the trace from there
			if (replayOpt) {
				const cold = replayCold();
				add({ addr: 0x0636, region: 'ram', rw: 1, bus: 0x4c, action: () => { big.active = true; return null; } });
				add({ addr: 0x0637, region: 'ram', rw: 1, bus: 0x77 });
				add({ addr: 0x0638, region: 'ram', rw: 1, bus: 0xe4 });
				add({ addr: 0xe477, region: 'ram', rw: 1, bus: 0x4c });
				add({ addr: 0xe478, region: 'ram', rw: 1, bus: cold & 0xff });
				add({ addr: 0xe479, region: 'ram', rw: 1, bus: cold >> 8 });
				break activate;
			}
			act(() => { big.active = true; return null; });
			// launchprobe: what the OS's cold start finds: reads of $BFFC from the cycle after ACTIVATE on (not
			// checked one by one): the first that is answered right is reported, and must come within launchby= cycles
			if (opts.includes('oscold')) for (let i = 0; i < 20; i++) add(idle(i));	// (the menu's jump to the cold start: the OS reads the cartridge some 20 cycles on)
			else if (opts.includes('launchprobe')) for (let i = 0; i < 2400; i++) add({ addr: 0xbffc, region: 's5', rw: 1, staleOk: true, launchProbe: i });
			else for (let i = 0; i < 400; i++) add(idle(i));	// the menu's reboot: the cart's bytes aren't read at once
		}
		if (!replayOpt) act(() => {
			if (runSsi()) return runSsi();
			if (!clkIs(mcu.clkSys, xexMode ? 250e6 : CART_CLK) || ((big.vreg >> 4) & 15) !== 0xc) return `the engine's clk_sys ${mcu.clkSys / 1e6} MHz, VSEL ${(big.vreg >> 4) & 15}: want ${xexMode ? 250 : 214.3} MHz and 12 (1.15 V)`;
			if (!c1.on || !guard.on) return `the loops aren't running: core 0 ${guard.on ? 'in' : 'not in'} ${BT.fn}, core 1 ${c1.on ? 'started' : 'not started'}`;
			if ((mcu.gpio[RD5].outputValue === true) !== (hi0 || b3on) || (mcu.gpio[RD4].outputValue === true) !== (lo0 || b3on)) return 'RD4/RD5 at the start';
			return null;
		});
		const bcRun = optNum('bcrun', 0);
		if (xexMode) {
			// the loader (A8PicoCart.asm, ReadBuffer), from RAM at $07xx: SetSegment ($D500 low, $D501 high; the cycle
			// after each the next opcode's), first $FFFF (InitLoader's: its first read wraps to page 0), then page 0, 1,
			// ...: each page's bytes in a burst (lda $D500,y: 3 RAM cycles and the read; sta (IOPtr),y, iny, bne: 10 RAM
			// cycles), each the file's (BIGPAT). xexpages=N: so many pages (default 6); xexall: the whole file (its last
			// page part of one); xexjump: a control, page 2 then 7 (never read ahead: core 0's load misses, late)
			const pages = opts.includes('xexall') ? (BT.size + 255) >> 8 : optNum('xexpages', 6);
			const ramc = (n) => { for (let i = 0; i < n; i++) add({ addr: 0x0700 + (rnd() & 0xff), region: 'ram', rw: 1 }); };
			const seg = (n) => { ramc(2); add({ addr: 0xd500, region: 'cctl', rw: 0, data: n & 0xff }); ramc(3); add({ addr: 0xd501, region: 'cctl', rw: 0, data: (n >> 8) & 0xff }); ramc(1); };
			for (let i = 0; i < 1500; i++) add(idle(i));	// (InitLoader: E: opened, RAM cleared, milliseconds of it: core 1 reads page 0 ahead)
			seg(0xffff);
			for (let p = 0, n = 0; n < pages; n++, p = opts.includes('xexjump') && p === 2 ? 7 : p + 1) {
				seg(p);
				for (let y = 0; y < 256 && p * 256 + y < BT.size; y++) {
					ramc(3);
					add({ addr: 0xd500 | y, region: 'cctl', rw: 1, expect: BIGPAT(p * 256 + y), what: `the XEX's byte ${p * 256 + y} (page ${p})` });
					ramc(10);
				}
			}
			act(() => {
				if (big.slowDuring) return `${big.slowDuring} flash reads at the menu's divider after ACTIVATE`;
				if (runSsi()) return runSsi();
				if (big.flashCode) return 'flash code ran at the fast divider';
				if (guard.bad || c1.bad) return 'a loop left its code or its memory';
				if (c1.c0waits) return `core 0 waited ${c1.c0waits} times for core 1's flash read`;
				if (c1.hitWaits) return `core 0's cache hits came while core 1's read held the XIP port ${c1.hitWaits} times`;
				if (guard.fromFlash) return `core 0 loaded ${guard.fromFlash} of the XEX's bytes past the cache (misses: late)`;
				return null;
			});
			big.switches = () => `the XEX: ${pages} pages, core 1 read ${c1.lines | 0} lines ahead, core 0 ${guard.fromCache} hits and ${guard.fromFlash} misses; core 0's bytes at ${guard.c0min | 0} ns at the earliest, core 1's reads over ${c1.x1end | 0} ns after their cycle's fall at the latest (a cycle ${T | 0})`;
		}
		else if (replayOpt) {
			if (!bcFile) throw new Error('replay= with bigcart=: bcimg=FILE, the image the trace ran (alone in fs=)');
			// (at the end: the engines as every bigcart= run leaves them)
			cpuRun = makeReplay({ model: cartModel(BT.type, BT.size, BIGPAT, ras), from: replayCold(), endCheck: () => {
				if (!guard.on || !c1.on) return `the loops never ran: core 0 ${guard.on ? 'in' : 'not in'} ${BT.fn}, core 1 ${c1.on ? 'started' : 'not started'}`;
				if (big.slowDuring) return `${big.slowDuring} flash reads at the menu's divider after ACTIVATE`;
				if (runSsi()) return runSsi();
				if (!clkIs(mcu.clkSys, xexMode ? 250e6 : CART_CLK) || ((big.vreg >> 4) & 15) !== 0xc) return `the engines' clk_sys ${mcu.clkSys / 1e6} MHz, VSEL ${(big.vreg >> 4) & 15}: want ${xexMode ? 250 : 214.3} MHz and 12 (1.15 V)`;
				if (big.flashCode) return 'flash code ran at the fast divider';
				if (guard.bad || c1.bad) return 'a loop left its code or its memory';
				if (c1.c0waits) return `core 0 waited ${c1.c0waits} times for core 1's flash read`;
				if (c1.fallLate) return `core 1 took pin S's fall more than ${FALL_LATE} cycles late ${c1.fallLate} times (${c1.fallAt.slice(0, 8).join(' ')}): pin S is low for ${ras ? 37 : 70}`;
				return null;
			} });
			big.cpu = cpuRun;
		} else if (bcRun) {
			if (!bcFile) throw new Error('bcrun= needs bcimg=: the cartridge whose program runs');
			cpuRun = makeCpuRun({ passes: bcRun, img: BIGPAT, bankSize: BT.bank, banks: BT.banks, start: BT.start, two: fam === 's4s5', byAddr: !!BT.byAddr, dma: !opts.includes('nodma'), anticCart: opts.includes('anticcart'), noRef: opts.includes('noref'), anticFrom: optNum('anticfrom', 0), max: optNum('bcmax', 0),
				model: M });
			big.cpu = cpuRun;
		}
		else {
			// ---- every type on the one engine, on both machines, against the model. Reads of both 8Ks in every state the
			// script reaches: what the cartridge shows there; with b3on the RAM where it shows nothing (read back as
			// written, never driven in a write); else nothing driven. Switches as the type takes them, found by
			// trying accesses on a copy of the model ----
			const ramAt = cartRam + 68928, ramM = new Uint8Array(16384);
			// (an image at $8000 only, with bank 3: the cart has put $FF at the RAM's $BFFC: bigcart.c, bigcart_park)
			if (llo && ras) ramM[0x3ffc] = 0xff;
			if (b3on) big.b3 = { lo: ramAt, hi: ramAt + 16384 };
			big.model = M; big.bffc = M.byte(0xbffc);
			const rdc = (half, o, extra = {}) => {
				o &= 0x1fff;
				const addr = (half ? 0xa000 : 0x8000) | o, region = half ? 's5' : 's4', v = M.byte(addr);
				if (v >= 0) add({ addr, region, rw: 1, expect: v, what: `state ${M.state()} read $${h4(addr)}`, ...extra });
				else if (b3on) { add({ addr, region, rw: 1, b3: true, expect: ramM[half * 8192 + o], what: `state ${M.state()} RAM read $${h4(addr)}`, ...extra }); big.b3reads = (big.b3reads | 0) + 1; }
				else add({ addr, region, rw: 1, quiet: true });
				M.s4(addr);		// (Bounty Bob: the read itself switches, for the cycles after it)
			};
			const wrc = (half, o, d) => {
				o &= 0x1fff; d &= 0xff;
				const addr = (half ? 0xa000 : 0x8000) | o;
				add({ addr, region: half ? 's5' : 's4', rw: 0, data: d, quiet: true });
				if (M.byte(addr) < 0 && b3on) { ramM[half * 8192 + o] = d; big.b3writes = (big.b3writes | 0) + 1; }
				M.s4(addr);
			};
			const s5 = (o) => rdc(1, o), s4 = (o) => rdc(0, o);
			const any = (o) => rdc(rnd() & 1, o);
			const cc = (a, w, d) => { add({ addr: 0xd500 | a, region: 'cctl', rw: w ? 0 : 1, data: d, quiet: true }); M.cctl(a, w, d); switches++; };
			// an access after which the model is as wanted (pred), or any
			const copy = () => { const c = cartModel(BT.type, BT.size, BIGPAT, true); c.bank = M.bank; c.b2 = M.b2; c.cnt = M.cnt; c.lo = M.lo; c.hi = M.hi; return c; };
			const sw = (pred) => {
				for (let i = 0; i < 4000; i++) {
					const c = copy();
					if (BT.type === 18) {
						const a = 0x0ff6 + ((rnd() >>> 5) % 4) + (rnd() & 0x1000);
						c.s4(0x8000 | a);
						if (pred(c)) { rdc(0, a); switches++; return true; }
					} else {
						let a = (rnd() >>> 5) & 0xff, w = (rnd() >>> 9) & 1, d = (rnd() >>> 4) & 0xff;	// (not the generator's low bits: they repeat together)
						if (BT.type === 63) { a &= 0x1f; w |= i & 1; }		// (Flash MegaCart 4 MB: one byte of 256 at 32 addresses: tried where it counts)
						c.cctl(a, w, d);
						if (pred(c)) { cc(a, w, d); return true; }
					}
				}
				return false;
			};
			// (aDawliah: every access is the next bank: accesses until it is the one. On a 400/800 bus back to back, as
			// INC $D500's or STA $D500,X's cycles are. On an XL/XE bus with a cycle between them: there the bank side
			// (bc8_bankx) doesn't count a $D5xx access in the cycle right after another one: found 2026-12-07 with
			// v0.2.21's type 70, the engine as it is since v0.2.19; left for an engine build)
			const step = (b) => { for (let i = 0; i < 8 && M.bank !== b; i++) { if (!ras && i) ram(0); cc((rnd() >>> 5) & 0xff, (rnd() >>> 9) & 1, (rnd() >>> 4) & 0xff); } return M.bank === b; };
			const bankTo = (b) => (BT.type === 18 ? sw((c) => c.bank === b) && sw((c) => c.b2 === ((b * 3) & 3) && c.bank === b)
				: BT.type === 69 || BT.type === 70 ? step(b) : sw((c) => c.hi && c.bank === b && (c.lo || !lo0)));
						const banks = BT.type === 18 ? 4 : BT.type === 52 ? 4 : [1, 2, 21, 39, 40, 46, 53, 57, 58, 59].includes(BT.type) ? 1 : [3, 15, 45].includes(BT.type) ? 3 : BT.type === 44 ? 2
				: BT.size / (everLo && !((BT.type >= 12 && BT.type <= 14) || (BT.type >= 23 && BT.type <= 25) || (BT.type >= 33 && BT.type <= 38) || BT.type === 67) ? 16384 : 8192);
			const ramTest = (half) => {	// the RAM where the cartridge shows nothing: written and read, back to back, as INC does it
				const touched = [];
				for (let i = 0; i < 24; i++) {
					const o = rnd() & 0x1fff;
					wrc(half, o, rnd()); touched.push(o);
					if (i % 4 === 1) ram(0); else if (i % 4 === 2) rdc(half ^ 1, rnd()); else if (i % 4 === 3) ram(1);
					rdc(half, o);
				}
				for (const o of [0x1ee, 0x1ef, 0x1f0, 0x1f1, 0x0000, 0x0001, 0x1ffe, 0x1fff]) wrc(half, o, rnd());
				for (const o of [0x1ee, 0x1ef, 0x1f0, 0x1f1, 0x0000, 0x0001, 0x1ffe, 0x1fff]) rdc(half, o);
				for (let i = 0; i < 6; i++) { const o = rnd() & 0x1fff; rdc(half, o); wrc(half, o, ramM[half * 8192 + o]); wrc(half, o, ramM[half * 8192 + o] + 1); rdc(half, o); touched.push(o); }
				return touched;
			};
			// oscold: the 400/800 OS's cold start as rev B does it ($F23F on), cycle for cycle on the cartridge's
			// side: INC $BFFC / LDA $BFFC / LDA $BFFD / DEC $BFFC (is it RAM?), the RAM sizing (a byte every 4K:
			// LDA (zp),Y / EOR / STA (zp),Y / CMP (zp),Y / EOR / STA (zp),Y, each STA with its read of the place
			// first), LDA $9FFC, LDX $BFFC, JMP ($BFFE), then a copy loop run from the cartridge
			if (opts.includes('oscold')) {
				const idl = (n) => { for (let i = 0; i < n; i++) ram(0); };
				const rwm = (half, o) => { idl(3); rdc(half, o); const v = M.byte((half ? 0xa000 : 0x8000) | o); wrc(half, o, v < 0 ? ramM[half * 8192 + o] : v); wrc(half, o, ((v < 0 ? ramM[half * 8192 + o] : v) + 1)); };
				// ($F23F: LDA $BFFC / BNE: RAM that isn't 0 there is left alone)
				if (M.byte(0xbffc) < 0 && b3on && ramM[0x3ffc]) { idl(3); rdc(1, 0x1ffc); }
				else {
					rwm(1, 0x1ffc); idl(3); rdc(1, 0x1ffc); idl(3); rdc(1, 0x1ffd);
					idl(3); rdc(1, 0x1ffc); wrc(1, 0x1ffc, 1); wrc(1, 0x1ffc, 0);	// DEC
				}
				let sized = 0;	// the 4K steps of $8000-$BFFF the sizing finds RAM: RAMSIZ = $80 + $10 a step
				idl(287);		// (the sizing's seven steps through the machine's own RAM: $8000 is 320 cycles after the start)
				for (const [half, o] of [[0, 0x0000], [0, 0x1000], [1, 0x0000], [1, 0x1000]]) {
					const addr = (half ? 0xa000 : 0x8000) | o, isRam = () => M.byte(addr) < 0 && b3on;
					const old = isRam() ? ramM[half * 8192 + o] : 0;
					idl(4); rdc(half, o);			// LDA (zp),Y
					idl(6); rdc(half, o); wrc(half, o, old ^ 0xff);	// EOR #$FF (2 cycles), STA (zp),Y
					idl(4); rdc(half, o);			// CMP (zp),Y
					if (!isRam()) break;			// (not RAM: the sizing ends here)
					idl(8); rdc(half, o); wrc(half, o, old);
					idl(12); sized++;
				}
				idl(40); idl(3); rdc(0, 0x1ffc);
				// an image at $8000 only with 0 at $9FFC: the OS takes it for a right slot cartridge: JMP ($9FFE), and
				// the 6502 is in the image (its first fetches; with b3on $BFFC was RAM to the OS above: no left cartridge)
				if (llo && M.byte(0x9ffc) === 0) {
					idl(5); rdc(0, 0x1ffe); rdc(0, 0x1fff);
					const init = M.byte(0x9ffe) | M.byte(0x9fff) << 8;
					if (init < 0x8000 + 8192 - BT.size || init > 0x9ff0) throw new Error(`the image's init address $${h4(init)} isn't in it`);
					for (let i = 0; i < 8; i++) rdc(0, init + i);
					big.rightStart = init;
				}
				// $F1AC: LDX RAMSIZ / CPX #$B0 / BCS / LDX $BFFC / BNE / INC $06 / JSR $F239 = JMP ($BFFE): the OS has no
				// RAM test here: with RAM below $B000 (a cartridge at $8000) a 0 at $BFFC, the cartridge's or bank 3's
				// RAM's, is a left cartridge to it, and its init at ($BFFE) must be in an image
				idl(3); rdc(1, 0x1ffc);
				if (sized < 3) {
					const at = (a) => (M.byte(a) >= 0 ? M.byte(a) : b3on ? ramM[a - 0x8000] : 0xff);
					const init = at(0xbffe) | at(0xbfff) << 8;
					if (!at(0xbffc) && M.byte(init) < 0) act(() => `the OS: RAMSIZ $${(0x80 + sized * 16).toString(16)}, $BFFC = 0: a left cartridge, JSR ($BFFE) = $${h4(init)}: not in the cartridge`);
				}
				idl(5); rdc(1, 0x1ffe); rdc(1, 0x1fff);
				// LDA ($80),Y / STA ($82),Y / INY / BNE: opcodes and operands from the cartridge, the pointers and the store in RAM
				// ref4=r|w: a cycle of ANTIC's at $8000-$9FFF (a read, or with R/W low) before each of the loop's cycles in turn
				const R4 = (opts.find((x) => x.startsWith('ref4=')) || '').slice(5);
				for (let y = 0; y < 48; y++) {
					const cyc = [() => rdc(1, 0x1a), () => rdc(1, 0x1b), () => ram(0), () => ram(0), () => rdc(1, y * 11), () => rdc(1, 0x1c), () => rdc(1, 0x1d), () => ram(0), () => ram(0), () => ram(0),
						() => ram(1), () => rdc(1, 0x1e), () => rdc(1, 0x1f), () => rdc(1, 0x1f), () => rdc(1, 0x20), () => rdc(1, 0x1a)];
					cyc.forEach((f, i) => { if (R4 && i === y % cyc.length) { if (R4 === 'w') wrc(0, 0x80 + y, rnd()); else rdc(0, 0x80 + y); } f(); });
				}
			}
			// the power-on state: the vectors first, as the OS reads them; $9FFC (a 0 there in the image: $FF)
			for (let o = 0x1ffa; o < 0x2000; o++) s5(o);
			if (M.lo) s4(0x1ffc);
			for (let i = 0; i < 40; i++) { any(rnd() & 0x1fff); if (i % 3 === 0) ram(i % 2); }
			for (let o = 0x0100; o < 0x0118; o++) s5(o);
			// preloaded (v0.2.17): the power-on view is in the buffer before the start: none of these reads was a flash read
			act(() => (guard.fromFlash ? `the power-on view: ${guard.fromFlash} of the read loop's bytes came from flash, want all from the buffer` : null));
			let lowRam = null;
			if (b3on && !M.lo) lowRam = ramTest(0);		// RAM at $8000-$9FFF under a cartridge that shows only $A000-$BFFF
			if (b3on && !M.hi) ramTest(1);				// ... at $A000-$BFFF over one that shows only $8000-$9FFF
			// (Flash MegaCart 4 MB: its bank 255 is never shown: the byte $FF is "off")
			const tour = BT.type === 63 ? [1, 253, 128, 0, 127, 254] : [...new Set([1, banks - 1, banks >> 1, 0, 2 % banks, 1 % banks, BT0 ? BT.start : 0])];
			const canSwitch = banks > 1 && bankTo(tour[0]);
			for (const b of canSwitch ? tour : []) {
				bankTo(b);
				s5(0x1ffc);	// a read in the very next cycle
				// Flash MegaCart 4 MB: a write above $D51F and a read of $D500-$D51F switch nothing
				if (BT.type === 63) { cc(0x20 + (rnd() % 0xe0), 1, (b + 7) & 0x7f); s4(rnd() & 0x1fff); cc(rnd() & 0x1f, 0, 0); s5(rnd() & 0x1fff); }
				for (let i = 0; i < 30; i++) { const r = rnd() % 8; if (r < 6) any(rnd() & 0x1fff); else ram(r === 7); }
				// two cycles on one address, then the next: the byte must stay, and the read after is timed from its own cycle
				for (let i = 0; i < 3 && M.hi; i++) {
					const o = rnd() & 0x1ffe;
					s5(o);
					add({ addr: 0xa000 | o, region: 's5', rw: 1, hold: true, expect: M.byte(0xa000 | o), what: `state ${M.state()} read $${h4(0xa000 | o)} again` });
					s5(o + 1);
				}
				// back to back, over a file sector's end (16 bytes of header: at $x1F0), a 4K bank's and the 8K's
				for (let o = 0x01e6; o < 0x01fa; o++) s5(o);
				for (let o = 0x0ffa; o < 0x1006; o++) s5(o);
				for (let o = 0x1ffc; o < 0x2000; o++) s4(o);
				for (let o = 0; o < 4; o++) s5(o);
				if (BT.type === 18) for (let o = 0x0fe8; o < 0x1004; o++) s4(o);	// (through $8FF6-$8FF9: the banks switch under the reads)
				// Bounty Bob's own switches (the game, 2026-12-20, in Altirra): its table at $A001-$A01D, STA $8FF6 .. STA $9FF9
				// each followed by RTS (JSR'd), so a WRITE switches, in the 4th cycle of the STA; then the RTS, its stack in RAM,
				// and reads of the 4K just switched a few cycles on (LDY $9E7E,X 5 cycles after LDA $9FF9; JSR into it)
				if (BT.type === 18) for (let k = 0; k < 8; k++) {
					const sa = 0x0ff6 + (k & 3) + (k & 4 ? 0x1000 : 0);
					s5(0x0001 + k * 4); s5(0x0002 + k * 4); s5(0x0003 + k * 4); wrc(0, sa, rnd());
					s5(0x0004 + k * 4); s5(0x0005 + k * 4); ram(0); ram(0); ram(0);
					for (let i = 0; i < 6; i++) s4((sa & 0x1000) | (rnd() & 0x0fff));
				}
				// ... and a switch right after cycles that aren't the cart's (LDA $9FF9 run from RAM at $0DF0), the fill at
				// any step there: a few of them before most switches, hundreds before some (the fill reaches its pieces' ends)
				if (BT.type === 18) for (let k = 0; k < 400; k++) {
					if (k % 2) { wrc(0, 0x0ff6 + ((rnd() >>> 5) & 3) + (rnd() & 0x1000), rnd()); s5(0x0004); s5(0x0005); }	// (JSR $A001's STA $8FF6, its RTS)
					for (let i = k % 7 ? 1 + (k >> 1) % 12 : 200 + (rnd() >>> 5) % 400; i > 0; i--) ram(rnd() & 1);
					const sa = 0x0ff6 + ((rnd() >>> 5) & 3) + (rnd() & 0x1000);
					if (rnd() & 2) rdc(0, sa); else wrc(0, sa, rnd());
					ram(0); ram(0); s4((sa & 0x1000) | (rnd() & 0x0fff)); s4(rnd() & 0x1fff);
				}
				// a write to the cartridge's ROM: never driven, nothing stored
				wrc(1, rnd(), rnd());
				s5(rnd() & 0x1fff);
				// the same again, and at once another
				bankTo(b); bankTo(tour[0]); bankTo(b); any(0x0000); any(0x1fff);
				// a cycle or two that aren't the cart's between a switch and the read (a program in RAM that switches,
				// as BIGRAND does): after a switch by data core 1's sample point comes 15 cycles late, and the view's
				// copy, which it does in that cycle, runs to the cycle's end: the next cycle's read must be served
				// (an XL/XE: core 1 must not wait for PHI2's rise once it has risen: v0.2.19's first build did)
				bankTo(tour[0]); ram(0); s5(rnd() & 0x1fff); bankTo(b); ram(1); ram(0); any(rnd() & 0x1fff); bankTo(tour[0]); ram(0); ram(1); ram(0); s5(rnd() & 0x1fff); bankTo(b);
				if (lowRam) for (let i = 0; i < 4; i++) rdc(0, lowRam[(rnd() >>> 3) % lowRam.length]);	// the RAM keeps its bytes through the switches
			}
			// a read of $D5xx is never answered
			add({ addr: 0xd500 | 0x85, region: 'cctl', rw: 1, quiet: true }); M.cctl(0x85, 0, 0); switches++;
			s5(0x0123); s4(0x0123);
			// off (the types that can): nothing driven at its addresses, or with b3on the RAM there; on again
			const off = sw((c) => !c.hi && (!M.lo || !c.lo));
			if (off) {
				for (let i = 0; i < 8; i++) { any(rnd() & 0x1fff); if (i & 1) ram(0); }
				wrc(1, 0, 0x55);
				if (b3on) { ramTest(1); ramTest(0); }
				if (bankTo(tour[0])) {
					for (let i = 0; i < 6; i++) any(rnd() & 0x1fff);
					if (lowRam) for (let i = 0; i < 6; i++) rdc(0, lowRam[i]);
					sw((c) => !c.hi);
					if (b3on) for (let i = 0; i < 6; i++) { rdc(1, 0x1ee + i); rdc(0, 0x1ee + i); }
					bankTo(tour[tour.length - 1]);
				}
				for (let i = 0; i < 8; i++) any(rnd() & 0x1fff);
			}
			// each 8K by itself (SIC)
			if (BT.type >= 54 && BT.type <= 56) for (let i = 0; i < 8; i++) {
				sw((c) => c.lo === !!(i & 1) && c.hi === !!(i & 2) && c.bank === (i * 3) % banks);
				for (let j = 0; j < 8; j++) any(rnd() & 0x1fff);
				if (b3on && (!M.lo || !M.hi)) { const half = M.lo ? 1 : 0, o = rnd() & 0x1fff; wrc(half, o, rnd()); rdc(half, o); }
			}
			for (let i = 0; i < 8; i++) any(rnd() & 0x1fff);
			act(() => {
				if (big.slowDuring) return `${big.slowDuring} flash reads at the menu's divider after ACTIVATE`;
				if (ssi.baudr !== BIG_DIV || ssi.dly !== RX_DELAY) return `the engines' SSI at the end: divider ${ssi.baudr}, RX delay ${ssi.dly}`;
				if (big.flashCode) return 'flash code ran at the fast divider';
				if (guard.bad || c1.bad) return 'a loop left its code or its memory';
				if (c1.c0waits) return `core 0 waited ${c1.c0waits} times for core 1's flash read`;
				if (c1.fallLate) return `core 1 took pin S's fall more than ${FALL_LATE} cycles late ${c1.fallLate} times (${c1.fallAt.join(' ')}): pin S is low for ${ras ? 37 : 70}`;
				if (c1.rerefLate) return `core 1 set its time without the fall more than ${REREF_LATE} cycles after it ${c1.rerefLate} times`;
				if (canSwitch && c1.ptr.length < tour.length) return `the shared pointer written ${c1.ptr.length} times in ${switches} accesses`;
				if (b3on) { let bad = 0; for (let i = 0; i < 16384; i++) if (mcu.sramView.getUint8(ramAt + i - 0x20000000) !== ramM[i]) bad++; if (bad) return `bank 3's RAM: ${bad} bytes aren't what the 6502 wrote`; }
				return null;
			});
			big.switches = () => `${switches} switch accesses${canSwitch ? '' : ' (the type has no banks)'}${off ? ', off and on' : ''}${big.rightStart ? `; $9FFC = 0 unpatched, JMP ($9FFE) to $${h4(big.rightStart)}` : ''}`;
		}
	}
	}	// (not lockstep)
}

const probeOptEarly = opts.some((x) => x.startsWith('ramprobe='));
let flashHooks = null, bigLogText = null;
// ramprobe= with fs=: the RAM probe's last command writes the menu start's
// line to /TIMING.TXT (timing_log): the flash writes are done here as well,
// and the line is printed. (disktest diskwrite: a disk's sector; tapelog: /TAPE.TXT)
const timingLines = [];
if ((probeOptEarly || LOCKSTEP || opts.includes('diskwrite') || opts.includes('tapelog')) && fsOpt && mapPath) flashHooks = { erase: symbolAt('flash_range_erase') & ~1, program: symbolAt('flash_range_program') & ~1, fwrite: symbolAt('f_write') & ~1, erased: 0, programmed: 0 };

/*
 tapetest - with fs=flashfs-f.img (run_tests.sh: ALPHA.CAR, PROT.ATX,
 SHORT.ATR, TAPE.CAS, TURBO.CAS, VOID.CAS, entries 0 to 5): the image formats
 beyond ATR against the real file system. The drive list takes the ATX and
 not a tape; the ATX alone mounts as D1:. TURBO.CAS (TAPE.CAS with an 'fsk '
 chunk: a turbo tape) and VOID.CAS (no boot file: the end-of-file record
 first) are refused with their messages, answer 4; TAPE.CAS (tests/mkcas.py
 --boot: a two-record part 1, header $00 $02 LOAD $3000 INIT $3006, then
 (11i + 3) & $FF) answers 8, and after ACTIVATE atr400_run has the window with
 the boot ROM's tape pieces and gives each request, played here as disktest
 plays the disks', the tape's next record: part 1 to LOAD and on, whatever
 the request says; $88 with the record after it, for the C: handler's buffer;
 then the program's reads.
 With the tape at its end and 5 s without a request (the Pico's timer put on)
 TapeVbi's last jmp leads to TapeEnd. tapetest=early: a control, the window
 expected so after 4 s: must fail.
*/
if (tapeOpt && !engine) {
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const text = (a, str, what) => [...str].forEach((ch, i) => rd(a + i, ch.charCodeAt(0), `${what}[${i}]`));
	const cmdN = (cmd, n, polls = 4000) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, polls); };
	const drive = (cmd, n, changed, count, what) => {
		cmdN(cmd, n);
		rd(0x01, changed, `${what}: list changed`);
		rd(0x02, count, `${what}: drives`);
	};
	const drives = (n, what) => add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
		const got = readRam32(symbolAt('num_drives'));
		return got === n ? null : `${what}: num_drives ${got}, want ${n}`;
	} });
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	command(0x01);
	rd(0x01, 0, 'READ_CUR_DIR status');
	rd(0x02, 6, 'READ_CUR_DIR entries');
	cmdN(0x02, 1); text(0x02, 'PROT.ATX\0', 'entry 1: name');
	cmdN(0x02, 3); text(0x02, 'TAPE.CAS\0', 'entry 3: name');
	// the drive list: an ATX is a disk, a tape isn't
	drive(0x07, 3, 0, 0, 'ADD_DRIVE 3 (a tape)');
	drive(0x07, 1, 1, 1, 'ADD_DRIVE 1 (an ATX)');
	cmdN(0x02, 1); text(MARGIN, 'D1:\0', 'entry 1 in the list: margin');
	drive(0x08, 0, 1, 0, 'REMOVE_DRIVE');
	// the ATX alone, as D1:
	cmdN(0x00, 1, 4000);
	rd(0x01, 3, 'OPEN_ITEM on the ATX: a disk image');
	command(0x24);
	rd(0x01, 0, 'MOUNT_ATR_400 with the ATX');
	drives(1, 'the ATX mounted');
	// a turbo tape and one with no boot file: refused at the open, with their messages
	cmdN(0x00, 4, 4000);
	rd(0x01, 4, 'OPEN_ITEM on TURBO.CAS: refused');
	text(0x02, 'CAS file has turbo data\0', 'its message');
	cmdN(0x00, 5, 4000);
	rd(0x01, 4, 'OPEN_ITEM on VOID.CAS: refused');
	text(0x02, 'CAS boot record 1 is bad\0', 'its message');
	cmdN(0x00, 3, 4000);
	rd(0x01, 8, 'OPEN_ITEM on TAPE.CAS: a tape');
	drives(0, 'the tape open');
	add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0xff });	// ACTIVATE_CART
	const wait = (n) => { for (let i = 0; i < n; i++) add({ addr: 0x0600, region: 'ram', rw: 1 }); };
	const look = (f) => add({ addr: 0x0600, region: 'ram', rw: 1, action: f });
	const h = (v) => '$' + v.toString(16).toUpperCase().padStart(2, '0');
	const at = (name) => symbolAt(name) - 0x20000000, label = (l) => parseInt(romH.match(new RegExp(`A8PicoCart_rom_${l} 0x([0-9A-F]+)`))[1], 16);
	const same = (a, want, what) => {	// the Pico's RAM at a
		const i = want.findIndex((v, k) => mcu.sram[a + k] !== v);
		return i < 0 ? null : `${what}[${i}]: ${h(mcu.sram[a + i])}, want ${h(want[i])}`;
	};
	const boot = [0x00, 0x02, 0x00, 0x30, 0x06, 0x30, ...Array.from({ length: 250 }, (_, i) => (11 * i + 3) & 0xff)];
	const HEAD = rom.slice(label('TapeHeadAt'), label('TapeTailAt')), TAIL = rom.slice(label('TapeTailAt'), label('TapeEndAt')), END = rom.slice(label('TapeEndAt'), label('TapePiecesEnd'));
	const RUN = label('TapeRunAt'), CHAIN = label('TapeChainHi'), WORK = rom[0x1d02], READ1 = 0x1d00 + 6 + 8;
	TAIL.splice(RUN - label('TapeTail'), 2, 0x06, 0x30);	// LOAD + 6
	wait(20000);
	look(() => same(at('atr_win'), HEAD, 'the window, TapeVbi') || same(at('atr_win') + label('TapeTail'), TAIL, 'the window, TapeRun') ||
		same(at('atr_win') + 0x3d, rom.slice(0x1e3d, 0x1e00 + label('TapeTail')), 'the window, the hand-over') || same(at('atr_win') + 0xec, [...boot.slice(0, 6), 0, 0x80, 0xff, 0x80], 'the header and BPTR, FTYPE, FEOF, BLIM for CasBoot'));
	// a request: the DCB's dbuf and n; the status, the bytes in atr_buf and where the copy routine puts them
	const ask = (dbuf, n, status, data, what, to = dbuf) => {
		look(() => {
			const win = at('atr_win'), seq = at('atr_go_seq');
			[0x60, 0, 0x52, 0x40, dbuf & 255, dbuf >> 8, 3, 0, n & 255, n >> 8, 0, 0].forEach((b, i) => { mcu.sram[win + 0xec + i] = b; });
			mcu.sram[win + 0xf9] = 0;
			mcu.sram[at('atr_go_arg')] = 0x87;
			mcu.sram[seq]++;
			mcu.core.eventRegistered = true, mcu.core.waiting = false;
			return null;
		});
		wait(6000);
		look(() => {
			const win = at('atr_win'), st = mcu.sram[win + 0xf9], buf = win + WORK + rom[READ1 + 3], end = (to + data.length - 256) & 0xffff;
			if (st !== status) return `${what}: status ${h(st)}, want ${h(status)}`;
			return data.length ? same(at('atr_buf'), data, what) || same(buf, [end & 255, end >> 8], `${what}: its address`) :
				same(win + WORK, rom.slice(0x1d2e, 0x1d31), `${what}: no data`);
		});
	};
	const pat = (p) => Array.from({ length: 128 }, (_, i) => (37 * p + 5 * i) & 0xff), rec = (c, d) => [0x55, 0x55, c, ...d];
	ask(0x1234, 0, 1, boot.slice(0, 128), 'part 1, record 1', 0x3000);
	ask(0x1234, 0, 1, boot.slice(128), 'part 1, record 2', 0x3080);
	ask(0x1234, 0, 0x88, rec(0xfe, pat(0).map(() => 0)), 'the end-of-file record, for the C: handler: part 1 is over', 0x03fd);
	ask(0x03fd, 131, 1, rec(0xfc, pat(1)), 'the program\'s first read');
	ask(0x4000, 131, 0x8f, rec(0xfc, pat(2)), 'a wrong sum');
	ask(0x4100, 40, 1, Array.from({ length: 40 }, (_, i) => 7 + 3 * i), 'a record of 40 bytes');
	ask(0x4100, 40, 0x8a, [], 'a record of another length');
	ask(0x03fd, 131, 1, rec(0xfc, pat(4)), 'the record after it');
	ask(0x03fd, 131, 1, rec(0xfa, [...pat(5).slice(0, 50), ...Array(77).fill(0), 50]), 'a part record');
	ask(0x03fd, 131, 1, rec(0xfe, pat(0).map(() => 0)), 'the C: file\'s end');
	const tm = mcu.peripherals[0x40054], tr = tm.readUint32.bind(tm);
	let skip = 0;	// us
	tm.readUint32 = (off) => (off === 0x28 ? (tr(off) + skip) >>> 0 : tr(off));
	const later = (s) => { look(() => { skip += s * 1e6; mcu.core.eventRegistered = true, mcu.core.waiting = false; return null; }); wait(2000); };
	const chain = (hi, what) => look(() => same(at('atr_win') + CHAIN, [hi], what));
	later(60);
	chain(0xe4, 'TapeVbi with a record to come');
	ask(0x03fd, 131, 1, rec(0xfc, pat(6)), 'the last record');
	later(4);
	chain(tapeOpt === 'tapetest=early' ? 0xd5 : 0xe4, 'TapeVbi 4 s after it');
	later(1.1);
	chain(0xd5, 'TapeVbi 5 s after it');
	look(() => same(at('atr_win') + WORK + 3, END, 'TapeEnd'));
	ask(0x03fd, 131, 0x8a, [], 'past the tape\'s end');
	chain(0xe4, 'TapeVbi after a request');
	// /TAPE.TXT's numbers: 12 requests, 11 of 11 records read (part 1: 2; the last request found none), the last status, its DCB
	look(() => same(at('cart_ram') + TAPE_LOG, [0x45, 0x50, 0x41, 0x54, 12, 0, 11, 0, 11, 0, 2, 0x8a, 0x60, 0, 0x52, 0x40, 0xfd, 3, 3, 0, 131, 0, 0, 0], 'the log\'s numbers'));
}

// disktest (fs=flashfs-m.img: DISK01.ATR to DISK11.ATR, each sector's bytes
// its number): the drive list's ten disks mounted and served by the
// firmware's own command path (atr400_run on core 0, atr_dev.c, atr_sio.c,
// FatFs), as mkdisktest.py's set is read on an 800: each pass reads a
// filler sector and the marker of D1:, then D2:, D3:, D4:; every other pass
// with SELECT held at D1:'s first read. D1: must go through the ten disks,
// D2:-D4: keep disks 2-4 (the user's 800, merge-all, bank 3 on: after the
// first SELECT the set's D2: said NO DRIVE; here, core 0 alone, it
// doesn't). d2moves: a control, D2: expected to move with D1:: must fail.
// diskwrite: one pass, then a sector written to D1: ('P', then 'W' with the same
// bytes) and read back: FatFs and flash_fs.c in the firmware itself, the flash's
// part done here (flashHooks). In flash after it: the journal's first record
// struck out (one map block replaced), and nothing for the same bytes again
if (opts.includes('disktest') && !engine) {
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	const cmdN = (cmd, n, polls = 4000) => { add({ addr: 0xd500, region: 'cctl', rw: 0, data: n }); command(cmd, polls); };
	const sramAt = (name) => symbolAt(name) - 0x20000000;
	const wr32 = (at, v) => { for (let k = 0; k < 4; k++) mcu.sram[at + k] = (v >>> (8 * k)) & 0xff; };
	const h2 = (v) => '$' + v.toString(16).toUpperCase().padStart(2, '0');
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	command(0x01);
	rd(0x01, 0, 'READ_CUR_DIR status');
	rd(0x02, 11, 'READ_CUR_DIR entries');
	for (let i = 0; i < 10; i++) { cmdN(0x07, i, 40000); rd(0x01, 1, `ADD_DRIVE ${i}`); }
	cmdN(0x00, 0, 4000);
	rd(0x01, 3, 'OPEN_ITEM: a disk image');
	command(0x24, 40000);
	rd(0x01, 0, 'MOUNT_ATR_400 status');
	add({ addr: 0x0600, region: 'ram', rw: 1, action: () => (readRam32(symbolAt('num_drives')) === 10 ? null : `num_drives ${readRam32(symbolAt('num_drives'))}, want 10`) });
	const warn = console.warn;
	console.warn = (...a) => { if (!(typeof a[0] === 'string' && a[0].startsWith('Read from invalid SIO address'))) warn(...a); };
	// (core 0 past multicore_launch_core1: no core 1 runs here, as tapetest)
	add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
		const sio = mcu.sio, r = sio.readUint32.bind(sio), w = sio.writeUint32.bind(sio);
		const echo = [];
		sio.readUint32 = (off) => (off === 0x50 ? (echo.length ? 1 : 0) | 2 : off === 0x58 ? (echo.length ? echo.shift() : 0) : r(off));
		sio.writeUint32 = (off, v) => { if (off === 0x54) echo.push(v >>> 0); else if (off !== 0x50) w(off, v); };
		return null;
	} });
	add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0xff });	// ACTIVATE_CART
	for (let i = 0; i < 20000; i++) add({ addr: 0x0600, region: 'ram', rw: 1 });
	// one SIO command through the trap, as core 1 hands it over: the DCB in
	// AW_DCB, AW_GO's byte (CONSOL | $80), the count, and its SEV (core 0
	// sleeps in __wfe with no print text waiting). Then the status and, for
	// a read, the sector's first byte (its disk's number)
	const sev = () => { mcu.core.eventRegistered = true; mcu.core.waiting = false; };
	const sio = (unit, cmd, sector, go, want, what, cycles = 6000) => {
		add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
			const win = sramAt('atr_win');
			[0x31, unit, cmd, cmd === 0x52 ? 0x40 : 0x80, 0x00, 0x04, 0x03, 0x00, 0x80, 0x00, sector, 0].forEach((b, i) => { mcu.sram[win + 0xec + i] = b; });
			mcu.sram[win + 0xf9] = 0;
			mcu.sram[sramAt('atr_go_arg')] = go;
			wr32(sramAt('atr_go_seq'), readRam32(symbolAt('atr_go_seq')) + 1);
			sev();
			return null;
		} });
		for (let i = 0; i < cycles; i++) add({ addr: 0x0600, region: 'ram', rw: 1 });
		add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
			const st = mcu.sram[sramAt('atr_win') + 0xf9], got = mcu.sram[sramAt('atr_buf')];
			if (st !== 1) return `${what}: status ${h2(st)}, want $01`;
			return got === want ? null : `${what}: disk ${got}, want disk ${want}`;
		} });
	};
	const GO = 0x87, SELECT = 0x85;
	let d1 = 1;
	const dw = opts.includes('diskwrite');
	for (let pass = 0; pass < (dw ? 1 : 22); pass++) {
		const sel = pass % 2 === 1;
		if (sel) d1 = d1 % 10 + 1;
		sio(1, 0x52, 17 + (pass & 1), sel ? SELECT : GO, d1, `pass ${pass}: D1:'s filler${sel ? ' (SELECT)' : ''}`);
		sio(1, 0x52, 16, GO, d1, `pass ${pass}: D1:`);
		for (let u = 2; u <= 4; u++) sio(u, 0x52, 16, GO, opts.includes('d2moves') ? (d1 + u - 2) % 10 + 1 : u, `pass ${pass}: D${u}:`);
	}
	if (dw) {
		let programmed = 0;
		const act = (action) => add({ addr: 0x0600, region: 'ram', rw: 1, action });
		const records = () => Buffer.from(mcu.flash.subarray(0xf0000, 0xf0010)).toString('hex');
		for (const cmd of [0x50, 0x57]) {
			// (the 6502's part: the command; its data, $EE and 127 zeros, and their sum; AW_GO = 0, the data is in)
			act(() => { const buf = sramAt('atr_buf'); mcu.sram.fill(0, buf, buf + 128); mcu.sram[buf] = mcu.sram[buf + 128] = 0xee; return null; });
			sio(1, cmd, 20, GO, 0xee, `D1:'s sector 20, command ${h2(cmd)}`);
			sio(1, cmd, 20, 0, 0xee, `D1:'s sector 20, command ${h2(cmd)}, its data`, 40000);
			act(() => {
				const n = flashHooks.programmed - programmed;
				programmed += n;
				if (cmd === 0x57) return n ? `the same bytes again: ${n} bytes programmed, want none` : null;
				return n && records() === '00'.repeat(8) + 'ff'.repeat(8) ? null : `a sector written: ${n} bytes programmed, the journal's first two records ${records()}, want one struck out`;
			});
		}
		sio(1, 0x52, 21, GO, 1, "D1:'s sector 21");
		sio(1, 0x52, 20, GO, 0xee, "D1:'s sector 20 read back");
		sio(2, 0x52, 20, GO, 2, "D2:'s sector 20");
	}
}

// 1. menu ROM reads in a 6502-like stream, with RAM reads and writes between
if (!engine && !dirOpt && !bannerOpt && !opts.includes('drivetest') && !opts.includes('readertest') && !tapeOpt && !opts.includes('disktest') && !rOpt && !bigOpt && !replayOpt) {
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
// (not with diag=: the menu's first command after the reboot is diagcmd's)
if (!diagOpt) {
	add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0x04 });
	for (let i = 0; i < 4000; i++) add({ addr: 0xd500, region: 'cctl', rw: 1, poll: 0x11 });
}
// 5. and the menu ROM still reads correctly afterwards
for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
// scan: the menu's bus timing scan (CART_CMD_BUS_SCAN, then ScanLoop in RAM):
// each echo write carries what the cart drove in the read before it, so a
// bad sample point shows as a bad echo, as on the real machine.
// rescans=N: then RESET in the menu N times (its RESET routine's ROOT_DIR,
// then the scan again, the Pico not restarted): each scan must start where
// the first did, at the measurement's starting point, and choose what the
// first chose, not later each time (finding 11: the scan drifted when it
// started from the point in use). drift, a control that must fail: before
// each of those scans the firmware's ras_first_delay is set to the point in
// use, so the scan starts from there, as it did before the fix
if (opts.includes('scan')) {
	const rescans = optNum('rescans', 0), drift = opts.includes('drift');
	const ramr = (n) => { for (let j = 0; j < n; j++) add({ addr: 0x0600 + (j & 0x1f), region: 'ram', rw: 1 }); };
	const act = (fn) => add({ addr: 0x0600, region: 'ram', rw: 1, action: fn });
	const echo = (readAddr, region, writeAddr) => {
		const w = { addr: writeAddr, region: 'cctl', rw: 0, data: 0 };
		add({ addr: readAddr, region, rw: 1, cartread: true, capture: w });
		ramr(3);
		add({ addr: writeAddr, region: 'cctl', rw: 1, cartread: true });	// STA abs,X's dummy read
		add(w);
	};
	const scanRun = (what) => {
		command(0x30, 400);
		for (let loop = 0; loop < 1460; loop++) {	// > (16384 + 32 * 16384) bus cycles
			for (let i = 15; i >= 0; i--) {
				ramr(3); echo(0xd5a0 + i, 'cctl', 0xd5b0 + i);
				ramr(3); echo(0xbf00 + i, 's5', 0xd5c0 + i);
				ramr(5);
			}
			ramr(3); add({ addr: 0xd5d0, region: 'cctl', rw: 1, cartread: true }); ramr(5);
		}
		add({ addr: 0xd5d0, region: 'cctl', rw: 1, expect: 0xa5, what: `${what} done ($D5D0 = $A5)` });
	};
	// the sample point in use and the scan's map ($D560) after each scan
	const delayNow = () => readRam32(symbolAt('ras_sample_delay'));
	const mapNow = () => { const d5 = symbolAt('cart_d5xx') - 0x20000000; return String.fromCharCode(...mcu.sram.subarray(d5 + 0x60, d5 + 0x60 + 40)).trim(); };
	scanRun('scan');
	if (rescans) {
		act(() => {
			scanChoices.push([delayNow(), mapNow()]);
			return mode === 'xl' || mapNow().includes('*') ? null : `the scan chose nothing: "${mapNow()}"`;
		});
		for (let n = 1; n <= rescans; n++) {
			for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
			command(0x04);	// RESET in the menu: its RESET routine's ROOT_DIR
			if (drift) act(() => { mcu.sramView.setUint32(symbolAt('ras_first_delay') - 0x20000000, delayNow(), true); return null; });
			for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
			scanRun(`scan after RESET ${n}`);
			act(() => {
				const [d0, map0] = scanChoices[0], d = delayNow(), map = mapNow(), from0 = map0.split(' ')[0], from = map.split(' ')[0];
				scanChoices.push([d, map]);
				const bad = [];
				if (from !== from0) bad.push(`started at ${from}, the first at ${from0}`);
				if (d !== d0) bad.push(`chose ${d}, the first ${d0}`);
				return bad.length ? `the scan after RESET ${n} ${bad.join(' and ')} ("${map0}", now "${map}")` : null;
			});
		}
	}
	for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
}
// ramprobe=48|48v|32|24|16|rom: the menu's RAM probe (do_ram_probe; bank3.h)
// on a machine with that much RAM (rom: 32K and a cartridge in the 800's
// right slot, a ROM at $8000-$9FFF): CART_CMD_RAM_PROBE, then at four
// addresses of $8000, $6000 and $4000 a read, four patterns written and
// compared and the old byte written back, as the 6502 does it: each access
// after an opcode and an operand from the menu's ROM and two zero page
// reads, and each write after the read of the same address that STA (zp),Y
// makes (so 60 cycles in bank 3). Then bank 3 again with RD4 held high (a
// write of 1 to $D51E, 0 after it: the pin is checked), where a RAM card is
// switched off; then the passes, the open bus reads and RAMSIZ at $D510 and
// CART_CMD_RAM_REPORT. The cart must give the verdict and the diagnostics'
// line for that machine, and it must never drive a cycle in bank 3: with
// 48K the RAM card answers those reads (bus:, checked at all three points of
// the cycle). The card's byte is on the cart's pins in its reads with 48v
// (an 800's data buffer passing it on) and isn't with 48; the right slot's
// ROM always is; an address nothing answers shows its high byte, the last
// byte on the bus. nodummy: the probe without the reads before its writes
// (40 cycles: not a 6502's; a control, the verdict must be "odd"). On an
// XL/XE bus there is no probe, only the line.
const probeOpt = (opts.find((x) => x.startsWith('ramprobe=')) || '').slice(9);
if (probeOpt) {
	// RAM at $4000, $6000, $8000; the card's reads on the cart's pins; RAMSIZ;
	// the verdict (bank3_verdict_t); the line; a ROM at $8000
	const MACHINES = { 48: [1, 1, 1, 0, 0xa0, 2, 'RAM 16+16+16 SA0 card d0 W16+16 r0'], '48v': [1, 1, 1, 1, 0xa0, 2, 'RAM 16+16+16 SA0 card d0 W16+16 r0'],
		32: [1, 1, 0, 0, 0x80, 1, 'RAM 16+16+0 S80 free d0 W16+16 r0'], 24: [1, 0, 0, 0, 0x60, 4, 'RAM 16+8+0 S60 odd d0 W16+16 r0'],
		16: [0, 0, 0, 0, 0x40, 3, 'RAM 16+0+0 S40 16K d0 W16+16 r0'], rom: [1, 1, 0, 0, 0x80, 1, 'RAM 16+16+0 S80 free d0 W16+16 r0', 1] };
	if (!MACHINES[probeOpt]) throw new Error(`no ramprobe=${probeOpt}`);
	// rightslot: RD4 is held high from outside (a cartridge in the 800's right
	// slot ties it to +5V): the cart reads it at its start, before driving it.
	// What would be "free" is then "right", K is refused, and r1 is in the line
	if (rightSlot) for (const k in MACHINES) { MACHINES[k][6] = MACHINES[k][6].replace(' r0', ' r1').replace(' free ', ' right '); if (MACHINES[k][5] === 1) MACHINES[k][5] = 6; }
	// (the RAM line says "free" on a 32K machine: from the merge with bank 3
	// on by itself, the switch goes on after the report, by the menu's
	// start-up step: b3launch=start below)
	const nodummy = opts.includes('nodummy');
	if (nodummy) MACHINES[32] = [1, 1, 0, 0, 0x80, 4, 'RAM 16+16+0 S80 odd d0 W16+16! r0'];
	// want=: a control, the answer of another machine expected (it must fail)
	const M = MACHINES[probeOpt], E = MACHINES[(opts.find((x) => x.startsWith('want=')) || '').slice(5) || probeOpt];
	const rd = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	// (a line that ends in " E": the count after it, the writes that were right
	// at the sample point already, depends on this run's timing: not checked)
	const text = (str) => { [...str].forEach((ch, i) => rd(2 + i, ch.charCodeAt(0), `RAM line[${i}]`)); rd(2 + str.length, 0, 'RAM line ends'); };
	const pin = (g, want, what) => add({ addr: 0x0600, region: 'ram', rw: 1, action: () => (!!mcu.gpio[g].outputValue === want ? null : what) });
	const probeRun = () => {
	command(0x31, fsOpt ? 60000 : 4000);	// (an XL/XE's line in /TIMING.TXT is written here)
	rd(0x01, mode === 'xl' ? 0 : 1, 'RAM_PROBE: probe wanted (400/800 only)');
	if (mode === 'xl') text('RAM: XL/XE, no bank 3 RAM');
	else {
		const mem = new Map(), base = [0x40, 0x60, 0x80, 0xa0], lo = [0x00, 0xa5, 0x5a, 0xff], hi = [0x00, 0x0a, 0x13, 0x1b], pat = [0x55, 0xaa, 0x0f, 0xf0];
		let rd4 = false;	// held high: a RAM card at $8000 is switched off
		const ram = (r) => M[r] && !(r === 2 && rd4), rom = (r) => r === 2 && M[7];
		const fetch = () => {
			for (let i = 0; i < 2; i++) add({ addr: 0xa000 | (rnd() & 0x1fff), region: 's5', rw: 1, cartread: true });
			for (let i = 0; i < 2; i++) add({ addr: 0x0090 + i, region: 'ram', rw: 1 });
		};
		const read = (r, a) => {
			const v = ram(r) || rom(r) ? (mem.has(a) ? mem.get(a) : (a * 7 + 3) & 0xff) : a >> 8;
			// (r = 3: $A000-$BFFF, the menu's ROM: the cart answers the reads)
			add(r === 3 ? { addr: a, region: 's5', rw: 1, cartread: true } : r === 2 ? { addr: a, region: 's4', rw: 1, bus: rom(r) || (ram(r) && M[3]) ? v : a >> 8 } : { addr: a, region: 'ram', rw: 1 });
			return v;
		};
		const rdc = (r, a) => { fetch(); return read(r, a); };
		const wrc = (r, a, v) => { fetch(); if (!nodummy) read(r, a); if (ram(r)) mem.set(a, v); add(r === 3 ? { addr: a, region: 's5', rw: 0, data: opts.includes('hidew5') ? v ^ 0xff : v, nodrive: true } : { addr: a, region: r === 2 ? 's4' : 'ram', rw: 0, data: rd4 && opts.includes('hidew') ? v ^ 0xff : v }); };	// (hidew5: the same for the writes at $A000)	// (hidew: a control, the RD4 pass's writes don't reach the cart's pins: W0, the line must differ)
		const region = (r) => {
			let pass = 0, open = 0;
			for (let i = 3; i >= 0; i--) {
				const a = ((base[r] | hi[i]) << 8) | lo[i], old = rdc(r, a);
				if (old === a >> 8) open++;
				for (let x = 3; x >= 0; x--) { wrc(r, a, pat[x]); if (rdc(r, a) === pat[x]) pass++; }
				wrc(r, a, old);
			}
			return [pass, open];
		};
		const res = [0, 0, 0];
		for (let r = 2; r >= 0; r--) res[r] = region(r);
		// bank 3 again with RD4 high
		pin(RD4, false, 'RD4 high in the menu before the probe asks for it');
		add({ addr: 0xd51e, region: 'cctl', rw: 0, data: 1 });
		for (let i = 0; i < 3; i++) add(idle(i));
		pin(RD4, true, 'RD4 not high for the probe\'s second pass over bank 3');
		rd4 = true;
		const high = region(2);
		rd4 = false;
		add({ addr: 0xd51e, region: 'cctl', rw: 0, data: 0 });
		for (let i = 0; i < 3; i++) add(idle(i));
		pin(RD4, false, 'RD4 still high after the probe\'s second pass');
		// the writes once more at $A000-$BFFF (the menu's ROM, RD5 high): the
		// cart must not drive one of them (nodrive), and logs them: "+16/20"
		region(3);
		for (let r = 0; r < 3; r++) { add({ addr: 0xd510 + r, region: 'cctl', rw: 0, data: res[r][0] }); add({ addr: 0xd514 + r, region: 'cctl', rw: 0, data: res[r][1] }); }
		add({ addr: 0xd513, region: 'cctl', rw: 0, data: M[4] });
		add({ addr: 0xd517, region: 'cctl', rw: 0, data: high[0] });
		command(0x32, fsOpt ? 60000 : 4000);	// (... a 400/800's here)
		rd(0x01, E[5], `RAM_REPORT: verdict for ${probeOpt}`);
		text(E[6]);
	}
	};
	probeRun();
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
	// rescan: the bus timing scan's command again, as after RESET in the menu
	// (here without the menu's echo loop: the cart scans, hears nothing and
	// keeps its sample point). Bank 3 must then come on as after the first
	// (until the merge with the scan drift's fix K refused: "bus rescanned")
	const rescan = opts.includes('rescan') && mode !== 'xl';
	if (rescan) {
		command(0x30, 400);
		for (let i = 0; i < 24 * 16384; i++) add(idle(i));
		rd(0xd0, 0xa5, 'the second scan is done ($D5D0 = $A5)');
	}
	// b3launch=on|off|start (with fs=flashfs.img): how bank 3 is switched
	// before the launch. on: key K's command ($D500 = 1: the self-test, then
	// on). off: BANK3 with $D500 = 0 (only asks: the switch stays off, with
	// no start-up step in this script). start: the menu's start-up step
	// (BANK3_AUTO, from the merge with bank 3 on by itself): its first
	// REMEMBER ($D500 = 0) answers bit 4 on a 32K machine (the verdict
	// "free"), and the menu then sends BANK3 with $D500 = 3: K's self-test
	// and on, unless it can't be or K switched it off. Each BANK3 answers
	// the menu's mark ($D501: 0 none, $7F "K=48K" normal, $FF inverse) and
	// on "free" the RAM line's tail at $D502+33. Then the
	// directory, RETURN on GAMMA.XEX and ACTIVATE, as the menu does (with
	// b3rem: RESUME, Remember's start). With bank 3 on and a 32K machine the
	// cart must then be the RAM at $8000-$BFFF, RD4 and RD5 high, with the
	// loader's feed in $D5xx: reads, writes latched (read back), at whatever
	// sample point the run has (after scan: the scan's). In every other case
	// (off; a 48K machine, where it can't be on) it must never drive a cycle
	// there: the reads are the RAM card's or nobody's (bus:, checked at all
	// three points).
	const launchOpt = (opts.find((x) => x.startsWith('b3launch=')) || '').slice(9);
	if (launchOpt && mode !== 'xl') {
		// selffail: the menu's self-test of the cart's RAM reports 9 of its
		// 16 compares: the switch must stay off, the RAM line's tail " t9/16"
		const selffail = opts.includes('selffail'), selfgone = opts.includes('selfgone');
		// late=N: the sample point the scan chose is N, set just before the
		// switch. Over BANK3_DELAY_MAX (57), later than bank 3's loops keep up
		// with, it must stay off with the tail " sN>57", and nothing is driven
		const late = optNum('late', 0), refused = late > 57;
		// b3rem=on|off|old|k (with reset=por): Remember's record has the XEX
		// to start (pending): the menu's REMEMBER answers on, pending and the
		// start-up step, the step follows, then RESUME. on: the default in
		// the record, bank 3 on after the self-test; off: K's off in the
		// record, the mark normal and no self-test; old: a record from before with
		// bank 3 "on" in its bit 3: as on. Nothing is written to flash. k: as
		// on, and then K switches it off: the record is written once, with
		// K's off (and RESET in the menu, as koff)
		const b3rem = (opts.find((x) => x.startsWith('b3rem=')) || '').slice(6);
		// koff (with b3launch=start): after the start-up step K switches bank
		// 3 off (the mark normal); then RESET in the menu: ROOT_DIR, the RAM
		// probe again, REMEMBER, the start-up step: K's off must last (the
		// mark normal, no self-test), and nothing is served at the launch
		const koff = opts.includes('koff') || b3rem === 'k';
		const startStep = launchOpt === 'start' || !!b3rem;
		const free = M[5] === 1, offer = startStep && free;	// (the step only where bank 3 can come on)
		const passes = !selffail && !selfgone;
		// BANK3's answer: the mark (none where it isn't "free") and the RAM
		// line's tail, the rest of the 40 blank. oldmark: a control, merge-all's
		// answer (1 on, 0 off) expected: it must fail
		const oldMark = opts.includes('oldmark');
		const answer = (isOn, tl, what) => {
			rd(0x01, !free ? 0 : isOn ? (oldMark ? 1 : 0xff) : (oldMark ? 0 : 0x7f), `BANK3: ${what}`);
			for (let i = 0; i < 40; i++) rd(2 + i, i >= 33 && i - 33 < tl.length ? tl.charCodeAt(i - 33) : 0, `BANK3: the RAM line's tail[${i - 33}]`);
		};
		const lateTail = free && refused ? ` s${late}>57` : '';
		// b3want=on: a control: the script takes K's off (in the record, or K's
		// before RESET in the menu) as not there, expecting the self-test: it must fail
		const b3want = (opts.find((x) => x.startsWith('b3want=')) || '').slice(7);
		const userOff0 = b3rem === 'off' && b3want !== 'on';
		const onAfterStep = free && !refused && passes && (startStep ? !userOff0 : launchOpt === 'on');
		const on = onAfterStep && !koff;
		if (late) add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
			const per = readRam32(symbolAt('measured_s_period'));
			mcu.sramView.setUint32(symbolAt('ras_sample_delay') - 0x20000000, late, true);
			mcu.sramView.setUint32(symbolAt('ras_late_delay') - 0x20000000, Math.max(late, Math.min(late + 30, per - 45)), true);
			return null;
		} });
		// K's self-test (and the start-up's): the cart is the RAM at
		// $8000-$9FFF now (RD4 high): the probe's sixteen compares over its
		// four addresses, as the 6502 runs them, each read answered by the cart
		// with what was written (cleared at first), no write driven; then the
		// command again
		const selfTest = (isOn) => {
		rd(0x01, 2, 'BANK3: the self-test is asked for');
		const pin4 = (want, what) => add({ addr: 0x0600, region: 'ram', rw: 1, action: () => (!!mcu.gpio[RD4].outputValue === want ? null : what) });
		const fetch = () => {
			for (let i = 0; i < 2; i++) add({ addr: 0xa000 | (rnd() & 0x1fff), region: 's5', rw: 1, cartread: true });
			for (let i = 0; i < 2; i++) add({ addr: 0x0090 + i, region: 'ram', rw: 1 });
		};
		pin4(true, 'RD4 not high for the self-test');
		const lo = [0x00, 0xa5, 0x5a, 0xff], hi = [0x00, 0x0a, 0x13, 0x1b], pat = [0x55, 0xaa, 0x0f, 0xf0];
		for (let i = 3; i >= 0; i--) {
			const a = ((0x80 | hi[i]) << 8) | lo[i];
			let v = 0;
			const r = () => { add({ addr: a, region: 's4', rw: 1, expect: v, what: `self-test read $${a.toString(16)}` }); };
			const w = (d) => { fetch(); r(); add({ addr: a, region: 's4', rw: 0, data: d, nodrive: true }); v = d; };
			fetch(); r();
			for (let x = 3; x >= 0; x--) { w(pat[x]); fetch(); r(); }
			w(0);
		}
		// selfgone: the menu never sends the second command (it crashed, or
		// RESET came): after BANK3_SELFTEST_CYCLES (65536) bus cycles the
		// cart must stop being the RAM, RD4 low, nothing driven at $8000;
		// the command when it comes late finds the test not done
		if (selfgone) {
			for (let i = 0; i < 66000; i++) add(idle(i));
			pin4(false, 'RD4 still high long after the self-test');
			for (let i = 0; i < 64; i++) { add(idle(i)); const a = 0x8000 | (rnd() & 0x1fff); add({ addr: a, region: 's4', rw: 1, bus: a >> 8 }); }
		}
		add({ addr: 0xd510, region: 'cctl', rw: 0, data: selffail ? 9 : 16 });
		add({ addr: 0xd500, region: 'cctl', rw: 0, data: 2 });
		command(0x33, 4000);
		pin4(false, 'RD4 still high after the self-test');
		answer(isOn, selffail ? ' t9/16' : selfgone ? ' t0/16' : ' t16/16', 'the switch after the self-test');
		};
		// the menu's start-up step: REMEMBER (asked: $D500 = 0) answers Remember
		// (1), pending (4), the printer (8, on unless a record says off) and
		// the step (16, on a 32K machine); then BANK3 with $D500 = 3: the
		// self-test where bank 3 can come on and K hasn't switched it off,
		// else the mark normal, and a late sample point in the tail
		const startUp = (pending, userOff, isOn) => {
			add({ addr: 0xd500, region: 'cctl', rw: 0, data: 0 });
			command(0x0a, 40000);
			rd(0x01, (b3rem ? 1 : 0) | (pending ? 4 : 0) | 8 | (offer ? 16 : 0), 'REMEMBER: ' + (b3rem ? 'on, ' : '') + (pending ? 'pending, ' : '') + 'the printer' + (offer ? ', the start-up\'s bank 3 step' : ''));
			if (!offer) return;
			add({ addr: 0xd500, region: 'cctl', rw: 0, data: 3 });
			command(0x33, 4000);
			if (free && !refused && !userOff) selfTest(isOn);
			else answer(false, lateTail, 'at the start-up: not on');
		};
		if (startStep) startUp(!!b3rem, userOff0, onAfterStep);
		else {
			add({ addr: 0xd500, region: 'cctl', rw: 0, data: launchOpt === 'on' ? 1 : 0 });
			command(0x33, 4000);
			if (free && launchOpt === 'on' && !refused) selfTest(onAfterStep);
			else answer(false, lateTail, 'the switch');
		}
		if (koff) {
			// K: bank 3 off (with Remember on: written to the record), then
			// RESET in the menu: the probe again and the start-up step, which
			// must keep it off
			if (onAfterStep) {
				add({ addr: 0xd500, region: 'cctl', rw: 0, data: 1 });
				command(0x33, 4000);
				answer(false, '', 'K switches it off');
			}
			for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
			command(0x04);	// RESET in the menu: its RESET routine's ROOT_DIR
			for (let i = 0; i < 32; i++) cartRead(rnd() & 0x1fff);
			probeRun();
			for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
			startUp(false, (onAfterStep || userOff0) && b3want !== 'on', false);
		}
		if (b3rem && !koff) {
			command(0x0b, 40000);
			rd(0x01, 2, 'RESUME: the remembered XEX');
		} else {
			command(0x01, 20000);
			rd(0x01, 0, 'READ_CUR_DIR status');
			add({ addr: 0xd500, region: 'cctl', rw: 0, data: 2 });
			command(0x00, 20000);
			rd(0x01, 2, 'OPEN_ITEM 2: an XEX');
		}
		[0x2c, 0x01, 0x00, 0x00].forEach((v, i) => rd(2 + i, v, `the XEX's size[${i}] in the answer`));	// (v0.3.14)
		add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0xff });	// ACTIVATE_CART
		for (let i = 0; i < 64; i++) add(idle(i));
		const rdPins = (want) => add({ addr: 0x0600, region: 'ram', rw: 1, action: () => ([RD4, RD5].every((g) => !!mcu.gpio[g].outputValue === want) ? null : `RD4/RD5 must be ${want ? 'high (the cart is bank 3)' : 'low (no cartridge, no bank 3)'}`) });
		rdPins(on);
		[...'XEX\nXEX\n'].forEach((c, i) => rd(i, c.charCodeAt(0), `the XEX's byte ${i} (page 0, from flash)`));
		const b3 = new Uint8Array(16384);	// cleared when the launch was prepared
		for (let i = 0; i < 400; i++) {
			const off = rnd() % 4 ? rnd() & 0x3fff : [0x0000, 0x1fff, 0x2000, 0x3fff][rnd() & 3], region = off < 0x2000 ? 's4' : 's5', a = 0x8000 | off, d = rnd() & 0xff;
			// (rom: the right slot's ROM answers the reads at $8000-$9FFF whatever the
			// cart does; if the cart serves them too, the run fails: the control)
			if (!on || (M[7] && off < 0x2000)) add(rnd() & 1 ? { addr: a, region, rw: 1, bus: M[2] || M[7] ? d : a >> 8 } : { addr: a, region, rw: 0, data: d, nodrive: true });
			else if (rnd() % 3) add({ addr: a, region, rw: 1, expect: b3[off], what: `RAM read $${a.toString(16)}` });
			else { add({ addr: a, region, rw: 0, data: d, nodrive: true }); b3[off] = d; add({ addr: 0x0600, region: 'ram', rw: 1 }); add({ addr: a, region, rw: 1, expect: d, what: `RAM read back $${a.toString(16)}` }); }
			if (i % 5 === 0) add(idle(i));
		}
		rdPins(on);
		// the record: nothing written at the start-up, whatever it decided
		// (bank 3 kept as the record had it); with K's off (k) one write, with it
		if (b3rem && b3rem !== 'k') add({ addr: 0x0600, region: 'ram', rw: 1, action: () => (rWrites.length ? `Remember's record written (sector ${rWrites[0][0]}): it must keep bank 3 as it was` : null) });
		if (b3rem === 'k') add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
			const n = onAfterStep ? 1 : 0, got = rWrites.map((w) => rParse(w[1]));
			return got.length === n && got.every((r) => r && r.on && r.bank3Off && r.kind === K_XEX) ? null : `Remember's record: ${got.length} write(s) ${JSON.stringify(got.map((r) => r && r.bank3Off))}, want ${n} with bank 3 switched off`;
		} });
	}
}
// diagcmd=NN (with diag=): the menu's first command after the reboot is $NN
// (re-sent): it must not run, and $D501 says how to take the error: 0 for
// RAM_PROBE ($31: with 1 the menu would run the probe, its writes at $A000
// too, against the menu loop, which drives every S5 cycle) and BANK3 ($33:
// no mark; the menu shows the text in its error box), 1 for the others; the
// text at $D502 either way
const diagCmd = opts.find((x) => x.startsWith('diagcmd='));
if (diagCmd && diagOpt) {
	const c = parseInt(diagCmd.slice(8), 16);
	const answer = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	command(c, 4000);
	answer(0x01, c === 0x31 || c === 0x33 ? 0 : 1, `the re-sent $${c.toString(16)}'s answer after the watchdog reboot`);
	[...(diagOpt === 'fault' ? 'Pico fault PC 10001234' : 'Pico stalled in cmd')].forEach((ch, i) => answer(2 + i, ch.charCodeAt(0), `the reboot's text[${i}]`));
}
// cart16 (with fs=flashfs-16.img: ALPHA.CAR, 8K, then BIG16K.ROM, 16K without a header): OPEN_ITEM on each. The 8K
// one opens; the 16K one gives the type list (pickList), whose first line opens: Standard 16K's group (26), the guess. With
// rightslot on a 400/800 (a cartridge in the 800's right slot, RD4 high at the cart's start) the list has only the
// types that leave $8000-$9FFF to that cartridge, OSS 034M first
if (opts.includes('cart16')) {
	const big16 = (p) => (p === 0x1ffc ? 0 : 0xff);	// BIG16K.ROM
	const answer = (a, expect, what) => add({ addr: 0xd500 | a, region: 'cctl', rw: 1, expect, what });
	for (const [n, what] of [[0, 'ALPHA.CAR (8K)'], [1, 'BIG16K.ROM (16K)']]) {
		// (the directory again each time: a loaded image overwrites it)
		command(0x01, 20000);
		answer(0x01, 0, 'READ_CUR_DIR status');
		add({ addr: 0xd500, region: 'cctl', rw: 0, data: n });
		command(0x00, 20000);
		if (n) { const l = pickCands(16384, big16); pickList(l, what); add({ addr: 0xd500, region: 'cctl', rw: 0, data: pickLine(l, l[0].type) }); command(0x00, 20000); }	// (no start block: after "Atari 2600")
		answer(0x01, 1, `OPEN_ITEM ${what}: opened`);
	}
	// launch16 (where the first row shows $8000-$9FFF: not with a right slot cartridge): ACTIVATE, and the 16K
	// cartridge maps: RD4 and RD5 driven high. On an XL/XE whatever RD4 read at the cart's start
	if (opts.includes('launch16') && pickCands(16384, big16)[0].lo) {
		add({ addr: 0xd5df, region: 'cctl', rw: 0, data: 0xff });	// ACTIVATE_CART
		for (let i = 0; i < 64; i++) add(idle(i));
		add({ addr: 0x0600, region: 'ram', rw: 1, action: () => ([RD4, RD5].every((g) => mcu.gpio[g].outputEnable && mcu.gpio[g].outputValue) ? null : `the 16K cartridge: RD4 ${mcu.gpio[RD4].outputEnable ? (mcu.gpio[RD4].outputValue ? 'high' : 'low') : 'not driven'}, RD5 ${mcu.gpio[RD5].outputEnable ? (mcu.gpio[RD5].outputValue ? 'high' : 'low') : 'not driven'}: want both driven high`) });
		// (the cartridge runs on the engine's two cores, and this run has no second core: its bytes are bigcart=rom16
		// famfs's to read. Here: core 0 is in the engine's start or its read loop for two rows)
		add({ addr: 0x0600, region: 'ram', rw: 1, action: () => {
			const pc = mcu.core.PC;
			return inFn('bc8_enter', pc) || inFn('bc_read', pc) ? null : `the 16K cartridge: core 0 isn't in the engine's start or its read loop (PC 0x${pc.toString(16)})`;
		} });
	}
}
// badcmd: ACTIVATE_CART ($FF) with no cart chosen and no NO_CART before it,
// as a misread command byte would be: the cart must stay and say so. badcmd=atr (fs=flashfs.img): after OPEN_ITEM
// of a disk image (SHORT.ATR, entry 4) with no MOUNT_ATR_400, cartType ATR (before v0.0.8 a 400/800 went into
// emulate_cartridge: RD5 off, or with bank 3 emulate_bank3 from whatever run set was loaded)
if (opts.includes('badcmd') || opts.includes('badcmd=atr')) {
	if (opts.includes('badcmd=atr')) {
		command(0x01);
		add({ addr: 0xd500, region: 'cctl', rw: 0, data: 4 });
		command(0x00, 4000);
		add({ addr: 0xd501, region: 'cctl', rw: 1, expect: 3, what: 'OPEN_ITEM 4 says a disk image' });
	}
	command(0xff, 4000);
	add({ addr: 0xd501, region: 'cctl', rw: 1, expect: 1, what: 'bad command: error flag' });
	[...'Ignored cmd FF'].forEach((ch, i) => add({ addr: 0xd502 + i, region: 'cctl', rw: 1, expect: ch.charCodeAt(0), what: `bad command: message[${i}]` }));
	for (let i = 0; i < 16; i++) cartRead(rnd() & 0x1fff);
}
}

// replay= without bigcart=: the menu ROM's trace from power-on, from the Pico's first instant (kStart 0)
if (replayOpt && !bigOpt && !LOCKSTEP) {
	if (resetOpt !== 'por') throw new Error('replay= of the menu ROM: a trace from power-on, so reset=por');
	cpuRun = makeReplay({ model: menuModel, menu: true });
}
// lockstep: no script at all; the simulator's cycles from the Pico's first instant, with or without a big cart
if (LOCKSTEP) {
	if (replayOpt || engine) throw new Error('lockstep: not with replay= or engine=');
	script = [];
	cpuRun = makeLockstep({ big: big ? big.lock : null });
	if (big) big.cpu = cpuRun;
}
// ---- bus state as a function of time ----
let kStart = (replayOpt && !bigOpt) || LOCKSTEP ? 0 : Infinity;		// script starts when the cart serves the menu (see the top)
const cpuOn = () => cpuRun !== null && sledState !== 1 && kStart !== Infinity;
const cycleAt = (k) => (k >= kStart && k - kStart < script.length ? script[k - kStart] : cpuOn() && k >= kStart + script.length ? cpuRun.at(k - kStart - script.length) : idle(k));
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
// settle=ns: the address (and the selects) keep the last cycle's values until
// this long before they are valid, and are garbage only for that long (a
// 6502's address lines change together); without it, garbage from T_AH on
const SETTLE = optNum('settle', 0), G_START = SETTLE ? Math.max(T_AH, T_ADS - SETTLE) : T_AH;
// anticads=ns (bcrun=): ANTIC's own cycles have their address (and the selects) this long after PHI2's fall, where
// the 6502's have theirs after tads: until then the bus keeps the last cycle's (nothing drives it), then settle
const T_ADS0 = T_ADS, G_START0 = G_START, ANTIC_ADS = optNum('anticads', T_ADS), ANTIC_G = SETTLE ? Math.max(T_AH, ANTIC_ADS - SETTLE) : T_AH;
const S5CLEAN = opts.includes('s5clean');
const LOCK_XL = LOCKSTEP && mode === 'xl';
let biK = -1, biStart = null, biScript = null, biCur = null, biPrev = null;	// (the cycle's two entries: looked up once a cycle)
function busInputs(t) {
	if (t < CLOCK_START) return ((0x0600 & ADDR_MASK) | selects(idle(0)) | (1 << PIN_S)) >>> 0;
	if (t < CLOCK_START + WOBBLE) {
		const ph = (t - CLOCK_START) % (T * 1.6);
		return ((0x0600 & ADDR_MASK) | selects(idle(0)) | ((mode === 'xl' ? ph >= T * 0.8 : !(ph >= RAS_GATE && ph < RAS_GATE + RAS_LOW)) ? 1 << PIN_S : 0)) >>> 0;
	}
	const k = Math.floor(t / T), ph = t - k * T;
	if (k !== biK || kStart !== biStart || script !== biScript) { biK = k; biStart = kStart; biScript = script; biCur = cycleAt(k); biPrev = cycleAt(k - 1); }
	// lockstep: this cycle's record comes once the last cycle's answer is sent, at its last check point (5 ns in)
	if (biCur.pending && ph >= CHECK_LATE) runChecks(t);
	const cur = biCur, prev = biPrev;
	let v;
	const T_ADS = cur.dma ? ANTIC_ADS : T_ADS0, G_START = cur.dma ? ANTIC_G : G_START0;
	if (ph < G_START) v = (prev.addr & ADDR_MASK) | selects(prev);
	else if (cur.hold && ph < T_ADS) v = (cur.addr & ADDR_MASK) | selects(cur);	// (the same address again: no line moves)
	else if (ph < T_ADS) {
		v = garbage(k, ph) & (ADDR_MASK | SELECT_MASK);
		// s5clean: the selects follow the address (the XL/XE's MMU): none
		// active while it changes, or the same one all through if this cycle
		// and the last have the same
		if (S5CLEAN) v = (v & ADDR_MASK) | (prev.region === cur.region && prev.rw === cur.rw ? selects(cur) : (selects(idle(0)) & ~(1 << RW)) | (v & (1 << RW)));
	}
	else if (cur.pre && ph < cur.pre.until) v = (cur.pre.addr & ADDR_MASK) | selects({ ...cur.pre, rw: cur.pre.rw ?? 1 });
	else v = (cur.addr & ADDR_MASK) | selects(cur);
	// cctl=ns: CCTL settles this much later than the address (on the 800 it
	// comes through the personality board's 74LS138 after the 74LS42's S6);
	// until then it reads inactive (high)
	if (ph >= T_ADS && ph < T_ADS + CCTL_LATE) v |= 1 << CCTL;
	let data;
	if (prev.rw === 0 && ph < T_HW) data = prev.data;
	else if (cur.rw === 0 && ph >= HALF + T_MDS) data = cur.data;
	// a read something else answers (a RAM card), or an undriven bus that
	// keeps a byte: what the cart's pins show, if the script says (bus:)
	else if (prev.bus !== undefined && ph < T_HW) data = prev.bus;
	else if (cur.bus !== undefined && ph >= HALF + T_MDS) data = cur.bus;
	else data = garbage(k + 7, ph) & 0xff;
	v |= data << DATA_SHIFT;
	const pinS = mode === 'xl' ? ph >= HALF : !(ph >= RAS_GATE && ph < RAS_GATE + RAS_LOW);
	if (pinS) v |= 1 << PIN_S;
	// lockstep on an XL/XE: its MMU, S4 and S5 only while the Pico holds RD4 and RD5 high (the records' are by address)
	if (LOCK_XL) {
		if (!(mcu.gpio[RD4].outputEnable && mcu.gpio[RD4].outputValue)) v |= 1 << S4;
		if (!(mcu.gpio[RD5].outputEnable && mcu.gpio[RD5].outputValue)) v |= 1 << S5;
	}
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

// bcrun= on an XL/XE: RD4's and RD5's state (bit 0, bit 1), the selects its MMU holds high for it (S4 and S5 go low
// only while their RD is high), their edges' place in the cycle, the edges in a cycle that is an access to the
// 8K they switch, and the accesses whose RD said another than the program's cartridge
const xlRd = { now: 3, mask: 0, c1: 3, edges: 0, min: Infinity, max: -Infinity, hit: 0, hits: [], wrong: 0 };
// (an edge of RD4 (bit 1) or RD5 (2) as core 1 writes its pad's override, at core 1's time: its place in the bus cycle, and
// whether that cycle is an access to the 8K it switches)
const rdEdge = (bit, high, t) => {
	const r = high ? xlRd.c1 | bit : xlRd.c1 & ~bit;
	if (r === xlRd.c1) return;
	const k = Math.floor(t / T), ph = t - k * T, c0 = cycleAt(k), hit = bit & (c0.region === 's4' ? 1 : c0.region === 's5' ? 2 : 0);
	xlRd.edges++; if (ph < xlRd.min) xlRd.min = ph; if (ph > xlRd.max) xlRd.max = ph;
	if (hit) { xlRd.hit++; if (xlRd.hits.length < 4) xlRd.hits.push(`cycle ${k - kStart} ${c0.dma ? 'ANTIC' : '6502'} ${c0.rw ? 'read' : 'write'} $${c0.addr.toString(16)} at ${ph.toFixed(0)} ns`); }
	xlRd.c1 = r;
};
const badCycles = new Set();	// cycles whose read was wrong or not there in time
const results = { readsOk: 0, readsBad: 0, contention: 0, pollAnswered: false, pollBad: 0, pollCycles: 0, actionsBad: 0 };
const failures = [];
const LEAD = opts.includes('lead');
const fail = (msg) => { if (failures.length < 12) failures.push(msg); };
const pollDone = new Set();	// poll groups answered with $11

const END_SLACK = 50;
let nextCheck = { k: 0, stage: 0 };
const checkTimes = (k) => [k * T + HALF + 40, k * T + T - CHECK_EARLY, k * T + T + CHECK_LATE];
let readyAt = null, rd5At = null, rd5Pc = 0, rd5Sled = false, rd5Up = false, rd5Drops = 0;
const READY_BY = optNum('readyby', Infinity) * 1e6, RD5_BY = optNum('rd5by', Infinity) * 1e6;
const readyOnly = opts.includes('readyonly');
// the menu loop sets cart_d5xx[0] = $11 as it starts (emulate_boot_rom)
let menuFlag = null;
if (mapPath) { try { menuFlag = symbolAt('cart_d5xx') - 0x20000000; } catch { menuFlag = null; } }
const maxNanos = cpuRun ? 1e15 : optNum('maxms', 400) * 1e6;	// 400ms of simulated time is plenty (bcrun=: to the program's end)
// rtest: the firmware's flash_remember_write(sector, record), done here
let rHook = null, rStrikeHook = null;
if ((rOpt || opts.find((x) => x.startsWith('b3rem=')) || (bigOpt && opts.includes('resume'))) && mapPath) {
	rHook = symbolAt('flash_remember_write') & ~1;
	rStrikeHook = symbolAt('flash_remember_strike') & ~1;
}
let rd4Driven = false;
let sledState = 0, mainScript = null, sledEnd = null;	// 0 not yet, 1 the sled's script runs, 2 done

// the checks whose time has come, in time order (with two cores: before each of core 1's steps as well)
const runChecks = (tt) => {
	while (kStart !== Infinity && tt >= checkTimes(nextCheck.k)[nextCheck.stage]) {
		const k = nextCheck.k, c = cycleAt(k), stage = nextCheck.stage, d = driven();
		if (k - kStart >= script.length && !cpuOn()) break;
		// bcrun=: what the 6502 or ANTIC gets in this read: the byte on D0-D7 70 ns before the cycle's end
		if (c.cpu && stage === 1) c.got = d.oe === 0xff ? d.val : -1;
		// ... and on an XL/XE the MMU's word on whose the cycle is: the cartridge's while RD4 (RD5) is high, else the RAM's
		if (c.cpu && stage === 1 && mode === 'xl' && !c.rp && (c.region === 's4' || c.region === 's5')) {
			c.mmuCart = !!mcu.gpio[c.region === 's4' ? RD4 : RD5].outputValue;
			if (c.mmuCart !== c.cartOn) { xlRd.wrong++; fail(`cycle ${k - kStart} ${c.dma ? 'ANTIC' : '6502'} ${c.rw ? 'read' : 'write'} $${c.addr.toString(16)}: the cart is ${c.cartOn ? 'on' : 'off'} there and ${c.region === 's4' ? 'RD4' : 'RD5'} is ${c.mmuCart ? 'high' : 'low'}`); }
		}
		if (c.launchProbe !== undefined && stage === 1 && big && big.model && big.firstServed === undefined && d.oe === 0xff && d.val === big.bffc) big.firstServed = c.launchProbe;
		if (c.cpu && stage === 2 && c.expect !== undefined) cpuRun.lead(c, cycleAt(k - 1), c.lastBad === undefined ? HALF : (k + 1) * T - c.lastBad);
		// scan: what the 6502 got in this read is what it writes back
		if (c.capture && stage === 1) c.capture.data = d.oe === 0xff ? d.val : garbage(k, 3) & 0xff;
		if (c.rp) cpuRun.check(c, k, stage, d);	// (replay=)
		else if (c.expect !== undefined && stage > 0) {
			if (d.oe === 0xff && d.val === c.expect) results.readsOk++;
			else if (c.dma && c.n < WARM) { if (stage === 1) results.warmBad = (results.warmBad | 0) + 1; }	// (warm=N: ANTIC's wrong or late bytes in the first N frames are counted, no more)
			else { results.readsBad++; badCycles.add(k); fail(`cycle ${k - kStart} ${c.what}: ${stage === 1 ? 'before' : 'after'} PHI2 fall data ${d.oe === 0xff ? '$' + d.val.toString(16) : 'not driven (oe ' + d.oe.toString(2) + ')'}, want $${c.expect.toString(16)}`); }
		} else if (c.poll !== undefined && stage === 1) {
			// while the cart is busy the 6502 reads an undriven bus and polls
			// again; any value but $11 is fine then (re-entering the menu loop
			// mid-cycle can leave the previous byte on the pins briefly)
			const g = c.group ?? 0;
			if (!pollDone.has(g)) {
				results.pollCycles++;
				if (d.oe === 0xff && d.val === c.poll) { pollDone.add(g); results.pollAnswered = true; }
			} else if (!(d.oe === 0xff && d.val === c.poll)) { results.pollBad++; fail(`cycle ${k - kStart} poll $d500 after ready: oe ${d.oe.toString(2)} val $${d.val.toString(16)}`); }
		// (stage 0 is before the 400/800 loops drive a read: a cycle a RAM card
		// answers, bus:, is checked at all three points)
		// (staleOk: a 400/800, and the address left the cart in the middle of the cycle, after the scan's sample
		// point, which no 6502 does: core 1 has D0-D7's direction from that sample until pin S falls, so they stay
		// outputs to the cycle's end and are let go after the fall. Not checked in that cycle: the cycle after it is)
		} else if (c.expect === undefined && c.poll === undefined && !c.cartread && (stage === 0 || c.quiet || c.bus !== undefined || c.nodrive) && !c.staleOk && d.oe !== 0) {
			results.contention++;
			fail(`cycle ${k - kStart} ${c.rw ? 'read' : 'write'} $${c.addr.toString(16)} (${c.region}): cart drives the bus (oe ${d.oe.toString(2)})`);
		}
		nextCheck = stage < 2 ? { k, stage: stage + 1 } : { k: k + 1, stage: 0 };
	}
};

// (in a function: V8 compiles a loop at the module's top level far worse)
const mainLoop = () => {
while (sim.clock.nanos < maxNanos) {
	// bcrun=: both loops run and the cartridge's program is on the bus, for hours of it: a loop of its own, with
	// only what that needs (the bus, core 1's steps, the checks, the leads, each loop in its own code with
	// interrupts off)
	if (cpuRun !== null && big && big.guard.on && big.c1.on && cpuOn() && Math.floor(sim.clock.nanos / T) > kStart + script.length + 2) {
		const g = big.guard, c1 = big.c1, core = mcu.core, clock = sim.clock, pins = mcu.gpio;
		for (;;) {
			const t = clock.nanos;
			while (c1.t < t) { runChecks(c1.t); big.step1(); }
			const k = Math.floor(t / T);
			if (mode === 'xl') {	// (the MMU's selects: S4/S5 low only while RD4/RD5 is high; the edges' times: rdEdge, at core 1's writes)
				const r = (pins[RD4].outputValue ? 1 : 0) | (pins[RD5].outputValue ? 2 : 0);
				if (r !== xlRd.now) { xlRd.now = r; xlRd.mask = (r & 1 ? 0 : 1 << S4) | (r & 2 ? 0 : 1 << S5); }
			}
			applyInputs((busInputs(t) | xlRd.mask) >>> 0);
			const c = biCur;
			if (c.expect !== undefined && t >= k * T + HALF) {
				let ok = true;
				for (let b = 0; b < 8 && ok; b++) { const q = pins[DATA_SHIFT + b]; ok = !!q.outputEnable && !!q.outputValue === ((c.expect >> b & 1) === 1); }
				if (!ok) c.lastBad = t;
				c.leadK = k;
			}
			runChecks(t);
			if (cpuRun.done || results.readsBad >= 20) break;
			const pc = core.PC;
			if (!(pc >= g.lo && pc < g.hi) && !g.bad++) fail(`the engine left its code: PC 0x${pc.toString(16)}`);
			if (!core.PM && !g.bad++) fail(`interrupts on in the engine (PC 0x${pc.toString(16)})`);
			const n = core.executeInstruction() + bigExtra;
			bigExtra = 0; bigCyc += n;
			clock.tick(n * 1e9 / mcu.clkSys);
		}
		break;
	}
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
	if (flashHooks) {
		const pc = mcu.core.PC & ~1, r = mcu.core.registers;
		if (pc === flashHooks.erase) {
			mcu.flash.fill(0xff, r[0], r[0] + r[1]);
			flashHooks.erased += r[1];
			mcu.core.PC = mcu.core.LR & ~1;
		} else if (pc === flashHooks.fwrite) {
			// (the log's text, as the firmware writes it: f_write(file, text, length, written))
			const from = r[1] - 0x20000000;
			if (from >= 0 && from + r[2] <= mcu.sram.length) {
				const text = Buffer.from(mcu.sram.buffer, mcu.sram.byteOffset + from, r[2]).toString('latin1');
				if (text.startsWith('A8PicoCart Fu 9000 big cart log')) bigLogText = text;
				if (text.includes('MHz | ')) timingLines.push(text.trim());
			}
		} else if (pc === flashHooks.program) {
			const from = r[1] - 0x20000000;
			if (from < 0 || from + r[2] > mcu.sram.length) fail(`flash programmed from 0x${r[1].toString(16)}: not RAM`);
			else for (let i = 0; i < r[2]; i++) mcu.flash[r[0] + i] &= mcu.sram[from + i];
			flashHooks.programmed += r[2];
			mcu.core.PC = mcu.core.LR & ~1;
		}
	}
	const t = sim.clock.nanos;
	if (big && big.c1 && (big.c1.on || big.c1.real)) while (big.c1.t < t) { runChecks(big.c1.t); big.step1(); }
	applyInputs(busInputs(t));
	const rd5High = mcu.gpio[RD5].outputEnable && mcu.gpio[RD5].outputValue;
	if (rd5At === null && rd5High) rd5At = t, rd5Pc = mcu.core.PC, rd5Sled = hasSled && inFn('emulate_reset_sled_ras', rd5Pc);	// (core 0's: who raised it)
	if (rd5Up && !rd5High && readyAt === null) {
		rd5Drops++;
		fail(`RD5 ${mcu.gpio[RD5].outputEnable ? 'driven low' : 'not driven'} at ${(t / 1e6).toFixed(3)}ms, after rising at ${(rd5At / 1e6).toFixed(3)}ms and before the menu was served`);
	}
	rd5Up = rd5High;
	// rightslot: on a 400/800 the cart must leave RD4 to the right slot's
	// cartridge (it holds it at +5V) once it knows the machine is one: from
	// the reset sled or the menu on. Before that (its bus measurement) it
	// drives RD4 as upstream does, as it must on an XL/XE, which has no right
	// slot and maps 16K cartridges with RD4: there it must be driven
	if (rightSlot && mode !== 'xl' && (readyAt !== null || sledState >= 1) && mcu.gpio[RD4].outputEnable && !rd4Driven) {
		rd4Driven = true;
		results.contention++;
		fail(`RD4 driven at ${(t / 1e6).toFixed(3)}ms with a right slot cartridge holding it high`);
	}
	// the reset sled first: from RD5's rise to the write to $D5DF
	if (hasSled && sledState === 0 && rd5High) {
		sledState = 1;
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
	// (replay= of the menu ROM: the menu served while the trace plays from power-on)
	if (cpuRun && cpuRun.menu && readyAt === null && rd5High && mcu.sram[menuFlag] === 0x11) readyAt = t;
	if (sledState !== 1 && kStart === Infinity && rd5High && (menuFlag === null || mcu.sram[menuFlag] === 0x11)) {
		readyAt = t;
		if (readyOnly) break;
		kStart = Math.floor(t / T) + 20;
		nextCheck = { k: kStart, stage: 0 };
		if (engine) {
			// the engine's set (memmap_custom.ld) from its load address into its slot, as the command that picks its
			// state does, which this test skips (an older build: its .ram_deferred, as atari_cart_main copied it)
			const es = ramFn(engine.name)?.set;
			if (es) mcu.sram.set(mcu.flash.subarray(es.lma - 0x10000000, es.lma - 0x10000000 + es.size), es.vma - 0x20000000);
			const base = symbolAt('cart_ram') - 0x20000000;
			for (let i = 0, n = arenaSize(); i < n; i++) mcu.sram[base + i] = PAT(i);	// (not past it: boot_rom, emulate_atr400's ROM)
			// the feed's pages (bigcart.h, "the feed": base + (list[n >> 1] << 9) + ((n & 1) << 8)): here cart_ram's
			// pages in order (FEED_PAGES of them), a copy in cart_ram, their list (k = k) in boot_rom, which the feed doesn't read (atr_buf, its place before v0.0.9, is in cart_ram now)
			if (engine.name === 'feed_XEX_loader' || engine.name === 'emulate_bank3') {
				const list = symbolAt('boot_rom') - 0x20000000;
				for (let k = 0; k < 256; k++) mcu.sramView.setUint16(list + 2 * k, k, true);
				mcu.sramView.setUint32(symbolAt('xex_list') - 0x20000000, symbolAt('boot_rom'), true);
				mcu.sramView.setUint32(symbolAt('xex_base') - 0x20000000, symbolAt('cart_ram'), true);
				if (F0) { for (let k = 64; k < 256; k++) mcu.sramView.setUint16(list + 2 * k, 0x1a18, true); mcu.sram[symbolAt('diag_in_menu') - 0x20000000] = 0; }
			}
			if (engine.name.startsWith('emulate_atr400')) {
				const win = symbolAt('atr_win') - 0x20000000, buf = symbolAt('atr_buf') - 0x20000000;
				for (let a = 0; a < 256; a++) mcu.sram[win + a] = a === 0xf9 ? 0 : WIN(a);
				for (let i = 0; i < 1024; i++) mcu.sram[buf + i] = BUF(i);
				mcu.sramView.setUint32(symbolAt('atr_go_seq') - 0x20000000, 0, true);
				// (the bank 3 script shows the 400/800's BASIC image too, where
				// load_basic_rom leaves it; emulate_atr400's has none, as before.
				// nobasic: a control, no image, so AW_SHOW = 2 shows the boot ROM
				// and the script's BASIC reads must fail)
				if (engine.name === 'emulate_atr400_b3' && !opts.includes('nobasic')) mcu.sramView.setUint32(symbolAt('atr_basic_rom') - 0x20000000, symbolAt('cart_ram') + 21860, true);
			}
			if (engine.name === 'emulate_reader') {
				const page = symbolAt('boot_rom') - 0x20000000 + RD_PAGE, win = symbolAt('cart_d5xx') - 0x20000000;
				for (let i = 0; i < RD_PAGE_SIZE; i++) mcu.sram[page + i] = PG(i);
				for (let a = 0; a < 256; a++) mcu.sram[win + a] = D5(a);
				mcu.sramView.setUint32(symbolAt('rd_frames') - 0x20000000, 0, true);
				mcu.sramView.setUint32(symbolAt('rd_moves') - 0x20000000, 0, true);
				mcu.sram[symbolAt('rd_closed') - 0x20000000] = 0;
				// the loop returns after a $D5DF write: to a parking loop
				// ("b ." in the end of cart_ram), as there is no caller here
				const park = symbolAt('cart_ram') + arenaSize() - 4;
				mcu.sramView.setUint16(park - 0x20000000, 0xe7fe, true);
				mcu.core.registers[14] = park | 1;
			}
			const ras = readRam32(symbolAt('ras_mode')) & 0xff;
			const forced = opts.find((x) => x.startsWith('fn='));	// control runs: force a variant
			const fn = forced ? forced.split('=')[1] : engine.name === 'emulate_standard_8k' || engine.name === 'emulate_bank3' || engine.name === 'emulate_atr400_b3' || !ras ? engine.name : engine.name + '_ras';
			engine.fn = fn;
			mcu.core.registers[0] = optNum('fnarg', engine.arg);	// (fnarg=: a control, the loop given another argument)
			// delay=N: the sample point (core cycles after pin S falls) a real
			// machine's bus timing scan chose, as set_ras_delay sets it, in place
			// of the one the firmware's measurement gives here: the user's 800
			// is td=148 delay=53 (docs/400-800-PORT.md, findings 8 and 10)
			if (opts.find((x) => x.startsWith('delay='))) {
				const dl = optNum('delay', 0), per = readRam32(symbolAt('measured_s_period'));
				mcu.sramView.setUint32(symbolAt('ras_sample_delay') - 0x20000000, dl, true);
				mcu.sramView.setUint32(symbolAt('ras_late_delay') - 0x20000000, Math.max(dl, Math.min(dl + 30, per - 45)), true);
			}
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
	// lead: for each read, the last time in PHI2's high half that the pins
	// didn't show its byte (reported at the end)
	if ((LEAD || cpuRun) && kStart !== Infinity) {
		const k = Math.floor(t / T), c = cycleAt(k);
		if (c && c.expect !== undefined && t >= k * T + (c.b3 ? 0 : HALF) && t < k * T + T) {
			const d = driven();
			if (!(d.oe === 0xff && d.val === c.expect)) c.lastBad = t;
			c.leadK = k;
		}
	}
	// checks, in time order
	runChecks(t);
	if (cpuRun && (cpuRun.done || results.readsBad >= 20)) break;
	if (kStart !== Infinity && !cpuRun && Math.floor(t / T) > kStart + script.length + END_SLACK) break;
	if (mcu.core.waiting) sim.clock.tick(Math.max(1, Math.min(sim.clock.nanosToNextAlarm, 10)));
	else {
		if (big && big.normal && big.ssi.baudr !== big.normal.baudr && big.ssi.baudr && (mcu.core.PC >>> 24) === 0x10) { big.flashCode++; if (big.flashCode === 1) fail(`flash code runs (PC 0x${mcu.core.PC.toString(16)}) with the flash clock divider ${big.ssi.baudr}`); }
		if (big && big.guard && big.guard.hi) {
			const g = big.guard, pc = mcu.core.PC;
			if (!g.on && big.active && pc >= g.lo && pc < g.hi) { g.on = true; if (!setIn(g.set) && !g.bad++) fail(`${g.fn} entered with another set in its slot (${g.set.name}'s place)`); }
			else if (g.on && !(pc >= g.lo && pc < g.hi)) { if (!g.bad++) fail(`the engine left its code: PC 0x${pc.toString(16)}`); }
			if (g.on && !mcu.core.PM && !g.bad++) fail(`interrupts on in the engine (PC 0x${pc.toString(16)})`);
		}
		const n = (F0 ? f0step() : mcu.core.executeInstruction()) + bigExtra;
		bigExtra = 0; bigCyc += n;
		sim.clock.tick(n * 1e9 / mcu.clkSys);
	}
}
};
mainLoop();

if (sledState === 1) script = mainScript;	// (the sled's script never ended)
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
	if (rd5At !== null && !rd5Sled && !sledForced) { sledOk = false; fail(`RD5 high at ${(rd5At / 1e6).toFixed(3)}ms after the RUN pin with core 0 at 0x${rd5Pc.toString(16)}, not in the sled's loop (its set in its slot): before the cart could serve`); }
}
const timingOk = sledOk && readyAt !== null && readyAt <= READY_BY && rd5At !== null && rd5At <= RD5_BY && rd5Drops === 0;
if (readyAt !== null && readyAt > READY_BY) fail(`menu served at ${(readyAt / 1e6).toFixed(2)}ms, want by ${READY_BY / 1e6}ms`);
if (rd5At !== null && rd5At > RD5_BY) fail(`RD5 high at ${(rd5At / 1e6).toFixed(2)}ms, want by ${RD5_BY / 1e6}ms`);
const cpuErr = cpuRun ? cpuRun.errors() : null;
const cpuOk = !cpuRun || (cpuRun.done && !cpuRun.err && (cpuRun.cut || cpuRun.passes >= optNum('bcrun', 0)) && cpuErr.every((e) => e === 0) && !cpuRun.floats && !(big && big.c1 && big.c1.c0waits));	// (a wait: core 1's flash read ran into core 0's: v0.3.31)
if (opts.includes('tapelog')) {
	const text = Buffer.from(mcu.flash.subarray(1024 * 1024)).toString('latin1'), line = /v\S+ tape: [^\r\n]*\r\n/.exec(text);
	console.log(`  /TAPE.TXT: ${line ? line[0].trim() : 'nothing'}`);
	if (!line || !text.includes('TAPE    TXT') || !line[0].endsWith(' tape: 9 requests, 7 of 134 records (part 1: 4), the last: status $8A, DDEVIC $60 DCOMND $52 DBUF $03FD DBYT 131\r\n')) results.actionsBad++, fail('/TAPE.TXT\'s line');
}
const ok = cpuRun && cpuRun.replay ? timingOk && cpuRun.passed() && results.readsBad === 0 && results.contention === 0 && results.actionsBad === 0 && (cpuRun.menu || results.pollAnswered)
	: cpuRun ? timingOk && cpuOk && results.readsBad === 0 && results.contention === 0 && results.actionsBad === 0 && results.pollAnswered
	: timingOk && (readyOnly || (results.readsBad === 0 && results.contention === 0 && results.actionsBad === 0 && actionsRun === actions && (engine || results.pollAnswered) && results.pollBad === 0 && results.readsOk === 2 * reads));
const g = (n) => (symbols[n] !== undefined ? readRam32(symbols[n]) : '?');
const ms = (t) => (t === null ? 'never' : (t / 1e6).toFixed(2) + 'ms');
console.log(`${uf2Path.split(/[\\/]/).pop()}${engine ? `  ${engine.fn}(${engine.arg})` : ''}  pin S = ${mode === 'xl' ? 'PHI2 (XL/XE)' : `RASTIME (400/800, low ${RAS_LOW}ns)`}  period ${T.toFixed(1)}ns  tADS ${T_ADS}ns${CLOCK_START ? `  clock from ${CLOCK_START / 1e6}ms` : ''}  ${resetOpt === 'por' ? 'power-on' : 'RUN pin'} reset`);
console.log(`  RD5 high at ${ms(rd5At)}${rd5Drops ? `, dropped ${rd5Drops}x` : ''}; menu served at ${ms(readyAt)} simulated;  firmware: ras_mode=${g('ras_mode') === '?' ? '?' : g('ras_mode') & 0xff} measured low/period=${g('measured_s_low')}/${g('measured_s_period')} cycles, sample delay ${g('ras_sample_delay')}`);
if (hasSled) console.log(`  reset sled: ${sledScript.filter((c) => c.expect !== undefined).length} reads checked, ${sledState === 2 ? `menu served ${readyAt === null ? 'never' : ((readyAt - sledEnd) / T).toFixed(1) + ' bus cycles'} after the write to $D5DF` : 'not left'}`);
if (!readyOnly) {
console.log(`  ${cpuRun && cpuRun.replay ? 'the script\'s ' : ''}cart/CCTL reads correct: ${results.readsOk / 2}/${reads}  (wrong ${results.readsBad})`);
console.log(`  bus driven during other cycles: ${results.contention}`);
if (actions) console.log(`  firmware state checks: ${actionsRun - results.actionsBad}/${actions} passed`);
if (F0) console.log(`  fault0: ${F0.at < 0 ? 'no fault' : `core 0's HardFault in cycle ${Math.floor(F0.at / T) - kStart} (its load past SRAM at 0x${F0.pc.toString(16)}): D0-D7 ${F0.off < 0 ? 'NEVER let go' : `inputs ${(F0.off - F0.at).toFixed(0)} ns after it`}`}; core 0 at 0x${mcu.core.PC.toString(16)} at the end`);
if (sioFifoReads) console.log(`  after ACTIVATE: ${sioFifoReads} reads of the SIO FIFO (multicore_launch_core1; no core 1 runs here)`);
if (big) console.log(`  big cart (CAR ${big.type}, ${big.want}): ${big.fast} flash reads at divider ${BIG_DIV}, ${big.slowDuring} at another divider after ACTIVATE; SSI now divider ${big.ssi.baudr}, RX delay ${big.ssi.dly}`);
for (const l of timingLines) console.log(`  /TIMING.TXT: "${l}"`);
if (big && big.b3 && !LOCKSTEP) console.log(`  bank 3's RAM in the views: ${big.b3writes} writes and ${big.b3reads} reads of it`);
if (big && opts.includes('launchprobe')) { console.log(`  launch: $BFFC answered right from cycle ${big.firstServed} after ACTIVATE (${big.firstServed === undefined ? '-' : (big.firstServed * T / 1000).toFixed(0)} us)`); if (!(big.firstServed <= optNum('launchby', 1e9))) { fail('the cartridge is served later after ACTIVATE than launchby='); } }
if (big && big.switches) console.log(`  the script: ${big.switches()}`);
if (cpuRun && cpuRun.replay) cpuRun.report();
else if (cpuRun) {
	console.log(`  the cartridge's program: ${cpuRun.passes} passes${cpuRun.err ? ` (${cpuRun.err})` : ''}; its counts: ERRORS ${cpuErr[0]}, WRONG BANK ${cpuErr[1]}, BAD SUM ${cpuErr[2]}; ${cpuRun.cycles} bus cycles, ${cpuRun.cartReads} reads of the cartridge by the 6502 and ${cpuRun.anticReads} by ANTIC, ${cpuRun.switches} bank writes; ${cpuRun.floats} reads found nothing on D0-D7`);
	console.log(`    RD4/RD5: ${xlRd.edges} changes, ${xlRd.edges ? `${xlRd.min.toFixed(0)}-${xlRd.max.toFixed(0)} ns after PHI2's fall` : 'none'}; ${xlRd.hit} in a cycle that is an access to the 8K they switch${xlRd.hit ? ` (${xlRd.hits.join('; ')})` : ''}${mode === 'xl' ? `; ${xlRd.wrong} accesses with RD not as the cartridge is` : ''}`);
	for (const [k, [least, n, under]] of Object.entries(cpuRun.leads).sort()) console.log(`    ${k}: ${n} reads, the byte on the bus ${least.toFixed(0)} ns before the cycle's end at the least${under ? `, ${under} under 70 ns` : ''}`);
}
if (flashHooks) console.log(`  flash written here for the firmware: ${flashHooks.erased} bytes erased, ${flashHooks.programmed} programmed`);
if (bigLogText) console.log('  ---- the log file ----\n' + bigLogText.replace(/\r/g, '') + '\n  ----');
if (big && big.guard && big.guard.hi) {
	const g = big.guard, c = big.c1;
	console.log(`  the engine at clk_sys ${mcu.clkSys / 1e6} MHz, VSEL ${(big.vreg >> 4) & 15}: the read loop (core 0) ${g.on ? `ran alone: ${g.reads} reads and ${g.writes} writes, ${g.bad} outside GPIO, RAM and the flash window` : 'never ran'}`);
	console.log(`    the bank side (core 1) ${c.on ? `ran alone: ${c.reads} reads and ${c.writes} writes, ${c.bad} outside GPIO, SysTick, RAM and the pads' control; the shared pointer written ${c.ptr.length} times; ${c.flash} flash reads (${c.waits} waited for core 0's); core 0 waited for core 1's ${c.c0waits} times` : 'never started'}`);
	if (c.falls) console.log(`    core 1 took pin S's fall ${c.falls} times, ${c.fallMax.toFixed(0)} cycles after it at the latest (${c.fallLate} over ${mode !== 'xl' ? 26 : 40}${c.fallLate ? ': ' + c.fallAt.slice(0, 8).join(' ') : ''}); set its time without it ${c.rerefs} times, ${c.rerefMax.toFixed(0)} cycles after it at the latest (${c.rerefLate} over ${mode !== 'xl' ? 48 : 40})`);
	if (c.rel) console.log(`    D0-D7 let go ${c.rel} times, ${c.relMax.toFixed(0)} ns after PHI2's fall at the latest (${c.rel100} later than 100 ns, ${c.rel150} later than 150 ns); flash reads: core 0's started up to ${c.x0max.toFixed(0)} ns after PHI2's fall${c.flash ? `, core 1's ${c.x1min.toFixed(0)}-${c.x1max.toFixed(0)} ns after it, ending up to ${c.x1end.toFixed(0)} ns after it` : ''}`);
	if (results.warmBad) console.log(`    warm=: ${results.warmBad} of ANTIC's reads wrong or late in the first frames`);
	if (g.fromBuf + g.fromFlash + g.fromCache) console.log(`    the buffer: the read loop took ${g.fromBuf} bytes from it and ${g.fromFlash} from flash${g.fromCache ? `, ${g.fromCache} more from the XIP cache` : ''}`);
}
if (rOpt) console.log(`  Remember test "${rOpt.slice(6)}": ${rWrites.length} flash write(s)${rWrites.length ? ' to sectors ' + rWrites.map((w) => w[0]).join(' ') : ''}${rStrikes.length ? `, records struck out in sectors ${rStrikes.join(' ')}` : ''}`);
if (rOpt && failures.length && menuFlag !== null) console.log(`  $D501 = ${mcu.sram[menuFlag + 1]}, $D502: "${[...mcu.sram.subarray(menuFlag + 2, menuFlag + 34)].map((c) => (c >= 32 && c < 127 ? String.fromCharCode(c) : '.')).join('')}"`);
if (!engine && !(cpuRun && cpuRun.menu)) console.log(`  $D5DF command -> $D500 = $11 handshake: ${results.pollAnswered ? `answered after ${results.pollCycles} polls` : 'NO ANSWER'}${results.pollBad ? `, ${results.pollBad} bad polls` : ''}`);
}
if (symbols.boot_rom !== undefined && !engine) {
	const b = symbols.boot_rom - 0x20000000, toAscii = (c) => String.fromCharCode(c < 0x40 ? c + 0x20 : c < 0x60 ? c - 0x40 : c);
	console.log(`  menu diagnostic line: "${[...mcu.sram.subarray(b + BANNER_GAP[0], b + BANNER_GAP[1])].map(toAscii).join('')}"`);
}
if ((opts.includes('scan') || LOCKSTEP) && mapPath) {
	const d5 = symbolAt('cart_d5xx') - 0x20000000, ok = symbolAt('scan_ok') - 0x20000000;
	if (!LOCKSTEP) console.log(`  scan map: "${String.fromCharCode(...mcu.sram.subarray(d5 + 0x60, d5 + 0x60 + 40))}"`);	// (lockstep: its report has the map as it was when the scan ended)
	console.log(`  good echoes per delay: ${Array.from({ length: 32 }, (_, i) => mcu.sramView.getUint32(ok + 4 * i, true)).join(' ')}`);
	if (/\sscan_bad\s*$/m.test(readFileSync(mapPath, 'utf8'))) {	// the wrong ones (from v0.2.10: a step's quality is right/seen)
		const bad = symbolAt('scan_bad') - 0x20000000;
		console.log(`  wrong echoes per delay: ${Array.from({ length: 32 }, (_, i) => mcu.sramView.getUint16(bad + 2 * i, true)).join(' ')}`);
	}
	if (mode === 'ras' && /\sscan_moved\s*$/m.test(readFileSync(mapPath, 'utf8'))) {	// (v0.3.30: the reads whose address still moved after the step's look, as /TIMING.TXT's settle line has them)
		const mv = symbolAt('scan_moved') - 0x20000000, first = mcu.sramView.getUint32(symbolAt('scan_first') - 0x20000000, true);
		console.log(`  settle ns ${Array.from({ length: 14 }, (_, i) => `${(first + 2 * i - 42 + 19) * 4}:${mcu.sramView.getUint16(mv + 2 * i + 2, true)}`).join(' ')}`);
	}
	scanChoices.forEach(([d, map], i) => console.log(`  ${i ? `scan after RESET ${i}` : 'first scan'}: chose ${d}, "${map}"`));
}
for (const f of failures) console.log('    ' + f);
// lead: per kind of read and the cycle before it, the least time its byte was
// on the bus before PHI2 fell (the check wants setup=, 70ns), earliest first.
// rp2040js isn't cycle-exact: compare loops and builds, not absolute ns
if (LEAD) {
	const kind = (c) => !c ? 'none' : (c.region === 'cctl' ? (c.rw ? 'cctlR' : 'cctlW') + ((c.addr & 0xff) >= 0xe8 ? '$' + (c.addr & 0xff).toString(16) : '') : c.region + (c.rw ? 'R' : 'W'));
	const m = {};
	for (let i = 0; i < script.length; i++) {
		const c = script[i];
		if (c.expect === undefined || c.leadK === undefined) continue;
		const lead = c.lastBad === undefined ? HALF : (c.leadK * T + T) - c.lastBad;	// (b3rows' RAM: from the cycle's start, not its middle)
		const key = kind(script[i - 1]) + ' -> ' + kind(c) + (c.b3 ? ' (RAM)' : '');
		if (!m[key]) m[key] = [lead, 0];
		m[key][0] = Math.min(m[key][0], lead);
		m[key][1]++;
	}
	for (const [k, [lead, n]] of Object.entries(m).sort((a, b) => a[1][0] - b[1][0])) console.log(`  lead ${lead.toFixed(0).padStart(4)}ns  n=${String(n).padStart(4)}  ${k}`);
}
console.log(`  ${(sim.clock.nanos / 1e6).toFixed(1)} ms of the Pico's time simulated in ${((performance.now() - WALL0) / 1000).toFixed(1)} s`);
console.log(`  => ${ok ? 'PASS' : 'FAIL'}`);
const wantPass = expectation !== 'expect-fail';
process.exit(ok === wantPass ? 0 : 1);
