# A8PicoCart Fu 9000

> **WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too.

A8PicoCart Fu 9000 is a cartridge for the **Atari 400, 800, XL and XE**: a
multi-cart, disk drive, cassette player, printer, video and music player in one,
on a purple Raspberry Pi Pico clone. It is a fork of Robin Edwards'
[A8PicoCart](https://github.com/robinhedwards/A8PicoCart): the same PCB,
case and Pico, with new firmware.

The fork began by making the cart run on an Atari 400 and 800. **That was just
the beginning.** Everything below works on an XL/XE too.

![The menu](../../images/manual/menu-root.png)

**The current release is v0.7** (31 December 2026):
[download the firmware](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/firmware)
(`a8_pico_cart-v0.7-615220c2.uf2`). These pages are its manual; the same pages make `A8PicoCart Manual.pdf` in the repository.

## What it does

- **Cartridges**: 64 cartridge types, 2K to 4 MB, on every machine. The cart
  looks inside a file: with a CAR header it starts at once, without one you
  pick its type from a short list ([Cartridges](Cartridges.md)).
- **Disks**: ATR, XFD and protected ATX images through the computer's own
  disk routine, up to four drives and a list of ten disks, BASIC on or off
  ([Disks and Tapes](Disks-and-Tapes.md)).
- **Tapes** (`.CAS`) and **programs** (`.XEX`).
- **A printer** that writes text files on the cart, a **text reader**, and
  **video clips** with sound ([Printer, Text and Videos](Printer-Text-and-Videos.md)).
- **Remember**: the cart starts what you played last at power-on.
- **The Atari 400 and 800**: the original works on the XL/XE only; this one
  runs on a 400/800 too, and gives a 32K machine 48K
  ([The Atari 400 and 800](Atari-400-and-800.md)).
- **Music**: the tunes of the Atari and of the other computers and consoles
  of its time, and MP3, with pictures that move to them ([Music](Music.md)).
- **Games of six consoles**: Atari 7800, 5200 and 2600, NES, Game Boy and Sega Master System
  ([Games of Other Consoles](Console-Games.md)).

"Tried" below means on a real Atari: an NTSC 800 and an NTSC 800XL. No PAL Atari has run it yet.

## New in v0.7

- **Three more pictures for the music,** after the fine scopes. All show the tune's spectrum as it goes by, the low notes on the left:
  - **Spectrum:** from above, in fine dots, the newest line on top; the louder, the brighter. Every line takes the next of the palette's colours, the rainbow at first.
  - **Mountains:** from the front, in fine dots, the newest ridge nearest, lit from the left.
  - **Heat map:** isometric, the height and the colour are the loudness: blue is quiet, then violet, red, orange and yellow. It keeps **Heat,** an eighth set of colours, until you press `C`.
- **The phosphor saver** can be set: off, or after 5, 10, 15, 20, 30, 45 or 60 minutes of the screen saver (`5m` to `60m`). It was on or off, and ten minutes; what you had stays.
- **The flying toasters** have the whole screen, without the spectrum below them, and don't roll with the phosphor saver any more. All of it: [The pictures](Music.md#the-pictures).
- **Improved NES games,** from v0.6 on: Klax and Punch-Out sound better, Klax has no wrong line any more, Alien Syndrome shows its walls and scores, Kickle Cubicle starts (this one tried on a PC only).
  What has been played, and which boards the cart has: [NES cartridges](Console-Games.md#nes-cartridges).

Everything else is v0.6's.

## New in v0.6

- **The NES games run on a new core,** this fork's own. The same games, keys and save files; on a real Atari Zelda keeps its save. Klax and Punch-Out sound better, Klax shows no wrong line any more, Alien Syndrome has its walls and scores, and
  Kickle Cubicle starts (this one tried on a PC only).
- **Its licence** is MIT, and its source is public with the rest: [Credits](Credits.md).

Everything else is v0.5's.

## New in v0.5

**For the Atari itself**

- **Music with controls:** an equalizer, high and low pass, back and on in a tune, a loop, a screen saver and nine more pictures: [Music](Music.md#the-controls).
- **The folder's list with the music going on,** and **playlists**: [Music](Music.md#the-list).
- **A screen saver in the menu,** and the highlight comes back to where it was: [The Menu](The-Menu.md#the-screen-saver).
- **Clearer sound** in music, videos and console games; trackers mixed finer, the Amiga's tunes brighter; older `.MED` tunes, those of MED 2.10 to 3.
- **`P` pauses a video:** [Videos](Printer-Text-and-Videos.md#videos).
- **`/CART.LOG`**, a short log for [reporting a problem](Troubleshooting.md#reporting-a-problem).

**For the consoles' games**

- **Atari 7800 games** (`.A78`) in full colour; `G` makes one grey: [Atari 7800 cartridges](Console-Games.md#atari-7800-cartridges).
- **The settings menu,** `M`: picture, sound and ports, with the music player's equalizer and filters, kept with the power off:
  [The settings menu](Console-Games.md#the-settings-menu).
- **A Game Boy that doesn't glare:** `-` and `=`, five steps: [The Game Boy's brightness](Console-Games.md#the-game-boys-brightness).
- **`X`**, a sharper NES or Master System picture; truer notes on the NES.
- **Saved games:** a NES, Game Boy or Master System cartridge's battery saves, on the cart's drive: [Saved games](Console-Games.md#saved-games).
- **A memory card** for the 2600 and 7800 games that know one: [The memory card](Console-Games.md#the-memory-card).
- **The Atari's paddles** in the NES's Arkanoid, in seven Master System games and on the 7800: [Paddles](Console-Games.md#paddles).
- **Atari 5200 games:** right sound and colours in the 27 games where v0.4.2 slipped for a while, and RESET no
  longer locks up a 400/800 in ten of them.

Tried, but for these, which run in simulation and have no report from a real Atari yet: playlists, `P` in a video, the memory card, and a Master System game's
save. Which controllers are proven: [the list](Console-Games.md#controllers-that-are-proven).

## New in v0.4.2

- **Atari 5200 games** (tried): `.A52` files and `.CAR` files of the 5200's types, in the 5200's own colours
  ([Games of Other Consoles](Console-Games.md#atari-5200-cartridges)).
- **A 400/800 with only 16K** starts the menu at power-on (tried on an 800; before, the Memo Pad came).
- **Programs and tapes** show their screen on a machine with 16K, and with 32K when `K=48K` is off. Before, it stayed black.

## New in v0.4.1

- **The music player** (tried; no `.MP3` or `.AY` was among the files).
- **Mr. Robot** (a disk) starts without asking for RETURN (v0.4 asked).
- **No log files** any more: the seven v0.4 wrote (`/TIMING.TXT`,
  `/VIDTRACE.TXT`, `/TAPE.TXT` and four that end in `TIME.TXT`) can be deleted on USB.
- **Master System games**: hi-hats that were silent are heard.

## New in v0.4

- **Cartridge files by what is in them** (tried): a CAR header counts whatever the file is called, `.BIN`
  files are listed, and a dump without a header gets a list of the types of its size, the
  cart's guess first ([Cartridges](Cartridges.md#car-rom-and-bin-files)).
- **Cartridges** run inside the flash chip's limits (tried: the hardest
  memory test, over an hour on each machine without an error).
- **The drive** outlives a power cut while the cart writes (tried).
- **Programs (`.XEX`)** up to 4 MB, 128K before (tried).
- **Tapes in two parts** load, and no tape waits for its leader (tried).
- **Mr. Robot** (a disk) starts right on the 800 and the 800XL (tried).
- **Videos** play on NTSC and PAL Ataris, at the right speed and pitch on both, with a quarter less
  file for the sound, and in a sharper grey if you like (tried on NTSC); the cart's button brings the
  menu back ([Videos](Printer-Text-and-Videos.md#videos)).
- **Fire closes an error box** too, as a key does.
- **Games of four other consoles** (tried): NES, Game Boy, Atari 2600 and
  Sega Master System ([Games of Other Consoles](Console-Games.md)).

## New in v0.3

- One cartridge engine for every image, 2K to 4 MB, on the 400/800 and the
  XL/XE, with 30 more cartridge types than the original (64 in all).
- 48K for a 32K 400/800 under cartridges too.
- The USB drive no longer damages files on a much-used, nearly full drive.
  **Coming from v0.2.2, the original firmware or a build before v0.2.23,
  follow the [upgrade steps](USB-Drive-and-Firmware.md#upgrading-to-v07)**:
  the drive is made again once.
- Street Fighter II (sf2) runs right on the XL/XE.

## The pages

1. [Quick Start](Quick-Start.md)
2. [The Menu](The-Menu.md): the screen, every key, the joystick, the switches
3. [Cartridges](Cartridges.md)
4. [Disks and Tapes](Disks-and-Tapes.md)
5. [Printer, Text and Videos](Printer-Text-and-Videos.md)
6. [The Atari 400 and 800](Atari-400-and-800.md)
7. [Games of Other Consoles](Console-Games.md): the keys, the settings menu, the controllers, what plays, saves, credits and links
8. [Music](Music.md): the controls, the equalizer, playlists, the pictures, every file type
9. [USB Drive and Firmware](USB-Drive-and-Firmware.md): copying files, upgrading, flashing, diagnostics
10. [Hardware](Hardware.md)
11. [Troubleshooting](Troubleshooting.md): known issues and problem files
12. [Credits](Credits.md)
