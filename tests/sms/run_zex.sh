#!/bin/bash
# The Master System's Z80 (FW/sms/sms_z80.c) alone:
#   - for the Cortex-M0+ without a warning, calling the core and nothing else: it runs from RAM, and a library's code would be in flash
#   - on the PC, zex.c's own tests: where a run ends, its clocks, the interrupt after EI, HALT, the NMI
#   - with ZEX (the folder roms of https://github.com/superzazu/z80, d64fe10: Frank D. Cringle's exercisers, GPL, never in the repository;
#     without it SKIP): zexdoc, all 67 groups, in the very clocks z80emu takes (superzazu's z80_tests.c has the number); zexall, all but five, the
#     undocumented bits 3 and 5 of F after CP and BIT n,(HL). The control: with one entry of a flag table wrong (DEC's V, $80 to $7F) zexdoc
#     must name DEC's groups (not IXH's to IYL's: there the exerciser counts the other index register, so $80 never comes)
# Usage (Linux/WSL):  [ZEX=FOLDER] tests/sms/run_zex.sh
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
PATH="$PATH:$HOME/opt/arm-gnu/bin"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
fail() { echo "FAIL run_zex.sh: $*"; exit 1; }

arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb -O2 -Wall -Wextra -Werror -I"$FW" -c "$FW/sms/sms_z80.c" -o "$T/arm.o" || fail "the M0+'s build"
calls="$(arm-none-eabi-nm -u "$T/arm.o" | awk '{print $2}' | xargs)"
[ "$calls" = "sms_in sms_out sms_wr" ] || fail "it calls $calls"
sed 's/(i) == 0x7F ? PF : 0/0/' "$FW/sms/sms_z80.c" > "$T/wrong.c"
cmp -s "$FW/sms/sms_z80.c" "$T/wrong.c" && fail "the control changes nothing"
CC=(gcc -O2 -Wall -Wextra -Werror "-I$FW" "-I$FW/sms" "$HERE/zex.c")
"${CC[@]}" "$FW/sms/sms_z80.c" -o "$T/zex" && "${CC[@]}" "$T/wrong.c" -o "$T/wrong" || fail "the PC's build"
"$T/zex" || exit 1

[ -d "$ZEX" ] || { echo "SKIP zexdoc, zexall: set ZEX"; exit 0; }
"$T/zex" "$ZEX/zexdoc.cim" > "$T/zexdoc" &
"$T/zex" "$ZEX/zexall.cim" > "$T/zexall" &
"$T/wrong" "$ZEX/zexdoc.cim" > "$T/control" &
wait
# is NAME GROUPS: of its 67 groups those are wrong, and no others
is() {
	local ok bad
	ok=$(grep -c "  OK" "$T/$1") bad="$(sed -n 's/^\r*\(.*[^.]\)\.\.\.*  ERROR.*/\1/p' "$T/$1" | paste -sd' ')"
	echo "$1: $ok of 67 groups${bad:+, wrong: $bad}; $(tail -1 "$T/$1")"
	[ "$bad" = "$2" ] && [ $((ok + $(grep -c ERROR "$T/$1"))) = 67 ] || fail "$1, wanted wrong: ${2:-none}"
}
is zexdoc ""
[ "$(tail -1 "$T/zexdoc")" = "46734978649 clocks" ] || fail "zexdoc's clocks, wanted 46734978649"
is zexall "aluop a,nn aluop a,<b,c,d,e,h,l,(hl),a> aluop a,<ixh,ixl,iyh,iyl> aluop a,(<ix,iy>+1) bit n,<b,c,d,e,h,l,(hl),a>"
is control "<inc,dec> a <inc,dec> b <inc,dec> c <inc,dec> d <inc,dec> e <inc,dec> h <inc,dec> l <inc,dec> (hl) <inc,dec> (<ix,iy>+1)"
echo "run_zex.sh: PASS"
