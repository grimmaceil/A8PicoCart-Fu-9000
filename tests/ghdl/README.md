# The video player on the MiSTer fault core (GHDL)

The real 6502 player (`vplayer.asm`, from `vplayer.h`) runs on the Atari800_Faults core's logic in GHDL, NTSC and
PAL, against a small model of the cart's `$D5xx`; `check_video.py` reads the cycle trace the core's dump writes.
What it tests is the player's timing on real FPGA logic: `$D014` (the standard), VID_START's data, VCOUNT, the
WSYNC-synchronised writes to PRIOR and COLBK in the horizontal blank of the right line, the field length, and
ANTIC's own fetches (display list, picture). `vsim.c` (`tests/video/`) mirrors the firmware's C; this runs neither
the firmware nor core 1: the model is a table.

| File | What |
|---|---|
| `tb_vplayer.vhd`, `vid_probe_pkg.vhd` | the testbench (the diag project's `tools/ghdl/tb_cycledump.vhd` and `cyc_probe_pkg.vhd`, copied and extended: Mark Watson's terms, in the headers) and the cart model |
| `run_vplayer.py` | build and run on a bench server (the diag's `cycledump.py`, adapted) |
| `mkvid.py` | the test's `.car` (the picture and the real player) and the blocks table, from `vplayer.h` and `video.c` |
| `check_video.py` | the trace's checker; `test_check_video.py` its tests |

## The cart model and the start

- `$A000-$BFFF` is the core's own emulated 8K cartridge (type 1): one static picture, the player at `$BE10`. For
  PAL the display list's JVB low byte is `dlist_pal`'s, as the cart's core 0 patches it.
- `$D5xx` is the model (the core's cartridge types have no such registers): a sim-only hunk (`PATCHES` in
  `run_vplayer.py`) makes the core's CCTL read of the 400/800 answer `vid_d`, which `tb_vplayer.vhd` drives from the
  address: byte `a` (below 40) of the current line's block. Writes: `$D5F0` next line, `$D5F4` the field's first, `$D5F2`
  the first, its data (130 or 155) picking 262 or 312 lines. The blocks are `video.c`'s `vid_block`/`vid_build_field`
  (template read from `video.c`), COLBK = the line number mod 256 so the checker knows which block a write is.
- **The start is a diagnostic cartridge entry, not the OS boot.** The `.car`'s `$BFFD` has bit 7 and `$BFFE` points at
  the player's `start`: the 400/800 OS (rev B) enters it 65 cycles after the reset (as the diag's `probecar.py`),
  saving the ~0.2 s (~1,300 s wall) boot. The real `start` routine runs, `$D014` read included; only the OS's
  CARTCS path, which the player does not depend on (it writes every chip it uses), is not tested. Everything else
  is the real player.
- PAL: the status word's NTSC bit is cleared (the core's ANTIC 312 lines, GTIA's PAL register) and the trace header's
  video byte is 1; the checker takes the standard from it.
- A 6502 register (A, X, Y, flags) and NMIST start at 0, as on the FPGA (`ZERO_PATCHES` of the diag's build, always
  on here): use a work folder of its own (`A8_LLVM_WORK`).

## What the lead runs on the bench

On a server's scratch copy of `~/faultcore` (not the diag's or the servers' own copy), GHDL 5.0.1 LLVM, `NativeLlvm`
as `cycledump.py` (`A8_GHDL_LLVM`, `A8_LLVM_WORK`, `QUARTUS_SIMLIB`), one GHDL run per physical core, through
`tests/bench.py ghdl` (logged; tests/README.md, "The bench": it makes the scratch copy in the cart's own folder
on the host and runs these, a core each):

    python3 run_vplayer.py build --core ~/faultcore-vid
    python3 run_vplayer.py run --core ~/faultcore-vid --std ntsc --out OUT_N --cycles 125000 --os ../altirra/roms/osb_ntsc.rom
    python3 run_vplayer.py run --core ~/faultcore-vid --std pal  --out OUT_P --cycles 150000 --os ../altirra/roms/osb_ntsc.rom
    python3 check_video.py OUT_N/core.trace      # the NTSC control: must PASS
    python3 check_video.py OUT_P/core.trace      # PAL

(`--os` is a 400/800 OS rev B ROM, 10K; the OS is not run past its cartridge check.) The cycles: up to one frame to
the first sync, then 3 fields: 125,000 NTSC (70 ms of Atari time), 150,000 PAL (84 ms). At GHDL LLVM's ~6,600 wall s
per Atari second per core: **NTSC ~8 min, PAL ~9.5 min**, plus the reset's ~1.05 M clocks (~1 min) and the first build.

Run once on a PC with GHDL 6.0.0's mcode backend (a scratch copy of the core, the build done by the bench's own
`run_core` with its `Mcode` backend, otherwise this file's steps): NTSC 125,000 cycles in 757 s (the reset's 1.06 M
clocks 3 min of it) and PAL 150,000 in 686 s; **both traces PASS**, the NTSC one as the control. With them: VID_START
at clock 29,751 (NTSC, data 130) and 35,451 (PAL, 155); the fields 29,868 and 35,568 cycles apart; 832 and 1,001
VID_CLOCK writes in the three fields; `$D014` reads `$0F` (NTSC) and `$01` (PAL). The same traces with the header's
standard flipped, and with PRIOR and COLBK delayed 40 cycles, fail (the checker's controls on real data).

## The checker

    python3 check_video.py TRACE     # exit 0 and PASS, or 1 and the failures
    python3 test_check_video.py      # its tests: an ideal trace passes on both standards; broken ones fail

Its assumptions are in its docstring: line starts from the WSYNC releases (cycle 105, antic.vhdl; the core's dump
repeats the halted operand read each cycle), the line number from the VCOUNT reads (the step at cycle 111, +-1), the
hblank window 105-113 of line k-1 or 0-20 of line k for block k's PRIOR and COLBK. The core's real traces (above)
agree with them: PRIOR lands on cycle 107 or 108, COLBK on 111 or 112 of line k-1, every block, both standards.
