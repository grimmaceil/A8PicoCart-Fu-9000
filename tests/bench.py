#!/usr/bin/env python3
"""The cart's suites on the bench's machines (tests/README.md, "The bench").

  python tests/bench.py sim --uf2 FILE [--map FILE]    the bus simulation (tests/sim/run_all.sh), run by run
  python tests/bench.py altirra                        the Altirra suite (tests/altirra/run_all.py), in parts
  python tests/bench.py all --uf2 FILE [--map FILE]    both
  --hosts FILE: the bench's machines (default .superpowers/bench-hosts.json, outside git)
  --map: default the UF2's name with .elf.map

From Git Bash: the sim's runs are listed here, by run_all.sh itself (BENCH_LIST=1). A host that doesn't
answer, or holds another run's bench.lock, is left out with a line. The others are locked, get a fresh
copy of source/, tests/, build/rom/ and the firmware (fw/), and one tests/bench_worker.mjs each; the
jobs go out the longest first (build/bench-times.json), never more on a host than its slots, the
Altirra parts only to hosts with altirra_slots. A line per job as it ends, an unexpected one with its
output; every output in build/bench/<suite>/<n>.txt. Exit status: the number of unexpected results.
"""
import argparse
import io
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tarfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TIMES, OUT = os.path.join(ROOT, 'build', 'bench-times.json'), os.path.join(ROOT, 'build', 'bench')
SSH = ['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'ServerAliveInterval=15', '-o', 'LogLevel=ERROR']
lock = threading.Lock()


def ssh(h, cmd, data=b''):	# one command on host h: rc, stdout, stderr
    r = subprocess.run(SSH + [h['ssh'], cmd], input=data, capture_output=True)
    return r.returncode, r.stdout.decode(errors='replace').strip(), r.stderr.decode(errors='replace').strip()


def node(h, js):	# JS run by host h's node, sent on stdin (no quoting through its shell, sh or cmd)
    return ssh(h, '"%s" -' % h['node'], js.encode())


def each(f, hosts):
    return list(ThreadPoolExecutor(len(hosts) or 1).map(f, hosts))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('suite', choices=('sim', 'altirra', 'all'))
    ap.add_argument('--uf2')
    ap.add_argument('--map')
    ap.add_argument('--hosts', default=os.path.join(ROOT, '.superpowers', 'bench-hosts.json'))
    a = ap.parse_args()
    sys.stdout.reconfigure(line_buffering=True, errors='replace')	# (a job's output may hold what the code page hasn't)
    suites = ('sim', 'altirra') if a.suite == 'all' else (a.suite,)
    fw = []
    if 'sim' in suites:
        if not a.uf2:
            ap.error('the bus simulation needs --uf2')
        fw = [(a.uf2, 'fw.uf2'), (a.map or a.uf2[:-4] + '.elf.map', 'fw.elf.map')]
        if not os.path.exists(fw[1][0]):
            sys.exit('bench: no map %s: give --map' % fw[1][0])
    bench = json.load(open(a.hosts))
    if 'busy' in bench and ssh(bench['busy'], bench['busy']['cmd'])[0] == 0:
        sys.exit('bench: busy (the hosts file\'s busy check): nothing run')
    hosts = [h for h in bench['hosts'] if 'sim' in suites or h.get('altirra_slots')]
    t0 = time.time()

    # the sim's runs, listed here before the copy (the reader's bad page is made then)
    jobs = []
    if 'sim' in suites:
        lines = subprocess.run(['bash', 'tests/sim/run_all.sh', '../../fw/fw.uf2'], cwd=ROOT, capture_output=True, check=True,
                               env=dict(os.environ, BENCH_LIST='1')).stdout.decode().splitlines()
        jobs = [dict(suite='sim', n=i + 1, key=l.replace('\x1f', ' '), argv=['node', '--max-old-space-size=4096'] + l.split('\x1f'))
                for i, l in enumerate(lines)]

    # lock each host (bench.lock in its root, made only if not there) and take its old copy away
    stamp, mine, procs = time.strftime('%Y-%m-%d %H:%M:%S'), [], []
    def take(h):
        r = json.dumps(h['root'])
        rc, out, err = node(h, 'const fs = require("fs"), f = %s + "/bench.lock";\n'
                               'try { fs.writeFileSync(f, %s, {flag: "wx"}) } catch (e) { console.log(fs.readFileSync(f, "utf8")); process.exit(3) }\n'
                               'for (const d of ["source", "tests", "build", "fw"]) fs.rmSync(%s + "/" + d, {recursive: true, force: true})'
                               % (r, json.dumps(stamp), r))
        if rc:
            print('%s: left out, %s' % (h['name'], 'locked by a run started %s (%s/bench.lock)' % (out, h['root']) if rc == 3
                                        else 'no answer: ' + (err or out).splitlines()[-1] if err or out else 'rc %d' % rc))
        else:
            mine.append(h)
        return not rc
    try:
        hosts = [h for h, ok in zip(hosts, each(take, hosts)) if ok]
        if not hosts:
            sys.exit('bench: no host left, nothing run')
        # the copy: one tar.gz (27 MB, 3 gzipped: the flash images), unpacked by each host's tar (Windows: tar.exe)
        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode='w:gz') as t:
            for d in ('source', 'tests', 'build/rom'):
                t.add(os.path.join(ROOT, d), d, filter=lambda ti: None if os.path.basename(ti.name) in ('node_modules', '__pycache__')
                      or ti.name == 'tests/altirra/roms' else ti)
            for src, name in fw:
                t.add(src, 'fw/' + name)
        def sync(h):
            rc, out, err = ssh(h, 'tar -xzf - -C "%s"' % h['root'], buf.getvalue())
            if rc:
                print('%s: left out, the copy failed: %s' % (h['name'], err or out))
            return not rc
        hosts = [h for h, ok in zip(hosts, each(sync, hosts)) if ok]

        parts = sum(h.get('altirra_slots', 0) for h in hosts)
        if 'altirra' in suites:
            jobs = [dict(suite='altirra', n=k, key='altirra %d/%d' % (k, parts), part='%d/%d' % (k, parts)) for k in range(parts)] + jobs
        times = json.load(open(TIMES)) if os.path.exists(TIMES) else {}
        for i, j in enumerate(jobs):
            j['id'] = i
        todo = sorted(jobs, key=lambda j: -times.get(j['key'], math.inf))	# unknown ones first, then the longest
        for s in suites:
            shutil.rmtree(os.path.join(OUT, s), ignore_errors=True)
            os.makedirs(os.path.join(OUT, s))
        print('%d jobs on %s' % (len(jobs), ', '.join('%s (%d)' % (h['name'], h['slots']) for h in hosts)))
        res = {}	# id: (host, rc, out, ms, unexpected)

        def done(j, h, rc, out, ms):
            out = out.replace('\r\n', '\n')
            if j['suite'] == 'sim':
                bad, what = int(rc != 0), ' '.join(x for x in j['argv'][2:] if not x.startswith('../../fw/'))
            else:
                m = re.search(r'^(\d+) failure\(s\)$', out, re.M)
                bad, what = int(m[1]) if m and rc in (0, 1) else 1, 'part %s: %s' % (j['part'], m[0] if m else 'no result')
            with lock:
                res[j['id']] = (h['name'], rc, out, ms, bad)
                open(os.path.join(OUT, j['suite'], '%d.txt' % j['n']), 'w', encoding='utf-8').write(
                    ' '.join(j['argv'] if j['suite'] == 'sim' else ['run_all.py --part', j['part']]) + '\n' + out)
                print('[%3d/%d] %6.1fs %-10s %s %3d %s  %s' % (len(res), len(jobs), ms / 1000, h['name'], j['suite'], j['n'],
                                                            'UNEXPECTED' if bad else 'ok', what))
                if bad:
                    print(out.rstrip() + '\n')

        def work(h):	# one host's worker: up to its slots of jobs out (Altirra parts: altirra_slots)
            p = subprocess.Popen(SSH + [h['ssh'], '"%s" "%s/tests/bench_worker.mjs"' % (h['node'], h['root'])],
                                 stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            procs.append(p)
            out = {}
            def feed():
                with lock:
                    while len(out) < h['slots']:
                        alt = sum(o['suite'] == 'altirra' for o in out.values()) < h.get('altirra_slots', 0)
                        j = next((j for j in todo if j['suite'] == 'sim' or alt), None)
                        if j is None:
                            break
                        todo.remove(j)
                        out[j['id']] = j
                        w = dict(id=j['id'], cwd='tests/sim', argv=j['argv']) if j['suite'] == 'sim' else dict(
                            id=j['id'], cwd='tests/altirra', env=dict(ALTIRRA=h['altirra'], MADS=h['mads']),
                            argv=[h['python'], 'run_all.py', '--rom', '../../build/rom/A8PicoCart.rom', '--osdir', h['osdir'], '--part', j['part']])
                        try:
                            p.stdin.write(json.dumps(w).encode() + b'\n')
                        except OSError:	# the worker is gone: the job stays out, and is reported below
                            pass
                    try:
                        p.stdin.close() if not out else p.stdin.flush()
                    except OSError:
                        pass
            feed()
            for line in p.stdout:
                r = json.loads(line)
                done(out.pop(r['id']), h, r['rc'], r['out'], r['ms'])
                feed()
            err = p.stderr.read().decode(errors='replace')
            for j in list(out.values()):
                done(j, h, None, '[bench: no result, the worker on %s ended (rc %s)]\n%s' % (h['name'], p.wait(), err), 0)

        ts = [threading.Thread(target=work, args=(h,), daemon=True) for h in hosts]
        for t in ts:
            t.start()
        for t in ts:
            while t.is_alive():
                t.join(0.5)
        for j in todo:	# (no host could take them)
            done(j, dict(name='-'), None, '[bench: not run, no host for it]\n', 0)

        times.update({j['key']: res[j['id']][3] for j in jobs if res[j['id']][1] is not None})
        json.dump(times, open(TIMES, 'w'), indent=0, sort_keys=True)
        bad = {s: sum(res[j['id']][4] for j in jobs if j['suite'] == s) for s in suites}
        if 'sim' in suites:
            print('sim: %d unexpected result(s) in %d runs' % (bad['sim'], sum(j['suite'] == 'sim' for j in jobs)))
        if 'altirra' in suites:
            print('altirra: %d failure(s) in %d parts' % (bad['altirra'], parts))
        el = time.time() - t0
        print('%dm%02ds; jobs: %s' % (el // 60, el % 60, ', '.join('%s %d' % (h['name'], sum(r[0] == h['name'] for r in res.values())) for h in hosts)))
        return sum(bad.values())
    finally:
        for p in procs:
            p.kill()
        each(lambda h: node(h, 'require("fs").rmSync(%s + "/bench.lock", {force: true})' % json.dumps(h['root'])), mine)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit('bench: interrupted (the hosts\' locks removed)')
