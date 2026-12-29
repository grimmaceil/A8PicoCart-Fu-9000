#!/bin/bash
# Runs the firmware in rp2040js against simulated XL/XE and 400/800 cartridge
# buses (see bus_sim.mjs). Needs node >= 18; run ../../build.sh first.
#   ./run_all.sh [new.uf2] [upstream.uf2]
set -u
cd "$(dirname "$0")"
NEW="${1:-../../build/a8_pico_cart.uf2}"
NEWMAP="${NEW%.uf2}.elf.map"
OLD="${2:-../../build/baseline/a8_pico_cart.uf2}"
# (rp2040js and the boot ROM are in vendor/rp2040js: no npm install, no download)
PAL=$(node -e 'console.log(1e9/1773447)')
# the flash images and pages tests/run_tests.sh makes: every run below needs its own; none may be skipped quietly
missing=$(for f in flashfs-16.img flashfs-4m.img flashfs-big.img flashfs-f.img flashfs-fam.img flashfs-m.img flashfs-n.img flashfs-pick.img flashfs-r.img flashfs-rand12.img flashfs-rand30.img flashfs-rand108.img flashfs-s.img flashfs-t.img flashfs-x.img flashfs.img reader-page.bin; do [ -f "$f" ] || printf ' %s' "$f"; done)
[ -z "$missing" ] || { echo "run_all.sh: missing$missing: run tests/run_tests.sh first" >&2; exit 2; }
fails=0
# job SCRIPT ARGS: one run. BENCH_LIST=1 (tests/bench.py): instead its line, the script and its
# arguments with \x1f between, and nothing else printed or run
job() { node --max-old-space-size=4096 "$@" || { echo "  ^^^ UNEXPECTED RESULT"; fails=$((fails+1)); }; echo; }
[ -z "${BENCH_LIST:-}" ] || { exec 3>&1 >/dev/null; job() { (IFS=$'\x1f'; echo "$*") >&3; }; }
run() { job bus_sim.mjs "$@"; }

echo "### this firmware"
# RD5 high first thing in main(), and kept high until the menu is served;
# reset=por: after a power-on the cart measures until 100ms, then serves: by 130ms, as a 16K 800's
# OS looks for a cartridge 135ms after its 6502 starts (32K: 265, 48K: 329), which is after the firmware's start
run "$NEW" ras expect-pass "$NEWMAP" rd5by=1 reset=por readyby=130
run "$NEW" ras expect-pass "$NEWMAP" td=70 gates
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
# a misread command byte that would switch the cart off ($FF with nothing chosen; or after a disk's OPEN_ITEM
# with no MOUNT_ATR_400)
run "$NEW" ras expect-pass "$NEWMAP" badcmd
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img badcmd=atr
# after a watchdog reboot the menu's re-sent command gets the reason as its
# error, and RAM_PROBE and BANK3 get $D501 = 0: the menu doesn't go on with
# the probe (its writes at $A000 against the menu loop, which drives S5) or
# show a mark (it shows BANK3's reason in its error box); other commands keep 1
run "$NEW" ras expect-pass "$NEWMAP" reset=wd diag=fault diagcmd=31
run "$NEW" ras expect-pass "$NEWMAP" reset=wd diag=hang diagcmd=33
run "$NEW" ras expect-pass "$NEWMAP" reset=wd diag=fault diagcmd=01
# a cartridge in the 800's right slot: a 16K image without a header gets the
# type list without the types that show $8000-$9FFF (OSS 034M first), and
# its first row opens; an 8K one opens; without one, or on an XL/XE, the
# list has all six groups, Standard/MegaCart 16K (26) first
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-16.img cart16 rightslot
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-16.img cart16
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-16.img cart16 rightslot
# ... and it starts there (the list's first row, Standard/MegaCart 16K, 26): an XL/XE drives RD4 whatever RD4 read at the
# cart's start (no right slot), so the 16K cartridge maps; so it does on
# a 400/800 without a right slot cartridge. (No second core in these
# runs: core 0 in the engine, RD4 and RD5 high. Its bytes: famfs rom16,
# below: a 400/800 with $FF for the 0 at $9FFC, an XL/XE the 0)
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-16.img cart16 rightslot launch16
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-16.img cart16 rightslot launch16 reset=por
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-16.img cart16 launch16
# the menu's bus timing scan: the cart finds its sample point with the menu
# echoing reads back; it must never drive RAM cycles, even past the eye's edge
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600 td=130
run "$NEW" ras expect-pass "$NEWMAP" scan maxms=600 tads=200
run "$NEW" xl expect-pass "$NEWMAP" scan maxms=600
run "$NEW" xl expect-pass "$NEWMAP" scan maxms=600 period="$PAL"	# (to v0.4 a step that ended on a read of the cart left D0-D7 on in the next cycle)
# RESET in the menu three times, the Pico not restarted: each scan again
# from the measurement's starting point, choosing what the first chose, not
# later each time (finding 11). The control must fail: each of those scans
# starts from the point in use, as before the fix, and chooses later
run "$NEW" ras expect-pass "$NEWMAP" scan rescans=3 maxms=1500
run "$NEW" ras expect-pass "$NEWMAP" scan rescans=3 maxms=1500 td=130
run "$NEW" ras expect-fail "$NEWMAP" scan rescans=3 drift maxms=1500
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
# (the checker's own control, a cartridge loop of upstream's with a RAM card's
# reads at $8000-$9FFF, went with those loops in v0.2.19: the cartridges are
# the engine's on both machines, bigcart=, which checks every cycle the same way)
echo "### the menu's first commands against a real flash file system (tests/run_tests.sh builds flashfs.img)"
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img dirtest=5:ALPHA.CAR reset=por
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img dirtest=5:ALPHA.CAR cctl=120
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img dirtest=5:ALPHA.CAR
# the menu's banner, chunk by chunk (CART_CMD_BANNER), the version drawn in; the control expects a byte wrong
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img bannertest
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img bannertest
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img bannertest=ctl
echo "### names and drives: short and whole names, the drive list, mounting it (flashfs.img)"
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img drivetest maxms=900
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img drivetest maxms=900
# a search's results in a folder, each naming it by its place in search_dirs (v0.3.11, the RAM design's step 1): the
# names, the whole long name from the folder, the result mounted and added to the drive list by its folder's path.
# The control: the long name looked for in the root (where it isn't)
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-s.img searchtest maxms=900
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-s.img searchtest maxms=900
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-s.img searchtest=ctl maxms=900
# ... then ATR mode: the firmware's patch of the trap, pprn $FF with the
# printer off, $40 with it on
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img drivetest activate=off maxms=900
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs.img drivetest activate=off maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img drivetest activate=on maxms=900
echo "### ten disks: the drive list to its end, their tags, all ten mounted, in Remember's record (flashfs-m.img); a record of the older firmware (flashfs.img)"
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-m.img rtest=tenwrite reset=run maxms=2500
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-m.img rtest=tenwrite reset=run maxms=2500
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-m.img rtest=ten reset=por rd5by=1 readyby=300 maxms=1500
# version 1 records (4 drives) still read, start what they started, and
# stay until something changes
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=disks v1 reset=por rd5by=1 readyby=300 maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=cart v1 reset=por rd5by=1 readyby=300 maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=oldrec v1 reset=wd maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-r.img rtest=button v1 reset=run maxms=1500
# controls: the ten-disk record isn't there after the cart's button, and
# "oldrec" needs its old record
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-m.img rtest=ten reset=run maxms=1500
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img rtest=oldrec reset=wd maxms=900
echo "### the ten disks served (flashfs-m.img): SELECT takes D1: through them, D2:-D4: keep theirs (core 0's command path)"
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-m.img disktest maxms=3000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-m.img disktest maxms=3000
# control: D2: expected to move with D1: must fail
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-m.img disktest d2moves maxms=3000
# a sector written and read back: its slot, the map through the drive's journal; the same bytes again: nothing written
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-m.img disktest diskwrite maxms=3000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-m.img disktest diskwrite maxms=3000
echo "### ATX and CAS: the drive list, a tape's records through its window, TapeVbi taken out at its end (flashfs-f.img)"
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-f.img tapetest maxms=900
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-f.img tapetest maxms=900
# control: TapeVbi expected out 4 s after the last record, not 5: must fail
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-f.img tapetest=early maxms=900
echo "### Remember: a record in flash; what a power-on starts; the button forgets; what is written (flashfs.img, flashfs-r.img)"
# after a power-on the item is pending and RESUME starts it; RD5 and the
# menu as early as without a record
for t in cart xex disks xboot missing; do
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img rtest=$t reset=por rd5by=1 readyby=300 maxms=900
done
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-f.img rtest=tape reset=por rd5by=1 readyby=300 maxms=900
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
# the type picked from the list for an image without a header is in the record's byte 15 (flashfs-pick.img: R008.BIN;
# a CAR named .BIN: 0 there). The control: 0 expected after each pick, as before v0.3.5
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-pick.img rtest=pickwrite reset=run maxms=1500
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img rtest=pickwrite reset=run maxms=1500
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-pick.img rtest=pickwrite pickrec=0 reset=run maxms=1500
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
echo "### on USB: the flash read test (F), '?' and 'B', usb_sim.mjs"
# usb_sim.mjs checks every run: the report to its end, no flash code with
# the SSI off its normal setup, the SSI, the clock, the watchdog and the
# pins back afterwards, the main loop going on, no bus pin driven. The
# flash is this script's model. (The flash read measurement, USB M, and
# its runs here were removed at the merge of bank3 and bigcart1, for RAM)
runu() { job usb_sim.mjs "$NEW" "$NEWMAP" "$@"; }
# F, the flash read test, with its reference in cart_ram; its second half at the cartridges' clock and divider (the line; and
# usb_sim.mjs, by its own clk_sys, which follows the PLL's registers: no read of F's with the flash over its rated 108 MHz)
runu cmd=F 'want=second pass differs in 0 of 1024 blocks' 'want=delay 3: no bad blocks in 3 passes' "want=214\.3 MHz / 2 \(flash 107\.14 MHz\), delay 2 \(the cartridges'\): no bad blocks in 3 passes"
# T, the flash byte test: its RAM code (ft_dr, ft_bytes) in the usb set, its words at cart_ram 0-32K beside TinyUSB's
# .usb_bss (81,920): a move of either breaks only T (usb_sim.mjs wants its report's last line)
runu cmd=T
# '?' and 'B' as a terminal sends them, through TinyUSB (its RAM code) and a host's CDC model: the boot line, and B's
# reboot into the boot ROM's USB boot, how a cart with its case closed is flashed
runu 'cmd=?'
runu cmd=B
echo "### carts over 128K (bigcart.h; flashfs-big.img, its flash sectors scattered; a model of the flash interface)"
# An XL/XE (from v0.2.19 on the engine the 400/800 has: bc800.S, the read
# loop on core 0, the bank side bc8_bankx on core 1 with the sample point
# fixed at 53 cycles after PHI2's fall and the wait for its rise): from
# the menu's OPEN_ITEM (the views, the power-on view in the buffer, the
# preflight at the fast divider) and ACTIVATE on, against the model of
# the cartridge. The bus: selects that follow the address (s5clean: the
# MMU's), address lines that change together (settle=20), valid 100 and
# 140 ns into the cycle; NTSC and PAL. xip=11: the flash byte takes 53 cycles, the
# board's longest (50-52 measured with RX delay 1, the run has 2; 7, 49 cycles, until v0.3.31: too fast, it hid 4 cycles). Every read in time (70 ns
# before PHI2 falls), nothing driven in any other cycle, both loops alone
# in their code, core 0 never waiting for core 1's flash read
XL8="settle=20 s5clean xip=11"
for t in 30 31 32 42 61 64 75; do
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=$t $XL8 tads=100 maxms=6000
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=$t $XL8 tads=140 maxms=6000
done
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 $XL8 tads=140 period="$PAL" maxms=6000
# control: the address valid only at 260 ns (flash bytes late). And a bus whose address lines wander for 80 ns with the
# selects garbage too: a control until v0.3.29's polled loop; the timed one (v0.3.30) samples after it and must pass
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=42 $XL8 tads=260 maxms=6000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 xip=11 tads=140 maxms=6000
for t in 1 2 3 8 9 10 11 12 13 14 15 17 18 22 23 24 25 26 27 28 29 33 34 35 36 37 38 39 40 41 43 44 45 46 50 51 52 54 55 56 57 58 67 69 70 104 110 111 rom16 rom32 rom64 rom128; do
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $XL8 tads=100 maxms=6000
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $XL8 tads=140 maxms=6000
done
for t in 12 18; do run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $XL8 tads=260 maxms=6000; done
# an image at $8000 only: Low bank 8K (53) is served; Right slot 8K and 4K (21, 59) are refused with
# BIGCART_MSG_RIGHT (the XL OS starts no right slot cartridge), nothing read at the fast divider, the menu goes on
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=53 $XL8 tads=140 maxms=6000
for t in 21 59; do run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $XL8 tads=140 maxms=6000; done
# a flash that reads a wrong bit now and then at the fast divider: the
# preflight's error, and the menu goes on. The control: the same flash
# must not get through as a good one
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 bcbad maxms=1200
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=42 bcbad bcwant=run tads=100 settle=20 s5clean maxms=2500
# the directory read again between OPEN_ITEM and ACTIVATE (cart_ram no
# longer has the cart's table): nothing may start
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 bcreuse maxms=1500
# a 400/800 (the same engine: the read loop bc_read8 / bc_read16 on core
# 0, the bank side bc8_bank on core 1): the user's 800 (pin S low 148 ns, the
# scan's sample point 53), selects that follow the address, the address
# valid at 100, 140 and 180 ns; by address 8K and 16K, by data. xip=11:
# the board's longest flash byte (see above). Every run
# checks the preflight and the loops at the cartridge clock (214.3 MHz, 1.15
# V, nothing switches it), the launch line, and that both loops run alone: each
# PC in its own code, interrupts off, core 0 writing GPIO_OUT only, core
# 1 never reading flash (the build with a buffer: never while core 0
# does), every byte from the flash window. The control: 260 ns, flash
# bytes late. With a cartridge in
# the right slot: refused on the 800, the SSI untouched; an XL/XE runs it
# whatever RD4 read.
# (There is one build: the engine has its 16K buffer always.)
B8="td=148 delay=53 settle=20 s5clean reset=por xip=11"
# bcrun=N with bcimg=BIGRANDnn.CAR (tests/mkbigtest.py --rand) runs the
# cartridge's own program on this bus for N passes: hours each. Here its first 60,000 bus cycles, which have the buffer's fill in them
# (2,048 after the first switch on): 16K and 8K banks, an XEGS, an XL/XE. (v0.3.31 jammed at 18,447 and passed all else here)
for t in 30 12 108; do run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-rand$t.img bigcart=$t bcimg=BIGRAND$t.CAR bcrun=1 bcmax=60000 $B8 tads=180; done
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-rand30.img bigcart=30 bcimg=BIGRAND30.CAR bcrun=1 bcmax=60000 settle=20 s5clean tads=140 xip=11
# ... and the scripts with the fill among their switches (stay=8: the buffer is a view's after 8 bus cycles, not 2,048): a switch in the
# cycle after a late flash read. 18, Bounty Bob, switches by reading (the first cure of v0.3.31's fault lost its switches on a 400/800)
for t in 12 18 33 54; do run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $B8 tads=180 stay=8 maxms=6000; done
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 $B8 tads=180 stay=8 maxms=6000
for t in 12 18 33; do run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $XL8 tads=140 stay=8 maxms=6000; done
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 $XL8 tads=140 stay=8 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 $B8 tads=100 maxms=3000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=42 $B8 tads=140 maxms=3000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=75 $B8 tads=180 maxms=4500
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 $B8 tads=100 maxms=2000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 $B8 tads=180 maxms=2000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=61 $B8 tads=100 maxms=4500
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=64 $B8 tads=140 maxms=4500
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-big.img bigcart=42 $B8 tads=260 maxms=3000
# every other type on the same engine (famfs: flashfs-fam.img, run_tests.sh: a CAR of each, and files without
# a header, rom16 to rom128: the type list, its first row, the guess): against a model of the cartridge (bus_sim.mjs, cartModel), the type's own switches, off and on,
# 4K banks, Bounty Bob's bank reads, the $9FFC patch; nothing driven in any other cycle
for t in 1 2 3 8 9 10 11 12 13 14 15 17 18 22 23 24 25 26 27 28 29 33 34 35 36 37 38 39 40 41 43 44 45 46 50 51 52 54 55 56 57 58 67 69 70 104 105 106 107 108 109 110 111 rom16 rom32 rom64 rom128; do
	# (oscold c1delay=400: the OS's cold start right after ACTIVATE, the second core 0.4 ms to start)
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $B8 tads=180 oscold c1delay=400 maxms=6000
done
for t in 1 3 12 18 29 39 43 52 54 rom16; do
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $B8 tads=100 maxms=6000
done
for t in 12 18; do run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $B8 tads=260 maxms=6000; done
# b3on: with bank 3's RAM (the verdict "free" and the switch set here): the RAM read and written at
# $8000-$9FFF under a cartridge that shows only $A000-$BFFF, and in both 8Ks while the cartridge is off
for t in 1 3 8 12 18 33 39 46 52 54 58 69 110; do
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $B8 tads=180 b3on oscold c1delay=400 maxms=6000
done
# an image at $8000 only (21, 53, 59; RD5 low, or bank 3's RAM at $A000-$BFFF): the OS's cold start reads
# the image's 0 at $9FFC (never patched) and its JMP ($9FFE) lands in the image; with a cartridge in the
# right slot it is refused as every type that shows $8000-$9FFF
for t in 21 53 59; do
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $B8 tads=180 oscold c1delay=400 maxms=6000
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=$t $B8 tads=180 b3on oscold c1delay=400 maxms=6000
done
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=53 $B8 tads=100 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=21 rightslot reset=por maxms=900
# (a 16K image without a header and a right slot cartridge: the type list without what shows $8000-$9FFF, its first
# row OSS 034M served; the control: all six groups expected in the list)
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 rightslot $B8 tads=140 maxms=6000
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 rightslot pickall $B8 tads=140 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=1 rightslot $B8 tads=140 maxms=3000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=75 $B8 tads=180 b3on maxms=4500
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 $B8 tads=180 b3on maxms=2000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 rightslot reset=por maxms=900
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-big.img bigcart=30 rightslot tads=100 settle=20 s5clean maxms=1500
# Flash MegaCart 4 MB (63; flashfs-4m.img: BIG63.CAR alone): 256 16K banks, 257 views; the file's sector list
# (2 bytes a sector: 16,386 at cart_ram's start, bigcart.h's BC8_SEC_AT) lies over the buffer and core 1's view
# until the launch's check ends. The same engine, no
# instruction changed: the power-on bank 254, writes of banks 1, 253, 128, 0, 127, 254 at $D500-$D51F (a
# write above them and a read there switch nothing), $FF off and on, reads in the cycle after each switch;
# OPEN_ITEM's answer within 2 s (one pass of the preflight: every run prints it). bcbad: the check fails, the
# menu reads its directory again (b3on too: bank 3's RAM, arena.h's AR_BANK3, after the engine, never under the list)
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-4m.img bigcart=63 $XL8 tads=140 maxms=6000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-4m.img bigcart=63 bcbad maxms=3000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-4m.img bigcart=63 $B8 tads=140 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-4m.img bigcart=63 $B8 tads=180 b3on oscold c1delay=400 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-4m.img bigcart=63 bcbad b3on td=148 delay=53 reset=por maxms=3000
echo "### a cartridge image by its bytes: a CAR header whatever the name, the type list for one without (flashfs-pick.img, flashfs-fam.img)"
# (docs/superpowers/specs/2026-12-18-cart-type-pick-design.md.) The menu lists .BIN (flashfs-pick.img: ten files,
# H45.BIN second); the control: what the menu listed before v0.3.5, the .CAR and .ROM files alone
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-pick.img dirtest=10:H45.BIN:1 reset=por
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img dirtest=10:H45.BIN:1
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-pick.img dirtest=6:H33.ROM reset=por
# a .BIN and a .ROM with a CAR header (OSS 043M 16K, Switchable XEGS 32K): opened at once as their type, on both
# machines. The control: another 16K type's model (Standard 16K's) expected
for t in hbin45 hrom33; do
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=$t $XL8 tads=140 maxms=6000
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=$t $B8 tads=180 oscold c1delay=400 maxms=6000
done
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-pick.img famfs bigcart=hbin45 bcas=2 $XL8 tads=140 maxms=6000
# without a header (and every famfs rom16-rom128 run above: the list, its first line): the list's lines (v0.3.10:
# every type its line by its own name, a group's lines together, $D501 1 on each but its first: the menu's bar spans
# them; the groups as bigcart.h's as), the guess's group first, and a type other than the guess picked (OPEN_ITEM of
# its group's first line), served as that type: OSS 16K type B and Blizzard 16K (15, 40), an 8K .BIN as Low bank 8K
# (53: on a 400/800 the OS's cold start finds it by its $9FFC), Williams 64K (8).
# Controls: the image expected to open at once (no list); every $D501 0 expected (no group marked); the CAR numbers' order
# expected (32K's list has the most common first); the guess's model expected
# where another type was picked, and the picked type's where the guess was
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom64 pick=8 $XL8 tads=140 maxms=6000
for t in 15 40; do
	run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pick=$t $XL8 tads=140 maxms=6000
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pick=$t $B8 tads=180 oscold c1delay=400 maxms=6000
done
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=bin8 pick=53 $XL8 tads=140 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=bin8 pick=53 $B8 tads=180 oscold c1delay=400 maxms=6000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 nolist $XL8 tads=140 maxms=6000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom64 pickmark $XL8 tads=140 maxms=6000
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom32 pickcar $B8 tads=180 maxms=6000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pick=40 bcas=26 $XL8 tads=140 maxms=6000
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pick=26 bcas=40 $B8 tads=180 maxms=6000
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-pick.img famfs bigcart=bin8 pick=53 bcas=1 $B8 tads=180 maxms=6000
# the guess by the start block (v0.3.24): W064.ROM has it where the 8K banks' types show it at power-on: Williams 64K (8) leads, and its first
# line starts that. R064.ROM, above, has it at its end: XEGS leads, not Williams, the size's (v0.3.25): the control expects that. (The runs above and
# below without one, R002, R040, R256: "Atari 2600" leads.)
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=wil64 $XL8 tads=140 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=wil64 $B8 tads=180 oscold c1delay=400 maxms=6000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom64 nostart $XL8 tads=140 maxms=6000
# load_file's other ways with a file without a header: one type of its size here (2K: 57): the list, with "Atari 2600";
# every type of it refused here (40K, Bounty Bob, on an 800 with a right slot cartridge): that type's refusal, not
# the size's; the guess refused here and one other type allowed (256K there: XEGS 256K, J(atari)Cart 256K): the
# list with that one, never started unasked; no type that size, no 2600's either (3K): "Unsupported ROM size "; a headerless 16K named .CAR: the list (its first row
# served). And "CART" with a header that doesn't fit (W016.CAR: type 2's in 16K): "CAR file is wrong size", not the
# list. Each refusal: nothing read at the fast divider, the menu goes on. Controls: another type's model (4K) for the
# 2K; the size's message expected for the 40K and W016.CAR, the CAR's for the 3K
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=bin2 $XL8 tads=140 maxms=6000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-pick.img famfs bigcart=bin2 bcas=58 $XL8 tads=140 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=rom40 rightslot reset=por maxms=900
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-pick.img famfs bigcart=rom40 rightslot bcwant=size reset=por maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=rom256 rightslot $B8 tads=140 maxms=6000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=rom3 $XL8 tads=140 maxms=6000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-pick.img famfs bigcart=rom3 bcwant=carsize $XL8 tads=140 maxms=6000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=car16 $XL8 tads=140 maxms=6000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-pick.img famfs bigcart=wcar16 $XL8 tads=140 maxms=6000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-pick.img famfs bigcart=wcar16 bcwant=size $XL8 tads=140 maxms=6000
# ESC (B, the stick left on the first row) in the list: the folder read again, ACTIVATE refused, nothing read at the
# fast divider, nothing started; another entry opened then is itself (F01.CAR: answer 1, its 8K's preflight; with the
# pick flag left set it would be the list's file again); then the list again and its first row, served. The control:
# the row picked instead of ESC (the cart ready): the same checks must fail
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pickesc $XL8 tads=140 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pickesc $B8 tads=180 maxms=6000
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pickesc=ctl $B8 tads=180 maxms=6000
# Remember: the type picked in the record's byte 15: a power-on restarts the image as that type with no list (RESUME
# answers 1), nothing written; a type of another size (XEGS 32K's for 16K): the guess; an older record's type that is
# now a group's member (XEGS 64K's, 13, v0.3.9): the guess, its group's row (34); a type refused here (Standard 16K's
# with a right slot cartridge): the guess's refusal (answer 4), no other type started, nothing written. The control:
# an older record (byte 15 0) where Blizzard 16K is expected: the guess is served
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pick=40 resume $XL8 tads=140 reset=por maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pick=40 resume $B8 tads=180 oscold c1delay=400 maxms=6000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 resume pickrec=12 $XL8 tads=140 reset=por maxms=6000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom64 resume pickrec=13 $XL8 tads=140 reset=por maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 rightslot resume pickrec=2 $B8 tads=140 maxms=6000
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-fam.img famfs bigcart=rom16 pick=40 resume pickrec=0 $B8 tads=180 maxms=6000
echo "### THE FEED from flash (v0.3.14, the RAM design's step 3: flashfs-x.img's 135,468-byte XEX; bus_sim.mjs bigcart=xex)"
# OPEN_ITEM's preflight and answer (2, the size), ACTIVATE, core 1 reading the next page ahead into the XIP cache, the
# loader's pages read as ReadBuffer reads them: every byte right, every one a cache hit, none waiting behind core 1's
# read; on both machines, with bank 3's RAM on a 400/800, the whole file on both. Controls: a page the loader never
# picks in order (page 2, then 7: not read ahead), every read a miss (cachemiss): both must fail
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-x.img bigcart=xex $XL8 tads=140 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-x.img bigcart=xex $B8 tads=180 maxms=6000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-x.img bigcart=xex $B8 tads=180 b3on maxms=6000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-x.img bigcart=xex xexall $XL8 tads=140 maxms=60000
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-x.img bigcart=xex xexall $B8 tads=180 maxms=60000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-x.img bigcart=xex xexjump $XL8 tads=140 maxms=6000
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-x.img bigcart=xex xexjump $B8 tads=180 maxms=6000
run "$NEW" xl expect-fail "$NEWMAP" fs=flashfs-x.img bigcart=xex cachemiss $XL8 tads=140 maxms=6000
echo "### the XEX feed's and the disks' loops (white box: cart_ram filled with a pattern)"
# (upstream's cartridge loops are in neither machine's build any more: the cartridges run on the engine, bigcart= above)
for e in feed_XEX_loader emulate_atr400; do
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
# (step 4, under a cartridge: the cartridges' engine has the RAM in its views: bigcart= with b3on, above)
# controls: the loops without bank 3 against the same scripts must fail (they
# serve no RAM), and so must a 48K machine's RAM card against a bank 3 loop
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_atr400_b3 fn=emulate_atr400_ras
# ... and the ATR script's BASIC (AW_SHOW = 2) without an image: the loop then
# shows the boot ROM, so its BASIC reads must fail
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_atr400_b3 nobasic
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_bank3:1 fn=feed_XEX_loader_ras
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_bank3:0 cardreads
# a fault on core 0 where it drives D0-D7 itself, the feed (feed_XEX_loader, emulate_bank3's): the program writes $82
# to $D500, past a short list as the old CAS feed had; a stale word there puts the page past SRAM, and the load after D0-D7 are made outputs
# bus-faults (bus_sim.mjs fault0). hardfault_report lets D0-D7 go on either core: never driven after it
run "$NEW" ras expect-pass "$NEWMAP" engine=feed_XEX_loader fault0
run "$NEW" xl expect-pass "$NEWMAP" engine=feed_XEX_loader fault0
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_bank3:1 fault0
echo "### bank 3 RAM, step 2, end to end: the probe, key K's command, an XEX launched (flashfs.img)"
# 32K with the switch on: the cart is the RAM, at the scan's sample point
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 b3launch=on maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 b3launch=on maxms=900 td=130
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 b3launch=on maxms=900 tads=200
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on maxms=900 reset=por
# the menu's self-test after K reports a failure (9/16): the switch stays
# off ("K=48K" normal), the RAM line's tail says " t9/16", nothing is
# driven at the launch
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on selffail maxms=900
# ... never comes back from it (crashed, or RESET): the cart stops being
# the RAM after 65536 bus cycles, RD4 low; K's late command finds the test
# not done (" t0/16"), and nothing is driven at the launch
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on selfgone maxms=900
# the switch off: nothing driven at $8000-$BFFF
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=off maxms=900
# 48K (the card's bytes on the cart's pins or not), 24K and 16K: K is
# refused (no mark, no tail), and the cart never drives where the card answers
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
# the bus timing scan run again (RESET in the menu): K switches bank 3 on
# as after the first scan, and the RAM is served (until the merge with the
# scan drift's fix K was refused there: "bus rescanned")
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 rescan b3launch=on maxms=1400
# the scan chose a sample point later than BANK3_DELAY_MAX (57): K refuses,
# the mark normal, the point in the RAM line's tail (" s58>57"), and
# nothing is driven; 57 itself is served
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on late=58 maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=on late=57 maxms=900
# Bank 3 on by itself (BANK3_AUTO, from the merge): the menu's start-up
# step. Its first REMEMBER answers bit 4 on a 32K machine (the verdict
# "free"), and the menu sends BANK3 with $D500 = 3: K's self-test, bank 3
# on ("K=48K" inverse), the XEX gets the RAM; after a second bus timing
# scan too; where it can't come on, the mark normal, the RAM line's tail
# says why and nothing is served: a sample point over 57 (57 itself is
# served), a failed self-test. 16K, 24K (odd), a right slot cartridge on
# RD4 and a 48K machine get no step and no mark
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start reset=por maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 b3launch=start maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 b3launch=start maxms=900 td=130
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img scan ramprobe=32 rescan b3launch=start maxms=1400
for m in 16 24 48 48v; do
	run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=$m b3launch=start maxms=900
done
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=rom rightslot b3launch=start maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start late=58 maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start late=57 maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start selffail maxms=900
# K switches it off after the start-up step; then RESET in the menu (the
# probe and the step again): the off lasts (the mark normal, no
# self-test) and nothing is served
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start koff maxms=1400
# The answer's control: merge-all's BANK3 answer (1 on, 0 off, not the
# mark's mask) expected: must fail
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start oldmark maxms=900
# The contention control: a right slot cartridge not seen on RD4: the
# start-up switches bank 3 on, the cart drives reads the ROM answers, and
# the checker must fail the run
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img ramprobe=rom b3launch=start maxms=900
# Remember keeps K's choice (the record's flags bit 4: switched off with
# K; bit 3, "on" in the bank3 builds up to 1c9f8aa, is ignored). A
# power-on with an XEX to start: the start-up step as above, then RESUME.
# The default (on, and an old record with bit 3): the self-test, the XEX
# gets bank 3; a failed self-test: it starts with 32K; a 48K machine: no
# step; K's off in the record: the mark normal, no self-test, 32K. Nothing is
# written to flash by the start-up. k: K switches it off after the step:
# written once with K's off, which lasts through RESET in the menu
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start b3rem=on reset=por maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start b3rem=old reset=por maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start b3rem=on selffail reset=por maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=48 b3launch=start b3rem=on reset=por maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start b3rem=off reset=por maxms=900
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start b3rem=k reset=por maxms=1400
# controls: a record with K's off read as on (the script expects the
# default where the record says off) must fail; so must K's off that
# doesn't last through RESET in the menu (the script's start-up step
# expects the self-test after koff's RESET)
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start b3rem=off b3want=on reset=por maxms=900
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs.img ramprobe=32 b3launch=start koff b3want=on maxms=1400
echo "### control: the XL/XE (= upstream) loop on a 400/800 bus must fail"
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_atr400 fn=emulate_atr400
echo "### a NES game in the menu (run_tests.sh: flashfs-n.img): .NES listed in either case, .FDS not, .NSF a tune; an Atari cartridge renamed .NES refused with nes_check's message; .ROM and .BIN the Atari loader's list, with "Atari 2600"; GAME.NES and GAME.A26 answered 6"
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-n.img nestest maxms=3000
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-n.img nestest maxms=3000
# controls: the FDS expected listed; the 2600's board expected another
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-n.img nestest=ctl maxms=3000
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-n.img nestest=board maxms=3000
echo "### the text reader opens a file on a real flash file system: its page as reader.c gives it on a PC (run_tests.sh: flashfs-t.img, reader-page.bin)"
run "$NEW" ras expect-pass "$NEWMAP" fs=flashfs-t.img readertest page=reader-page.bin maxms=900
run "$NEW" xl expect-pass "$NEWMAP" fs=flashfs-t.img readertest page=reader-page.bin maxms=900
# control: another page (the same one, a row down) must fail
node -e 'const fs=require("fs");const p=fs.readFileSync("reader-page.bin");fs.writeFileSync("reader-page-bad.bin",Buffer.concat([p.subarray(40),p.subarray(0,40)]))'
run "$NEW" ras expect-fail "$NEWMAP" fs=flashfs-t.img readertest page=reader-page-bad.bin maxms=900
[ -n "${BENCH_LIST:-}" ] || rm -f reader-page-bad.bin	# (listed: tests/bench.py takes it to the bench)
echo "### the text reader's bus loop (emulate_reader, core 1's while a text file is open), also at the timing margins"
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_reader
run "$NEW" xl expect-pass "$NEWMAP" engine=emulate_reader
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_reader td=70
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_reader td=130
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_reader period="$PAL"
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_reader tads=200
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_reader cctl=120
run "$NEW" xl expect-pass "$NEWMAP" engine=emulate_reader period="$PAL"
# core 1's whole routine: no watchdog while it serves (a reboot would take the
# ROM from under the 6502), one armed after the $D5DF write (the 6502 is in RAM)
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_reader fn=reader_core1 wdcheck
run "$NEW" xl expect-pass "$NEWMAP" engine=emulate_reader fn=reader_core1 wdcheck
# control: the loop alone arms nothing, so the same check must fail
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_reader wdcheck
echo "### control: its XL/XE loop on a 400/800 bus must fail"
run "$NEW" ras expect-fail "$NEWMAP" engine=emulate_reader fn=emulate_reader
echo "### 400/800 ATR mode bus loop at the timing margins"
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 td=70
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 td=130
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 period="$PAL"
run "$NEW" ras expect-pass "$NEWMAP" engine=emulate_atr400 tads=200
if [ -f "$OLD" ]; then
	echo "### upstream firmware (control: should fail on the 400/800 bus, pass on XL)"
	# checked against upstream's own menu ROM: this fork's has changed since. It is made once beside the
	# baseline (git is here, not on the bench's machines: tests/bench.py copies build/baseline with it)
	UPROM="$(dirname "$OLD")/rom.h"
	[ -f "$UPROM" ] || git show "fb0b361:source/Pico VSCode Project/a8_pico_cart/rom.h" > "$UPROM"
	run "$OLD" ras expect-fail "" rom="$UPROM"
	run "$OLD" xl expect-pass "" rom="$UPROM"
fi
echo "$fails unexpected result(s)"
exit $fails
