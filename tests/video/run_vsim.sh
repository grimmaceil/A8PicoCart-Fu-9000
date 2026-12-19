#!/bin/bash
# The video player on a simulated Atari (tests/video/vsim.c), by hand, on any
# .A8V (WSL/Linux): tests/video/run_vsim.sh FILE.A8V [FRAMES] [OPTIONS]
# (OPTIONS: fault=missstart|dropclock|dupclock[@FRAME], key=..., held, machine=ntsc|pal, gtia=ntsc|pal,
# period=US, noexpect, at=CYCLE, float=FRAME.LINE.CYCLE [floatn=N] [ret=menu|sled|video]
# [fdma] or floatcyc=N: the cart's button; see vsim.c). What the Atari gets is checked against
# FILE.expect beside it (tests/video/mkclip.py); noexpect, for any other .A8V,
# checks the structure alone. run_tests.sh runs it on the made-up clips and
# video/SAMPLE.A8V.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
OUT="$(mktemp -d)"
gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$FW" "$HERE/vsim.c" "$FW/video.c" "$FW/inflate.c" -lm -o "$OUT/vsim"
"$OUT/vsim" "$@"
rm -rf "$OUT"
