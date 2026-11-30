"""Assembles the menu ROM with MADS into build/rom/A8PicoCart.rom (the .lab
beside it: what the Altirra tests are given) and regenerates rom.h (xxd -i
format, const array, CRLF line ends). build.sh doesn't do this: run it after
any change to the asm and before every Altirra run. Never hand-merge rom.h
after a git merge: regenerate it.

  python tools/mkrom.py <repo> [--check]
      --check: assemble to a temp dir and compare with rom.h; write nothing.

Environment: MADS = path to MADS 2.1.9 (default: mads on PATH).
"""
import os
import subprocess
import sys
import tempfile

repo = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else '.')
check = '--check' in sys.argv
src = os.path.join(repo, 'source', 'Atari Boot ROM')
mads = os.environ.get('MADS', 'mads')
out = tempfile.mkdtemp() if check else os.path.join(repo, 'build', 'rom')
os.makedirs(out, exist_ok=True)
rom = os.path.join(out, 'A8PicoCart.rom')
r = subprocess.run([mads, 'A8PicoCart.asm', '-o:' + rom, '-t:' + os.path.join(out, 'A8PicoCart.lab')],
                   cwd=src, capture_output=True, text=True)
print(r.stdout.strip()[-600:])
if r.returncode:
    print(r.stderr.strip()[-600:])
    sys.exit(r.returncode)
data = open(rom, 'rb').read()
assert len(data) == 8192, len(data)
lines = ['const unsigned char A8PicoCart_rom[] = {']
for i in range(0, len(data), 12):
    chunk = data[i:i + 12]
    lines.append('  ' + ', '.join('0x%02x' % b for b in chunk) + (',' if i + 12 < len(data) else ''))
lines += ['};', 'unsigned int A8PicoCart_rom_len = 8192;', '']
text = '\r\n'.join(lines)
h = os.path.join(repo, 'source', 'Pico VSCode Project', 'a8_pico_cart', 'rom.h')
old = open(h, newline='').read()
if check:
    print('rom.h matches' if old == text else 'rom.h DIFFERS')
    sys.exit(0 if old == text else 1)
open(h, 'w', newline='').write(text)
print('rom.h written' + (' (unchanged)' if old == text else ''))
