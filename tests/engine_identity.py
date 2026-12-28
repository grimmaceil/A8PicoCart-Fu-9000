#!/usr/bin/env python3
# engine_identity.py REF.elf NEW.elf [name...] : each function's instructions the same in both builds (no name: the
# gate's list, LOOPS and REST below).
# Addresses go: the address column, branch/call targets (kept as <symbol+offset>), and a literal that is an
# address in flash or RAM (kept as <its symbol+offset>, from nm). Opcodes, registers, immediates, pc-relative
# offsets, every other literal (peripherals, masks, struct offsets) and the size compare as they are.
# Also: no clone of a name (.constprop/.isra/.part/.cold), and the same callers (a bl from the same functions).
# Four verdicts a name, the exit code the number of DIFFs (a missing name is one):
#   same      every line the same, the same callers
#   literals  only literal-pool words differ (each printed old -> new): a place moved, the code that reads it not.
#             Every other line is the same text in the same order, so are the sizes (Thumb-1: one length a
#             mnemonic, bl alone 4 bytes) and each ldr's pc-relative offset to its word
#   callers   the body same (or literals: "literals, callers"), a bl to it from other functions (both sets printed)
#   DIFF      an instruction differs, a clone exists, or the name is missing; literals and callers that also
#             differ are in its diff, never a way out of it
# literals and callers pass here: the task that moved something lists the names it accepts for each.
# RAM code by state (memmap_custom.ld, v0.0.7): a slot's sets share its addresses, and objdump names a place
# after the nearest symbol below it, maybe another set's. So a place inside a function of the section being read
# is named from that section's functions (each from its header to its nm size), and a body ends at its size (the
# alignment before a set's linker stubs is not its code); any other place as before.
import bisect, difflib, re, subprocess, sys
# The gate's names (docs/DEVELOPMENT.md, "The gates"). LOOPS: the bus loops, each with its wait for PHI2 (the menu's, the
# video's, the reset sled's, the 5200's, the XEX feed's, bank 3's, the disks', the reader's, the menu's measurements):
# tests/critical_path.py counts these. REST: core 1's starts, the inputs' interrupt, the measurement's own code, the
# cartridge engine's entries and its read-ahead. A function the compiler clones is named by its clone; a name that is
# missing is a DIFF: a loop that came or went changes this list in the same commit.
LOOPS = ('emulate_boot_rom emulate_boot_rom_ras emulate_video emulate_video_ras emulate_reset_sled_ras emulate_a52 emulate_a52_ras '
         'feed_XEX_loader feed_XEX_loader_ras emulate_bank3 emulate_atr400 emulate_atr400_ras emulate_atr400_b3 emulate_reader '
         'emulate_reader_ras bus_scan_loop scan_xl_cycles.constprop.1 bank3_selftest_loop ram_probe_loop').split()
REST = ('video_core1 a52_core1 atr400_core1 reader_core1 vid_in_irq measure_bus_timing bus_scan_loop_xl scan_xl_cycles.constprop.0 '
        'bc_ssi bc_leave bc_xex_enter xex_ahead bc8_bank bc8_bankx bc_read bc8_enter.constprop.0 bc8_preflight.constprop.0').split()
def load(nm, dis):	# the text of nm -S and of objdump -d --no-show-raw-insn
    syms = sorted((int(p[0], 16), int(p[1], 16), p[3]) for l in nm.splitlines()
                  if len(p := l.split()) == 4 and not p[3].startswith('$'))
    starts, size = [s[0] for s in syms], {(s[0], s[2]): s[1] for s in syms}
    def name(v):
        i = bisect.bisect_right(starts, v) - 1
        if i >= 0 and syms[i][0] <= v < syms[i][0] + max(syms[i][1], 1):
            return '<%s+0x%x>' % (syms[i][2], v - syms[i][0])
        return '<?%08x>' % v	# an address with no symbol: shown, so it fails unless both have it
    own, sec = {None: ([], [])}, None	# a section's functions: [starts], [(start, end, name)]
    for l in dis.splitlines():
        if m := re.match(r'^Disassembly of section (\S+):$', l): sec = m[1]; own[sec] = ([], [])
        elif m := re.match(r'^([0-9a-f]+) <(.+)>:$', l):
            a = int(m[1], 16); own[sec][0].append(a); own[sec][1].append((a, a + size.get((a, m[2]), 0), m[2]))
    def mine(v, sec, zero):		# (zero: objdump's form, <f> for f+0; else always <f+0x0>, as name's)
        if (k := bisect.bisect_right(own[sec][0], v) - 1) >= 0 and v < (f := own[sec][1][k])[1]:
            return '<%s>' % f[2] if zero and v == f[0] else '<%s+0x%x>' % (f[2], v - f[0])
    body, calls, cur, end, sec = {}, {}, None, 0, None
    for l in dis.splitlines():
        if m := re.match(r'^Disassembly of section (\S+):$', l): sec = m[1]
        elif m := re.match(r'^([0-9a-f]+) <(.+)>:$', l):
            cur = m[2]; body[cur] = []; a = int(m[1], 16); end = a + size[a, cur] if size.get((a, cur)) else 0
        elif cur and (m := re.match(r'^\s*([0-9a-f]+):\t(.*)$', l)) and not (end and int(m[1], 16) >= end):
            i = re.sub(r'\b([0-9a-f]{5,8}) (<[^>]*>)', lambda t: mine(int(t[1], 16), sec, True) or t[2], m[2])	# targets: the symbol and offset alone
            i = re.sub(r'\t@ \(<', '\t@ (<', i)
            if w := re.match(r'\.word\t0x([0-9a-f]{8})$', i):
                v = int(w[1], 16)
                if 0x10000000 <= v < 0x14000000 or 0x20000000 <= v < 0x20042000:
                    i = '.word\t' + (mine(v, sec, False) or name(v))
            body[cur].append(i)
            if c := re.match(r'bl\t<([^+>]+)>', i):
                calls.setdefault(c[1], set()).add(cur)
    return body, calls
def verdict(rb, rc, nb, nc, f):	# (the verdict, its lines)
    bad, note, v = [], [], []
    if f not in rb or f not in nb: bad.append('missing in %s' % ('REF' if f not in rb else 'NEW'))
    elif rb[f] != nb[f]:
        w = [(a, b) for a, b in zip(rb[f], nb[f]) if a != b]
        if len(rb[f]) == len(nb[f]) and all(a[:6] == b[:6] == '.word\t' for a, b in w):
            v.append('literals'); note += ['literal %s -> %s' % (a[6:], b[6:]) for a, b in w]
        else: bad += list(difflib.unified_diff(rb[f], nb[f], 'REF', 'NEW', lineterm='', n=1))	# whole: a DIFF accepted by name shows every changed line
    clones = sorted(k for k in nb if k.startswith(f + '.'))
    if clones: bad.append('clones: ' + ' '.join(clones))
    if rc.get(f, set()) != nc.get(f, set()):
        v.append('callers'); note.append('callers %s -> %s' % (sorted(rc.get(f, ())), sorted(nc.get(f, ()))))
    return ('DIFF' if bad else ', '.join(v) or 'same'), bad + note
if __name__ == '__main__':
    run = lambda *a: subprocess.run(a, capture_output=True, text=True, check=True).stdout
    (rb, rc), (nb, nc) = (load(run('arm-none-eabi-nm', '-S', e), run('arm-none-eabi-objdump', '-d', '--no-show-raw-insn', e))
                          for e in sys.argv[1:3])
    fails = 0
    for f in sys.argv[3:] or LOOPS + REST:
        v, lines = verdict(rb, rc, nb, nc, f)
        print('%s %-28s %d lines' % (v, f, len(nb.get(f, ()))))
        for b in lines: print('     ' + b)
        fails += v == 'DIFF'
    sys.exit(fails)
