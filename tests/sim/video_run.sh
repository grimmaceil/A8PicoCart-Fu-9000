#!/bin/bash
# The real firmware (both rp2040js cores) playing made-up clips on a simulated
# Atari 400/800 (video_sim.mjs): two version 1 files (release v0.3's format)
# and two version 2 files (25 pictures a second with NTSC's sound rate, 29.97
# with PAL's), each on an NTSC and a PAL machine; the two mixed machines (an
# NTSC ANTIC with a PAL GTIA, and the other way round); a clip on a machine
# 1% slow and one on a machine 1% fast; a clip of 5 pictures (0.2 s) that
# must go round twice, on a PAL machine (its step not 1.0 from field 21); a
# clip with the sound packed (29.97 pictures a second: records of 523 and 524
# samples) and a mode 2 clip (hi-res grey, PAL, packed), each on an NTSC and a
# PAL machine; and a packed clip of 5 pictures that must go round twice (its
# last group's spare samples, then the first record again, no fade):
#   tests/sim/video_run.sh [FIELDS] [FIRMWARE.uf2]
# FIELDS: the frame the key goes down (default 30: the firmware's own measure of
# the machine sets the sound's rate from field 21 on, so a run must go past
# that; a run is a minute or two, rp2040js runs ~100 s per simulated second).
# CONTROLS=1 also runs the controls (video_sim.mjs's CTLS: the firmware's RAM,
# the 6502's or a check broken on purpose): each must fail, and for its own
# reason (its message), not for another (a run out of time is another). Needs
# gcc, python3 and node, and the firmware built (build.sh). VIDEO_IMGS=DIR
# keeps the clips and file system images there (made if missing; default a
# temp dir). Where gcc and python3 aren't beside node (Git Bash on Windows),
# make them first where they are: VIDEO_IMGS=DIR tests/sim/video_run.sh mk
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
IMGS="${VIDEO_IMGS:-$(mktemp -d)}"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
mkdir -p "$IMGS"
if [ "${1:-}" = mk ] || [ ! -f "$IMGS/fs-k5.img" ]; then
	gcc -O1 -w -I"$FW" -I"$FW/fatfs" -o "$IMGS/mkflashfs" "$HERE/../mkflashfs.c" "$FW/fatfs/ff.c" "$FW/fatfs/ffunicode.c"
	python3 "$HERE/../video/mkclip.py" "$IMGS/clip"
	python3 "$HERE/../video/mkclip.py" "$IMGS/clipp" pal
	python3 "$HERE/../video/mkclip.py" "$IMGS/c25" fps=25
	python3 "$HERE/../video/mkclip.py" "$IMGS/c30p" pal fps=30000/1001
	python3 "$HERE/../video/mkclip.py" "$IMGS/c5" fps=25 frames=5
	python3 "$HERE/../video/mkclip.py" "$IMGS/k30" fps=30000/1001 packed
	python3 "$HERE/../video/mkclip.py" "$IMGS/g25p" pal fps=25 grey packed
	python3 "$HERE/../video/mkclip.py" "$IMGS/k5" fps=30000/1001 frames=5 packed
	for c in clip clipp c25 c30p c5 k30 g25p k5; do "$IMGS/mkflashfs" "$IMGS/fs-$c.img" "$IMGS/$c.A8V" > /dev/null; done
fi
[ "${1:-}" != mk ] || exit 0
FIELDS="${1:-30}"
UF2="${2:-$HERE/../../build/a8_pico_cart.uf2}"
run() { c="$1"; shift; echo "### $c $*"; node "$HERE/video_sim.mjs" "$UF2" "${UF2%.uf2}.elf.map" "$IMGS/fs-$c.img" "$IMGS/$c.A8V" "$@"; }
for c in clip clipp c25 c30p k30 g25p; do		# (k30: the sound packed; g25p: mode 2, on NTSC its luminances mapped)
	for m in ntsc pal; do
		run $c machine=$m fields="$FIELDS"
	done
done
# the mixed machines: ANTIC's lines a field, GTIA's hues (a file of the other standard than the GTIA's mapped)
run clip machine=ntsc gtia=pal fields="$FIELDS"
run clipp machine=pal gtia=ntsc fields="$FIELDS"
# machines off their standard's rate (period: the field's microseconds; NTSC's is 16,688, PAL's 20,056)
run c25 machine=ntsc period=16855 fields="$FIELDS"
run clipp machine=pal period=19855 fields="$FIELDS"
# the file's end, twice: from its first record again, the sound's position and fraction back to 0
run c5 machine=pal fields="$FIELDS" loops=2
run k5 machine=ntsc fields="$FIELDS" loops=2
[ -n "${CONTROLS:-}" ] || { echo "video_run: PASS"; exit 0; }
# The controls, each at settings an unbroken run passes in the time it is
# given (maxms: 1.5 to 1.9 times what it takes, at most 0.22 s of the Pico's
# time for 6 fields, 0.26 s for 8, 0.58 s for 24; checked 2026-12-18):
# core 0's lines a field (PAL ANTIC told NTSC; a mixed machine's lines from its
# GTIA: v0.3.1's rule), a mixed machine's hues from its ANTIC, the display
# list, a picture byte, VID_CLOCK written from the cart (the cart accessed the
# cycle after), the checks' expected sound, WSYNC released early, a file of the
# other standard expected unmapped; the firmware's step a bit off (fields 5-20:
# no sample moves, only the step check sees it); the first field's sound
# expected unfaded; a packed file's flag cleared in the firmware's RAM (its
# sound read a byte a sample); a mode 2 file's mode made 1 there (played as
# APAC: lines swapped, mode 11)
for ctl in pal262 dlist badpic fromcart snd wsync nofade; do
	run clipp machine=pal fields=6 maxms=400 ctl=$ctl
done
run k30 machine=ntsc fields=6 maxms=400 ctl=unpacked
run g25p machine=pal fields=6 maxms=400 ctl=swapped
run clip machine=ntsc gtia=pal fields=6 maxms=400 ctl=gtialines
run clipp machine=pal gtia=ntsc fields=6 maxms=400 ctl=antichues
run clip machine=pal fields=6 maxms=400 ctl=nomap
run clipp machine=ntsc fields=6 maxms=400 ctl=nomap
run clipp machine=pal fields=8 maxms=500 ctl=step
# the sound's rate must be the machine's, measured: expected a sample a line
# (a file of the other standard), or at the standard's nominal rate (a machine
# 1% off): the sound is a sample off within a field of the measure coming in
# (field 21), so 24 fields show it
run clip machine=pal fields=24 maxms=900 ctl=norate
run c30p machine=ntsc fields=24 maxms=900 ctl=norate
run c25 machine=ntsc period=16855 fields=24 maxms=900 ctl=nominal
run clipp machine=pal period=19855 fields=24 maxms=900 ctl=nominal
echo "video_run: PASS"
