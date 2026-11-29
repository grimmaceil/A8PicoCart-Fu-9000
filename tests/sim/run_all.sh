#!/bin/bash
# Runs the firmware in rp2040js against simulated XL/XE and 400/800 cartridge
# buses (see bus_sim.mjs). Needs node >= 18; run ../../build.sh first.
#   ./run_all.sh [new.uf2] [upstream.uf2]
set -u
cd "$(dirname "$0")"
NEW="${1:-../../build/a8_pico_cart.uf2}"
NEWMAP="${NEW%.uf2}.elf.map"
OLD="${2:-../../build/baseline/a8_pico_cart.uf2}"
[ -d node_modules/rp2040js ] || npm install --no-audit --no-fund >/dev/null
[ -f bootrom.ts ] || curl -fsSL -o bootrom.ts https://raw.githubusercontent.com/wokwi/rp2040js/main/demo/bootrom.ts
PAL=$(node -e 'console.log(1e9/1773447)')
fails=0
run() { node --max-old-space-size=4096 bus_sim.mjs "$@" || { echo "  ^^^ UNEXPECTED RESULT"; fails=$((fails+1)); }; echo; }

echo "### this firmware"
# RD5 high first thing in main(), and kept high until the menu is served;
# reset=por: after a power-on the cart measures until 200ms, then serves
run "$NEW" ras expect-pass "$NEWMAP" rd5by=1 reset=por readyby=300
run "$NEW" ras expect-pass "$NEWMAP" td=70
run "$NEW" ras expect-pass "$NEWMAP" td=130
run "$NEW" ras expect-pass "$NEWMAP" period="$PAL"
run "$NEW" ras expect-pass "$NEWMAP" tads=200
run "$NEW" xl expect-pass "$NEWMAP" reset=por
run "$NEW" xl expect-pass "$NEWMAP" period="$PAL"
# CCTL settling late (on the 800 it passes one more decoder than S4/S5)
run "$NEW" ras expect-pass "$NEWMAP" cctl=120
# the Atari's clock still settling when the cart measures it
run "$NEW" ras expect-pass "$NEWMAP" wobble=20 reset=por
# ... starting late (pin S high meanwhile), and not at all: the menu is
# served by ~250ms after the Pico's boot whatever happens (RD5 high from 0)
run "$NEW" ras expect-pass "$NEWMAP" clockstart=150 readyby=300 rd5by=1 reset=por
run "$NEW" ras expect-pass "$NEWMAP" clockstart=2000 readyonly readyby=300 rd5by=1 reset=por
# after the cart's reset button (the RUN pin; the default here) a 400/800 gets
# the reset sled first: RD5 low until it's served, its bytes at $A000 and
# $D5xx, then the menu within 20 bus cycles of the write to $D5DF. Every
# 400/800 run without reset=por starts that way; these read more of it, at
# the timing margins too. After a power-on there's no sled (must fail), and
# an XL/XE gets the menu at once (the runs above)
run "$NEW" ras expect-pass "$NEWMAP" sled
run "$NEW" ras expect-pass "$NEWMAP" sled td=70
run "$NEW" ras expect-pass "$NEWMAP" sled td=130
run "$NEW" ras expect-pass "$NEWMAP" sled period="$PAL"
run "$NEW" ras expect-pass "$NEWMAP" sled tads=200
run "$NEW" ras expect-pass "$NEWMAP" sled cctl=120
run "$NEW" ras expect-fail "$NEWMAP" sled reset=por
# a misread command byte that would switch the cart off ($FF with nothing chosen)
run "$NEW" ras expect-pass "$NEWMAP" badcmd
# the menu's bus timing scan: the cart finds its sample point with the menu
# echoing reads back; it must never drive RAM cycles, even past the eye's edge
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600 td=130
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600 tads=200
run "$NEW" xl expect-pass "$NEWMAP" scan maxms=600
if [ -f flashfs.img ]; then
	echo "### the menu's first commands against a real flash file system (tests/run_tests.sh builds flashfs.img)"
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img dirtest=5:ALPHA.CAR reset=por
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img dirtest=5:ALPHA.CAR cctl=120
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img dirtest=5:ALPHA.CAR
	echo "### names and drives: short and whole names, the drive list, mounting it (flashfs.img)"
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img drivetest maxms=900
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img drivetest maxms=900
	# ... then ATR mode: the firmware's patch of the trap, pprn $FF with the
	# printer off, $40 with it on
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img drivetest activate=off maxms=900
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img drivetest activate=off maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img drivetest activate=on maxms=900
fi
if [ -f flashfs.img ] && [ -f flashfs-r.img ]; then
	echo "### Remember: a record in flash; what a power-on starts; the button forgets; what is written (flashfs.img, flashfs-r.img)"
	# after a power-on the item is pending and RESUME starts it; RD5 and the
	# menu as early as without a record
	for t in cart xex disks xboot missing; do
		run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=$t reset=por rd5by=1 readyby=300 maxms=900
	done
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img rtest=cart reset=por rd5by=1 readyby=300 maxms=900
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img rtest=disks reset=por rd5by=1 readyby=300 maxms=900
	# a watchdog reboot: nothing starts, Remember stays as it is
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=notpower reset=wd maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-r.img rtest=folder reset=wd maxms=900
	# the cart's button (RUN pin) forgets: Remember off, the menu's defaults,
	# the records struck out when the menu asks, without an erase (and
	# nothing written if it is off)
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-r.img rtest=button reset=run maxms=1500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-r.img rtest=button reset=run maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=off reset=run maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=off reset=por maxms=900
	# controls: the button doesn't keep Remember (what a watchdog reboot
	# keeps must fail after it), and a watchdog reboot doesn't forget
	run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img rtest=notpower reset=run maxms=900
	run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-r.img rtest=button reset=wd maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=write reset=run maxms=1500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img rtest=write reset=run maxms=1500
	# a control: the same after the cart's button must fail (nothing pending)
	run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img rtest=cart reset=run maxms=900
	echo "### the printer switch: on at power-on, kept in RAM through the button and a watchdog reboot, and in Remember's record"
	# a power-on: on, whatever RAM holds (a quick off/on: the last session's)
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=on reset=por maxms=1500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=on reset=por maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=on prnkeep=off reset=por maxms=1500
	# the cart's button and a watchdog reboot: as RAM kept it; on if RAM
	# holds nothing whole and there is no record
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=off prnkeep=off reset=run maxms=1500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=off prnkeep=off reset=run maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=off prnkeep=off reset=wd maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=on prnkeep=on reset=run maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=on prnkeep=bad reset=run maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=printer want=on reset=run maxms=1500
	# controls: the button doesn't put it back to on, and a power-on doesn't keep it
	run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img rtest=printer want=on prnkeep=off reset=run maxms=1500
	run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img rtest=printer want=off prnkeep=off reset=por maxms=1500
	# Remember has it off: off after a power-on and a watchdog reboot
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=prnrec reset=por maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=prnrec reset=wd maxms=900
	# the button with that record: Remember forgotten, the printer as RAM
	# kept it (off; or on, if that's what RAM has), and off from the record
	# if RAM kept nothing whole (main() keeps the record's in RAM before it
	# strikes the record out)
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=prnbutton prnkeep=off reset=run maxms=1500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img rtest=prnbutton prnkeep=off reset=run maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=prnbutton prnkeep=on reset=run maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=prnbutton reset=run maxms=1500
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=prnbutton prnkeep=bad reset=run maxms=1500
fi
echo "### cartridge emulation loops (white box: cart_ram filled with a pattern)"
for e in emulate_standard_8k emulate_XEGS_32k:0 emulate_atarimax_128k emulate_megacart:64 feed_XEX_loader emulate_atr400; do
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e
	run "$NEW" xl expect-pass "$NEWMAP" engine=$e
done
echo "### control: the XL/XE (= upstream) loop on a 400/800 bus must fail"
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_XEGS_32k:0 fn=emulate_XEGS_32k
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_atr400 fn=emulate_atr400
echo "### 400/800 ATR mode bus loop at the timing margins"
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 td=70
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 td=130
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 period="$PAL"
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 tads=200
if [ -f "$OLD" ]; then
	echo "### upstream firmware (control: should fail on the 400/800 bus, pass on XL)"
	# checked against upstream's own menu ROM: this fork's has changed since
	UPROM="$(mktemp)"
	git show "fb0b361:source/Pico VSCode Project/a8_pico_cart/rom.h" > "$UPROM"
	run "$OLD" ras expect-fail "" rom="$UPROM"
	run "$OLD" xl expect-pass "" rom="$UPROM"
	rm -f "$UPROM"
fi
echo "$fails unexpected result(s)"
exit $fails
