# The GBS core: whose work it stands on

The interface is `music.h` (`gbs_*`). The processor and the four channels are the Game Boy core's, `../gb/peanut_gb.h` and `../gb/gb_apu.c`,
compiled a second time: Peanut-GB by Mahyar Koshkouei (parts of SameBoy by Lior Halphon in it) and minigb_apu by Alex Baines and Mahyar
Koshkouei, out of pico-gameboy by Ilya Maslennikov, all MIT. `../gb/LICENSE` has their notices, `../gb/UPSTREAM.md` the pins and every change.

Read, or run beside it, nothing of them here:

| Project | Author, licence | Pin | What for |
|---|---|---|---|
| Game_Music_Emu | Shay Green and others, LGPL-2.1-or-later | https://github.com/libgme/game-music-emu `579fc3b` | what the registers read, banks past the file; beside it on the PC |
| gbsplay | Tobias Diedrich, Christian Garbs and others, GPL-1.0-or-later | https://github.com/mmitch/gbsplay | facts: the header, the timer's bits (`gbsformat.txt`, `mapper.c`) |

## The files

- `gbs_mem.h`: ours; the machine a tune sees (no LCD, no interrupts), the ROM by pieces of 512 bytes.
- `gbs.c`: ours; the song's start, the field, the mix. The filter's 16 numbers are `../mos/mos_tab.h`'s.
- `gbs_open.c`: ours; the header.

## Checked, on the PC (2026-12-26, `tests/music/run_gbs.sh`)

- Beside Game_Music_Emu, 80 tunes out of free homebrew games: 69 write the same to the sound registers, call by call (527,300 calls, 512,930
  writes), 10 play nothing in either, 1 takes its notes from under its load address, where we have the RSTs' jumps and it has 0. Game_Music_Emu was
  mended for it in two places: it has no DAA, and its RLCA, RLA, RRCA and RRA set Z (the processor clears it). As it is, 14 more differ.
- The tunes are our own rips, not files as people offer them: none of those has been played yet.
- 900 fields on the simulated Pico: at most 2.21 ms on NTSC, 2.62 on PAL (made-up ones 3.90, 4.74); 296 bytes of stack.
