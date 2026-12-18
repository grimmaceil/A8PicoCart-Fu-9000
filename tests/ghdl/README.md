# The video player on the MiSTer fault core (GHDL)

The real 6502 player (`vplayer.asm`, from `vplayer.h`) runs on the Atari800_Faults core's logic in GHDL, NTSC and
PAL, against a small model of the cart's `$D5xx`; `check_video.py` reads the cycle trace the core's dump writes.
What it tests is the player's timing on real FPGA logic: its measure of ANTIC by VCOUNT and its read of GTIA's
`$D014`, VID_START's data (the machine), VCOUNT, the WSYNC-synchronised writes to PRIOR and COLBK at the end of
the line before the right one (the right-hand overscan and the start of ANTIC's horizontal blank), the field length, and ANTIC's own fetches (display list, picture). `vsim.c` (`tests/video/`) mirrors the firmware's C; this runs neither
the firmware nor core 1: the model is a table.

| File | What |
|---|---|
| `tb_vplayer.vhd`, `vid_probe_pkg.vhd` | the testbench (the diag project's `tools/ghdl/tb_cycledump.vhd` and `cyc_probe_pkg.vhd`, copied and extended: Mark Watson's terms, in the headers) and the cart model |
| `run_vplayer.py` | build and run on a bench server (the diag's `cycledump.py`, adapted) |
| `mkvid.py` | the test's `.car` (the picture and the real player) and the blocks table, from `vplayer.h` and `video.c` |
| `check_video.py` | the trace's checker; `test_check_video.py` its tests |

## The cart model and the start

- `$A000-$BFFF` is the core's own emulated 8K cartridge (type 1): one static picture, the player at `$BE10`, the
  same `.car` for both standards (one display list, the picture at line 32 on both; nothing is patched).
- `$D5xx` is the model (the core's cartridge types have no such registers): a sim-only hunk (`PATCHES` in
  `run_vplayer.py`) makes the core's CCTL read of the 400/800 answer `vid_d`, which `tb_vplayer.vhd` drives from the
  address: byte `a` (below 40) of the current line's block. Writes: `$D5F0` next line, `$D5F4` the field's first, `$D5F2`
  the first, its data's bit 0 (a PAL ANTIC, `VID_M_PAL_ANTIC`) picking 312 lines, else 262, as core 0 does (bit 2, an
  NTSC GTIA, says the hues: the model's blocks have none). The blocks are `video.c`'s `vid_block`/`vid_build_field`
  (template read from `video.c`, `VID_FIRST` from `video.h`), COLBK = the line number mod 256 so the checker knows
  which block a write is.
- **The start is a diagnostic cartridge entry, not the OS boot.** The `.car`'s `$BFFD` has bit 7 and `$BFFE` points at
  the player's `start`: the 400/800 OS (rev B) enters it 65 cycles after the reset (as the diag's `probecar.py`),
  saving the ~0.2 s (~1,300 s wall) boot. The real `start` routine runs, `$D014` read included; only the OS's
  CARTCS path, which the player does not depend on (it writes every chip it uses), is not tested. Everything else
  is the real player.
- PAL: the status word's NTSC bit is cleared (the core's ANTIC 312 lines, GTIA's PAL register) and the trace header's
  video byte is 1; the checker takes the standard from it. The bit is one for both chips: the core is never a mixed
  machine (those run in `vsim.c` and `video_sim.mjs`), so VID_START's data is `$04` on NTSC and `$01` on PAL.
- A 6502 register (A, X, Y, flags) and NMIST start at 0, as on the FPGA (`ZERO_PATCHES` of the diag's build, always
  on here): use a work folder of its own (`A8_LLVM_WORK`).

## What the lead runs on the bench

On a server's scratch copy of `~/faultcore` (not the diag's or the servers' own copy), GHDL 5.0.1 LLVM, `NativeLlvm`
as `cycledump.py` (`A8_GHDL_LLVM`, `A8_LLVM_WORK`, `QUARTUS_SIMLIB`), one GHDL run per physical core, through
`tests/bench.py ghdl` (logged; tests/README.md, "The bench": it makes the scratch copy in the cart's own folder
on the host and runs these, a core each):

    python3 run_vplayer.py build --core ~/faultcore-vid
    python3 run_vplayer.py run --core ~/faultcore-vid --std ntsc --out OUT_N --cycles 155000 --os ../altirra/roms/osb_ntsc.rom
    python3 run_vplayer.py run --core ~/faultcore-vid --std pal  --out OUT_P --cycles 150000 --os ../altirra/roms/osb_ntsc.rom
    python3 check_video.py OUT_N/core.trace      # the NTSC control: must PASS
    python3 check_video.py OUT_P/core.trace      # PAL

(`--os` is a 400/800 OS rev B ROM, 10K; the OS is not run past its cartridge check.) The cycles: the player first
measures ANTIC (VCOUNT 130 in line 259-260, then the first value that is neither 130 nor 131: 0 on NTSC in the next
frame, 132 on PAL in the same) and then waits for the last line's VCOUNT, so the first VID_START comes in the second
frame on NTSC and in the first on PAL; then 3 fields: 155,000 NTSC (87 ms of Atari time), 150,000 PAL (85 ms). At GHDL
LLVM's ~6,600 wall s per Atari second per core: **~9.5 min each**, plus the reset's ~1.05 M clocks (~1 min) and the
first build.

Run on a PC with GHDL 6.0.0's mcode backend (a scratch copy of the core, the build done by the bench's own
`run_core` with its `Mcode` backend, otherwise this file's steps), 2026-12-18, v0.3.1's player with ANTIC measured,
one run of each standard (two at once), and once more after the player's last change (DMA off at the measure's
VCOUNT 130): **both traces PASS** both times. From the last traces: VID_START at clock 59,619 (NTSC, data `$04`) and
35,451 (PAL, `$01`), the same as the runs before; the fields 29,868 and 35,568 cycles apart (262 and 312 x 114); 833
and 1,001 VID_CLOCK writes; `$D014` reads `$0F` (NTSC) and `$01` (PAL); the PAL measure read VCOUNT 130, 131 and then 132
(lines 260-265: 132, past 131, says PAL), the NTSC one 130 and then 0 (none of its reads fell on line
261's cycle 111, the one cycle of 131); DMACTL 0 in line 260 and `$22` in line 0 of each field; PRIOR on cycle
107-108 and COLBK on 111-112 of the line before, every block; ANTIC's picture fetches 1 and 3 cycles after each
VID_CLOCK write on a display line, never 2 after (NTSC 594 and 594 after 833 writes, PAL 612 and 612 after 1,001: as
`video_sim.mjs` models them), no 6502 cart read in the 3 cycles after any write (counted from the traces by hand,
not by the checker). The clocks are the simulation's (the same core, player
and OS give the same ones); the wall times are one PC's: 493 to 634 s a run (the reset's 1.06 M clocks 2.5 min of
each). The first run's traces with the header's standard flipped, with PRIOR and COLBK delayed 40 cycles, and with
VID_START's data a mixed machine's (`$00`, `$05`) fail (the checker's controls on real data, by hand). (v0.3.1 as first built, `$D014` deciding the lines: VID_START at 29,751
NTSC, data 130, and 35,451 PAL, 155: 125,000 NTSC cycles were enough then.)

## The checker

    python3 check_video.py TRACE     # exit 0 and PASS, or 1 and the failures
    python3 test_check_video.py      # its tests: an ideal trace passes on both standards; broken ones fail

Its assumptions are in its docstring: line starts from the WSYNC releases (cycle 105, antic.vhdl; the core's dump
repeats the halted operand read each cycle), the line number from the VCOUNT reads as the HRM (4.10, "End-of-frame
anomaly") and antic.vhdl have VCOUNT (the step at cycle 111; on the last line's cycle 111 131 or 156, from 112 0; a
read's cycle to within one either way), exactly one numbering fitting them (none: the line count isn't ANTIC's; more
than one: which line is which isn't known, also a failure), the hblank window 105-113 of line k-1 or 0-20 of line k
for block k's PRIOR and COLBK (the line's right end and ANTIC's horizontal blank, which `antic.vhdl` holds from
cycle 111 to 16). The core's real traces (above) agree with them: PRIOR lands on cycle 107 or 108, in the right-hand
overscan, COLBK on 111 or 112, as the blank starts, of line k-1, every block, both standards. Its tests: VCOUNT's model against the HRM's numbers,
an ideal trace of each standard made as the player makes it (the measure, the resync, the blocks), and that trace
broken one way each (the line count, the blip on the wrong cycle, too few reads to know the lines, VID_START's data
of the other standard, of a mixed machine or v0.3.1's, PRIOR mid-line, a field too long, a resync, the picture at
56, a display list elsewhere, no CCTL, a truncated trace): `run_tests.sh` runs them.
