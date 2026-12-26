# The core `vgm`: whose work it stands on

VGM and VGZ, for three chips: the AY-3-8910 or YM2149 (`ay.inc`, `ay_mix.c`: see `../ay/UPSTREAM.md`), the Mega Drive's YM2612 (`fm.c`) and the SN76489 of
the Master System and the Mega Drive. The interface is `music.h` (`vgm_*`).

| Project | Author | Repository, pin | Licence | What is here |
|---|---|---|---|---|
| MAME, `fm.cpp`, as libvgm carries it (`emu/cores/fmopn.c`) | Jarek Burczynski, Tatsuyuki Satoh | https://github.com/ValleyBell/libvgm `faa326b` | GPL-2.0-or-later | what a YM2612 does sample for sample; the envelopes' increments. `fm.c` was written after reading it, so it is under GPL version 3 (the text: `../vcs/LICENSE`) |

Read, or run beside it, nothing of them here:

| Project | Author, licence | Pin | What for |
|---|---|---|---|
| Nuked-OPN2 | Alexey Khokholov, LGPL-2.1-or-later | https://github.com/nukeykt/Nuked-OPN2 `335747d` | the YM3438 from its die: the detune's steps, the count that goes from 4,095 to 1, where a phase's step is cut to a whole |
| libvgm | Valley Bell and others, by file | as above | the player beside ours: `vgm2wav` with the YM2612 and the SN76489; how loud the two are together |

Genesis Plus GX, whose licence forbids commercial use: nothing of it, no line and no table. libvgm's `fmopn.c` names it for fixes its author, Eke-Eke, gave to
that file; the file as a whole is marked GPL-2.0+. The three points where `fm.c` leaves it are the chip's own, by its die (above).

## The files

- `fm.c`: ours: an operator at a time over up to 48 samples, a channel only as far as a write to it asks.
- `fmtab.h`: made by `tools/mkfmtab.py`, which says where each formula comes from: the sine's and the exponent's ROM as Matthew Gambrell and Olli Niemitalo
  read them from a die (OPLx decapsulated, 2008), the detune from the YM3438's, the envelopes' increments by MAME's rule.
- `vgm.c`, `vgm_open.c`: ours; the format after https://vgmrips.net/wiki/VGM_Specification. The SN76489's rules are `../sms/sms_core.c`'s.
- `ay.inc`, `ay_mix.c`: `../ay/UPSTREAM.md`.

## Checked, on the PC, 2026-12-26

`tests/music/run_ay.sh` runs all of it again; the tunes are not in the repository.

- The tables: a level for each of 1,024 phases at each of 1,024 attenuations, the same as MAME's.
- The FM, sample for sample: 106,680 of the study's made-up tune, twice, all eight algorithms; and 9.6 million of writes by chance to every register but the
  SSG-EG's, against MAME's with those three points put right, 304,235 channels' samples over their 14 bits among them. None differs.
- Whole files against libvgm, by the spectra of each quarter second (1: the same) and by loudness: 13 made-up ones, .949 at the least, most over .99. One
  Mega Drive tune, 89.6 s: .977 in the mean with its drums and .966 without, .833 at the least, single quarter seconds up to 4.4 dB off. Its FM alone is .995
  at the least and within 0.05 dB up to 44.8 s, where its SSG-EG begins. The rest is
  the PSG: libvgm swings it to both sides, ours goes from 0 up (`sms_core.c`), so a step in volume is heard here and not there; and the phases of voices in
  unison, which are not the same in the two.
- No tune of a Master System was at hand: the SN76489 alone was heard by made-up files only.
- Not there: the envelopes' SSG-EG shapes (that tune has them on two operators from 44.8 s on: its channels 3 and 4 are up to 3 dB too soft or
  too loud there), CSM, the two sides, the step the YM2612's DAC has at zero. The samples in a `.VGZ` don't fit the RAM: it is refused, unpacked it plays.
