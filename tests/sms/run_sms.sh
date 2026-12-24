#!/bin/bash
# The Master System's core (FW/sms) on the PC, on the NES's hooks (host.c: the contract it checks; its end for the Cortex-M0+):
#   run_sms.sh                                        the harness's own test: a dummy core breaks each rule once and is told so by name; then
#                                                     mksms.py's made-up games against the hashes below; the user's games: SKIP
#   SMS_ROM=GAME.SMS run_sms.sh [FRAMES [OUTDIR]]     ... and one game: 600 frames, SCRIPT its pads ("FRAME:P=XX ...": host.c; without it made-up
#                                                     presses); OUTDIR/fNNN-a.pgm and -b.pgm, the Atari's two fields as nes_host writes them, and
#                                                     fNNN.pgm, 256 x 224 greys, of every 300th frame and the last
#   SMS_DIR=FOLDER run_sms.sh [FRAMES [OUTDIR]]       ... and all of a folder's, .sms or in .zip, read only: 6 at a time, a line each by its CRC-32,
#                                                     OUTDIR/games.txt, CRC-32/fNNN.pgm (the last frame), sheet1.png ... of 112 each
# The made-up games' pictures: OUTDIR/made.png, OUTDIR/NAME. CORE: the core's files, a:b, in place of the firmware's. Exits 1 when a rule is broken
# or a hash is another; a game refused, or of three greys at most, is only listed. No game nor anything made from one goes into the repository
# Usage (Linux/WSL)
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
FRAMES=${1:-600} OUT="${2:-$T/out}" LAST=$(printf 'f%03d.pgm' $((${1:-600} - 1)))
export T OUT FRAMES PYTHONDONTWRITEBYTECODE=1
mkdir -p "$OUT" "$T/roms"
bad=0
build() {		# OUTPUT FILE...: host.c with a core
	local o="$T/$1"; shift
	gcc -O2 -g -Wall -Wextra -fsanitize=bounds,alignment -fno-sanitize-recover=all -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$FW" "$@" \
		"$HERE/host.c" "$FW/nes_video.c" -o "$o" > "$o.log" 2>&1 && ! grep -q warning: "$o.log" || { echo "FAIL: the build, or a warning"; cat "$o.log"; exit 1; }
}
run6() { xargs -P 6 -d '\n' -n 1 bash -c 'eval "$1"' _ || bad=1; }		# a function's call a line

told() {		# SECTORS SCRIPT TEXT: the dummy core's run says so (a file of 1 sector is taken, 2 and 3 are refused)
	local got; got="$(head -c $(($1 * 512)) /dev/zero > "$T/$1$2"; "$T/dummy" "$T/$1$2" 10 "$2" 300 "" 2>&1)"
	[[ $got == *"$3"* ]] || { echo "FAIL the harness ($1, $2): want \"$3\", got $got"; return 1; }
}
made() {		# NAME FRAMES PIXELS SOUND [SCRIPT]
	local got; mkdir -p "$OUT/$1"
	got="$("$T/host" "$T/$1.sms" $2 "$5" $2 "$OUT/$1" 2>&1)"
	[[ $got == "$2 frames, "*", sound $4"$'\n'"pixels $3, "* ]] && echo "$1: as it was looked at" || { echo "FAIL $1: want pixels $3, sound $4, got $got"; return 1; }
}
game() {		# CRC-32
	local e got; mkdir -p "$OUT/$1"
	got="$("$T/host" "$T/roms/$1.sms" $FRAMES "" $FRAMES "$OUT/$1" 2>&1)"; e=$?
	[ $e = 0 ] || [ $e = 3 ] || got="FAIL ${got#FAIL }"			# (3: refused)
	echo "$1 ${got//$'\n'/, }"; [[ $got != FAIL* ]]
}
export -f told made game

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
told 2 "" "the heap or the cartridge's RAM was written"
told 3 "" "a message of over 31 characters"
END
[ $bad = 0 ] && echo "the harness: every broken rule told by its name"

IFS=: read -ra SRC <<< "${CORE:-$FW/sms/sms_core.c:$FW/sms/sms_z80.c}"
build host "${SRC[@]}"
NAMES="$(python3 "$HERE/mksms.py" "$T")" || exit 1
run6 <<'END'
made plain 90 582b0b66 79678a5d
made sega 90 e0e69c4e 79678a5d
made ram 90 b768beb4 79678a5d
made code 90 18cb9cbd 79678a5d
made pak4 90 3da12469 79678a5d
made k48 90 2eb09241 79678a5d
made split 90 53ab9bf2 79678a5d
made locks 90 72ecb808 79678a5d
made tall 90 4d1ad889 cd22e6dd
made colours 90 7a00ba8e 79678a5d
made sprites 90 4895bf12 79678a5d
made keys 90 4590c87a 79678a5d "30:1=01 34:1=02 38:1=04 42:1=08 50:1=00 54:1=08 58:1=10 62:1=20 66:1=40 70:1=80 74:1=00 78:2=FF 82:2=00"
made tone 160 d6fe9105 1db5cf18
END
P=(); for n in $NAMES; do P+=("$OUT/$n"/f???.pgm); done; python3 "$HERE/sheet.py" "$OUT/made.png" 4 "${P[@]}"

if [ -f "$SMS_ROM" ]; then
	"$T/host" "$SMS_ROM" "$FRAMES" "$SCRIPT" 300 "$OUT" || bad=1
else
	echo "SKIP one game: no SMS_ROM"
fi
if [ -d "$SMS_DIR" ]; then
	python3 -I - "$SMS_DIR" "$T/roms" <<'PY'
import os, sys, zipfile, zlib
for f in (os.path.join(sys.argv[1], f) for f in os.listdir(sys.argv[1])):
    if zipfile.is_zipfile(f):
        z = zipfile.ZipFile(f)
        roms = [z.read(n) for n in z.namelist() if n.lower().endswith('.sms')]
    else:
        roms = [open(f, 'rb').read()] if f.lower().endswith('.sms') else []
    for r in roms:
        open(f'{sys.argv[2]}/{zlib.crc32(r):08X}.sms', 'wb').write(r)
PY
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
