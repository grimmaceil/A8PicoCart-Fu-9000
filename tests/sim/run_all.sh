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
# after a watchdog reboot the menu's re-sent command gets the reason as its
# error, and RAM_PROBE and BANK3 get $D501 = 0: the menu doesn't go on with
# the probe (its writes at $A000 against the menu loop, which drives S5) or
# take the switch as on; other commands keep 1
run "$NEW" ras expect-pass "$NEWMAP" reset=wd diag=fault diagcmd=31
run "$NEW" ras expect-pass "$NEWMAP" reset=wd diag=hang diagcmd=33
run "$NEW" ras expect-pass "$NEWMAP" reset=wd diag=fault diagcmd=01
# a cartridge in the 800's right slot: a 16K cartridge (its loop drives reads
# at $8000-$9FFF) is refused with a message, an 8K one opens; without one,
# or on an XL/XE, both open
if [ -f flashfs-16.img ]; then
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-16.img cart16 rightslot
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-16.img cart16
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-16.img cart16 rightslot
	# ... and it runs there: an XL/XE drives RD4 as upstream does, whatever
	# RD4 read at the cart's start (no right slot), so the 16K cartridge maps;
	# so it does on a 400/800 without a right slot cartridge
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-16.img cart16 rightslot launch16
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-16.img cart16 rightslot launch16 reset=por
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-16.img cart16 launch16
fi
# the menu's bus timing scan: the cart finds its sample point with the menu
# echoing reads back; it must never drive RAM cycles, even past the eye's edge
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600 td=130
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600 tads=200
run "$NEW" xl expect-pass "$NEWMAP" scan maxms=600
echo "### bank 3 RAM, step 1: the menu's RAM probe (bank3.h): the verdict for each machine, and the cart never drives a cycle in bank 3"
# 48K: a RAM card answers the probe's reads at $8000 (48v: and the cart's pins
# show its bytes); 32K: the only "free"; 24K (an 8K card) and 16K: never
for m in 48 48v 32 24 16; do
	run "$NEW" ras expect-pass "$NEWMAP" ramprobe=$m reset=por
done
# after the bus timing scan, so with the sample point it chose, at the
# timing margins: the probe's writes are latched right there (w16/20)
run "$NEW" ras expect-pass "$NEWMAP" scan ramprobe=32 maxms=700
run "$NEW" ras expect-pass "$NEWMAP" scan ramprobe=48v maxms=700 td=130
run "$NEW" ras expect-pass "$NEWMAP" scan ramprobe=32 maxms=700 tads=200
run "$NEW" ras expect-pass "$NEWMAP" ramprobe=32 cctl=120
run "$NEW" ras expect-pass "$NEWMAP" ramprobe=48 period="$PAL"
# an XL/XE: no probe, only the line
run "$NEW" xl expect-pass "$NEWMAP" ramprobe=48
# controls: the verdict is the machine's (a 48K machine's script against the
# 32K answer would pass if the cart answered "free" whatever it saw: the
# script's answer is fixed per machine, so a wrong one fails: want=)
run "$NEW" ras expect-fail "$NEWMAP" ramprobe=48 want=32 reset=por
# A cartridge in the 800's right slot (a ROM at $8000-$9FFF) looks like an
# empty bank to the probe: no compare passes, RAMSIZ is $80, the cart has
# the writes. But it ties RD4 to +5V, and the cart reads RD4 at its start
# (rightslot): "right", never "free", r1 in the line. A control: such a
# cartridge that doesn't show on RD4 is "free" (the rule stays: that slot
# empty), and with rightslot another machine's line must fail
run "$NEW" ras expect-pass "$NEWMAP" ramprobe=rom rightslot reset=por
run "$NEW" ras expect-pass "$NEWMAP" ramprobe=rom rightslot
run "$NEW" ras expect-pass "$NEWMAP" ramprobe=48v rightslot reset=por
run "$NEW" ras expect-pass "$NEWMAP" ramprobe=rom reset=por
# ... and with such a cartridge the cart never drives RD4 at all (every
# rightslot run checks it, from the Pico's first instruction); without one
# it drives it as always (the probe's RD4 checks in every other run)
run "$NEW" ras expect-pass "$NEWMAP" rightslot reset=por
run "$NEW" ras expect-pass "$NEWMAP" rightslot sled
run "$NEW" ras expect-fail "$NEWMAP" ramprobe=rom rightslot want=48 reset=por
# W in the line: in the pass with RD4 high the cart latched the 6502's 16
# pattern writes right (W16/20, in every line above). A control: the writes
# not on its pins (as the user's 800 shows them with RD4 low) must fail
run "$NEW" ras expect-fail "$NEWMAP" ramprobe=32 hidew reset=por
# ... and the same for the writes at $A000-$BFFF ("+16/20"; the cart must not
# drive one of them, as the menu's own loop would): hidden, not "free"
run "$NEW" ras expect-fail "$NEWMAP" ramprobe=32 hidew5 reset=por
# the probe as a real 6502 doesn't run it, without the read before each
# write (40 cycles in bank 3, not 60): the log isn't whole, the verdict "odd"
run "$NEW" ras expect-pass "$NEWMAP" ramprobe=32 nodummy reset=por
# ... and the checker does catch a cart that drives where a RAM card answers:
# a 32K cartridge loop (it serves $8000-$9FFF) with a card's reads there
# fails; the 8K loop, which leaves them alone, passes
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_XEGS_32k:0 cardreads
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_standard_8k cardreads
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
echo "### cartridge emulation loops (white box: cart_ram filled with a pattern)"
for e in emulate_standard_8k emulate_XEGS_32k:0 emulate_atarimax_128k emulate_megacart:64 feed_XEX_loader emulate_atr400; do
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e
	run "$NEW" xl expect-pass "$NEWMAP" engine=$e
done
echo "### bank 3 RAM, step 2: the loops that serve it (white box: emulate_bank3 with nothing else and with the XEX feed, emulate_atr400_b3): reads, writes latched, a write never driven, RD4/RD5 high"
for e in emulate_bank3:0 emulate_bank3:1 emulate_atr400_b3; do
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e td=70
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e td=130
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e period="$PAL"
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e tads=200
done
# ... at the user's 800's timing (pin S low ~148ns, the first scan's sample
# point 53, and 4 either side): the ATR loop's reads, the trap's ones after
# its own writes too (AW_GO's: once per SIO command), in time (54a2e4f's
# weren't: Alice in Wonderland crashed on load with bank 3 on)
for d in 49 53 57; do
	run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400_b3 td=148 delay=$d
done
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_bank3:0 td=148 delay=53
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_bank3:1 td=148 delay=53
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 td=148 delay=53
# step 4, under a cartridge: an 8K one (ROM at $A000, RAM at $8000), and
# Williams (the bank register; the cartridge switched off: the RAM there)
for e in emulate_bank3:2 emulate_bank3:3; do
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e td=130
	run "$NEW" ras expect-pass "$NEWMAP" engine=$e tads=200
done
# ... controls: the cartridge's own loop serves no RAM, and the Williams
# script against the 8K mode (no bank register) reads the wrong bank
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_bank3:3 fn=emulate_williams_ras
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_bank3:3 fn=emulate_bank3 fnarg=2
# controls: the loops without bank 3 against the same scripts must fail (they
# serve no RAM), and so must a 48K machine's RAM card against a bank 3 loop
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_atr400_b3 fn=emulate_atr400_ras
# ... and the ATR script's BASIC (AW_SHOW = 2) without an image: the loop then
# shows the boot ROM, so its BASIC reads must fail
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_atr400_b3 nobasic
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_bank3:1 fn=feed_XEX_loader_ras
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_bank3:0 cardreads
if [ -f flashfs.img ]; then
	echo "### bank 3 RAM, step 2, end to end: the probe, key K's command, an XEX launched (flashfs.img)"
	# 32K with the switch on: the cart is the RAM, at the scan's sample point
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 b3launch=on maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 b3launch=on maxms=900 td=130
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 b3launch=on maxms=900 tads=200
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on maxms=900 reset=por
	# the menu's self-test after K reports a failure (9/16): the switch stays
	# off, the line says so, nothing is driven at the launch
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on selffail maxms=900
	# ... never comes back from it (crashed, or RESET): the cart stops being
	# the RAM after 65536 bus cycles, RD4 low; K's late command finds the test
	# not done (0/16), and nothing is driven at the launch
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on selfgone maxms=900
	# the switch off: nothing driven at $8000-$BFFF
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=off maxms=900
	# 48K (the card's bytes on the cart's pins or not), 24K and 16K: K is
	# refused, and the cart never drives where the card answers
	for m in 48 48v 24 16; do
		run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=$m b3launch=on maxms=900
	done
	# a right slot cartridge, seen on RD4: K is refused, and the cart never
	# drives a read its ROM answers
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=rom rightslot b3launch=on maxms=900
	# The contention control: the same cartridge not seen on RD4: K switches
	# bank 3 on, the cart drives reads the ROM answers, and the checker must
	# fail the run
	run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img ramprobe=rom b3launch=on maxms=900
	# the bus timing scan run again (RESET in the menu): K is refused, nothing
	# is driven; without the second scan the same run serves the RAM (above)
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 rescan b3launch=on maxms=1400
	# the scan chose a sample point later than BANK3_DELAY_MAX (57): K refuses,
	# with the point in its line, and nothing is driven; 57 itself is served
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on late=58 maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on late=57 maxms=900
	# Remember keeps bank 3's switch (the record's flags bit 3, off unless K
	# put it on): a power-on with it on offers it in REMEMBER's answer where K
	# could switch it on (bit 4), the menu runs K's self-test (BANK3 with
	# $D500 = 3), and RESUME starts the remembered XEX with bank 3; a failed
	# self-test leaves it off for this run and the record as it was; a 48K
	# machine gets no offer; with it off the commands and the launch are as
	# before. K with Remember on writes the switch to the record (once, after
	# the self-test passed; a failed one writes nothing)
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on b3rem=on reset=por maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on b3rem=on selffail reset=por maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=48 b3launch=on b3rem=on reset=por maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on b3rem=off reset=por maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on b3rem=k reset=por maxms=900
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on b3rem=k selffail reset=por maxms=900
fi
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
