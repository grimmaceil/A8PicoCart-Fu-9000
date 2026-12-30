#!/bin/bash
# The Master System's core (FW/sms) on the PC and on a simulated Pico, on the NES's hooks (host.c: the contract it checks):
#   run_sms.sh                                        the harness's own test: a dummy core breaks each rule once and is told so by name; the core's
#                                                     size; mksms.py's made-up games against the hashes below, then on the Pico; the user's: SKIP
#   run_sms.sh arm GAME.SMS|FOLDER [FRAMES]           the Pico alone, a game's or a folder's (.sms or in .zip, read only; SCRIPT as below): the
#                                                     core as Cortex-M0+ code, 250 MHz, all in RAM but the game (cores/arm.mjs): the PC's hashes, and
#                                                     THE SPEED GATE: its times x 1.10, 15.0 ms a frame at most on average and no field late
#   SMS_ROM=GAME.SMS run_sms.sh [FRAMES [OUTDIR]]     ... and one game: 600 frames, SCRIPT its pads ("FRAME:P=XX ...": host.c; without it made-up
#                                                     presses); OUTDIR/fNNN-a.pgm and -b.pgm, the Atari's two fields as nes_host writes them, and
#                                                     fNNN.pgm, 256 x 224 greys, of every 300th frame and the last. SCRIPT=Z..., here and in
#                                                     both the others: the aspect view (nes_pack2), then the pads as without the Z
#   SMS_DIR=FOLDER run_sms.sh [FRAMES [OUTDIR]]       ... and all of a folder's, .sms or in .zip, read only: 6 at a time, a line each by its CRC-32,
#                                                     OUTDIR/games.txt, CRC-32/fNNN.pgm (the last frame), sheet1.png ... of 112 each
# The made-up games' pictures: OUTDIR/made.png, OUTDIR/NAME. CORE: the core's files, a:b, in place of the firmware's. Exits 1 when a rule is broken
# or a hash is another, or the gate fails; a game refused, or of three greys at most, is only listed. No game nor anything made from one goes into
# the repository. Usage (Linux/WSL); arm-none-eabi-gcc and node on PATH or in the maintainer's ~/opt/arm-gnu, ~/.local
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
[ "$1" = arm ] && ARM="$2" && shift 2
FRAMES=${1:-600} OUT="${2:-$T/out}" LAST=$(printf 'f%03d.pgm' $((${1:-600} - 1)))
export HERE T OUT FRAMES PYTHONDONTWRITEBYTECODE=1
mkdir -p "$OUT" "$T/roms"
bad=0
build() {		# OUTPUT FILE...: host.c with a core
	local o="$T/$1"; shift
	gcc -O2 -g -Wall -Wextra -fsanitize=bounds,alignment -fno-sanitize-recover=all -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$FW" "$@" \
		"$HERE/host.c" "$FW/nes_video.c" "$FW/cvideo.c" "$FW/video.c" -o "$o" > "$o.log" 2>&1 && ! grep -q warning: "$o.log" || { echo "FAIL: the build, or a warning"; cat "$o.log"; exit 1; }
}
M0=(arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb -O2 -g -Wall -Wextra -DNDEBUG -ffunction-sections -fdata-sections -I"$FW")
buildarm() {		# OUTPUT FILE...: ... for the Pico: OUTPUT.bin, .sym
	local o="$T/$1"; shift
	"${M0[@]}" -nostartfiles -Wl,--gc-sections,--no-warn-rwx-segments -T "$HERE/../cores/arm.ld" "$@" "$HERE/host.c" "$FW/nes_video.c" "$FW/cvideo.c" "$FW/video.c" \
		-o "$o.elf" > "$o.log" 2>&1 && ! grep -q warning: "$o.log" || { echo "FAIL: the Pico's build, or a warning"; cat "$o.log"; exit 1; }
	arm-none-eabi-nm -nC "$o.elf" > "$o.sym"; arm-none-eabi-objcopy -O binary "$o.elf" "$o.bin"
}
run6() { xargs -P 6 -d '\n' -n 1 bash -c 'eval "$1"' _ || bad=1; }		# a function's call a line

unpack() {		# GAME.SMS|FOLDER: into roms, each named by its CRC-32
	python3 -I - "$1" "$T/roms" <<'PY'
import os, sys, zipfile, zlib
d = sys.argv[1]
for f in [d] if os.path.isfile(d) else [os.path.join(d, f) for f in os.listdir(d)]:
    if zipfile.is_zipfile(f):
        z = zipfile.ZipFile(f)
        roms = [z.read(n) for n in z.namelist() if n.lower().endswith('.sms')]
    else:
        roms = [open(f, 'rb').read()] if f.lower().endswith('.sms') else []
    for r in roms:
        open(f'{sys.argv[2]}/{zlib.crc32(r):08X}.sms', 'wb').write(r)
PY
}
told() {		# SECTORS SCRIPT TEXT: the dummy core's run says so (a file of 1 sector is taken, 2 and 3 are refused)
	local got; got="$(head -c $(($1 * 512)) /dev/zero > "$T/$1$2"; "$T/dummy" "$T/$1$2" 10 "$2" 300 "" 2>&1)"
	[[ $got == *"$3"* ]] || { echo "FAIL the harness ($1, $2): want \"$3\", got $got"; return 1; }
}
pico() {		# ROM FRAMES [SCRIPT]: the Pico's pictures and sound are the PC's, and in time
	local got e n=${1##*/}
	got="$(node --single-threaded "$HERE/../cores/arm.mjs" "$T/m0" "$1" $2 4 "$3" 2>&1)"; e=$?
	[ "${got%%$'\n'*}" = "$("$T/host" "$1" $2 "$3" $2 "" 2>&1 | head -1)" ] || { echo "FAIL $n: the Pico and the PC differ: $got"; return 1; }
	[ $e = 3 ] && echo "$n: $got" && return
	[ $e = 0 ] || echo "FAIL $n: the speed gate"
	echo "${got#*$'\n'}"; return $e
}
made() {		# NAME FRAMES PIXELS SOUND [SCRIPT]
	local got n=$1; [[ $5 != Z* ]] || n+=-aspect; mkdir -p "$OUT/$n"
	got="$("$T/host" "$T/$1.sms" $2 "$5" $2 "$OUT/$n" 2>&1)"
	[[ $got == "$2 frames, "*", sound $4"$'\n'"pixels $3, "* ]] || { echo "FAIL $n: want pixels $3, sound $4, got $got"; return 1; }
	got="$(pico "$T/$1.sms" $2 "$5")" && echo "$n: as it was looked at, on the Pico too;$(grep "the gate" <<< "$got")" || { echo "$got"; return 1; }
}
game() {		# CRC-32
	local e got; mkdir -p "$OUT/$1"
	got="$("$T/host" "$T/roms/$1.sms" $FRAMES "$SCRIPT" $FRAMES "$OUT/$1" 2>&1)"; e=$?
	[ $e = 0 ] || [ $e = 3 ] || got="FAIL ${got#FAIL }"			# (3: refused)
	echo "$1 ${got//$'\n'/, }"; [[ $got != FAIL* ]]
}
export -f told pico made game

IFS=: read -ra SRC <<< "${CORE:-$FW/sms/sms_core.c:$FW/sms/sms_z80.c}"
build host "${SRC[@]}"
buildarm m0 "${SRC[@]}"
if [ -n "$ARM" ]; then
	unpack "$ARM"
	run6 < <(ls -d "$T/roms"/* | sed "s/.*/pico & $FRAMES \"\$SCRIPT\"/")
	n=$(ls "$T/roms" | wc -l); [ $n != 0 ] || bad=1
	[ $bad = 0 ] && echo "run_sms.sh arm: PASS, $n games" || echo "run_sms.sh arm: FAILED, of $n games"
	exit $bad
fi

build dummy -DDUMMY
run6 <<'END'
told 1 "" "10 frames, pictures"
told 1 "3:1=01" "frame 3: a line missing"
told 1 "3:1=02" "frame 3: a line twice"
told 1 "3:1=03" "frame 3: not 262 sounds a frame"
told 1 "3:1=04" "frame 3: drawn isn't 0, 1 in turn"
told 1 "2:1=05" "frame 2: a line in a frame not drawn"
told 1 "3:1=06" "frame 3: px isn't 4-aligned"
told 1 "3:1=07" "frame 3: a write to the file"
told 1 "3:1=08" "frame 3: past the cartridge's RAM"
told 1 "3:1=09" "frame 3: past the heap"
told 1 "3:1=0A" "frame 3: past the sector list"
told 1 "3:1=0B" "frame 3: the core came back before a quit"
told 1 "3:1=0C" "frame 3: no nes_frame in 5 s"
told 1 "1:1=0D" "frame 10: nes_frame called after it returned 1"
told 1 "3:1=0E" "frame 3: a read outside the file"
told 1 "3:1=0F" "frame 3: a row beside 192 lines isn't black"
told 1 "Z" "frame 1: a line in the other view"
told 2 "" "the heap or the cartridge's RAM was written"
told 3 "" "a message of over 30 characters"
END
[ $bad = 0 ] && echo "the harness: every broken rule told by its name"

# the core's two files in RAM, code and constants (.ov_sms): 32,000 bytes at most
"${M0[@]}" -r -nostdlib "${SRC[@]}" -o "$T/core.o" && size=$(arm-none-eabi-size "$T/core.o" | awk 'END {print $1 + $2}') || exit 1
[ $size -le 32000 ] && echo "the core: $size bytes" || { echo "FAIL the core: $size bytes, over 32,000"; bad=1; }
NAMES="$(python3 "$HERE/mksms.py" "$T")" || exit 1
# the gate's control: about 10 ms a field more is over the mean, and late
buildarm slow -DSLOW=8 "${SRC[@]}"
slow="$(node --single-threaded "$HERE/../cores/arm.mjs" "$T/slow" "$T/tall.sms" 90 4 "" | grep "the gate")"
[[ $slow =~ mean\ 1[5-9][.0-9]*\ \(.*late\ fields\ [1-9].*FAIL ]] && echo "the gate's control, each line packed 8 times, fails as it should:$slow" || {
	echo "FAIL the gate's control:$slow"; bad=1; }
run6 <<'END'
made plain 90 6a66f12b 79678a5d
made sega 90 842c972e 79678a5d
made ram 90 9c393494 79678a5d
made code 90 4b13e00d 79678a5d
made pak4 90 f8065c91 79678a5d
made k48 90 682f1679 79678a5d
made split 90 39546972 79678a5d
made locks 90 79952504 79678a5d
made tall 90 5f394c59 cd22e6dd
made drop 90 2d4690fd cd22e6dd
made colours 90 bbd13d6e 79678a5d
made sprites 90 721f57d9 79678a5d
made keys 90 cc943cda 79678a5d "30:1=01 34:1=02 38:1=04 42:1=08 50:1=00 54:1=08 58:1=10 62:1=20 66:1=40 70:1=80 74:1=00 78:2=FF 82:2=00"
made tone 160 87496ba5 8f475dad
made hihat 30 bc2c624d 4ba9d3e0
made worst 240 400ac7c5 fcfe5a6d
made split 90 39546972 79678a5d Z
made tall 90 5f394c59 cd22e6dd Z
made drop 90 2d4690fd cd22e6dd Z
made worst 240 400ac7c5 fcfe5a6d Z
END
P=(); for n in $NAMES; do P+=("$OUT/$n"/f???.pgm); done; python3 "$HERE/sheet.py" "$OUT/made.png" 4 "${P[@]}"

if [ -f "$SMS_ROM" ]; then
	"$T/host" "$SMS_ROM" "$FRAMES" "$SCRIPT" 300 "$OUT" || bad=1
else
	echo "SKIP one game: no SMS_ROM"
fi
if [ -d "$SMS_DIR" ]; then
	unpack "$SMS_DIR"
	run6 < <(ls "$T/roms" | sed 's/\(.*\).sms/game \1/') > "$OUT/games.txt"
	sort -o "$OUT/games.txt" "$OUT/games.txt"; cat "$OUT/games.txt"
	P=(); while read -r n _; do P+=("$OUT/$n/$LAST"); done < "$OUT/games.txt"
	for ((i = 0; i < ${#P[@]}; i += 112)); do python3 "$HERE/sheet.py" "$OUT/sheet$((i / 112 + 1)).png" 14 "${P[@]:i:112}"; done
	echo "$(wc -l < "$OUT/games.txt") games; a rule broken: $(awk '/FAIL/ {printf "%s ", $1}' "$OUT/games.txt"); refused: $(awk '/refused/ {printf "%s ", $1}' \
		"$OUT/games.txt"); three greys at most: $(awk '/, [0-3] greys/ {printf "%s ", $1}' "$OUT/games.txt")"
else
	echo "SKIP a folder of games: no SMS_DIR"
fi
[ $bad = 0 ] && echo "run_sms.sh: PASS" || echo "run_sms.sh: FAILED"
exit $bad
