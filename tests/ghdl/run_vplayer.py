#!/usr/bin/env python3
"""The video player on the MiSTer fault core in GHDL: the real 6502 player
(cplayer.asm's mplayer, music's and videos') against tb_vplayer's model of the cart's $D5xx, on the core's
NTSC or PAL logic; the cycle trace goes to check_video.py. Adapted from the
diag project's tools/ghdl/cycledump.py (its build and run, its patch table's
form: read there for the details), which is not changed.

It runs on a PC (Windows: GHDL's mcode backend, the core bench's MCODE) or
on a bench server (Linux: GHDL's LLVM backend, NativeLlvm; tests/ghdl/
README.md), on a SCRATCH COPY of the core's tree (the core's repo and the
servers' own copy are not changed):

    python3 run_vplayer.py build --core DIR
    python3 run_vplayer.py run --core DIR --out DIR --std ntsc|pal --os FILE --cycles N

build: copies tb_vplayer.vhd and vid_probe_pkg.vhd (beside this file) into
DIR/sim/core, adds them and PATCHES to the core bench's own lists
(sim/core/core_files.py), builds the top tb_vplayer on the lean build with
the bench's own run_core.build (mcode: GHDL from the copy's sim/ghdl.path,
the work library in the copy; LLVM: A8_GHDL_LLVM names GHDL, A8_LLVM_WORK
the build's folder). Always with ZERO_PATCHES (the 6502's A, X, Y, flags
and ANTIC's NMIST start at 0, as the FPGA's do: GHDL's 'U' would be no
6502's): use a copy (LLVM: an A8_LLVM_WORK) of its own. --simlib (else
QUARTUS_SIMLIB, else ~/simlib) is Quartus's eda/sim_lib (17.0's: the core
bench's altera_mf patches are made for it). Prints BUILD OK.

run: builds if needed, makes OUT/vplayer.car and OUT/cart.txt (mkvid.py),
the case and the SDRAM image (the 400/800 core's OS and the .car, the 64K RAM
as sim.py has it at power-on), and runs tb_vplayer for N machine cycles from
the reset's release: OUT/core.trace, GHDL's output in ghdl.txt, wall times
in timing.txt. --std pal clears the status' NTSC bit (the core's PAL ANTIC
and GTIA, one bit for both: 312 lines, $D014 bits 1-3 0) and the header's
video byte is 1. The .car is the same for both (the player measures the
machine: VID_START's data, which tb_vplayer's model reads to pick the
field's records).

PATCHES is the diag's CYC_PATCHES (the selects, ANTIC's refresh) and
ZERO_PATCHES, copied, plus the cart model's three: the address byte out of
address_decoder (vid_a), and the 400/800's CCTL read answering vid_d (the
core's cartridge types answer $FF or their own CCTL registers; vid_d is the
model's byte: the image's or the record's, tb_vplayer.vhd).

This file is MIT, as the repo. The patch anchors quote single lines of the
core's own files (address_decoder.vhdl, atari800core.vhd, cpu_65xx.vhd,
antic.vhdl), each under its own terms; the two .vhd files beside this one
are under Mark Watson's (tb_vplayer.vhd's header).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

import mkvid

HERE = Path(__file__).resolve().parent
A8 = 'rtl/common/a8core/'
VHDL = ['vid_probe_pkg.vhd', 'tb_vplayer.vhd']
TOP = 'tb_vplayer'
USE = 'use work.vid_probe_pkg.all; '
PATCHES = {
    A8 + 'address_decoder.vhdl': [
        ('(vid) address_decoder.vhdl:14: the probe package',
         ['ENTITY address_decoder IS'], [USE + 'ENTITY address_decoder IS']),
        ("(vid) address_decoder.vhdl:650: the emulated cartridge's selects, and the access's low address byte",
         ['CART_TRIG3_OUT <= CART_RD5 or emu_cart_rd5;'],
         ['CART_TRIG3_OUT <= CART_RD5 or emu_cart_rd5; cyc_s4_n <= emu_cart_s4_n; '
          'cyc_s5_n <= emu_cart_s5_n; cyc_cctl_n <= emu_cart_cctl_n; vid_a <= ADDR_next(7 downto 0);']),
        ('(vid) address_decoder.vhdl:522: the cart model joins the CCTL process\'s sensitivity list',
         ['emu_cart1_cctl_dout,emu_cart1_cctl_dout_enable,emu_cart2_cctl_dout,emu_cart2_cctl_dout_enable,'
          'emu_cart_int_d_in,emu_cart1_int_d_out,emu_cart2_int_d_out,'],
         ['vid_d,emu_cart1_cctl_dout,emu_cart1_cctl_dout_enable,emu_cart2_cctl_dout,emu_cart2_cctl_dout_enable,'
          'emu_cart_int_d_in,emu_cart1_int_d_out,emu_cart2_int_d_out,']),
        ('(vid) address_decoder.vhdl:534-536: the 400/800 (atari800mode): $D5xx reads answer the model; "001" is the '
         'enable that returns the byte as it is (:1289)',
         ['emu_cart_rd5 <= emu_cart1_rd5;', 'emu_cart_cctl_dout <= emu_cart1_cctl_dout;',
          'emu_cart_cctl_dout_enable <= emu_cart1_cctl_dout_enable;'],
         ['emu_cart_rd5 <= emu_cart1_rd5;', 'emu_cart_cctl_dout <= vid_d;',
          'emu_cart_cctl_dout_enable <= "001";']),
    ],
    A8 + 'atari800core.vhd': [
        ('(vid) atari800core.vhd:18: the probe package',
         ['ENTITY atari800core IS'], [USE + 'ENTITY atari800core IS']),
        ("(vid) atari800core.vhd:910: ANTIC's refresh cycle",
         ['PBI_ADDR <= PBI_ADDR_INT;'], ['PBI_ADDR <= PBI_ADDR_INT; cyc_refresh <= ANTIC_REFRESH_CYCLE;']),
    ],
    A8 + 'cpu_65xx.vhd': [
        ("(zero) cpu_65xx.vhd:645-647: A, X and Y start at 0 (the FPGA's power-up; GHDL's is 'U')",
         ['signal A: unsigned(7 downto 0); -- Accumulator', 'signal X: unsigned(7 downto 0); -- Index X',
          'signal Y: unsigned(7 downto 0); -- Index Y'],
         ["signal A: unsigned(7 downto 0) := (others => '0'); -- Accumulator",
          "signal X: unsigned(7 downto 0) := (others => '0'); -- Index X",
          "signal Y: unsigned(7 downto 0) := (others => '0'); -- Index Y"]),
        ('(zero) cpu_65xx.vhd:651-652, :654-656: the flags C, Z, D, V and N start at 0',
         ['signal Creg: std_logic; -- Carry', 'signal Zreg: std_logic; -- Zero flag'],
         ["signal Creg: std_logic := '0'; -- Carry", "signal Zreg: std_logic := '0'; -- Zero flag"]),
        ('(zero) cpu_65xx.vhd:654-656',
         ['signal Dreg: std_logic; -- Decimal mode', 'signal Vreg: std_logic; -- Overflow',
          'signal Nreg: std_logic; -- Negative'],
         ["signal Dreg: std_logic := '0'; -- Decimal mode", "signal Vreg: std_logic := '0'; -- Overflow",
          "signal Nreg: std_logic := '0'; -- Negative"]),
    ],
    A8 + 'antic.vhdl': [
        ("(zero) antic.vhdl:173: NMIST starts at 0 (its bit 5, the reset key's, is 'U' in GHDL until NMIRES)",
         ['signal nmist_reg : std_logic_vector(7 downto 5);'],
         ['signal nmist_reg : std_logic_vector(7 downto 5) := "000";']),
    ],
}


def sim_ram(ramtop=0xA0):
    """The 64K of RAM as tools/sim.py has it at power-on with a cartridge in (the diag's cycledump.sim_ram)."""
    ram = bytearray(0x10000)
    for i in range(0x800):
        ram[i] = (i * 7 + 3) & 0xFF
    ram[0x6A] = ramtop
    return bytes(ram)


def bench(core):
    """The core bench's modules from the tree at core, with the files and PATCHES added."""
    core = Path(core).resolve()
    # the fault vectors as wide as that core's (224 bits until its 7b55949, 320 since)
    width = re.search(r'FILE_FAULTS\s*:\s*out\s+std_logic_vector\((\d+ downto 0)\)', (core / 'rtl/fault_file.vhd').read_text(encoding='utf-8'))[1]
    for f in VHDL:
        dst = core / 'sim' / 'core' / f
        if not dst.is_file() or dst.read_bytes() != (HERE / f).read_bytes():
            dst.write_text(re.sub(r'\b319 downto 0', width, (HERE / f).read_text(encoding='utf-8')), encoding='utf-8', newline='\n')
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(core / 'sim' / 'core'))
    import core_files
    import corecase
    import run_core
    assert core_files.ROOT == core, (core_files.ROOT, core)
    core_files.BENCH_FILES += ['sim/core/' + f for f in VHDL]
    for rel, hunks in PATCHES.items():
        core_files.TAP_PATCHES.setdefault(rel, []).extend(hunks)
    return corecase, run_core


def build(a):
    cc, rc = bench(a.core)
    b = rc.MCODE if os.name == 'nt' else rc.NativeLlvm.from_env()
    simlib = Path(a.simlib or os.environ.get('QUARTUS_SIMLIB') or Path.home() / 'simlib')
    return rc.build(simlib, [TOP], lean=True, backend=b), cc, rc, b


def run(a):
    code, cc, rc, b = build(a)
    if code:
        return code
    pal = a.std == 'pal'
    out = Path(a.out).resolve()
    mkvid.make(out)
    os_rom, car = Path(a.os).read_bytes(), (out / 'vplayer.car').read_bytes()
    sel, img = cc.car_payload(car)
    image = cc.sdram_image('400800', os_rom, img)
    cc._put(image, cc.SD_RAM, sim_ram())
    cc.write_mem(out / 'mem.txt', image)
    status = cc.machine_status('400800', 48, len(os_rom) == 16384) & ~(pal << cc.ST_NTSC)
    cc.write_case(out / 'case.txt', cc.Case(status=status, cart=sel, stop=a.cycles, heartbeat=a.heartbeat))
    (out / 'inputs.txt').write_text(rc.inputs_text(Path(a.os), out / 'vplayer.car', True, b)
                                    + f'machine 400800\nram 48\ncycles {a.cycles}\nstd {a.std}\n'
                                    + "6502 registers at power-on 0 (always)\n")
    argv = b.run_argv(TOP, True) + [
        f'-gCASE_FILE={out}/case.txt', f'-gMEM_FILE={out}/mem.txt', f'-gTRACE_FILE={out}/core.trace',
        f'-gCART_FILE={out}/cart.txt', '-gMACHINE=0', f'-gVIDEO={int(pal)}', '-gNAME=vplayer.car',
        '--ieee-asserts=disable', '--assert-level=error']
    t0 = time.time()
    with open(out / 'ghdl.txt', 'w') as save, open(out / 'timing.txt', 'w') as tim:
        p = subprocess.Popen(argv, cwd=rc.ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        for raw in p.stdout:
            line = raw.decode('utf-8', 'replace').rstrip()
            save.write(line + '\n')
            save.flush()
            note = line.split('(report note): ')
            if len(note) == 2:
                tim.write(f'{time.time() - t0:.1f} {note[1]}\n')
                tim.flush()
                print(f'{out.name}: {time.time() - t0:.0f} s: {note[1]}', flush=True)
        code = p.wait()
        tim.write(f'{time.time() - t0:.1f} exit {code}\n')
    print(f'{out.name}: GHDL exited {code} after {time.time() - t0:.0f} s', flush=True)
    return code


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    for name in ('build', 'run'):
        p = sub.add_parser(name)
        p.add_argument('--core', required=True, help="a scratch copy of the fault core's tree")
        p.add_argument('--simlib')
    p.add_argument('--out', required=True)
    p.add_argument('--std', required=True, choices=['ntsc', 'pal'])
    p.add_argument('--os', required=True, help='a 400/800 OS ROM (osb_ntsc.rom, rev B)')
    p.add_argument('--cycles', type=int, required=True, help="machine cycles from the reset's release")
    p.add_argument('--heartbeat', type=int, default=17898, help='cycles between progress lines (and flushes)')
    a = ap.parse_args()
    return build(a)[0] if a.cmd == 'build' else run(a)


if __name__ == '__main__':
    sys.exit(main())
