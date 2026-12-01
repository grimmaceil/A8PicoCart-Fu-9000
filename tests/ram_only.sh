#!/bin/bash
# RAM-only check for the flash read measurement (flash_measure.c, USB serial
# 'M' and 'S'): the functions that change the SSI's setup and read flash at a
# trial setting must be in RAM and must not call or read flash, or the Pico
# hangs or runs garbage with the SSI off its normal setup (as USB 'F' did
# once: docs/400-800-PORT.md, test log `370fd65`). In the build's
# disassembly, for every fm_* function in RAM, and for the list below, which
# must all be in RAM: every bl goes to RAM, and not to a linker veneer (one
# placed in RAM may jump on to flash); a blx (a call through a register)
# only in fm_leave, which calls the boot ROM's routines and boot2's RAM copy;
# no literal is a flash address (0x10000000-0x13ffffff), but the uncached
# window's base (0x13000000), for the read under test.
# The control: fm_sweep_line, which runs from flash and calls flash, must
# fail the same check, or the check proves nothing.
# The same for bigcart.c's bc_* functions (big carts, phase 1): they run with
# the flash at clk_sys/2, the preflight's and the engine's; bc_leave calls the
# boot ROM and boot2's copy as fm_leave does.
# Run ./build.sh first.
# Usage (Linux/WSL):  tests/ram_only.sh [this-build.elf]
set -eo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -d "$HOME/opt/arm-gnu/bin" ] && export PATH="$HOME/opt/arm-gnu/bin:$PATH"
ELF="${1:-$HERE/../build/a8_pico_cart.elf}"
NEED="fm_die fm_set fm_leave fm_lat_x32 fm_lat_x8 fm_lat_d8 fm_lat_d32 fm_step_d8 fm_step_x8 fm_path_d8 fm_path_x8 fm_stress_d8 fm_stress_x8 fm_timer_cost bc_ssi bc_leave bc_preflight bc_enter bc_run_s5 bc_run_s4s5 bc_run_16k"
CONTROL="fm_sweep_line"

DIS="$(mktemp)"
trap 'rm -f "$DIS"' EXIT
arm-none-eabi-objdump -d --no-show-raw-insn "$ELF" > "$DIS"

# what's wrong with one function (by its exact name, a clone's included), or nothing
check() {
	local addr="$1" name="$2" bad="" body calls lits
	case "$addr" in 20*) ;; *) bad="$bad at 0x$addr, not in RAM;" ;; esac
	body="$(awk -v f="<$name>:" 'index($0, f) { on = 1; next } on && /^$/ { exit } on' "$DIS")"
	calls="$(echo "$body" | awk '$2 == "bl" && ($3 !~ /^20/ || $4 ~ /veneer/) { print $3 " " $4 }')"
	[ -n "$calls" ] && bad="$bad calls outside RAM: $(echo $calls);"
	case "$name" in fm_leave|fm_leave.*|bc_leave|bc_leave.*) ;; *)
		echo "$body" | awk '$2 == "blx" { f = 1 } END { exit !f }' && bad="$bad a call through a register;" ;;
	esac
	lits="$(echo "$body" | awk '$2 == ".word" && $3 ~ /^0x1[0-3][0-9a-f]{6}$/ && $3 != "0x13000000" { print $3 }')"
	[ -n "$lits" ] && bad="$bad flash addresses: $(echo $lits);"
	echo "$bad"
}

fails=0 checked=0
# every fm_ and bc_ function (the compiler may make clones: fm_set.constprop.0)
ALL="$(grep -oE '^[0-9a-f]+ <(fm|bc)_[A-Za-z0-9_.]+>:' "$DIS" | sed -E 's/ <(.*)>:$/ \1/')"
for f in $NEED; do
	grep -qE "^20[0-9a-f]{6} $f(\.[a-z0-9.]+)?$" <<< "$ALL" || { echo "FAIL $f: not in RAM, or not in the build"; fails=$((fails+1)); }
done
while read -r addr name; do
	case "$addr" in 20*) ;; *) continue ;; esac
	bad="$(check "$addr" "$name")"
	if [ -n "$bad" ]; then echo "FAIL $name:$bad"; fails=$((fails+1)); fi
	checked=$((checked+1))
done <<< "$ALL"
# the control
caddr="$(awk -v n="$CONTROL" '$2 == n { print $1 }' <<< "$ALL")"
if [ -z "$caddr" ] || [ -z "$(check "$caddr" "$CONTROL")" ]; then
	echo "FAIL the control: $CONTROL (flash code) passes the check, or isn't in the build"; fails=$((fails+1))
fi
if [ "$fails" -eq 0 ]; then
	echo "ram_only: PASS ($checked fm_ and bc_ functions in RAM call and read no flash; the control, $CONTROL, fails the check as it must)"
else
	echo "ram_only: FAIL ($fails)"; exit 1
fi
