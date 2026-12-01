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
# RESET in the menu three times, the Pico not restarted: each scan again
# from the measurement's starting point, choosing what the first chose, not
# later each time (finding 11). The control must fail: each of those scans
# starts from the point in use, as before the fix, and chooses later
run "$NEW" ras expect-pass "$NEWMAP" scan rescans=3 maxms=1500
run "$NEW" ras expect-pass "$NEWMAP" scan rescans=3 maxms=1500 td=130
run "$NEW" ras expect-fail "$NEWMAP" scan rescans=3 drift maxms=1500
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
if [ -f flashfs.img ]; then
	echo "### on USB: the flash read measurement (USB serial M; big carts, phase 0) and the flash read test (F), usb_sim.mjs"
	# usb_sim.mjs checks every run: the report to its end, no flash code with
	# the SSI off its normal setup, the SSI, the clock, the watchdog and the
	# pins back afterwards, the main loop going on, D0-D7 driven only with
	# nothing plugged in. The flash is this script's model: errors and times
	# are what it is told, not the chip's
	runu() { node --max-old-space-size=4096 usb_sim.mjs "$NEW" "$NEWMAP" "$@" || { echo "  ^^^ UNEXPECTED RESULT"; fails=$((fails+1)); }; echo; }
	runu dly2=1,2 'want=8-bit frames.*: WORKS' 'want=SUMMARY phase 1: engine A'
	# the clean RX delay moves up with the clock (the chip's output delay is
	# fixed in ns): delay 2 is clean from 200 to 250 MHz, 3 from 232 to 280.
	# 200 MHz takes 2 (three clean steps above), not 1, the middle of its
	# clean 1-2 (one); the verdict is 250 MHz at delay 3 (marginal by this
	# model's times), where the middle of the widest run said STOP
	runu dly2=1,2/232:2,3/266:3 reads=4096 'want=200 MHz d1-2: d2 by \d+ns \+3' 'want=232 MHz d2-3: d3 by \d+ns \+3' 'want=SUMMARY phase 1: engine A .*clk_sys 250 MHz.* RX delay 3: address sample by \d+ns; clean 2 clock steps above \(MARGINAL' 'not=STOP'
	# direct reads with 8-bit frames give no answer, or the wrong bytes: engine B
	runu d8=none dly2=1 reads=4096 'want=8-bit frames.*NO ANSWER' 'want=SUMMARY phase 1: engine B'
	runu d8=garbage dly2=1 reads=4096 "want=8-bit frames.*DOESN'T WORK" 'want=SUMMARY phase 1: engine B'
	# errors over a flash clock of 110 MHz: no two clean clocks above 200 MHz
	runu maxmhz=110 dly2=1 reads=4096 'want=232/2 116.0MHz d1 \| x32 [1-9]' 'want=SUMMARY phase 1: STOP'
	# ... only while D0-D7 switch: only the stress read finds them
	runu noise=110 dly2=1 reads=4096 'want=\nstress 232/2 d1 d8: sio \d+ reads [1-9]' 'not=\n232/2 116.0MHz d1 \| x32 [1-9]' 'want=SUMMARY phase 1: STOP'
	# the flash chip leaves its continuous read mode over 130 MHz: set up
	# again and the run goes on; when that doesn't help, the watchdog reboots
	# the Pico, '?' says where it stopped, and the next run leaves that clock
	# and those above it out, so that it gets to its summary
	runu desync=130 dly2=1 reads=4096 'want=FLASH SET UP AGAIN'
	runu desync=130 stuck dly2=1 reads=4096
	runu skip=266 dly2=1 reads=4096 'want=clk_sys 266 MHz: LEFT OUT' 'want=clk_sys 280 MHz: LEFT OUT' 'not=\n266/2' 'want=SUMMARY phase 1'
	# ... the same in the direct SSI reads at the USB clock: the next run
	# leaves them out; and a run stopped by a key keeps what it left out
	runu d8=desync stuck
	runu skip=direct dly2=1 reads=4096 'want=\(1\) direct SSI reads: LEFT OUT' 'not=\(1\) direct SSI read,' 'want=SUMMARY phase 1: engine B'
	runu skip=266 key=60 'want=stopped by a key'
	# the bus: an Atari that is on (refused, the SSI untouched), one that is
	# off (no stress read), parts on the Pico's board (the stress read runs)
	runu bus=powered 'want=NOT RUN'
	runu bus=connected dly2=1 reads=4096 'want=LEFT OUT' 'want=WITHOUT THE STRESS READ' 'not=\nstress '
	runu bus=board dly2=1 reads=4096 "want=Pins 3000000 don't" 'want=\nstress 250/2 d1 d8: sio'
	# an Atari switched on during the run: pin S moves before the stress read
	runu bus=later dly2=1 reads=4096 'want=\nstress 200/2 d1 d8: \(stopped because pin S moves' 'want=SUMMARY: none, the run was stopped because pin S moves'
	# a key stops the run, with no summary; a CR alone doesn't
	runu key=60 'want=stopped by a key'
	runu key=60:cr dly2=1 reads=4096 'want=SUMMARY phase 1' 'not=stopped'
	# F, the flash read test, with its reference in cart_ram
	runu cmd=F 'want=second pass differs in 0 of 1024 blocks' 'want=delay 3: no bad blocks in 3 passes'
fi
if [ -f flashfs-big.img ]; then
	echo "### carts over 128K (bigcart.h; flashfs-big.img, its flash sectors scattered; a model of the flash interface)"
	# Atarimax 1 MB, old (CAR 42: starts in bank $7F) and new (75: bank 0),
	# from the menu's OPEN_ITEM (the table, the hot sectors, the preflight at
	# the fast divider) and ACTIVATE on. The bus: an XL/XE whose selects
	# follow the address (s5clean) and whose address lines change together
	# (settle=20), valid 100 ns into the cycle; NTSC and PAL; and as late as
	# the simulation still passes (140 ns). Bytes from RAM and from flash,
	# bank switches with a read in the next cycle, the cart off and on,
	# stale reads dropped and counted, never flash code at the fast divider
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 tads=100 settle=20 s5clean maxms=2500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=75 tads=100 settle=20 s5clean maxms=2500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 tads=100 settle=20 s5clean period="$PAL" maxms=2500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 tads=140 settle=20 s5clean maxms=2500
	# the banks kept in RAM have a normal cart's margin: the bus simulation's
	# own worst case (address and selects garbage until 140 ns)
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 tads=140 bchot maxms=2500
	# controls, flash bytes that must be late: the address valid only at
	# 180 ns, and selects that are garbage while the address settles (the
	# engine starts its reads on S5: phase 0's STOP, docs/400-800-PORT.md)
	run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=42 tads=180 settle=20 s5clean maxms=2500
	run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=42 tads=100 maxms=2500
	# MegaCart 256K (CAR 30): 16K banks at $8000-$BFFF (S4 and S5), switched
	# by a byte written to $D5xx; reads of $D5xx change nothing. The same
	# buses, the same controls
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 tads=100 settle=20 s5clean maxms=1500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 tads=140 settle=20 s5clean maxms=1500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 tads=140 bchot maxms=1500
	run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=30 tads=180 settle=20 s5clean maxms=1500
	# MegaCart 512K, 1 MB and 2 MB (CAR 31, 32, 64: the bank from the byte
	# written, 5, 6 and 7 bits) and MegaMax 2 MB (61: the bank from the
	# address of any $D5xx access), all on the engine bc_run_16k. Over 1 MB
	# the table is twice as long and 223 sectors are kept in RAM. The same
	# script, buses and controls; the counters must account for every wrong
	# read on the bus that is too late
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=31 tads=100 settle=20 s5clean maxms=2000
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=31 tads=140 bchot maxms=2000
	run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=31 tads=180 settle=20 s5clean maxms=2000
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=32 tads=100 settle=20 s5clean maxms=2500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=64 tads=100 settle=20 s5clean maxms=4000
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=64 tads=260 settle=20 s5clean bcacct maxms=4000
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=61 tads=100 settle=20 s5clean maxms=4000
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=61 tads=140 settle=20 s5clean maxms=4000
	run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=61 tads=180 settle=20 s5clean maxms=4000
	run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=61 tads=260 settle=20 s5clean bcacct=nomiss maxms=4000
	# a flash that reads a wrong bit now and then at the fast divider: the
	# preflight's error, and the menu goes on. The control: the same flash
	# must not get through as a good one
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 bcbad maxms=1200
	run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=42 bcbad bcwant=run tads=100 settle=20 s5clean maxms=2500
	# a bus far too late for flash bytes (the address valid at 260 ns): the
	# reads are wrong, and the engine's counters must account for every one
	# of them (missed, stale, late or tight). The control: without "missed"
	# they don't
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 tads=260 settle=20 s5clean bcacct maxms=1500
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 tads=260 settle=20 s5clean bcacct maxms=2500
	run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=30 tads=260 settle=20 s5clean bcacct=nomiss maxms=1500
	# the directory read again between OPEN_ITEM and ACTIVATE (cart_ram no
	# longer has the cart's table): nothing may start
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 bcreuse maxms=1500
	# a 400/800: XL/XE only, the SSI untouched
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 reset=por maxms=900
	# the engine's counters on the menu's row 6 after the cart's button, and
	# not after a power-on
	run "$NEW" xl expect-pass "$NEWMAP" scan bigstats maxms=600
	run "$NEW" xl expect-pass "$NEWMAP" scan bigstats reset=por maxms=600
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
