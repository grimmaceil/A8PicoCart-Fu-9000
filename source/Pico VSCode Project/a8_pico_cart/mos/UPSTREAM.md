# The SID, SAP and NSF core: whose work it stands on

All of `mos/` goes under the GNU GPL, version 2 or any later version, ASAP's: its text is `LICENSE` (ASAP's `COPYING`).
The interface is `music.h` (`mos_*`).

| Project | Author, as its notice says | Repository, pin | Licence | What is here |
|---|---|---|---|---|
| ASAP | Piotr Fusik, 2010-2026 | https://github.com/pfusik/asap `466f966` | GPL-2.0-or-later | the 6502, POKEY's rules, the Atari's, the trackers' loaders and players |
| cRSID, in Rockbox | Hermit (Mihaly Horvath) | https://github.com/Rockbox/rockbox `a1cae5c`, `lib/rbcodec/codecs/cRSID` | WTFPL; he asks to be named as the original author, and is | the SID's tables, its filter, `$D418`'s samples, what a tune uses of the KERNAL |

Read, or run beside it, nothing of them here:

| Project | Author, licence | Pin | What for |
|---|---|---|---|
| libsidplayfp | its authors, GPL-2.0-or-later | 2.16.1 | the C64's timing, on the PC |
| reSID | Dag Lem, GPL-2.0-or-later | https://github.com/daglem/reSID `ef7873f` | the SID, on the PC |
| Game_Music_Emu | Shay Green and others, LGPL-2.1-or-later | https://github.com/libgme/game-music-emu `579fc3b` | the 2A03, on the PC |
| NESdev Wiki | its authors | https://www.nesdev.org/wiki | facts: the 2A03's periods, lengths, mixes; NSF and NSFe |

## The files

- `mos6502.h`: ASAP's `cpu6502.fu` as its generated `asap.c` has it; memory, events and traps are `mos.c`'s.
- `mos.c`: ours; the POKEY and the Atari in it after `asap.fu` and `pokey.fu`, the SID after cRSID.
- `mos_tab.h`, `mos_wave.c`: tables, each with its origin (cRSID's four waves here every fourth byte, its KERNAL's bytes in `mos.c`).
- `mos_open.c`: ours; the SAP header's rules after `asapinfo.fu`.
- `mos_mod.c`: after `asapinfo.fu`, `asap.fu` (the samples' file) and `asapwriter.fu` (the start code).
- `6502/`: ASAP's sources of the trackers' players, unchanged but for the line ends. `players.h` is made from them by `tools/mkplayers.py` with MADS,
  never edited by hand; `python3 tools/mkplayers.py --check` compares.

## The players in `6502/`

ASAP carries them; they are these people's:

| File | Plays | By |
|---|---|---|
| `cmc.asx` | CMC, CMR, DMC, and CM3 with Henryk Karpowicz's changes | Janusz Pelc, Marcin Lewandowski |
| `cms.asx` | CMS | David Spilka, after CMC's |
| `mpt.asx` | MPT, MPD, MD1, MD2 | Janusz Pelc and Marcin Lewandowski's trackers |
| `tmc.asx`, `tm2.asx` | TMC, TM8; TM2 | the same |
| `rmt.asx` | RMT, four and eight channels | Radek Sterba |
| `dlt.as8` | DLT | Marek Konopka |
| `fc.as8` | FC | disassembled and changed to play a file by Jerzy Kut (Mono / Tristesse) |

## Checked, on the PC, 2026-12-25

- The trackers' files (`tests/music/run_mod6.sh`): ASAP's 15 examples and 48 modules made from them, every song, at 262 and 312 lines: the songs, their
  lengths and 900 fields of sound are bit for bit those of the SAP file ASAP's converter writes. How such a SAP file sounds beside ASAP itself was
  compared in the study only.
- The C64's timing: eight RSIDs, 60 seconds, beside libsidplayfp: every write of a frequency in the same order, the distance between the two
  within 0.9 ms from the first second to the last. No cycles are taken by the VIC's bad lines here: single writes move by some of them.
- Not there: a second and a third SID, an NSF's expansion chips. The 8580's filter is a straight 6 Hz a step (cRSID's), checked against no real one.
