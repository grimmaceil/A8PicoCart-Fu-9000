// A core of run_ay.sh on a simulated RP2040 at 250 MHz, its flash at 62.5: a cache of 16K, 112 cycles a miss, emptied before every field (tests/cores/arm.mjs's
// rules). A line a tune: the open's and the song's start in ms, a field's mean and longest, its misses, the deepest stack; over 8.6 ms on NTSC, 10.8 on PAL: FAIL.
//   node ay_arm.mjs PROG FIELDS LINES TUNE[:SONG]		PROG.bin (RAM), .fla (flash from 2 MB on), .sym (nm); WHERE=1: where the time goes (WHERE=open: the open's, over the fields); OUT=FILE the outputs, 32 bits each
import { readFileSync, writeFileSync } from 'fs';
const { RP2040 } = await import(`${process.env.REPO}/tests/sim/vendor/rp2040js/dist/esm/index.js`);
const [, , prog, fields, lines, arg] = process.argv, [, file, song] = arg.match(/^(.*?)(?::(\d+))?$/), MS = 250e3, MISS = 112;
const WHERE = process.env.WHERE, mcu = new RP2040(), c = mcu.core0, rom = readFileSync(file), name = file.split('/').pop(), die = (m) => { console.log(`FAIL ${name}: ${m}`); process.exit(1); };
mcu.logger = { debug() {}, info() {}, warn: (n, m) => die(`${n}: ${m}`), error: (n, m) => die(`${n}: ${m}`) };
mcu.sram.set(readFileSync(`${prog}.bin`), 0), mcu.flash.fill(0xA5), mcu.flash.set(readFileSync(`${prog}.fla`), 0x200000);
for (let k = 0; k * 512 < rom.length; k++) mcu.flash.set(rom.subarray(k * 512, k * 512 + 512), 0x400000 + ((k * 2657 + 11) & 4095) * 512);
[rom.length, +fields, +lines, +(song ?? 0)].forEach((v, i) => mcu.flashView.setUint32(i * 4, v, true));
const tag = new Int32Array(2048), words = new Uint8Array(2048), turn = new Uint8Array(1024);
const missed = (a) => {
	const line = (a & 0xffffff) >>> 3, set = line & 1023, bit = 1 << ((a >>> 2) & 1);
	let i = set * 2 + (tag[set * 2 + 1] === line ? 1 : 0);
	if (tag[i] !== line) i = set * 2 + turn[set], turn[set] ^= 1, tag[i] = line, words[i] = 0;
	const miss = !(words[i] & bit);
	words[i] |= bit;
	return miss;
};
let misses = 0, code = 0, on = false, t0 = 0, m0 = 0, open = 0, begun = 0, low = 1e9, sp = 0, deep = 1e9;
const ms = [], miss = [], out = [];
// the two memories by themselves, which is most of the time saved; what else there is (the divider, the ROM) goes the simulator's way
const ram = mcu.sramView, xip = mcu.flashView, S = mcu.sram.length;
for (const [f, get, un] of [['readUint8', 'getUint8', 0], ['readUint16', 'getUint16', 1], ['readUint32', 'getUint32', 3]]) {
	const g = mcu[f].bind(mcu), r = ram[get].bind(ram), x = xip[get].bind(xip);
	mcu[f] = (a) => {
		const o = a - 0x20000000;
		if (a & un) die(`field ${ms.length}: ${f} at 0x${(a >>> 0).toString(16)}, unaligned`);
		if (o >= 0 && o < S) return r(o, true);
		if (a >>> 24 !== 0x10) return g(a);
		if (missed(a)) misses++;
		return x(a & 0xffffff, true);
	};
}
for (const [f, put, un] of [['writeUint8', 'setUint8', 0], ['writeUint16', 'setUint16', 1], ['writeUint32', 'setUint32', 3]]) {
	const g = mcu[f].bind(mcu), w = ram[put].bind(ram);
	mcu[f] = (a, v) => {
		const o = a - 0x20000000;
		if (a & un) die(`field ${ms.length}: ${f} at 0x${(a >>> 0).toString(16)}, unaligned`);
		if (o >= 0 && o < S) w(o, v, true); else g(a, v);
	};
}
const now = () => c.cycles + misses * MISS;
const sym = readFileSync(`${prog}.sym`, 'utf8').split('\n').filter((l) => /^[12]\w+ [tw] /i.test(l)).map((l) => [parseInt(l, 16), l.slice(11)]);
const own = new Map(), spent = new Float64Array(sym.length);
if (WHERE) sym.forEach(([a], i) => { for (let b = a & ~1; b < (sym[i + 1]?.[0] ?? a + 2000) && b < a + 30000; b += 2) own.set(b, i); });
c.onBreak = (n) => { code = n || 256; };
c.PC = 0x20000000;
const text = () => { let a = c.registers[0], s = '', b; while ((b = mcu.readUint8(a++))) s += String.fromCharCode(b); return s; };
for (;;) {
	const pc = c.PC, t = WHERE ? now() : 0;
	c.executeInstruction();
	if (WHERE && (WHERE === 'open' ? !open : on)) spent[own.get(pc) ?? 0] += now() - t;
	if (on) { if (c.registers[13] < low) low = c.registers[13]; }
	else if (c.registers[13] < deep && c.registers[13] >>> 24 === 0x20) deep = c.registers[13];
	if (!code) { if (!on && !ms.length && now() > 6000 * MS) die('over 6 s to open'); continue; }
	if (code === 1) { if (!ms.length) begun = now(), sp = c.registers[13]; tag.fill(-1), words.fill(0), on = true, t0 = now(), m0 = misses; }
	else if (code === 2) { on = false, ms.push((now() - t0) / MS), miss.push(misses - m0); if (process.env.OUT) for (let i = 0; i < +lines; i++) out.push(mcu.readUint32(c.registers[0] + i * 4) | 0); }
	else if (code === 3) break;
	else if (code === 5) { console.log(`${name}: refused: ${text()}`); process.exit(0); }
	else if (code === 6) open = now();
	else die(`field ${ms.length}: a trap (${code}) at 0x${pc.toString(16)}`);
	code = 0;
}
if (process.env.OUT) writeFileSync(process.env.OUT, Int32Array.from(out));
const mean = (a) => a.reduce((x, y) => x + y, 0) / a.length, most = Math.max(...ms), limit = +lines > 262 ? 10.8 : 8.6;
console.log(`${most > limit ? 'FAIL ' : ''}${arg.split('/').pop().slice(0, 40).padEnd(40)} ${+lines > 262 ? 'PAL ' : 'NTSC'} open ${(open / MS).toFixed(1).padStart(6)} ms, song ${((begun - open) / MS).toFixed(1).padStart(5)}; a field ${mean(ms).toFixed(2)}, longest ${most.toFixed(2)} (${ms.indexOf(most)} of ${ms.length}); misses ${mean(miss).toFixed(0)}, ${Math.max(...miss)}; stack ${sp - low}, opening ${sp - deep}`
	+ (WHERE ? `\n   ${[...spent].map((v, i) => [v / ms.length / MS, sym[i][1]]).filter((x) => x[0] >= 0.01).sort((a, b) => b[0] - a[0]).slice(0, 16).map((x) => `${x[1]} ${x[0].toFixed(2)}`).join(', ')}` : ''));
process.exit(most > limit ? 1 : 0);
