#!/bin/bash
# The 2600 core (vcs/) in tests/cores' harness, on the PC and on the Cortex-M0+:
#   - mka26.py's made-up cartridges, every pixel of their lines against what the TIA's rules give: a colour a line, NUSIZ, RESP0 in mid-picture,
#     HMOVE, the playfield, the 15 collisions, the switches, the paddles, the second buttons, all of AUDC's tones, a bank's mark for each board; on the four
#     Ataris; the 6507, the timer and the ports ("cpu"); how a PAL game is told; and what the rules leave open or was wrong here at first
#     ("odd"), as Stella 7.0 shows it (vcs/UPSTREAM.md: the comparison)
#   - the board picked in the menu: each of a size's, on the made-up cartridges
#   - with A26_DIR (a folder of the user's own games, *.bin or *.a26, never in the repo; without it SKIP): the speed gate's games, known by
#     their CRC-32, 300 frames of random play: all pictures and all sound as below, the same on both, and THE SPEED GATE
# Usage (Linux/WSL):  [A26_DIR=/path/to/games] tests/vcs/run_vcs.sh [host]       host: without the M0+'s runs
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
RUN="$HERE/../cores/run.sh"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
export PYTHONDONTWRITEBYTECODE=1 SCRIPT=

fail() { echo "FAIL vcs $*"; exit 1; }
# look NAME FRAME [KEY=VALUE ...]: a frame of a cartridge on the PC, checked (SCRIPT and MACH: run.sh's)
look() {
	local n=$1 f=$2; shift 2
	BIN="$T/host" SHOTS=$f bash "$RUN" vcs host "$T/$n.a26" $((f + 1)) "$T/$n" > "$T/log" 2>&1 || { tail -20 "$T/log"; fail "$n: the harness"; }
	! grep warning: "$T/log" || fail "a warning"
	python3 "$HERE/mka26.py" "$n" "$T/$n/$(printf %05d $f).ppm" "$@" || exit 1
}
# both NAME ROM FRAMES: the PC and the M0+ (it exits 1 where the speed gate fails) have the same pictures and sound
both() {
	local w n=$1
	for w in $ON; do
		BIN="$T/$w" bash "$RUN" vcs $w "$2" $3 > "$T/$n.$w" 2>&1 || { tail -5 "$T/$n.$w"; fail "$n on $w"; }
		grep -o "^$3 frames, pictures.*" "$T/$n.$w" > "$T/$n.$w.sum"
	done
	cmp "$T/$n.host.sum" "$T/$n.${ON##* }.sum" || fail "$n: the M0+'s pictures or sound are others"
	echo "ok $n: $(cat "$T/$n.host.sum")$(sed -n 's/.*the gate, x 1.10/; the gate, x 1.10/p' "$T/$n.${ON##* }")"
}

names="$(python3 "$HERE/mka26.py" "$T")"
for n in $names; do
	case $n in pal | back | novs) ;; *) look $n 9 ;; esac
done
for n in tia tone0 tone2 tone3 tone5 tone6 tone8 tone12; do python3 "$HERE/mka26.py" sound $n "$T/$n/sound.bin"; done
# the sticks, the other fire button, START (RESET) and SELECT; the keys L, R, C flip both difficulties and the colour
SCRIPT="1:0=A7 1:2=0 1:3=6 2:k=0 3:k=28 4:k=12" look tia 9 porta=A7 trig1=0 consol=6 sw=F7
SCRIPT="1:0=5C 1:1=0 1:3=5 2:k=28 3:k=28" look tia 9 porta=5C trig0=0 consol=5
SCRIPT="1:6=14 1:7=50 1:8=2 1:9=32" look pots 9 pot=14,50,02,32		# (the core has 127 cycles a count, not 126 2/3: a line late for some)
SCRIPT="1:6=14 1:7=50 1:8=2 1:9=32" look pots 36100 pot=14,50,02,32	# ten minutes after the last HMOVE, its age fits an int no longer
SCRIPT="8:1=0 9:1=1 9:3=3" look cpu 9 lat0=0 consol=3				# fire, let go before the frame: latched. OPTION is no switch
# the second buttons (the design's section 5), held for 100 frames: the lines (INPT0-3: bits 0-3, 1 up) of a program that looks for them, of two that
# don't (a paddle game tests INPT1 too, but not fire), and Omega Race's way, which is the first's the other way round. Plain sticks: up, SHIFT port 1's,
# OPTION port 2's (in the two nothing: a plain stick stays one, and a paddle at its far stop, 228 as well, at its far stop). Then two Joy2B+ (POT 1 at
# rest, 228 a button down): up, buttons 2 and 3 of both, SHIFT, and up again
while read -r b n s; do
	SCRIPT="$s" look hb0 119 btn=$b
	SCRIPT="$s" look hbno 119 btn=$n
	SCRIPT="$s" look hbpad 119 btn=$n
	SCRIPT="$s" look hbfa 119 btn=$(printf %X $((0x$b ^ 15)))
done <<< "F 0
D 0 20:4=F7
7 0 20:3=3
F F 1:6=1 1:7=1 1:8=1 1:9=1
D D 1:6=1 1:7=1 1:8=1 1:9=1 20:6=E4
E E 1:6=1 1:7=1 1:8=1 1:9=1 20:7=E4
7 7 1:6=1 1:7=1 1:8=1 1:9=1 20:8=E4
B B 1:6=1 1:7=1 1:8=1 1:9=1 20:9=E4
D D 1:6=1 1:7=1 1:8=1 1:9=1 20:4=F7
F F 1:6=1 1:7=1 1:8=1 1:9=1 20:4=F7 20:3=3 60:4=FF 60:3=7"
# the four Ataris' rows and hues (the design's section 5): an NTSC game's, and a PAL one's, known by eight frames of 312 lines
MACH=5 look tia 9
for m in 0 1; do MACH=$m look tia 9 hues=0EF334567899AABD; done
look pal 8
look pal 9 first=46 hues=00FD2B4B5A697800
MACH=5 look pal 9 first=40 hues=00FD2B4B5A697800
MACH=0 look pal 9 first=46 hues=00DAF93949586700
MACH=1 look pal 9 first=40 hues=00DAF93949586700
# ... and an NTSC one again. No VSYNC: 330 lines a frame, and no PAL game by that
look back 15 first=46 hues=00FD2B4B5A697800
look back 40
look novs 9 at=90
look novs 20 at=BE
# a size no board has
head -c 8448 "$T/ef.a26" > "$T/tape"
BIN="$T/host" bash "$RUN" vcs host "$T/tape" 1 > "$T/log" 2>&1 && fail "8448 bytes: played" || [ $? = 3 ] || fail "8448 bytes: not refused"

# the board picked in the menu (vcs_open's; bigcart.h's vcs_lines, here by hand): the cartridge's own gives the guess's pictures and sound, the extra
# RAM found under it too; any other of its size plays on whatever it finds, 120 frames of random play: every frame ends, no read past the file
K=($(sed -n 's/^enum { \(K_2K.*\) };.*/\1/p' "$HERE/../../source/Pico VSCode Project/a8_pico_cart/cvideo.h" | tr -d ,))
picked() {		# picked NAME [BOARD]: the run's last line
	local i b=; for i in ${!K[@]}; do [ "${K[i]}" != "K_$2" ] || b="BOARD=$i"; done
	[ -n "$b" ] || [ -z "$2" ] || fail "no board $2"
	env $b SCRIPT="1:r=1" BIN="$T/host" bash "$RUN" vcs host "$T/$1.a26" 120 > "$T/log" 2>&1 || { tail -5 "$T/log"; fail "$1 on the board $2"; }
	tail -1 "$T/log"
}
n=0 d=0
while read -r name own; do
	case $(stat -c %s "$T/$name.a26") in
	2048) l="2K CV" ;; 4096) l="4K CV" ;; 8192) l="F8 E0 E7 FC FE 3F UA 0840 0FA0" ;; 16384) l="F6 E7 JANE FC 3F" ;; 32768) l="F4 FC 3F" ;;
	65536) l="EF F0 FC 3F" ;; 524288) l="FC 3F" ;; 12288) l=FA ;; *) l=DPC ;;
	esac
	guess="$(picked $name)" || { echo "$guess"; exit 1; }
	for b in $l; do
		got="$(picked $name $b)" || { echo "$got"; exit 1; }
		[ $b != $own ] || [ "$got" = "$guess" ] || fail "$name on its own board $b: $got, the guess's $guess"
		n=$((n + 1)); [ "$got" = "$guess" ] || d=$((d + 1))
	done
	[[ " $l " = *" $own "* ]] || fail "$name: $own isn't in its size's list"
done <<< "2k 2K
cv2k CV
4k 4K
tia 4K
cv4k CV
f8 F8
f8sc F8
f8first F8
ua UA
0840 0840
0fa0 0FA0
e0 E0
fe FE
3f8k 3F
fc8k FC
f6 F6
f6sc F6
jane JANE
e7 E7
f4 F4
f4sc F4
fc FC
ef EF
f0 F0
3f512k 3F
fa FA
dpc DPC"
[ $d -gt $((n / 2)) ] || fail "the picked boards: only $d of $n runs unlike the guess's"
echo "ok the picked boards: $n runs, $d unlike the guess's"

ON="host arm"; [ "$1" != host ] || ON=host
export SCRIPT="1:r=1"
for n in tia odd cpu tone3 dpc e7 3f512k; do both $n "$T/$n.a26" 60; done

# CRC-32, pictures, sound, whose
GAMES="
FF7ED640 0cfa4167 295d3687 Congo Bongo
B60AB310 3d919d91 a7d06962 Thwocker
E127C012 d2c4633f e241214a Robot Tank
3FEB39B1 0e2f68e9 ffc98be3 Activision Decathlon
123F2A0B e9707ab8 e5d18f4d Space Shuttle
097CE7AD aa85afa2 e07f1ed0 Pitfall II
5C5447B9 e2066a91 7b6c093b Midnight Magic
C183FBBC 9b5e81ef 5c727bc8 BurgerTime
D28AFB2C 2e89475d 7720bba9 Tapper
8B932A9E 9483f7a1 970a618d Othello
21827056 3235668f 236118f4 Track and Field
2B87850E b35709eb 8e76e98c Solaris
9C326A97 cd7b6375 96f2a109 Combat
42AD47BF ead17ea1 499f029d Pitfall!
"
[ -d "$A26_DIR" ] || { echo "SKIP vcs's games: set A26_DIR"; exit 0; }
python3 -c '
import glob, os, sys, zlib
for f in sorted(glob.glob(os.path.join(glob.escape(sys.argv[1]), "*"))):
    if f.lower().endswith((".bin", ".a26")): print("%08X %s" % (zlib.crc32(open(f, "rb").read()), f))' "$A26_DIR" > "$T/crcs"
game() {
	local f="$(sed -n "s/^$1 //p" "$T/crcs" | head -1)"
	[ -n "$f" ] || { echo "SKIP $4: no file with CRC-32 $1"; return; }
	both $1 "$f" 300 > "$T/$1.out" || { cat "$T/$1.out"; exit 1; }
	[ "$(cat "$T/$1.host.sum")" = "300 frames, pictures $2, sound $3" ] || fail "$4: $(cat "$T/$1.host.sum"), want $2, $3"
	sed "s/^ok $1/ok $4/" "$T/$1.out"
}
n=0; jobs=
while read -r c p s g; do
	[ -n "$c" ] || continue
	game $c $p $s "$g" & jobs="$jobs $!"
	n=$((n + 1)); [ $((n % 8)) != 0 ] || { for j in $jobs; do wait $j; done; jobs=; }		# (8 at once)
done <<< "$GAMES"
for j in $jobs; do wait $j; done
