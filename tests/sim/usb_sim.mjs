/**
 * The flash read test ('F', flash_test.c), run in rp2040js, with the
 * firmware on USB (no Atari clock) and a small model of the flash interface
 * in place of rp2040js's stub. (It also ran the flash read measurement,
 * USB serial 'M', big carts phase 0, until the merge of bank3 and bigcart1
 * removed it for RAM: cmd=F is the default now, and cmd=M is refused; the
 * measurement's options below stay for its record.)
 *
 *   node usb_sim.mjs firmware.uf2 firmware.elf.map [options] [want=REGEX ...] [not=REGEX ...]
 *
 * What it can show: that the measurement runs to its end and prints its
 * report, that flash code never runs while the SSI is off its normal setup,
 * that the normal setup, the clock and the pins are back afterwards and the
 * firmware's main loop goes on, that the data pins are driven only with
 * nothing on the bus, and that the report says what the model was told to
 * do (errors above a flash clock, no direct reads, a flash chip that leaves
 * its continuous read mode); in every run, that the USB boot clears a video
 * trace's magic left in RAM. What it can't show: anything about the real
 * flash chip or the real SSI. The times in the report are this model's
 * (clocks per transfer times the divider, plus xfer= cycles), not the chip's.
 *
 * Options:
 *   cmd=F            the flash read test (the default; M, the measurement, is gone)
 *   cmd=T            the flash byte test (flash_byte_test): its logic only. The model
 *                    answers a memory-mapped read in 8-bit frames with the right byte
 *                    after 14 flash clocks: what the chip does there is what T is to
 *                    measure, not what this shows
 *   cmd=?            '?' as a terminal sends it: rp2040js's host CDC model (USBCDC)
 *                    enumerates the cart's device and sends the key, so TinyUSB's RAM
 *                    code runs (its interrupt, the endpoints: RAM code the firmware must
 *                    have in place before tud_init). The boot line must come back and
 *                    the main loop go on. rp2040js has no frequency counter: FC0 is
 *                    done at once with ROSC_KHZ
 *   cmd=B            'B' the same way: its line, then the boot ROM's reset_usb_boot,
 *                    the watchdog's reboot into the ROM's USB boot (RPI-RP2: scratch 4
 *                    the vectored-boot mark, scratch 7 an entry in the ROM). How a cart
 *                    with its case closed is flashed: a USB boot without it means
 *                    BOOTSEL, the case opened
 *   bus=free|board|connected|powered|later   nothing on the bus pins (they
 *                    follow the Pico's pulls: the default), parts on the
 *                    Pico's board only (GPIO 24 pulled up, GPIO 25 held low
 *                    by an LED), something unpowered (all stay low), an
 *                    Atari that is on (pin S moves), nothing at the start
 *                    and an Atari switched on at the first divider-2 setting
 *                    (pin S moves from then on: D0-D7 must never be driven)
 *   d8=ok|none|garbage|desync   direct SSI reads with 8-bit frames: work
 *                    (default), give no answer, take only 8 address bits, or
 *                    leave the flash chip out of its continuous read mode
 *   maxmhz=N         every read at a flash clock over N MHz: a wrong bit in
 *                    about 1 read in 50
 *   dly2=A,B         at divider 2 only these RX sample delays read right;
 *                    dly2=A,B/232:B,C/266:C: from clk_sys 232 MHz B and C,
 *                    from 266 MHz C (a chip whose clean delay moves up as
 *                    the clock rises)
 *   noise=N          ... the same over N MHz, but only while D0-D7 are driven
 *   desync=N         a read at a flash clock over N MHz: the flash chip
 *                    leaves its continuous read mode, and everything reads
 *                    as garbage until boot2 has set it up again
 *   stuck            ... and boot2 doesn't help (the watchdog reboots the
 *                    Pico; '?' must say where, and leave the clock for the
 *                    next run to leave out)
 *   skip=N|direct    the last run was ended by a reboot at N MHz: this one
 *                    must leave N MHz and up out (direct: in the direct SSI
 *                    reads at the USB clock: this one leaves them out)
 *   key=N[:cr]       a key ('x', or with :cr a CR, which must not stop the
 *                    run) on the USB serial port at the firmware's Nth look
 *   reads=N          stress reads each way per setting (default 16384)
 *   xfer=N           cycles a transfer takes besides its clocks (default 10)
 * want=/not=: the report must / must not match (case-sensitive regex).
 * Exit 0 if every check holds.
 */
import { readFileSync } from 'fs';
// rp2040js 1.4.3 with a second core (PR #112) and this repo's fixes, kept here: vendor/rp2040js/README.md
import { Simulator, ConsoleLogger, LogLevel, USBCDC } from './vendor/rp2040js/dist/esm/index.js';

const [, , uf2Path, mapPath, ...opts] = process.argv;
const opt = (name, def) => {
	const o = opts.find((x) => x.startsWith(name + '='));
	return o ? o.slice(name.length + 1) : def;
};
const BUS = opt('bus', 'free'), D8 = opt('d8', 'ok');
const MAXMHZ = Number(opt('maxmhz', 1e9)), NOISE = Number(opt('noise', 1e9)), DESYNC = Number(opt('desync', 1e9));
const DLY2 = opt('dly2', null)?.split('/').map((part, i) => {
	const [from, list] = i ? part.split(':') : [0, part];
	return { from: Number(from), dlys: list.split(',').map(Number) };
}) ?? null;
const dly2Clean = (dly) => DLY2.filter((d) => mcu.clkSys / 1e6 >= d.from - 0.5).pop().dlys.includes(dly);
const STUCK = opts.includes('stuck'), KEY = Number(opt('key', '0').split(':')[0]);
const KEYCHAR = opt('key', '').endsWith(':cr') ? 13 : 0x78, CMD = opt('cmd', 'F');
if (!['F', 'T', '?', 'B'].includes(CMD)) { console.log(`usb_sim.mjs: cmd=${CMD}: only F, T, ? and B are in the firmware now`); process.exit(1); }
const SERIAL = CMD === '?' || CMD === 'B';	// through TinyUSB and a host's CDC model, not the hooks F and T use
const SKIP = opt('skip', '0') === 'direct' ? 0x8000 : Number(opt('skip', 0));
const FREE = BUS === 'free' || BUS === 'board';	// the stress read may drive D0-D7
let atariOn = false;	// bus=later: the Atari has been switched on
const READS = Number(opt('reads', 16384)), XFER = Number(opt('xfer', 10));
const wants = opts.filter((x) => x.startsWith('want=')).map((x) => new RegExp(x.slice(5)));
const nots = opts.filter((x) => x.startsWith('not=')).map((x) => new RegExp(x.slice(4)));

const map = readFileSync(mapPath, 'utf8');
const symbolAt = (name) => {
	const m = map.match(new RegExp(`^\\s+0x([0-9a-f]+)\\s+${name.replace(/[.$]/g, '\\$&')}\\s*$`, 'm'));
	if (!m) throw new Error(`symbol ${name} not in ${mapPath}`);
	return parseInt(m[1], 16);
};

const sim = new Simulator();
const mcu = sim.rp2040;
mcu.logger = new ConsoleLogger(LogLevel.Error);
const bootromSrc = readFileSync(new URL('./vendor/rp2040js/demo/bootrom.ts', import.meta.url), 'utf8');
mcu.loadBootrom(new Uint32Array([...bootromSrc.matchAll(/0x[0-9a-f]{8}/g)].map((m) => Number(m[0]))));
const uf2 = readFileSync(uf2Path);
for (let off = 0; off + 512 <= uf2.length; off += 512) {
	const target = uf2.readUInt32LE(off + 12), size = uf2.readUInt32LE(off + 16);
	mcu.flash.set(uf2.subarray(off + 32, off + 32 + size), target - 0x10000000);
}
// a flash file system with files in it (tests/run_tests.sh makes it), so the
// reference has data in the file system's area too
mcu.flash.set(readFileSync(new URL('./flashfs.img', import.meta.url)), 1024 * 1024);
mcu.core.PC = 0x10000000;
mcu.peripherals[0x40064].readUint32 = (offset) => (offset === 8 ? 0x100 : 0);	// CHIP_RESET: a power-on
// a video trace kept in RAM, as a reset in mid-video leaves it (atari_cart.h's vtrace_t: VT_MAGIC its first word, at
// cart_ram + arena.h's AR_VT): the USB boot must clear the magic (main.c: TinyUSB's .bss lies in the trace's place)
const VT_AT = symbolAt('cart_ram') - 0x20000000 + 71792;
mcu.sramView.setUint32(VT_AT, 0x56545243, true);

const failures = [];
const fail = (msg) => { if (failures.length < 12 && !failures.includes(msg)) failures.push(msg); };

// ---- the flash interface ----
// The SSI's registers, direct transfers (a DR0 write with the SSI in its
// EEPROM-read mode: 8 clocks of address and mode, 4 dummy clocks, then the
// frame; the answer is there that many clocks times the divider later, plus
// XFER cycles), standard SPI for boot2 and the boot ROM (each byte written
// gives one back: 2 after a read of status register 2, else 0), and the
// memory-mapped reads below (20 clocks times the divider, plus XFER).
let cyc = 0, extra = 0, measuring = false, desynced = false, reads = 0, setups = 0, ssiWrites = 0;
const ssi = { ctrlr0: 0, ctrlr1: 0, ssienr: 0, baudr: 0, dly: 0, spi: 0, edge: 0, fifo: [], ready: 0, last: 0 };
let normal = null;	// the SSI's setup when the measurement starts
const frameBits = () => ((ssi.ctrlr0 >>> 16) & 31) + 1;
const tmod = () => (ssi.ctrlr0 >>> 8) & 3, instL = () => (ssi.spi >>> 8) & 3;
const flashMHz = () => mcu.clkSys / 1e6 / (ssi.baudr || 1);
const dataDriven = () => { for (let p = 13; p <= 20; p++) if (mcu.gpio[p].outputEnable) return true; return false; };
// what a read gets wrong at this setting: a bit, in about 1 read in 50
const wrongBit = () => {
	reads++;
	const mhz = flashMHz();
	const bad = mhz > MAXMHZ || (ssi.baudr === 2 && DLY2 && !dly2Clean(ssi.dly)) || (mhz > NOISE && dataDriven());
	return bad && (Math.imul(reads, 2654435761) >>> 24) < 5 ? 0x04 : 0;
};
const touch = () => { if (measuring && flashMHz() > DESYNC) desynced = true; };
const ssiDev = mcu.peripherals[0x18000];
ssiDev.readUint32 = (offset) => {
	switch (offset) {
	case 0x00: return ssi.ctrlr0;
	case 0x04: return ssi.ctrlr1;
	case 0x08: return ssi.ssienr;
	case 0x14: return ssi.baudr;
	case 0x28: return 0x06 | (ssi.fifo.length && cyc >= ssi.ready ? 0x08 : 0) | (cyc < ssi.ready ? 0x01 : 0);	// TFE, TFNF, RFNE, BUSY
	case 0x58: return 0x51535049;
	case 0x5c: return 0x3430312a;
	case 0x60: return ssi.fifo.length && cyc >= ssi.ready ? ssi.fifo.shift() : 0;
	case 0xf0: return ssi.dly;
	case 0xf4: return ssi.spi;
	case 0xf8: return ssi.edge;
	}
	return 0;
};
ssiDev.writeUint32 = (offset, value) => {
	value >>>= 0;
	if (measuring) ssiWrites++;
	switch (offset) {
	case 0x00: ssi.ctrlr0 = value; break;
	case 0x04: ssi.ctrlr1 = value; break;
	case 0x08:
		if (measuring && !mcu.core.PM) fail(`the SSI ${value ? 'enabled' : 'disabled'} with interrupts on (PC ${hex(mcu.core.PC)})`);
		ssi.ssienr = value & 1; ssi.fifo = []; ssi.ready = 0;
		break;
	case 0x14: ssi.baudr = value; if (BUS === 'later' && measuring && value === 2) atariOn = true; break;
	case 0xf0: ssi.dly = value & 0xff; break;
	case 0xf4: ssi.spi = value; break;
	case 0xf8: ssi.edge = value & 0xff; break;
	case 0x60:
		if (!ssi.ssienr) break;
		if (tmod() === 3 && instL() === 0) {
			// a direct read: the address and mode word; CTRLR1 + 1 frames come back
			const addr = value >>> 8, bits = frameBits(), frames = (ssi.ctrlr1 & 0xffff) + 1;
			touch();
			if (bits === 8 && D8 === 'desync' && measuring) desynced = true;
			if (bits === 8 && D8 === 'none') break;
			ssi.ready = cyc + (8 + 4 + frames * bits / 4) * ssi.baudr + XFER;
			for (let f = 0, a = addr; f < frames; f++) {
				let v = 0;
				for (let i = 0; i < bits / 8; i++, a++) v = (v << 8 | mcu.flash[(bits === 8 && D8 === 'garbage' ? addr & 0xff : a) & 0xffffff]) >>> 0;
				if (desynced) v = 0x5a5a5a5a >>> (32 - bits);
				ssi.fifo.push((v ^ wrongBit()) >>> 0);
			}
		} else {
			// boot2's read command sets the continuous read mode up again
			if (measuring && desynced && instL() === 2 && value === 0xeb) { setups++; if (!STUCK) desynced = false; }
			ssi.fifo.push(ssi.last === 0x35 ? 0x02 : 0);
			ssi.last = value;
		}
		break;
	}
};
const hex = (v) => '0x' + (v >>> 0).toString(16).padStart(8, '0');
const isNormal = () => !normal || (ssi.ssienr === 1 && ssi.ctrlr0 === normal.ctrlr0 && ssi.ctrlr1 === normal.ctrlr1 && ssi.baudr === normal.baudr && ssi.dly === normal.dly && ssi.spi === normal.spi);
// memory-mapped reads through the uncached window: what the measurement times
const read32 = mcu.readUint32.bind(mcu), read8 = mcu.readUint8.bind(mcu);
const xip = (address, bytes) => {
	if (!measuring) return null;
	if (ssi.ssienr !== 1 || (frameBits() !== 32 && !(CMD === 'T' && frameBits() === 8))) fail(`a memory-mapped flash read at ${hex(address)} with the SSI ${ssi.ssienr ? 'in ' + frameBits() + '-bit frames' : 'off'} (PC ${hex(mcu.core.PC)})`);
	touch();
	extra += (12 + frameBits() / 4) * ssi.baudr + XFER;
	let v = bytes === 4 ? mcu.flashView.getUint32(address & 0xffffff, true) : mcu.flash[address & 0xffffff];
	if (desynced) v = bytes === 4 ? 0x5a5a5a5a : 0x5a;
	return (v ^ wrongBit()) >>> 0;
};
mcu.readUint32 = (address) => ((address >>> 24) === 0x13 ? xip(address, 4) : null) ?? read32(address);
mcu.readUint8 = (address) => ((address >>> 24) === 0x13 ? xip(address, 1) : null) ?? read8(address);

// ---- the bus pins ----
const BUS_PINS = 26;
let driven = 0, drivenSio = false, drivenPwm = false;
for (let p = 0; p < BUS_PINS; p++) {
	const pin = mcu.gpio[p];
	Object.defineProperty(pin, 'inputValue', {
		get() {
			if (pin.outputEnable) return pin.outputValue;
			if (BUS === 'board' && (p === 24 || p === 25)) return p === 24;
			if (BUS === 'later' && atariOn && p === 22) return Math.floor(sim.clock.nanos / 280) % 2 === 1;
			if (FREE || BUS === 'later') return pin.pullupEnabled;
			// (the Atari is switched on after the firmware has settled on USB)
			if (BUS === 'powered' && measuring) return p === 22 ? Math.floor(sim.clock.nanos / 280) % 2 === 1 : p < 13;
			return false;
		},
	});
}
const lookAtPins = () => {
	for (let p = 0; p < BUS_PINS; p++) {
		const pin = mcu.gpio[p];
		if (!pin.outputEnable) continue;
		driven |= 1 << p;
		if (pin.functionSelect === 4) drivenPwm = true; else drivenSio = true;
	}
};

// ---- hooks ----
// flash writes (the files the firmware makes on USB at its start): rp2040js
// can't, so do them here
const eraseAt = symbolAt('flash_range_erase'), programAt = symbolAt('flash_range_program');
const measureAt = symbolAt(CMD === 'T' ? 'flash_byte_test' : 'flash_read_test'), lastAt = 0;	// (flash_measure_last: gone with M)
const availAt = symbolAt('tud_cdc_n_available'), readAt = symbolAt('tud_cdc_n_read');
const PRINT_HOOK = 0x20041f00, LAST_DONE = 0x20041f10, MEASURE_DONE = 0x20041f20;	// (in the stack's page, never run)
let report = '', stage = 0, looks = 0, after = 0, mainLR = 0, died = null, startClk = 0, lastText = null, keyPending = false;
const cstr = (at) => {
	let s = '';
	for (let c; (c = mcu.readUint8(at)) !== 0; at++) s += String.fromCharCode(c);
	return s;
};
const ret = () => { mcu.core.PC = mcu.core.LR & ~1; };
// '?' and 'B': the host's CDC model sends the key once the port is up, what comes back is the report; FC0 (the
// frequency counter '?' times the ring oscillator with: rp2040js has none) done at once; the watchdog's reboot kept
const ROSC_KHZ = 6500, VECTORED_BOOT = 0xb007c0d3;
let connected = false, rebooted = null;
if (SERIAL) {
	const cdc = new USBCDC(mcu.usbCtrl), wd = mcu.peripherals[0x40058], clk = mcu.clocks.readUint32.bind(mcu.clocks);
	cdc.onDeviceConnected = () => { connected = true; cdc.sendSerialByte(CMD.charCodeAt(0)); };
	cdc.onSerialData = (b) => { report += String.fromCharCode(...b); };
	mcu.clocks.readUint32 = (offset) => (offset === 0x98 ? 0x10 : offset === 0x9c ? ROSC_KHZ << 5 : clk(offset));	// FC0_STATUS DONE, FC0_RESULT
	// (the reboot stops the watchdog: rp2040js's alarm, left on, fires again at the same instant for ever)
	wd.onWatchdogTrigger = () => { rebooted = { reason: wd.reason, scratch: [...wd.scratchData] }; wd.timer.enable = wd.alarm.enable = false; };
}
const LIMIT = 4e9;	// instructions
let steps = 0;
for (; steps < LIMIT; steps++) {
	const pc = mcu.core.PC & ~1;
	if (pc === eraseAt) {
		mcu.flash.fill(0xff, mcu.core.registers[0], mcu.core.registers[0] + mcu.core.registers[1]);
		ret(); continue;
	}
	if (pc === programAt) {
		const [offs, from, n] = mcu.core.registers;
		for (let i = 0; i < n; i++) mcu.flash[offs + i] &= mcu.sram[from - 0x20000000 + i];
		ret(); continue;
	}
	if (pc === availAt && stage === 0 && !SERIAL) {
		// the main loop looks for a key (cdc_task, inlined in main): 'M' (or 'F') arrives
		stage = 1; measuring = true;
		normal = { ctrlr0: ssi.ctrlr0, ctrlr1: ssi.ctrlr1, baudr: ssi.baudr, dly: ssi.dly, spi: ssi.spi };
		startClk = mcu.clkSys;
		mainLR = mcu.core.LR;
		if (SKIP) mcu.peripherals[0x40058].scratchData[2] = (0xb16d0000 | SKIP) >>> 0;
		if (BUS === 'later') atariOn = false;
		mcu.core.registers[0] = PRINT_HOOK | 1;
		mcu.core.registers[1] = READS;
		mcu.core.LR = MEASURE_DONE | 1;
		mcu.core.PC = measureAt;
		continue;
	}
	if (pc === MEASURE_DONE) {
		// ... and the main loop's look goes on from where it was
		stage = 2; measuring = false;
		mcu.core.registers[0] = 0;
		mcu.core.LR = mainLR;
		mcu.core.PC = availAt;
		looks = -1e9;
		continue;
	}
	if (pc === availAt && stage === 2 && ++after > 3) { stage = 3; break; }	// the main loop goes round
	if (SERIAL && stage === 0 && report.endsWith('\r\n')) stage = 2;	// '?': its line came back, the loop must go on
	if (rebooted) { stage = 4; break; }	// 'B': the reboot
	if (pc === PRINT_HOOK) {
		const s = cstr(mcu.core.registers[0]);
		report += s;
		process.stdout.write('  | ' + s.replace(/\r\n$/, '\n'));
		ret(); continue;
	}
	if (pc === LAST_DONE) { lastText = mcu.core.registers[0] ? cstr(0x20030000) : ''; break; }
	if (pc === availAt && measuring && KEY && ++looks >= KEY) {
		mcu.core.registers[0] = looks === KEY ? 1 : 0;
		if (looks === KEY) keyPending = true;
		ret(); continue;
	}
	if (pc === readAt && keyPending) {
		// tud_cdc_n_read(itf, buffer, bufsize): the key
		mcu.writeUint8(mcu.core.registers[1], KEYCHAR);
		mcu.core.registers[0] = 1;
		keyPending = false;
		ret(); continue;
	}
	if (measuring) {
		if (pc >= 0x10000000 && pc < 0x20000000) {
			if (!isNormal()) { fail(`flash code at ${hex(pc)} with the SSI off its normal setup (enabled ${ssi.ssienr}, CTRLR0 ${hex(ssi.ctrlr0)}, divider ${ssi.baudr}, RX delay ${ssi.dly})`); break; }
			if (desynced) { fail(`flash code at ${hex(pc)} with the flash chip out of its continuous read mode`); break; }
		}
		if ((steps & 63) === 0) lookAtPins();
	}
	// the watchdog's forced reboot (fm_die): what the next start would find
	const wd = mcu.peripherals[0x40058];
	if (measuring && wd.reason === 2 && died === null) {
		died = wd.scratchData[0] >>> 0;
		measuring = false; desynced = false; stage = 9;
		if (!lastAt) break;	// (F: no '?' line to read after a reboot)
		// ... as '?' reports it: flash_measure_last(buf, 300) (main.c's line) with flash readable again
		ssi.ctrlr0 = normal.ctrlr0; ssi.ctrlr1 = normal.ctrlr1; ssi.baudr = normal.baudr; ssi.dly = normal.dly; ssi.spi = normal.spi; ssi.ssienr = 1;
		mcu.core.registers[0] = 0x20030000; mcu.core.registers[1] = 300;
		mcu.core.LR = LAST_DONE | 1; mcu.core.PC = lastAt;
		continue;
	}
	if (mcu.core.waiting) sim.clock.tick(Math.max(1, Math.min(sim.clock.nanosToNextAlarm, 1000)));
	else {
		const n = mcu.core.executeInstruction() + extra;
		extra = 0; cyc += n;
		sim.clock.tick(n * 1e9 / mcu.clkSys);
	}
}

// ---- checks ----
const refused = /NOT RUN/.test(report);
if (steps >= LIMIT) fail('the run did not end');
if (stage === 0 && !SERIAL) fail('the firmware never reached its main loop on USB');
if (died !== null) {
	if (!STUCK) fail(`the measurement rebooted the Pico (watchdog scratch 0 = ${hex(died)})`);
	else {
		if ((died & 0xffff0080) >>> 0 !== 0xb16c0080) fail(`after a flash chip that stays out of its mode: watchdog scratch 0 = ${hex(died)}, want b16c008x`);
		if (!/flash no longer read at the normal setup/.test(lastText ?? '')) fail(`'?' after the reboot says "${lastText}"`);
		else console.log('  | (after the reboot, "?" adds:) ' + lastText.trim());
		// ... and leaves the clock (or, in the direct SSI reads at the USB
		// clock, those reads) for the next run to leave out
		const sk = mcu.peripherals[0x40058].scratchData[2] >>> 0, mhz = sk & 0x7fff, direct = (sk & 0x8000) !== 0;
		const says = direct ? 'the next M leaves out the direct SSI reads' : `the next M leaves out ${mhz} MHz and up`;
		if ((sk & 0xffff0000) >>> 0 !== 0xb16d0000 || (!mhz && !direct) || !new RegExp(says).test(lastText ?? ''))
			fail(`after '?': watchdog scratch 2 = ${hex(sk)}, and '?' says "${lastText}"`);
		if (D8 === 'desync' && (!direct || !/in the direct SSI reads \(1\)/.test(lastText ?? '')))
			fail(`direct reads that desync the chip: watchdog scratch 2 = ${hex(sk)}, and '?' says "${lastText}"`);
	}
} else if (SERIAL) {
	if (!connected) fail('the host never had the serial port: TinyUSB did not enumerate');
	if (CMD === '?' && !/^A8PicoCart-400-800 boot: ring osc \d+ kHz \(\/\d+\); before main\(\) \d+ flash reads, .* flash JEDEC id [0-9a-f]{6}, RX sample delay \d+\r\n$/.test(report)) fail(`'?' answered "${report}"`);
	if (CMD === '?' && stage !== 3) fail("the main loop did not go on after '?'");
	if (CMD === 'B' && report !== 'rebooting into the USB bootloader (RPI-RP2)\r\n') fail(`'B' answered "${report}"`);
	if (CMD === 'B' && !rebooted) fail("no reboot after 'B'");
	else if (CMD === 'B' && !(rebooted.scratch[4] === VECTORED_BOOT && rebooted.scratch[7] < 0x4000)) fail(`the reboot after 'B' is not into the boot ROM: watchdog scratch 4 ${hex(rebooted.scratch[4])}, 7 ${hex(rebooted.scratch[7])}`);
	lookAtPins();
} else {
	if (STUCK) fail('the flash chip stayed out of its continuous read mode, and the run went on');
	if (stage !== 3) fail('the main loop did not go on after the measurement');
	if (!isNormal()) fail(`the SSI's setup after the run: CTRLR0 ${hex(ssi.ctrlr0)}, SPI_CTRLR0 ${hex(ssi.spi)}, divider ${ssi.baudr}, RX delay ${ssi.dly}; before: ${JSON.stringify(normal)}`);
	if (mcu.clkSys !== startClk) fail(`clk_sys after the run ${mcu.clkSys / 1e6} MHz, before ${startClk / 1e6}`);
	if (!(CMD === 'F' ? /flash read test done\r\n$/ : CMD === 'T' ? /flash byte test done\r\n$/ : /flash measurement done in \d+ s\r\n$/).test(report) && !refused) fail('the report has no last line');
	if (CMD === 'M' && !refused && !/restored: .*\(as before\); the reference reads as at the start/.test(report)) fail('the report does not say the setup and the reference are as before');
	if (mcu.peripherals[0x40058].timer?.enable) fail('the watchdog is still on after the run');
	const stopped = /the run was stopped/.test(report), sk = mcu.peripherals[0x40058].scratchData[2] >>> 0;
	if (CMD === 'M' && !refused && !stopped && sk) fail(`a run to its end left watchdog scratch 2 = ${hex(sk)}: the next run would leave clocks out`);
	if (CMD === 'M' && stopped && SKIP && sk !== (0xb16d0000 | SKIP) >>> 0) fail(`a stopped run changed what the last run left out: watchdog scratch 2 = ${hex(sk)}`);
	lookAtPins();
	for (let p = 0; p < BUS_PINS; p++) if (mcu.gpio[p].outputEnable) fail(`GPIO ${p} is still driven after the run`);
}
if (driven & ~0x1fe000) fail(`bus pins other than D0-D7 were driven: ${hex(driven)}`);
if (mcu.sramView.getUint32(VT_AT, true)) fail(`the video trace's magic still ${hex(mcu.sramView.getUint32(VT_AT, true))} after the USB boot`);
if (!FREE && driven) fail(`D0-D7 were driven with the bus ${BUS}: ${hex(driven)}`);
if (BUS === 'later' && !atariOn) fail('the Atari was never switched on (no divider-2 setting)');
if (refused && ssiWrites) fail(`the SSI was written ${ssiWrites} times in a run that was refused`);
if (CMD === 'M' && FREE && READS && died === null && KEY === 0 && !(drivenSio && drivenPwm)) fail(`the stress read drove D0-D7 from the SIO: ${drivenSio}, from the PWM: ${drivenPwm}`);
if (CMD !== 'M' && driven) fail(`the ${SERIAL ? `'${CMD}' run` : 'flash read test'} drove bus pins: ${hex(driven)}`);
const desyncs = DESYNC < 1e9 || D8 === 'desync';
if (desyncs && !setups) fail('the flash chip left its continuous read mode and was never set up again');
if (!desyncs && setups) fail(`the flash was set up again ${setups} times without a cause`);
for (const w of wants) if (!w.test(report)) fail(`the report does not match /${w.source}/`);
for (const n of nots) if (n.test(report)) fail(`the report matches /${n.source}/`);

console.log(`${uf2Path.split(/[\\/]/).pop()}  ${CMD === 'F' ? 'flash read test' : CMD === 'T' ? 'flash byte test' : `'${CMD}' on the serial port`} on USB: ${opts.filter((x) => !/^(want|not)=/.test(x)).join(' ') || 'defaults'}`);
if (SERIAL) console.log(`  | ${report.replace(/\r\n$/, '')}${rebooted ? `\n  watchdog reboot: reason ${rebooted.reason}, scratch 4 ${hex(rebooted.scratch[4])}, 7 ${hex(rebooted.scratch[7])}` : ''}`);
console.log(`  ${report.split('\r\n').length - 1} report lines, ${reads} flash reads modelled, ${(steps / 1e6).toFixed(0)}M instructions; D0-D7 driven: ${driven ? `yes (SIO ${drivenSio}, PWM ${drivenPwm})` : 'never'}; flash set up again ${setups}x`);
for (const f of failures) console.log('    ' + f);
console.log(`  => ${failures.length ? 'FAIL' : 'PASS'}`);
process.exit(failures.length ? 1 : 0);
