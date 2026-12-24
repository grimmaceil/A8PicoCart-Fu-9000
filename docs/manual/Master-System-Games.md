# Master System Games

**An experiment: v0.3.S1, in the source on its own branch (`sms`), not
released and not tried on an Atari yet.** The cart's Pico runs a Sega Master
System and the Atari, a 400, 800, XL or XE, shows its picture and plays its
sound; everything else in this manual works as before.

## Games

- **Files:** `.SMS` cartridge files up to 1 MB, unzipped, copied to the
  drive like any other. The menu lists them; RETURN or fire plays one. A
  game named `.BIN` or `.ROM` plays at once too if it has Sega's header
  (nearly all do). No Game Gear or SG-1000 games.
- **Cartridge types:** Sega's own, Codemasters' and the 4 PAK's, with up to
  16K of RAM in the cartridge. The cart finds out which: nothing to pick.
- **The picture:** 16 greys, made as [the NES's](NES-Games.md#games), one
  line to one Atari line: all 192, black above and below (a few games have
  224). About 30 pictures a second (25 on PAL). The 8 columns at the left
  edge, which most games leave blank, and about 6 at the right don't show.
  **The sound:** the four voices on POKEY, one level a line.
- **The speed:** one frame an Atari field. A game made for PAL consoles
  runs a fifth fast on an NTSC Atari, any other a sixth slow on a PAL one.

## Controls

Two pads: port 1's and port 2's.

| Master System | Atari |
|---|---|
| d-pad | the stick |
| Button 1 (START in most games) | the trigger |
| Button 2 | SHIFT (pad 1), OPTION (pad 2); a Joy2B+'s button 2 |
| PAUSE, on the console | START |
| RESET, on the console | SELECT: the few games that look at it start over |

| Key | What it does |
|---|---|
| `P` | Stops everything, in any game; `P` again goes on |
| `Z` | **An experiment** (branch `zoom`, v0.3.Z2; not tried on an Atari): the middle 160 columns fill the width, [as in a NES game](NES-Games.md#controls), and back. Scrolling shimmers less in some games (Shinobi, Wonder Boy, Fantasy Zone), more in others (Sonic The Hedgehog, R-Type); the sides are cut off, now and then with your hero in them |
| `ESC` | Ends the game: the menu again (the cart's button does too) |

A trak-ball or a driving controller can be the d-pad: the keys `J`, `T`,
`D`, `1` to `8` and `CONTROL` are [the NES's](NES-Games.md#controls).

## What doesn't work

- **Colour:** two colours of the same brightness look the same.
- **Saves:** a game's battery RAM is lost at `ESC`.
- **Games for the light gun, the paddle or the sports pad.** A game for the
  3-D glasses shows one eye's picture.
- **The FM sound** of the Japanese console: games play their ordinary music.
- **A few games stay black,** all or some of the time: those with the older
  SG-1000's kind of picture, one that stops on purpose on a console that
  isn't PAL, and one that waits for ever.
- **Something that blinks every other frame** is always there or never,
  as on the NES. Sampled speech is rough, with one level a line.

## Messages

| Message | What it means |
|---|---|
| `SMS: over 1 MB` | Too big for the cart |
| `SMS: not a cartridge's size` | Empty, cut short, or not a plain dump: a cartridge is a multiple of 8K. Some old files have 512 bytes of a copier's in front |

[The menu's other messages](Troubleshooting.md#messages). After a game
`/SMSTIME.TXT` on the cart's drive has its frames, their times and how many
came late (`underruns`: 0 is right).
