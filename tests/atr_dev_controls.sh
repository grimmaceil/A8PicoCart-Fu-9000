#!/bin/bash
# Controls for test_atr_dev.c: the test must fail for each of these wrong
# drive lists (atr_dev.c with one line changed), or it proves nothing about
# the ten-disk list. Run by run_tests.sh; a control that passes is a failure.
#   atr_dev_controls.sh [work directory]
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../source/Pico VSCode Project/a8_pico_cart"
OUT="${1:-$(mktemp -d)}"
bad=0
n=0
control() {	# what is wrong, the sed expression that makes it so
	n=$((n + 1))
	sed -e "$2" "$FW/atr_dev.c" > "$OUT/atr_dev_control.c"
	if cmp -s "$FW/atr_dev.c" "$OUT/atr_dev_control.c"; then
		echo "atr_dev control \"$1\": the change no longer applies to atr_dev.c: FAIL"; bad=1; return
	fi
	gcc -std=c11 -w -I"$FW" "$HERE/test_atr_dev.c" "$OUT/atr_dev_control.c" "$FW/atr_sio.c" -o "$OUT/test_atr_dev_control"
	if "$OUT/test_atr_dev_control" > /dev/null; then
		echo "atr_dev control \"$1\": test_atr_dev passes with it: FAIL"; bad=1
	fi
}
# D1: goes round the drives (four) only: disks 5-10 are never reached
control "D1: round the four drives only" 's/d->image\[0\] + 1) % d->disks/d->image[0] + 1) % d->n/'
# every drive moves, as before the ten-disk list: a save disk in D2: goes away
control "D2: moves with D1:" 's/d->image\[0\] = (uint8_t)((d->image\[0\] + 1) % d->disks);/d->image[0] = (uint8_t)((d->image[0] + 1) % d->disks); d->image[1] = (uint8_t)((d->image[1] + 1) % d->disks);/'
# the empty sector: the other disks in the list's order from the second, not from D1:'s
control "empty sector: from disk 2, not from D1:'s disk" 's/disks\[(d->image\[0\] + k) % d->disks\]/disks[k]/'
# ... and only the drives' disks looked at
control "empty sector: the four drives' disks only" 's/for (unsigned k = 1; k < d->disks; k++)/for (unsigned k = 1; k < d->n; k++)/'
# directory ends kept for four disks: disk 5 gets disk 1's
control "directory ends for four disks" 's/static uint16_t drives_dir_end(atr_drives_t \*d, unsigned i, const atr_disk_t disks\[\])/static uint16_t drives_dir_end(atr_drives_t *d, unsigned i, const atr_disk_t disks[]) { unsigned j = i % 4; if (!d->dir_known[j]) { d->dir_end[j] = atr_dos2_dir_end(\&disks[i]); d->dir_known[j] = true; } return d->dir_end[j]; } static uint16_t drives_dir_end_unused(atr_drives_t *d, unsigned i, const atr_disk_t disks[])/'
# one disk "swaps"
control "one disk swaps" 's/held \&\& !d->select_held \&\& d->disks > 1/held \&\& !d->select_held/'
[ $bad = 0 ] || exit 1
echo "test_atr_dev's controls: PASS ($n wrong drive lists, each fails the test)"
