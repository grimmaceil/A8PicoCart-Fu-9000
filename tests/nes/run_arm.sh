#!/bin/bash
# The NES's core as Cortex-M0+ code on a simulated Pico (arm.c, ../cores/arm.mjs), 250 MHz, built as the cart's (nes/ -Os, the rest -O3: CMakeLists.txt): the PC's pictures and sound,
# and THE SPEED GATE the other consoles have: its times x 1.10, 15.0 ms a frame at most in the mean and no field late.
#   run_arm.sh GAME.NES|FOLDER [FRAMES]    a game's or a folder's, 1,500 frames, a processor each (8 at most). Exits 1 when a sum differs or the gate fails
#   BIN=PROG run_arm.sh                    PROG.bin and PROG.sym alone, for the bench: python tests/bench.py cores --core PROG --roms FOLDER --frames 1500
# Usage (Linux/WSL); arm-none-eabi-gcc and node on PATH or in the maintainer's ~/opt/arm-gnu, ~/.local
HERE="$(cd "$(dirname "$0")" && pwd)"; FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"
export HERE T N=${2:-1500}; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
B="${BIN:-$T/m0}"; F=(-std=gnu11 -Wall -Wextra -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$FW")
M=(arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb)
for c in M P; do
	[ $c = P ] && M=(gcc)
	"${M[@]}" "${F[@]}" -Os -c "$FW/nes/nes.c" -o "$T/nes$c.o" && "${M[@]}" "${F[@]}" -Os -c "$FW/nes/apu.c" -o "$T/apu$c.o" || exit 1
	L=("${M[@]}" "${F[@]}" -O3 "$HERE/arm.c" "$FW/nes_video.c" "$FW/vpad.c" "$T/nes$c.o" "$T/apu$c.o")
	if [ $c = M ]; then "${L[@]}" -nostartfiles -Wl,--no-warn-rwx-segments -T "$HERE/../cores/arm.ld" -o "$B.elf"; else "${L[@]}" -o "$T/pc"; fi || exit 1
done
arm-none-eabi-nm -nC "$B.elf" > "$B.sym"; arm-none-eabi-objcopy -O binary "$B.elf" "$B.bin"
[ -n "$BIN" ] && exit
one() {
	local n="$(basename "$1")" p a e; p="$("$T/pc" "$1" $N)"; a="$(node --single-threaded "$HERE/../cores/arm.mjs" "$T/m0" "$1" $N 4 "" 2>&1)"; e=$?
	[ "$(head -1 <<< "$a")" = "$p" ] || { echo "FAIL $n: the Pico and the PC differ: $a / $p"; return 1; }
	echo "$n: $(sed -n '2,3p' <<< "$a" | sed 's/^[^:]*: ms a frame at 250 MHz: //; s/^  //' | paste -sd'|')"; return $e
}
export -f one
if [ -d "$1" ]; then find "$1" -iname '*.nes' -print0; else printf '%s\0' "$1"; fi | xargs -0 -P "$(($(nproc) < 8 ? $(nproc) : 8))" -I{} bash -c 'one "$1" || exit 1' _ {}
