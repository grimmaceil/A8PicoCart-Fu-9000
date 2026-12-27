#!/usr/bin/env python3
"""Assemble the cart's 6502 code with MADS and regenerate the firmware's
headers from it (never edit those by hand):

  source/Atari Boot ROM/A8PicoCart.asm -> build/rom/A8PicoCart.rom (what the
      Altirra tests are given) and rom.h (xxd -i style, CRLF)
  source/Atari Boot ROM/vplayer.asm    -> vplayer.h: the video player's
      $BE10-$BFFF, its RAM image (2 pages) and its labels (VP_)
  source/Atari Boot ROM/nplayer.asm    -> nplayer.h: the NES player's, the
      same way (NP_)
  source/Atari Boot ROM/cplayer.asm    -> cplayer.h: the colour player's,
      assembled three times, for the Game Boy (gplayer_*, GP_), the 2600
      (aplayer_*, AP_) and music (mplayer_*, MP_)

  python tools/mkrom.py [repo] [--check]   (--check: compare, write nothing)

MADS: $MADS, else mads on PATH.
"""
import os
import re
import subprocess
import sys
import tempfile

# the repo: an argument (`mkrom.py <repo>`, main's older form), else this script's own
_ARGS = [a for a in sys.argv[1:] if not a.startswith('--')]
REPO = os.path.abspath(_ARGS[0]) if _ARGS else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(REPO, 'source', 'Atari Boot ROM')
FW = os.path.join(REPO, 'source', 'Pico VSCode Project', 'a8_pico_cart')
MADS = os.environ.get('MADS', 'mads')	# else on PATH
VP_BASE = 0xBE10	# every player's


def mads(asm, out_dir, name, *opt):
    binf = os.path.join(out_dir, name + '.bin')
    lab = os.path.join(out_dir, name + '.lab')
    r = subprocess.run([MADS, asm, '-o:' + binf, '-t:' + lab, *opt], cwd=SRC, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-1500:], r.stderr[-500:])
        sys.exit(r.returncode)
    labels = {}
    for line in open(lab):
        m = re.match(r'\s*[0-9A-F]+\s+([0-9A-F]{4})\s+(\S+)', line)
        if m:
            labels[m.group(2).upper()] = int(m.group(1), 16)
    return open(binf, 'rb').read(), labels


def c_array(name, data):
    lines = []
    for i in range(0, len(data), 12):
        chunk = data[i:i + 12]
        lines.append('  ' + ', '.join('0x%02x' % b for b in chunk) + (',' if i + 12 < len(data) else ''))
    return lines


def write(path, text, check):
    old = open(path, newline='').read() if os.path.exists(path) else None
    name = os.path.basename(path)
    if check:
        print(f'{name} ' + ('matches' if old == text else 'DIFFERS'))
        return old == text
    open(path, 'w', newline='').write(text)
    print(f'{name} written' + (' (unchanged)' if old == text else ''))
    return True


def main():
    check = '--check' in sys.argv
    tmp = tempfile.mkdtemp()
    ok = True

    out = tmp if check else os.path.join(REPO, 'build', 'rom')
    os.makedirs(out, exist_ok=True)
    rom, lab = mads('A8PicoCart.asm', out, 'A8PicoCart')
    assert len(rom) == 8192, len(rom)
    if not check:
        os.replace(os.path.join(out, 'A8PicoCart.bin'), os.path.join(out, 'A8PicoCart.rom'))
    lines = ['const unsigned char A8PicoCart_rom[] = {'] + c_array('A8PicoCart_rom', rom)
    lines += ['};', 'unsigned int A8PicoCart_rom_len = 8192;',
              # the 22 blanks the firmware writes its diagnostic line over (show_status_in_menu)
              '#define A8PicoCart_rom_diag_text 0x%04X' % (lab['DIAG_TEXT'] - 0xA000)]
    # the window's pieces for a tape, one after another (atr400_run); in the window, the second's place, LOAD + 6's in it and the
    # high byte of TapeVbi's last jmp; the menu's start of a tape (test_tape)
    lines += ['#define A8PicoCart_rom_%s 0x%04X' % (l, lab[l.upper()] - 0xA000) for l in ('TapeHeadAt', 'TapeTailAt', 'TapeEndAt', 'TapePiecesEnd')]
    lines += ['#define A8PicoCart_rom_TapeTail 0x%02X' % (lab['TAPERUN'] - 0xD500),
              '#define A8PicoCart_rom_TapeRunAt 0x%02X' % (lab['TAPERUN.AT'] + 1 - 0xD500),
              '#define A8PicoCart_rom_TapeChainHi 0x%02X' % (lab['TAPERUN.VBI'] + 2 - 0xD500),
              '#define A8PicoCart_rom_cas_loaded 0x%04X' % (lab['START.CAS_LOADED'] - 0xA000), '']
    ok &= write(os.path.join(FW, 'rom.h'), '\r\n'.join(lines), check)

    # the labels each header has (nplayer's split, its way into stepb's tail and its field-end write: vsim and video_sim's;
    # its record's zero-page pointers and their source in the window part: vsim's reset=, test_nes; cplayer's the same,
    # and its third piece, which rinit copies from L2SRC to L2RAM: the 6502 runs there too). A header's parts: a name,
    # its prefix, MADS's options
    for pl, what, parts, more in (
            ('vplayer', 'video', (('vplayer', 'VP'),), ()),
            ('nplayer', 'NES', (('nplayer', 'NP'),), ('SPLIT', 'STB', 'FS', 'RD', 'ZSRC')),
            ('cplayer', 'Game Boy, 2600 and music', (('gplayer', 'GP', '-d:GB=1', '-d:MUS=0'), ('aplayer', 'AP', '-d:GB=0', '-d:MUS=0'),
                                                     ('mplayer', 'MP', '-d:GB=1', '-d:MUS=1')),
             ('SPLIT', 'FS', 'RD', 'ZSRC', 'L2SRC', 'L2END', 'L2RAM'))):
        lines = ['// The %s player\'s 6502 side: $BE10-$BFFF (the display list, the start, the header) and' % what,
                 '// its RAM image (2 pages at $0600, served at $D5xx: VID_REG_IMG). Made by tools/mkrom.py',
                 '// from source/Atari Boot ROM/%s.asm. Don\'t edit.' % pl,
                 '#ifndef %s_H' % pl.upper(), '#define %s_H' % pl.upper()]
        for name, p, *opt in parts:
            b, lab = mads(pl + '.asm', tmp, name, *opt)
            win, img = b[:0xC000 - VP_BASE], b[0xC000 - VP_BASE:]	# the window's bytes, then the RAM image (its 2 pages)
            assert len(win) == 0xC000 - VP_BASE and len(img) <= 512, (len(b), len(img))	# (one LEN for every player: NP_LEN)
            img += bytes(512 - len(img))
            lines += ['#define %s_BASE\t\t0x%04X' % (p, VP_BASE),
                      '#define %s_LEN\t\t%d' % (p, len(win))]
            for l in ('DLIST', 'START', 'LDR', 'LDSRC', 'LDR_END', 'RINIT', 'STEPA', 'STEPB', 'STEP', 'S0', 'RESYNC', 'GONE', 'GONE2', 'HB',
                      'RAM_END', 'MARK', 'WAIT', 'TOKEN_AT', 'CMD_NOP') + more:
                lines.append('#define %s_%s\t0x%04X' % (p, l, lab[l]))
            lines += ['static const unsigned char %s_bin[%s_LEN] = {' % (name, p)] + c_array(name + '_bin', win)
            lines += ['};', 'static const unsigned char %s_img[512] = {' % name] + c_array(name + '_img', img) + ['};']
        lines += ['#endif', '']
        ok &= write(os.path.join(FW, pl + '.h'), '\r\n'.join(lines), check)
    # the 5200's: $BC00-$BDFF alone, the 6502 runs from it (the header is a52_open.c's)
    b, lab = mads('a5player.asm', tmp, 'a5player')
    assert len(b) == 512, len(b)
    lines = ['// The Atari 5200 player\'s 6502 side, $BC00-$BDFF. Made by tools/mkrom.py from source/Atari Boot ROM/a5player.asm. Don\'t edit.',
             '#ifndef A5PLAYER_H', '#define A5PLAYER_H'] + ['#define A5_%s\t0x%04X' % (l, lab[l]) for l in ('START', 'GO', 'SRC', 'RAM_END', 'GONE', 'HB', 'QK')]
    lines += ['static const unsigned char a5player_bin[512] = {'] + c_array('a5player_bin', b) + ['};', '#endif', '']
    ok &= write(os.path.join(FW, 'a5player.h'), '\r\n'.join(lines), check)
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
