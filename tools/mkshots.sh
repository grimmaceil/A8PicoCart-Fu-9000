#!/bin/bash
# What tools/mkshots.py makes the manual's pictures of the console menu and the music player from: the firmware's own code on the PC, with made-up tunes and, as
# the games, our own paddle tests. Linux or WSL, 20 seconds:  mkshots.sh DIR
set -e
R="$(cd "$(dirname "$0")/.." && pwd)"; FW="$R/source/Pico VSCode Project/a8_pico_cart"; D="$1"; mkdir -p "$D"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
(gcc -std=gnu11 -O1 -w -I"$FW" "$R/tools/osdshot.c" "$FW"/{osd,cvideo,vpad,video,inflate}.c -lm -o "$T/osd"
for a in "0 3" "1 2" "2 1" "5 1"; do set -- $a; "$T/osd" $1 $2 > "$D/osd$1.txt"; done
cp "$R/tests/pads/PAD2600.BIN" "$T/pad.a26"
SCRIPT="1:6=50 1:7=A0 1:8=E4 1:9=E4" BIN= bash "$R/tests/cores/run.sh" vcs host "$T/pad.a26" 40 "$T" > /dev/null; cp "$T"/*.ppm "$D/a26.ppm"
gcc -std=gnu11 -O1 -w -DPADS="\"$R/tests/pads/PAD7800.A78\"" -I"$R/tests/a52shim" -I"$FW/a7800" -I"$FW/a5200" -I"$FW" "$R/tests/test_a78.c" "$FW"/a7800/{a78,a78_pic,a78_open}.c "$FW"/a5200/{a52_tab,fields52}.c \
	"$FW"/{remember,savekey,vpad,osd,cvideo,video,inflate}.c -lm -Wl,--wrap=pic_line -o "$T/a78"
PIC="$D/a78.pgm" "$T/a78" > /dev/null) & menus=$!
python3 - "$R" "$T" > /dev/null <<'P'
import sys; sys.path.insert(0, sys.argv[1] + '/tests/music'); out = sys.argv[2]; sys.argv = ['', out]
import mkmod
for i, n in enumerate(('First Light', 'Night Train', 'Small Hours', 'Tin Robot')):
	b = bytearray(mkmod.mod(n, 7 + i, (0, 1, 2, 3) * 30, (0xD00,) * 4, 64))
	for k in range(1084, 1084 + 4096, 4):		# (its quick speeds: 6 ticks a row)
		if b[k + 2] & 15 == 15: b[k + 3] = 6
	open(out + '/%s.mod' % n, 'wb').write(b)
open(out + '/About these.txt', 'w').write('Made-up tunes.')
P
gcc -O1 -w -I"$FW" -I"$FW/fatfs" -o "$T/mkfs" "$R/tests/mkflashfs.c" "$FW/fatfs/ff.c" "$FW/fatfs/ffunicode.c"
(cd "$T"; ./mkfs fs.img MUSIC/ "About these.txt" "First Light.mod" "Night Train.mod" "Small Hours.mod" "Tin Robot.mod" > /dev/null)
export BIN="${BIN:-$T/host}"
# rec NAME FRAMES KEYS...: the player's last two fields after them, six fields a key: a stick's direction (cv.pad), fire, esc
rec() {
	local n=$1 f=$2 s="" i=20 k p; shift 2
	for k; do case $k in right) p=p=10;; left) p=p=20;; up) p=p=40;; down) p=p=80;; fire) p=p=1;; esc) p=k=1C;; esac; s+="$i:$p $((i + 3)):p=0 "; i=$((i + 6)); done
	SCRIPT="$s" bash "$R/tests/music/run.sh" "$T/fs.img" "/MUSIC/First Light.mod" $f "$T/$n.r" > /dev/null; tail -c 17420 "$T/$n.r" > "$D/$n.bin"
}
rec controls 470 fire fire fire down down down down right			# (the first also builds the player)
rec eq 470 down down down down fire up up up right up up right right right down right down right up up up &
rec list 470 esc down down &
AT=(900 900 880 900 900 700 720 720 720 2700 860 900 840 900 1000 1000 1000 800)		# (frames with something in them: deep space takes its time)
f=(); for k in {0..17}; do rec saver$k ${AT[$k]} "${f[@]}" & f+=(fire); done; wait $menus; wait
