# The consoles' on-screen menu, their sound, the memory card

The user, 2026-12-29: "we do want to support memory cards, add osd controls for it, use text only mode across the middle of the screen with a
display list to simplify, color and grey"; "Sound would also be part of consoles, it could then save state for all the settings".

## The menu

- **`M` opens it,** in the game or in a pause; `P` pauses and leaves the game's picture up (the user, 2026-12-30: "Pause should pause and leave the game up with 'p' use 'm' for your menu"). Stick or arrow keys: up, down choose, left, right change; fire: the next value. `M`, `P`, or fire on "Go on" (as it is let go: the game mustn't
  get the press): the game goes on. `ESC` ends the game, as before.
  Every key of today stays; menu and key change the same value.
- **The band:** every line at once, nine scan lines each (the user, 2026-12-30: "Show the whole osd at once don't scroll it"): the NES's 20 lines are 180, the Game Boy's 16 its 1:1 picture's 144. 20 letters a line (the 8 x 8 letters, a pixel a colour clock: the Atari's GRAPHICS 1 look), white on black, the line in hand inverse, in
  the middle of the screen. Real ANTIC text lines have no place: a bad line's DMA (some 89 cycles) is more than the players' loops leave.
- **One way to draw it, mode E's codes 0 and 3,** COLBK and COLPF2:
  - Game Boy, 2600 (colour player): into the paused picture's own rows, whose list is mode E already; the rest of the picture stays. No list change.
  - NES, Master System (grey, HIP): the pair of buffers not shown, one list (blank, mode E rows, blank), PRIOR 0 for those fields; the rest is black (PRIOR
    is once a field there). COLPF2 is GTIA 10's 12, COLBK 0: set for good by nplayer. At the end the picture shows for two fields before the game goes on: only
    then is core 1 past the menu's pair, and its lists are the picture's again.
  - 5200, 7800 (the Atari's own chips): a field of its own (`fields_menu`), the same rows by a list in the window, every register that shows or sounds set, then the inputs' reads. It is
    shown again and again; the game's next field asks for every register.
- **Its state is the pause loop's own** (session.h, on the stack): the RAM is full. Items are a table in flash: a name, the setting's place, its range,
  its words. Code: `osd.c`, flash, core 0; nothing of a game's frame touched.

## The settings: one block, one file

`set` (RAM, outlives a session): the music's (`mus_set`) and the consoles' (view, sharp, Game Boy size and brightness, 7800 grey).
`/SETTINGS.SAV`, read when a session opens, written at its end if it differs. It takes `/PLAYER.SAV`'s place (never released). A 2600's switches
and what is in a port are the game's, not kept.

## The sound: NES, Master System, Game Boy

The music's filters (equalizer, high pass, low pass: `cvideo.c`'s `tone_*`), the same settings. The cores keep a frame's lines in 16 bits (`cv.smp`, 1/128 of a level: `cv.snd`'s
own bytes, both channels', of which only the 2600 needs the second); at the frame's end `tone_frame` makes levels of them, rounded once. Filters off: as before, to the bit. On: a boost past
the 60 levels turns the game down, it isn't cut off. Their state: the arena (`AR_TONE`). Time: 0.78 ms a frame for all nine, 0.1 a filter (Super Mario Bros 3's slowest frame leaves 1.2).
The 2600, 7800 and 5200 have no such stage: their volumes go to POKEY as they are.

## The memory card: 2600, 7800

A **SaveKey** (AtariVox's memory: a 24LC256, 32K, on port 2's lines) always plugged in: games that know it (homebrew, high scores) keep their data, the
others never see it: it answers only what the console itself drives. A stick in port 2 works beside it. One card for all games, `/SAVEKEY.SAV`, by
`save.c`. NES, Game Boy, Master System: their cartridges' own saves, as now. The 7800's High Score Cartridge: no, its ROM is Atari's.
**"Save prefs"** (the user's name for it, 2026-12-29; "Save now" in v0.4.2.25) in the menu, for every save, written while the game is paused. The flash answers nothing meanwhile: all that core 1 runs and reads in a session is in RAM
(`tests/ram_only.sh` holds it; a jump table of the XL's loop wasn't), core 0 stands still with its interrupts off, and the same field is shown again.

## Steps, each a test build

1. The menu on NES, Master System, Game Boy, 2600; the settings' file.
2. The sound.
3. The memory card, the menu on 7800 and 5200, "Save now".
