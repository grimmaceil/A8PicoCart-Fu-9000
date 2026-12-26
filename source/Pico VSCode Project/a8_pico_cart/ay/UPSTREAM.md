# The AY-3-8910 and YM2149 cores: whose work they stand on

Two cores share the chip, `../vgm/ay.inc`, and its mix table: `vgm` (VGM, VGZ) and `ay` (YM, VTX, PT3, AY, KSS). The interface is `music.h`
(`vgm_*`, `ay_*`). Both under the MIT License, `LICENSE` in this folder, for what is taken; the Z80's is `../sms/LICENSE`.

| Project | Author | Repository, pin | Licence | What is here |
|---|---|---|---|---|
| AtariAudio | Arnaud Carré | https://github.com/arnaud-carre/AtariAudio `c05942f` | MIT | the YM2149's rules, its three-voice mix recorded from an ST (`../vgm/ay_mix.c`), the YM files' layout and effects (`ay.c`, `ym.c`) |
| pt3player | Volutar, after Sergey Bulba's Z80 player | https://github.com/Volutar/pt3player `aaa5c32` | MIT | Pro Tracker 3 (`pt3.c`): written again, two slips against Bulba's original put right |
| A8Pico-CPM | Juergen Leber | https://github.com/JuergenLeber/A8Pico-CPM `5b93664` | MIT | the Z80, by way of `../sms/sms_z80.c`, which `z80run.c` includes with its own ports |

Read, or run beside it, nothing of them here:

| Project | Author, licence | Pin | What for |
|---|---|---|---|
| Game_Music_Emu | Shay Green and others, LGPL-2.1-or-later | https://github.com/libgme/game-music-emu `579fc3b` | .AY, .KSS: what is written to the chips; how loud the beeper and the SCC are beside the AY |
| libayemu | Alexander Sashnov, GPL-2.0-or-later | https://github.com/asashnov/libayemu `2713758` | VTX: the registers |
| libkss | Mitsutaka Okazaki, ISC | https://github.com/digital-sound-antiques/libkss `f773522` | the KSS format's description |

## The files

- `../vgm/ay.inc`: ours, by events instead of AtariAudio's tick by tick; the same output to the last bit at every tick.
- `../vgm/vgm.c`, `../vgm/vgm_open.c`: ours; the VGM format after https://vgmrips.net/wiki/VGM_Specification.
- `ay.c`: ours; the dumps' frames, timers and effects after AtariAudio's `YmRenderer`.
- `ym.c`, `lh5.h`, `ay_open.c`, `z80run.c` (the Spectrum's, CPC's and MSX's ports, Konami's SCC): ours.
- `pt3.c`: after pt3player.

## Checked, on the PC, 2026-12-26

`tests/music/run_ay.sh` runs all of it again; the tunes are not in the repository.

- VGM: 38 of `tools/sndh2vgz`'s tunes, 3,000 fields each, at a step a chip tick: bit for bit the study's prototype, which was AtariAudio's lines.
- YM: 31 files play. The 27 with a clock of 2 or 1 MHz: bit for bit, as above. The other four (1,773,400 and 1,789,772 Hz) can't be laid beside it that way;
  they agree with it but for its own clock, which is rounded and 5 in a million off.
- VTX: 13 files, whole, bit for bit what their registers give as libayemu unpacks them.
- PT3: 15 files, 21 tunes with the second chip's: 6,000 frames of registers the same as Sergey Bulba's own Z80 player writes, run by Game_Music_Emu.
- AY: that player with those 21 tunes, made into .AY files, and six made-up ones: every write the same as Game_Music_Emu's, 6,000 frames. KSS: six made-up
  ones, the PSG's and the SCC's. No file of either from the world outside has been played; `music.c` has no .KSS therefore.
- Refused by name: YM2, YM4, YM Tracker, Digimix, YM packed by frames, a VGM for other chips, a KSS with a YM2413, an SN76489 or an MSX-AUDIO.
- Not there: a second AY8910 in a VGM, "sinus SID" (no rule is published), a Turbo Sound module with both chips in one pattern list. An MSX's RAM under a
  bank is lost when the bank comes in.
