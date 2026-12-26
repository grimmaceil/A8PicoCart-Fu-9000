#!/bin/bash
# The core of SID, SAP and NSF (FW/mos) on the PC and on a simulated Pico:
#   run_mos.sh [PART ...]		all of them:
#     made		mkmos.py's files: their tones within 1 Hz, at their times, on an NTSC and a PAL Atari; texts, songs, lengths; what must not sound; the refusals
#     bad		the files whose headers lie: refused or played, under the address and undefined sanitizers, nothing written outside the 64K
#     cut		every file cut at 25, 50 and 75%, and FUZZ copies with bytes changed: the same
#     same		every tune of MUS_DIR: the outputs of the study's prototype, bit for bit, after a start that finds another play behind it
#   run_mos.sh build DIR	the two PC programs alone, fast and asan, into DIR (run_mod6.sh's)
#   run_mos.sh arm [FIELDS [TUNE[:SONG] ...]]	the Pico alone: Cortex-M0+ code at 250 MHz over a flash at 62.5, the cache emptied before each field:
#				  a tune's average and longest field, the stack; over 8.6 ms on NTSC (LINES=312: 10.8) fails. Without tunes all of MUS_DIR's
# MUS_DIR: a folder with proto/ (the prototype), tunes/ and asap/examples, asap/test/benchmark (ASAP, 466f966); without it what needs it is SKIPped. No tune
# nor anything made from one goes into the repository. Usage (Linux/WSL); arm-none-eabi-gcc, node: PATH or the maintainer's ~/opt, ~/.local
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$HERE/../.."
FW="$REPO/source/Pico VSCode Project/a8_pico_cart"
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
export ASAN_OPTIONS=detect_leaks=0 T FUZZ=${FUZZ:-6} PYTHONDONTWRITEBYTECODE=1
bad=0
tunes() { ls "$MUS_DIR"/tunes/*/*.{sid,nsf,nsfe,sap} "$MUS_DIR"/asap/examples/*.sap "$MUS_DIR"/asap/test/benchmark/*.sap 2>/dev/null | sed '/Wizball/s/$/:3/'; }		# (Wizball's song 3: the CIA's timer)

if [ "$1" = arm ]; then
	N=${2:-300}; shift 2
	A=arm-none-eabi-; F="-mcpu=cortex-m0plus -mthumb -DNDEBUG -Wall -Wextra -std=gnu11 -ffunction-sections -fdata-sections"
	cat > "$T/ld" <<'LD'
ENTRY(entry)
SECTIONS
{
	/* the overlay, as memmap_custom.ld has it: mos.c whole; what else runs in a field is in flash, but memcpy and memset: the ROM's */
	. = 0x20000000;
	.text : { KEEP(*(.start)) *mos_host.o(.text* .rodata*) *memcpy*(.text*) *memset*(.text*) . = ALIGN(4); }
	.ov : { __ov = .; *mos.o(.text* .rodata* .data*) . = ALIGN(4); __ov_end = .; }
	.mu (NOLOAD) : { __bss_start__ = .; __mu = .; *mos*.o(EXCLUDE_FILE(*mos_host.o) .bss* COMMON) __mu_end = .; }
	.bss (NOLOAD) : { *(.bss* COMMON) }
	_end = .; end = .;
	.flash 0x10200000 : { *(.text* .rodata* .flashcode* .data*) . = ALIGN(4); }
	/DISCARD/ : { *(.ARM.* .comment) }
	ASSERT(_end <= 0x20041000, "over the RAM")
}
LD
	sed -i 's/ \*mos\*\.o(EXCLUDE_FILE(\*mos_host\.o) \.bss\* COMMON)/ *mos.o(.bss* COMMON) *mos_open.o(.bss* COMMON)/' "$T/ld"
	for f in "$FW"/mos/*.c "$HERE/mos_host.c"; do ${A}gcc $F $(case "$f" in */mos.c|*host.c) echo -O2;; *) echo -Os; esac) -I"$FW" -I"$FW/fatfs" -c -o "$T/$(basename "$f" .c).o" "$f" || exit 1; done
	${A}gcc -mcpu=cortex-m0plus -mthumb -nostartfiles --specs=nosys.specs -Wl,--gc-sections,--no-warn-rwx-segments -T "$T/ld" -o "$T/p.elf" "$T"/*.o || exit 1
	${A}nm -nC "$T/p.elf" > "$T/p.sym"; ${A}objcopy -O binary -R .flash "$T/p.elf" "$T/p.bin"; ${A}objcopy -O binary -j .flash "$T/p.elf" "$T/p.fla"
	awk 'function h(s, i, v) { for (v = i = 0; i++ < 8; ) v = v * 16 + index("0123456789abcdef", substr(s, i, 1)) - 1; return v } { a[$3] = h($1) }
		END { printf "mos.c %d bytes of overlay, %d of static variables\n", a["__ov_end"] - a["__ov"], a["__mu_end"] - a["__mu"] }' "$T/p.sym"
	${A}size "$T"/mos_[mow]*.o | awk 'NR > 1 { print "flash: " $NF ", " $1 + $2 }' | sed "s|$T/||"
	cat > "$T/sim.mjs" <<'JS'
// adapted from tests/cores/arm.mjs: its cache and its 112 cycles a miss. sim.mjs PROG FIELDS LINES TUNE[:SONG]
import { readFileSync } from 'fs';
const { RP2040 } = await import(`${process.env.REPO}/tests/sim/vendor/rp2040js/dist/esm/index.js`);
const [, , prog, fields, lines, arg] = process.argv, [, file, song] = arg.match(/^(.*?)(?::(\d+))?$/), MS = 250e3, MISS = 112;
const mcu = new RP2040(), c = mcu.core0, rom = readFileSync(file), name = file.split('/').pop(), die = (m) => { console.log(`FAIL ${name}: ${m}`); process.exit(1); };
mcu.logger = { debug() {}, info() {}, warn: (n, m) => die(`${n}: ${m}`), error: (n, m) => die(`${n}: ${m}`) };
mcu.sram.set(readFileSync(`${prog}.bin`), 0), mcu.flash.fill(0xA5), mcu.flash.set(readFileSync(`${prog}.fla`), 0x200000);
for (let k = 0; k * 512 < rom.length; k++) mcu.flash.set(rom.subarray(k * 512, k * 512 + 512), 0x400000 + ((k * 2657 + 11) & 4095) * 512);
[rom.length, +fields, +lines, +(song ?? 0)].forEach((v, i) => mcu.flashView.setUint32(i * 4, v, true));
mcu.flash.set(Buffer.from(`${name}\0`, 'latin1'), 16);
const tag = new Int32Array(2048), words = new Uint8Array(2048), turn = new Uint8Array(1024);
const missed = (a) => {
	const line = (a & 0xffffff) >>> 3, set = line & 1023, bit = 1 << ((a >>> 2) & 1);
	let i = set * 2 + (tag[set * 2 + 1] === line ? 1 : 0);
	if (tag[i] !== line) i = set * 2 + turn[set], turn[set] ^= 1, tag[i] = line, words[i] = 0;
	const miss = !(words[i] & bit);
	words[i] |= bit;
	return miss;
};
let misses = 0, code = 0, on = false, t0 = 0, m0 = 0, open = 0, low = 1e9;
const ms = [], miss = [];
for (const [f, un] of Object.entries({ readUint8: 0, readUint16: 1, readUint32: 3, writeUint16: 1, writeUint32: 3 })) {
	const g = mcu[f].bind(mcu), read = f[0] === 'r';
	mcu[f] = (a, v) => {
		if (a & un) die(`field ${ms.length}: ${f} at 0x${(a >>> 0).toString(16)}, unaligned`);
		if (read && a >>> 24 === 0x10 && missed(a)) misses++;
		return g(a, v);
	};
}
const now = () => c.cycles + misses * MISS;
const sym = readFileSync(`${prog}.sym`, 'utf8').split('\n').filter((l) => /^2\w+ [tw] /i.test(l)).map((l) => [parseInt(l, 16) - 0x20000000, l.slice(11)]);
const own = new Int16Array(0x21000), spent = new Float64Array(sym.length);
sym.forEach(([a], i) => own.fill(i, a >> 1));
c.onBreak = (n) => { code = n || 256; };
c.PC = 0x20000000;
const text = () => { let a = c.registers[0], s = '', b; while ((b = mcu.readUint8(a++))) s += String.fromCharCode(b); return s; };
for (;;) {
	const pc = c.PC, t = now();
	c.executeInstruction();
	if (on) { spent[own[(pc - 0x20000000) >> 1]] += now() - t; if (c.registers[13] < low) low = c.registers[13]; }
	if (!code) { if (!on && !ms.length && now() > 4000 * MS) die('over 4 s to open'); continue; }
	if (code === 1) { if (!ms.length) open = now(); tag.fill(-1), words.fill(0), on = true, t0 = now(), m0 = misses, spent.sp ??= c.registers[13]; }
	else if (code === 2) on = false, ms.push((now() - t0) / MS), miss.push(misses - m0);
	else if (code === 3) break;
	else if (code === 5) { console.log(`${name}: refused: ${text()}`); process.exit(0); }
	else die(`field ${ms.length}: a trap (${code}) at 0x${pc.toString(16)}`);
	code = 0;
}
const mean = (a) => a.reduce((x, y) => x + y, 0) / a.length, most = Math.max(...ms), limit = +lines > 262 ? 10.8 : 8.6;
console.log(`${most > limit ? 'FAIL ' : ''}${name.padEnd(28)} ${+lines > 262 ? 'PAL ' : 'NTSC'} open ${(open / MS).toFixed(0).padStart(3)} ms; a field ${mean(ms).toFixed(2)}, longest ${most.toFixed(2)} (${ms.indexOf(most)}); misses ${mean(miss).toFixed(0)}, ${Math.max(...miss)}; stack ${spent.sp - low}`
	+ (process.env.WHERE ? `\n   ${[...spent].map((v, i) => [v / ms.length / MS, sym[i][1]]).filter((x) => x[0] >= 0.02).sort((a, b) => b[0] - a[0]).slice(0, 14).map((x) => `${x[1]} ${x[0].toFixed(2)}`).join(', ')}` : ''));
process.exit(most > limit ? 1 : 0);
JS
	export REPO N LINES=${LINES:-262}
	# (without the two made up to be the worst there is, eight loud channels at AUDF 0: no tune does that)
	{ if [ $# -gt 0 ]; then printf '%s\n' "$@"; elif [ -d "$MUS_DIR/tunes" ]; then tunes | grep -v /Worst; else echo "SKIP arm: no MUS_DIR" >&2; fi; } | xargs -r -d '\n' -P ${JOBS:-$(nproc)} -I{} node --single-threaded "$T/sim.mjs" "$T/p" "$N" "$LINES" {} || bad=1
	exit $bad
fi

[ "$1" = build ] && O="$2"
build() {		# NAME FLAGS...: the core with its .bss a section of a known name (music.c clears it before an open), and the host
	local o="${O:-$T}/$1" f; shift; mkdir "$o.d"
	for f in "$FW"/mos/*.c; do gcc -std=gnu11 -g -Wall -Wextra -Werror "$@" -I"$FW" -I"$FW/fatfs" -c -o "$o.d/$(basename "$f" .c).o" "$f" || exit 1; done
	for f in "$o.d"/*.o; do objcopy --rename-section .bss=mu_mos,alloc,load,contents,data "$f"; done
	gcc -std=gnu11 -g -Wall -Wextra -Werror "$@" -I"$FW" -I"$FW/fatfs" -o "$o" "$HERE/mos_host.c" "$o.d"/*.o -lm || exit 1
}
build fast -O2; build asan -O1 -fsanitize=address,undefined -fno-sanitize=shift,alignment,pointer-overflow -fno-sanitize-recover=all
[ "$O" ] && exit 0
mkdir "$T/m"; python3 -I "$HERE/mkmos.py" "$T/m" || exit 1
cd "$T/m"

made() {
	local n=0 w
	is() { w="$(../fast "$1" i)"; [ "$w" = "$2" ] || { echo "FAIL $1: $w, want $2"; bad=1; }; n=$((n + 1)); }
	t() { ../fast "$1" t "${@:2}" || bad=1; n=$((n + 1)); }		# FILE SONG FROM LEN HZ...
	for LINES in 262 312; do export LINES
		t three.sid 0 200 1000 440 1000 1760
		t three.sid 1 100 300 110 -2200; t three.sid 1 4500 1000 110 2200						# the filter opens
		t three.sid 2 100 300 500 -1000; t three.sid 2 600 300 1000 -500; t three.sid 2 10075 300 500; t three.sid 2 10575 300 1000	# 50.12 calls a second
		t cia.sid 2 100 250 500; t cia.sid 2 500 250 1000; t cia.sid 2 10100 250 500; t cia.sid 2 10520 250 1000			# 60.00
		t digi.sid 0 50 330 500.6 1500; t digi.sid 0 480 300 500.6 2000; t digi.sid 1 5480 300 500.6 2000; t digi.sid 1 5060 300 1500
		t b.sap 0 50 180 527.8; t b.sap 0 300 180 1055.6; t b.sap 0 5060 180 527.8; t b.sap 1 100 1000 440 1234
		t c.sap 30 100 1000 527.8
		t d.sap 0 100 380 972.3 1266.7; t d.sap 0 600 380 1979.3
		t r.sap 0 50 400 1055.6 -527.8; t r.sap 0 550 400 527.8; t r.sap 0 2050 400 1055.6
		t bank.nsf 0 100 300 440.4; t bank.nsf 0 600 300 661.9; t bank.nsf 0 1100 300 880.8; t bank.nsf 0 15100 300 440.4
		t e.nsfe 0 100 1000 500; t e.nsfe 1 100 1000 998.8
		t hang.sid 0 500 1000 440 -800; t late.sid 0 6000 1000 800; t self.sid 0 100 300 500; t self.sid 0 600 300 1000
		t hang.sap 0 500 1000 527.8; t hang.nsf 0 500 1000 500
		t two.sid 0 100 1000 440 -2000 -3000
	done
	unset LINES
	is three.sid 'Made up|a test|SID 6581|3|0|3|0'; is digi.sid 'Made up|a test|SID 6581|2|0|3|0'; is b.sap 'Made up|a test|SAP B|2|1|4|63'
	is c.sap 'Made up|a test|SAP C|31|30|4|0'; is r.sap 'Made up|a test|SAP R|1|0|4|65535'; is bank.nsf 'Made up|a test|NSF|1|0|5|0'; is e.nsfe 'Made up|a test|NSF|2|1|5|0'
	is basic.sid 'refused: SID: a BASIC tune, not played'; is mus.sid 'refused: SID: MUS data, not played'
	is vrc6.nsf 'refused: NSF: expansion chip, not played'; is vrc6.nsfe 'refused: NSF: expansion chip, not played'
	is q.sap 'refused: SAP: no such TYPE'; is noinit.sap 'refused: SAP: no INIT or PLAYER'; is text.sap 'refused: SAP: no such TYPE'
	is nothing.sid 'refused: Not a SID, SAP or NSF file'; is junk.nsf 'refused: Not a SID, SAP or NSF file'
	w=$(../fast r.sap e 0); [ "$w" = 180 ] || { echo "FAIL r.sap: over after $w fields, want 180 (its 150th call, 2.99 s)"; bad=1; }
	echo "made: $n checks"
}
bad() { ls | xargs -P ${JOBS:-$(nproc)} -I{} ../asan {} b > ../bad.txt 2>&1 || bad=1; grep -v ': played\|: refused' ../bad.txt | head -40; echo "bad: $(grep -c ': played' ../bad.txt) played, $(grep -c ': refused' ../bad.txt) refused"; }
cut() {
	{ ls; [ -d "$MUS_DIR/tunes" ] && tunes | sed 's/:3$//'; } | xargs -d '\n' -P ${JOBS:-$(nproc)} -I{} ../asan {} c $FUZZ > ../cut.txt 2>&1 || bad=1
	grep -v ' played$' ../cut.txt | head -40; awk '/ played$/ { p += $(NF - 3); a += $(NF - 1) } END { print "cut: " NR " files, " a " copies: " p " played, " a - p " refused" }' ../cut.txt
}
same() {
	[ -f "$MUS_DIR/proto/mos.c" ] || { echo "SKIP same: no MUS_DIR"; return; }
	# the prototype without its high-pass, at the cart's rates, with music.h's gains
	sed 's/dc += (x << 8) - dc >> 9;.*//; s/x -= dc >> 8;//; s/\*out++ = x > 32767.*/*raw++ = mach == C64 ? x * 3 >> 2 : x * 2;/; s/1789772\.5/1789773/; s/^void core_field/static int32_t *raw;\n&/' "$MUS_DIR/proto/mos.c" > ../proto.c
	sed 's/^int main/int bmain/; s/double hz = .*/double hz = CFG->ntsc ? 15700 : 15557;/' "$MUS_DIR/proto/bench.h" > ../bench.h; cp "$MUS_DIR"/proto/{mos6502,sidtab,tab}.h ..
	cat >> ../proto.c <<'C'
int main(int c, char **v)
{
	static uint8_t b[1 << 20]; static int32_t o[312];
	FILE *f = fopen(v[1], "rb");
	cfg.size = fread(b, 1, sizeof b, f), cfg.ntsc = atoi(v[4]) == 262, cfg.song = atoi(v[2]);
	for (unsigned k = 0; k * 512 < cfg.size; k++) memcpy(b_flash + ((k * 2657 + 11) & 8191) * 512, b + k * 512, 512);
	b_run(), f = fopen(v[5], "wb");
	for (int i = 0; i < atoi(v[3]); i++) raw = o, core_field(b_out, atoi(v[4])), fwrite(o, 4, atoi(v[4]), f);
	return fclose(f);
}
C
	gcc -O2 -w -DHOST -I.. ../proto.c -o ../proto -lm || { bad=1; return; }
	cat > ../one.sh <<'S'
f="${1%:3}" s=0; [ "$f" = "$1" ] || s=3; o="$T/$$"
for l in 262 312; do
	../proto "$f" $s 1200 $l "$o.p" 2>/dev/null || { echo "$(basename "$f"): refused by the prototype"; exit; }
	LINES=$l ../fast "$f" p $s 1200 "$o.o" > "$o.t" || { echo "DIFFERS $(basename "$f"): $(cat "$o.t")"; exit; }
	cmp "$o.p" "$o.o" > "$o.c" && echo "same $(basename "$f") $l" || echo "DIFFERS $(basename "$f") $l from line $(($(sed 's/.*byte \([0-9]*\).*/\1/' "$o.c") / 4))"
done
rm -f "$o".*
S
	tunes | xargs -d '\n' -P ${JOBS:-$(nproc)} -I{} bash ../one.sh {} | sort > ../same.txt
	# not these: the prototype loses a drum where a player starts a CIA timer in the cycles it runs out (ours has them all, as libsidplayfp)
	sed -i 's/^DIFFERS \(BMX_Kidz\|Savage\)/better \1/' ../same.txt
	grep -v '^same' ../same.txt; echo "same: $(grep -c ^same ../same.txt) runs of 1,200 fields the same, $(grep -c ^DIFFERS ../same.txt) not"
	grep -q ^DIFFERS ../same.txt && bad=1
}
for p in ${@:-made bad cut same}; do $p; done
exit $bad
