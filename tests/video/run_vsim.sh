#!/bin/bash
# The video player's host simulation (WSL): the real 6502 player (vplayer.h)
# with WSYNC and mode F DMA timing, core 1's and core 0's logic, video.c,
# playing an .A8V. Usage: tests/video/run_vsim.sh FILE.A8V [FRAMES] [FAULT]
# FAULT: missstart, dropclock or dupclock (the player must mend itself).
# Work in progress: to become a test in run_tests.sh (with a small .A8V
# made by tools/a8video/a8v.py, not a copyrighted clip).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
OUT="$(mktemp -d)"
gcc -std=c11 -O2 -Wall -Wextra -I"$FW" "$HERE/vsim.c" "$FW/video.c" "$FW/inflate.c" -o "$OUT/vsim"
"$OUT/vsim" "$1" "${2:-2000}" $3
