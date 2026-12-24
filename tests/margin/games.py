#!/usr/bin/env python3
# What run.ps1 sends for a game, and what must come back: the game played here on the PC, by the same harness and the same made-up presses.
#   games.py sms|gb|vcs FRAMES OUTDIR GAME...     (Linux/WSL; gcc)   OUTDIR/<kind>-<game>.txt: "# pictures sound", "h piece sum sum" ..., "g size frames script"
import os, subprocess, struct, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
kind, frames, out, games = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
here = os.path.dirname(os.path.abspath(__file__)); fw = here + '/../../source/Pico VSCode Project/a8_pico_cart'
script, exe = '' if kind == 'sms' else '1:r=1', out + '/' + kind + '.host'
if kind == 'sms':
	subprocess.run(['gcc', '-O2', '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections', '-I' + fw, here + '/../sms/host.c', fw + '/nes_video.c', fw + '/sms/sms_core.c', fw + '/sms/sms_z80.c', '-o', exe], check=True)
def one(g):
	d = open(g, 'rb').read(); n = os.path.basename(g)
	c = [exe, g, frames, script, '100000', tempfile.mkdtemp()] if kind == 'sms' else ['env', 'BIN=' + out + '/' + kind + '.core', 'bash', here + '/../cores/run.sh', kind, 'host', g, frames]
	r = subprocess.run(c, capture_output=True, text=True).stdout; w = r.split()
	if ' frames, pictures ' not in r: return n + ': ' + r.strip()
	pic, snd = w[w.index('pictures') + 1].strip(','), w[w.index('sound') + 1]
	with open(f'{out}/{kind}-{n}.txt', 'w', newline='\n') as f:
		f.write(f'# {pic} {snd}\n')
		for k in range(0, len(d), 512):
			a, b = 0x811C9DC5, 0
			for x in struct.unpack('<128I', d[k:k + 512].ljust(512, b'\0')): a = (a ^ x) * 0x01000193 & 0xFFFFFFFF; b = (b + x) * 0x9E3779B1 & 0xFFFFFFFF
			f.write(f'h {k // 512:x} {a:x} {b:x}\n')
		f.write(f'g {len(d)} {frames} {script}'.rstrip() + '\n')
	return f'{n}: {pic} {snd}'
print(one(games[0]))		# (it builds the core for the others)
with ThreadPoolExecutor(8) as p: print(*p.map(one, games[1:]), sep='\n')
