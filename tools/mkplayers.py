#!/usr/bin/env python3
"""The Atari trackers' 6502 players, assembled from ASAP's sources (FW/mos/6502: UPSTREAM.md there says whose they are) to
source/Pico VSCode Project/a8_pico_cart/mos/players.h (never edit that):

  python tools/mkplayers.py [--check]        (--check: compare)

Needs MADS (the MADS environment variable, or mads on PATH). The sources are for xasm, whose output MADS matches byte for byte (11 of 11
at ASAP 466f966); one line form it doesn't take, "addr equ $ec ,$ed", is cut to its first value here.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

MOS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source', 'Pico VSCode Project', 'a8_pico_cart', 'mos')
OUT = os.path.join(MOS, 'players.h')
P = {'cmc': ('cmc.asx', '-d:CM3=0', '-d:CMR=0'), 'cm3': ('cmc.asx', '-d:CM3=1', '-d:CMR=0'), 'cmr': ('cmc.asx', '-d:CM3=0', '-d:CMR=1'), 'cms': ('cms.asx',),
     'dlt': ('dlt.as8', '-c'), 'mpt': ('mpt.asx',), 'rmt4': ('rmt.asx', '-d:STEREOMODE=0'), 'rmt8': ('rmt.asx', '-d:STEREOMODE=1'), 'tmc': ('tmc.asx',),
     'tm2': ('tm2.asx',), 'fc': ('fc.as8',)}

mads = os.environ.get('MADS') or shutil.which('mads')
if not mads:
    sys.exit('mkplayers.py: no MADS (set MADS=, or put mads on PATH)')
o = ['// made by tools/mkplayers.py from ASAP\'s 6502/ (GPL-2.0-or-later, UPSTREAM.md): first and last address, then the code. Don\'t edit\n']
with tempfile.TemporaryDirectory() as t:
    for n, (src, *opt) in P.items():
        s = open(os.path.join(MOS, '6502', src), encoding='ascii').read()
        open(os.path.join(t, src), 'w', encoding='ascii').write(re.sub(r'(?m)(\bequ \$\w\w) ,.*', r'\1', s))
        r = subprocess.run([mads, src, '-o:' + n, *opt], cwd=t, capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stdout + r.stderr)
        b = open(os.path.join(t, n), 'rb').read()
        if b[:2] != b'\xff\xff' or len(b) != 6 + (b[4] | b[5] << 8) + 1 - (b[2] | b[3] << 8):
            sys.exit('mkplayers.py: %s is not one block' % n)
        o.append('static const uint8_t pl_%s[%d] = {\n' % (n, len(b) - 2)
                 + ''.join('\t' + ','.join(map(str, b[i:i + 40])) + ',\n' for i in range(2, len(b), 40)) + '};\n')
o = ''.join(o)
if '--check' in sys.argv:
    sys.exit(open(OUT, encoding='ascii').read() != o and 'players.h is not what mkplayers.py makes')
open(OUT, 'w', encoding='ascii', newline='\n').write(o)
