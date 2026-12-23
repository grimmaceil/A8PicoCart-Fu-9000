// The speed gate of the Game Boy's and the 2600's cores (the design's section 8): a core built for the Cortex-M0+ with arm.c, run
// in rp2040js at 250 MHz, all code in RAM, the ROM in flash at 62.5 MHz through the XIP cache.
//   node arm.mjs PROGRAM ROM FRAMES MACH SCRIPT [OUTDIR]     PROGRAM.bin, PROGRAM.sym (nm -nC): run.sh arm makes them
//   node arm.mjs self                                        the cache and the gate on made-up reads and times
// It knows nothing of the core: arm.c's BKPTs say when a frame starts and ends. Prints the frames' time, the misses, the gate's
// verdict, the hashes as host.c's, and where the time went by function. Exits 0; 1 the gate or a rule failed; 3 the file is refused
import { readFileSync, writeFileSync } from 'fs';
import { RP2040 } from '../sim/vendor/rp2040js/dist/esm/index.js';

const MS = 250e3, FIELD = 16.683;		// clk_sys cycles a ms; an NTSC field, ms
const MISS = 112;						// a miss's cycles at 62.5 MHz over a hit's (which are RAM's), measured on the cart
const SLOTS = 8192, slot = (k) => (k * 2657 + 11) & (SLOTS - 1), ROM = 0x400000, CFG = 0;	// host.c's SLOT, arm.c's places

// The RP2040's cache as measured on the board (tests/sim/bus_sim.mjs, xcFind): 16K, 1,024 sets of 2 ways, lines of 8 bytes, the
// ways replaced in turn; a miss fills only the word read, not its line. Returns a read's answer: true a miss
const cache = () => {
	const tag = new Int32Array(2048).fill(-1), words = new Uint8Array(2048), turn = new Uint8Array(1024);
	return (address) => {
		const line = (address & 0xffffff) >>> 3, set = line & 1023, bit = 1 << ((address >>> 2) & 1);
		let i = set * 2 + (tag[set * 2 + 1] === line ? 1 : 0);
		if (tag[i] !== line) { i = set * 2 + turn[set]; turn[set] ^= 1; tag[i] = line; words[i] = 0; }
		const miss = !(words[i] & bit);
		words[i] |= bit;
		return miss;
	};
};

// The gate: every frame's time (ms, its misses in it) x 1.10, for what the simulator doesn't have, through session.c's one field
// ahead: a frame starts when the one before is done and core 1 enters the field before that one (s - FIELD), and is due when that one's
// field ends (s, a field on). Done later, the field is shown again: late. Passes with none late and a mean of 15.0 ms or less
const gate = (ms) => {
	let done = 0, s = 0, late = 0, sum = 0;
	for (const x of ms) {
		done = Math.max(done, s - FIELD) + 1.1 * x;
		sum += 1.1 * x;
		for (s += FIELD; done > s; s += FIELD) late++;
	}
	return { mean: sum / ms.length, late, ok: late === 0 && sum / ms.length <= 15 };
};

if (process.argv[2] === 'self') {
	let bad = 0;
	const want = (name, is, should) => { if (`${is}` !== `${should}`) { bad++; console.log(`FAIL ${name}: ${is}, want ${should}`); } };
	const reads = (...a) => a.map(cache()).map(Number).join('');		// (each list on an empty cache)
	want('word 0 a miss, its next bytes hits, word 1 a miss, both then in', reads(0, 1, 2, 3, 4, 7, 0, 4), '10001000');
	want('two lines a set stay, a third evicts the older', reads(0, 0x2000, 0, 0x2000, 0x4000, 0x2000, 0), '1100101');
	want('... in turn, not the least used', reads(0, 0x2000, 0, 0x4000, 0), '11011');
	want('a line evicted comes back a word at a time', reads(0, 4, 0x2000, 0x4000, 0, 4, 4), '1111110');
	want('another set is no conflict', reads(0, 8, 0x2000, 0x2008, 0, 8), '111100');
	const run = (n, x, m = 0, y = 0) => { const g = gate([...Array(100).fill(10), ...Array(n).fill(x), ...Array(100).fill(10), ...Array(m).fill(y)]); return `${g.late} late ${g.ok}`; };
	want('all 10 ms', run(0, 0), '0 late true');
	want('one frame of 25 ms among 10s', run(1, 25), '0 late true');
	want('two of 25 on end', run(2, 25), '1 late false');
	want('one of 31, over two fields with its 10%', run(1, 31), '1 late false');
	want('a run of twenty of 17', run(20, 17).endsWith('false'), true);
	want('... its mean is under 15: only the late fields fail it', gate([...Array(100).fill(10), ...Array(20).fill(17)]).mean < 15, true);
	const m = (x) => { const g = gate(Array(200).fill(x)); return `${g.late} late ${g.ok}`; };
	want('all 13.6 ms, 14.96 with the 10%', m(13.6), '0 late true');
	want('all 13.7 ms, 15.07: on time, over the mean', m(13.7), '0 late false');
	console.log(bad ? `arm.mjs self: ${bad} FAILED` : 'arm.mjs self: the cache and the gate as they should be');
	process.exit(bad ? 1 : 0);
}

const [, , prog, romFile, frames, mach, script, out] = process.argv;
const mcu = new RP2040(), c = mcu.core0, rom = readFileSync(romFile), die = (m) => { console.log(`FAIL ${m}`); process.exit(1); };
mcu.logger = { debug() {}, info() {}, warn: (n, m) => die(`${n}: ${m}`), error: (n, m) => die(`${n}: ${m}`) };	// (an address out of the map)
mcu.sram.set(readFileSync(`${prog}.bin`), 0);
if (rom.length > SLOTS * 512) die('a ROM over 4 MB');
mcu.flash.fill(0xA5);
for (let k = 0; k * 512 < rom.length; k++) mcu.flash.set(rom.subarray(k * 512, k * 512 + 512), ROM + slot(k) * 512);
[rom.length, +frames, parseInt(mach, 16)].forEach((v, i) => mcu.flashView.setUint32(CFG + i * 4, v, true));
mcu.flash.set(Buffer.from(`${script}\0`, 'latin1'), CFG + 12);

const missed = cache();
let misses = 0;
for (const [f, unaligned] of Object.entries({ readUint8: 0, readUint16: 1, readUint32: 3, writeUint16: 1, writeUint32: 3 })) {
	const g = mcu[f].bind(mcu), read = f[0] === 'r';
	mcu[f] = (a, v) => {
		if (a & unaligned) die(`frame ${ms.length}: ${f} at 0x${(a >>> 0).toString(16)}, unaligned: a HardFault on the M0+`);
		if (read && a >>> 24 === 0x10 && missed(a)) misses++;		// (the cached window only: arm.c reads its settings past it)
		return g(a, v);
	};
}
const now = () => c.cycles + misses * MISS;
const sym = readFileSync(`${prog}.sym`, 'utf8').split('\n').filter((l) => /^\w+ [tw] /i.test(l)).map((l) => [parseInt(l, 16) - 0x20000000, l.slice(11).replace(/\(.*/, '')]);
const own = new Int16Array(0x21000);			// a halfword's function
sym.forEach(([a], i) => own.fill(i, a >> 1));
const spent = new Float64Array(sym.length), ms = [], miss = [], log = [];
let code = 0, on = false, t0 = 0, m0 = 0;
c.onBreak = (n) => { code = n || 256; };
c.PC = 0x20000000;
const hash = (i) => mcu.sramView.getUint32(c.registers[0] - 0x20000000 + i * 4, true).toString(16).padStart(8, '0');	// host.c's, 0-3
const text = () => { let a = c.registers[0] - 0x20000000, s = ''; while (mcu.sram[a]) s += String.fromCharCode(mcu.sram[a++]); return s; };
for (;;) {
	const pc = c.PC, t = now();
	c.executeInstruction();
	if (on) {
		spent[own[(pc - 0x20000000) >> 1]] += now() - t;
		if (c.cycles - t0 > 200 * MS) die(`frame ${ms.length}: over 200 ms, in ${sym[own[(pc - 0x20000000) >> 1]][1]}`);
	}
	if (!code) continue;
	if (code === 1) {
		if (ms.length) log.push(`${ms.length - 1} ${hash(0)} ${hash(1)} ${ms.at(-1).toFixed(3)} ${miss.at(-1)} ${hash(2)} ${hash(3)}`);
		on = true, t0 = now(), m0 = misses;
	} else if (code === 2) {
		on = false, ms.push((now() - t0) / MS), miss.push(misses - m0);
		if (ms.length === 1) spent.fill(0);		// (the first frame: the session's start, not under the rule, not counted: as /NESTIME.TXT)
	} else if (code === 3) break;
	else if (code === 5) { console.log(`refused: ${text()}`); process.exit(3); }
	else die(`frame ${ms.length - 1}: ${code === 4 ? text() : `a trap (${code}) at 0x${pc.toString(16)}`}`);
	code = 0;
}
const T = ms.slice(1), M = miss.slice(1), g = gate(T), mean = (a) => a.reduce((x, y) => x + y, 0) / a.length, most = (a) => a.reduce((x, y) => Math.max(x, y), 0);
console.log(`${ms.length} frames, pictures ${hash(0)}, sound ${hash(1)}`);
console.log(`${romFile.split('/').pop()}: ms a frame at 250 MHz: mean ${mean(T).toFixed(2)}, slowest ${most(T).toFixed(2)} (frame ${T.indexOf(most(T)) + 1}); misses a frame: mean ${mean(M).toFixed(0)}, most ${most(M)}`);
console.log(`  the gate, x 1.10: mean ${g.mean.toFixed(2)} (15.00 at most), slowest ${(1.1 * most(T)).toFixed(2)}, late fields ${g.late}: ${g.ok ? 'PASS' : 'FAIL'}`);
console.log(`  ms a frame by function: ${[...spent].map((v, i) => [v / T.length / MS, sym[i][1]]).filter((x) => x[0] >= 0.01).sort((a, b) => b[0] - a[0]).slice(0, 12).map((x) => `${x[1]} ${x[0].toFixed(2)}`).join(', ')}`);
if (out) writeFileSync(`${out}/arm.txt`, `${log.join('\n')}\n`);
process.exit(g.ok ? 0 : 1);
