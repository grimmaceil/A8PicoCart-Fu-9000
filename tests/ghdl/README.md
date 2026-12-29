# The video player on the MiSTer fault core (GHDL)

The real 6502 player (the one music and videos share: `cplayer.asm`, `MUS=1`, from `cplayer.h`) runs on the Atari800_Faults
core's logic in GHDL, NTSC and PAL, against a small model of the cart's `$D5xx`; `check_video.py` reads the cycle
trace the core's dump writes. What it tests is the player's timing on real FPGA logic: `start`'s jump to the
loader and the loader's two pages through `$D5xx`, its measure of ANTIC by VCOUNT and its read of GTIA's `$D014`,
VID_START's data (the machine), VCOUNT, a step a scan line: every WSYNC written in time (by cycle 103), the LMS
lines 32 and 134 most of all (62 cycles free for the 6502 where a mode F line has 64: ANTIC fetches the LMS
address too), PRIOR and COLBK at the end of the line before the right one (the right-hand overscan and the start
of ANTIC's horizontal blank), the field length, no instruction from the cart once the loader runs, the cart left
alone 3 cycles after each write it works on, and ANTIC's own fetches (display list, picture). `vsim.c`
(`tests/video/`) mirrors the firmware's C and `video_sim.mjs` runs the firmware; this runs neither the firmware
nor core 1: the model is a table.

| File | What |
|---|---|
| `tb_vplayer.vhd`, `vid_probe_pkg.vhd` | the testbench (the diag project's `tools/ghdl/tb_cycledump.vhd` and `cyc_probe_pkg.vhd`, copied and extended: Mark Watson's terms, in the headers) and the cart model |
| `run_vplayer.py` | build and run (the diag's `cycledump.py`, adapted) |
| `mkvid.py` | the test's `.car` (the picture and the player's window bytes) and the model's `$D5xx` bytes (the player's RAM image, a field's records), from `cplayer.h`, `video.h` and `video.c` |
| `check_video.py` | the trace's checker; `test_check_video.py` its tests |

## The cart model and the start

- `$A000-$BFFF` is the core's own emulated 8K cartridge (type 1): one static picture, the player's window bytes at
  `$BE10` (the display list, `start` and the loader it copies, the header), the same `.car` for both standards
  (one display list, the picture at line 32 on both; nothing is patched).
- `$D5xx` is the model (the core's cartridge types have no such registers): a sim-only hunk (`PATCHES` in
  `run_vplayer.py`) makes the core's CCTL read of the 400/800 answer `vid_d`, which `tb_vplayer.vhd` drives as
  core 1 serves `lp[addr & 0xFF]`: a byte of `cart.txt` (`mkvid.py`: the image's two pages, then a
  field's records for an NTSC ANTIC, 263, and for a PAL one, 313). Page 0 of the image (the sign-in page: WAIT at
  +7, `A8PC` at `$D5FC`) until a write says otherwise. Writes: `$D5F0` (VID_IMG) the image's page in its data's
  bit 0; `$D5F2` (VID_START) this field's record 0, its data's bit 0 (a PAL ANTIC, `VID_M_PAL_ANTIC`) picking
  the PAL field, else NTSC's, as core 0 makes fields of ANTIC's lines (bit 2, an NTSC GTIA, says the hues: the
  records have none); `$D5F4` (VID_FIELD) the next field's record 0 (the same table: one picture). The 6502's
  write to WSYNC (A0-A12 `$140A`, as core 1 matches it) moves to the next record, never past the field's last
  (262 or 312), and on a page of the image nowhere. The first VID_START is taken (the firmware takes it once core
  0 has a field; before that the player reads WAIT and writes VID_START again a field later: not modelled).
- The records are `cvideo.c`'s (record k: PRIOR, COLBK and AUDC1 of line k, AUDC2-4 of line
  k-1, the marker `$A8` at +7; record L: line L-1's AUDC2-4 and the marker) for a made-up field: APAC (PRIOR `$41`,
  `$C1` on the picture's odd lines), not swapped, not the fade's (the marker on every record), silent (AUDC `$10`).
  COLBK is the record's number mod 256 on every line, so the checker knows which record a write is.
- **The start is a diagnostic cartridge entry, not the OS boot.** The `.car`'s `$BFFD` has bit 7 and `$BFFE` points at
  the player's `start`: the 400/800 OS (rev B) enters it 65 cycles after the reset (as the diag's `probecar.py`),
  saving the ~0.2 s boot. The real `start`, loader and `rinit` run, `$D014` read included; only the OS's CARTCS
  path, which the player does not depend on (it writes every chip it uses), is not tested.
- PAL: the status word's NTSC bit is cleared (the core's ANTIC 312 lines, GTIA's PAL register) and the trace header's
  video byte is 1; the checker takes the standard from it. The bit is one for both chips: the core is never a mixed
  machine (those run in `vsim.c` and `video_sim.mjs`), so VID_START's data is `$04` on NTSC and `$01` on PAL.
- A 6502 register (A, X, Y, flags) and NMIST start at 0, as on the FPGA (`ZERO_PATCHES` of the diag's build, always
  on here).
- The fault vector is as wide as the core copy's `rtl/fault_file.vhd` says (224 bits, 320 since the core's 7b55949; all 0 here: no
  fault).

## How it runs

On a scratch copy of the core's tree (`files800.qip`, `rtl`, `sim`, `sys` of `mister-atari800-faults`; the core's
repo is not changed), with the core bench's own `run_core`: GHDL's mcode backend on Windows (`MCODE`, GHDL from the
copy's `sim/ghdl.path`), its LLVM backend on Linux (`NativeLlvm`, the bench servers' through `tests/bench.py ghdl`,
which says `GHDL_BACKEND=llvm`: Debian's `ghdl` takes mcode where both are installed). `--simlib` is Quartus 17.0's `eda/sim_lib` (the core bench's `altera_mf` patches are made on
it). From `tests/ghdl`:

    python run_vplayer.py build --core CORE --simlib C:/intelFPGA_lite/17.0/quartus/eda/sim_lib
    python run_vplayer.py run --core CORE --simlib ... --std ntsc --out OUT_N --cycles 155000 --os ../altirra/roms/osb_ntsc.rom
    python run_vplayer.py run --core CORE --simlib ... --std pal  --out OUT_P --cycles 150000 --os ../altirra/roms/osb_ntsc.rom
    python check_video.py OUT_N/core.trace
    python check_video.py OUT_P/core.trace

(`--os` is a 400/800 OS rev B ROM, 10K; the OS is not run past its cartridge check.) The cycles: the loader (to
clock ~8,400), the player's measure of ANTIC (VCOUNT 130 in line 259-260, then the first value that is neither
130 nor 131: 0 on NTSC in the next frame, 132 on PAL in the same), the resync's wait for the last line's VCOUNT,
so VID_START comes in the second frame on NTSC and in the first on PAL; then 3 whole fields and a part:
155,000 NTSC (87 ms of Atari time), 150,000 PAL (85 ms).

## The runs of 2026-12-29 (v0.4.2.20, the shared player)

On the bench (benchvm, GHDL 5.0.1 LLVM), 12 minutes a run: **both traces PASS**.
VID_START at clock 59,616, data `$04` (PAL 35,448, `$01`); the fields 29,868 (PAL 35,568) apart. Both standards the same: the
WSYNC writes' latest cycle and slack: picture lines 99 (4), the LMS lines 32 and 134 101 (2), as `vplayer`'s; the other blank lines 85
(18), the last four 89 (14), line 0 94 (9). PRIOR lands on 107-112 and COLBK on 111-117 of the line before.

## The runs of 2026-12-19 (v0.3.8, `vplayer.asm`)

On this PC (GHDL 6.0.0 mcode, Windows), the core at its 5ae02ce, the two runs at once: **both traces PASS**.

| | NTSC | PAL |
|---|---|---|
| VID_START | clock 59,616, data `$04` | clock 35,448, data `$01` |
| VID_FIELD | 89,553, 119,421, 149,289: 29,868 apart (262 x 114) | 71,085, 106,653, 142,221: 35,568 apart (312 x 114) |
| WSYNC writes after VID_START | 836 | 1,004 |
| wall time (the reset's 1.06 M clocks: the first 125 s, 123 s) | 483 s | 469 s |

The WSYNC writes, the latest cycle and its slack (103 - it) per kind of line, the same on both standards and in
every field: picture lines 99 (4), **the LMS lines 32 and 134: 101 (2), every field**, the other blank lines 61
(42), the field's last four 96 (7), line 0 86 (17). Lines 32 and 134 are on time on the RTL: ANTIC takes 52 of
their cycles 0-103 (the display list on 1, the LMS address on 6-7, refresh, the 40 playfield bytes on 20-98) where
a picture line gives it 50, and none of 105-113. Every WSYNC ends on cycle 105; PRIOR lands on cycle 107-108 and
COLBK on 111-112 of the line before, every record, as the block player's did. `$D014` reads `$0F` (NTSC) and `$01`
(PAL) (twice: the first is `rinit`'s `STA COLPM0,X` at X = 2, its dummy read). The loader's jump at clock 563 (the
first instruction at `$0100`), no instruction from the cart after it, no 6502 access to the cart in the 3 cycles
after a `$D5xx` or WSYNC write. The checker's controls on the real traces (edited copies, by hand) fail as they
should: the header's standard flipped, VID_START's data `$05`, an opcode fetched from `$D508` after a marker read,
a `$D500` read in the 6502's next cycle after a WSYNC write. The build (mcode): under 1 s.

Before (the block player, v0.3.1-v0.3.7, 2026-12-18): both PASS on this PC as well (493 to 634 s a run), on the
bench's LLVM backend ~9.5 min a run; VID_START at 59,619 NTSC and 35,451 PAL (3 clocks later than now), PRIOR
and COLBK on the same cycles.

## The checker

    python3 check_video.py TRACE     # exit 0, PASS and the run's numbers, or 1 and the failures
    python3 test_check_video.py      # its tests: an ideal trace passes on both standards; broken ones fail

Its assumptions are in its docstring: line starts from the WSYNC releases (cycle 105, antic.vhdl; the core's dump
repeats the halted operand read each cycle), the line number from the VCOUNT reads as the HRM (4.10, "End-of-frame
anomaly") and antic.vhdl have VCOUNT (the step at cycle 111; on the last line's cycle 111 131 or 156, from 112 0; a
read's cycle to within one either way), exactly one numbering fitting them (none: the line count isn't ANTIC's;
more than one: which line is which isn't known, also a failure), every WSYNC written by cycle 103 of its line (the
latest and its slack reported per kind of line: picture, LMS, blank, the field's last four, line 0), the hblank
window 105-113 of line k-1 or 0-20 of line k for record k's PRIOR and COLBK, L records and L WSYNC writes a field,
an instruction fetch from the cart seen as a read of p that the 6502's next cycle follows with a read of p + 1
(the loader's first instruction the first such at `$0100`), the cart (S4, S5, CCTL) untouched by the 6502 in the
3 cycles after its write to `$D5xx` or WSYNC. Its tests: VCOUNT's model against the HRM's numbers, an ideal trace
of each standard made as the player makes it (`start`'s jump, the loader, the measure, the resync, a step a line
with the core's latest WSYNC cycles, the field's end) and its numbers, and that trace broken one way each (the
line count, the blip on the wrong cycle, too few reads to know the lines, VID_START's data of the other standard,
of a mixed machine or v0.3.1's, PRIOR mid-line, a WSYNC on 104, a field too long, a resync, no jump to `$0100`, an
instruction from `$D5xx` or the window, the marker read in core 1's 3 cycles, the picture at 56, a display list
elsewhere, no CCTL, a truncated trace): `run_tests.sh` runs them.
