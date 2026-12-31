#!/bin/bash
# The NES emulator on the host (nes_host.cpp): the firmware's core (nes/nes.c, nes/apu.c) and nes_video.c,
# built for the PC as they are, play a game of the user's N frames
# (600; Start pressed at frame 310 and every 300 after) with its file's sectors scattered; the checks, the sound's
# peak, and pictures (PGM) at frames 120, every 300th and N - 1 in OUTDIR. The game is NES_ROM (never in the repo):
# without it SKIP; NES_ID=SIZE:CRC-32 names the one game wanted (Task D3's, by its size and CRC-32), SKIP for another.
# Usage (Linux/WSL):  NES_ROM=/path/to/game.nes [NES_ID=131088:C50A8304] tests/nes/run_nes_host.sh [OUTDIR [N [pal] [aspect]]]
set -e
[ -f "$NES_ROM" ] || { echo "SKIP nes_host${NES_ID:+ $NES_ID}: set NES_ROM"; exit 0; }
[ -z "${NES_ID:-}" ] || [ "$(python3 -c 'import sys, zlib; d = open(sys.argv[1], "rb").read(); print("%d:%08X" % (len(d), zlib.crc32(d)))' "$NES_ROM")" = "$NES_ID" ] \
	|| { echo "SKIP nes_host $NES_ID: $NES_ROM is another file"; exit 0; }
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
OUT="${1:-$(mktemp -d)}"
mkdir -p "$OUT"
for u in nes/nes nes/apu nes_video vpad cvideo video; do gcc -std=gnu11 -O2 -ffunction-sections -c "$FW/$u.c" -o "$OUT/$(basename $u).o"; done
g++ -std=gnu++17 -O2 -I"$FW" "$HERE/nes_host.cpp" "$OUT"/{nes,apu,nes_video,vpad,cvideo,video}.o -Wl,--gc-sections -o "$OUT/nes_host"
"$OUT/nes_host" "$NES_ROM" "${2:-600}" "$OUT" "${@:3}"
