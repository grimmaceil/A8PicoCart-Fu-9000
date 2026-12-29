# The trackers' core: where its code comes from

MOD, MED, S3M, XM and IT by libxmp's player, AHX and Hively by Hively Tracker's,
both over the cart's own mixer. The interface is `music.h` (`trk_*`, `hvl_*`).

| Project | Author, as its notice says | Repository, pin | Licence | What is here |
|---|---|---|---|---|
| libxmp | Claudio Matsuoka and Hipolito Carraro Jr, 1996-2026 | https://github.com/libxmp/libxmp `5c63c2f7` | MIT, `LICENSE` (its `docs/COPYING`) | the player, the scan, the loaders |
| Hively Tracker | Pete Gordon, 2006-2018 | https://github.com/pete-gordon/hivelytracker `f393ca7c` | BSD, 3 clauses, `LICENSE.hively` | the replayer's rows, effects and frames, its filter table |
| itsex.c, in libxmp | Olivier Lapicque; Alice Rowan, 2023-2024 | as libxmp | public domain; MIT | how a packed IT sample is read: `it()` in `trk_mix.c` is written after it |

## The files

**Made by `mk.py` from the two clones, never edited by hand:** `LICENSE`,
`LICENSE.hively`, `xmp.h`, `common.h`, `player.*`, `read_event.c`, `effects.*`,
`virtual.*`, `lfo.*`, `period.*`, `flow.c`, `filter.c`, `med_extras.*`,
`extras.h`, `rng.*`, `scan.c`, `load_helpers.c`, `hvl_core.*`, `hvl_filter.h`,
and in `loaders/` all but the six below. To make them again:
`python3 mk.py LIBXMP HIVELYTRACKER`. Every change is a line in it, and a
replacement that finds more or fewer places than it should stops it.
`tests/music/run_trk.sh` runs it and compares.

**Ours:**

- `trk.c`: the arena, the file, a pattern's rows, the samples, `trk_open`,
  `trk_song`, `trk_play`. In place of `load.c`, `control.c`, `hio.c`,
  `loaders/sample.c`.
- `trk_mix.c`, `trk_loop.S`: the mixer, in place of `mixer.c` and
  `mix_all.c`; packed samples unpacked as they play.
- `hvl.c`: `hvl_open`, `hvl_song`, `hvl_play` around `hvl_core.c`: the file read
  in place, a wave made when a voice needs it, the mixer's loop shared.
- `extras.c`: libxmp's, MED's part alone. `mixer.h`, `hio.h`: in place of
  libxmp's, the calls its player and loaders make.
- `loaders/flt.c`: `flt_load.c` without the analogue sounds, a second file.
- `loaders/row_*.h`: the pattern readers of the five packed formats, from their
  loaders, a row at a time.
- `trk.h`: included before every file (`-include`).

## What `mk.py` changes in libxmp

- The tune stays in flash: a pattern is a place in the file (`trk_event` reads
  its rows as they are played), a sample too. Names, tracker names and module
  types are out, whole.
- `double` is `float`: the RP2040 has it in its ROM.
- Structures: shorts and bytes for ints; key maps and envelopes only where an
  instrument has them.
- Loaders by name, no table of pointers. Module quirks by MD5, Ogg samples,
  samples in other files, MMDC, the Farandole and Paula parts are out.
- What runs every tick has `TRK_RAM`: it goes into the overlay `.ov_trk`.
- E-mail addresses in comments have `at` for the sign
  (`tests/check_private.py`).

In Hively Tracker's: structures without what the original mixer needed, rows and
performance lists read from the file, a jump past the last position ends the
tune as one to it does.

## Not played as libxmp does

One voice, mono: no panning, the left half of a stereo sample. No volume ramps.
MOD's invert loop (EFx) and Startrekker's analogue sounds are silent. Refused:
MED 2 and 3, a MED 4 song without its samples, His Master's Noise and packed modules.

A MED 4's command E (a jump in a synth sound's waveform list) is played, as MED's
own player does (`f_0e` in Teijo Kinnunen's `proplayer.a`, read in
https://github.com/KONEY/octamed_playroutines_amiga; nothing copied); libxmp leaves it
out. A MED 4 sample's loop starts where the file says: libxmp `5c63c2f7` clears
the start's low byte (`med4_load.c` copies a name of 32 bytes and an end into 32).
