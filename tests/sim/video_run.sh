#!/bin/bash
# The real firmware (both rp2040js cores) playing a made-up clip on a simulated
# Atari 400/800, NTSC and PAL, each clip on each machine (video_sim.mjs):
#   tests/sim/video_run.sh [FIELDS] [FIRMWARE.uf2]
# FIELDS: the frame the key goes down (default 24: a run is a minute or two, rp2040js
# runs ~100 s per simulated second). CONTROLS=1 also runs the controls (the firmware's
# RAM or a check broken on purpose: each must FAIL). Needs gcc, python3 and node, and the
# firmware built (build.sh). VIDEO_IMGS=DIR keeps the clips and file system images there
# (made if missing; default a temp dir).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FIELDS="${1:-24}"
UF2="${2:-$HERE/../../build/a8_pico_cart.uf2}"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
IMGS="${VIDEO_IMGS:-$(mktemp -d)}"
mkdir -p "$IMGS"
if [ ! -f "$IMGS/fs-clipp.img" ]; then
	gcc -O1 -w -I"$FW" -I"$FW/fatfs" -o "$IMGS/mkflashfs" "$HERE/../mkflashfs.c" "$FW/fatfs/ff.c" "$FW/fatfs/ffunicode.c"
	python3 "$HERE/../video/mkclip.py" "$IMGS/clip"
	python3 "$HERE/../video/mkclip.py" "$IMGS/clipp" pal
	for c in clip clipp; do "$IMGS/mkflashfs" "$IMGS/fs-$c.img" "$IMGS/$c.A8V" > /dev/null; done
fi
run() { echo "### $*"; node "$HERE/video_sim.mjs" "$UF2" "${UF2%.uf2}.elf.map" "$@"; }
for c in clip clipp; do
	for m in ntsc pal; do
		run "$IMGS/fs-$c.img" "$IMGS/$c.A8V" machine=$m fields="$FIELDS"
	done
done
[ -z "${CONTROLS:-}" ] || for ctl in pal262 jvb dlist badpic snd wsync; do
	run "$IMGS/fs-clipp.img" "$IMGS/clipp.A8V" machine=pal fields=6 maxms=200 ctl=$ctl expect-fail
done
# (a file of the other standard: its hues must come mapped and its sound at
# the machine's line rate, both ways: from line 109 of the first field on the
# sound is a sample off what its own rate would give)
[ -z "${CONTROLS:-}" ] || for ctl in nomap norate; do
	run "$IMGS/fs-clip.img" "$IMGS/clip.A8V" machine=pal fields=6 maxms=200 ctl=$ctl expect-fail
	run "$IMGS/fs-clipp.img" "$IMGS/clipp.A8V" machine=ntsc fields=6 maxms=200 ctl=$ctl expect-fail
done
echo "video_run: PASS"
