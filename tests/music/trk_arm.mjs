// The trackers' core in the firmware itself on a simulated RP2040 at 250 MHz (run_trk.sh arm): FIRMWARE.elf's own .data, .ov_trk, SDK and boot ROM
// float; x_open, x_song and x_play called as music.c does, the tune in flash, its sectors scattered. The cache (16K, a miss 112 cycles at 62.5 MHz)
// is emptied before every call: the pictures use it up. A line a tune: ms a field on average, at 99% and the longest, its misses; the open's ms; the
// deepest stack; the notes and the outputs' sum, for a comparison with the PC's
//   node trk_arm.mjs FIRMWARE FIELDS TUNE		FIRMWARE.bin, .sym (objcopy -O binary, nm); LINES=262|312, ARENA=bytes less than there are, PROF=n the
//													functions that take the longest, SONG=k, OUT=its outputs' file. Exits 1 on a trap, an unaligned access, or a field too long
import { readFileSync, writeFileSync } from 'fs';
const [, , prog, fields, tune] = process.argv, REPO = process.env.REPO, LINES = +(process.env.LINES || 262), RATE = LINES > 262 ? 15557 : 15700, GATE = LINES > 262 ? 10.8 : 8.6;
const { RP2040 } = await import(`${REPO}/tests/sim/vendor/rp2040js/dist/esm/index.js`);
const MS = 250e3, MISS = 112, TUNE = 0x400000, RAM = 0x20000000, STACK = 0x20042000, slot = (k) => (k * 2657 + 11) & 4095, name = tune.split('/').pop(), MIX = 1376;		// (MIX: mu.mix's place, music.h)
const die = (m) => { console.log(`FAIL ${name}: ${m}`); process.exit(1); };
const trap = (n, m) => die(`${at}: ${n}: ${m}, in ${who(c.PC)}, called from ${who(c.registers[14] & ~1)}`);
const mcu = new RP2040(), c = mcu.core0, rom = /^vis/.test(tune) ? Buffer.alloc(4) : readFileSync(tune), S = {};
const text = readFileSync(`${prog}.sym`, 'utf8').split('\n').map((l) => l.split(' ')).filter((l) => l.length > 2);
for (const [a, , n] of text) S[n] = parseInt(a, 16);
mcu.logger = { debug() {}, info() {}, warn: (n, m) => trap(n, m), error: (n, m) => trap(n, m) };
mcu.loadBootrom(new Uint32Array([...readFileSync(`${REPO}/tests/sim/vendor/rp2040js/demo/bootrom.ts`, 'utf8').matchAll(/0x[0-9a-f]{8}/g)].map((m) => Number(m[0]))));
mcu.flash.set(readFileSync(`${prog}.bin`), 0);
const load = (to, from, n) => mcu.sram.set(mcu.flash.subarray(from - 0x10000000, from - 0x10000000 + n), to - RAM);
load(S.__data_start__, S.__etext, S.__data_end__ - S.__data_start__), load(S.__slot_ov_trk, S.__load_start_ov_trk, S.__load_stop_ov_trk - S.__load_start_ov_trk);
for (let k = 0; k * 512 < rom.length; k++) mcu.flash.set(rom.subarray(k * 512, k * 512 + 512), TUNE + slot(k) * 512), mcu.sramView.setUint16(S.mu_list - RAM + k * 2, slot(k), true);

// the cache as measured on the board (tests/sim/bus_sim.mjs, xcFind): 1,024 sets of 2 lines of 8 bytes, replaced in turn; a miss fills one word
const tag = new Int32Array(2048), words = new Uint8Array(2048), turn = new Uint8Array(1024);
const missed = (a) => {
	const line = (a & 0xffffff) >>> 3, set = line & 1023, bit = 1 << ((a >>> 2) & 1);
	let i = set * 2 + (tag[set * 2 + 1] === line ? 1 : 0);
	if (tag[i] !== line) i = set * 2 + turn[set], turn[set] ^= 1, tag[i] = line, words[i] = 0;
	const miss = !(words[i] & bit);
	words[i] |= bit;
	return miss;
};
let code = 0, codeMiss = 0, dataMiss = 0, at = 'the start';
for (const [f, unaligned] of Object.entries({ readUint8: 0, readUint16: 1, readUint32: 3, writeUint16: 1, writeUint32: 3 })) {
	const g = mcu[f].bind(mcu), read = f[0] === 'r';
	mcu[f] = (a, v) => {
		if (a & unaligned) die(`${at}: ${f} at 0x${(a >>> 0).toString(16)}, unaligned, from 0x${c.PC.toString(16)}`);
		if (read && a >>> 24 === 0x10 && missed(a)) { if (a >= 0x10000000 + TUNE) dataMiss++; else codeMiss++; }
		return g(a, v);
	};
}
const sym = text.filter((l) => /[tw]/i.test(l[1])).map((l) => [parseInt(l[0], 16) & ~1, l[2]]).sort((a, b) => a[0] - b[0]), spent = new Map();
const who = (pc) => { let l = 0, h = sym.length; while (h - l > 1) { const m = (l + h) >> 1; if (sym[m][0] <= pc) l = m; else h = m; } return pc < sym[0][0] ? 'the boot ROM' : sym[l][1]; };
const now = () => c.cycles + (codeMiss + dataMiss) * MISS, low = STACK - 8192, prof = +(process.env.PROF || 0);
let deepest = 0;
c.onBreak = () => { code = 1; };
mcu.sramView.setUint16(STACK - 4 - RAM, 0xbe01, true);			// what a call returns to
function call(what, most, f, ...args) {
	at = what, tag.fill(-1), args.forEach((v, i) => { c.registers[i] = v; });
	mcu.sram.fill(0xa5, low - RAM, STACK - 8 - RAM), c.registers[13] = STACK - 8, c.registers[14] = STACK - 3, c.PC = f & ~1, code = 0;
	const t0 = now(), c0 = codeMiss, d0 = dataMiss;
	while (!code) {
		const pc = c.PC, t = prof ? now() : 0;
		c.executeInstruction();
		if (prof) { const w = who(pc); spent.set(w, (spent.get(w) || 0) + now() - t); }
		if (now() - t0 > most * MS) die(`${what}: over ${most} ms, in ${who(c.PC)}`);
	}
	if (c.PC >>> 1 !== (STACK - 4) >>> 1 && c.PC >>> 1 !== (STACK - 2) >>> 1) die(`${what}: a trap at 0x${c.PC.toString(16)}, ${who(c.PC)}`);
	let d = low; while (mcu.sram[d - RAM] === 0xa5) d++;
	return { ms: (now() - t0) / MS, code: codeMiss - c0, tune: dataMiss - d0, stack: STACK - 8 - d };
}
const str = (a) => { let s = '', b; while ((b = a >= RAM ? mcu.sram[a - RAM] : mcu.flash[a - 0x10000000])) s += String.fromCharCode(b), a++; return s; };
for (const f of ['__aeabi_mem_init', '__aeabi_bits_init', '__aeabi_float_init', '__aeabi_double_init']) if (S[f]) call(f, 5, S[f]);

const mu = S.mu - RAM, V = mcu.sramView;
if (/^vis/.test(name)) {			// TUNE vis-ROWS-PICTURE (run_trk.sh vis): that picture over FIELDS fields of loud noise, ROWS lines; 18: the sliders, 19: the panel, 20: all nine filters
	const [, rows, k] = name.split('-').map(Number), cv = S.cv - RAM, B = mcu.sram, T = [], snd = cv + 984;		// (cv_t's and mu_t's places; 4708: mu.f)
	V.setUint32(cv + 956, 0x2003C000, true), B[cv + 966] = 0x84, V.setUint32(cv + 980, LINES, true), V.setUint16(mu + 8, RATE, true), V.setUint16(mu + 10, LINES, true), B[mu + 110] = 4, B[mu + 2633] = rows;
	B.set(Buffer.from('A long enough name for a tune.mod'), mu + 5277), B.set(Buffer.from('A title of the tune in it'), mu + 12);
	call('vis_open', 50, S.vis_open, 0);
	if (k === 20) B.set([6, 250, 6, 250, 6, 250, 6, 1, 3, 3], S.set - RAM), call('tone_set', 50, S.tone_set, S.mu + 4708);
	for (let i = 0; i < k && k < 18; i++) call('vis_next', 5, S.vis_next, 1);
	if (process.env.WAY) V.setUint32(mu + 2636 + 1376, +process.env.WAY, true);		// (vis_t's u.way: how far it has come)
	let r = 1;
	for (let i = 0; i < +fields; i++) {
		for (let j = 0; j < LINES; j++) r = Math.imul(r, 1103515245) + 12345 | 0, B[snd + j] = i & 32 ? 30 : (r >>> 16) % 61, V.setInt32(mu + MIX + 4 * j, r >> 12, true);
		for (let j = 125; j < 1373; j++) r = Math.imul(r, 1103515245) + 12345 | 0, B[mu + j] = r >>> 16;
		B.fill(60, mu + 2624, mu + 2632), B[mu + 116] = i % 24 ? 0x80 : 0x81;
		if (k === 12 && i % 25 === 24) call('vis_colour', 5, S.vis_colour, 1);		// (the dance floor: the next dance)
		T.push(call(`field ${i}`, 60, k < 18 ? S.vis_frame : k === 18 ? S.vis_eq : k === 19 ? S.mus_panel : S.mus_level));
	}
	const ms = T.map((t) => t.ms), w = ms.indexOf(Math.max(...ms));
	console.log(`${name}: ${(ms.reduce((a, b) => a + b, 0) / ms.length).toFixed(2)} ms a field, longest ${ms[w].toFixed(2)} (field ${w}: ${T[w].code} misses), stack ${Math.max(...T.map((t) => t.stack))}`);
	if (prof) console.log('  ' + [...spent].sort((a, b) => b[1] - a[1]).slice(0, prof).map(([n, t]) => `${n} ${(t / MS / T.length).toFixed(3)}`).join(', '));
	process.exit(0);
}
const x = /^(THX|HVL)/.test(rom.toString('latin1', 0, 3)) ? 'hvl' : 'trk';		// (mu_t's places: music.h)
V.setUint32(mu, 0x10000000 + TUNE, true), V.setUint32(mu + 4, rom.length, true), V.setUint16(mu + 8, RATE, true), V.setUint16(mu + 10, LINES, true);
const ram = S.__mu_trk_end, room = Math.min(S.__arena_end - ram, +(process.env.ARENA || 1e6)) & ~3;
mcu.sram.fill(0x5a, ram - RAM, S.__arena_end - RAM), mcu.sram.fill(0, S.__mu_trk_start - RAM, S.__mu_trk_end - RAM);
const open = call('x_open', 30000, S[`${x}_open`], ram, room);
if (c.registers[0]) { console.log(`${name}: refused: ${str(c.registers[0])}`); process.exit(3); }
const song = call('x_song', 1000, S[`${x}_song`], +(process.env.SONG || 0)), T = [], out = [];
spent.clear();
let sum = 0;
for (let i = 0; i < +fields; i++) {
	T.push(call(`field ${i}`, 200, S[`${x}_play`], S.mu + MIX, LINES));
	if (process.env.OUT) out.push(Buffer.from(mcu.sram.subarray(mu + MIX, mu + MIX + LINES * 4)));
	for (let k = 0; k < LINES; k++) sum = (Math.imul(sum ^ V.getInt32(mu + MIX + k * 4, true), 16777619) + (sum >>> 15)) >>> 0;
}
const mean = (k) => T.reduce((s, t) => s + t[k], 0) / T.length, ms = T.map((t) => t.ms).sort((a, b) => a - b), w = T.findIndex((t) => t.ms === ms.at(-1));
if (T.length) console.log(`${name}: ${mean('ms').toFixed(2)} ms a field, 99% ${ms[Math.floor(ms.length * .99)].toFixed(2)}, longest ${ms.at(-1).toFixed(2)} (field ${w}: misses ${T[w].code} code, ${T[w].tune} tune); ` +
	`misses ${mean('code').toFixed(0)}, ${mean('tune').toFixed(0)}; open ${open.ms.toFixed(0)} ms, song ${song.ms.toFixed(1)}; stack ${open.stack}, ${song.stack}, ${Math.max(...T.map((t) => t.stack))}; ${sum.toString(16).padStart(8, '0')}`);
if (process.env.OUT) writeFileSync(process.env.OUT, Buffer.concat(out));
if (prof) console.log('  ' + [...spent].sort((a, b) => b[1] - a[1]).slice(0, prof).map(([n, t]) => `${n} ${(t / MS / T.length).toFixed(3)}`).join(', '));
if (ms.at(-1) > GATE) die(`field ${w}: over ${GATE} ms`);
