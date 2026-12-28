#!/bin/bash
# The Game Boy core (FW/gb) through tests/cores/run.sh, on the PC and as Cortex-M0+ code:
#   run_gb.sh         all of it: mkgb.py's made-up games against its models; the headers and sizes to refuse; and, when they are in
#                     .superpowers/roms/gb (free, not in the repository), blargg's cpu_instrs and instr_timing, dmg-acid2 and
#                     rtc3test's basic tests (MBC3's clock, running) against their pictures, and mooneye's of MBC1, its multicart,
#                     MBC2 and MBC5 to 2 MB; then the speed gate
#   run_gb.sh gate    the speed gate (design section 8) alone: the worst case, every free game gb_open takes, and the user's in
#                     $GB_DIR (read only), FRAMES of each (600)
# Eight runs at a time. Usage (Linux/WSL), as tests/cores/run.sh
HERE="$(cd "$(dirname "$0")" && pwd)"
export RUN="$HERE/../cores/run.sh" ROMS="$HERE/../../.superpowers/roms/gb" FRAMES=${FRAMES:-600} HERE
T="$(mktemp -d)"; export T; trap 'rm -rf "$T"' EXIT
python3 "$HERE/mkgb.py" "$T" || exit 1
MADE="mbc1 mbc2 mbc3 mbc5 mbc1m mmm01 mmm01x mmm01y huc1 huc3 wisdom wisdomc0 m161 mbc3none"

# one check a line, FUNCTION ARGUMENTS; each prints its own verdict and exits 1 when it failed
run8() { xargs -P 8 -d '\n' -n 1 bash -c 'eval "$1"' _ || bad=1; }

made() {		# NAME host|arm: a made-up game: its pictures, both sides' hashes, the sound, 100 frames and the quit after its lock-up
	local d="$T/$1.$2" shots=() f
	for f in "$T/$1"-*.pgm; do f="${f%.pgm}"; shots+=($((10#${f##*-}))); done
	SCRIPT="1:p=96 $(cat "$T/keys.txt") 100:q=1" SHOTS="${shots[*]}" bash "$RUN" gb $2 "$T/$1.gb" 200 "$d" > "$d.log" 2>&1 || { echo "FAIL $1 $2:"; tail -5 "$d.log"; return 1; }
	for f in "$T/$1"-*.pgm; do
		[ $2 = arm ] || cmp "$f" "$d/${f##*-}" || { echo "FAIL $1: the picture of frame ${f##*-}"; return 1; }
	done
	grep -q "^100 frames, .* sound $(cat "$T/sound.txt")$" "$d.log" || { echo "FAIL $1 $2: $(head -1 "$d.log"), want 100 and sound $(cat "$T/sound.txt")"; return 1; }
	echo "$1 $2: $(head -1 "$d.log"): as they should be"
}
same() {		# NAME: the M0+ code's pictures are the PC's
	cmp <(head -1 "$T/$1.host.log") <(head -1 "$T/$1.arm.log") || { echo "FAIL $1: the M0+ and the PC differ"; return 1; }
}
refused() {		# FILE MESSAGE...
	local f=$1 got; shift
	got="$(bash "$RUN" gb host "$T/$f" 5 2>&1)"
	[ $? = 3 ] && [ "$got" = "refused: $*" ] && echo "$f $got" || { echo "FAIL $f: want \"$*\", got $got"; return 1; }
}
battery() {		# FILE BYTES WHAT: what the game's battery keeps
	local got; got="$(BATTERY=1 bash "$RUN" gb host "$T/$1" 1 2>&1)"
	[ "$got" = "battery $2" ] && echo "$1 $got ${*:3}" || { echo "FAIL $1 ${*:3}: want battery $2, got $got"; return 1; }
}
shown() {		# ROM FRAMES PNG [SCRIPT]: a free test's last picture
	local n=${1##*/}
	SCRIPT="$4" bash "$RUN" gb host "$ROMS/suite/$1" $2 "$T/$n" > "$T/$n.log" 2>&1 || { echo "FAIL $n:"; tail -5 "$T/$n.log"; return 1; }
	local got e=0; got="$(python3 "$HERE/mkgb.py" png "$T/$n"/*.pgm "$ROMS/suite/$3")" || e=1
	[ $e = 0 ] && echo "$n: $got" || echo "FAIL $n: $got"; return $e
}
moon() {		# TEST: mooneye's (https://github.com/Gekkio/mooneye-test-suite): its screen says "Test OK": that picture's sum
	local n=${1##*/}
	SCRIPT= bash "$RUN" gb host "$ROMS/suite/mooneye-test-suite/emulator-only/$1" 400 "$T/$1" > "$T/$n.log" 2>&1 || { echo "FAIL $n:"; tail -5 "$T/$n.log"; return 1; }
	[ "$(tail -c 34560 "$T/$1/00399.pgm" | md5sum | cut -c1-8)" = 4f599adf ] && echo "$1: Test OK" || { echo "FAIL $1"; return 1; }
}
gate() {		# ROM
	local log="$T/gate-${1##*/}.log" e=0
	bash "$RUN" gb arm "$1" $FRAMES > "$log" 2>&1 || e=$?
	[ $e = 3 ] && [[ $1 != "$T"/* ]] && { echo "${1##*/}: $(cat "$log")"; return 0; }		# (the worst case must be taken)
	[ $e = 0 ] || echo "FAIL ${1##*/}: $(head -1 "$log")"
	tail -n +2 "$log"; return $e
}
export -f made same refused battery shown moon gate

bad=0
export BIN="$T/arm"; bash "$RUN" gb arm "$T/worst.gb" 2 > "$T/build.log" 2>&1; grep warning: "$T/build.log" && bad=1		# one build for all
BINA=$BIN
if [ "$1" != gate ]; then
	export BIN="$T/host"; bash "$RUN" gb host "$T/worst.gb" 2 > "$T/build.log" 2>&1; grep warning: "$T/build.log" && bad=1
	run8 < <(
		for n in $MADE; do echo "made $n host"; echo "BIN=$BINA made $n arm"; done
		sed 's/^/refused /' "$T/bad.txt"
		sed "s/(.*/'&'/; s/^/battery /" "$T/battery.txt"
		if [ -d "$ROMS/suite" ]; then
			echo "shown blargg/cpu_instrs/cpu_instrs.gb 3600 blargg/cpu_instrs/cpu_instrs-dmg-cgb.png"
			echo "shown blargg/instr_timing/instr_timing.gb 200 blargg/instr_timing/instr_timing-dmg-cgb.png"
			echo "shown dmg-acid2/dmg-acid2.gb 60 dmg-acid2/dmg-acid2-dmg.png"
			echo "shown rtc3test/rtc3test.gb 1100 rtc3test/rtc3test-basic-tests-dmg.png '60:p=1 66:p=0'"
			( cd "$ROMS/suite/mooneye-test-suite/emulator-only" && ls mbc[125]/*.gb | grep -v -e _32Mb -e _64Mb | sed 's/^/moon /' )
		fi)
	[ -d "$ROMS/suite" ] || echo "SKIP blargg, dmg-acid2, rtc3test and mooneye: no $ROMS/suite"
	for n in $MADE; do same $n || bad=1; done
fi
export BIN=$BINA
[ -d "$ROMS" ] || echo "SKIP the free games: no $ROMS"
[ -d "$GB_DIR" ] || echo "SKIP the user's games: no GB_DIR"
run8 < <({
	printf '%s\n' "$T/worst.gb" "$T/worst-top.gb"
	for d in "$ROMS" "$GB_DIR"; do [ ! -d "$d" ] || find -H "$d" -path "$ROMS/suite" -prune -o -iname '*.gb' -print -o -iname '*.gbc' -print; done
} | sed "s/'/'\\\\''/g; s/.*/gate '&'/")
[ $bad = 0 ] && echo "run_gb.sh: PASS" || echo "run_gb.sh: FAILED"
exit $bad
