# Master System sessions: design

2026-12-24. The plan: [../plans/2026-12-23-sms.md](../plans/2026-12-23-sms.md). The studies behind it (git-ignored):
`S/research-{core,machine,ours}.md`, `S` = `.superpowers/sdd/2026-12-23-sms`; the prototype that measured this design: `S/tmp/design`.
Labels: **MEASURED** (run; by what), **READ** (in the source named), **INFERRED** (counted or reasoned, not run).
`FW` = `source/Pico VSCode Project/a8_pico_cart`. Games are named by CRC-32.

The user: "start work on the sega master system. It should be similar to the nes, i don't think it needs overscan as it has a few less lines but
linear blending. grey of course." And a zoom "where the horizontal res is matched 2 to 1", for the NES and this.

## 1. In short

- `.SMS` files start from the menu as `.NES` files do. ESC quits, P pauses. Two pads.
- **The picture is the NES's, unchanged**: HIP, 16 greys, 256 pixels blended by `nes_pack`, a new picture every second field, the same 6502 player.
  All 192 lines show, black above and below: no overscan setting.
- **The core is our own**: a Z80 in the shape of A8Pico-CPM's (MIT), our VDP, PSG and mappers. The game is read in place from flash.
- **It fits.** Time: mean 4.5 to 5.9 ms a field, slowest 11.7, of 16.7 (MEASURED, simulated Pico, 24 games); about 0.6 more on the cart (section 3). RAM: a set of its own in the games' slot.
- **It plays the user's folder.** Of its 334 different images the prototype shows pictures for 332 (MEASURED on the PC, made-up button presses, more than three greys
  within 1,200 or 2,400 frames; 112 looked at by eye, small). The other two: section 9. Playing them through is not tested.
- **Nothing here has run on an Atari.**

## 2. The core

| Part | Choice | Why |
|---|---|---|
| Z80 | A8Pico-CPM's `engine/z80.c` (Juergen Leber, MIT, `5b93664`) as the model: a jump table of labels, PC, clocks, A and F in locals, flag tables | The fastest of those measured, and a licence we can ship. MEASURED: zexdoc 67 of 67 on the file as shipped, 12 s on the PC |
| Memory read | `map[a >> 9][a]`: 129 pointers to 512-byte pieces, each less its address | The file's sectors are scattered in flash. One load more than a flat array, no call |
| Memory write, ports | a call | Rarer, and mappers live there |
| VDP | a line at a time: a tile's four bytes to eight nibbles through a 2K table, then 8 greys | PiSMS's idea (Ivan Vettori, GPL-3.0), own code |
| Greys | at the CRAM write: `round(5 x (0.299 R + 0.587 G + 0.114 B))`, R, G, B 0-3, a 64-byte table | Nothing a pixel |

Refused: SMS Plus's Z80 (non-commercial), Genesis Plus GX (non-commercial), smsplus-gx (GPL-2 only).

**A line, in this order** (READ: MacDonald's display timing, SMS Power 8161; MAME `315_5124.cpp`; Gearsystem `src/Video.cpp`). 262 lines of 228 clocks:

1. Line 0 latches Y scroll and the height: 224 lines only with R0 bit 1 and R1 bit 4 set and R1 bit 3 clear (3 games: 29822980, A577CE46, B9664AE1).
2. Lines 0 to 192 (224) step the line counter; below 0 it reloads from R10 and asks for a line interrupt. The other lines reload it.
3. Line 193 (225) sets the frame flag, and with it the frame interrupt.
4. A picture line is drawn, then the Z80 runs. So a line interrupt's writes show from the next line, as on the machine.
5. The line's sound.

**The interrupt is a level**, tested before the Z80 runs, after EI, and after a write to R0 or R1. EI and OUT end the run early only when an interrupt
waits: no other instruction pays. A status read whose instruction ends past the frame event returns the flag and clears it, so no interrupt follows
(A8061AEF hangs without this, MEASURED).

**Sprites are looked at in every frame, the background only in a drawn one.** Overflow and collision are read by games whether we show the frame or not.

**The start state is the 1.3 and 2.0 BIOS's** (READ, their sources, https://github.com/maxim-zhao/smsbioses): SP $DFF0, IM 1, RAM 0 but
$C000 = $AB, R0-R10 = 36 A0 FF FF FF FF FB 00 00 00 FF: their register table. (They start the game with the display on, $E0; our VRAM is empty, so it shows the same black, INFERRED.) The
line counter starts at 255 too: at 0 it asks for an interrupt no BIOS leaves behind. R1 = $80, the 1.0 BIOS's and Gearsystem's, has the frame interrupt off and
would trade one dark game for another: D9096263 for 78BBB2EC (MEASURED, 333 games). $A0 stays.

**Mappers**, never refused by header or checksum (4 games on Codemasters' and 1 on 4PAK's: MEASURED, survey):

1. Codemasters: the words at $7FE6 and $7FE8 add up to 0 (mod 65,536), the first not 0. Writes to $0000, $4000, $8000; banks 0, 1, 0 at the start.
2. 4PAK: over 512K and no `TMR SEGA` at $7FF0 (A67F2A5C, the folder's only one). Writes to $3FFE, $7FFF, $BFFF; banks 0, 1, 2 at the start. The third
   slot shows its own number plus the first's bits 4 and 5, so **a write to $3FFE moves the third too** (READ, MAME `rom.cpp`, Gearsystem).
3. All else: Sega's. $FFFC-$FFFF, the first 1K fixed (in 1 and 2 it is not).

Cartridge RAM is one 16K bank. Eleven games have it; ten turned it on and none picked the second bank (MEASURED, survey, 3,600 frames).
A size that is no power of two (48K, 800K) repeats its sectors in the list, once, at the start.

**Sound.** The PSG's four channels as time high within the line, 57 ticks in 4 lines: 14, 14, 14, 15 (14 alone is 30 cents flat, INFERRED). Full volume is
2,048 a channel, 2 dB a step, through `nes_level` as it is. MEASURED: 0.06% of samples cut at the top on average, over 1% in 4 games, 3.4% at most
(62F0C23D).
No FM chip: port $F2 answers $FF and games use the PSG (READ, SMS Power).

## 3. Time

MEASURED: the prototype with `nes_pack` and `vid_build_field`, all in RAM, rp2040js at 250 MHz with the board's flash cache at 62.5 MHz; the core
study's 24 games, 600 frames each.

| | mean of a game | slowest frame |
|---|---|---|
| ms a field | 4.45 to 5.87 | 11.71 (5B3B922C) |
| x 1.10, for what the simulator lacks | 4.89 to 6.45 | 12.88 |
| the gate (as the Game Boy's) | 15.0 at most | no late field: **0 in 24 games** |

Where it goes, B519E833, a mean field: `nes_pack` 1.42, background 1.29, Z80 1.19, sprites 0.88, sound 0.36, the line loop 0.29.
**What the simulator lacks is core 1.** It runs from RAM too and wins every clash at the four banks: core 0 makes 0.57 accesses a clock (MEASURED, four of the
games), core 1 about 0.5, so 7% more time (INFERRED). It reads no flash: the cache is core 0's alone. Then about 0.25 ms a field for the stick's interrupt, one a
line, `nes_mark` and `nes_frame`'s own work (INFERRED, instructions counted). Together 1.12 on a mean, 1.09 on the slowest: 1.10 is fair, with nothing to spare in it.
**Expected on the 800: means 5.0 to 6.5, slowest 12.8.** Not measured there. The sprites of the undrawn frames are in all these numbers.

Beside it on the user's 800: NES mean 10.8, most 16.7, no underrun. So there is room for the zoom.

## 4. RAM

**The slot.** The core is 30,420 bytes, code and tables; `.ov_nes` has 24,832 free. So it gets its own set, `.ov_sms`. But it calls the NES's
line, sound and clock functions, and sets of one slot may not call each other. **So those five move to a small set in front of the slot, `.ov_hip`**,
loaded for either machine: `nes_line*`, `nes_pack*`, `nes_sound`, `nes_mark`, `nes_level`. Their code doesn't change.

| Set | bytes | left in RAM |
|---|---|---|
| `.ov_hip` | 520 | |
| `.ov_nes` | 11,528 (12,048 before) | |
| `.ov_gb` | 21,704 | 14,656 |
| `.ov_vcs` | 33,148 | 3,212 (3,732 before) |
| **`.ov_sms`** | **30,420** | **5,940** |

MEASURED on a scratch build of v0.3.26 with the prototype linked in: no warning; all 34 pinned functions `same`; `nes_line`, `nes_sound`, `nes_mark` have one caller more;
`ram_only` and `stack_room` pass; the firmware ends at $1005D8DC, 640K below Remember's sectors.

**The arena.** The NES's row, not the Game Boy's: HIP needs all four windows and four bottoms.

| What | From | To |
|---|---|---|
| State: VRAM 16K, RAM 8K, read map, line, registers: 25,768 (MEASURED) of 27,440 | 44,352 | 70,120 |
| Four bottoms | 88,372 | 97,876 |
| Sector list, 2,049 entries; 1 MB needs 2,048 | 97,876 | 101,974 |
| Cartridge RAM, 16K | 101,976 | 118,360 |

It ends 6,244 below the menu's work area. Nothing pinned moves. The core's only variable outside is a pointer.

## 5. The picture

- One call a line: **`nes_line(y + 24, px)`**, `px` 256 `uint16_t`, 4-aligned, the grey 0-15 in bits 0-3; bits 4-15 are the core's (`nes_pack` masks them). 224-line games: `y + 8`.
- Every second frame is drawn, strictly: `ns_line` has no wait and relies on it (READ, `session.h`), and HIP's two fields must be one picture.
- Rows 24-215 on the NES's own display lists, NTSC and PAL. An undrawn row is black.
- `nes_pack` shows columns 8 to 249, so about 6 columns at the right are lost (INFERRED). 275 games blank the left 8 themselves.
- **The zoom** is the `zoom` branch's: columns 48-207, two to a GTIA pixel, key Z. When it is merged the core's one call becomes
  `if (nes_aspect) nes_line2(y, px); else nes_line(y, px);` (`stack_room.sh` follows no pointer); `.ov_hip`'s patterns take `nes_line2` and `nes_pack2` by themselves. So every one of the 256
  columns must be right, the blanked 8 included. That branch measured less shimmer at an even number of columns a picture, more at an odd one.

## 6. Pads

| Atari | Master System |
|---|---|
| Stick, fire | pad, button 1 (START in most games) |
| SHIFT, or a Joy2B+'s button 2 | button 2 |
| START | PAUSE: an NMI at line 261, once a press, pad 1's |
| SELECT | RESET, port $DD bit 4: the few games that read it start over |

`vpad.c` stays: its byte (A B Select Start Up Down Left Right from bit 0) with its halves swapped is the port's order. $3F's output levels are mixed in, as an export
console; that is how games tell the region.

## 7. The session

Extension `SMS`; a file of another name by `TMR SEGA` at $7FF0. `/SMSTIME.TXT`. Refused, 31 characters at most: "SMS: over 1 MB", "SMS: not a cartridge's size" (no multiple of 8K).
`session.h`, `nplayer.asm`, `vpad.c` and the menu's ROM don't change.

## 8. Where the studies disagreed

| Question | Decided | By |
|---|---|---|
| The core in `.ov_nes`, or a copy of `nes_pack` in a set of its own | `.ov_hip` + `.ov_sms` | the core is 5.6K too big for the first; linked (section 4) |
| Sector list in the fourth window | the NES's place | HIP uses that window |
| Four or three 224-line games | three | E4163163 sets R1 bit 3 without R0 bit 1: 192 lines |
| 69EFD483 needs a TMS mode | no | mode 4 on every line in the survey; its picture is right in the prototype |
| D9096263 dark in one study, 78BBB2EC playing in the other | plays; doesn't | R1 was $80 in the first's bench; the second's Z80 let one instruction through after EI, RETI |

## 9. Not supported

- **Two games show nothing**: 2D48C1D3 (measures the frame, stops at 262 lines on purpose), 78BBB2EC (never answers the interrupt the BIOS leaves on).
- **The TMS9918's modes**: a black picture. 184C23B7, and one of A67F2A5C's four games.
- **PAL-made games**, 158 of the folder, run 20% fast, as on an American console. On a PAL Atari all run at 50 frames a second.
- **Battery saves**, 8 games: progress is lost at ESC, as on the NES. FM sound. Light gun, paddle, sports pad: 15 games. The 3-D glasses: one eye only, 7 games (INFERRED).
- Changes inside a line. Samples played through the volume registers: one level a line.
- A sprite that blinks every second frame is always or never seen, as on the NES (INFERRED).
- Game Gear, SG-1000, Korean mappers (none in the folder).

## 10. Credits, each with its link in the file's head, `UPSTREAM.md`, `NOTICE`, README and the manual

| Project | Author, licence | Repository, pin | What is used |
|---|---|---|---|
| A8Pico-CPM | Juergen Leber, 2026, MIT | https://github.com/JuergenLeber/A8Pico-CPM `5b93664` | the Z80's shape; notice kept |
| PiSMS | Ivan Vettori, GPL-3.0 | https://github.com/ivanvddr/PiSMS `e4e6f8a` | the tile table's idea |
| Gearsystem | Ignacio Sanchez, GPL-3.0-or-later | https://github.com/drhelius/Gearsystem `113f02e` | read: the order of a line, RESET, PAUSE |
| MAME | its developers, BSD-3 | https://github.com/mamedev/mame | read: VDP, mappers |
| TotalSMS | ITotalJustice, MIT | https://github.com/ITotalJustice/TotalSMS `05bbb8b` | a check of behaviour |
| z80 | Nicolas Allemand (superzazu), MIT | https://github.com/superzazu/z80 `d64fe10` | zexdoc and zexall came with it; tests only |
| smsbioses; SMS Power! | Maxim; its authors | https://github.com/maxim-zhao/smsbioses `c273af6`, https://www.smspower.org/Development/ | facts: the start state, the PSG, headers, mappers |
| VDP document, display timing | Charles MacDonald (asks for credit) | https://www.smspower.org/forums/8161-SMSDisplayTiming | facts |

`sms_z80.c` is MIT with Leber's notice. `sms_core.c` is GPL-3.0, as the 2600's core: written after reading PiSMS and Gearsystem.

## 11. What only the user's machines can say

1. The picture stands still and looks like the NES's: greys, shape, the right edge.
2. 0 underruns in two minutes in `/SMSTIME.TXT`; its mean beside the 5.0 to 6.5 of section 3.
3. Split screens (a fixed score over a moving picture) hold still.
4. Sprites that vanish or never blink.
5. Loudness beside a NES game's.
