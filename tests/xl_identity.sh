#!/bin/bash
# XL/XE identity check: the bus loops of upstream's that this fork still has
# (the menu's emulate_boot_rom and the XEX loader's feed, feed_XEX_loader)
# must compile to the same instructions in this fork's build, so that XL/XE
# code is unchanged. Addresses are normalised (the fork links some loops
# elsewhere); instructions, registers and immediates are compared as they are.
# From v0.2.19 upstream's cartridge loops (emulate_standard_8k, _16k, XEGS,
# ... : GONE below) are not in the build: an XL/XE's cartridges run on the
# one engine, bc800.S, as a 400/800's. They must be gone: one still in the
# build fails this check.
#
# Builds upstream (UPSTREAM below) once into ~/a8pc-upstream-build, with the
# same toolchain as ./build.sh. Run ./build.sh first.
# Usage (Linux/WSL):  tests/xl_identity.sh [this-build.elf]
set -eo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$HERE/.."
UPSTREAM=fb0b361	# robinhedwards/A8PicoCart, the fork's base
KEEP="emulate_boot_rom feed_XEX_loader"
[ -d "$HOME/opt/cmake/bin" ] && export PATH="$HOME/opt/cmake/bin:$PATH"
[ -d "$HOME/opt/arm-gnu/bin" ] && export PATH="$HOME/opt/arm-gnu/bin:$PATH"
export PICO_SDK_PATH="${PICO_SDK_PATH:-$HOME/opt/pico-sdk}"
NEW="${1:-$REPO/build/a8_pico_cart.elf}"
UPSRC="$HOME/a8pc-upstream-src"
UPB="$HOME/a8pc-upstream-build"

if [ ! -f "$UPB/a8_pico_cart.elf" ]; then
	echo "building upstream $UPSTREAM in $UPB ..."
	rm -rf "$UPSRC" && mkdir -p "$UPSRC"
	git -C "$REPO" archive "$UPSTREAM" | tar -x -C "$UPSRC"
	cmake -S "$UPSRC/source/Pico VSCode Project/a8_pico_cart" -B "$UPB" -DCMAKE_BUILD_TYPE=Release > "$UPB.cmake.log" 2>&1 || { cat "$UPB.cmake.log"; exit 1; }
	cmake --build "$UPB" -j"$(nproc)" > "$UPB.build.log" 2>&1 || { grep -E "error|Error" "$UPB.build.log" | head -20; exit 1; }
fi

# one function's instructions, without addresses: the address column, absolute
# targets (keeping <symbol+offset>), literal-pool comments and literal words
# that are flash or RAM addresses
dis() {
	arm-none-eabi-objdump -d --no-show-raw-insn "$1" |
	awk -v f="<$2>:" 'index($0, f) { on = 1; next } on && /^$/ { exit } on' |
	sed -E 's/^ *[0-9a-f]+:\t//; s/\b[0-9a-f]{5,8} </</g; s/\t@.*//; s/^(\.word\t)0x[12]0[0-9a-f]{6}/\1ADDR/'
}

fails=0 same=0 gone=0
new_syms="$(arm-none-eabi-nm "$NEW" | awk '{ print $3 }')"
# emulate_cartridge only dispatches (CALL_ENGINE): not a bus loop
for f in $(arm-none-eabi-nm "$UPB/a8_pico_cart.elf" | awk '{ print $3 }' | grep -E '^(emulate_|feed_XEX)' | grep -vx emulate_cartridge | sort -u); do
	if ! grep -qw "$f" <<< "$KEEP"; then
		if grep -qx "$f" <<< "$new_syms"; then echo "STILL THERE  $f"; fails=$((fails + 1)); else gone=$((gone + 1)); fi
	elif ! grep -qx "$f" <<< "$new_syms"; then
		echo "MISSING  $f"; fails=$((fails + 1))
	elif diff <(dis "$UPB/a8_pico_cart.elf" "$f") <(dis "$NEW" "$f") > /dev/null; then
		same=$((same + 1))
	else
		echo "DIFF     $f"; diff <(dis "$UPB/a8_pico_cart.elf" "$f") <(dis "$NEW" "$f") | head -20; fails=$((fails + 1))
	fi
done
echo "$same upstream bus loops instruction-identical ($KEEP), $gone cartridge loops of upstream's gone, $fails unexpected difference(s)"
exit $fails
