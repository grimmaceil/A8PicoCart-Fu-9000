# Does a game need more RAM than this Atari has? Two ways to know before the start (research, 2026-12-26)

Asked: a check for XEX; does a cartridge matter at all; could the Pico emulate the start and see whether the missing RAM is used. No firmware was changed.

**Recommendation: read the file's load addresses (XEX only). No emulation. A cartridge is safe from 32K on; with 16K a few fail and nothing in the file says so: a line in the manual.**

## What was run

- The load addresses of all 1,285 different XEX on the NAS: 13 % end below 16K, 30 % below 32K, 56 % need 48K, 0.3 % (4) load under the OS (XL/XE).
- 400 of them (picked at random) and 231 cartridge images in an emulated 800 (OS B) with 48K, 32K and 16K, 20 s of game time each (1,200 fields), START, fire and the stick pressed; every
  access to missing RAM logged. "Fails" = the 6502 jams or no picture is like any of the 48K run's. The cart's own 16K (K=48K) was NOT in it: bare machines.
- Judged: 228 XEX and 209 cartridges. Left out: 120 XEX that need BASIC (below), 36 that jam with 48K too, 16 blank or never twice alike, 22 cartridges likewise.

## What each way finds

| 228 XEX | 32K: 134 fail, 94 run | 16K: 196 fail, 32 run |
|---|---|---|
| **file**: a segment below $C000 ends above the RAM | finds 119 (89 %), warns of 28 that run | finds 192 (98 %), warns of 21 that run |
| **emulation**: missing RAM read or run after it was written, or a jam | finds 122 (91 %), warns of 7 that run | finds 186 (95 %), warns of 9 that run |

"That run" = the same picture in the first 20 s; a later level may still need the RAM. So it has to be a warning with "start anyway", never a refusal.

**Cartridges: 209 of 209 run the same with 32K, 207 with 16K** (not Desert Falcon, not Prince of Persia as a MegaCart). **And four more, tried after this count: the CAR versions (type 12) of Kooky Diver, Kooky Klimber, Robot Dungeon 2121 and Sokoban 2021: they copy 16K of
themselves to $4000-$7FFF, run with 32K and jam with 16K.** Such conversions are the case where a cartridge does need RAM. The emulation would warn of 37 that run, nearly all our own diagnostics, which test the RAM.

## What each costs

| | File | Emulation |
|---|---|---|
| Flash | about 0.5 KB, with the menu's line (estimate) | about 25 KB: the 5200 core's 6502 is 22,024 bytes, plus ANTIC's counter, interrupts, keys |
| RAM | none | 63,488 bytes of the arena for a moment (48K, the OS 10K, 4K of marks): fits beside the menu's list; the code as an overlay |
| Time | under 0.003 s (575 segments, the most seen; half the files have 2 or fewer); the preflight reads the file anyway | about 2 s for 20 s of game, 0.7 s for the 6 s in which 95 % of the first uses come; plus 0.08 s to copy the OS |
| Also needs | the RAM's size: the menu's probe has it | the Atari's own OS copied over at the start (nothing copyrighted stored), pressed keys, the machine's real RAM size |

The emulation's time is derived, not measured: the 5200 core's 6502 takes 0.0013 s a field in the mean of 71 games, 0.0019 s in the heaviest (simulated M0+, 250 MHz). To say "fine" it must run to the end, so every start would wait the 2 s.

## Where a warning would ever show

A 16K 400/800, and a 32K one with K off or its right slot in use. With K=48K the cart is the missing $8000-$BFFF; on a 48K machine or an XL/XE nothing is missing. It can't be $4000-$7FFF: no select line there.

## Found on the way: BASIC matters more

120 of the 400 XEX (30 %) call BASIC's ROM: without it they jam at once, with it they run. An XL/XE has it built in; on a 400/800 they fail with any RAM. The file check can't see it.

## One 6502 for all?

NES 36 KB, 2600 33 KB, 5200 22 KB, music 20 KB of flash, each built round its machine's memory map for speed. They share one place in RAM already, so one core would save flash only (tens of KB of 16 MB) and cost speed where there is none to spare. No.

Tools (git-ignored): `.superpowers/ramscan/` (`col.py`, `rs.c`, `batch.sh`, `sc.py`), 23 s for all runs.
