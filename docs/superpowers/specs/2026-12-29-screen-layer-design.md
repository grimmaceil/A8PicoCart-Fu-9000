# One screen, sound and input layer; the menu on it; plug-ins: design

2026-12-29. The user: "just push the framebuffers from the pico", the whole menu too; "a shared HAL for audio video on the atari and inputs" for the consoles, videos, the music and
more; "a mixed video and text modes"; the aim is to "shrink and simplify"; consoles perhaps as `.a8p` files on the drive.

## Today

| Part | On the Atari | On the Pico |
|---|---|---|
| Game Boy, 2600, 7800 | `cplayer.asm`, four colours a line | `ns_frame`, `cv` |
| Music | `cplayer.asm`, `MUS=1`: PRIOR, COLBK, AUDC1-4 a line | `ns_frame`, `cv` |
| NES, Master System | `nplayer.asm`, grey, the sticks every line | `ns_frame`, `nes_line` |
| Videos (to v0.4.2.19) | `vplayer.asm`: PRIOR, COLBK, AUDC1-4 a line | `video_run`, a loop of its own |
| 5200 | `a5player.asm`: the Atari's own chips play the game | `game_run` |

So the layer is there for five of seven; the videos do the music's job in code of their own.

## The layer

- **A program fills, the layer shows:** picture lines (`cv_row`), a kind and a colour a line (`cv.col`), a sound level a line (`cv.snd`), then `cv_frame`. It gets the keys (`cv.key`), the
  sticks (`cv.pad`, `cv.raw`) and "leave" back. Nothing else passes: no POKEY, ANTIC or slot in a program.
- **A kind a line,** mixed as one likes: 80 pixels in 16 brightnesses of a hue, 80 in 15 hues, 320 in black and white (text), or 160 in four colours. Text is drawn by the Pico. ANTIC's character
  modes stay out: a text row's first line takes about 40 cycles more, and the sound's writes need them (reckoned, not run).
- **The 6502's side: one source, three line loops,** as the cycles force them: four colours (six writes, no cycle left), grey with the sticks every line, and the mixed one.
- **The 5200 stays as it is:** no picture is pushed there.

## Order

1. **The menu as a program of the layer:** the list, the search, the settings, the text reader. Music goes on in it: a tune's core runs beside the list instead of beside a picture. A tune or a
   `.TXT` opens with the music on; anything else ends it. Its screen saver: a picture at random, silent if nothing plays, and the first key or stick only ends it.
   The old menu stays in the ROM until the new one has run on the user's machines, then goes.
   Begun in v0.4.2.14 (`list.c`): the folder's list and the text reader, opened from the music player. v0.4.2.15: the screen saver, over the old menu (a session
   without a tune, command $0F; the ROM starts again after it and asks where its bar goes).
   Found on the way: a session ends with a restart of the Atari, so a program or cartridge picked in a menu of the layer starts about as much later as a RESET takes (not measured).
2. **Videos on the mixed loop:** done in v0.4.2.20. `vid_main` is a program like the music: a frame of the file to the lines, its sound to `cv.snd`. `vplayer.asm` and the second loop are gone; every
   clip run of the simulator passes, picture and sound to the byte.
3. **Playlists** (`.M3U`): done in v0.4.2.15, from the old menu too (`>`, `<`).
4. **Plug-ins,** if they still pay (below).

## Plug-ins (`.a8p`): the numbers

- The firmware is 813,000 bytes of the 917,000 it may have (the drive's journal starts there). The emulators are about 215,000 of it, the music's cores about 300,000.
- RAM gains nothing: the emulators' fast code is loaded only while one runs already.
- A file on the drive lies in pieces, and code can't run in pieces. So the one in use is copied to a fixed place of about 96,000 bytes in the firmware's area (the largest is 71,000), once a change of
  console; the menu waits for that.
- A plug-in fits one build of the firmware: a new firmware means new files on the drive, and the cart refuses old ones.
- **So:** they save flash that isn't short yet (104,000 bytes left), for a wait and files to keep in step. The layer comes first either way: it is the table of calls a plug-in would use. Decide after step 1,
  with its real size.
