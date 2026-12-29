#!/usr/bin/env python3
"""The cart's suites on the bench's machines (tests/README.md, "The bench").

  python tests/bench.py sim --uf2 FILE [--map FILE]    the bus simulation (tests/sim/run_all.sh), run by run
  python tests/bench.py altirra                        the Altirra suite (tests/altirra/run_all.py), in parts
  python tests/bench.py all --uf2 FILE [--map FILE]    both
  python tests/bench.py ghdl [--dry]                   the video player on the MiSTer fault core in GHDL (tests/ghdl),
                                                       NTSC and PAL; --dry: the plan alone, no ssh, no log
  python tests/bench.py cores --core PROG --roms DIR   the speed gate (tests/cores/arm.mjs) of a Game Boy, 2600 or Master System core on every
                     [--frames N] [--only TEXT]        ROM in DIR (or those with TEXT in the name), a job each. PROG: run.sh's BIN
  python tests/bench.py video --uf2 FILE --runs FILE   tests/sim/video_sim.mjs (a NES, Game Boy, 2600 or Master System game, a video, on the real UF2), a job a
                                                       line: its arguments after the map, tab between (IMAGE GAME host=... machine=...)
  --hosts FILE: the bench's machines (default .superpowers/bench-hosts.json, outside git)
  --map: default the UF2's name with .elf.map

From Git Bash: the sim's runs are listed here, by run_all.sh itself (BENCH_LIST=1). It waits while the
shared run log (~/.atari-bench/runs.log, this repository's and the diagnostics repository's benches) has
a run open, then logs its START. A host that doesn't answer is left out with a line; the others get a
fresh copy of source/, tests/, build/rom/ and the firmware (fw/), and one tests/bench_worker.mjs each;
the jobs go out the longest first (build/bench-times.json), never more on a host than its slots, the
Altirra parts only to hosts with altirra_slots. A line per job as it ends, an unexpected one with its
output; every output in build/bench/<suite>/<n>.txt; END in the log. Exit status: the number of
unexpected results.

ghdl: the hosts with ghdl_core (the fault core's tree there, absolute, only ever read) and ghdl_slots (its
physical cores: a GHDL run each; ghdl_env, if given, is sourced first: A8_GHDL_LLVM, QUARTUS_SIMLIB). All of
it in the cart's own <root>/ghdl: core (a fresh copy of the tree), llvm (the build, kept), out/<std> (the
run: core.trace stays there; only check_video.py's text comes back).

cores: PROG.bin and PROG.sym (made here: BIN=PROG tests/cores/run.sh gb|vcs arm ROM 2) and the ROMs go to each host's fw/, which
the next run takes away. For .sms files PROG is the program tests/sms/run_sms.sh builds, m0.bin and m0.sym (it doesn't keep them yet).
A ROM the core refuses is counted and named, not unexpected: read that list.

video: every argument that is a file or folder here goes to the hosts' fw/v/<run>/ (a WSL path as //wsl.localhost/Ubuntu/...); of
host=fNNN-a.pgm its -b.pgm too and the snd.raw beside it (a NES game's sound), of a clip its .expect; and the two OS ROMs (reset=, button=: the OS's own cold start). A run is one thread for minutes: the host with the fastest thread stands first in the hosts file.
"""
import argparse
import datetime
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
from pathlib import Path

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TIMES, OUT = os.path.join(ROOT, 'build', 'bench-times.json'), os.path.join(ROOT, 'build', 'bench')
SSH = ['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'ServerAliveInterval=15', '-o', 'LogLevel=ERROR']
LOG = Path(os.environ.get('ATARI_BENCH_RUNLOG') or Path.home() / '.atari-bench' / 'runs.log')	# both benches' runs, a line an event
# <time> START <id> <repo> <suite> eta <time>; <time> END <id> <repo> <suite> rc <rc or word> <seconds>s
lock = threading.Lock()
GHDL = (('ntsc', 155000), ('pal', 150000))	# the ghdl suite's jobs, the longest first: to the first sync (NTSC: two frames, PAL one), then 3 fields


def ghdl_sh(h, std=None, cycles=0):	# host h's sh script: the scratch copy and the build (no std), or a run and its check
    g = h['root'] + '/ghdl'	# (the cart's own: nothing is written outside it; ghdl_core is cd'd into and tar'd, no more)
    env = '. "%s"\n' % h['ghdl_env'] if h.get('ghdl_env') else ''
    py = 'A8_LLVM_WORK="%s/llvm" python3 run_vplayer.py' % g	# (after env: the build's folder is ours whatever env says)
    if std is None:
        return env + 'set -e\ntest -f "%s/sim/core/run_core.py"\nrm -rf "%s/core"\nmkdir -p "%s/core" "%s/out"\n' % (h['ghdl_core'], g, g, g) + (
            '(cd "%s" && tar cf - --exclude=./sim/core_llvm_sim --exclude=./.git .) | (cd "%s/core" && tar xf -)\n' % (h['ghdl_core'], g)
            + 'cd "%s/tests/ghdl"\n%s build --core "%s/core"\n' % (h['root'], py, g))
    o = '%s/out/%s' % (g, std)	# (cwd tests/ghdl, the worker's; GHDL's lines to <o>.txt, its last 5 back if it fails)
    return env + 'rm -rf "%s"\n%s run --core "%s/core" --std %s --out "%s" --cycles %d --os ../altirra/roms/osb_ntsc.rom > "%s.txt" 2>&1 || { tail -n 5 "%s.txt"; exit 1; }\n' % (
        o, py, g, std, o, cycles, o, o) + 'exec python3 check_video.py "%s/core.trace"\n' % o


def ghdl_hosts(hosts):	# the hosts the ghdl suite runs on, slots = ghdl_slots (the suite runs alone); the others: a line
    def why(h):	# (the paths go into sh inside "" and under rm -rf: plain, absolute, no .., and the core's tree apart from root)
        if not (h.get('ghdl_core') and h.get('ghdl_slots')):
            return 'no ghdl_core and ghdl_slots'
        p = [h['root'], h['ghdl_core'], h.get('ghdl_env') or h['root']]
        if not all(re.fullmatch(r'(/(?!\.\.?(/|$))[\w.+-]+)+', x) for x in p):
            return 'root, ghdl_core and ghdl_env must be absolute paths of letters, digits and ._+- (no .., no / at the end)'
        if (p[0] + '/').startswith(p[1] + '/') or (p[1] + '/').startswith(p[0] + '/'):
            return 'root and ghdl_core are one inside the other'
    for h in hosts:
        if why(h):
            print('%s: left out, %s' % (h['name'], why(h)))
    return [dict(h, slots=h['ghdl_slots']) for h in hosts if not why(h)]


def ssh(h, cmd, data=b''):	# one command on host h: rc, stdout, stderr
    r = subprocess.run(SSH + [h['ssh'], cmd], input=data, capture_output=True)
    return r.returncode, r.stdout.decode(errors='replace').strip(), r.stderr.decode(errors='replace').strip()


def node(h, js):	# JS run by host h's node, sent on stdin (no quoting through its shell, sh or cmd)
    return ssh(h, '"%s" -' % h['node'], js.encode())


def each(f, hosts):
    return list(ThreadPoolExecutor(len(hosts) or 1).map(f, hosts))


def menu_rom_ok(path):
    """The menu ROM is the one in the firmware (rom.h): git keeps rom.h only, and a merge leaves build/rom old
    (v0.3.35's first Altirra run tested the menu of the day before)."""
    h = open(os.path.join(ROOT, 'source', 'Pico VSCode Project', 'a8_pico_cart', 'rom.h')).read()
    return os.path.exists(path) and ','.join('0x%02x' % b for b in open(path, 'rb').read()) in ''.join(h.split())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('suite', choices=('sim', 'altirra', 'all', 'ghdl', 'cores', 'video'))
    ap.add_argument('--uf2')
    ap.add_argument('--map')
    ap.add_argument('--dry', action='store_true')
    ap.add_argument('--core')
    ap.add_argument('--roms')
    ap.add_argument('--runs')
    ap.add_argument('--frames', default='600')
    ap.add_argument('--only', default='')
    ap.add_argument('--hosts', default=os.path.join(ROOT, '.superpowers', 'bench-hosts.json'))
    a = ap.parse_args()
    if a.dry and a.suite != 'ghdl':
        ap.error("--dry is the ghdl suite's")
    sys.stdout.reconfigure(line_buffering=True, errors='replace')	# (a job's output may hold what the code page hasn't)
    suites = ('sim', 'altirra') if a.suite == 'all' else (a.suite,)
    fw = []
    if 'sim' in suites or a.suite == 'video':
        if not a.uf2:
            ap.error('the simulation needs --uf2')
        fw = [(a.uf2, 'fw/fw.uf2'), (a.map or a.uf2[:-4] + '.elf.map', 'fw/fw.elf.map')]
        if not os.path.exists(fw[1][0]):
            sys.exit('bench: no map %s: give --map' % fw[1][0])
    if a.suite == 'video':	# (its files by the run's and the argument's number: a game keeps its extension, one with a save, saved=, and host='s pair their names)
        if not a.runs:
            ap.error('video needs --runs')
        names = [l.split('\t') for l in open(a.runs, encoding='utf-8').read().splitlines() if l]
        runs = [list(r) for r in names]
        fw += [(os.path.join(ROOT, x), x) for x in ('tests/altirra/roms/osb_ntsc.rom', 'tests/altirra/roms/xl_rev2.rom')]
        for i, r in enumerate(runs):
            for k, x in enumerate(r):
                pre, f = ('host=', x[5:]) if x.startswith('host=') else ('', x)
                if os.path.exists(f):
                    to = 'fw/v/%d/%s' % (i, os.path.basename(f) if pre or any(y.startswith('saved=') for y in r) else '%d%s' % (k, os.path.splitext(f)[1]))
                    fw += [(f, to)] + [(f[:-6] + '-b.pgm', to[:-6] + '-b.pgm')] * f.endswith('-a.pgm') + [(f[:-3] + 'expect', to[:-3] + 'expect')] * f.endswith('.A8V')
                    snd = os.path.join(os.path.dirname(f), 'snd.raw')	# (nes_host's samples: video_sim.mjs holds a .NES's line levels to them)
                    fw += [(snd, os.path.dirname(to) + '/snd.raw')] * (f.endswith('-a.pgm') and os.path.exists(snd))
                    r[k] = pre + '../../' + to
    if a.suite == 'cores':	# (the ROMs by number: no name has to pass a shell or a file system)
        if not (a.core and a.roms):
            ap.error('cores needs --core and --roms')
        roms = [f for f in sorted(os.listdir(a.roms)) if a.only in f and f.lower().endswith(('.gb', '.gbc', '.a26', '.bin', '.sms'))]
        if not roms:
            sys.exit('bench: no ROM in %s' % a.roms)
        fw = [(a.core + x, 'fw/core' + x) for x in ('.bin', '.sym')] + [(os.path.join(a.roms, f), 'fw/roms/%d' % i) for i, f in enumerate(roms)]
    if 'altirra' in suites and not menu_rom_ok(os.path.join(ROOT, 'build', 'rom', 'A8PicoCart.rom')):
        sys.exit("bench: build/rom/A8PicoCart.rom (the menu ROM Altirra runs) is missing or not rom.h's: make it with tools/mkrom.py")
    rom = os.path.join(ROOT, 'tests', 'altirra', 'roms', 'osb_ntsc.rom')
    if a.suite == 'ghdl' and not os.path.exists(rom):
        sys.exit('bench: no tests/altirra/roms/osb_ntsc.rom (the 400/800 OS rev B the core starts)')
    hosts = json.load(open(a.hosts))['hosts']
    hosts = ghdl_hosts(hosts) if a.suite == 'ghdl' else [h for h in hosts if a.suite in ('sim', 'all', 'cores', 'video') or h.get('altirra_slots')]

    # the sim's runs, listed here before the copy (the reader's bad page is made then)
    jobs = []
    if 'sim' in suites:
        r = subprocess.run(['bash', 'tests/sim/run_all.sh', '../../fw/fw.uf2'], cwd=ROOT, capture_output=True, env=dict(os.environ, BENCH_LIST='1'))
        if r.returncode:	# (run_all.sh says what's missing: never a shorter list)
            sys.exit('bench: ' + (r.stderr.decode(errors='replace').strip() or 'run_all.sh failed, rc %d' % r.returncode))
        lines = r.stdout.decode().splitlines()
        jobs = [dict(suite='sim', n=i + 1, key=l.replace('\x1f', ' '), argv=['node', '--max-old-space-size=4096'] + l.split('\x1f'))
                for i, l in enumerate(lines)]
    if a.suite == 'ghdl':
        jobs = [dict(suite='ghdl', n=i + 1, key='ghdl %s %d' % g, std=g[0], cycles=g[1]) for i, g in enumerate(GHDL)]
    if a.suite == 'cores':
        jobs = [dict(suite='cores', n=i + 1, key='cores ' + f, rom=f, argv=['node', 'arm.mjs', '../../fw/core', '../../fw/roms/%d' % i, a.frames, '4',
                '' if f.lower().endswith('.sms') else '1:r=1']) for i, f in enumerate(roms)]	# (random play: sms/host.c's own is no script)
    if a.suite == 'video':
        jobs = [dict(suite='video', n=i + 1, key='video ' + ' '.join(os.path.basename(x) for x in names[i]), argv=['node', 'video_sim.mjs', '../../fw/fw.uf2', '../../fw/fw.elf.map'] + r)
                for i, r in enumerate(runs)]
    if a.dry:	# the plan: no ssh, the log not read or written
        for h in hosts:
            print('%s (%d): the copy to %s, then\n%s' % (h['name'], h['slots'], h['root'], ghdl_sh(h)))
            for j in jobs:
                print('job %d, %s, in tests/ghdl:\n%s' % (j['n'], j['key'], ghdl_sh(h, j['std'], j['cycles'])))
        return 0

    # the shared run log: wait while a run is open (a START without its END, not stale: stale once now is past
    # eta + (eta - start)), checking every 30 s; then START, with the eta of this suite's last run here that ran through
    # (none: as measured, the sim 6 min, Altirra 6 wide ~40 min with its start-up stall)
    now, iso, shown = datetime.datetime.now, datetime.datetime.fromisoformat, None
    while True:
        ev = [l.split() for l in open(LOG)] if LOG.exists() else []
        ev = [w for w in ev if w[1:2] == ['START'] and len(w) == 7 or w[1:2] == ['END'] and len(w) == 8]	# (others skipped)
        runs = {e[2]: e for e in ev if e[1] == 'START'}
        for e in ev:
            if e[1] == 'END':
                runs.pop(e[2], None)
        runs = [e for e in runs.values() if now() <= iso(e[6]) + (iso(e[6]) - iso(e[0]))]
        if not runs:
            break
        if [e[2] for e in runs] != shown:
            shown = [e[2] for e in runs]
            print('bench: waiting for ' + '; '.join('%s %s (started %s, ETA %s)' % (e[3], e[4], e[0][11:16], e[6][11:16]) for e in runs))
        time.sleep(30)
    last = [int(e[7].rstrip('s')) for e in ev if e[1] == 'END' and e[3:5] == ['cart', a.suite] and e[6].lstrip('-').isdigit()]	# (run through)
    t0, rid = time.time(), '%d-%d' % (time.time(), os.getpid())
    def event(s):
        LOG.parent.mkdir(parents=True, exist_ok=True)
        with open(LOG, 'a') as f:
            f.write('%s %s\n' % (now().isoformat(timespec='seconds'), s))
    event('START %s cart %s eta %s' % (rid, a.suite, (now() + datetime.timedelta(
        seconds=last[-1] if last else dict(sim=360, altirra=2400, all=2400, ghdl=1200, cores=1200, video=600)[a.suite])).isoformat(timespec='seconds')))
    rc, procs = 'failed', []
    def take(h):	# an answer, and the host's old copy taken away
        rc, out, err = node(h, 'for (const d of ["source", "tests", "build", "fw"]) require("fs").rmSync(%s + "/" + d, {recursive: true, force: true})'
                            % json.dumps(h['root']))
        if rc:
            print('%s: left out, no answer: %s' % (h['name'], (err or out or 'rc %d' % rc).splitlines()[-1]))
        return not rc
    try:
        hosts = [h for h, ok in zip(hosts, each(take, hosts)) if ok]
        # the copy: one tar.gz (27 MB, 3 gzipped: the flash images), unpacked by each host's tar (Windows: tar.exe)
        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode='w:gz') as t:
            for d in ('source', 'tests') + (('build/rom',) if 'altirra' in suites else ()) + (('build/baseline',) if 'sim' in suites and os.path.isdir(os.path.join(ROOT, 'build/baseline')) else ()):	# (the menu ROM: Altirra's alone; the upstream control's firmware and rom.h: the sim's)
                t.add(os.path.join(ROOT, d), d, filter=lambda ti: None if os.path.basename(ti.name) in ('node_modules', '__pycache__')
                      or ti.name == 'tests/altirra/roms' else ti)
            for src, name in fw + ([(rom, 'tests/altirra/roms/osb_ntsc.rom')] if a.suite == 'ghdl' else []):
                t.add(src, name)
        def sync(h):
            rc, out, err = ssh(h, 'tar -xzf - -C "%s"' % h['root'], buf.getvalue())
            if rc:
                print('%s: left out, the copy failed: %s' % (h['name'], err or out))
            return not rc
        hosts = [h for h, ok in zip(hosts, each(sync, hosts)) if ok]
        if a.suite == 'ghdl':	# each host's scratch copy of the core and tb_vplayer's build (the first: minutes; then up to date)
            def prep(h):
                rc, out, err = ssh(h, 'sh -s', ghdl_sh(h).encode())
                if rc:
                    print('%s: left out, the build failed:\n%s' % (h['name'], '\n'.join((out + '\n' + err).strip().splitlines()[-12:])))
                return not rc
            hosts = [h for h, ok in zip(hosts, each(prep, hosts)) if ok]
        if not hosts:
            print('bench: no host left, nothing run')
            return 1	# (rc stays failed)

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
            elif j['suite'] == 'cores':	# (rc: arm.mjs's: 0 passed, 1 failed, 3 refused)
                bad, what = int(rc not in (0, 3)), j['rom'][:60] + ' ' + ' '.join(x.split(': ', 1)[-1].strip() for x in out.splitlines()[1:3] or out.splitlines())[:200]
            elif j['suite'] == 'video':
                bad, what = int(rc != 0), j['key'][6:]
            elif j['suite'] == 'ghdl':	# (rc: check_video.py's, or 1 with GHDL's last lines)
                bad, what = int(rc != 0), '%s: %s' % (j['std'], (out.strip().splitlines() or ['no result'])[-1])
            else:
                m = re.search(r'^(\d+) failure\(s\)$', out, re.M)
                bad, what = int(m[1]) if m and rc in (0, 1) else 1, 'part %s: %s' % (j['part'], m[0] if m else 'no result')
            with lock:
                res[j['id']] = (h['name'], rc, out, ms, bad)
                open(os.path.join(OUT, j['suite'], '%d.txt' % j['n']), 'w', encoding='utf-8').write(
                    (' '.join(j['argv']) if j['suite'] == 'sim' else j['key'] if j['suite'] in ('ghdl', 'cores', 'video') else 'run_all.py --part ' + j['part']) + '\n' + out)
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
                        j = next((j for j in todo if j['suite'] != 'altirra' or alt), None)
                        if j is None:
                            break
                        todo.remove(j)
                        out[j['id']] = j
                        w = dict(id=j['id'], cwd='tests/' + j['suite'].replace('video', 'sim'), argv=j['argv']) if j['suite'] in ('sim', 'cores', 'video') else dict(
                            id=j['id'], cwd='tests/ghdl', argv=['sh', '-c', ghdl_sh(h, j['std'], j['cycles'])]) if j['suite'] == 'ghdl' else dict(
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
        if 'cores' in suites:
            no = [j['rom'] for j in jobs if res[j['id']][1] == 3]
            print('cores: %d unexpected result(s) in %d runs; %d refused%s' % (bad['cores'], len(jobs), len(no), ''.join('\n  ' + f for f in no)))
        if 'video' in suites:
            print('video: %d unexpected result(s) in %d runs' % (bad['video'], len(jobs)))
        if 'ghdl' in suites:
            print('ghdl: %d failed check(s) in %d runs; the traces: <root>/ghdl/out/<std>/core.trace on the host' % (bad['ghdl'], len(jobs)))
        el = time.time() - t0
        print('%dm%02ds; jobs: %s' % (el // 60, el % 60, ', '.join('%s %d' % (h['name'], sum(r[0] == h['name'] for r in res.values())) for h in hosts)))
        if all(r[1] is not None for r in res.values()):	# (ran through: every job has its result; else END says failed)
            rc = sum(bad.values())
        return sum(bad.values())
    except KeyboardInterrupt:
        rc = 'interrupted'
        raise
    finally:
        for p in procs:
            p.kill()
        event('END %s cart %s rc %s %ds' % (rid, a.suite, rc, time.time() - t0))


if __name__ == '__main__':
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit('bench: interrupted')
