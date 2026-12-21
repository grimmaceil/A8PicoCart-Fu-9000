#!/bin/bash
# The NES emulator on the host (nes_host.cpp): the firmware's core (nes/infones, nes/nes_mapper0.cpp), its
# platform side (nes/nes_port.cpp) and nes_video.c, built for the PC as they are, play a game of the user's 600
# frames (Start pressed at frame 310) with its file's sectors scattered; the checks, the sound's peak, and three
# pictures (PGM) at frames 120, 300 and 599 in OUTDIR. The game is NES_ROM (never in the repo): without it SKIP.
# Usage (Linux/WSL):  NES_ROM=/path/to/game.nes tests/nes/run_nes_host.sh [OUTDIR]
set -e
[ -f "$NES_ROM" ] || { echo "SKIP nes_host: set NES_ROM"; exit 0; }
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
OUT="${1:-$(mktemp -d)}"
mkdir -p "$OUT"
# PICO_RP2350 not defined: the RP2040's core (no VRC7); NDEBUG as the firmware's emulator units
gcc -std=c11 -O2 -c "$FW/nes_video.c" -o "$OUT/nes_video.o"
g++ -std=gnu++17 -O2 -DNDEBUG -I"$HERE/shim" -I"$FW/nes" -I"$FW/nes/infones" -I"$FW/nes/shim" -I"$FW" \
	"$FW/nes/infones/InfoNES.cpp" "$FW/nes/infones/K6502.cpp" "$FW/nes/infones/InfoNES_pAPU.cpp" \
	"$FW/nes/nes_mapper0.cpp" "$FW/nes/nes_port.cpp" "$HERE/nes_host.cpp" "$OUT/nes_video.o" -o "$OUT/nes_host"
"$OUT/nes_host" "$NES_ROM" 600 "$OUT"
