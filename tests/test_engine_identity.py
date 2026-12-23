#!/usr/bin/env python3
# engine_identity.py's four verdicts on made-up nm and objdump text (no ELF, no toolchain): eng is the pinned
# function (a bl, an ldr of its one literal, the word), a and b call it. Each case changes one thing in NEW.
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from engine_identity import load, verdict
NM = '10000100 0000000c T eng\n10000200 00000004 T a\n10000300 00000004 T b\n10000400 00000004 T c\n20000000 00000100 B ram\n'
def dis(word='20000010', insn='adds\tr0, #1', callers='ab'):
    s = '10000100 <eng>:\n10000100:\tldr\tr3, [pc, #4]\t@ (10000108 <eng+0x8>)\n10000102:\t%s\n10000104:\tbx\tlr\n' \
        '10000106:\tnop\n10000108:\t.word\t0x%s\n' % (insn, word)
    for i, c in enumerate(callers):
        s += '\n10000%d00 <%s>:\n10000%d00:\tbl\t10000100 <eng>\n' % (i + 2, c, i + 2)
    return s
ref = load(NM, dis())
for want, lines, r, new in (
        ('same', [], ref, dis()),
        ('literals', ['literal <ram+0x10> -> <ram+0x20>'], ref, dis(word='20000020')),			# the place moved
        ('literals', ['literal 0x40000010 -> 0x40000020'], load(NM, dis(word='40000010')), dis(word='40000020')),	# not an address: the numbers
        ('callers', ["callers ['a', 'b'] -> ['a', 'c']"], ref, dis(callers='ac')),
        ('literals, callers', ['literal <ram+0x10> -> <ram+0x20>', "callers ['a', 'b'] -> ['a']"], ref, dis(word='20000020', callers='a')),
        ('DIFF', None, ref, dis(insn='adds\tr0, #2')),
        ('DIFF', None, ref, dis(word='20000020', insn='adds\tr0, #2', callers='a')),			# an instruction too: no way out
        ('DIFF', None, ref, dis().replace('10000108:\t.word\t0x20000010\n', '')),				# the last word gone: every paired line equal, the length says it
        ('DIFF', None, ref, dis().replace('10000106:\tnop\n', ''))):								# a line gone, the rest the same
    got = verdict(*r, *load(NM, new), 'eng')
    assert got[0] == want and (lines is None or got[1] == lines), (want, got)
assert verdict(*ref, *load(NM, dis()), 'gone') == ('DIFF', ['missing in REF'])
assert verdict(*ref, *load(NM, dis() + '\n10000500 <eng.constprop.0>:\n10000500:\tbx\tlr\n'), 'eng') == ('DIFF', ['clones: eng.constprop.0'])
# RAM code by state: eng's set shares its slot with another's, whose oth (nm) begins inside eng; objdump names eng's
# own word after it, and gives eng the fill before its set's stubs. Named from eng's section, cut at its size: same;
# a word or an instruction changed there still says so
ovl = 'Disassembly of section .ov_a:\n\n' + dis().replace('(10000108 <eng+0x8>)', '(10000108 <oth+0x4>)').replace(
    '0x20000010\n', '0x20000010\n1000010c:\t.word\t0x00000000\n')
NMO = NM + '10000104 00000010 T oth\n'
assert verdict(*ref, *load(NMO, ovl), 'eng') == ('same', [])
assert verdict(*ref, *load(NMO, ovl.replace('.word\t0x20000010', '.word\t0x20000020')), 'eng') == ('literals', ['literal <ram+0x10> -> <ram+0x20>'])
assert verdict(*ref, *load(NMO, ovl.replace('#1', '#2')), 'eng')[0] == 'DIFF'
print('test_engine_identity.py (same, literals, callers, DIFF on made-up disassembly): PASS')
