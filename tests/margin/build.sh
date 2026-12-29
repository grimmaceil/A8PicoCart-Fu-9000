#!/bin/bash
# The margin test and, with a player in it, the three consoles' (sms, gb, vcs) for the real Pico's RAM: OUT/{margin,sms,gb,vcs}.uf2.
#   tests/margin/build.sh OUT      Linux/WSL; cmake, arm-none-eabi-gcc on PATH, PICO_SDK_PATH set
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; O="$(mkdir -p "$1" && cd "$1" && pwd)"; FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
player() {		# NAME FILE...: as run_sms.sh and cores/run.sh arm build it
	local n=$1 d="$O/$1.o.d" i=0; shift; rm -rf "$d"; mkdir -p "$d"
	for f in "$@"; do case $f in -*) continue ;; esac; arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb -O2 -g -DNDEBUG -ffunction-sections -fdata-sections -fno-exceptions -fno-common \
		-I"$FW" -I"$HERE" -DVCS=$([ $n = vcs ] && echo 1 || echo 0) $([ $i = 0 ] && echo -include play.h) -c "$f" -o "$d/$((i++)).o"; done
	arm-none-eabi-ld -r --gc-sections -e player -T "$HERE/play.ld" -o "$O/$n.o" "$d"/[0-9]*.o
}
player sms "$HERE/../sms/host.c" "$FW/nes_video.c" "$FW/cvideo.c" "$FW/video.c" "$FW"/sms/*.c &
player gb "$HERE/../cores/arm.c" "$FW/cvideo.c" "$FW/video.c" "$FW/inflate.c" "$FW"/gb/*.c &
player vcs "$HERE/../cores/arm.c" "$FW/cvideo.c" "$FW/video.c" "$FW/inflate.c" "$FW"/vcs/*.cpp & wait
for n in margin sms gb vcs; do ( p=; [ $n = margin ] || p="-DPLAYER=$O/$n.o"; cmake -S "$HERE" -B "$O/$n" $p > "$O/$n.txt" 2>&1 && make -C "$O/$n" -j4 >> "$O/$n.txt" 2>&1 && cp "$O/$n/margin.uf2" "$O/$n.uf2" || { echo "$n FAILED"; grep -m8 "error\|undefined\|overflow" "$O/$n.txt"; } ) & done; wait
md5sum "$O"/*.uf2
