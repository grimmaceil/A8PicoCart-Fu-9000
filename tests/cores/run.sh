#!/bin/bash
# The Game Boy's and the 2600's cores outside the cart: the firmware's own files with cvideo.c, a ROM's sectors scattered behind a list.
#   run.sh gb|vcs host ROM [FRAMES] [OUTDIR]   on the PC, the address sanitizer on: the frame rules (host.c), the hashes of all
#                        pictures and all sound; in OUTDIR host.txt (frame, both hashes so far, sound lines) and frames as pictures
#                        (Game Boy PGM, 2600 PPM: host.c, picture). Exits 0; 1 a rule broken; 3 the file is refused, with its message
#   run.sh gb|vcs arm ROM [FRAMES] [OUTDIR]    for the Cortex-M0+ in rp2040js: the same checks and hashes, and THE SPEED GATE
#                        (arm.mjs), exits 1 when it fails; in OUTDIR arm.txt (frame, both hashes so far, ms, misses)
#   run.sh self          the harness's own test, with the core in host.c (DUMMY)
# FRAMES: 600. From the environment:
#   SCRIPT  the inputs, "FRAME:WHAT=HEX ...", set for that frame (from 1) on: WHAT 0-9 cv.raw's (0 PORTA, 1 2 TRIG0-1, 3 CONSOL, 4 SKSTAT,
#           5 KBCODE, 6-9 POT0-3), p cv.pad, k cv.key (that frame only), q quit before it, r random play from the next on (1, 0 off). Default
#           "1:r=1"; "" none: every input up
#   SHOTS   the frames to write, "10 20" (default: the last)
#   MACH    the Atari, VID_M_* in hex: 4 (default) NTSC, 1 PAL ANTIC and GTIA, 0 and 5 the mixed ones
#   CORE    the core's files, a:b:c, in place of the firmware's
#   BIN     keep the built program here and use it again while it is there (many ROMs, one build)
# Usage (Linux/WSL); arm needs arm-none-eabi-gcc and node on PATH or in the maintainer's ~/opt/arm-gnu, ~/.local
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"

if [ "$1" = self ]; then
	T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
	export CORE="$T/dummy.c" SCRIPT SHOTS MACH BIN
	printf '#define DUMMY\n#include "%s/host.c"\n' "$HERE" > "$CORE"
	node "$HERE/arm.mjs" self
	# made-up ROMs: 8K (all of it in the cache after a frame), 64K (every word a miss again), 12K (the dummy refuses it)
	python3 -c '
import random, sys
random.seed(1)
for k in (8, 64, 12): open("%s/%d.rom" % (sys.argv[1], k), "wb").write(random.randbytes(k * 1024))' "$T"
	n=0
	is() {		# is WANTED-EXIT WANTED-TEXT gb|vcs host|arm ROM ...: a run ends as it should, built without a warning
		local want=$1 text=$2 got=0; shift 2
		bash "$0" "$@" > "$T/log" 2>&1 || got=$?
		[ "$got" = "$want" ] && grep -qE -- "$text" "$T/log" && ! grep -q warning: "$T/log" || { echo "FAIL run.sh $* (SCRIPT=$SCRIPT): exit $got, want $want and \"$text\":"; tail -25 "$T/log"; exit 1; }
		n=$((n + 1))
	}
	for M in gb vcs; do
		mkdir -p "$T/$M"
		words=2160; [ $M = gb ] || words=2240		# the words of a picture: 216 or 224 rows of 40 bytes, a row's less for row 20's
		words=$((words - 10))
		for k in 8 64; do
			SCRIPT="3:0=5B 3:1=0 3:7=64 3:p=C9 3:k=17 5:3=6 9:0=FF" SHOTS="0 3 4 5 9 11"
			BIN="$T/$M.host" is 0 "^12 frames, pictures" $M host "$T/$k.rom" 12 "$T/$M"; grep "^12 frames" "$T/log" > "$T/host"
			BIN="$T/$M.arm" is 0 "misses a frame: mean $((k == 64 ? words : 0)), most $((k == 64 ? words : 0))$" $M arm "$T/$k.rom" 12 "$T/$M"
			grep -qxF "$(cat "$T/host")" "$T/log" && cmp <(cut -d' ' -f1-3 "$T/$M/host.txt") <(cut -d' ' -f1-3 "$T/$M/arm.txt") \
				|| { echo "FAIL $M: the M0+ and the PC differ: $(cat "$T/host") / $(head -1 "$T/log")"; exit 1; }
			python3 - "$T" $M $k "$HERE/../../tools/a8video/ntsc.act" <<'PY'
# the written frames against the ROM and the script, from host.c's DUMMY words alone
import sys
t, m, k, act = sys.argv[1:]
rom, act, y0, ny = open(f'{t}/{k}.rom', 'rb').read(), open(act, 'rb').read(), 8 if m == 'vcs' else 12, 224 if m == 'vcs' else 216
at = lambda n, y: [rom[((n << 14) + y * 40 + x) % len(rom)] for x in range(40)]
for n in (0, 3, 4, 5, 9, 11):
    raw = [0xFF if n < 3 or n >= 9 else 0x5B, int(n < 3), 1, 7 if n < 5 else 6, 0xFF, 0xFF, 228, 228 if n < 3 else 100, 228, 228]
    top = raw + [0 if n < 3 else 0xC9, 0x17 if n == 3 else 0xFF, 0x84 if n else 0]
    want = b''
    for y in range(y0, y0 + ny):
        b = [0xA5] * 40 if y == 20 else at(n, y)
        if y == y0:
            b[:13] = top
        code = [b[x >> 2] >> (6 - 2 * (x & 3)) & 3 for x in range(160)]
        if m == 'gb':
            want += bytes((0, 4, 10, 14)[c] for c in code)
        else:
            col = [0] * 4 if y == 20 else [v & 0xFE for v in at(n, y)[:4]]
            for c in code:
                v = col[c]
                want += bytes((act[3 * v] & 0xF0 | v >> 4, act[3 * v + 1] & 0xF0 | v & 15, act[3 * v + 2]))
    f = open(f'{t}/{m}/{n:05d}.{"pgm" if m == "gb" else "ppm"}', 'rb').read()
    head = b'P5\n160 %d\n14\n' % ny if m == 'gb' else b'P6\n160 %d\n255\n' % ny
    if f != head + want:
        i = next((i for i, (a, b) in enumerate(zip(f, head + want)) if a != b), -1)
        sys.exit(f'FAIL {m} {k}K: frame {n} as a picture: byte {i} of {len(f)} (want {len(head + want)})')
PY
			mv "$T/$M/arm.txt" "$T/$M/$k.txt"; n=$((n + 1))
		done
		# the two runs differ by the 64K's misses alone: 112 cycles each at 250 MHz
		paste -d' ' "$T/$M/8.txt" "$T/$M/64.txt" | awk 'NR > 1 { d = $9 - $4 - $10 * 112 / 250e3; if (d * d > 4e-6) { print "FAIL frame " $1 ": " $4 " ms, with " $10 " misses " $9; e = 1 } } END { exit e + (NR != 12) }' || exit 1
		SCRIPT= MACH=1 BIN="$T/$M.arm" is 0 "^4 frames" $M arm "$T/8.rom" 4
		SCRIPT="7:q=1" BIN="$T/$M.host" is 0 "^7 frames" $M host "$T/8.rom" 12
		SCRIPT="7:q=1" BIN="$T/$M.arm" is 0 "^7 frames" $M arm "$T/8.rom" 12
		# POT3 (0.2 ms a count under $E4): one frame of 25 ms, then a run of 17
		SCRIPT="10:9=6D 11:9=E4" BIN="$T/$M.arm" is 0 "slowest 2[4-6].*frame 10" $M arm "$T/8.rom" 40
		SCRIPT="10:9=94" BIN="$T/$M.arm" is 1 "late fields [1-9].*FAIL" $M arm "$T/8.rom" 40
		# the rules: each broken by a key, or by the file
		for w in host arm; do
			export BIN="$T/$M.$w"
			SCRIPT= is 3 "^refused: Not a power of 2$" $M $w "$T/12.rom" 4
			SCRIPT="2:k=1" is 1 "FAIL frame 2: cv.k" $M $w "$T/8.rom" 4
			SCRIPT="2:k=2" is 1 "FAIL frame 2: cv.y0, cv.ny" $M $w "$T/8.rom" 4
			SCRIPT="2:k=3" is 1 "FAIL frame 2: a sound level" $M $w "$T/8.rom" 4
			SCRIPT="2:k=7" is 1 "FAIL.*came back before a quit" $M $w "$T/8.rom" 4
			SCRIPT="1:p=EE" is 1 "FAIL.*after it returned 1" $M $w "$T/8.rom" 4
			SCRIPT="2:k=8" is 1 "unaligned|misaligned" $M $w "$T/8.rom" 4
		done
		SCRIPT="2:k=6" is 1 "FAIL frame 2: over 200 ms, in (gb|vcs)_main" $M arm "$T/8.rom" 4
		export BIN="$T/$M.host"
		SCRIPT="2:k=4" is 1 "SEGV.*|WRITE" $M host "$T/8.rom" 4
		SCRIPT="2:k=5" is 1 "use-after-poison" $M host "$T/8.rom" 4
		SCRIPT="2:k=6" is 142 "" $M host "$T/8.rom" 4
	done
	echo "tests/cores self: $n runs and pictures as they should be"
	exit
fi

M=$1 WAY=$2 ROM=$3 N=${4:-600} OUT=$5 S=${SCRIPT-1:r=1} SHOTS=${SHOTS:-$((${4:-600} - 1))} MACH=${MACH:-4}
re='^([0-9]+:[0-9pkqr]=[0-9A-Fa-f]+ *)*$'; res='^([0-9]+ *)+$'
case $M in gb) V=0 SRC=("$FW"/gb/*.c) ;; vcs) V=1 SRC=("$FW"/vcs/*.cpp) ;; esac
[[ $V && $WAY =~ ^(host|arm)$ && $N =~ ^[0-9]+$ && $S =~ $re && $SHOTS =~ $res && $MACH =~ ^[0145]$ ]] || { sed -n '2,/^# Usage/p' "$0"; exit 2; }
[ -f "$ROM" ] || { echo "no file $ROM"; exit 2; }
[ -z "$CORE" ] || IFS=: read -ra SRC <<< "$CORE"
[ -z "$OUT" ] || mkdir -p "$OUT"
if [ -z "$BIN" ]; then D="$(mktemp -d)"; trap 'rm -rf "$D"' EXIT; BIN="$D/core"; fi
CC=(-O2 -g -Wall -Wextra -fno-exceptions "-DVCS=$V" -I"$FW")
if [ $WAY = host ]; then
	[ -e "$BIN" ] || gcc "${CC[@]}" -fsanitize=address,alignment,bounds -fno-sanitize-recover=all "$HERE/host.c" "${SRC[@]}" "$FW/cvideo.c" "$FW/video.c" "$FW/inflate.c" -lstdc++ -o "$BIN"
	"$BIN" "$ROM" "$N" "$MACH" "$S" "$SHOTS" "$OUT" "$HERE/../../tools/a8video/$( ((MACH & 4)) && echo ntsc || echo pal_vbxe126).act"
else
	[ -e "$BIN" ] || { arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb "${CC[@]}" -DNDEBUG -ffunction-sections -fdata-sections -nostartfiles -Wl,--gc-sections,--no-warn-rwx-segments \
		-T "$HERE/arm.ld" "$HERE/arm.c" "${SRC[@]}" "$FW/cvideo.c" "$FW/video.c" "$FW/inflate.c" -o "$BIN.elf"
		arm-none-eabi-nm -nC "$BIN.elf" > "$BIN.sym"; arm-none-eabi-objcopy -O binary "$BIN.elf" "$BIN.bin"; touch "$BIN"; }
	node "$HERE/arm.mjs" "$BIN" "$ROM" "$N" "$MACH" "$S" "$OUT"
fi
