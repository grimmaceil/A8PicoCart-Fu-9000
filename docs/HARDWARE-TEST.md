# The hardware test

**After a build: only what it changed, and what failed or is in doubt** (its row in
[TEST-LOG.md](TEST-LOG.md) and [HANDOFF.md](HANDOFF.md#to-try-on-the-800-with-v0325) name it). What a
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
| Video | the sample, RESET in it, the button | picture and sound steady; the clip starts again; the menu |
| Consoles | a `.nes`, a `.gb`, an `.a26`, two minutes each; START, SELECT, P, ESC | plays, the keys right, ESC brings the menu |
| The rest | a print to file, the text reader, Remember over a power cycle | as the manual says |

"Memo pad" means the OS found no cartridge at the start: note it apart from a crash in a run.

## After

Plug the cart into the PC (not BOOTSEL) and keep its files: `/TIMING.TXT` (a line a start: version, bus
timing, sample point, the RAM found), `/NESTIME.TXT`, `/GBTIME.TXT`, `/A26TIME.TXT` (the last session's
fields and underruns: 0), and `/VIDTRACE.TXT` if a video or a game hung and the button was pressed.
