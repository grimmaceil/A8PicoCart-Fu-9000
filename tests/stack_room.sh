#!/bin/bash
# Stack room: core 0's deepest call path must fit above core 1's stack, and
# core 1's in its own. Core 0's stack starts at the top of SCRATCH_Y and
# grows down through it into SCRATCH_X, where core 1's stack is (the SDK
# launches core 1 at __StackOneBottom with sizeof(core1_stack)); a deeper
# core 0 overwrites core 1's live frames: the bus loop's pointers kept on
# its stack (docs/400-800-PORT.md, "Lessons"). Each function's frame comes
# from its prologue in the build's disassembly (push, sub sp, add sp of a
# literal), the calls from its bl's (a veneer to its target); calls through
# a pointer aren't followed, recursion is counted once.
# The cartridges' engine (bc800.S, both machines): bigcart_park puts core 1's
# code and parameters at 0x20040000 (SCRATCH_X: core 1 is in reset then) and
# the shared pointer at 0x20041000, SCRATCH_Y's first word: core 0's stack,
# where bc8_run and what it calls run, must stay above that word.
# The control: flash_fs.c's flash_fs_write_FAT_sector must show its 4K
# buffer, or the frames aren't being read.
# Run ./build.sh first.
# Usage (Linux/WSL):  tests/stack_room.sh [this-build.elf]
set -eo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -d "$HOME/opt/arm-gnu/bin" ] && export PATH="$HOME/opt/arm-gnu/bin:$PATH"
ELF="${1:-$HERE/../build/a8_pico_cart.elf}"
python3 - "$ELF" <<'PY'
import re, subprocess, sys
elf = sys.argv[1]
run = lambda *a: subprocess.run(a, capture_output=True, text=True, check=True).stdout
sym = {}
for l in run('arm-none-eabi-nm', '-S', elf).splitlines():
    p = l.split()
    sym[p[-1]] = (int(p[0], 16), int(p[1], 16) if len(p) == 4 else 0)
# a function is its name, a second one of that name (the cores' own run, rd) its name and address; a call goes to an address: of the caller's
# own section (the game cores lie over each other; one into a function's middle is its own), else to the name objdump gives it
body, words, cur, sec, at, of, span = {}, {}, None, '', {}, {}, {}
for l in run('arm-none-eabi-objdump', '-d', '--no-show-raw-insn', elf).splitlines():
    if l.startswith('Disassembly of section'):
        sec = l.split()[-1]
    m = re.match(r'^([0-9a-f]+) <(.+)>:$', l)
    if m:
        cur = m.group(2) if m.group(2) not in body else m.group(2) + '#' + m.group(1) + sec
        body[cur] = []; of[cur] = sec; at.setdefault(int(m.group(1), 16), []).append((cur, m.group(2)))
    elif cur and (m := re.match(r'^\s*([0-9a-f]+):\t(.*)$', l)):
        body[cur].append(m.group(2)); span.setdefault(sec, [int(m.group(1), 16)] * 2)[1] = int(m.group(1), 16)
        if (w := re.match(r'\.word\t0x([0-9a-f]+)', m.group(2))):
            words[int(m.group(1), 16)] = int(w.group(1), 16)
frame, calls = {}, {}
def to(f, a, name):
    l = at.get(a, []); lo, hi = span[of[f]]
    return next((c for c, n in l if of[c] == of[f]), None if lo <= a <= hi else next((c for c, n in l if n == name), name))
for f, ins in body.items():
    n, lit = 0, {}
    for i in ins:
        if (m := re.match(r'push\t\{(.*)\}', i)):
            n += 4 * len(m.group(1).split(','))
        elif (m := re.match(r'sub\tsp, #(\d+)', i)):
            n += int(m.group(1))
        elif (m := re.match(r'ldr\t(r\d), \[pc, #\d+\]\t@ \(([0-9a-f]+)', i)):
            lit[m.group(1)] = words.get(int(m.group(2), 16), 0)
        elif (m := re.match(r'add\tsp, (r\d)$', i)) and lit.get(m.group(1), 0) >= 0x80000000:
            n += 0x100000000 - lit[m.group(1)]
    frame[f] = n
    calls[f] = {to(f, int(m.group(1), 16), m.group(2)) for i in ins if (m := re.match(r'bl\t([0-9a-f]+) <([^+>]+)>$', i))}
    if (m := re.match(r'__(.+)_veneer(#.*)?$', f)):
        a = next((int(w.group(1), 16) & ~1 for i in ins if (w := re.match(r'\.word\t0x([0-9a-f]+)', i))), 0)
        calls[f].add(next((c for c, n in at.get(a, []) if n == m.group(1)), m.group(1)))
memo = {}
def depth(f, path=()):
    if f in memo:
        return memo[f]
    best = (0, [])
    for g in calls.get(f, ()):
        if g not in path and g in body:
            best = max(best, depth(g, path + (f,)), key=lambda x: x[0])
    memo[f] = (frame.get(f, 0) + best[0], [f] + best[1])
    return memo[f]
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what)
    fails += not ok
check(frame.get('flash_fs_write_FAT_sector', 0) >= 4096,
    'the control: flash_fs_write_FAT_sector\'s frame %d bytes (its 4K buffer)' % frame.get('flash_fs_write_FAT_sector', 0))
top0 = sym['__StackTop'][0]
c1 = sym['__StackOneBottom'][0]
c1top = c1 + sym['core1_stack'][1]
d0, p0 = depth('main')
check(d0 <= top0 - c1top, 'core 0: %d bytes deep, %d of room above core 1\'s stack (%08x-%08x): %s'
    % (d0, top0 - c1top, c1, c1top, ' '.join('%s %d' % (f, frame[f]) for f in p0 if frame[f] >= 64)))
# core 1: SDK's wrapper, the entries, and a HardFault's frame and report on top
d1 = frame['core1_wrapper'] + max(depth(f)[0] for f in ('atr400_core1', 'video_core1', 'reader_core1'))
d1 += 32 + depth('hardfault_report')[0]
check(d1 <= c1top - c1, 'core 1: %d bytes deep (a HardFault included), its stack %d' % (d1, c1top - c1))
# the deepest stack at x's entry on a call path from f (None: no path)
rmemo = {}
def reach(f, x, path=()):
    if f == x:
        return 0
    if f in rmemo:
        return rmemo[f]
    best = None
    for g in calls.get(f, ()):
        if g not in path and g in body:
            d = reach(g, x, path + (f,))
            if d is not None:
                best = max(best or 0, frame.get(f, 0) + d)
    rmemo[f] = best
    return best
x = 'bc8_run' if 'bc8_run' in body else 'bigcart_run'
r = reach('main', x)
check(r is not None and r + depth(x)[0] <= top0 - 0x20041004,
    'the cartridges\' engine: core 0 is %s bytes deep at %s and %d in it, %d of room above the shared pointer (0x20041000)'
    % (r, x, depth(x)[0], top0 - 0x20041004))
sys.exit(fails)
PY
