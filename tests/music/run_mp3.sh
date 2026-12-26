#!/bin/bash
# The MP3 core (FW/mp3) on the PC and on a simulated Pico:
#   run_mp3.sh [PART ...]		all of them:
#     tags		mkmp3.py's files: the texts, big tags and two of them, cuts, junk and joined files: silence for those, then the tune, to its end
#     bad		the files that lie: refused or played, under the address and undefined sanitizers
#     cut		every made file cut at 25, 50, 75 and 99.9%, and FUZZ copies with bytes changed: the same
#     vec		beside minimp3's own float output, low-passed where the core's lines end, made mono and brought to the Atari's rate: minimp3's Layer III vectors,
#				files of thrown contents (every table, block, rate and way of stereo), LAME's. No 65 ms with a difference over -60 dB (a full sine 0). ALL=1: a line for each
#   run_mp3.sh arm [FIELDS [TUNE ...]]	the Pico alone: Cortex-M0+ code at 250 MHz over a flash at 62.5, the cache emptied before each field: a tune's average and
#				  longest field, the stack, the outputs beside the PC's; over 8.6 ms on NTSC (LINES=312: 10.8) fails. Without tunes some of all of them
# MUS_DIR: a folder with mp3/minimp3 (https://github.com/lieff/minimp3, 43ca0d8) and mp3/lame (mkmp3.py's with an ffmpeg); without it what needs it is
# SKIPped. No MP3 nor anything made from one goes into the repository. Usage (Linux/WSL); arm-none-eabi-gcc, node: PATH or the maintainer's ~/opt, ~/.local
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$HERE/../.."
FW="$REPO/source/Pico VSCode Project/a8_pico_cart"
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
export ASAN_OPTIONS=detect_leaks=0 T FUZZ=${FUZZ:-40} PYTHONDONTWRITEBYTECODE=1
bad=0; P=$(nproc); P=$((P > 40 ? 40 : P)); MINI="$MUS_DIR/mp3/minimp3"
vectors() { ls "$MINI"/vectors/{l3-*,M2L3_*,ILL2_layer3}.bit 2>/dev/null | grep -v 'nonstandard\|free'; }

build() {		# NAME FLAGS...
	gcc -std=gnu11 -g -Wall -Wextra -Werror -Wno-unused-function "${@:2}" -I"$FW" -I"$FW/fatfs" -I"$MINI" -o "$T/$1" "$HERE/mp3_host.c" "$FW"/mp3/*.c -lm || exit 1
}
mkdir "$T/m"; python3 -I "$HERE/mkmp3.py" "$T/m" || exit 1

if [ "$1" = arm ]; then
	build fast -O2
	N=${2:-300}; shift 2
	A=arm-none-eabi-; F="-mcpu=cortex-m0plus -mthumb -DNDEBUG -Wall -Wextra -std=gnu11 -ffunction-sections -fdata-sections"
	cat > "$T/ld" <<'LD'
ENTRY(entry)
SECTIONS
{
	/* the overlay, as memmap_custom.ld has it: mp3.c whole; memcpy and memset are the ROM's, memmove and the divide in RAM too */
	. = 0x20000000;
	.text : { KEEP(*(.start)) *mp3_host.o(.text* .rodata*) *memcpy*(.text*) *memset*(.text*) *memmove*(.text*) *libgcc.a:*(.text*) . = ALIGN(4); }
	.ov : { __ov = .; *mp3.o(.text* .rodata* .data*) . = ALIGN(4); __ov_end = .; }
	.mu (NOLOAD) : { __bss_start__ = .; __mu = .; *mp3.o(.bss* COMMON) *mp3_open.o(.bss* COMMON) __mu_end = .; }
	.bss (NOLOAD) : { *(.bss* COMMON) }
	_end = .; end = .;
	.flash 0x10200000 : { *(.text* .rodata* .data*) . = ALIGN(4); }
	/DISCARD/ : { *(.ARM.* .comment) }
	ASSERT(_end <= 0x20041000, "over the RAM")
}
LD
	for f in "$FW"/mp3/*.c "$HERE/mp3_host.c"; do ${A}gcc $F $(case "$f" in */mp3.c|*host.c) echo -O2;; *) echo -Os; esac) -I"$FW" -I"$FW/fatfs" -c -o "$T/$(basename "$f" .c).o" "$f" || exit 1; done
	${A}gcc -mcpu=cortex-m0plus -mthumb -nostartfiles --specs=nosys.specs -Wl,--gc-sections,--no-warn-rwx-segments -T "$T/ld" -o "$T/p.elf" "$T"/*.o || exit 1
	${A}nm -nC "$T/p.elf" > "$T/p.sym"; ${A}objcopy -O binary -R .flash "$T/p.elf" "$T/p.bin"; ${A}objcopy -O binary -j .flash "$T/p.elf" "$T/p.fla"
	awk 'function h(s, i, v) { for (v = i = 0; i++ < 8; ) v = v * 16 + index("0123456789abcdef", substr(s, i, 1)) - 1; return v } { a[$3] = h($1) }
		END { printf "mp3.c %d bytes of overlay, %d of static variables\n", a["__ov_end"] - a["__ov"], a["__mu_end"] - a["__mu"] }' "$T/p.sym"
	${A}size "$T"/mp3_open.o | awk 'NR > 1 { print "flash: " $NF ", " $1 + $2 }' | sed "s|$T/||"
	[ "$FUNCS" ] && ${A}nm -S --size-sort "$T/mp3.o" | awk '{ print $4, ("0x" $2) + 0, $2 }'
	cat > "$T/sim.mjs" <<'JS'
// adapted from tests/cores/arm.mjs: its cache and its 112 cycles a miss. sim.mjs PROG FIELDS LINES TUNE
import { readFileSync } from 'fs'; import { execFileSync } from 'child_process';
const { RP2040 } = await import(`${process.env.REPO}/tests/sim/vendor/rp2040js/dist/esm/index.js`);
const [, , prog, fields, lines, file] = process.argv, MS = 250e3, MISS = 112;
const mcu = new RP2040(), c = mcu.core0, rom = readFileSync(file).subarray(0, 2 << 20), name = file.split('/').pop(), die = (m) => { console.log(`FAIL ${name}: ${m}`); process.exit(1); };
mcu.logger = { debug() {}, info() {}, warn: (n, m) => die(`${n}: ${m}`), error: (n, m) => die(`${n}: ${m}`) };
mcu.sram.set(readFileSync(`${prog}.bin`), 0), mcu.flash.fill(0xA5), mcu.flash.set(readFileSync(`${prog}.fla`), 0x200000);
for (let k = 0; k * 512 < rom.length; k++) mcu.flash.set(rom.subarray(k * 512, k * 512 + 512), 0x400000 + ((k * 2657 + 11) & 4095) * 512);
[rom.length, +fields, +lines].forEach((v, i) => mcu.flashView.setUint32(i * 4, v, true));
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
	else if (code === 5) { console.log(`${name}: refused after ${(now() / MS).toFixed(0)} ms: ${text()}`); process.exit(0); }
	else die(`field ${ms.length}: a trap (${code}) at 0x${pc.toString(16)}`);
	code = 0;
}
sum = (sum >>> 0).toString(16).padStart(8, '0');
const mean = (a) => a.reduce((x, y) => x + y, 0) / a.length, most = Math.max(...ms), limit = +lines > 262 ? 10.8 : 8.6;
const same = execFileSync(`${process.env.T}/fast`, [file, 's', fields], { encoding: 'utf8' }).trim() === sum;		// (LINES is the shell's)
console.log(`${most > limit || !same ? 'FAIL ' : ''}${name.padEnd(28)} ${+lines > 262 ? 'PAL ' : 'NTSC'} open ${(open / MS).toFixed(0).padStart(3)} ms; a field ${mean(ms).toFixed(2)}, longest ${most.toFixed(2)} (${ms.indexOf(most)}); misses ${mean(miss).toFixed(0)}, ${Math.max(...miss)}; stack ${spent.sp - low}; ${same ? 'the PC\'s outputs' : 'NOT the PC\'s outputs'}`
	+ (process.env.WHERE ? `\n   ${[...spent].map((v, i) => [v / ms.length / MS, sym[i][1]]).filter((x) => x[0] >= 0.005).sort((a, b) => b[0] - a[0]).slice(0, 14).map((x) => `${x[1]} ${x[0].toFixed(3)}`).join(', ')}` : ''));
process.exit(most > limit || !same ? 1 : 0);
JS
	export REPO N LINES=${LINES:-262}
	[ $# -gt 0 ] || set -- "$T/m"/{dice_*,gap_junk,gap_heads,gap_late,tag_big,tag_vbr,tag_long}.mp3 $(ls "$MUS_DIR"/mp3/lame/{*_128,*_192,*_320,low_*,*_v0,*_8}.mp3 2>/dev/null | sort -u)
	printf '%s\n' "$@" | xargs -r -d '\n' -P $P -I{} node --single-threaded "$T/sim.mjs" "$T/p" "$N" "$LINES" {} || bad=1
	exit $bad
fi

build asan -O1 -fsanitize=address,undefined -fno-sanitize=shift -fno-sanitize-recover=all; build fast -O2
cd "$T/m"

tags() {
	local n=0 w level
	is() { w="$(../fast "$1.mp3" i)"; [ "$w" = "$2" ] || { echo "FAIL $1: $w, want $2"; bad=1; }; n=$((n + 1)); }
	near() { w=$(../fast "$1.mp3" $2 $3 $4); awk "BEGIN { exit !(($w - ($5)) ^ 2 <= $6 ^ 2) }" || { echo "FAIL $*: $w"; bad=1; }; n=$((n + 1)); }		# FILE WHAT FROM LEN WANT WITHIN
	is tag_big 'A title|An author|MP3 128 kbit'; is tag_two 'The first|Its author|MP3 128 kbit'; is tag_utf16 "Fur Elise's|Dvorak - ??|MP3 128 kbit"; is tag_utf8 'Lodz ? x|Angstrom|MP3 128 kbit'
	is tag_22 'Cafe|Long Long Long Long Long Long Long Long|MP3 128 kbit'; is tag_zero 'Pi||MP3 128 kbit'; is tag_ext 'Ext||MP3 128 kbit'; is tag_old 'Old a|Someone                       |MP3 128 kbit'
	is tag_none '||MP3 320 kbit'; is tag_vbr '||MP3 VBR'; is tag_long '||MP3 32 kbit'; is gap_big '||MP3 320 kbit'; is gap_joined '||MP3 128 kbit'
	for w in empty:Not\ an\ MP3\ file 1:Not\ an\ MP3\ file text:Not\ an\ MP3\ file ff:MP3:\ not\ Layer\ III layer1:MP3:\ not\ Layer\ III layer2:MP3:\ not\ Layer\ III free:MP3:\ free\ format; do is bad_${w%%:*} "refused: ${w#*:}"; done
	for LINES in 262 312; do export LINES
		f() { awk "BEGIN { print ($1) * (${LINES} > 262 ? 15557 : 15700) / $LINES }"; }		# seconds in fields
		near tag_big e '' '' $(f '200 * 1152 / 44100') 1; near tag_vbr e '' '' $(f '400 * 1152 / 44100') 1; near gap_none e '' '' $(f '400 * 1152 / 44100') 1; near gap_cut e '' '' $(f '299 * 1152 / 44100') 2
		near gap_joined e '' '' $(f '200 * 1152 / 44100 + 200 * 576 / 22050') 2
		near gap_big l 100000 2000 $(../fast gap_big.mp3 l 1000 2000) .5; near gap_junk e '' '' $(f '(400 * 1152 + 60000 / 4096 * 576) / 44100') 2		# (junk: 4,096 bytes a granule)
	done
	unset LINES
	level=$(../fast gap_none.mp3 l 1000 2000)			# the tune, at its loudness: at once, and behind a cut, junk, another tag (at 22 kHz all its lines are heard: 3 dB more)
	for w in tag_big:0:2000 gap_none:8000:2000 gap_late:0:2000 gap_cut:200:2000 gap_joined:1000:2000 gap_junk:2000:500 gap_heads:6000:2000 gap_junk:4500:500 gap_junk:8500:1500; do near ${w%%:*} l $(tr : ' ' <<< ${w#*:}) $level .5; done
	near gap_joined l 5500 2000 $level+3 .5
	echo "tags: $n checks"
}
bad() {
	{ ls; ls "$MINI"/vectors/*.bit "$MINI"/vectors/fuzz/* 2>/dev/null; } | xargs -P $P -I{} ../asan {} b > ../bad.txt 2>&1 || bad=1
	grep -v ': played\|: refused' ../bad.txt | head -40; echo "bad: $(grep -c ': played' ../bad.txt) played, $(grep -c ': refused' ../bad.txt) refused"
}
cut() {
	{ ls | grep -v gap_big; vectors; } | xargs -d '\n' -P $P -I{} ../asan {} c $FUZZ > ../cut.txt 2>&1 || bad=1
	grep -v ' played$' ../cut.txt | head -40; awk '/ played$/ { n++; p += $(NF - 3); a += $(NF - 1) } END { print "cut: " n " files, " a " copies: " p " played, " a - p " refused" }' ../cut.txt
}
vec() {
	[ -f "$MINI/minimp3.h" ] || { echo "SKIP vec: no MUS_DIR"; return; }
	build ref -O2 -DREF
	{ for LINES in 262 312; do { vectors; ls dice_*.mp3 gap_big.mp3 "$MUS_DIR"/mp3/lame/*.mp3; } | LINES=$LINES xargs -d '\n' -P $P -I{} ../ref {} r; done; } > ../vec.txt 2>&1 || bad=1
	sort ../vec.txt | { [ "$ALL" ] && cat || grep FAIL; } | head -${MOST:-400}
	awk '!/^FAIL/ { n++; for (i = 1; i < NF; i++) if ($i == "ms") { if (!w || $(i + 1) > w) { w = $(i + 1); f = $1 } } } END { printf "vec: %d runs, the largest difference in 65 ms %.1f dB (%s); %d not\n", n, w, f, NR - n }' ../vec.txt
}
for p in ${@:-tags bad cut vec}; do $p; done
exit $bad
