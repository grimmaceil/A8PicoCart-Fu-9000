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
# last group's spare samples, then the first record again, no fade); RESET in
# mid-video on a 400/800 and an 800XL (the real OS ROMs: tests/altirra/roms),
# with the video trace (vtrace: its events, its raw ring, the file the next
# start writes); and the cart's button in mid-video (button=: the Pico in
# reset with the bus floating, then a second Pico from its SRAM) on a 400/800
# (the reset sled first), an 800XL and a PAL 400/800: the 6502 in its RAM,
# POKEY muted, the menu by itself; core 1 faulting in a read it serves
# (fault1=): D0-D7 let go at once, never driven again; and a NES game (NES_ROM:
# the user's, never in the repo; a SKIP line without it) played in HIP through
# the NES player (nplayer: its inputs through core 1's trace, the inter-core
# FIFO and vt_irq's ring to the emulator's pads) on a 400/800 and an 800XL,
# fields 40 and 41's windows compared with nes_host's frame 41's A and B (built
# by tests/nes/run_nes_host.sh; Pac-Man's first picture is its frame 36; one to
# one since v0.0.14: NTSC's NES lines 8-231, PAL's 0-238 in a second run on a
# PAL machine, nes_host's pal pictures; a field over two slots), the
# key at frame 45 whatever FIELDS (OPTION: both pads' Start; on the 800XL fire:
# pad 1's A), then ESC, the stop; once with the player's marker read missed at
# frame 47 instead (VID_QUIT with no stop: the session ends by it), once with
# core 1 faulting at frame 8, and once with P pressed at frame 45 and again at
# 52 (a pause and its end) before stick 2's up (pad 2's Up) at 56; NES_ROM2, a
# second game if given (a 32K program, say), once on a 400/800 with a Joy2B+ in
# port 1, its button 2 (pad 1's B: Task E3, the pot line POKEY scans); NES_ROM3,
# a banked game if given (Task D3: Super Mario Bros - Duck
# Hunt, mapper 66, switches its 8K of graphics twice a frame in its menu from
# frame 9), once on an 800XL with SELECT; NES_ROM4, an MMC1 game if given
# (Task D4: Tetris, mapper 1, its serial loads from frame 1, its legal screen
# at frame 41), once on a PAL 400/800 with START; NES_ROM5, an MMC3 game if given
# (Task D5: Super Mario Bros 3, mapper 4, its banks from the reset, its title's
# curtain and split at frame 41), once on a 400/800 with SELECT:
#   [NES_ROM=GAME.NES [NES_ROM2=GAME2.NES] [NES_ROM3=BANKED.NES] [NES_ROM4=MMC1.NES] [NES_ROM5=MMC3.NES]] tests/sim/video_run.sh [FIELDS] [FIRMWARE.uf2]
# FIELDS: the frame the key goes down (default 30: the firmware's own measure of
# the machine sets the sound's rate from field 21 on, so a run must go past
# that; a run is a minute or two, rp2040js runs ~100 s per simulated second).
# CONTROLS=1 also runs the controls (video_sim.mjs's CTLS: the firmware's RAM,
# the 6502's or a check broken on purpose): each must fail, and for its own
# reason (its message), not for another (a run out of time is another). Needs
# gcc, python3 and node (g++ too for a NES game), and the firmware built
# (build.sh). VIDEO_IMGS=DIR keeps the clips and file system images there (made
# if missing; default a temp dir). Where gcc and python3 aren't beside node (Git
# Bash on Windows), make them first where they are: VIDEO_IMGS=DIR
# tests/sim/video_run.sh mk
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
NF=41		# the field compared with nes_host's picture
for G in "${NES_ROM:-}" "${NES_ROM2:-}" "${NES_ROM3:-}" "${NES_ROM4:-}" "${NES_ROM5:-}"; do	# each game's image and host pictures, by its file name
	NB="$(basename "$G")"
	[ -f "$G" ] && { [ "${1:-}" = mk ] || [ ! -f "$IMGS/fs-$NB.img" ]; } || continue
	"$IMGS/mkflashfs" "$IMGS/fs-$NB.img" "$G" > /dev/null
	NES_ROM="$G" "$HERE/../nes/run_nes_host.sh" "$IMGS/$NB.host" > /dev/null
	"$IMGS/$NB.host/nes_host" "$G" $((NF + 1)) "$IMGS/$NB.host" > /dev/null		# (its picture of frame NF: fNNN-a.pgm)
	mkdir -p "$IMGS/$NB.host/pal" && "$IMGS/$NB.host/nes_host" "$G" $((NF + 1)) "$IMGS/$NB.host/pal" pal > /dev/null	# (PAL's lines, 0-238)
done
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
# RESET at frame 8, held 150 ms (the player back from the OS's warm start, the field it was in again), and the trace; the trace alone
run clip machine=ntsc fields="$FIELDS" reset=8 vtrace
run clip machine=ntsc xl fields="$FIELDS" reset=8 vtrace
run clip machine=ntsc fields="$FIELDS" vtrace
# the cart's button in mid-picture (60 ms; on PAL 300 ms at a blank line): the menu back by the real OS's cold start
run clip machine=ntsc button=12:150:37 hold=60
run clip machine=ntsc xl button=12:150:37 hold=60
run clipp machine=pal button=12:250:5 hold=300
# core 1 faulting in a read it serves (fault1=: a HardFault in place of its next instruction once it has made D0-D7
# outputs): hardfault_report lets go of D0-D7 within 2 us, and nothing drives them again
run clip machine=ntsc fields="$FIELDS" fault1=8
# a NES game: the emulator on core 0 a field a NES frame, every pin on every cycle, field NF's picture the host's
if [ -f "${NES_ROM:-}" ]; then
	nrun() {		# (machine=pal: the host's PAL picture)
		NB="$(basename "$1")"; H="$IMGS/$NB.host"; case " $* " in *" machine=pal "*) H="$H/pal";; esac
		echo "### $NB ${*:2}"; node "$HERE/video_sim.mjs" "$UF2" "${UF2%.uf2}.elf.map" "$IMGS/fs-$NB.img" "$@" host="$H/$(printf 'f%03d' $NF)-a.pgm" fields=$((NF + 4))
	}
	nrun "$NES_ROM" machine=ntsc
	nrun "$NES_ROM" machine=pal			# (PAL ANTIC: 239 lines, 8-246; the JVB on 247)
	nrun "$NES_ROM" machine=ntsc xl key=fire
	nrun "$NES_ROM" machine=ntsc miss=$((NF + 6))		# the player gone at a marker it missed: QUIT with no stop ends the session
	nrun "$NES_ROM" machine=ntsc fault1=8				# core 1 faulting in a read it serves: D0-D7 let go
	nrun "$NES_ROM" machine=ntsc pause=$((NF + 4)) key=up2 fields=$((NF + 15))		# P: a pause and its end, after the compared fields
	[ ! -f "${NES_ROM2:-}" ] || nrun "$NES_ROM2" machine=ntsc key=joy2
	[ ! -f "${NES_ROM3:-}" ] || nrun "$NES_ROM3" machine=ntsc xl key=select
	[ ! -f "${NES_ROM4:-}" ] || nrun "$NES_ROM4" machine=pal key=start
	[ ! -f "${NES_ROM5:-}" ] || nrun "$NES_ROM5" machine=ntsc key=select
else
	echo "SKIP video_run's NES game: set NES_ROM"
fi
[ -n "${CONTROLS:-}" ] || { echo "video_run: PASS"; exit 0; }
# The controls, each at settings an unbroken run passes in the time it is
# given (maxms: 1.5 to 1.9 times what it takes, at most 0.22 s of the Pico's
# time for 6 fields, 0.26 s for 8, 0.58 s for 24; checked 2026-12-18):
# core 0's lines a field (PAL ANTIC told NTSC; a mixed machine's lines from its
# GTIA: v0.3.1's rule), a mixed machine's hues from its ANTIC, the display
# list, a picture byte, the checks' expected sound, WSYNC released early, a file of the
# other standard expected unmapped; the firmware's step a bit off (fields 5-20:
# no sample moves, only the step check sees it); the first field's sound
# expected unfaded; a packed file's flag cleared in the firmware's RAM (its
# sound read a byte a sample); a mode 2 file's mode made 1 there (played as
# APAC: lines swapped, mode 11)
for ctl in pal262 dlist badpic snd wsync nofade; do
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
# RESET with the cart gone from the OS's sight ($BFFC $FF: the player never comes back); the raw ring's word flipped; the
# cart's button with gone's jump through the window (cart code at the button, as every line was before v0.3.8: the 6502
# runs the floating bus), with gone's mute left out, and with the hand-back left out (COLDSV with the menu not served)
run clip machine=ntsc fields=24 reset=8 ctl=nocart
run clip machine=ntsc fields=10 maxms=1500 vtrace ctl=raw
for ctl in fromcart nomute nohand; do
	run clip machine=ntsc button=12:150:37 hold=60 ctl=$ctl
done
# a NES game: the pin check given D0 an output in a cycle not a cart read (the firmware untouched); a byte of field NF's
# window flipped in the firmware's RAM once built, before it's shown (not the host's picture); the checks wanting GTIA 9
# on the odd fields too (no HIP), and pad 1's A with the key's buttons; field NF's bottom slot's next made itself in the
# firmware's RAM once NF + 1 is published (the frame after begins on a bottom view; core 1 then stays there: 1.1 s)
if [ -f "${NES_ROM:-}" ]; then
	for ctl in pin nespic hip pads; do nrun "$NES_ROM" machine=ntsc ctl=$ctl; done
	nrun "$NES_ROM" machine=ntsc ctl=nesbot maxms=1100
fi
echo "video_run: PASS"
