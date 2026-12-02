#!/bin/bash
# RAM-only check for the big carts' code that runs with the flash off its
# normal setup (bigcart.c's bc_* functions: the preflight and the engines run
# with the flash at clk_sys/2): they must be in RAM and must not call or read
# flash, or the Pico hangs or runs garbage with the SSI off its normal setup
# (as USB 'F' did once: docs/TEST-LOG.md, `370fd65`). In the build's
# disassembly, for every bc_* function in RAM, and for the list below, which
# must all be in RAM: every bl goes to RAM, and not to a linker veneer (one
# placed in RAM may jump on to flash); a blx (a call through a register)
# only in bc_leave, which calls the boot ROM's routines and boot2's RAM copy;
# no literal is a flash address (0x10000000-0x13ffffff), but the uncached
# window's base (0x13000000), for the read under test.
# The control: bigcart_load, which runs from flash and calls flash, must
# fail the same check, or the check proves nothing.
# (Until the merge of bank3 and bigcart1 this checked the flash read
# measurement's fm_* functions too, USB 'M': removed then, for RAM.)
# The 400/800 engines (bc800.S: bc_run_s5_ras, bc_run_16k_ras) run with
# nothing beside them from the menu's start of a cart to the cart's button,
# so they are held to more: no call or return of any kind, no stack, no
# change of the interrupt state; every branch stays inside the function;
# every load is GPIO_IN (r4 + 4), the table (r6 + r2), the byte itself
# (r2 + r1: a hot sector in RAM or the uncached XIP window), SysTick's value
# (a register + 8 through itself), the log's variables (sp), a table bin
# (r2) or a literal; every store is GPIO_OUT, GPIO_OE_SET or GPIO_OE_CLR
# (r4 + 16, 36, 40), SysTick's value or reload value, RD4's and RD5's pad
# control (r1 + 0, 8), the log's variables (sp + 0 to 8), the ring's slot (stmia r0) or a
# table bin (strh r0, [r2]); and the literals are the two masks, SysTick's
# and the pad control's addresses, nothing else: no flash address, no SSI, no
# other peripheral. Their control: the XL/XE engine bc_run_16k, which counts
# through a literal's pointer, must fail it.
# Run ./build.sh first.
# Usage (Linux/WSL):  tests/ram_only.sh [this-build.elf]
set -eo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -d "$HOME/opt/arm-gnu/bin" ] && export PATH="$HOME/opt/arm-gnu/bin:$PATH"
ELF="${1:-$HERE/../build/a8_pico_cart.elf}"
NEED="bc_ssi bc_leave bc_preflight bc_enter bc_run_s5 bc_run_s4s5 bc_run_16k bc_enter_ras bc_run_s5_ras bc_run_16k_ras bc_xmeasure bc_xtime"
CONTROL="bigcart_load"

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
	case "$name" in bc_leave|bc_leave.*) ;; *)
		echo "$body" | awk '$2 == "blx" { f = 1 } END { exit !f }' && bad="$bad a call through a register;" ;;
	esac
	lits="$(echo "$body" | awk '$2 == ".word" && $3 ~ /^0x1[0-3][0-9a-f]{6}$/ && $3 != "0x13000000" { print $3 }')"
	[ -n "$lits" ] && bad="$bad flash addresses: $(echo $lits);"
	echo "$bad"
}

fails=0 checked=0
# every bc_ function (the compiler may make clones: bc_ssi.constprop.0)
ALL="$(grep -oE '^[0-9a-f]+ <bc_[A-Za-z0-9_.]+>:' "$DIS" | sed -E 's/ <(.*)>:$/ \1/')"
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
caddr="$(grep -oE "^[0-9a-f]+ <$CONTROL>:" "$DIS" | cut -d' ' -f1)"
if [ -z "$caddr" ] || [ -z "$(check "$caddr" "$CONTROL")" ]; then
	echo "FAIL the control: $CONTROL (flash code) passes the check, or isn't in the build"; fails=$((fails+1))
fi
# the 400/800 engines
alone="$(python3 - "$DIS" <<'PY'
import re, sys
body, cur = {}, None
for l in open(sys.argv[1]):
    m = re.match(r'^[0-9a-f]+ <(.+)>:$', l)
    if m:
        cur = m.group(1); body[cur] = []
    elif cur and (m := re.match(r'^\s*[0-9a-f]+:\t(.*)$', l)):
        body[cur].append(re.sub(r'\s*@.*', '', m.group(1)).strip())
LOAD = [r'ldr\tr[0-3], \[r4, #4\]', r'ldr\tr2, \[r6, r2\]', r'ldrb\tr[03], \[r2, r1\]', r'ldr\t(r[0-3]), \[\1, #8\]',
    r'ldr\tr[0-3], \[sp, #(0|4|8|12|16|20|24|28|32)\]', r'ldrh\tr0, \[r2(, #0)?\]', r'ldr\tr[0-7], \[pc, #\d+\]']
STORE = [r'str\tr[0-5], \[r4, #(16|36|40)\]', r'str\tr0, \[r0, #8\]', r'str\tr1, \[r0, #4\]', r'str\tr2, \[r1, #(0|8)\]', r'str\tr[01], \[sp, #(0|4|8)\]',
    r'strh\tr0, \[r2(, #0)?\]', r'stmia\tr0!, \{r1\}']
WORDS = {0x03801fff, 0x00e000ff, 0xe000e010, 0x400140d4}
OTHER = r'(lsls|lsrs|adds|subs|ands|eors|tst|cmp|movs|mov|add|uxtb|nop|b\.n|b|b[a-z]{2}\.n)$'
def check(f):
    bad = []
    for i in body.get(f, []):
        op = i.split('\t')[0]
        if i in ('.short	0x0000', 'nop'):
            continue	# (the literal pool's alignment)
        if op == '.word':
            if int(i.split('\t')[1], 16) not in WORDS: bad.append(i)
        elif op in ('ldr', 'ldrb', 'ldrh', 'ldrsb', 'ldrsh', 'ldmia', 'pop'):
            if not any(re.fullmatch(p, i) for p in LOAD): bad.append(i)
        elif op in ('str', 'strb', 'strh', 'stmia', 'push'):
            if not any(re.fullmatch(p, i) for p in STORE): bad.append(i)
        elif op in ('b.n', 'b') or re.fullmatch(r'b[a-z]{2}\.n', op):
            if not re.search(r'<%s(\+0x[0-9a-f]+)?>$' % re.escape(f), i): bad.append(i)
        elif not re.fullmatch(OTHER, op) or re.search(r'\bpc\b', i) or (op == 'mov' and i.split('\t')[1].startswith('sp') and f + ':sp' in seen):
            bad.append(i)
        if op == 'mov' and i.split('\t')[1].startswith('sp'): seen.add(f + ':sp')
    return bad
seen, fails = set(), 0
for f in ('bc_run_s5_ras', 'bc_run_16k_ras'):
    bad = check(f)
    if not body.get(f) or bad:
        fails += 1; print('FAIL %s: %s' % (f, '; '.join(dict.fromkeys(bad)) or 'not in the build'))
    else:
        print('ok %s: %d instructions, alone with GPIO, SysTick, its table, the byte and its log' % (f, sum(1 for i in body[f] if not i.startswith('.word'))))
if not check('bc_run_16k'):
    fails += 1; print("FAIL the engines' control: bc_run_16k passes the 400/800 engines' check")
sys.exit(fails)
PY
)" || fails=$((fails+1))
echo "$alone"
if [ "$fails" -eq 0 ]; then
	echo "ram_only: PASS ($checked bc_ functions in RAM call and read no flash; the control, $CONTROL, fails the check as it must)"
else
	echo "ram_only: FAIL ($fails)"; exit 1
fi
