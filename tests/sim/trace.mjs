/*
 * The cycle trace: its reader (version 1). The trace is every bus cycle of a simulated Atari, in clock order,
 * from power-on, as the diag repo's cycle-exact simulator writes it (atari-diag-cassettes: tools/sim.py
 * --cycles --cycletrace FILE). Its format, byte by byte: that repo's docs/design/cycle-trace-format.md:
 *   - a header: the magic "A8CYCTRC", the version (1), the header's length, the record's (8), the machine
 *     (0 a 400/800, 1 an XL/XE), the video (0 NTSC), the reset hold in clocks, the cartridge image's name;
 *   - 8 bytes a cycle, little-endian: the clock's low 32 bits, A0-A15, D0-D7, and the flags: bit 0 R/W
 *     (1 a read), 1 S4, 2 S5, 3 CCTL (1: the pin low), bits 4-5 who (0 the 6502, 1 ANTIC, 2 nobody: the
 *     reset hold, 3 the end mark);
 *   - the end mark: who 3, the clock after the last cycle's. A trace without one was cut short.
 * A record's whole clock is the first after the record before's whose low 32 bits are its own.
 *
 * bus_sim.mjs replay=FILE plays one to the firmware (tests/README.md, "The replay"); bus_sim.mjs lockstep
 * reads the same records from its standard input, as the simulator makes them ("The lockstep"): there bit 6
 * of the flags asks for an answer (ask).
 *
 *   node trace.mjs FILE        the header and what the trace holds (the first $D5DF write's clock too)
 *   node trace.mjs -           the same of a trace on the standard input (a pipe)
 *   node trace.mjs selftest    the reader against the format page's example, and what it must refuse
 */
import { openSync, readSync, closeSync, writeFileSync, mkdtempSync, rmSync } from 'fs';
import { spawn, spawnSync } from 'child_process';
import { tmpdir } from 'os';
import { join } from 'path';
import { pathToFileURL } from 'url';

export const MAGIC = 'A8CYCTRC', VERSION = 1, RECORD = 8;
export const R_READ = 0x01, R_S4 = 0x02, R_S5 = 0x04, R_CCTL = 0x08, R_WHO = 0x30, R_ASK = 0x40;
export const WHO = ['cpu', 'dma', 'idle', 'end'];
const nap = new Int32Array(new SharedArrayBuffer(4));	// (a wait with nothing to wait for: Atomics.wait's timeout)

// A trace read from its start: the header at once, then next() a record at a time ({ n, addr, data, rw, s4,
// s5, cctl, who, ask }), null after the end mark or at the end of a trace cut short (complete says which).
// It is read in chunks: a trace has no size limit (14.3 MB an Atari second).
// path: a file's, or a number, a descriptor that is open (0: the standard input): a stream. A read of a pipe
// waits for its writer and gives what has come, so a reader of one follows it as it is written, record by
// record, to the end mark or the pipe's end (the lockstep). The descriptor isn't closed here.
// o.follow (a file that is still being written): at the end of the data the reader waits and reads again,
// until the end mark; o.follow is the time in ms it waits with nothing new before it takes the trace as cut
// short (its writer gone). A part record is kept until the rest comes
export class TraceReader {
	constructor(path, chunk = 1 << 20, o = {}) {
		this.stream = typeof path === 'number';
		this.path = this.stream ? `<descriptor ${path}>` : path;
		this.fd = this.stream ? path : openSync(path, 'r');
		this.follow = o.follow ?? 0;
		this.step = chunk;		// (the most read at a time: the selftest's few bytes put records across the reads)
		this.buf = Buffer.alloc(Math.max(chunk, 4096));
		this.len = 0; this.at = 0; this.eof = false;
		const fail = (why) => { this.close(); throw new Error(`${this.path}: ${why}`); };
		this.fill(24);
		if (this.len < 24) fail('not a cycle trace (shorter than its header)');
		const b = this.buf;
		if (b.toString('latin1', 0, 8) !== MAGIC) fail('not a cycle trace (no A8CYCTRC)');
		this.version = b.readUInt16LE(8);
		if (this.version !== VERSION) fail(`a version ${this.version} trace: this reader knows version ${VERSION}`);
		this.headerLength = b.readUInt16LE(10);
		const rlen = b.readUInt16LE(12);
		if (rlen !== RECORD) fail(`its records are ${rlen} bytes: version 1's are ${RECORD}`);
		this.machine = ['ras', 'xl'][b[14]];
		if (!this.machine) fail(`machine ${b[14]}: 0 (a 400/800) or 1 (an XL/XE)`);
		if (b[15] !== 0) fail(`video ${b[15]}: only NTSC (0) is read here`);
		this.video = 'ntsc';
		this.hold = b.readUInt32LE(16);
		const nameLength = b.readUInt16LE(20);
		if (this.headerLength < 22 + nameLength || this.headerLength % 8) fail(`header length ${this.headerLength}: too short for its name (${nameLength} bytes) or not a multiple of 8`);
		this.fill(this.headerLength);
		if (this.len < this.headerLength) fail('cut short in its header');
		this.name = this.buf.toString('utf8', 22, 22 + nameLength);
		this.at = this.headerLength;
		this.hi = 0; this.prev = -1;
		this.complete = false; this.end = null; this.records = 0;
	}

	// at least want bytes from this.at in the buffer, if the file has them (a pipe: once they have come)
	fill(want) {
		if (this.len - this.at >= want || this.eof) return;
		this.buf.copy(this.buf, 0, this.at, this.len);
		this.len -= this.at; this.at = 0;
		let waited = 0;
		while (this.len < want && !this.eof) {
			let n;
			try { n = readSync(this.fd, this.buf, this.len, Math.min(this.step, this.buf.length - this.len), null); }
			catch (e) {
				// (a pipe's end is an error on Windows; a descriptor that doesn't block has nothing yet)
				if (e.code === 'EOF') n = 0;
				else if (e.code === 'EAGAIN') { Atomics.wait(nap, 0, 0, 1); continue; }
				else throw e;
			}
			if (n === 0) {
				if (this.follow && waited < this.follow) { Atomics.wait(nap, 0, 0, 5); waited += 5; continue; }
				this.eof = true;
			} else waited = 0;
			this.len += n;
		}
	}

	next() {
		if (this.complete || this.fd === null) return null;
		this.fill(RECORD);
		if (this.len - this.at < RECORD) {
			const part = this.len - this.at;
			this.close();
			if (part) throw new Error(`${this.path}: a part record (${part} bytes) at the end of the file`);
			return null;		// (cut short: no end mark)
		}
		const b = this.buf, o = this.at;
		this.at += RECORD;
		let n = this.hi + b.readUInt32LE(o);
		if (n <= this.prev) { this.hi += 2 ** 32; n += 2 ** 32; }
		const f = b[o + 7];
		if ((f & R_WHO) === R_WHO) { this.complete = true; this.end = n; this.close(); return null; }
		this.prev = n; this.records++;
		return { n, addr: b.readUInt16LE(o + 4), data: b[o + 6], rw: f & R_READ, s4: !!(f & R_S4), s5: !!(f & R_S5), cctl: !!(f & R_CCTL), who: WHO[(f & R_WHO) >> 4], ask: !!(f & R_ASK) };
	}

	close() { if (this.fd !== null) { if (!this.stream) closeSync(this.fd); this.fd = null; } }
}

// ---- node trace.mjs FILE: what the trace holds ----
const summary = (path) => {
	const r = new TraceReader(path === '-' ? 0 : path);
	console.log(`${path === '-' ? 'the standard input' : path}: version ${r.version}, ${r.machine === 'xl' ? 'an XL/XE (xl)' : 'a 400/800 (ras)'}, NTSC, reset hold ${r.hold} clocks (${(r.hold / 1789.773).toFixed(1)} ms), the cartridge "${r.name}"`);
	const who = { cpu: 0, dma: 0, idle: 0 };
	let reads = 0, s4 = 0, s5 = 0, cctl = 0, gaps = 0, first = null, df = null, last = null, c;
	while ((c = r.next())) {
		if (first === null) first = c.n;
		if (last !== null && c.n !== last + 1) gaps++;
		last = c.n; who[c.who]++; reads += c.rw;
		if (c.s4) s4++; if (c.s5) s5++; if (c.cctl) cctl++;
		if (df === null && c.cctl && !c.rw && c.addr === 0xd5df) df = c;
	}
	console.log(`  ${r.records} records, clock ${first} to ${last}${gaps ? `, ${gaps} gaps` : ''}: ${reads} reads, ${r.records - reads} writes; cpu ${who.cpu}, dma ${who.dma}, idle ${who.idle}; S4 ${s4}, S5 ${s5}, CCTL ${cctl}`);
	console.log(`  the first write to $D5DF: ${df ? `clock ${df.n} (${(df.n / 1789773).toFixed(4)} s), $${df.data.toString(16).padStart(2, '0')}` : 'none'}`);
	console.log(`  ${r.complete ? `the end mark: clock ${r.end}` : 'no end mark: the trace was cut short'}`);
};

// ---- node trace.mjs selftest: the format page's example (its "An example"), and the refusals ----
const selftest = () => {
	const dir = mkdtempSync(join(tmpdir(), 'trace-')), file = join(dir, 't.trace');
	let bad = 0;
	const check = (what, ok) => { if (!ok) { bad++; console.log(`  FAIL ${what}`); } };
	const head = (o = {}) => {
		const name = Buffer.from(o.name ?? 'diag-cart-8mbit.car'), len = o.headerLength ?? (Math.ceil((22 + name.length) / 8) * 8);
		const h = Buffer.alloc(Math.max(len, 22 + name.length));
		h.write(o.magic ?? MAGIC, 0, 'latin1'); h.writeUInt16LE(o.version ?? 1, 8); h.writeUInt16LE(len, 10); h.writeUInt16LE(o.record ?? 8, 12);
		h[14] = o.machine ?? 1; h[15] = o.video ?? 0; h.writeUInt32LE(536940, 16); h.writeUInt16LE(name.length, 20); name.copy(h, 22);
		return h.subarray(0, len);
	};
	const rec = (lo, addr, data, flags) => { const r = Buffer.alloc(8); r.writeUInt32LE(lo, 0); r.writeUInt16LE(addr, 4); r[6] = data; r[7] = flags; return r; };
	// the page's bytes: an XL/XE, the hold 536,940, "diag-cart-8mbit.car", five made-up cycles and the end mark
	const example = [rec(0, 0xffff, 0xff, 0x21), rec(0x12345678, 0xa123, 0x5a, 0x14), rec(0x12345679, 0x9fff, 0x00, 0x03),
		rec(0x1234567a, 0x8000, 0x80, 0x00), rec(5, 0xd5ff, 0xc3, 0x09), rec(6, 0, 0, 0x30)];
	writeFileSync(file, Buffer.concat([head(), ...example]));
	const r = new TraceReader(file, 13);	// (13 bytes a read: the header and records across the reads)
	check('the header', r.version === 1 && r.machine === 'xl' && r.video === 'ntsc' && r.hold === 536940 && r.name === 'diag-cart-8mbit.car' && r.headerLength === 48);
	const got = [];
	for (let c; (c = r.next());) got.push(c);
	const want = [[0, 0xffff, 0xff, 1, false, false, false, 'idle'], [0x12345678, 0xa123, 0x5a, 0, false, true, false, 'dma'],
		[0x12345679, 0x9fff, 0x00, 1, true, false, false, 'cpu'], [0x1234567a, 0x8000, 0x80, 0, false, false, false, 'cpu'],
		[2 ** 32 + 5, 0xd5ff, 0xc3, 1, false, false, true, 'cpu']];
	check(`five records (${got.length})`, got.length === 5);
	want.forEach((w, i) => { const c = got[i] || {}; check(`record ${i}: ${JSON.stringify(c)}`, c.n === w[0] && c.addr === w[1] && c.data === w[2] && c.rw === w[3] && c.s4 === w[4] && c.s5 === w[5] && c.cctl === w[6] && c.who === w[7]); });
	check('the end mark', r.complete && r.end === 2 ** 32 + 6);
	// cut short: no end mark (complete false), and a part record at the end (an error)
	writeFileSync(file, Buffer.concat([head(), ...example.slice(0, 3)]));
	const s = new TraceReader(file); let k = 0; while (s.next()) k++;
	check('cut short: 3 records, not complete', k === 3 && !s.complete);
	const refuse = (what, bytes, pattern) => {
		writeFileSync(file, bytes);
		try { const t = new TraceReader(file); while (t.next()); check(`${what}: refused`, false); } catch (e) { check(`${what}: refused (${e.message})`, pattern.test(e.message)); }
	};
	refuse('a part record', Buffer.concat([head(), ...example.slice(0, 2), example[2].subarray(0, 5)]), /part record/);
	refuse('another magic', Buffer.concat([head({ magic: 'A8CYCTRX' }), example[0]]), /not a cycle trace/);
	refuse('version 2', Buffer.concat([head({ version: 2 }), example[0]]), /version 2/);
	refuse('16-byte records', Buffer.concat([head({ record: 16 }), example[0]]), /16 bytes/);
	refuse('machine 2', Buffer.concat([head({ machine: 2 }), example[0]]), /machine 2/);
	refuse('PAL', Buffer.concat([head({ video: 1 }), example[0]]), /video 1/);
	refuse('a header too short for its name', Buffer.concat([head({ headerLength: 24 }), example[0]]), /too short/);
	refuse('a file shorter than a header', Buffer.from('A8CYCTRC'), /shorter than its header/);
	// a stream: the same bytes on a pipe (another node's standard input, read as `node trace.mjs -` reads it)
	const self = process.argv[1];
	const piped = spawnSync(process.execPath, [self, '-'], { input: Buffer.concat([head(), ...example]), encoding: 'utf8' });
	check(`a pipe: read to its end mark (${(piped.stdout || piped.stderr || '').trim().split('\n').slice(1).join(' | ')})`, piped.status === 0 && /5 records, clock 0 to 4294967301, 2 gaps/.test(piped.stdout) && /the end mark: clock 4294967302/.test(piped.stdout));
	const cut = spawnSync(process.execPath, [self, '-'], { input: Buffer.concat([head(), ...example.slice(0, 3)]), encoding: 'utf8' });
	check('a pipe that ends with no end mark: cut short', cut.status === 0 && /3 records/.test(cut.stdout) && /no end mark/.test(cut.stdout));
	// a file still being written: another node appends it in pieces (the header in two, a record in two) while
	// follow reads; then a writer that stops with no end mark: cut short after the wait
	const all = Buffer.concat([head(), ...example]), pieces = [all.subarray(0, 30), all.subarray(30, 61), all.subarray(61, 75), all.subarray(75)];
	const writer = (parts) => spawn(process.execPath, ['-e', `const fs = require('fs'); const p = ${JSON.stringify(parts.map((x) => x.toString('hex')))}; let i = 0; const go = () => { fs.appendFileSync(${JSON.stringify(file)}, Buffer.from(p[i++], 'hex')); if (i < p.length) setTimeout(go, 150); }; setTimeout(go, 150);`], { stdio: 'ignore' });
	writeFileSync(file, Buffer.alloc(0));
	writer(pieces);
	const f = new TraceReader(file, 1 << 20, { follow: 3000 }); let fk = 0; while (f.next()) fk++;
	check(`a file read while it is written: ${fk} records, ${f.complete ? 'the end mark' : 'no end mark'}`, fk === 5 && f.complete && f.end === 2 ** 32 + 6);
	writeFileSync(file, Buffer.alloc(0));
	writer(pieces.slice(0, 3));
	const g = new TraceReader(file, 1 << 20, { follow: 1000 }); let gk = 0, part = '';
	try { while (g.next()) gk++; } catch (e) { part = e.message; }
	check(`a writer that stops in a record: ${gk} records, then "${part}"`, gk === 3 && /part record/.test(part) && !g.complete);
	check('the ask bit (the lockstep\'s pipe: bit 6)', (() => { writeFileSync(file, Buffer.concat([head(), rec(0, 0xa000, 0, 0x45), rec(1, 0xa001, 0, 0x05), rec(2, 0, 0, 0x30)])); const t = new TraceReader(file); const a = t.next(), b = t.next(); return a.ask === true && b.ask === false && a.s5 && a.who === 'cpu'; })());
	rmSync(dir, { recursive: true, force: true });
	console.log(`trace.mjs selftest: ${bad ? `${bad} FAILED` : 'every check passed'} (the format page's example, a trace cut short, 8 refusals, a pipe, a file followed as it is written, the ask bit)`);
	console.log(`  => ${bad ? 'FAIL' : 'PASS'}`);
	return bad === 0;
};

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
	const arg = process.argv[2];
	if (arg === 'selftest') process.exit(selftest() ? 0 : 1);
	if (!arg) { console.error('usage: node trace.mjs FILE | - | selftest'); process.exit(2); }
	summary(arg);
}
