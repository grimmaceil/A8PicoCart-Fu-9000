# Music: controls, equalizer, filters, screen saver: design

2026-12-29. The user, after v0.4.2.12: the sound is a good baseline and stays; "build new controls": an equalizer, a way to advance and rewind, high and low pass, a menu worked with
up/down and left/right, a screen saver after 10 s, a slow roll after 10 minutes, the border always black, a more colourful scope without its tick marks (phosphor burn-in).

## What it does

| Part | Rule |
|---|---|
| Panel | Seven lines of text under a picture of 128 lines: the file's name (a long one scrolls), title, author, kind and time, and the controls. Up/down picks a control (inverse), left/right changes it: stick or cursor keys, CTRL or not |
| Controls | Track (the folder's files), Time (10 s a step, held: on and on), Loop, Tune (the file's, where it has more than one), Phosphor saver, EQ (off, on), High pass, Low pass, Picture, Colors |
| Loop | On: a tune's end changes nothing, and one that falls silent starts again. Off: the file's next tune, then the folder's, as before |
| Fire (SPACE, RETURN) | On EQ: its sliders. Else: the next picture |
| EQ | 7 bands, 62 Hz to 4 kHz, 12 dB up and down in steps of 2, over the dimmed spectrum with its peaks. Left/right the band, up/down its level, fire or ESC back |
| Screen saver | 10 s after the last control: no text, the picture on all 192 lines. Fire: the next picture, still the saver. Anything else, ESC too: awake, and nothing more |
| Roll | 10 minutes into the saver: the whole picture a line up every half second, round and round |
| Pictures | 13; the panel names them. A line's kind is its own: hues, brightnesses or 320-pixel text |
| Pause (P) | Silence; the pictures go on, so does the saver |
| Phosphor saver | Off: no roll. Kept with the power off (the user: "save state only" for it); since v0.4.2.23 all the settings are, in `/SETTINGS.SAV`. Before: `/PLAYER.SAV`, one byte, by the consoles' `save_open` and `save_close`, so written at the session's end |
| Kept | EQ, high and low pass: for all tunes, until the power goes |

## How

- **The sound:** `mus_level` takes the filters between its high-pass at 10 Hz and its gain. All of them are one kind, Andrew Simper's state variable filter (trapezoidal, stable to the end of the
  band, quiet at 62 Hz in 32-bit integers), with other factors. **All off or flat: not run, the levels are today's to the bit.**
- **POKEY's own filters are of no use:** AUDCTL's two high-passes work on a channel's tone before its volume; AUDC's volume-only bit goes past them (HRM), and volume only is all the cart plays.
- **Time:** `mu.skip`: a core lets its outputs pass without making the sound. Back is the tune from its start, on is two seconds of it a field shown; the last second is made whole and not
  heard, so that voices stand right. Snapshots have no room (a SID's machine is 64K).
- **The pictures** draw `mu.rows` lines, 128 or 192. The roll turns the finished buffer.
- **ESC and P** are the player's own in a tune (`cv.own`): the session's pause would leave one picture standing.

## Approaches left

A tone control of two knobs (simpler, but the user asked for an equalizer); the panel laid over a picture of 192 lines (hides the feet of the bars and the bat); an old tune's state kept every 30 s (no room).

Asked for since (the menu with the music on, playlists, a shared layer): [the screen layer](2026-12-29-screen-layer-design.md).
