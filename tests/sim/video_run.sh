#!/bin/bash
# The real firmware (both rp2040js cores) playing made-up clips on a simulated
# Atari 400/800, NTSC and PAL, each clip on each machine (video_sim.mjs): two
# version 1 files (release v0.3's format) and two version 2 files (25 pictures
# a second with NTSC's sound rate, 29.97 with PAL's), then a clip on a machine
# 1% slow and one on a machine 1% fast:
#   tests/sim/video_run.sh [FIELDS] [FIRMWARE.uf2]
# FIELDS: the frame the key goes down (default 30: the firmware's own measure of
# the machine sets the sound's rate from field 21 on, so a run must go past
# that; a run is two minutes or so, rp2040js runs ~100 s per simulated second).
# CONTROLS=1 also runs the controls (the firmware's RAM or a check broken on
# purpose: each must FAIL). Needs gcc, python3 and node, and the firmware built
# (build.sh). VIDEO_IMGS=DIR keeps the clips and file system images there
# (made if missing; default a temp dir).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FIELDS="${1:-30}"
UF2="${2:-$HERE/../../build/a8_pico_cart.uf2}"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
IMGS="${VIDEO_IMGS:-$(mktemp -d)}"
mkdir -p "$IMGS"
if [ ! -f "$IMGS/fs-c30p.img" ]; then
	gcc -O1 -w -I"$FW" -I"$FW/fatfs" -o "$IMGS/mkflashfs" "$HERE/../mkflashfs.c" "$FW/fatfs/ff.c" "$FW/fatfs/ffunicode.c"
	python3 "$HERE/../video/mkclip.py" "$IMGS/clip"
	python3 "$HERE/../video/mkclip.py" "$IMGS/clipp" pal
	python3 "$HERE/../video/mkclip.py" "$IMGS/c25" fps=25
	python3 "$HERE/../video/mkclip.py" "$IMGS/c30p" pal fps=30000/1001
	for c in clip clipp c25 c30p; do "$IMGS/mkflashfs" "$IMGS/fs-$c.img" "$IMGS/$c.A8V" > /dev/null; done
fi
run() { c="$1"; shift; echo "### $c $*"; node "$HERE/video_sim.mjs" "$UF2" "${UF2%.uf2}.elf.map" "$IMGS/fs-$c.img" "$IMGS/$c.A8V" "$@"; }
for c in clip clipp c25 c30p; do
	for m in ntsc pal; do
		run $c machine=$m fields="$FIELDS"
	done
done
# machines off their standard's rate (period: the field's microseconds; NTSC's is 16,688, PAL's 20,056)
run c25 machine=ntsc period=16855 fields="$FIELDS"
run clipp machine=pal period=19855 fields="$FIELDS"
[ -z "${CONTROLS:-}" ] || for ctl in pal262 jvb dlist badpic snd wsync; do
	run clipp machine=pal fields=6 maxms=200 ctl=$ctl expect-fail
done
# (a file of the other standard: its hues must come mapped)
if [ -n "${CONTROLS:-}" ]; then
	run clip machine=pal fields=6 maxms=200 ctl=nomap expect-fail
	run clipp machine=ntsc fields=6 maxms=200 ctl=nomap expect-fail
	# the sound's rate must be the machine's, measured: expected a sample a line
	# (a file of the other standard), or at the standard's nominal rate (a machine
	# 1% off): the sound is a sample off within a field of the measure coming in
	# (field 21), so 24 fields show it
	run clip machine=pal fields=24 maxms=700 ctl=norate expect-fail
	run c30p machine=ntsc fields=24 maxms=700 ctl=norate expect-fail
	run c25 machine=ntsc period=16855 fields=24 maxms=700 ctl=nominal expect-fail
	run clipp machine=pal period=19855 fields=24 maxms=700 ctl=nominal expect-fail
fi
echo "video_run: PASS"
