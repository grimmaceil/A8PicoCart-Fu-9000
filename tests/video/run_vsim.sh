#!/bin/bash
# The video player on a simulated Atari (tests/video/vsim.c), by hand, on any
# .A8V (WSL/Linux): tests/video/run_vsim.sh FILE.A8V [FRAMES] [OPTIONS]
# (OPTIONS: fault=missstart|dropclock|dupclock|slip|missplit|dupsplit|missend[@FRAME], reset=, pause=, quit=FRAME, key=..., held, machine=ntsc|pal, gtia=ntsc|pal,
# period=US, noexpect, at=CYCLE, float=FRAME.LINE.CYCLE [floatn=N] [ret=menu|sled|video]
# [fdma] or floatcyc=N: the cart's button; see vsim.c). What the Atari gets is checked against
# FILE.expect beside it (tests/video/mkclip.py); noexpect, for any other .A8V,
# checks the structure alone. run_tests.sh builds vsim the same way and runs it on the made-up clips and
# video/SAMPLE.A8V. The NES cartridge's session: run_vsim.sh "$NES_ROM" 600 source=nes [reset=FRAME] [pause=FRAME]
# [slow=US] [quit=FRAME] [key=...] [float=...] (without NES_ROM: SKIP). The Master System's: "$SMS_ROM" 600 source=sms, the same
# options (without SMS_ROM: SKIP; made-up games: tests/sms/mksms.py DIR). The Game Boy's and the 2600's: GAME.gb 600 source=gb,
# GAME.a26 600 source=a26, the same options and set=z-=lrc[@FRAME] (made-up games: tests/gb/mkgb.py DIR, tests/vcs/mka26.py DIR).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
OUT="$(mktemp -d)"
# the emulator's five units as run_nes_host.sh builds them (C++, NDEBUG as the firmware's); vsim and the rest C
for u in infones/InfoNES infones/K6502 infones/InfoNES_pAPU nes_mapper0 nes_port; do
	g++ -std=gnu++17 -O2 -DNDEBUG -I"$HERE/../nes/shim" -I"$FW/nes" -I"$FW/nes/infones" -I"$FW/nes/shim" -I"$FW" \
		-c "$FW/nes/$u.cpp" -o "$OUT/${u#*/}.o"
done
for u in "$HERE/vsim.c" "$FW/nes_video.c" "$FW/cvideo.c" "$FW/osd.c" "$FW/savekey.c" "$FW/vpad.c" "$FW/video.c" "$FW/inflate.c"; do
	gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$FW" -c "$u" -o "$OUT/$(basename "$u" .c).o"
done
for u in "$FW"/gb/*.c "$FW"/sms/*.c "$FW"/vcs/*.cpp; do gcc -O2 -Wall -Wextra -Werror -I"$FW" -c "$u" -o "$OUT/$(basename "${u%.*}").o"; done	# (the other cores)
g++ "$OUT"/*.o -lm -o "$OUT/vsim"
"$OUT/vsim" "$@"
rm -rf "$OUT"
