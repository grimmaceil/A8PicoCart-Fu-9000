#!/bin/bash
# The core of SPC (FW/spc) on the PC and on a simulated Pico:
#   run_spc.sh [PART ...]		all of them:
#     made		mkspc.py's files: their tones within 1 Hz, at their times, on an NTSC and a PAL Atari; echo, fade, end, texts, the refusals
#     bad		the files that lie: refused or played, under the address and undefined sanitizers, nothing written outside the 64K
#     cut		every file cut at 25, 50, 75 and 99.9%, and FUZZ copies with bytes changed: the same
#     same		beside snes_spc's accurate DSP: every tune of MUS_DIR and the made-up ones, no field's level 0.5 dB off; and MACHINES machines of random bytes,
#				the processor's memory and registers. ALL=1: a line for each
#   run_spc.sh arm [FIELDS [TUNE ...]]	the Pico alone: Cortex-M0+ code at 250 MHz over a flash at 62.5, the cache emptied before each field: a tune's average and
#				  longest field, the stack, the outputs beside the PC's; over 8.6 ms on NTSC (LINES=312: 10.8) fails. Without tunes the study's two, the dice and all of MUS_DIR's
# MUS_DIR: a folder with snes_spc/ (https://github.com/blarggs-audio-libraries/snes_spc, ec8ee2b) and tunes in spc/*/; without it what needs it is SKIPped. No
# tune nor anything made from one goes into the repository. Usage (Linux/WSL); arm-none-eabi-gcc, node: PATH or the maintainer's ~/opt, ~/.local
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$HERE/../.."
FW="$REPO/source/Pico VSCode Project/a8_pico_cart"
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
export ASAN_OPTIONS=detect_leaks=0 T FUZZ=${FUZZ:-40} PYTHONDONTWRITEBYTECODE=1
bad=0
tunes() { ls "$MUS_DIR"/spc/*/*.spc 2>/dev/null; }

build() {		# NAME FLAGS...: the core with its .bss a section of a known name (music.c clears it before an open), and the host
	local o="$T/$1" f; shift; mkdir "$o.d"
	for f in "$FW"/spc/*.c; do gcc -std=gnu11 -g -Wall -Wextra -Werror "$@" -I"$FW" -I"$FW/fatfs" -c -o "$o.d/$(basename "$f" .c).o" "$f" || exit 1; done
	for f in "$o.d"/*.o; do objcopy --rename-section .bss=mu_spc,alloc,load,contents,data "$f"; done
	gcc -std=gnu11 -g -Wall -Wextra -Werror "$@" -I"$FW" -I"$FW/fatfs" -o "$o" "$HERE/spc_host.c" "$o.d"/*.o -lm || exit 1
}

if [ "$1" = arm ]; then
	build fast -O2
	N=${2:-300}; shift 2
	A=arm-none-eabi-; F="-mcpu=cortex-m0plus -mthumb -DNDEBUG -Wall -Wextra -std=gnu11 -ffunction-sections -fdata-sections"
	cat > "$T/ld" <<'LD'
ENTRY(entry)
SECTIONS
{
	/* the overlay, as memmap_custom.ld has it: spc.c whole, with the compiler's switch helpers if it wants them; memcpy and memset are the ROM's */
	. = 0x20000000;
	.text : { KEEP(*(.start)) *spc_host.o(.text* .rodata*) *memcpy*(.text*) *memset*(.text*) . = ALIGN(4); }
	.ov : { __ov = .; *spc.o(.text* .rodata* .data*) . = ALIGN(4); __ov_end = .; }
	.mu (NOLOAD) : { __bss_start__ = .; __mu = .; *spc.o(.bss* COMMON) *spc_open.o(.bss* COMMON) __mu_end = .; }
	.bss (NOLOAD) : { *(.bss* COMMON) }
	_end = .; end = .;
	.flash 0x10200000 : { *(.text* .rodata* .flashcode* .data*) . = ALIGN(4); }
	/DISCARD/ : { *(.ARM.* .comment) }
	ASSERT(_end <= 0x20041000, "over the RAM")
}
LD
	for f in "$FW"/spc/*.c "$HERE/spc_host.c"; do ${A}gcc $F $(case "$f" in */spc.c|*host.c) echo -O2;; *) echo -Os; esac) -I"$FW" -I"$FW/fatfs" -c -o "$T/$(basename "$f" .c).o" "$f" || exit 1; done
	${A}gcc -mcpu=cortex-m0plus -mthumb -nostartfiles --specs=nosys.specs -Wl,--gc-sections,--no-warn-rwx-segments -T "$T/ld" -o "$T/p.elf" "$T"/*.o || exit 1
	${A}nm -nC "$T/p.elf" > "$T/p.sym"; ${A}objcopy -O binary -R .flash "$T/p.elf" "$T/p.bin"; ${A}objcopy -O binary -j .flash "$T/p.elf" "$T/p.fla"
	awk 'function h(s, i, v) { for (v = i = 0; i++ < 8; ) v = v * 16 + index("0123456789abcdef", substr(s, i, 1)) - 1; return v } { a[$3] = h($1) }
		END { printf "spc.c %d bytes of overlay, %d of static variables\n", a["__ov_end"] - a["__ov"], a["__mu_end"] - a["__mu"] }' "$T/p.sym"
	${A}size "$T"/spc_open.o | awk 'NR > 1 { print "flash: " $NF ", " $1 + $2 }' | sed "s|$T/||"
	cat > "$T/sim.mjs" <<'JS'
// adapted from tests/cores/arm.mjs: its cache and its 112 cycles a miss. sim.mjs PROG FIELDS LINES TUNE
import { readFileSync } from 'fs'; import { execFileSync } from 'child_process';
const { RP2040 } = await import(`${process.env.REPO}/tests/sim/vendor/rp2040js/dist/esm/index.js`);
const [, , prog, fields, lines, file] = process.argv, MS = 250e3, MISS = 112;
const mcu = new RP2040(), c = mcu.core0, rom = readFileSync(file), name = file.split('/').pop(), die = (m) => { console.log(`FAIL ${name}: ${m}`); process.exit(1); };
mcu.logger = { debug() {}, info() {}, warn: (n, m) => die(`${n}: ${m}`), error: (n, m) => die(`${n}: ${m}`) };
mcu.sram.set(readFileSync(`${prog}.bin`), 0), mcu.flash.fill(0xA5), mcu.flash.set(readFileSync(`${prog}.fla`), 0x200000);
for (let k = 0; k * 512 < rom.length; k++) mcu.flash.set(rom.subarray(k * 512, k * 512 + 512), 0x400000 + ((k * 2657 + 11) & 4095) * 512);
[rom.length, +fields, +lines].forEach((v, i) => mcu.flashView.setUint32(i * 4, v, true));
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
let sum = 0, misses = 0, code = 0, on = false, t0 = 0, m0 = 0, open = 0, low = 1e9;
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
	else if (code === 2) {
		on = false, ms.push((now() - t0) / MS), miss.push(misses - m0);
		for (let i = 0; i < c.registers[1]; i++) sum = Math.imul(sum ^ mcu.sramView.getInt32(c.registers[0] - 0x20000000 + i * 4, true), 16777619);
	}
	else if (code === 3) break;
	else if (code === 5) { console.log(`${name}: refused: ${text()}`); process.exit(0); }
	else die(`field ${ms.length}: a trap (${code}) at 0x${pc.toString(16)}`);
	code = 0;
}
sum = (sum >>> 0).toString(16).padStart(8, '0');
const mean = (a) => a.reduce((x, y) => x + y, 0) / a.length, most = Math.max(...ms), limit = +lines > 262 ? 10.8 : 8.6;
const same = execFileSync(`${process.env.T}/fast`, [file, 's', fields], { encoding: 'utf8' }).trim() === sum;		// (LINES is the shell's)
console.log(`${most > limit || !same ? 'FAIL ' : ''}${name.padEnd(28)} ${+lines > 262 ? 'PAL ' : 'NTSC'} open ${(open / MS).toFixed(0).padStart(3)} ms; a field ${mean(ms).toFixed(2)}, longest ${most.toFixed(2)} (${ms.indexOf(most)}); misses ${mean(miss).toFixed(0)}, ${Math.max(...miss)}; stack ${spent.sp - low}; ${same ? 'the PC\'s outputs' : 'NOT the PC\'s outputs'}`
	+ (process.env.WHERE ? `\n   ${[...spent].map((v, i) => [v / ms.length / MS, sym[i][1]]).filter((x) => x[0] >= 0.02).sort((a, b) => b[0] - a[0]).slice(0, 14).map((x) => `${x[1]} ${x[0].toFixed(2)}`).join(', ')}` : ''));
process.exit(most > limit || !same ? 1 : 0);
JS
	export REPO N LINES=${LINES:-262}
	[ $# -gt 0 ] || { mkdir "$T/m"; python3 -I "$HERE/mkspc.py" "$T/m"; set -- "$T/m"/{heavy,usual,dice}*.spc $(tunes); }
	printf '%s\n' "$@" | xargs -r -d '\n' -P ${JOBS:-$(nproc)} -I{} node --single-threaded "$T/sim.mjs" "$T/p" "$N" "$LINES" {} || bad=1
	exit $bad
fi

build fast -O2; build asan -O1 -fsanitize=address,undefined -fno-sanitize=shift -fno-sanitize-recover=all
mkdir "$T/m"; python3 -I "$HERE/mkspc.py" "$T/m" || exit 1
cd "$T/m"

made() {
	local n=0 w
	is() { w="$(../fast "$1" i)"; [ "$w" = "$2" ] || { echo "FAIL $1: $w, want $2"; bad=1; }; n=$((n + 1)); }
	t() { ../fast "$1" t "${@:2}" || bad=1; n=$((n + 1)); }		# FILE FROM LEN HZ...
	near() { w=$(../fast "$1" $2 $3); awk "BEGIN { exit !(($w - $4) ^ 2 <= $5 ^ 2) }" || { echo "FAIL $*: $w"; bad=1; }; n=$((n + 1)); }		# FILE WHAT AT WANT WITHIN
	for LINES in 262 312; do export LINES
		t two.spc 100 380 500 1500 -1000; t two.spc 600 380 1000 1500 -500; t two.spc 1100 380 500 1500 -1000; t two.spc 1600 380 1000 1500 -500	# timer 0: 100 ticks a second
		t two.spc 40000 1000 500 1500
		t round.spc 100 1000 700 1100									# what the sum of left and right would lose
		for w in binary digit fifty nobody none odd short; do t $w.spc 100 1000 440 -700; done
	done
	unset LINES
	near echo.spc f 83 -7.4 .3										# 6 rounds of 64 ms later, 7/8 * 127/128 each
	near two.spc f 4074 -6 .3; near two.spc e 0 4375 1; LINES=312 near two.spc e 0 3640 1	# 63 seconds and half of the 10 it fades; 73
	is two.spc 'Made up|a test|SPC|73'; is binary.spc 'Made up|Binary|SPC|133'; is digit.spc 'Made up|a test|SPC|10'; is fifty.spc 'Made up|Binary|SPC|51'
	is nobody.spc 'Made up|A game|SPC|100'; is none.spc '||SPC|0'; is odd.spc 'Thirty-two characters, all of it|a test|SPC|5'
	is cut.spc 'refused: SPC: cut short'; is other.spc 'refused: Not an SPC file'; is empty.spc 'refused: Not an SPC file'
	echo "made: $n checks"
}
bad() { ls | xargs -P ${JOBS:-$(nproc)} -I{} ../asan {} b > ../bad.txt 2>&1 || bad=1; grep -v ': played\|: refused' ../bad.txt | head -40; echo "bad: $(grep -c ': played' ../bad.txt) played, $(grep -c ': refused' ../bad.txt) refused"; }
cut() {
	{ ls; tunes; } | xargs -d '\n' -P ${JOBS:-$(nproc)} -I{} ../asan {} c $FUZZ > ../cut.txt 2>&1 || bad=1
	grep -v ' played$' ../cut.txt | head -40; awk '/ played$/ { p += $(NF - 3); a += $(NF - 1) } END { print "cut: " NR " files, " a " copies: " p " played, " a - p " refused" }' ../cut.txt
}
same() {
	[ -f "$MUS_DIR/snes_spc/snes_spc/SPC_DSP.cpp" ] || { echo "SKIP same: no MUS_DIR"; return; }
	# its DSP with the core's rule for a pair of volumes with two signs: both sides upright, for the voices, the echo and the master
	mkdir ../ref.s; cp "$MUS_DIR"/snes_spc/snes_spc/* ../ref.s
	sed -i 's/(int8_t) VREG(v->regs,voll + ch)/turned( VREG(v->regs,voll), VREG(v->regs,volr), ch )/; s/(int8_t) REG(\([me]\)voll + ch \* 0x10)/turned( REG(\1voll), REG(\1volr), ch )/
		s/^#include "blargg_source.h"/&\nstatic int turned( signed char a, signed char b, int ch ) { int x = ch ? b : a; return (a ^ b) < 0 \&\& x < 0 ? -x : x; }/' ../ref.s/SPC_DSP.cpp
	[ "$(grep -c turned ../ref.s/SPC_DSP.cpp)" = 4 ] || { echo "FAIL same: another snes_spc"; bad=1; return; }
	gcc -std=gnu11 -O2 -DREF -Wall -Wextra -I"$FW" -I"$FW/fatfs" -c -o ../fast.d/host.o "$HERE/spc_host.c" &&
	g++ -O1 -fwrapv -w -DNDEBUG -DSPC_DISABLE_TEMPO=1 -DSPC_NO_COPY_STATE_FUNCS=1 -I../ref.s -o ../ref "$HERE/spc_ref.cpp" ../ref.s/SPC_DSP.cpp ../ref.s/SNES_SPC_misc.cpp ../fast.d/*.o -lm || { bad=1; return; }
	for LINES in 262 312; do { ls {two,round,echo,heavy,usual,dice}*.spc; tunes; } | LINES=$LINES xargs -d '\n' -P ${JOBS:-$(nproc)} -I{} ../ref {} r ${FIELDS:-3600}; done > ../same.txt 2>&1 || bad=1
	sort ../same.txt | { [ "$ALL" ] && cat || grep FAIL; }
	awk '!/^FAIL/ { n++; for (i = 1; i < NF; i++) if ($i == "average,") { v = $(i + 1); if (v < 0) v = -v; if (v > w) w = v } } END { printf "same: %d runs within 0.5 dB, the farthest field %.2f; %d not\n", n, w, NR - n }' ../same.txt
	../ref - x 1 ${MACHINES:-4000} || bad=1
}
for p in ${@:-made bad cut same}; do $p; done
exit $bad
