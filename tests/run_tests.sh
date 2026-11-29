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
# menu's line: the simulation's drivetest). The CAR is an 8K cartridge of
# "A8PC" lines and the XEX 300 bytes of "XEX" lines: the simulation's Remember
# tests look for them on the bus. flashfs-r.img has a folder, for those tests.
gcc -O1 -w -I"$FW/fatfs" -o "$OUT/mkflashfs" "$HERE/mkflashfs.c" "$FW/fatfs/ff.c" "$FW/fatfs/ffunicode.c"
{ printf 'CART\000\000\000\001\000\000\000\000\000\000\000\000'; yes A8PC | head -c 8192; } > "$OUT/ALPHA.CAR"
head -c 8192 /dev/zero > "$OUT/beta.rom"; yes XEX | head -c 300 > "$OUT/GAMMA.XEX"
LONG="$OUT/Long name test disk - a name over 31 characters - Disk 1.atr"
{ printf '\226\002\200\026\200\000'; head -c 92170 /dev/zero; } > "$LONG"; cp "$LONG" "$OUT/SHORT.ATR"
"$OUT/mkflashfs" "$HERE/sim/flashfs.img" "$OUT/ALPHA.CAR" "$OUT/beta.rom" "$OUT/GAMMA.XEX" "$LONG" "$OUT/SHORT.ATR" > /dev/null
cp "$OUT/ALPHA.CAR" "$OUT/PACMAN.CAR"; cp "$OUT/SHORT.ATR" "$OUT/DISK1.ATR"; cp "$OUT/SHORT.ATR" "$OUT/DISK2.ATR"
"$OUT/mkflashfs" "$HERE/sim/flashfs-r.img" "$OUT/ALPHA.CAR" GAMES/ "$OUT/PACMAN.CAR" "$OUT/DISK1.ATR" "$OUT/DISK2.ATR" > /dev/null
echo "flash FS images for the bus simulation: tests/sim/flashfs.img, flashfs-r.img"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_sio.c" "$FW/atr_sio.c" -o "$OUT/test_atr_sio"
"$OUT/test_atr_sio"
# the drive list (the disk swap key), and the printer's records as text
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_dev.c" "$FW/atr_dev.c" "$FW/atr_sio.c" -o "$OUT/test_atr_dev"
"$OUT/test_atr_dev"
# the work area routines, run in a small 6502 from the real boot ROM (rom.h)
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_tpl.c" "$FW/atr_tpl.c" -o "$OUT/test_atr_tpl"
"$OUT/test_atr_tpl"
# the reset sled (what a 400/800 sees after the cart's reset button), run in a
# small 6502 from every address of it, from the real boot ROM (rom.h): thousands
# of cases, so only with SLED_TESTS=1 (the sled is done; run it when it or the
# menu ROM's ResetSled changes)
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_reset_sled.c" "$FW/reset_sled.c" -o "$OUT/test_reset_sled"
if [ "${SLED_TESTS:-0}" = 1 ]; then "$OUT/test_reset_sled"; else echo "test_reset_sled: skipped (SLED_TESTS=1 runs it)"; fi
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_basic_rom.c" "$FW/basic_rom.c" -o "$OUT/test_basic_rom"
"$OUT/test_basic_rom"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_menu_names.c" "$FW/menu_names.c" -o "$OUT/test_menu_names"
"$OUT/test_menu_names"
# Remember's record in its two flash sectors
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_remember.c" "$FW/remember.c" -o "$OUT/test_remember"
"$OUT/test_remember"
# big carts, phase 0: the decision table over the flash read measurement's results
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_flash_verdict.c" -o "$OUT/test_flash_verdict"
"$OUT/test_flash_verdict"
rm -rf "$OUT"
