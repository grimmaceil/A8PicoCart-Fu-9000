#!/bin/bash
# The core of GBS (FW/gbs) on the PC and on a simulated Pico, as run_mos.sh has it for the 6502's:
#   run_gbs.sh [PART ...]		all of them:
#     made		mkgbs.py's files: their tones within 1 Hz, at their times, on an NTSC and a PAL Atari; texts, songs; the refusals
#     bad		the files whose headers lie: refused or played, under the address and undefined sanitizers, nothing written outside the 64K
#     cut		every file cut at 25, 50 and 75%, and FUZZ copies with bytes changed: the same
#     same		MUS_DIR's tunes that have a NAME.log beside them, "CALL REGISTER VALUE ..." a line (hex) from the first play call on, as another player or the
#				  game itself wrote it: the core writes the same to the sound registers, call by call, over 3,300 fields
#   run_gbs.sh arm [FIELDS [TUNE[:SONG] ...]]	the Pico alone: Cortex-M0+ code at 250 MHz over a flash at 62.5, the cache emptied before each field (run_mos.sh's
#				  simulator): a tune's average and longest field, the stack; over 6.5 ms on NTSC (LINES=312: 8.6) fails. Without tunes all of MUS_DIR's
# MUS_DIR: a folder with gbs/, real tunes; without it what needs it is SKIPped. No tune nor anything made from one goes into the repository.
# Usage (Linux/WSL); arm-none-eabi-gcc, node: PATH or the maintainer's ~/opt, ~/.local
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$HERE/../.."
FW="$REPO/source/Pico VSCode Project/a8_pico_cart"
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
export ASAN_OPTIONS=detect_leaks=0 T FUZZ=${FUZZ:-6} JOBS=${JOBS:-$(nproc)} PYTHONDONTWRITEBYTECODE=1
bad=0
tunes() { ls "$MUS_DIR"/gbs/*.gbs 2>/dev/null; }

if [ "$1" = arm ]; then
	N=${2:-300}; shift 2
	A=arm-none-eabi-; F="-mcpu=cortex-m0plus -mthumb -DNDEBUG -Wall -Wextra -std=gnu11 -ffunction-sections -fdata-sections"
	if [ ! -e "$ARM/p.bin" ]; then		# ARM: a folder that keeps the program (a machine without the compiler)
		O="${ARM:-$T}"; mkdir -p "$O"
		# run_mos.sh's memory: the overlay as memmap_custom.ld has it, the rest of the core and mu_read in flash
		sed -n "/<<'LD'/,/^LD\$/p" "$HERE/run_mos.sh" | sed '1d; $d; s/\*mos_host/*gbs_host/g; s/\*mos\.o/*gbs.o/; s/ \*mos\*\.o(EXCLUDE_FILE.*COMMON) __mu_end/ *gbs.o(.bss* COMMON) *gbs_open.o(.bss* COMMON) __mu_end/' > "$O/ld"
		for f in "$FW"/gbs/*.c "$HERE/gbs_host.c"; do ${A}gcc $F $(case "$f" in *open.c) echo -Os;; *) echo -O2; esac) -I"$FW" -I"$FW/fatfs" -c -o "$O/$(basename "$f" .c).o" "$f" || exit 1; done
		${A}gcc -mcpu=cortex-m0plus -mthumb -nostartfiles --specs=nosys.specs -Wl,--gc-sections,--no-warn-rwx-segments -T "$O/ld" -o "$O/p.elf" "$O"/*.o || exit 1
		${A}nm -nC "$O/p.elf" > "$O/p.sym"; ${A}objcopy -O binary -R .flash "$O/p.elf" "$O/p.bin"; ${A}objcopy -O binary -j .flash "$O/p.elf" "$O/p.fla"
		awk 'function h(s, i, v) { for (v = i = 0; i++ < 8; ) v = v * 16 + index("0123456789abcdef", substr(s, i, 1)) - 1; return v } { a[$3] = h($1) }
			END { printf "gbs.c %d bytes of overlay, %d of static variables\n", a["__ov_end"] - a["__ov"], a["__mu_end"] - a["__mu"] }' "$O/p.sym"
		${A}size "$O/gbs_open.o" | awk 'NR > 1 { print "gbs_open.c in flash: " $1 + $2 }'
	fi
	sed -n "/<<'JS'/,/^JS\$/p" "$HERE/run_mos.sh" | sed '1d; $d; s/10\.8 : 8\.6/8.6 : 6.5/' > "$T/sim.mjs"
	export REPO N LINES=${LINES:-262} P="${ARM:-$T}/p"
	{ if [ $# -gt 0 ]; then printf '%s\n' "$@"; elif [ "$(tunes)" ]; then tunes; else echo "SKIP arm: no MUS_DIR" >&2; fi; } | xargs -r -d '\n' -P $JOBS -I{} node --single-threaded "$T/sim.mjs" "$P" "$N" "$LINES" {} || bad=1
	exit $bad
fi

build() {		# NAME FLAGS...: the core with its .bss a section of a known name (music.c clears it before an open), and the host
	local o="$T/$1" f; shift; mkdir "$o.d"
	for f in "$FW"/gbs/*.c; do gcc -std=gnu11 -g -Wall -Wextra -Werror "$@" -I"$FW" -I"$FW/fatfs" -c -o "$o.d/$(basename "$f" .c).o" "$f" || exit 1; done
	for f in "$o.d"/*.o; do objcopy --rename-section .bss=mu_mos,alloc,load,contents,data "$f"; done
	gcc -std=gnu11 -g -Wall -Wextra -Werror "$@" -I"$FW" -I"$FW/fatfs" -o "$o" "$HERE/gbs_host.c" "$o.d"/*.o -lm || exit 1
}
build asan -O1 -fsanitize=address,undefined -fno-sanitize=shift,alignment,pointer-overflow -fno-sanitize-recover=all & build fast -O2; wait $! || exit 1
mkdir "$T/m"; python3 -I "$HERE/mkgbs.py" "$T/m" || exit 1
cd "$T/m"

made() {
	local n=0 w k
	is() { w="$(../fast "$1.gbs" i)"; [ "$w" = "$2" ] || { echo "FAIL $1: $w, want $2"; bad=1; }; n=$((n + 1)); }
	t() { echo "$LINES $1.gbs t ${*:2}"; }		# FILE SONG FROM LEN HZ...
	for LINES in 262 312; do
		t four 0 100 1000 439.8 1000.5 1771.2; t four 2 100 1000 516.0; t four 3 100 1000 299.9 -1000 -3000 -5000
		t four 1 20 460 500.3; t four 1 520 460 1000.5; t four 1 10070 460 500.3; t four 1 10560 460 1000.5			# 59.73 calls a second
		for k in timer own color; do t $k 0 20 460 500.3; t $k 0 520 460 1000.5; t $k 0 10040 440 500.3; t $k 0 10540 440 1000.5; done		# 99.9; 199.8, 100 to a note
		for k in 0 1 2 3; do t bank$k 0 520 400 700.9; t bank$k 0 1020 400 897.8; t bank$k 0 1520 400 1101.4; t bank$k 0 2020 400 1297.7; t bank$k 0 2530 400 500.3; done
		t rst 0 100 500 601.2; t hang 0 600 500 439.8 -800; t lcd 0 100 500 439.8 799.2; t late 0 6000 1000 799.2; t self 0 100 300 500.3; t self 0 600 300 1000.5; t three 0 1000 500 601.2; t pool 0 1500 500 601.2; t big 0 100 500 601.2; t under 0 100 500 601.2
		t quick 0 20 460 500.3; t quick 0 520 460 1000.5; t quick 0 10020 460 500.3; t quick 0 10520 460 1000.5
		for k in slow often each thrash; do t $k 0 100 1000 439.8; done
	done > ../made.txt
	xargs -P $JOBS -L 1 sh -c 'LINES=$0 exec ../fast "$@"' < ../made.txt || bad=1
	n=$(wc -l < ../made.txt); unset LINES
	is four 'Made up|a test|Game Boy|4|1|4|0'; is bare '|a test|Game Boy|1|0|4|0'; is long 'A name of thirty-two characters.|a test|Game Boy|1|0|4|0'
	is lie0 'Made up|a test|Game Boy|1|0|4|0'; is lie3 'Made up|a test|Game Boy|255|254|4|0'
	is low 'refused: GBS: bad load address'; is ram 'refused: GBS: bad load address'; is short 'refused: GBS: cut short'; is nothing 'refused: GBS: cut short'
	is v2 'refused: GBS: not a GBS file'; is junk 'refused: GBS: not a GBS file'
	echo "made: $n checks"
}
bad() { ls | xargs -P $JOBS -I{} ../asan {} b > ../bad.txt 2>&1 || bad=1; grep -v ': played\|: refused' ../bad.txt | head -40; echo "bad: $(grep -c ': played' ../bad.txt) played, $(grep -c ': refused' ../bad.txt) refused"; }
cut() {
	{ ls; tunes; } | xargs -d '\n' -P $JOBS -I{} ../asan {} c $FUZZ > ../cut.txt 2>&1 || bad=1
	grep -v ' played$' ../cut.txt | head -40; awk '/ played$/ { p += $(NF - 3); a += $(NF - 1) } END { print "cut: " NR " files, " a " copies: " p " played, " a - p " refused" }' ../cut.txt
}
same() {
	[ "$(tunes)" ] || { echo "SKIP same: no MUS_DIR"; return; }
	# a copy of the core that says what it writes
	mkdir ../log; cp -r "$FW"/{gb,gbs,mos,fatfs} "$FW"/*.h ../log/
	sed -i '1i #include <stdio.h>\nstatic int calls;' ../log/gbs/gbs.c; sed -i 's/^\taudio_init(/\tputs("song"), calls = 0, &/' ../log/gbs/gbs.c
	sed -i 's/^\t\taudio_write(.*/\t\t{ if (calls) printf("%d %02X %02X\\n", calls, r, v); & }/; s/gb->halt = false, gb->due += /calls++, &/' ../log/gbs/gbs_mem.h
	FW="$T/log" build logger -O2
	cat > ../one.sh <<'S'
f="$1" n="$(basename "$1" .gbs)"; [ -e "${f%.gbs}.log" ] || exit 0
awk '{ print $1, $2, $3 }' "${f%.gbs}.log" > "$T/$n.a"; ../logger "$f" p 0 3300 /dev/null > "$T/$n.b"
awk -v n="$n" 'NR == FNR { a[NR] = $0; na = NR; la = $1; next } /^song/ { nb = 0; next } NF == 3 && $2 ~ /^[0-9A-F][0-9A-F]$/ { b[++nb] = $0; lb = $1 } END { # (the host starts a song twice)
	 l = la < lb ? la : lb	# (the last call of each may be cut)
	if (l < 100) { print "DIFFERS " n ": " l + 0 " calls"; exit }
	for (i = 1; i <= na || i <= nb; i++) { split(a[i], x, " "); split(b[i], y, " "); if (x[1] >= l && y[1] >= l) break; if (a[i] != b[i]) { print "DIFFERS " n " in call " y[1] ": " b[i] ", want " a[i]; exit } } print "same " n " " l - 1 " calls " i - 1 " writes" }' "$T/$n.a" "$T/$n.b"
S
	tunes | xargs -d '\n' -P $JOBS -I{} bash ../one.sh {} | sort > ../same.txt
	grep -v '^same' ../same.txt; awk '/^same/ { n++; c += $3; w += $5 } END { print "same: " n + 0 " tunes, " c + 0 " calls, " w + 0 " writes to the sound registers the same, " NR - n " not" }' ../same.txt
	[ "$(grep -c ^same ../same.txt)" = "$(ls "$MUS_DIR"/gbs/*.log | wc -l)" ] || bad=1
}
# all at once, what they say one after the other
for p in ${@:-made bad cut same}; do (bad=0; $p; exit $bad) > ../$p.out 2>&1 & j+=($!); done
k=0; for p in ${@:-made bad cut same}; do wait ${j[k++]} || bad=1; cat ../$p.out; done
exit $bad
