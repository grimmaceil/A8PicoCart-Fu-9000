#!/bin/bash
# Host-side unit tests for the parts of the firmware that don't need a Pico,
# and a small flash file system image (tests/sim/flashfs.img) for the bus
# simulation's directory test.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../source/Pico VSCode Project/a8_pico_cart"
OUT="$(mktemp -d)"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_bus_timing.c" -o "$OUT/test_bus_timing"
"$OUT/test_bus_timing"
# flash FS image: five files the menu lists, sorted ALPHA.CAR first (CAR, ROM,
# XEX, and two blank single density ATRs, one with a name longer than the
# menu's line: the simulation's drivetest)
gcc -O1 -w -I"$FW/fatfs" -o "$OUT/mkflashfs" "$HERE/mkflashfs.c" "$FW/fatfs/ff.c" "$FW/fatfs/ffunicode.c"
head -c 8208 /dev/zero > "$OUT/ALPHA.CAR"; head -c 8192 /dev/zero > "$OUT/beta.rom"; head -c 300 /dev/zero > "$OUT/GAMMA.XEX"
LONG="$OUT/Long name test disk - a name over 31 characters - Disk 1.atr"
{ printf '\226\002\200\026\200\000'; head -c 92170 /dev/zero; } > "$LONG"; cp "$LONG" "$OUT/SHORT.ATR"
"$OUT/mkflashfs" "$HERE/sim/flashfs.img" "$OUT/ALPHA.CAR" "$OUT/beta.rom" "$OUT/GAMMA.XEX" "$LONG" "$OUT/SHORT.ATR" > /dev/null
echo "flash FS image for the bus simulation: tests/sim/flashfs.img"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_sio.c" "$FW/atr_sio.c" -o "$OUT/test_atr_sio"
"$OUT/test_atr_sio"
# the drive list (the disk swap key), and the printer's records as text
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_dev.c" "$FW/atr_dev.c" "$FW/atr_sio.c" -o "$OUT/test_atr_dev"
"$OUT/test_atr_dev"
# the work area routines, run in a small 6502 from the real boot ROM (rom.h)
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_tpl.c" "$FW/atr_tpl.c" -o "$OUT/test_atr_tpl"
"$OUT/test_atr_tpl"
# the reset sled (what a 400/800 sees after the cart's reset button), run in a
# small 6502 from every address of it, from the real boot ROM (rom.h)
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_reset_sled.c" "$FW/reset_sled.c" -o "$OUT/test_reset_sled"
"$OUT/test_reset_sled"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_basic_rom.c" "$FW/basic_rom.c" -o "$OUT/test_basic_rom"
"$OUT/test_basic_rom"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_menu_names.c" "$FW/menu_names.c" -o "$OUT/test_menu_names"
"$OUT/test_menu_names"
rm -rf "$OUT"
