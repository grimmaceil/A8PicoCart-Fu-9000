#!/bin/bash
# The real firmware (both rp2040js cores) playing made-up clips on a simulated
# Atari 400/800 (video_sim.mjs): two version 1 files (release v0.3's format)
# and two version 2 files (25 pictures a second with NTSC's sound rate, 29.97
# with PAL's), each on an NTSC and a PAL machine; the two mixed machines (an
# NTSC ANTIC with a PAL GTIA, and the other way round); a clip on a machine
# 1% slow and one on a machine 1% fast; a clip of 5 pictures (0.2 s) that
# must go round twice, on a PAL machine (its step not 1.0 from field 19); a
# clip with the sound packed (29.97 pictures a second: records of 523 and 524
# samples) and a mode 2 clip (hi-res grey, PAL, packed), each on an NTSC and a
# PAL machine; and a packed clip of 5 pictures that must go round twice (its
# last group's spare samples, then the first record again, no fade); RESET in
# mid-video on a 400/800 and an 800XL (the real OS ROMs: tests/altirra/roms);
# and the cart's button in mid-video (button=: the Pico in
# reset with the bus floating, then a second Pico from its SRAM) on a 400/800
# (the reset sled first), an 800XL and a PAL 400/800: the 6502 in its RAM,
# POKEY muted, the menu by itself; core 1 faulting in a read it serves
# (fault1=): D0-D7 let go at once, never driven again; and a NES game (NES_ROM:
# the user's, never in the repo; a SKIP line without it) played in HIP through
# the NES player (nplayer: its inputs through the inter-core
# FIFO and vid_in_irq to the emulator's pads) on a 400/800 and an 800XL,
# fields 40 and 41's windows compared with nes_host's frame 41's A and B (built
# by tests/nes/run_nes_host.sh; Pac-Man's first picture is its frame 36; one to
# one since v0.0.14: NTSC's NES lines 8-231, PAL's 0-238 in a second run on a
# PAL machine, nes_host's pal pictures; a field over two slots), the
# key at frame 45 whatever FIELDS (START: both pads' Start; on the 800XL fire:
# pad 1's A), then ESC, the stop; once with the player's marker read missed at
# frame 47 instead (VID_QUIT with no stop: the session ends by it), once with
# core 1 faulting at frame 8, and once with P pressed at frame 45 and again at
# 52 (a pause and its end) before stick 2's up (pad 2's Up) at 56, and once with
# Z at 20 (nes_host's aspect pictures); NES_ROM2, a
# second game if given (a 32K program, say), once on a 400/800 with a Joy2B+ in
# port 1, its button 2 (pad 1's B: Task E3, the pot line POKEY scans); NES_ROM3,
# a banked game if given (Task D3: Super Mario Bros - Duck
# Hunt, mapper 66, switches its 8K of graphics twice a frame in its menu from
# frame 9), once on an 800XL with SELECT; NES_ROM4, an MMC1 game if given
# (Task D4: Tetris, mapper 1, its serial loads from frame 1, its legal screen
# at frame 41), once on a PAL 400/800 with SPACE; NES_ROM5, an MMC3 game if given
# (Task D5: Super Mario Bros 3, mapper 4, its banks from the reset, its title's
# curtain and split at frame 41), once on a 400/800 with SELECT; and the Game
# Boy's and the 2600's sessions (cplayer), on the made-up games of tests/gb/mkgb.py
# and tests/vcs/mka26.py (GB_ROM, A26_ROM: a game of the user's each, if given):
# every line of every field, its 160 pixels' colours and its sound, compared with
# tests/cores' harness (the firmware's own core on the PC) given the same keys
# (cvruns), NTSC, PAL and mixed, on a 400/800 and an 800XL, miss=, fault1= and a
# pause with a key in it; and the Master System's (nplayer, HIP: as the NES's), on
# the made-up games of tests/sms/mksms.py (SMS_ROM: a game of the user's, if
# given), fields 41 and 42's windows compared with tests/sms/host.c's picture;
# and the music session (cplayer's third) on the made-up tunes of
# tests/music/mkmod.py, mkmos.py, mkgbs.py, mkay.py, mkspc.py and mkmp3.py, a folder of six files, three of a tune alone,
# one of a SID, a SAP and an NSF, one of the heaviest GBS and a SID, one of VGZ, YM, PT3 and AY (the simulated Atari starts a folder's first file): every
# line's bytes, PRIOR, COLBK and level compared with tests/music's harness given
# the same keys (each once: right, left, up, down, fire, SPACE, C, P, ESC), a
# change of tune over a file its core refuses, RESET with core 1 on a top and on a
# bottom slot, the cart's button:
#   [NES_ROM=GAME.NES [NES_ROM2=GAME2.NES] [NES_ROM3=BANKED.NES] [NES_ROM4=MMC1.NES] [NES_ROM5=MMC3.NES]] [GB_ROM=GAME.GB] [A26_ROM=GAME.A26] [SMS_ROM=GAME.SMS] tests/sim/video_run.sh [FIELDS] [FIRMWARE.uf2]
# FIELDS: the frame the key goes down (default 30: the firmware's own measure of
# the machine sets the sound's rate from field 19 on, so a run must go past
# that; a run is a minute or two, rp2040js runs ~100 s per simulated second).
# JOBS=N (default 4) runs go at once, a node of ~0.5 GB each; a run's lines are printed whole as it ends.
# LIST=FILE: no run here, their arguments to FILE, a line each, for the bench (tests/bench.py video --runs FILE; from
# WSL, / at a path's start to //wsl.localhost/Ubuntu/): 387 s on the PC alone, the bench has 64 slots.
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
# tone.nes (with a NES game given: its runs need g++; made as the images are: mk, or a folder without its image): a made-up program, no game's code, that sounds from its first frame, for the sound check of
# the NES's runs (video_sim.mjs: a line's level the PC core's), as the user's games are silent in the 42 frames compared. A white screen (the
# backdrop, so the picture isn't blank); pulse 1 A4 at 50 %, pulse 2 E5 at 25 %, the noise at period 202, each held; the triangle's A2 ended
# by its linear counter after 6 frames, on its step from then; then a jump to itself. 16K of program at $C000, 8K of empty graphics, mapper 0
[ ! -f "${NES_ROM:-}" ] || { [ "${1:-}" != mk ] && [ -f "$IMGS/fs-tone.nes.img" ]; } || python3 - "$IMGS/tone.nes" <<'PY'
import sys
w = [(0x2006, 0x3F), (0x2006, 0x00), (0x2007, 0x30), (0x2006, 0x00), (0x2006, 0x00), (0x2001, 0x0A), (0x4015, 0x0F),
	(0x4000, 0xB8), (0x4001, 0x08), (0x4002, 0xFD), (0x4003, 0x08), (0x4004, 0x76), (0x4005, 0x08), (0x4006, 0xA9), (0x4007, 0x08),
	(0x4008, 0x18), (0x400A, 0xFB), (0x400B, 0x09), (0x400C, 0x34), (0x400E, 0x08), (0x400F, 0x08)]
c = b'\x78' + b''.join(bytes([0xA9, v, 0x8D, a & 255, a >> 8]) for a, v in w)		# SEI; LDA #v, STA a
c += bytes([0x4C, len(c) & 255, 0xC0])		# JMP to itself
open(sys.argv[1], 'wb').write(b'NES\x1a\x01\x01' + bytes(10) + c + bytes(16378 - len(c)) + bytes.fromhex('00C000C000C0') + bytes(8192))
PY
# save.nes: 8K of cartridge RAM and a battery, a white screen: the RAM filled from its first byte + 1 on, as mkgb.py's save.gb (saved=)
[ ! -f "${NES_ROM:-}" ] || { [ "${1:-}" != mk ] && [ -f "$IMGS/fs-save.nes.img" ]; } || python3 - "$IMGS/save.nes" <<'PY'
import sys
c = b'\x78' + b''.join(bytes([0xA9, v, 0x8D, a & 255, a >> 8]) for a, v in ((0x2006, 0x3F), (0x2006, 0), (0x2007, 0x30), (0x2006, 0), (0x2006, 0), (0x2001, 0x0A)))
c += bytes.fromhex('AD0060 18 6901 8500 A900 8501 A960 8502 A000')			# first = $6000's + 1 in 0; the pointer in 1, 2
c += bytes.fromhex('A500 9101 18 6901 C8 D0F8 E600 E602 A502 C980 D0EC')		# a page; the next, its first byte one more
c += bytes([0x4C, len(c) & 255, 0xC0])
open(sys.argv[1], 'wb').write(b'NES\x1a\x01\x01\x02' + bytes(9) + c + bytes(16378 - len(c)) + bytes.fromhex('00C000C000C0') + bytes(8192))
PY
# eq/SETTINGS.SAV: every filter on (save.h's set_t and its CRC), for the runs of eq.nes (tone.nes), eq.gb and eq.sms: the levels are the host programs', made with the same file
mkdir -p "$IMGS/eq"; python3 -c 'import sys, zlib; s = bytes((6, 250, 6, 250, 6, 250, 6, 1, 3, 3, 0, 0, 0, 0, 0, 3, 0, 0)); sys.stdout.buffer.write(s + bytes(2) + zlib.crc32(s).to_bytes(4, "little"))' > "$IMGS/eq/SETTINGS.SAV"
[ ! -f "$IMGS/tone.nes" ] || cp "$IMGS/tone.nes" "$IMGS/eq.nes"
NF=41		# the field compared with nes_host's picture
for G in "${NES_ROM:-}" "${NES_ROM2:-}" "${NES_ROM3:-}" "${NES_ROM4:-}" "${NES_ROM5:-}" "$IMGS/tone.nes" "$IMGS/save.nes" "$IMGS/eq.nes"; do	# each game's image and host pictures, by its file name
	NB="$(basename "$G")"
	[ -f "$G" ] && { [ "${1:-}" = mk ] || [ ! -f "$IMGS/fs-$NB.img" ]; } || continue
	E=(); unset SETTINGS; [ "$NB" != eq.nes ] || { E=("$IMGS/eq/SETTINGS.SAV"); export SETTINGS="$E"; }
	"$IMGS/mkflashfs" "$IMGS/fs-$NB.img" "$G" "${E[@]}" > /dev/null
	NES_ROM="$G" "$HERE/../nes/run_nes_host.sh" "$IMGS/$NB.host" > /dev/null
	"$IMGS/$NB.host/nes_host" "$G" $((NF + 1)) "$IMGS/$NB.host" > /dev/null		# (its picture of frame NF: fNNN-a.pgm)
	mkdir -p "$IMGS/$NB.host/pal" && "$IMGS/$NB.host/nes_host" "$G" $((NF + 1)) "$IMGS/$NB.host/pal" pal > /dev/null	# (PAL's lines, 0-238)
	mkdir -p "$IMGS/$NB.host/aspect" && "$IMGS/$NB.host/nes_host" "$G" $((NF + 1)) "$IMGS/$NB.host/aspect" aspect > /dev/null	# (the aspect view's)
done
unset SETTINGS
# the Game Boy's, the 2600's and the Master System's runs, as the function $1 takes them (first cvmk, the PC's part of each, then cvrun): GAME, FRAMES the core makes
# in it, INPUTS the harness's (tests/cores/run.sh's SCRIPT), the run's options. A key down in field K, read at its end, is in frame K + 3's
# inputs and out of frame K + 6's (keys=: a new key's, that frame's alone); P at field F: fields F + 3 to F + 9 are the pause's, so from
# then on frame N is field N + 7's, and a key pressed in it is frame F + 3's. ESC goes down 3 fields after key=. (mkgb.py's games show no pad:
# key= is then video_sim's to check alone, in the core's inputs.) A Master System's INPUTS are tests/sms/host.c's ("FRAME:P=XX", XX the NES's
# byte; Z: the aspect view's pictures, keys=20:key in the run), its FRAMES 43: host.c writes the last picture drawn, frame 41's, as f042, and it shows in fields 41 and 42.
cvruns() {
	# all of mbc1's first 50 frames: the LCD off, off from mid-screen, splits, both layouts, darker and brighter, its first sound at 37
	$1 mbc1.gb 53 "10:k=17 13:k=E 17:k=17 23:k=F 26:k=17 36:k=E" machine=ntsc key=shift fields=46 keys=7:key,10:minus,14:key,20:equals,23:key,33:minus
	$1 mbc5.gbc 22 "14:k=17" machine=pal key=joy2 fields=14 keys=11:key
	$1 mbc3.gb 20 "" machine=ntsc xl key=fire fields=13		# (2 MB, the most there is)
	$1 mmm01x.gb 44 "" machine=ntsc xl key=fire fields=37		# (an MMM01: starts in the last 32K; what its banks gave is on screen from 34)
	$1 worst.gb 24 "15:k=17" machine=ntsc pause=12 keys=17:key key=up fields=24
	$1 worst.gb 24 "15:k=17" machine=ntsc menu=12 keys=17:key key=up fields=24
	$1 worst.gb 20 "" machine=ntsc miss=12
	$1 eq.gb 60 "" machine=ntsc fields=54		# (every filter on: the harness's levels, no field late)
	$1 eq.sms 43 "" machine=ntsc fields=46
	$1 worst.gb 14 "" machine=ntsc fault1=8
	$1 tia.a26 18 "15:3=6 18:3=7" machine=ntsc key=start fields=12		# (RESET)
	$1 hb0.a26 18 "15:4=F7 18:4=FF" machine=ntsc key=shift fields=12		# (the second buttons by the keys: port 1's, port 2's)
	$1 hb0.a26 18 "15:4=FB 15:5=21 18:4=FF" machine=ntsc xl key=space fields=12
	$1 tia.a26 18 "15:1=0 18:1=1" machine=ntsc gtia=pal xl key=fire fields=12
	$1 tia.a26 20 "7:k=0 10:k=28 13:k=12 17:0=FE 20:0=FF" machine=pal key=up fields=14 keys=4:l,7:r,10:c
	$1 tia.a26 20 "11:k=12 16:2=0 19:2=1" machine=ntsc pause=8 keys=13:c key=fire2 fields=20
	$1 tia.a26 20 "11:k=12 16:2=0 19:2=1" machine=ntsc menu=8 keys=13:c key=fire2 fields=20
	$1 tia.a26 20 "7:k=3E 17:0=FE 20:0=FF" machine=ntsc key=up2 fields=14 keys=4:s		# (S: port 2's stick is player 1's)
	$1 pots.a26 18 "3:6=1 3:7=1 15:6=E4 18:6=1" machine=ntsc key=joy2 fields=12		# (a Joy2B+: its two pot lines up from the first read on)
	$1 pal.a26 20 "17:3=6 20:3=7" machine=pal gtia=ntsc key=start fields=14		# (known as a PAL game by its frame 8: other rows, other hues)
	$1 3f512k.a26 16 "" machine=ntsc key=shift fields=10		# (512K: banks from all of it)
	# (the menu's type list: a 4K and an 8K .BIN, "Atari 2600")
	$1 tia.bin 18 "15:3=6 18:3=7" machine=ntsc key=start fields=12
	$1 f8.bin 16 "" machine=ntsc xl key=esc fields=12
	$1 tia.a26 20 "" machine=ntsc miss=12
	$1 tia.a26 14 "" machine=ntsc fault1=8
	[ ! -f "${GB_ROM:-}" ] || $1 "$GB_ROM" 50 "46:p=8 49:p=0" machine=ntsc key=start fields=43
	[ ! -f "${A26_ROM:-}" ] || $1 "$A26_ROM" 50 "46:3=6 49:3=7" machine=ntsc key=start fields=43
	$1 split.sms 43 "" machine=ntsc key=joy2 fields=46		# (line interrupts; a picture that moves: another frame's isn't this one's)
	$1 split.sms 43 Z machine=ntsc key=joy2 fields=46 keys=20:key		# (Z at field 20: the aspect view's two fields)
	# every button of both pads, RESET, two PAUSEs: the game shows what it saw of them, and where in the frame a PAUSE came (from field 21 on: it starts four fields in, sms_core.c's boot)
	$1 keys.sms 43 "24:1=11 24:2=11 26:1=00 26:2=00 27:1=22 27:2=22 29:1=00 29:2=00 30:1=48 30:2=48 32:1=00 32:2=00 33:1=84 33:2=84 35:1=00 35:2=00 36:1=08 36:2=08 38:1=00 38:2=00" machine=ntsc xl key=fire fields=46 \
		keys=21:up,21:fire,21:up2,21:fire2,24:down,24:shift,24:down2,24:space,27:left,27:start,27:left2,30:right,30:select,30:right2,33:start
	$1 tall.sms 43 "" machine=pal key=select fields=46		# (224 lines, on a PAL ANTIC's 239)
	$1 tall.sms 43 Z machine=pal key=select fields=46 keys=20:key
	$1 drop.sms 43 "" machine=ntsc xl key=select fields=46		# (192 lines, 14 frames after 224: black above and below)
	$1 pak4.sms 43 "" machine=ntsc miss=48		# (1 MB, the most there is)
	$1 split.sms 43 "" machine=ntsc menu=46 key=up2 fields=57
	# battery RAM (saved=BYTES:FIRST[:LENGTH], video_sim.mjs): a save of 32K and a clock's 48 bytes, all $EE, goes on at $EF and keeps its tail; a
	# Master System's of 8K becomes 16K; no battery: the drive isn't touched; a full drive: the menu's message, and all as it was
	$1 save.gb 28 "" machine=ntsc key=shift fields=20 saved=32768:239:32816
	$1 save.sms 43 "" machine=ntsc xl key=select fields=46 saved=16384:239
	$1 save.gb 48 "" machine=ntsc xl key=shift fields=86 savenow=17 saved=32768:239:32816		# (the pause's Save prefs, in the session: core 1 beside the flash writes, both loops)
	$1 save.gb 48 "" machine=ntsc key=shift fields=86 savenow=17 saved=32768:239:32816
	$1 card.a26 20 "" machine=ntsc xl key=fire fields=14 saved=card		# (the 2600's memory card: a new /SAVEKEY.SAV, one byte of it written)
	$1 nosave.gb 20 "" machine=pal key=shift fields=12 saved=none
	$1 full.gb 20 "" machine=ntsc xl key=shift fields=12 saved=full
	[ ! -f "${SMS_ROM:-}" ] || $1 "$SMS_ROM" 43 "" machine=ntsc key=start fields=46
	# music: INPUTS tests/music/run.sh's SCRIPT; a key's pad (p) is up again in frame K + 5 (keys=) or K + 6 (key=). A change of tune: frame K + 3 fades, K + 4 is
	# silent, however long the next one takes to open (video_sim counts the fields shown)
	$1 tune1.mod 42 "8:p=1 10:p=0 13:k=21 18:k=12 23:p=10 25:p=0" machine=ntsc key=esc fields=36 keys=5:fire,10:space,15:c,20:right		# (right: over tune1b.mod, refused, to tune2.mod)
	$1 tune1.mod 42 "8:p=80 10:p=0 12:p=80 14:p=0 16:p=80 18:p=0 20:p=10 22:p=0 29:p=20 31:p=0 37:p=1 40:p=0" machine=pal key=fire fields=34 keys=5:down,9:down,13:down,17:right,26:left		# (over the time and the loop to Tune: the file's second song and back)
	$1 tune1.mod 64 "8:p=40 10:p=0 12:p=40 14:p=0 16:p=40 18:p=0 20:p=10 22:p=0 24:p=40 26:p=0 28:p=10 30:p=0 32:p=40 34:p=0 36:k=21 40:p=40 42:p=0 44:p=10 46:p=0 48:p=80 50:p=0 52:p=1 55:p=0" machine=ntsc key=fire fields=49 keys=5:up,9:up,13:up,17:right,21:up,25:right,29:up,33:space,37:up,41:right,45:down		# (the low and the high pass, the equalizer: two bands, and back)
	$1 tune1.mod 34 "8:p=80 10:p=0 12:p=10 14:p=0" machine=ntsc key=esc fields=24 keys=5:down,9:right		# (the time: 10 seconds on)
	$1 tuneS.mod 42 "8:p=80 10:p=0 12:p=80 14:p=0 16:p=80 18:p=0 20:p=80 22:p=0 24:p=10 26:p=0" machine=ntsc key=esc fields=32 keys=5:down,9:down,13:down,17:down,21:right saved=1:2		# (the phosphor saver: off by /SETTINGS.SAV, to 5 minutes, kept)
	$1 tune1.mod 52 "8:p=40 10:p=0 12:p=40 14:p=0 16:p=20 18:p=0 20:p=20 22:p=0 24:p=20 26:p=0 28:p=20 30:p=0 36:p=20 38:p=0 40:p=20 42:p=0" machine=ntsc key=esc fields=42 keys=5:up,9:up,13:left,17:left,21:left,25:left,33:left,37:left		# (from the first picture back: nothing, the heat map, the landscape, the spectrum, the fine scopes in mode E, the dance floor)
	$1 tune1.mod 82 "8:k=1C 21:p=10 23:p=0 27:p=1 29:p=0 35:p=10 37:p=0 41:k=1C 55:p=40 57:p=0 61:p=1 63:p=0" machine=ntsc key=esc fields=76 keys=5:esc,18:right,24:fire,32:right,38:esc,52:up,58:fire		# (the list with the tune going on: its last entry, a text, read and left; the tune over it, of the other overlay)
	$1 tuneE.mp3 34 "8:p=80 10:p=0 12:p=10 14:p=0" machine=pal xl key=esc fields=24 keys=5:down,9:right
	$1 tune1.mod 40 "" machine=ntsc key=esc fields=30 saver=3		# (the menu's screen saver, no tune: ESC, fire; back in the menu the bar is where it was)
	$1 tune1.mod 40 "29:p=1 32:p=0" machine=pal xl key=fire fields=26 saver=77
	$1 tune1.mod 34 "11:p=20 13:p=0 29:k=21" machine=ntsc gtia=pal xl key=space fields=26 keys=8:left		# (round the folder's end: tune4.psid, the other overlay)
	$1 tune3.ahx 32 "8:k=12 12:p=10 14:p=0 27:p=1 30:p=0" machine=pal xl key=fire fields=24 keys=5:c,9:right		# (alone in its folder: itself again)
	$1 tune4.psid 34 "11:p=10 13:p=0 22:p=10 24:p=0 30:k=21" machine=ntsc key=space fields=27 keys=8:right,19:right		# (to tune5.sap, then tune6.nsf)
	$1 tune5.sap 26 "11:p=20 13:p=0 22:p=1 25:p=0" machine=pal xl key=fire fields=19 keys=8:left		# (round the end to the NSF; a PAL machine's 312 lines)
	$1 tune7.gbs 38 "8:p=80 10:p=0 12:p=80 14:p=0 16:p=20 18:p=0 33:p=1 36:p=0" machine=pal key=fire fields=30 keys=5:down,9:down,13:left
	$1 tune8.gbs 34 "11:p=10 13:p=0 22:p=10 24:p=0 30:k=21" machine=ntsc xl key=space fields=27 keys=8:right,19:right		# (to tune9.sid and round)
	$1 tuneA.vgz 34 "11:p=10 13:p=0 22:p=10 24:p=0 30:k=21" machine=ntsc key=space fields=27 keys=8:right,19:right		# (to tuneB.ym, tuneC.pt3)
	$1 tuneA.vgz 34 "11:p=20 13:p=0 29:k=21" machine=pal xl key=space fields=26 keys=8:left		# (round to tuneD.ay)
	$1 tuneE.mp3 34 "11:p=10 13:p=0 29:k=21" machine=ntsc key=space fields=26 keys=8:right		# (to tuneF.mp3, 5.7 MB)
	$1 tuneE.mp3 34 "11:p=20 13:p=0 29:k=21" machine=pal xl key=space fields=26 keys=8:left		# (round to tuneG.mp3)
	$1 tuneH.spc 34 "11:p=10 13:p=0 29:k=21" machine=ntsc xl key=space fields=26 keys=8:right		# (the heaviest; to tuneI.spc)
	$1 tuneH.spc 34 "11:p=20 13:p=0 29:k=21" machine=pal key=space fields=26 keys=8:left
	$1 tuneJ.vgm 34 "11:p=10 13:p=0 29:k=21" machine=ntsc key=space fields=26 keys=8:right		# (the Mega Drive's, with samples; to tuneK.vgz)
	$1 tuneJ.vgm 34 "11:p=20 13:p=0 29:k=21" machine=pal xl key=space fields=26 keys=8:left		# (round to tuneL.vgm, the heaviest)
	$1 tuneD.ay 38 "8:p=80 10:p=0 12:p=80 14:p=0 16:p=10 18:p=0 33:p=1 36:p=0" machine=ntsc key=fire fields=30 keys=5:down,9:down,13:right
	$1 tune1.mod 30 "11:k=A 16:k=12 19:k=A 25:p=1 28:p=0" machine=ntsc keys=8:p,13:c,16:p key=fire fields=22		# (its own pause: silence, the pictures go on)
	$1 tune1.mod 26 "" machine=ntsc xl key=esc fields=20 reset=8:100		# (RESET in line 100: core 1 on a top slot)
	$1 tune1.mod 26 "" machine=ntsc xl key=esc fields=20 reset=8:230 odd		# (on a bottom one)
	$1 tune1.mod 26 "" machine=ntsc key=esc fields=20 reset=8 odd
	$1 tune1.mod 26 "" machine=ntsc button=12:150:37 hold=60
	$1 tune1.mod 26 "" machine=ntsc xl button=12:150:37 hold=60
	[ "$1" = cvmk ] || [ -n "${CONTROLS:-}" ] || return 0
	# the controls: field 10's picture, its row 100's colours, its line 100's sound changed in the firmware's RAM (the harness alone sees
	# it); pad 1's A wanted too; D0 an output in a cycle not the cart's; the display list's first byte; WSYNC released early
	for ctl in cvpic cvcol cvsnd pads pin; do $1 mbc5.gbc 18 "" machine=ntsc key=shift fields=12 ctl=$ctl; done
	for ctl in cvpic cvcol cvsnd dlist wsync; do $1 tia.a26 18 "" machine=ntsc key=joy2 fields=12 maxms=900 ctl=$ctl; done
	for ctl in nespic hip pads "nesbot maxms=1100"; do $1 split.sms 43 "" machine=ntsc fields=46 ctl=$ctl; done		# (the NES's, below)
	# a tune's field 10: a byte of its picture, line 100's PRIOR, an AUDC; field 10 played twice, sound and all (an underrun); a RESET on a bottom slot with nothing let off
	for ctl in cvpic cvcol cvsnd again pin; do $1 tune1.mod 18 "" machine=ntsc key=esc fields=12 maxms=900 ctl=$ctl; done
	$1 tune1.mod 26 "" machine=ntsc key=esc fields=20 reset=8 odd ctl=strict
}
cvname() {		# R the game's file, M the machine (VID_M_*), H where its pictures are: by the file, the frames, the inputs and the machine
	R="$1"; [ -f "$R" ] || R="$IMGS/cv/$1"
	NB="$(basename "$R")" M=4; case " $* " in *" machine=pal "*) M=1;; esac
	case " $* " in *" gtia=pal "*) M=$((M & 1));; *" gtia=ntsc "*) M=$((M | 4));; esac
	export SAVER="$(echo " $*" | sed -n 's/.* saver=\([0-9]*\).*/\1/p')"
	H="$IMGS/cv/$NB-$(echo "$2 $M $3$SAVER" | cksum | cut -d' ' -f1)"
}
cvmk() {
	cvname "$@"
	[ -n "$MK" ] || { [ ! -f "$H/host.txt" ] && [ ! -f "$H" ]; } || return 0
	case "$NB" in tune*)		# (tune1.mod's folder: a refused file and a text too; H the harness's records, a file)
		F=("$R"); case $NB in tune1.mod) F=("$IMGS"/cv/{tune1.mod,tune1b.mod,tune2.mod,tune3.ahx,tune4.psid,tunes.txt});; tune4*) F=("$IMGS"/cv/{tune4.psid,tune5.sap,tune6.nsf});; tune5*) F=("$IMGS"/cv/{tune5.sap,tune6.nsf});; tuneS*) F+=("$IMGS/cv/p/SETTINGS.SAV");; tune8*) F=("$IMGS"/cv/{tune8.gbs,tune9.sid});; tuneA*) F=("$IMGS"/cv/{tuneA.vgz,tuneB.ym,tuneC.pt3,tuneD.ay});; tuneE*) F=("$IMGS"/cv/{tuneE.mp3,tuneF.mp3,tuneG.mp3});; tuneH*) F=("$IMGS"/cv/{tuneH.spc,tuneI.spc});; tuneJ*) F=("$IMGS"/cv/{tuneJ.vgm,tuneK.vgz,tuneL.vgm});; esac
		"$IMGS/mkflashfs" "$IMGS/fs-$NB.img" "${F[@]}" > /dev/null
		K="$(echo " $*" | sed -n 's/.* fields=\([0-9]*\).*/\1/p')"; case " $* " in *" key=esc "*) K=$((K + 3));; *) K=$((K + 6));; esac		# (ESC, the player's own key: the list, and 9 fields on the end)
		SCRIPT="$3 $K:k=1C $((K + 9)):k=1C" MACH=$M BIN="$IMGS/cv/mus.host" bash "$HERE/../music/run.sh" "$IMGS/fs-$NB.img" "/$NB" $(($2 + 9)) "$H" > /dev/null; return;; esac
	F=("$R"); case $NB in save.gb) F+=("$IMGS"/cv/48/SAVE.SAV);; save.sms) F+=("$IMGS"/cv/8K/SAVE.SAV);; full.gb) F+=(+8);; eq.*) F+=("$IMGS/eq/SETTINGS.SAV");; esac		# (+8: 4K free)
	"$IMGS/mkflashfs" "$IMGS/fs-$NB.img" "${F[@]}" > /dev/null
	case "$NB" in *.[aA]26 | *.[bB][iI][nN]) C=vcs;; *.[sS][mM][sS]) mkdir -p "$H"; "$IMGS/cv/sms.host" "$R" $2 "$3" $2 "$H" > "$H/host.txt"; return;; *) C=gb;; esac
	SETTINGS="$([ "$NB" != eq.gb ] || echo "$IMGS/eq/SETTINGS.SAV")" SCRIPT="$3" MACH=$M SHOTS="$(seq -s ' ' 0 $(($2 - 1)))" BIN="$IMGS/cv/$C.host" bash "$HERE/../cores/run.sh" $C host "$R" $2 "$H" > /dev/null
}
MK=; [ "${1:-}" != mk ] && [ -d "$IMGS/cv" ] || MK=1
if [ -n "$MK" ]; then
	mkdir -p "$IMGS/cv"; rm -f "$IMGS"/cv/{gb,vcs,mus}.host		# (the cores as they are now)
	python3 "$HERE/../gb/mkgb.py" "$IMGS/cv" > /dev/null
	python3 "$HERE/../vcs/mka26.py" "$IMGS/cv" > /dev/null
	python3 "$HERE/../sms/mksms.py" "$IMGS/cv" > /dev/null
	python3 "$HERE/../music/mkmod.py" "$IMGS/cv" > /dev/null
	mkdir -p "$IMGS/cv/p"; cp "$IMGS/cv/tune1.mod" "$IMGS/cv/tuneS.mod"; python3 -c 'import sys, zlib; s = bytearray(18); s[11] = 1; s[15] = 3; sys.stdout.buffer.write(s + bytes(2) + zlib.crc32(s).to_bytes(4, "little"))' > "$IMGS/cv/p/SETTINGS.SAV"		# (save.h's set_t: the phosphor saver off, the rest as at first)
	mkdir -p "$IMGS/mos"; python3 "$HERE/../music/mkmos.py" "$IMGS/mos"; cp "$IMGS/mos/three.sid" "$IMGS/cv/tune4.psid"; cp "$IMGS/mos/b.sap" "$IMGS/cv/tune5.sap"; cp "$IMGS/mos/bank.nsf" "$IMGS/cv/tune6.nsf"
	python3 "$HERE/../music/mkgbs.py" "$IMGS/mos"; cp "$IMGS/mos/four.gbs" "$IMGS/cv/tune7.gbs"; cp "$IMGS/mos/worst.gbs" "$IMGS/cv/tune8.gbs"; cp "$IMGS/mos/three.sid" "$IMGS/cv/tune9.sid"
	mkdir -p "$IMGS"/ay/{vgm,ay}; python3 "$HERE/../music/mkay.py" "$IMGS/ay"; cp "$IMGS/ay/vgm/chord.vgz" "$IMGS/cv/tuneA.vgz"; cp "$IMGS/ay/ay/sid.ym" "$IMGS/cv/tuneB.ym"; cp "$IMGS/ay/ay/one.pt3" "$IMGS/cv/tuneC.pt3"; cp "$IMGS/ay/ay/three.ay" "$IMGS/cv/tuneD.ay"
	cp "$IMGS/ay/vgm/pcm.vgm" "$IMGS/cv/tuneJ.vgm"; cp "$IMGS/ay/vgm/md.vgz" "$IMGS/cv/tuneK.vgz"; cp "$IMGS/ay/vgm/worst.vgm" "$IMGS/cv/tuneL.vgm"
	python3 "$HERE/../music/mkmp3.py" "$IMGS/mp3" && cp "$IMGS/mp3/tag_big.mp3" "$IMGS/cv/tuneE.mp3" && cp "$IMGS/mp3/gap_big.mp3" "$IMGS/cv/tuneF.mp3" && cp "$IMGS/mp3/dice_44100_both.mp3" "$IMGS/cv/tuneG.mp3"
	mkdir -p "$IMGS/spc"; python3 "$HERE/../music/mkspc.py" "$IMGS/spc" && cp "$IMGS/spc/heavy.spc" "$IMGS/cv/tuneH.spc" && cp "$IMGS/spc/usual.spc" "$IMGS/cv/tuneI.spc"
	gcc -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$FW" "$HERE/../sms/host.c" "$FW"/sms/*.c "$FW/nes_video.c" "$FW/cvideo.c" "$FW/video.c" -o "$IMGS/cv/sms.host"
	mv "$IMGS/cv/mbc5.gb" "$IMGS/cv/mbc5.gbc"
	cp "$IMGS/cv/worst.gb" "$IMGS/cv/eq.gb"; cp "$IMGS/cv/split.sms" "$IMGS/cv/eq.sms"
	cp "$IMGS/cv/save.gb" "$IMGS/cv/full.gb"; mkdir -p "$IMGS"/cv/{48,8K}		# (saves: all $EE)
	head -c 32816 /dev/zero | tr '\0' '\356' > "$IMGS/cv/48/SAVE.SAV"; head -c 8192 /dev/zero | tr '\0' '\356' > "$IMGS/cv/8K/SAVE.SAV"
	for g in tia f8; do cp "$IMGS/cv/$g.a26" "$IMGS/cv/$g.bin"; done
fi
cvruns cvmk
[ "${1:-}" != mk ] || exit 0
FIELDS="${1:-30}"
UF2="${2:-$HERE/../../build/a8_pico_cart.uf2}"
JOBS="${JOBS:-4}" up=0 bad=0
wait1() { wait -n || bad=1; up=$((up - 1)); }
[ -z "${LIST:-}" ] || : > "$LIST"
sim() {		# "WHAT IT'S CALLED" IMAGE FILE [options]: a run, JOBS at once
	[ -z "${LIST:-}" ] || { (IFS=$'\t'; echo "${*:2}") >> "$LIST"; return 0; }
	[ $up -lt $JOBS ] || wait1
	{ r=0; o="$(node "$HERE/video_sim.mjs" "$UF2" "${UF2%.uf2}.elf.map" "${@:2}" 2>&1)" || r=1; printf '### %s\n%s\n' "$1" "$o"; exit $r; } &
	up=$((up + 1))
}
end() { [ -z "${LIST:-}" ] || exit 0; while [ $up -gt 0 ]; do wait1; done; [ $bad = 0 ] && echo "video_run: PASS" || { echo "video_run: FAIL"; exit 1; }; }
run() { c="$1"; shift; sim "$c $*" "$IMGS/fs-$c.img" "$IMGS/$c.A8V" "$@"; }
cvrun() { cvname "$@"; [ ! -f "$H/f042-a.pgm" ] || H="$H/f042-a.pgm"; shift 3; sim "$NB $*" "$IMGS/fs-$NB.img" "$R" "$@" host="$H"; }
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
# RESET at frame 8, held 150 ms: the player back from the OS's warm start, the field it was in again (odd: core 1 on its bottom slot, so a
# resync more)
run clip machine=ntsc fields="$FIELDS" reset=8 odd
run clip machine=ntsc xl fields="$FIELDS" reset=8
# the cart's button in mid-picture (60 ms; on PAL 300 ms at a blank line): the menu back by the real OS's cold start
run clip machine=ntsc button=12:150:37 hold=60
run clip machine=ntsc xl button=12:150:37 hold=60
run clipp machine=pal button=12:250:5 hold=300
# core 1 faulting in a read it serves (fault1=: a HardFault in place of its next instruction once it has made D0-D7
# outputs): hardfault_report lets go of D0-D7 within 2 us, and nothing drives them again
run clip machine=ntsc fields="$FIELDS" fault1=8
# a NES game: the emulator on core 0 a field a NES frame, every pin on every cycle, field NF's picture the host's
if [ -f "${NES_ROM:-}" ]; then
	nrun() {		# (machine=pal: the host's PAL picture; keys=20:key: Z, its aspect one)
		NB="$(basename "$1")"; H="$IMGS/$NB.host"; case " $* " in *" machine=pal "*) H="$H/pal";; *" keys=20:key "*) H="$H/aspect";; esac
		sim "$NB ${*:2}" "$IMGS/fs-$NB.img" "$@" host="$H/$(printf 'f%03d' $NF)-a.pgm" fields=$((NF + 4))
	}
	nrun "$NES_ROM" machine=ntsc
	nrun "$NES_ROM" machine=pal			# (PAL ANTIC: 239 lines, 8-246; the JVB on 247)
	nrun "$NES_ROM" machine=ntsc xl key=fire
	nrun "$NES_ROM" machine=ntsc keys=20:key			# Z at field 20: the compared fields are the aspect view's
	nrun "$NES_ROM" machine=ntsc miss=$((NF + 6))		# the player gone at a marker it missed: QUIT with no stop ends the session
	nrun "$NES_ROM" machine=ntsc fault1=8				# core 1 faulting in a read it serves: D0-D7 let go
	nrun "$NES_ROM" machine=ntsc pause=$((NF + 4)) key=up2 fields=$((NF + 15))		# P: a pause and its end, after the compared fields; M: the menu
	nrun "$NES_ROM" machine=ntsc menu=$((NF + 4)) key=up2 fields=$((NF + 15))
	[ ! -f "${NES_ROM2:-}" ] || nrun "$NES_ROM2" machine=ntsc key=joy2
	[ ! -f "${NES_ROM3:-}" ] || nrun "$NES_ROM3" machine=ntsc xl key=select
	[ ! -f "${NES_ROM4:-}" ] || nrun "$NES_ROM4" machine=pal key=space
	[ ! -f "${NES_ROM5:-}" ] || nrun "$NES_ROM5" machine=ntsc key=select
	nrun "$IMGS/tone.nes" machine=ntsc			# (the made-up program: every voice sounding in the fields whose levels are compared)
	nrun "$IMGS/tone.nes" machine=pal
	nrun "$IMGS/eq.nes" machine=ntsc
	nrun "$IMGS/save.nes" machine=ntsc saved=8192:1		# (no save there yet: the emulator's zeros, + 1)
else
	echo "SKIP video_run's NES game: set NES_ROM"
fi
[ -f "${GB_ROM:-}" ] || echo "SKIP video_run's Game Boy game: set GB_ROM"
[ -f "${A26_ROM:-}" ] || echo "SKIP video_run's 2600 game: set A26_ROM"
[ -f "${SMS_ROM:-}" ] || echo "SKIP video_run's Master System game: set SMS_ROM"
cvruns cvrun
[ -n "${CONTROLS:-}" ] || { end; exit 0; }
# The controls, each at settings an unbroken run passes in the time it is
# given (maxms: 1.5 to 1.9 times what it takes, at most 0.22 s of the Pico's
# time for 6 fields, 0.26 s for 8, 0.58 s for 24; checked 2026-12-18):
# core 0's lines a field (PAL ANTIC told NTSC; a mixed machine's lines from its
# GTIA: v0.3.1's rule), a mixed machine's hues from its ANTIC, the display
# list, a picture byte, a line's mode, a line's level, WSYNC released early, a file of the
# other standard expected unmapped; the firmware's step a bit off (fields 5-20:
# no sample moves, only the step check sees it); the first field's sound
# expected unfaded; a packed file's flag cleared in the firmware's RAM (its
# sound read a byte a sample); a mode 2 file's mode made 1 there (played as
# APAC: lines swapped, mode 11)
for ctl in pal262 dlist wsync nofade; do
	run clipp machine=pal fields=6 maxms=400 ctl=$ctl
done
for ctl in cvpic cvcol cvsnd; do
	run clipp machine=pal fields=12 maxms=600 ctl=$ctl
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
# (field 19), so 24 fields show it
run clip machine=pal fields=24 maxms=900 ctl=norate
run c30p machine=ntsc fields=24 maxms=900 ctl=norate
run c25 machine=ntsc period=16855 fields=24 maxms=900 ctl=nominal
run clipp machine=pal period=19855 fields=24 maxms=900 ctl=nominal
# RESET with the cart gone from the OS's sight ($BFFC $FF: the player never comes back); the
# cart's button with gone's jump through the window (cart code at the button, as every line was before v0.3.8: the 6502
# runs the floating bus), with gone's mute left out, and with the hand-back left out (COLDSV with the menu not served)
run clip machine=ntsc fields=24 reset=8 ctl=nocart
for ctl in fromcart nomute nohand; do
	run clip machine=ntsc button=12:150:37 hold=60 ctl=$ctl
done
# a NES game: the pin check given D0 an output in a cycle not a cart read (the firmware untouched); a byte of field NF's
# window flipped in the firmware's RAM once built, before it's shown (not the host's picture); an AUDC of field 10's line
# 100 changed there the same way (not the host's sound, nes_host's snd.raw); the checks wanting GTIA 9
# on the odd fields too (no HIP), and pad 1's A with the key's buttons; field NF's bottom slot's next made itself in the
# firmware's RAM once NF + 1 is published (the frame after begins on a bottom view; core 1 then stays there: 1.1 s)
if [ -f "${NES_ROM:-}" ]; then
	for ctl in pin nespic hip pads; do nrun "$NES_ROM" machine=ntsc ctl=$ctl; done
	nrun "$IMGS/tone.nes" machine=ntsc ctl=nessnd
	nrun "$NES_ROM" machine=ntsc ctl=nesbot maxms=1100
fi
end
