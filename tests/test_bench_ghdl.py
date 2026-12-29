#!/usr/bin/env python3
"""bench.py's ghdl suite, the pure parts: which hosts, the jobs, and each host's sh scripts (nothing written
outside the cart's <root>/ghdl, the core's tree only read). python3 tests/test_bench_ghdl.py"""
import contextlib
import io
import os
import re
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench

H = dict(name='a', ssh='x', root='/r/cart', node='n', slots=20, ghdl_slots=2, ghdl_core='/d/faultcore', ghdl_env='/d/env.sh')


class T(unittest.TestCase):
    def test_hosts(self):
        with contextlib.redirect_stdout(io.StringIO()) as o:
            hs = bench.ghdl_hosts([H, dict(name='b', slots=16), dict(name='c', slots=8, ghdl_core='/x')])
        self.assertEqual([(h['name'], h['slots']) for h in hs], [('a', 2)])	# never more than ghdl_slots at once
        self.assertEqual(re.findall(r'^(\w): left out', o.getvalue(), re.M), ['b', 'c'])
        for k, v in (('root', ''), ('root', 'r/cart'), ('root', '/r/cart/'), ('root', '/r/../d/faultcore'), ('root', '/r/$(x)'), ('root', '/r/a b'),
                     ('root', '/d'), ('root', '/d/faultcore'), ('root', '/d/faultcore/cart'), ('ghdl_core', '/r/cart/ghdl/core'), ('ghdl_core', '~/faultcore'), ('ghdl_core', '/d/f"; x; "'),
                     ('ghdl_env', '/d/env.sh; x'), ('ghdl_env', 'env.sh')):	# a path sh would read as more, or the core's tree under an rm -rf: no host
            with contextlib.redirect_stdout(io.StringIO()) as o:
                self.assertEqual(bench.ghdl_hosts([dict(H, **{k: v})]), [], (k, v))
            self.assertIn('a: left out', o.getvalue())
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(len(bench.ghdl_hosts([dict(H, root='/d/faultcore2', ghdl_env=None), {k: v for k, v in H.items() if k != 'ghdl_env'}])), 2)	# (a name's start is not its folder)

    def test_jobs(self):	# the longest first, tests/ghdl/README.md's cycles
        self.assertEqual(bench.GHDL, (('ntsc', 155000), ('pal', 150000)))

    def test_prep(self):
        s = bench.ghdl_sh(H)
        self.assertEqual(s.splitlines()[:2], ['. "/d/env.sh"', 'set -e'])
        self.assertIn('(cd "/d/faultcore" && tar cf - --exclude=./sim/core_llvm_sim --exclude=./.git .) | (cd "/r/cart/ghdl/core" && tar xf -)', s)
        self.assertIn('cd "/r/cart/tests/ghdl"\nGHDL_BACKEND=llvm A8_LLVM_WORK="/r/cart/ghdl/llvm" python3 run_vplayer.py build --core "/r/cart/ghdl/core"\n', s)
        # the diag's tree: tested for, cd'd into and read; what is removed or made is under <root>/ghdl
        self.assertEqual(re.findall(r'[^\n]*/d/faultcore[^\n|]*', s), ['test -f "/d/faultcore/sim/core/run_core.py"', '(cd "/d/faultcore" && tar cf - --exclude=./sim/core_llvm_sim --exclude=./.git .) '])
        self.assertEqual(re.findall(r'^(?:rm -rf|mkdir -p) (.*)$', s, re.M), ['"/r/cart/ghdl/core"', '"/r/cart/ghdl/core" "/r/cart/ghdl/out"'])
        self.assertNotIn('env.sh', bench.ghdl_sh(dict(H, ghdl_env='')))

    def test_run(self):
        self.assertEqual(bench.ghdl_sh(H, 'pal', 150000), '. "/d/env.sh"\nrm -rf "/r/cart/ghdl/out/pal"\n'
                         'GHDL_BACKEND=llvm A8_LLVM_WORK="/r/cart/ghdl/llvm" python3 run_vplayer.py run --core "/r/cart/ghdl/core" --std pal --out "/r/cart/ghdl/out/pal" '
                         '--cycles 150000 --os ../altirra/roms/osb_ntsc.rom > "/r/cart/ghdl/out/pal.txt" 2>&1 || { tail -n 5 "/r/cart/ghdl/out/pal.txt"; exit 1; }\n'
                         'exec python3 check_video.py "/r/cart/ghdl/out/pal/core.trace"\n')
        self.assertNotIn('/d/faultcore', bench.ghdl_sh(H, 'ntsc', 155000))	# a run never names the diag's tree


if __name__ == '__main__':
    unittest.main()
