#!/bin/bash
# RAM-only check for the cartridges' code that runs with the flash off its
# normal setup (bigcart.c's bc_* functions: the preflight and the engine run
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
# The fast divider is set by bc_ssi alone (boot2 and the SDK's flash
# writes set the normal one), so every bl to bc_ssi or its veneer must come
# from RAM code (the bc_ functions above, USB's flash test). atari_cart_main
# is flash code from v0.0.6: this proves that none of its ACTIVATE paths
# (atr400_run, the video, game_run, emulate_cartridge: bigcart_run ->
# bc8_enter, bigcart_feed_run -> bc_xex_enter, emulate_bank3) runs flash code
# at the fast divider: bc8_enter and bc_xex_enter set it in RAM and go on into
# their loops, RAM to RAM (above). (game_run, then nes_run, did to v0.0.25, whose
# ELF fails here: the flash stopped answering on the user's 800.)
# (Until the merge of bank3 and bigcart1 this checked the flash read
# measurement's fm_* functions too, USB 'M': removed then, for RAM.)
# The engine (bc800.S; both machines' from v0.2.19) runs with nothing beside
# it from the menu's start of a cart to the cart's button: the read loop on
# core 0 (bc_read8, bc_read16; a 400/800's bc_ras8, bc_ras16) and the bank side on core 1 (bc8_bank for a
# 400/800, bc8_bankx for an XL/XE: in flash, where bigcart_park copies the
# machine's one from to core 1's RAM bank: position-independent, so the
# rules below are checked on them where they are). They are held to more:
# no call or return of any kind, no stack (sp is a pointer, set once), no
# change of the interrupt state but core 1's one cpsid; every branch stays
# inside the function (by its address: from v0.0.7 a slot's sets share
# their addresses, memmap_custom.ld, and objdump may name a place in the
# read loop after another set's symbol). The read loop: every load is GPIO_IN (r4 + 4), the
# shared pointer (sp), the row's word (r6 + r2; 16K banks: r7 + r2 too),
# its word 17 (r6 + 68 or r2), the byte (r2 + r0: the uncached XIP window,
# or RAM a row names) or one of the four literals, the masks; every store
# is GPIO_OUT (r4 + 16) or a
# written byte to the RAM a row names (strb r6, [r2]). The bank side: loads
# GPIO_IN, its parameters (sp), SysTick's value, literals, the switch
# table's word (r1), a view's flags (r1 + 72), the shared pointer, a row's
# words, four bytes of flash through them, a view's words (Bounty Bob's
# nine); stores GPIO_OE_SET and _CLR, the shared pointer (r5), SysTick's
# registers, RD4's and RD5's pad control, the buffer, its own view, its own
# parameters (sp + 40 to 60, the count, Bounty Bob's banks, the view to
# take up after the fall: 76, 84, 88). No literal is
# a flash address, the SSI or any other peripheral. Their control: bc_leave,
# which calls and keeps a stack, must fail both.
# Run ./build.sh first.
# Usage (Linux/WSL):  tests/ram_only.sh [this-build.elf]
set -eo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -d "$HOME/opt/arm-gnu/bin" ] && export PATH="$HOME/opt/arm-gnu/bin:$PATH"
ELF="${1:-$HERE/../build/a8_pico_cart.elf}"
NEED="bc_ssi bc_leave bc8_preflight bc8_enter bc_xex_enter bc_read8 bc_read16 bc_ras8 bc_ras16"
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
# every bc_ and bc8_ function (the compiler may make clones: bc_ssi.constprop.0)
ALL="$(grep -oE '^[0-9a-f]+ <bc8?_[A-Za-z0-9_.]+>:' "$DIS" | grep -v '<bc8_bank_' | sed -E 's/ <(.*)>:$/ \1/')"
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
# bc_ssi's callers: RAM
ssi_ram=0
while read -r addr name; do
	case "$addr" in 20*) ssi_ram=$((ssi_ram+1)) ;; *)
		echo "FAIL ${name:-no function} (flash, 0x$addr) calls bc_ssi: flash code at the fast divider"; fails=$((fails+1)) ;;
	esac
done <<< "$(awk '/^[0-9a-f]+ <.+>:$/ { a = $1; f = substr($2, 2, length($2) - 3) } $2 == "bl" && $4 ~ /^<(__)?bc_ssi(_veneer)?>$/ { print a, f }' "$DIS" | sort -u)"
# the engine
alone="$(python3 - "$DIS" <<'PY'
import re, sys
body, span, cur = {}, {}, None
for l in open(sys.argv[1]):
    m = re.match(r'^[0-9a-f]+ <(.+)>:$', l)
    if m:
        cur = m.group(1); body[cur] = []
    elif cur and (m := re.match(r'^\s*([0-9a-f]+):\t(.*)$', l)):
        body[cur].append(re.sub(r'\s*@.*', '', m.group(2)).strip())
        span[cur] = (span.get(cur, (int(m.group(1), 16),))[0], int(m.group(1), 16))	# its first and last address
OTHER = r'(lsls|lsrs|adds|subs|ands|eors|orrs|bics|mvns|negs|muls|tst|cmp|movs|mov|add|uxtb|nop|b\.n|b|b[a-z]{2}\.n)$'
RULES = {
    'read': dict(
        load=[r'ldr\tr[0-3], \[r4, #4\]', r'ldr\tr6, \[sp, #0\]', r'ldr\tr[23], \[r[67], r2\]', r'ldr\tr2, \[r6, #68\]', r'ldrb\tr2, \[r[23], r0\]', r'ldr\tr[01], \[pc, #\d+\]'],
        store=[r'str\tr2, \[r4, #16\]', r'strb\tr6, \[r2(, #0)?\]'],
        words={0x00001fff, 0x02001fff, 0x01001fff, 0x03801fff}, once=[]),
    # a 400/800's timed read loop (v0.3.30): GPIO_IN, the shared pointer, the rows' words (r6, r7), the byte; it writes
    # GPIO_OUT, D0-D7's direction off (GPIO_OE_CLR) and a byte to the RAM a row names
    'ras': dict(
        load=[r'ldr\tr[0-367], \[r4, #4\]', r'ldr\tr6, \[sp, #0\]', r'ldr\tr7, \[r[67], r2\]', r'ldr\tr2, \[r6, #68\]', r'ldrb\tr2, \[r7, r0\]', r'ldr\tr[01], \[pc, #\d+\]'],
        store=[r'str\tr2, \[r4, #16\]', r'str\tr3, \[r4, #40\]', r'strb\tr0, \[r2, r3\]'],
        words={0x00001fff, 0x03801fff}, once=[]),
    'bank': dict(
        load=[r'ldr\tr[0-3], \[r4, #4\]', r'ldr\tr[0-7], \[sp, #(0|4|8|12|16|20|24|28|32|36|40|44|48|52|56|60|64|68|72|76|80|84|88|92|96|100)]', r'ldr\tr1, \[r1, #8\]', r'ldr\tr[0-3], \[pc, #\d+\]',
            r'ldr\tr[12], \[r5(, #0)?\]', r'ldmia\tr2!, \{r0, r1\}', r'ldr\tr2, \[r3, (r0|#0|#68)\]', r'ldr\tr3, \[r2, r1\]', r'ldr\tr3, \[r3, (r2|#0)\]', r'ldr\tr2, \[r[02], #8\]', r'ldr\tr1, \[r1, #0\]', r'ldr\tr3, \[r1, #72\]', r'ldmia\tr1!, \{r0, r2, r6\}',
            r'ldr\tr1, \[r1, r3\]'],	# (Bounty Bob's state's view: its table in the parameters, P_BB + state * 4: v0.3.13)
        store=[r'str\tr2, \[r4, #(36|40)\]', r'str\tr[1-3], \[r5(, #0)?\]', r'str\tr[0-3], \[sp, #(40|44|48|52|60|76|84|88|96|100)]', r'str\tr0, \[r1, #(0|4|8)\]', r'str\tr1, \[r1, #8\]', r'str\tr2, \[r2, #8\]', r'str\tr0, \[r0, #8\]',
            r'str\tr[01], \[r2, #0\]', r'str\tr3, \[r2, #8\]', r'stmia\tr3!, \{r0, r1\}', r'stmia\tr3!, \{r0, r2, r6\}', r'str\tr3, \[r2, r1\]', r'str\tr2, \[r3, r0\]'],
        words={0x400140d4, 0xe000e010, 0x00ffffff, 0x00e000ff, 0x00002010}, once=[r'cpsid\ti', r'add\tr0, pc, #\d+']),
    # the feed's read-ahead (xex_ahead, v0.3.14): GPIO_IN, the inter-core FIFO's status and word, its SysTick, its
    # parameters, the list's halfword and the line it puts in the cache; it writes its SysTick alone
    'ahead': dict(
        load=[r'ldr\tr[01], \[r4, #(4|80|88)\]', r'ldr\tr6, \[r4, #88\]', r'ldr\tr1, \[r5, #8\]', r'ldr\tr[0-7], \[sp, #(0|4|8|12|16)\]', r'ldr\tr[05], \[pc, #\d+\]',
            r'ldrh\tr0, \[r1, r0\]', r'ldr\tr1, \[r7(, #0)?\]'],
        store=[r'str\tr[05], \[r5, #(0|4|8)\]'],
        words={0xe000e010, 0x00ffffff}, once=[r'cpsid\ti', r'add\tr0, pc, #\d+'])}
def check(f, kind):
    R, bad, sp, once = RULES[kind], [], 0, set()
    b = body.get(f, [])
    while b and b[-1] == '.word\t0x00000000':
        b = b[:-1]	# (zeros after the last literal: the next section's alignment, never run)
    for i in b:
        op = i.split('\t')[0]
        if i in ('.short	0x0000', 'nop'):
            continue	# (the literal pool's alignment, the read loop's one nop)
        o = [p for p in R['once'] if re.fullmatch(p, i)]
        if o:
            if o[0] in once: bad.append(i)
            once.add(o[0])
        elif op == '.word':
            if int(i.split('\t')[1], 16) not in R['words']: bad.append(i)
        elif op in ('ldr', 'ldrb', 'ldrh', 'ldrsb', 'ldrsh', 'ldmia', 'pop'):
            if not any(re.fullmatch(p, i) for p in R['load']): bad.append(i)
        elif op in ('str', 'strb', 'strh', 'stmia', 'push'):
            if not any(re.fullmatch(p, i) for p in R['store']): bad.append(i)
        elif op in ('b.n', 'b') or re.fullmatch(r'b[a-z]{2}\.n', op):
            t = re.search(r'\t([0-9a-f]+) <', i)
            if not (t and span[f][0] <= int(t.group(1), 16) <= span[f][1]): bad.append(i)
        elif not re.fullmatch(OTHER, op) or re.search(r'\bpc\b', i):
            bad.append(i)
        elif re.match(r'(mov|add|subs?)\tsp\b', i):
            sp += 1
            if i != 'mov\tsp, r0' or sp > 1: bad.append(i)
    return bad
fails = 0
for f, kind, what in (('bc_read8', 'read', 'GPIO, the shared pointer, the row and the byte'), ('bc_read16', 'read', 'GPIO, the shared pointer, the row and the byte'),
        ('bc_ras8', 'ras', 'GPIO, the shared pointer, the row and the byte'), ('bc_ras16', 'ras', 'GPIO, the shared pointer, the row and the byte'),
        ('bc8_bank', 'bank', 'GPIO, its SysTick, its parameters and the shared pointer'), ('bc8_bankx', 'bank', 'GPIO, its SysTick, its parameters and the shared pointer'),
        ('xex_ahead', 'ahead', 'GPIO, the inter-core FIFO, its SysTick, its parameters, the list and its line')):
    bad = check(f, kind)
    if not body.get(f) or bad:
        fails += 1; print('FAIL %s: %s' % (f, '; '.join(dict.fromkeys(bad)) or 'not in the build'))
    else:
        print('ok %s: %d instructions, alone with %s' % (f, sum(1 for i in body[f] if not i.startswith('.')), what))
for kind in RULES:
    if not body.get('bc_leave') or not check('bc_leave', kind):
        fails += 1; print("FAIL the engine's control: bc_leave passes the %s loop's check, or isn't in the build" % kind)
sys.exit(fails)
PY
)" || fails=$((fails+1))
echo "$alone"
if [ "$fails" -eq 0 ]; then
	echo "ram_only: PASS ($checked bc_ functions in RAM call and read no flash; the control, $CONTROL, fails the check as it must; bc_ssi called by $ssi_ram RAM functions and none in flash)"
else
	echo "ram_only: FAIL ($fails)"; exit 1
fi
