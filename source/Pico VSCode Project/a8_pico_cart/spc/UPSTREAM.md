# The SPC core: whose work it stands on

`spc/` goes under the GNU Lesser General Public License, version 2.1 or any later version, snes_spc's: its text is `LICENSE`.
The interface is `music.h` (`spc_*`).

| Project | Author, as its notice says | Repository, pin | Licence | What is here |
|---|---|---|---|---|
| snes_spc 0.9.0 | Shay Green, 2004-2007 | https://github.com/blarggs-audio-libraries/snes_spc `ec8ee2b` | LGPL-2.1-or-later | the SPC700, the timers, the DSP's rules, its tables, the clocks at which it looks at its registers |
| Game_Music_Emu | Shay Green and others | https://github.com/libgme/game-music-emu `579fc3b`, `Spc_Emu.cpp` | LGPL-2.1-or-later | how the two forms of an SPC file's text are told apart |

## The files, and what is changed

- `spc700.h`: `snes_spc/SPC_CPU.h`, the same instructions with the same clocks, in fewer lines. Addresses, the program counter and the stack
  are cut to 16 and 8 bits where they are used: upstream fills the memory behind the 64K with STOPs and lets X (after `(X)+`), the stack and
  code at the end run over.
- `spc.c`: `SNES_SPC.cpp` (registers, timers) and `fast_dsp/SPC_DSP.cpp`. The order of work is ours: a voice makes up to 64 samples in a row, its
  envelope is looked at only where its counter fires, then the echo. The rounding, the 16-bit wraps and where a sum is held at 16 bits are those
  of `snes_spc/SPC_DSP.cpp`, the accurate one. Left and right are summed at the end; a pair of volumes with two signs is turned back before, as
  upstream's `disable_surround` does, there for the voices and here for the echo's and the master's volume too. The filter to the Atari's
  15.7 kHz is ours.
- `spc_open.c`: `SNES_SPC_misc.cpp`'s `load_spc`, `reset_time_regs` and `clear_echo`; the text after Game_Music_Emu.
- `spc_tab.h`: the DSP's Gauss table (its halves interleaved), the counter's periods in `spc.c`, the clocks of the registers and instructions:
  upstream's numbers. The filter's: ours.
- Not there: the console's ROM (`$F1` bit 7: a tune's own player is in the RAM), voices muted, the tempo, saved states, the tag behind the
  64K ("xid6").
- One known difference: GAIN's bent line steps by 8 or by 32 once, near its bend, where the hardware does the other of the two.

## Checked, on the PC (`tests/music/run_spc.sh`)

The processor beside upstream's on machines of random bytes: memory and registers the same after three fields. The sound beside the accurate DSP,
on files made up by `tests/music/mkspc.py` and on seven real tunes (not in the repository): every field's level within 0.5 dB.
