# Clearer sound, a sharper NES picture: the design (test build v0.4.2.2)

2026-12-28. The user: "Can you do anything to make the music player and console sound clearer. Increase the sample rate or run a filter
on it?", "The nes specifically we made", "is there a sharper linear blend for the greyscale 256 to 160 pixels grey?". Two studies measured
what limits both (`.superpowers/sound-study/REPORT.md`, `.superpowers/picture-study/REPORT.md` with `compare.png`: git-ignored, on this PC);
shown the ranking and the sheet, the user said: **"Yes build it."** Built, and heard on a TV: "nes sounds better"; `X` stays; `H` "sounds no different" and went in v0.4.2.4. Calls of the session are marked **(call)**.

## Why, in numbers

Sound, the wanted signal over everything else in 200-5,000 Hz, higher is clearer:

| Cause | Today | Mended |
|---|---|---|
| POKEY's four volumes don't add evenly (four documented curves agree: Altirra's manual E.2, ASAP, atari800, PokeyMAX): the cart's rest, total 30, is already about 80 % of the pin's swing | six NES games 5.5-17 dB, 34 tunes 8.7-11.4 | 19-25, 20.5-21.1 (an even chip: 25-29) |
| The NES core reads each voice at one instant a scan line | false tones 17 dB under the note (worst 10) | 33 dB under |
| `nes_level`'s 39 Hz high-pass lets the sample channel's offsets push the music against the cap | SMB3 13.4 dB, Contra 12.8 | 20.5, 16.6 at 156 Hz; less bass |
| NES notes are sharp: 3 to 21 cents from A3 to A5, up to 58 above | | right |

Picture: each field today is the mean of the 3 NES pixels under its 2 colour clocks; "e" samples one clock's width at the pixel's middle:
edges kept 0.49 -> 0.59, no overshoot, 73 cycles a byte pair for 91; flicker between the fields 0.89 -> 1.28.

## What is built

1. **The level table** in `vid_audio_voices` (61 bytes): a level 0-60 becomes the total whose documented voltage is nearest the even step.
   For everything that plays levels: NES, Game Boy, Master System, the music player, videos. The 2600 (tones) is not touched. Built in.
2. **The NES voices' mean over the scan line**, from the phase, no stepping, for pulse, triangle and noise (the noise is 11.6 dB too
   loud at period 8 and silent at 4 today: the mean puts that right too). `InfoNES_pAPU.cpp`, RAM code of every scan line. Built in.
3. **The NES pitch**: the period as NESdev gives it, one line. Built in.
4. **The high-pass** in `nes_level`: 39 Hz, and 156 Hz **on a key** (`H`), to judge by ear: bass against room.
5. **Picture "e" on a key** (`X`): A = (p0 + 4 p1 + p2 + 3) / 6, B's code = (p2 + p3 + 2) >> 2; today's view is what a game starts in.
   Where the Master System uses the same packer, the key works there too (one engine).
6. **USB serial `F`**: its second half tests the flash at the cartridges' real clock, 214.3 / 107.1, not 125 MHz.

`H` and `X` are the test build's; if either is taken in a session, the nearest free letter. They are not in the manual until the user
has chosen: a release has one path.

## Not built, and why

A second level a scan line (the 6502's fullest line has 2 cycles free in `cplayer`, 12 in `nplayer`: four more writes need 32); finer
oversampling than the mean (its gain lies under the 61 levels' rounding); dither and error feedback (4.4 and 3 dB worse); the speech
compressor and treble lift of the diag project's `mkhello.py` (no gain on game sound); picture ways a, b, f (faint stems, overshoot,
65 cycles more).

## What must hold

- No cycle more in core 1's loops: `engine_identity` on the 36 names, `critical_path` unchanged. Nothing changes on the 6502 side.
- 0 underruns: the NES's speed gate with the mean in (the study counted +0.06 ms a frame; built and measured it is +0.34, 0.49 at worst: SMB3 9.17 -> 9.33 ms a frame, 9.8 ms spare in a frame pair).
- Each change has a test that fails without it: the table against the documented curve (even steps within a level); the mean against
  a voice stepped 64 times a line; the pitch against NESdev's formula over the notes; "e" byte for byte against the study's model on
  random lines; the keys by the session's test.
- The gates, the unit suites, `sim` and `video` on the one UF2.

## Only the machines can show

Whether the user's POKEYs follow the curve (the table sounds clearer, or wrong: then it goes); how the flicker of "e" looks on their
screen; bass against room at 156 Hz. Cart 3 keeps v0.4.2 as the sound and picture of before.
