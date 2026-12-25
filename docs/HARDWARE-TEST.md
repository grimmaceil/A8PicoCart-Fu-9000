# The hardware test

**After a build: only what it changed, and what failed or is in doubt** (its row in
[TEST-LOG.md](TEST-LOG.md) and [HANDOFF.md](HANDOFF.md#to-try-on-the-800) name it). What a
real machine has shown working needs no retest. **The whole list is for a release.** Write down anything
odd, even if a second try passes, and in which order things were started.

The cart's contacts aren't gold: seat it firmly, don't bump it. A bad contact can crash the menu or a
game and look like a timing fault; if something fails, reseat, repeat it once, note both. The right slot
stays empty. Never on USB and in an Atari at the same time.

## The whole list

On the 800, then on the 800XL (not the lines marked 800).

| | Try | Right |
|---|---|---|
| Starts | power on, three times | the menu, the version on top; with 32K, K=48K in inverse (800) |
| | RESET in the menu; the cart's button | the menu comes back (the button on the 800: sometimes only after RESET, a known limit) |
| Cartridges | a game with a CAR header; a `.ROM` or `.BIN` without | the first starts; the second lists types, the right one highlighted |
| | a BIGRAND of `/BIGTEST` (75; on the 800 also 30, 31, 32, 64), ten passes, with K on and off (800) | no ERRORS, WRONG BANK, BAD SUM |
| Bank 3 (800, 32K) | a program that needs 48K | loads and plays |
| Disks | one with two sides or more | loads, the flip works |
| | several disks in the drive list; a write to one | D1: to D4: as listed; the write is there after a power cycle |
| XEX | a small one, one over 128K | both play |
| Tape | a one-part CAS | loads |
| | a CAS in two parts, on the 800 and the 800XL; then the button, 10 s after it loaded | part 1 starts with no key pressed, part 2 follows; the menu |
| Video | the sample, RESET in it, the button | picture and sound steady; the clip starts again; the menu |
| Consoles | a `.nes`, a `.gb`, an `.a26`, a `.sms`, two minutes each; START, SELECT, P, ESC | plays, the keys right, ESC brings the menu |
| The rest | a print to file, the text reader, Remember over a power cycle | as the manual says |

"Memo pad" means the OS found no cartridge at the start: note it apart from a crash in a run.

## Master System games

Two minutes each, ended with ESC. A game is named by its CRC-32, which a zip's listing shows
(`unzip -v`, 7-Zip).

| On | What | Look for |
|---|---|---|
| 800 | B519E833 | a steady picture, its greys, the right edge; the score standing still over the moving picture |
| 800 | 5B3B922C (it has the slowest frame), 66388128 (line interrupts) | no hitch; the split holds still |
| 800 | 0F8287EC (800K) | sprites that vanish or never blink; button 2 by SHIFT and by a Joy2B+ |
| 800 | 29822980 | 224 lines: nothing cut at the top or the bottom |
| 800 | any, then a NES game | as loud as each other |
| 800XL | one of them | the same picture |
| 800 | Super Mario Bros 3, briefly | the NES still plays: its line code has moved |

`/SMSTIME.TXT` has the last game's times alone: read it on the PC after each, or at least after 5B3B922C. Right: `underruns 0`,
a mean of about 5.0 to 6.5 ms and at most about 12.8 (worked out, not measured on an Atari).

## After

Plug the cart into the PC (not BOOTSEL) and keep its files: `/TIMING.TXT` (a line a start: version, bus
timing, sample point, the RAM found), `/NESTIME.TXT`, `/GBTIME.TXT`, `/A26TIME.TXT`, `/SMSTIME.TXT` (the last session's
fields and underruns: 0), and `/VIDTRACE.TXT` if a video or a game hung and the button was pressed. A tape that doesn't start: a minute's
wait, the cart's button, five seconds, then the power switch; `/TAPE.TXT` has a line.
