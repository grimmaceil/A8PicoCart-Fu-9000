# The MP3 core: whose work it stands on

`mp3/` goes under CC0 1.0, minimp3's: its text is `LICENSE`. The interface is `music.h` (`mp3_*`).

| Project | Author, as its repository says | Repository, pin | Licence | What is here |
|---|---|---|---|---|
| minimp3 | lieff and others | https://github.com/lieff/minimp3 `43ca0d8` | CC0-1.0 | MPEG 1, 2 and 2.5 Layer III: the rules, most tables |

## The files, and what is changed

- `mp3.c`: upstream's float decoder written anew in whole numbers for the Cortex-M0+: 32-bit products only. One channel, and only the lines
  under 7.7 kHz: left and right are added as lines, a middle and side frame's side is passed over, the synthesis makes every second output from
  44.1 kHz on. The two transforms are plain sums of products where upstream has fast ones. The Huffman walk, the scale factors' lengths, the
  intensity and the mixed blocks' rules are upstream's. The way back into step after a gap and the filter to the Atari's 15.7 kHz are ours.
- `mp3_open.c`: ours (ID3v1, ID3v2.2 to 2.4, one rate or many).
- `mp3_tab.h`: upstream's scale factor bands, their parts, the Huffman tables and the synthesis window (taken from its output, in another order);
  the cosines, the block windows, the powers and the filter are worked out, rounded to whole numbers.
- Not there: Layer I and II, free format, the right channel by itself, a frame's checksum (passed over, as upstream does), the length and the seek
  table in a Xing, Info or VBRI header: a tune plays until its last frame has.

## Checked, on the PC (`tests/music/run_mp3.sh`)

Beside upstream's own float output, low-passed where the lines end here, made mono and brought to the Atari's rate: upstream's Layer III vectors,
files of thrown contents by `tests/music/mkmp3.py`, and LAME's. The difference stays 60 dB under a full sine in every 65 ms, but for two things not
counted: a band of the synthesis (1/64 of the rate: 689 Hz at 44.1 kHz) to both sides of the cut, where leaving out lines is not what a filter does,
and places where upstream's own output goes over twice full scale, which is held here.
