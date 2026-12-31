# A8PicoCart Fu 9000

> **WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too. (The original A8PicoCart board is the same: nothing on the PCB protects those pins.)

![A8PicoCart hardware installed in an Atari 800XL](images/atari-800xl-a8picocart.jpg)

**One cartridge for every Atari 8-bit computer, 400 to XE. It began as a fix, to make the A8PicoCart run on
a 400/800, and that was just the beginning:**

| | |
|---|---|
| 27 November 2026 | **The beginning:** the cart runs on the Atari 400 and 800 |
| 5 December, v0.2.2 (released) | On the XL/XE as on the 400/800: disks through the computer's own OS, ten in a list; a printer to files, a text reader, videos, Remember; cartridges over 128K. 48K for a 32K 400/800 |
| 13 December, v0.3 (released) | One cartridge engine for all machines: 64 types, 2K to 4 MB. The USB drive no longer damages files |
| 25 December, v0.4 (released) | Cartridge files known by what is in them, with a list to pick from; programs to 4 MB, tapes in two parts, videos on NTSC and PAL; a drive that outlives a power cut. And [games of four other consoles](#games-of-other-consoles) |
| 26 December, v0.4.1 (released) | [Music](#music): the Atari's own, C64, Amiga, Atari ST, Spectrum, PC and console tunes, and MP3, with pictures that move to them |
| 27 December, v0.4.2 (released) | [Atari 5200 games](#games-of-other-consoles) in full colour; an Atari with 16K starts by itself |
| 30 December, v0.5 (released) | [Music with controls](#music), an equalizer, playlists and screen savers; [Atari 7800 games](#games-of-other-consoles) in full colour, a settings menu, saved games and paddles for the consoles; better sound |
| 30 December, v0.6 (released) | The NES games run on a core of this fork's own, under the MIT licence, and are improved |
| 31 December, v0.7 (released) | Three more pictures for the music, drawn from its spectrum; with them v0.6's improved NES games |

> **For the Atari, 400 to XE:** [64 cartridge types](#cartridges), 2K to 4 MB, 30 more than the
> original; [disks, tapes and programs](#disks-tapes-and-programs); a printer, a text reader and
> [videos](#videos); 48K for a 32K 400/800. All of it: [What the fork adds](#what-the-fork-adds).

> **A8PicoCart Fu 9000 is a fork of Robin Edwards'
> [A8PicoCart](https://github.com/robinhedwards/A8PicoCart)** (repository
> `robinhedwards/A8PicoCart`; this one is
> [`grimmaceil/A8PicoCart-Fu-9000`](https://github.com/grimmaceil/A8PicoCart-Fu-9000)).
> The hardware, the firmware it builds on and the menu are his; his README
> follows below. Same PCB and purple Pico clone as the original: only the
> firmware changes.
>
> **The release is v0.7** (2026-12-31):
> [`firmware/a8_pico_cart-v0.7-615220c2.uf2`](firmware/a8_pico_cart-v0.7-615220c2.uf2),
> md5 `615220c20473480fea466378d9f86452`, the only firmware file in
> [firmware/](firmware/README.md) (older releases: the repository's tags).
> New since v0.6: three more pictures for the music, **Spectrum**, **Mountains** and **Heat map**, a phosphor saver of 5 to 60 minutes, and flying toasters on the whole screen.
>
> New since v0.5: **the NES games are improved.** They run on a new core, this fork's own under the MIT licence: quicker, Klax and Punch-Out sound better, Klax has no wrong line any more, Alien Syndrome shows its walls and scores, Kickle Cubicle starts (this one tried on a PC only).
> The same games, keys and saves. [What plays](docs/manual/Console-Games.md#nes-cartridges).
>
> New since v0.4.2, all of it in v0.7:
>
> - **Music with controls:** an equalizer, high and low pass, back and on in a tune, a loop, playlists, the folder's list with the music going on, and eighteen pictures
>   that are screen savers too, in the menu as well ([keys](#music)).
> - **Atari 7800 games** (`.A78`) in full colour ([keys](#games-of-other-consoles)).
> - **For all the consoles:** `M`, a menu of picture, sound and ports, kept with the power off; saved games; a memory card for the 2600 and 7800; the Atari's paddles on the
>   NES and the Master System; and `-` `=` for a Game Boy that is too bright on a TV.
> - **Clearer sound** everywhere, and the Atari 5200's games mended.
>
> All of it: [New in v0.7](#new-in-v07), [in v0.6](#new-in-v06) and [in v0.5](#new-in-v05). Version by version: the [Changelog](#changelog).
>
> **The manual:** [`A8PicoCart Manual.pdf`](A8PicoCart%20Manual.pdf) (every
> key and feature, with screenshots), also chapter by chapter in
> [docs/manual/](docs/manual/README.md), the pages the PDF is made from
> (`tools/mkmanual.py`).
>
> **To flash:** cart out of the Atari, hold the Pico's BOOTSEL button while
> plugging it into a PC by USB, and copy the UF2 to the `RPI-RP2` drive
> that appears. The cart comes back as the `A8-PICOCART` drive: copy your
> `.CAR`, `.ROM`, `.BIN`, `.XEX`, `.ATR`, `.XFD`, `.ATX`, `.CAS`, `.TXT` and `.A8V` files,
> your music, and the consoles' `.A78`, `.A52`, `.A26`, `.NES`, `.GB`, `.GBC` and `.SMS` there, in folders if you like, and eject it before unplugging. **Coming
> from v0.2.2, from upstream's firmware or from any build before v0.2.23,
> take the [upgrade steps](#upgrading-to-v07) instead:** the drive is made
> again once before the files go back. Full steps and the md5 check:
> [firmware/README.md](firmware/README.md); how to use it: [Using the Fu
> 9000 firmware](#using-the-fu-9000-firmware).

## What the fork adds

![The menu after power-on, on an 800XL](images/manual/menu-root.png)

None of this is in the original A8PicoCart (upstream's last firmware, 2023-10-29). It is all in the
release, v0.7.

### New in v0.7

- **Three more pictures for the music,** out of the tune's spectrum: Spectrum, Mountains, Heat map; the phosphor saver off, or after 5 to 60 minutes; the flying toasters have the whole screen.
- **Improved NES games,** from v0.6 on: Klax and Punch-Out sound better, Klax has no wrong line any more, Alien Syndrome shows its walls and scores, Kickle Cubicle starts (this one tried on a PC only). What has been played and which boards the cart has: [NES cartridges](docs/manual/Console-Games.md#nes-cartridges).
- Nothing else has changed: cartridges, disks, tapes, videos and the other consoles' games are v0.6's.

### New in v0.6

- **The NES games run on a core of this fork's own,** written from the [NESdev wiki](https://www.nesdev.org/wiki/)'s pages, under the MIT licence, and quicker than the one before it. Keys, settings and the save files (`NAME.SAV`) are the same.
- **Improved:** Klax's and Punch-Out's sound, Klax without its wrong line, Alien Syndrome with its walls and scores, Kickle Cubicle starts (this one on a PC so far).
- Nothing else has changed: the Atari's own cartridges, disks, tapes, music and videos, and the other consoles, are v0.5's.

### New in v0.5

- **For the Atari itself:** [music with controls](#music), an equalizer and filters, the folder's list with the music going on, playlists, fifteen pictures and
  a screen saver, in the menu too; clearer sound; `P` pauses a video; older `.MED` tunes; `/CART.LOG`, a short log for reporting a problem.
- **For the consoles' games:** [Atari 7800 games](#games-of-other-consoles) (`.A78`) in full colour; a settings menu on `M`, kept with the power off; the Game Boy's
  brightness on `-` and `=`; a sharper NES and Master System picture on `X`; saved games (`NAME.SAV` beside the game) and a memory card; the Atari's paddles in the
  NES's Arkanoid and seven Master System games.
- **Mended in the 5200's games:** a sound or a colour that went wrong for a while in 27 of 71; RESET no longer locks up a 400/800.

One by one, and what has no report from a real Atari yet: [the manual's list](docs/manual/Introduction.md#new-in-v05).

### The Atari 400 and 800

Where the fork began. The original works on the XL/XE only; the fork runs on the 400 and 800
too, every feature below included.

- **The bus timing of a 400/800.** On those machines cartridge pin S
  carries RASTIME, not PHI2: the cart measures pin S at start-up, times
  each bus cycle from its fall, and at every menu start **scans for the
  sample point** that reads clean on that machine and uses the middle of
  it, 53 core cycles at the latest. The menu re-sends any command the cart missed. Details: [The 400/800
  port](#the-400800-port).
- **A faster start after power-on** (a 400/800's 6502 starts ~35-40 ms
  after power-on and sizes its RAM at once: RD5 is high by then; its OS
  looks for the cartridge 135 ms later with 16K, 329 with 48K, and the menu
  is there at ~110 ms), and **RD4/RD5 driven at 12 mA** against the 800's
  680-ohm pull-downs.
- **48K for a 32K 400/800.** If the menu finds no RAM at $8000-$BFFF (an
  800 with two 16K cards, for example), the cart is that RAM ("bank 3"):
  for disks, XEX files and `X`, and under a cartridge wherever the
  cartridge shows nothing. `K` switches it off and on.
- **Three compatibility patches**: two for images a 400/800's OS wouldn't start
  ($FF at $9FFC for 16K images with 0 there; $FF at bank 3's $BFFC under
  an image at $8000 only), one for Mr. Robot's disk (an old ESC paused it): applied only where needed, and documented in
  [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md), "Compatibility patches".

### Cartridges

- **One engine for every cartridge, 2K to 4 MB, on every machine.** The
  original copied an image of up to 128K into the Pico's RAM and served it
  on the XL/XE. The fork serves every image from the cart's flash, through
  a 16K buffer in RAM for the bank in sight, by the same code on a 400/800
  and on an XL/XE (`bc800.S`); the machines differ only in the bus timing.
- **30 more CAR types**, 64 in all. New in the fork:

  | CAR type | Cartridge | Sizes |
  |---|---|---|
  | 23, 24, 25 | XEGS | 256K, 512K, 1 MB |
  | 36, 37, 38 | Switchable XEGS | 256K, 512K, 1 MB |
  | 67 | XEGS 64K, banks 8-15 | 64K |
  | 30, 31, 32, 64 | MegaCart | 256K, 512K, 1 MB, 2 MB |
  | 61 | MegaMax | 2 MB |
  | 63 | Flash MegaCart | 4 MB |
  | 42 | Atarimax 1 MB Flash (old) | 1 MB |
  | 75 | Atarimax 1 MB Flash (new) | 1 MB |
  | 55, 56 | SIC! | 256K, 512K |
  | 104-111 | J(atari)Cart | 8K, 16K, 32K, 64K, 128K, 256K, 512K, 1 MB |
  | 69, 70 | aDawliah | 32K, 64K |
  | 21 | Right slot 8K | 8K (400/800 only; the cart in the left slot: it works from there) |
  | 59 | Right slot 4K | 4K (400/800 only; the cart in the left slot: it works from there) |
  | 53 | Low bank 8K | 8K |

  The original's 34 types (1, 2, 3, 8-15, 17, 18, 22, 26-29, 33-35, 39-41,
  43-46, 50-52, 54, 57, 58) are all kept, now on the 400/800 as well.
  Which types have been on a real
  machine so far: [docs/cart-survey.md](docs/cart-survey.md) (53, 59, 69
  and 70 only in the bus simulation: no image to try).
- **Cartridge files by what is in them.** `.BIN` files are listed beside `.CAR` and `.ROM`. A CAR
  header is used whatever the file is called. A dump without one shows
  the types of its size that run on that machine, the cart's guess first (the type whose start block the file has),
  then the most common ones, and RETURN or fire starts the highlighted one. Up to 512K one line is `Atari 2600`
  ([its games](docs/manual/Console-Games.md#atari-2600-cartridges)). Types that run alike are one choice.
  Remember keeps the type picked.

  <img src="./images/manual/menu-type-list.png" alt="A 16K file without a header: its types, the likeliest first" width="450">

  [docs/manual/Cartridges.md](docs/manual/Cartridges.md#car-rom-and-bin-files).

### Disks, tapes and programs

- **Disk images on every machine: ATR, XFD and protected ATX.** The
  original's ATR mode worked on the XL/XE only, through a patched OS
  loaded into the RAM under the OS ROM. The fork traps the computer's own
  disk routine (SIO) from the cart's $D5xx window: no Atari RAM used, any
  OS. ATX images load at a real drive's pace, because the timing is the
  protection.
- **Up to four drives (D1:-D4:) and a list of ten disks**, chosen in the
  menu (`>` and `<`). D1: goes through the list in turn: **hold SELECT**
  for the next disk, and for many programs the cart **flips by itself**
  when the program looks for something that isn't on the disk.
- **BASIC as a switch in the menu** (tap OPTION) for disks and `X`: off
  unless switched on, so games that need it off just run. On a 400/800
  and a 1200XL, which have no BASIC built in, the cart shows an 8K BASIC
  image from `/BASIC-ROM` on its drive.
- **`X` boots the Atari with no cartridge image** (the printer and BASIC
  still work).
- **Cassette images (`.CAS`)**: tapes in one part and in two load from the cart, without the wait for a real tape's leader (tried on an 800 and an 800XL).

### Printer, text, videos, Remember

- **A printer:** what a disk program (or one started by `X`) prints to P:
  goes to text files on the cart (`/PRINTER/TEXTFILE0001.TXT`, ...), a
  file per print; with the switch off (`P`), P: goes to a real printer on
  the SIO bus.
- **A text reader:** `.TXT` files open in the menu, print files included.
- **Video clips with sound (`.A8V`)**, and the converter that makes them
  from any clip (Windows, Linux, macOS): any file on NTSC and PAL machines (and on a mixed one, an NTSC
  ANTIC with a PAL GTIA or the other way round; a SECAM machine plays as
  PAL), at the right speed and pitch on all (the cart measures the
  machine's field time), a file of the other standard with the machine's
  nearest colours:
  [Videos](#videos), [video/README.md](video/README.md).
- **Remember** (`R`): after a power-on the cart starts by itself what was
  started last, with the same drive list and switches.

### Music

RETURN on a music file plays it, with pictures that move to it, then the file's other tunes and the folder's next. On every Atari, 400 to XE,
through POKEY's four volume registers, as the videos' sound.

![The music player's pictures](images/manual/music.png)

- **The Atari's own:** `.SAP` and the trackers' files (`.CMC`, `.TMC`, `.MPT`, `.RMT` and more).
- **Other computers':** C64 (`.SID`), Amiga (`.MOD`, `.MED`, `.AHX`, `.HVL`), Atari ST (`.VGZ`, `.YM`; `.SNDH` through
  [`tools/sndh2vgz`](tools/sndh2vgz/README.md) on a PC), Spectrum and Amstrad (`.PT3`, `.AY`, `.VTX`), PC (`.S3M`, `.XM`, `.IT`).
- **Consoles':** `.NSF`, `.GBS`, `.SPC`, and the Mega Drive's and Master System's `.VGM` and `.VGZ`. And `.MP3`, up to 8 MB.
- **Eighteen pictures and eight sets of colours**, screen savers too.

![The player's controls](images/manual/music-controls.png)

Under the picture are the controls. **Up and down pick one, left and right change it:** the file, the time (10 seconds back and on), the loop, the tune in the
file, the phosphor saver (off, or 5 to 60 minutes), the equalizer, the high and low pass, the picture, the colours.

| Key | What it does |
|---|---|
| Fire, SPACE, RETURN | The next picture; on EQ the equalizer's seven sliders |
| `C` | The next colours |
| `P` | Pause, and on again |
| `Esc` | The folder's list, the music goes on: read a text or pick the next tune over it. `Esc` again: the menu |
| `>` `<`, in the cart's menu | A tune onto the playlist, `PLAYLIST.M3U`, and the last one off |

After 10 seconds without a key the picture alone fills the screen; any key but fire brings the controls back.

Every control, every file type and what isn't played: [Music](docs/manual/Music.md).

### Games of other consoles

`.A78` (Atari 7800), `.A52` (Atari 5200), `.A26` (Atari 2600; its `.BIN` and `.ROM` too), `.NES`, `.GB`, `.GBC`
and `.SMS` (Sega Master System) files play from the menu
like the Atari's own, picture and sound, on every machine. The keys are the same in all of them:

| Key | What it does |
|---|---|
| `ESC` | Ends the game: the menu again |
| `P` | Pause, the picture stays; `P` again goes on |
| `M` | [The settings menu](docs/manual/Console-Games.md#the-settings-menu): picture, equalizer and filters, ports, **Save prefs**; `M` again goes on |
| `S` | Swaps the two joystick ports, sticks and paddles alike: leave a joystick in one and paddles in the other, no plugging and unplugging |
| START, SELECT | The console's Start (a 2600's and 7800's RESET) and Select (a 5200's PAUSE) |
| SHIFT, SPACE | The second button of player 1, of player 2 |
| `-` `=` | Game Boy: [the brightness](docs/manual/Console-Games.md#the-game-boys-brightness), five steps. The white comes down, black stays |
| `X`, `Z` | NES, Master System: a sharper picture; the whole picture at its right width. Game Boy: `Z`, its own 144 lines |
| `G` | 7800: a grey picture, for games whose colours smear |
| `L` `R`, `C` | 2600: the difficulty switches; colour, or black and white |
| `0`-`9` `*` `#`, OPTION | 5200: the keypad; its RESET. On a 7800 OPTION is PAUSE |

![The settings menus: NES and Master System, Game Boy, Atari 2600, Atari 7800](images/manual/console-menu.png)

The Atari 7800, 5200 and 2600 play in full colour, the others in grey. A NES, Game Boy or Master System game's
battery saves are kept as `NAME.SAV` beside the game when you leave it with `ESC`.

**Controllers proven on a real Atari,** nothing to switch on: a joystick everywhere; the Atari's paddles on the 2600, 5200 and 7800, in the NES's Arkanoid and in six Master System
games; a CX22 Trak-Ball on the 2600, 5200, 7800, NES and Master System. The table, with what isn't tried yet: [Controllers](docs/manual/Console-Games.md#controllers-that-are-proven).

All of it, which cartridges play, and **whose work the emulators are, with links:
[Games of Other Consoles](docs/manual/Console-Games.md)**.

### The menu

- A banner with the fork's name and the version.
- **Both joystick ports** (the original: port 1), the stick's right and
  left as a page on and back, and on a list's first entry the stick's left
  as `B` (up a folder).
- The switch line at the bottom (`Option=BASIC P=PRINTER R=REMEMBER
  K=48K`): each word in inverse while on (K=48K on a 32K 400/800 only);
  the drive list's place left of each name.

### The USB drive

- **It no longer damages files.** Upstream's flash layer gave the drive
  116 sectors more than the flash has room for; on a much-used, nearly
  full drive a write could land on another file's sector, without an
  error. The drive is now 30,600 sectors, and a write that finds no room
  fails with a write error on the PC. (This is why the drive must be made
  again once when upgrading: [the steps](#upgrading-to-v07).)
- It outlives a power cut while the cart writes.
- A new drive gets the folders `/BASIC-ROM` and `/PRINTER`.

### Diagnostics

- **On the Atari:** `?` in the menu shows the bus timing and the sample
  point scan's map, and (twice) the RAM probe.
- **Over USB serial** (any terminal, any speed; the original's port only
  echoed): `?` the boot diagnostics and the flash chip's ID, `F` a flash
  read test, `T` a flash byte test, and `B` a restart into the bootloader,
  so flashing needs no BOOTSEL.

### Tests and docs

- The firmware runs in an RP2040 emulator against simulated XL/XE and
  400/800 buses (534 runs, and more that play videos and the consoles' games), the
  disk, tape and cartridge modes in Altirra with the real OS ROMs (212 cases), plus unit tests; every
  loop with timing is checked instruction by instruction against the build before. [tests/README.md](tests/README.md).
- Where the project stands and what is open: [docs/HANDOFF.md](docs/HANDOFF.md). The record, every
  hardware result, the development guide: [docs/README.md](docs/README.md).

## What was tested

On the user's Ataris: an 800 (OS rev. B NTSC, with 48K, 32K and 16K) and an 800XL (64K, XL OS rev. 2). Each feature's last
result, machine by machine: [docs/400-800-PORT.md](docs/400-800-PORT.md#status); build by build: [docs/TEST-LOG.md](docs/TEST-LOG.md).

**v0.7** (2026-12-31): "looks good", of its last test build, v0.6.2, the same but for the number. The suites pass: 534 simulated sessions of cartridges and disks, 155 of videos, music and console games, and the Altirra suite, without a failure.

**v0.6** (2026-12-30): "everything you had me test works", "zelda kept my name", "Punch out sounds better than before", of its last test builds, the same but for the number: NES games, among them Super Mario Bros / Duck Hunt,
Arkanoid by paddle, Millipede and Marble Madness by trak-ball, Battletoads, Mega Man 2, Punch-Out and Klax. On a PC 826 NES games ran beside v0.5's core, 4,000 pictures each. The suites pass: 534 simulated sessions of cartridges and
disks, 155 of videos, music and console games, and the Altirra suite, without a failure.

**v0.5** (2026-12-30): "It all works!", of its last test build, v0.4.2.34, the same but for the number. The Atari's paddles work in Arkanoid, the Master System's games and on the 7800, the CX22 in the 2600's Centipede and in Marble Madness on the NES and Master System. Before it: "nes sounds better"; the Game Boy "looks great on the tv"; of the 7800's games
"the color is good on most", Robotron works, One-on-One's and Tower Toppler's picture is better since v0.4.2.11; a Game Boy game's save was
there after the next start; two old `.MED` tunes play. The suites pass: 534 simulated sessions of cartridges and disks, 155 of
videos, music and console games, and 212 cases in Altirra.

**v0.4.2** (2026-12-27): "v0.4.2 is good". An 800 with only 16K starts at power-on, and the 800XL as before; an 800 with 48K has in
simulation, with no report from a real one yet. "All 5200 games work": 25 of them, on the 800 with 16K and on the 800XL, with joystick, paddles and
a CX22 trak-ball. On a PC all 71 games tried run as in the atari800 emulator, in 99.7 % of the pictures to the pixel.

**v0.4.1** (2026-12-26), with 126 tunes on the cart (no `.MP3` or `.AY` among them): "Everything seems to work fine".

**v0.4** (2026-12-25): everything tried works on both machines: Mr. Robot, cartridges, a video, a
tape in two parts, console games, and paddles by `S` without unplugging. The hardest cartridge memory test (BIGRAND108) went over 80 passes on
the 800 and 160 on the 800XL without an error. The power was cut about 13 times on the
800XL: all 237 files on the drive stayed whole. Super Mario Bros 3 ran 15.8 minutes on the 800, no picture late.

**Before it:** v0.3 (2026-12-13) worked on both machines, and for a
user on a 48K Atari 400 ([issue 1](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/1):
"it ran everything I tried", 1 MB cartridges too); v0.2.2 was reported
working on the Atari 400, 800, XL and XE (2026-12-05).

**Not on a real one yet:** a PAL, mixed or SECAM Atari (none among the user's: PAL and mixed machines in simulation only), and an
XE since v0.2.2.

## Known issues and limits

- **An Atari with 8K** shows no menu: 16K is the least.
- **Games for an XL/XE** don't run on a 400/800, from any cartridge: Flicky and Street Fighter II (sf2)
  use the RAM under the OS ROM, which a 400/800 doesn't have. **Prince of Persia needs 128K** (a 130XE or an
  upgraded XL/XE).
- **Disks with a loader of their own** (fast loaders, much copy protection, high-speed SIO) can't load from
  a cartridge on any Atari: use a real SIO device (SIO2PC, FujiNet, SDrive). Ali Baba and the Forty
  Thieves is one. Bruce Lee's protected `.ATX` stops part way, and so did Lemmings on the 800 (2026-11-28). Disk by disk: [the survey](docs/atr-survey.md).
- **Cartridges:** a SIC! cartridge's register (types 54 to 56) can't be read back at `$D5xx`. On an XL/XE the types that switch
  banks by counting accesses (52, 69, 70) miss an access that comes in the cycle right after another.
- **Tapes:** turbo tapes are refused, and a program with a tape routine of its own can't load its second part.
- **Games of other consoles:** a game's save is written at `ESC` or by **Save prefs**, not when the Atari is switched off in the game; no light guns; only the Atari 7800's, 5200's and 2600's are in colour.
  Some NES cartridges are refused (MMC5 among them), and two
  Master System games stay black ([Games of Other Consoles](docs/manual/Console-Games.md)).
- **Music:** [what isn't played](docs/manual/Music.md#the-files).
- **Videos** made for the other TV standard (NTSC or PAL) have close colours, not exact ones.
- **The cart's button on a 400/800 with less than 48K** can lock a cartridge game or a 5200 or 7800 game up until the Atari is
  switched off and on
  ([why](docs/manual/Atari-400-and-800.md#the-carts-button)).
- **Not tried on a real one:** a PAL or SECAM Atari; an XE since v0.2.2, an Atari 400 since v0.3 (both worked then).

## The 400/800 port

The fork's first step, and the ground for the rest: the same timing work carries the cartridge engine, the
videos and the consoles' games on every machine.

**Why the original fails on a 400/800.** On the XL/XE, cartridge pin S is
PHI2, the clock the cart times every bus cycle from. On a stock 400 or 800,
pin S carries **RASTIME** instead (400: Z104C on the motherboard; 800: the
personality board): NAND(PHI1, PHI2 delayed ~100ns by an LC delay line).
It falls when PHI2 falls, is low for only ~100ns, and is high for the rest
of the cycle. The firmware took its rise for "PHI2 high", ~100ns into PHI1,
and read the address bus and S4/S5/CCTL before they had settled. The result
was wrong bytes, missed menu commands, and the cart driving the data bus
during CPU writes to RAM: the garbled menu, freezes and crashes reported on
400/800s.

**What the firmware does now**
- At start-up it measures pin S. PHI2 is low half the cycle; RASTIME is
  low for under a third. On a 400/800 it times each bus cycle from the pin S
  fall (= PHI2 falling) and reads the bus ~200ns later, when the address is
  valid, putting data on the bus as early as the XL/XE code does
  (`bus_timing.h`, `cart_engines.h`).
- It is there sooner after power-on. A 400/800 releases reset ~35-40ms after
  power-on and sizes its RAM at once (RD5 must be high by then: with 48K the
  OS would take the RAM at $A000 and never look for a cartridge); its
  cartridge check comes 135ms later with 16K, 265 with 32K, 329 with 48K. The
  Pico spent tens of ms copying and clearing RAM before `main()` at its slow
  boot clock: that work is now done after the clock is raised
  (`memmap_custom.ld`), RD5 goes high first thing in `main()`, and the menu is
  served ~110ms after power-on.
- It drives RD4/RD5 at 12mA. The 800 pulls them down with 680 ohms
  (R108/R109), more than the Pico's default 4mA can hold high comfortably.
- At menu start, on a 400/800, it **scans its bus sample point** with the
  menu's help (the menu echoes test reads back) and uses the middle of the
  window that works on that machine, 53 core cycles (212 ns after PHI2's
  fall) at the latest: the 800's is that 53. On an XL/XE the scan is a measurement only (the map in
  `?`); the sample point there is fixed at the same 53.
  The menu re-sends any command the cart missed.
- **Disk images through the OS's own SIO routine.** Upstream's XL/XE ATR
  mode loaded a patched OS into the RAM under the OS ROM, which a 400/800
  doesn't have and which XL/XE programs may want. Now the cart traps the
  ROM OS's own SIO routine (through VIMIRQ) on all machines, with the
  trap's code in the cart's $D5xx window: no Atari RAM used, no OS ROM
  needed in the firmware. The Pico's second core serves the bus while the
  first reads and writes the image. See [docs/atr-400-800.md](docs/atr-400-800.md).

**On an XL/XE** the cartridges run on the same engine as on a 400/800
(`bc800.S`) since v0.2.19; upstream's cartridge loops are gone. Only the
menu's bus loop grew out of upstream's; the XEX loader reads from flash, by a loop of the fork's own.

A 400 or 800 with the "PHI2 on pin S" modification (or an Incognito/RAMROM
board that provides PHI2) is detected as an XL and works as one. The whole
story, the hardware findings and the open work:
[docs/400-800-PORT.md](docs/400-800-PORT.md).

**Credits.** A8PicoCart by Robin Edwards (electrotrains); XEX loader and
OS modifications by Jonathan Halliday; Altirra LLE OS by Avery Lee, used
by upstream's XL/XE ATR mode (no longer in this fork; see Credits below).
This fork, A8PicoCart Fu 9000, by grimmaceil, developed with
Claude (Anthropic). Upstream states no licence: it is credited and linked. The consoles' emulators and the
music player stand on other people's work: see Credits
below and [NOTICE](NOTICE). Citation:
[CITATION.cff](CITATION.cff); sources:
[docs/400-800-PORT.md#references](docs/400-800-PORT.md#references).

**Development and tests.** The development environment (Pico SDK 1.5.1,
CMake, the Arm GNU toolchain, MADS, Node, Altirra), how to build the
firmware and the menu ROM, every test suite and how to run it, and how to
flash and diagnose a cart: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).
What each test checks: [tests/README.md](tests/README.md). The full
attribution list is under [Credits](#credits) below.

## Using the Fu 9000 firmware

How to use what the fork adds, as of v0.7. The full manual, with every
key, the screens and every message: [docs/manual/](docs/manual/README.md)
(also as [`A8PicoCart Manual.pdf`](A8PicoCart%20Manual.pdf)).

### Upgrading to v0.7

From v0.2.2, from upstream's own firmware, or from any build before
v0.2.23 (their drive has 30,716 sectors; v0.3's and later ones 30,600), the drive
must be made again once:

1. **Copy everything off the cart's drive** to the PC. (A file the old
   drive already damaged stays damaged in the copy: take a file you doubt
   from its original.)
2. **Flash** v0.7 ([firmware/README.md](firmware/README.md), "Flashing",
   steps 1-3; copy no files yet).
3. **The flash reset:** with the cart in the Atari, hold fire on joystick 1
   while switching the Atari on, then press `R` at `Reset flash memory?`.
   This erases the cart's drive.
4. **Copy everything back** (the cart on USB again).

From v0.2.23 or later, flashing is enough: the files stay.

### Keys and features

In short; all of it is in [the manual](docs/manual/README.md).

| Key, in the menu | What it does |
|---|---|
| RETURN, fire | Starts the highlighted file, or opens the folder |
| the arrow keys, `-` `=`, the stick (port 1 or 2) | Up and down; `*` `+`, cursor right and left, the stick right and left: a page on and back |
| `B`; `Esc` | Up a folder; the search |
| `>` `<` | A disk onto the drive list and the last one off: ten at most, the first four are D1: to D4:. On a tune: the playlist |
| OPTION, `P`, `R`, `K` | The switches BASIC, PRINTER, REMEMBER, and 48K (on a 32K 400/800): inverse is on |
| `X` | Boots the Atari with no cartridge image |
| `?` | The diagnostics |

Letter keys work unshifted only.

- **Disks:** D1: goes through the whole drive list in turn: **hold SELECT** while the program reads the disk again. For many
  programs the cart flips by itself. A save disk in D2: stays where it is. Programs with a disk loader of their own can't be reached
  from the cartridge port. [Disks and Tapes](docs/manual/Disks-and-Tapes.md).
- **BASIC** is off until you tap OPTION. A 400/800 or a 1200XL has none built in: put one 8K BASIC image into `/BASIC-ROM` on the drive.
- **The printer:** what a disk program, or one started by `X`, prints goes to `/PRINTER/TEXTFILE0001.TXT` and on, a file per print.
  With PRINTER off it goes to a real printer.
- **Remember** starts what was started last at the next power-on, with the same drive list and switches. The cart's button forgets it.
- **A 400/800 with 32K gets 48K by itself;** a 48K machine and the XL/XE aren't changed.
- **Atari 800: the left slot only,** and nothing in the right one: the warning at the top.
- **The cart's button** brings the menu back from a running program; if the menu doesn't come by
  itself, press RESET on the Atari, once; if that does nothing, switch off and on. It also switches Remember and BASIC off and empties
  the drive list. **On a 400/800 with less than 48K a cartridge game, a 5200 or 7800 game, and a disk program that uses the
  cart's 16K usually lock up at the button** until the Atari is switched off and on: the button holds the whole Pico in reset, and nothing answers
  where the cartridge was. The slot has no reset line and the button is on the Pico's RUN pin, so the firmware can't change this. (GPIO 28 and
  29 are kept free for buttons it could read: not fitted.)

What these build on: the cartridge, its menu and the XEX loader are Robin
Edwards' and Jonathan Halliday's (below); the big carts follow
ziggystar12's method in ascrnet's fork; ATX is Jorge Cwik's VAPI format
and CAS is Ernest R. Schreurs' cassette format, both read from their
public descriptions, with Altirra (Avery Lee) as the reference our tests
compare with. The full list is under [Credits](#credits).

## A8PicoCart (UnoCart on a Raspberry Pi Pico clone)

The A8PicoCart is a multi-cart for the Atari 8-bit (XL/XE) which you can make at home with only basic soldering skills.
It is based on my earlier UnoCart design but uses a very inexpensive Raspberry Pi Pico clone (£2-3) for an easy build.

When plugged into a PC by USB it becomes a Mass Storage device allowing ROM/CAR/XEX & ATR files to be copied to the cartridge.
When plugged into an Atari these files are shown on the menu and the device will either emulate the selected cartridge type or
act as a XEX file launcher. It also has (very) limited support for ATR files allowing you to do some programming and save your
work to an ATR file.

This page contains everything you need to build the project - firmware to flash to your purple Pico clone, Kicad PCB design files to make a PCB and 3d print files for a nice case. The source code for everything is also here. There is also a manual detailing the full capabilities of the cartridge.

If you build an A8PicoCart consider donating to help fund this and my future projects:

<a href="https://www.paypal.com/donate/?hosted_button_id=L92YLK2PJH4Z2" target="_blank"><img src="./images/githubbutton_pp.svg" height="30px"/></a>
(Robin Edwards' own donation link, from his original A8PicoCart README: it goes to him, for the A8PicoCart hardware and original firmware.)

<img src="./images/800xl.jpg" alt="Cased A8PicoCart in a 800xl" width="600">
<img src="./images/manual/menu-root.png" alt="The A8PicoCart Fu 9000 menu" width="600">

## Quick Start

Get yourself a purple Raspberry Pi Pico clone (see [this thread](https://forums.raspberrypi.com/viewtopic.php?t=337976) for details) and order a PCB using the KiCad board files provided. You have a choice of two PCB designs - the XE design is for use uncased, with the Pico on the top surface. The XL/XE version is desgined to be mounted in a case (though can be used uncased too) with the Pico on the bottom/back surface. Once you have the Pico clone and PCB, solder the pico as pictured below, depending on your PCB version. Program the firmware onto the device by pressing BOOTSEL on the board and connecting to USB on a PC and drag the firmware (UF2 file) onto the device. It should then remount as A8-PICOCART so you can copy Atari CAR & XEX files to it. Unmount, then plug into your Atari and play! Optionally solder a reset button to reset back to the menu.

**Note**: this project does not work with the official green RPi Pico board. Although the official board has the same
number of physical pins (and will therefore fit in the PCB) - the actual pin functions are different and attempting to use
it may damage the Pico and/or your Atari. The purple clones are cheaper and have a greater number of usuable GPIO pins - 
this is required for the cartridge port emulation to work.

**Warning**: always disconnect from PC/USB before plugging into your Atari or you will damage your Atari and/or PC. This warning mainly
applies to the XE/uncased version of the PCB. The newest version of the XL/XE board makes it physically impossible to connect USB when the
cartridge is inserted in an Atari.

<img src="./images/pcbs2.jpg" alt="Purple Pico mounted on the PCBs" width="600">
<img src="./images/USB_mode.png" alt="USB Mass Storage mode" width="600">

## Videos

The cart plays short video clips with sound (`.A8V`), on NTSC and PAL machines alike, at the right speed and pitch on both (on a real one so far
on an NTSC 800 and 800XL). RETURN plays one, over and over; any key, START, SELECT, OPTION or a fire button goes back to the menu. After RESET the clip goes
on; the cart's button brings the menu back. [All about them](docs/manual/Printer-Text-and-Videos.md#videos).

- **Try it:** [video/SAMPLE.A8V](video/SAMPLE.A8V) in colour and [video/SAMPLE GREY.A8V](video/SAMPLE%20GREY.A8V) in the sharper grey.
- **Make your own** from any clip your PC can open (mp4, avi, mov ...): the scripts in [tools/a8video](tools/a8video/) set up what they need on the first run (Python 3 is the only thing to install; ffmpeg, for the sound, is optional).

  Windows (PowerShell, from this folder; or drag the clip onto `tools\a8video\convert.bat`):

      .\tools\a8video\convert.ps1 MYCLIP.mp4 -Start 5 -End 20

  Linux / macOS:

      tools/a8video/convert.sh MYCLIP.mp4 --start 5 --end 20

  It writes `MYCLIP.A8V`; copy it to the cart's drive. A minute of video takes 2 to 3 minutes to make and 2 to 6 MB of the drive, which has 15. `-Grey` (`--grey`): black and
  white at twice the rows, the sharpest picture. `-Standard pal` (`--standard pal`): a PAL Atari's colours. The rest: [tools/a8video/README.md](tools/a8video/README.md).
- **The file format:** [video/README.md](video/README.md).

## Inserting the cartridge

Depending on which PCB you choose the Pico clone may be mounted on the front or back of the PCB. When you insert
the cartridge in the Atari make sure the "S..A" side of the cartridge edge (NOT the "1..15" side) is facing upwards (XE) or towards you (XL).

(Fu 9000 note) **Atari 800: the left slot only, never the right:** the right slot fries the Pico (the warning at the top).

## Purple Pico clones

The firmware is designed for the Purple Pico clones with USB C connector and 16Megs of flash and a single button (BOOTSEL).
I've received these devices with two different types of SPI flash chips - Winbond and (slower) Z-bit. The firmware has been tested with both types.

The project defines a custom board with a higher value for PICO_FLASH_SPI_CLKDIV so it supports the slower Z-bit flash.

Be aware that it's possible you might get one with another type of flash memory chip that has not been tested.

(Fu 9000 note) Which pad of the PCB carries which signal, the purple board's pin against the official Pico's at the same place, and what a green Pico on this PCB would short (six bus lines to ground, RD4 on its RUN pin): [docs/manual/Hardware.md](docs/manual/Hardware.md#the-purple-boards-header-pins-and-why-not-a-green-pico).

## Reset button

You can solder a push button to the cartridge to get back to the menu and avoid wear on your Atari power switch.
When you reset the cartridge the Atari will crash - just push reset on the Atari itself to get back to the menu.
(Fu 9000 note: on a 400/800 the menu often comes by itself, and a video, a tune or a console's game doesn't crash.)

The button used is a 6x6mm thru-hole tactile momentary switch. If you are going to print a case, then 9mm+ height is suitable.
When you solder the button to the PCB - make sure the lower two holes in the PCB are bridged only when the button is pressed.

It works simply by pulling the RUN pin on the pico clone to ground to reset.

On an Atari 400/800 with less than 48K a cartridge game usually locks up at the button and needs
the power switch: see "The cart's button" [above](#keys-and-features).

## 3D print files

The STL files can be used to print a 3 part (front, back and logo) cartridge shell. The 2-tone logo is achieved by
changing the filament at the correct z-position when printing a8pico_logo.stl. You'll also need two M3 15mm screws.

<img src="./images/3d_print_case_v2.jpg" alt="Cased A8PicoCart" width="480">
<img src="./images/3d_print_case_v2_end.jpg" alt="Cased A8PicoCart" width="480">

## Changelog

* 7 Oct 2023 - Add new PCB & case design files to make it impossible to insert USB when plugged into Atari. Add support for Microcart (CAR type 52) cartridges. Updated manual.
* 29 Oct 2023 - Adds 3 new cartridge types (thanks to ascrnet)
* 27 Nov 2026 - (A8PicoCart-400-800 fork) Atari 400/800 work in progress: RASTIME bus timing, faster power-on, stronger RD4/RD5, late-CCTL sampling, ATR prototype for the 400/800, on-screen and USB diagnostics, emulator-based tests. See docs/400-800-PORT.md.
* 28 Nov 2026 - The fork is named A8PicoCart Fu 9000.
* 1 Dec 2026 - (Fu 9000, branch `merge-all`) The tested branches in one build: the ten-disk menu, print files and the text reader, the video tools, ATX images, carts over 128K on the XL/XE, 48K on a 32K 400/800. See "Using the Fu 9000 firmware" above.
* 5 Dec 2026 - (Fu 9000) Release v0.2.2: the 400/800 port with disks, tapes, the printer and the text reader, videos, Remember, 48K for a 32K 400/800, and carts over 128K on every machine.
* 13 Dec 2026 - (Fu 9000) Release v0.3: one cartridge engine for every image, 2K to 4 MB, served from flash on the 400/800 and the XL/XE; 30 more CAR types (64 in all); bank 3 RAM under cartridges; the USB drive no longer damages files (upgrading needs the drive made again once); Street Fighter II's text on the XL/XE fixed; the bus scan on the XL/XE as a measurement. See "What the fork adds" above.
* 25 Dec 2026 - (Fu 9000) Release v0.4 (test builds v0.3.1 to v0.3.36 before it, 15 to 25 December: [build by build](docs/history/TEST-LOG-to-2026-12-25.md)):
  * cartridge files by what is in them, `.BIN` listed, a type list for a dump without a header (v0.3.5 to v0.3.25);
  * cartridges at 214 MHz with the flash inside its limit; the drive outlives a power cut; programs to 4 MB; tapes in two parts, without the wait for a leader; Mr. Robot;
  * videos on NTSC, PAL and mixed machines, format version 2, packed sound, hi-res grey, the converter's `--standard`; the cart's button during a video;
  * NES games (v0.3.22, from A8PicoNES), Game Boy and Atari 2600 games (v0.3.23), Sega Master System games (v0.3.29); `S` swaps the joystick ports;
  * `LICENSE` and `NOTICE`.
* 26 Dec 2026 - (Fu 9000) Release v0.4.1: a music player with pictures (SAP and the Atari trackers, SID, MOD, MED, AHX, HVL, S3M, XM, IT, YM, VGM, PT3, AY, VTX, NSF, GBS, SPC, MP3; SNDH through `tools/sndh2vgz` on a PC); Mr. Robot without the RETURN prompt; no log files; the Master System's fastest noise (hi-hats) heard.
* 27 Dec 2026 - (Fu 9000) Release v0.4.2: Atari 5200 games (`.A52`, and `.CAR` of the 5200's types), played by the Atari's own ANTIC, GTIA and POKEY; the menu comes up by itself on a 400/800 with 16K; a program or a tape has its screen in RAM with 16K, and with 32K and `K=48K` off.
* 30 Dec 2026 - (Fu 9000) Release v0.5 (test builds v0.4.2.1 to v0.4.2.34 before it, 28 to 30 December: [build by build](docs/TEST-LOG.md)):
  * music: the player's controls, an equalizer, high and low pass, back and on in a tune, a loop; the folder's list with the music going on; playlists (`.M3U`); nine more pictures, among them a dance floor
    of real dancers' moves; trackers mixed at twice the rate, the Amiga's as an Amiga plays them; MED 4 modules (MED 2.10 to 3.x);
  * a screen saver in the player and in the menu, with a slow roll against burn-in that can be switched off; the menu's highlight comes back to the file or folder it was on;
  * Atari 7800 games (`.A78`, to 512K, played from the flash) in full colour on the Atari's own ANTIC, GTIA and POKEY; `G` for a grey picture;
  * every console: `P` pauses with the picture up, `M` opens a menu of its settings, kept in `/SETTINGS.SAV`; the music player's equalizer and filters in NES, Master System and Game Boy games;
  * saves: a NES, Game Boy or Master System cartridge's battery (`NAME.SAV`), a memory card (SaveKey) for the 2600 and 7800, **Save prefs** without leaving the game;
  * the Game Boy's brightness on `-` and `=`: the white and the greys come down, black stays; `X` for a sharper NES or Master System picture;
  * the Atari's paddles in the NES's Arkanoid, in seven Master System games and on the 7800;
  * clearer sound for everything that plays samples (the levels follow POKEY's real, uneven sum), truer notes in NES games;
  * nine faults of v0.4.2 mended, eight of them in the 5200 games (a sound or a colour wrong for a while in 27 of 71; RESET on a 400/800 that locked up ten; a 5200 game is refused while a cartridge is in the
    800's right slot); five of the menu's messages show their last letter;
  * videos on the music's player, `P` pauses one; `/CART.LOG`, a short log for bug reports.
* 30 Dec 2026 - (Fu 9000) Release v0.6 (two test builds before it, the same day: [build by build](docs/TEST-LOG.md)):
  * a NES core of this fork's own, MIT: the same games, keys and saves, quicker, 33K smaller. Klax without its wrong line, Alien Syndrome with its walls and scores, Kickle Cubicle starts (this one on a PC). Played on an Atari, a save included.
* 31 Dec 2026 - (Fu 9000) Release v0.7 (two test builds before it: [build by build](docs/TEST-LOG.md)):
  * three more pictures for the music out of the tune's spectrum, **Spectrum**, **Mountains** and an isometric **Heat map**; the phosphor saver off or after 5 to 60 minutes; the flying toasters have the whole screen and don't roll any more;
  * v0.6's improved NES games, and the manual's NES pages with what has been played, what 857 files on a PC showed and which boards the cart has.

## Credits

* Design, hardware and firmware by Robin Edwards (electrotrains at atariage)
* XEX loader and OS modifications by Jonathan Halliday (flashjazzcat at atariage)
* Three XL/XE cartridge types by Abel ([ascrnet](https://github.com/ascrnet/A8PicoCart))
* Altirra LLE OS used with permision from Avery Lee (phaeron at atariage)
* A8PicoCart Fu 9000 (this fork: Atari 400/800 support, the cartridge engine, disk drives, printer, text reader, videos, the music player's session and pictures, the consoles' sessions and players, saved games, tests, docs) by grimmaceil, developed with Claude (Anthropic)
* Video player and its converter (tools/a8video) by grimmaceil, developed with Claude (Anthropic); the converter's sound clean-up comes from the author's own atari-diag-cassettes tools/mkhello.py (MIT). video/SAMPLE.A8V and SAMPLE GREY.A8V are the sample clip, credited in video/README.md (behind a spoiler)
* Cartridges from flash: the method follows ziggystar12's flash-served carts in ascrnet's fork (https://github.com/ascrnet/A8PicoCart, PR #1), reimplemented from its description (that code is GPL-3.0; none of it is copied). How the cart types bank: the Atari800 emulator's `DOC/cart.txt` and Altirra's Hardware Reference Manual (behaviour only)
* Atari 5200 games (in the firmware): this fork's code, checked field by field against the [atari800](https://github.com/atari800/atari800) emulator (none of its code); the 5200's BIOS is [Altirra](https://www.virtualdub.org/altirra.html)'s replacement by Avery Lee, unchanged, under its notice
* Atari 7800 emulator (in the firmware): this fork's code in the shape of [Pi7800](https://github.com/ivanvddr/Pi7800) by Ivan Vettori, commit 97ee64f, and under its licence, GPL version 3; compared with it picture by picture. What came from where: `source/Pico VSCode Project/a8_pico_cart/a7800/UPSTREAM.md`
* NES emulator (in the firmware, from v0.6): this fork's own code by grimmaceil, developed with Claude (Anthropic), MIT, written from the [NESdev wiki](https://www.nesdev.org/wiki/)'s pages: the picture, the sound, the mappers and [Arkanoid's knob](https://www.nesdev.org/wiki/Arkanoid_controller), whose Japanese files' CRCs are from [FCEUX](https://github.com/TASEmulators/fceux)'s table. The Joy2B+ joystick from [its author ascrnet's](https://github.com/ascrnet/Joy2Bplus) wiring and test program (behaviour only)
* Game Boy emulator (in the firmware), all MIT: [Peanut-GB](https://github.com/deltabeard/Peanut-GB) by Mahyar Koshkouei, commit d0bcca7, with parts of [SameBoy](https://github.com/LIJI32/SameBoy) by Lior Halphon in it; the sound is minigb_apu, by Alex Baines ([MiniGBS](https://github.com/baines/MiniGBS)) and Mahyar Koshkouei, from [pico-gameboy](https://github.com/xrip/pico-gameboy) by Ilya Maslennikov, commit ef43fce, which also showed the sprites, the window's latch and the VBlank interrupt's delay; the line by table lookup, the covered pixels skipped and the batches after [CrankBoy](https://github.com/CrankBoyHQ/crankboy-app) by its contributors, Risolvi Productions and Paul Sorensen, commit ca3a78e. How the cartridges bank and are told apart (behaviour only, no code): [Pan Docs](https://gbdev.io/pandocs/), SameBoy, [mGBA](https://github.com/mgba-emu/mgba), [hhugboy](https://github.com/tzlion/hhugboy) and the [Mooneye Test Suite](https://github.com/Gekkio/mooneye-test-suite). What came from where: `source/Pico VSCode Project/a8_pico_cart/gb/UPSTREAM.md`
* Atari 2600 emulator (in the firmware): this fork's code in the shape of [Pi2600](https://github.com/ivanvddr/Pi2600) by Ivan Vettori, commit 74ed86f, and under its licence, GPL version 3. What a 2600 does cycle by cycle, the byte patterns that tell the cartridge boards apart (most of them MESS's) and the pictures to compare with: [Stella](https://github.com/stella-emu/stella) by Bradford W. Mott, Stephen Anthony and the Stella Team (GPL version 2 or later; none of its code is copied). What came from where: `source/Pico VSCode Project/a8_pico_cart/vcs/UPSTREAM.md`
* Master System emulator (in the firmware): this fork's code. The Z80 is in the shape of [A8Pico-CPM](https://github.com/JuergenLeber/A8Pico-CPM)'s by Juergen Leber, commit 5b93664, and under its MIT licence. The rest was written after reading [PiSMS](https://github.com/ivanvddr/PiSMS) by Ivan Vettori, commit e4e6f8a (GPL version 3; a tile drawn by a table), and [Gearsystem](https://github.com/drhelius/Gearsystem) by Ignacio Sanchez, commit 113f02e (GPL version 3 or later; the order of a line, RESET, PAUSE), and is under GPL version 3. Read, no code copied: [MAME](https://github.com/mamedev/mame) by its developers (BSD-3-Clause; the picture chip, the cartridge types); to compare with: [TotalSMS](https://github.com/ITotalJustice/TotalSMS) by ITotalJustice, commit 05bbb8b (MIT). Facts: Charles MacDonald's [VDP document](https://www.smspower.org/uploads/Development/msvdp-20021112.txt) and [display timing](https://www.smspower.org/forums/8161-SMSDisplayTiming), [SMS Power!](https://www.smspower.org/Development/) and its authors, Maxim's [smsbioses](https://github.com/maxim-zhao/smsbioses), commit c273af6. For the Z80's tests only: [z80](https://github.com/superzazu/z80) by Nicolas Allemand (superzazu), commit d64fe10 (MIT), and the zexdoc and zexall that come with it, by Frank D. Cringle and J.G. Harston (GPL version 2 or later); [z80emu](https://github.com/anotherlin/z80emu) by Lin Ke-Fong, commit 1c418fa. What came from where: `source/Pico VSCode Project/a8_pico_cart/sms/UPSTREAM.md`

**Attribution list** (this fork; every project with its terms: [NOTICE](NOTICE)):

* **Licences:** all the source is public, here, each release's under its tag, and each part of it stands under its own terms. This fork's own files are under the MIT licence ([LICENSE](LICENSE) has the text and the list). Robin Edwards's A8PicoCart states none: it is credited and linked. Its XEX loader (Jonathan Halliday, Robin Edwards) was published before in the [Ultimate Cart](https://github.com/robinhedwards/UltimateCart) under GPL version 2 or later, and part of `atari_cart.c` in the [UnoCart](https://github.com/robinhedwards/UnoCart) under GPL version 3 or later; the NES core is MIT, the 2600's and the 7800's GPL version 3, the Game Boy's MIT, the Master System's GPL version 3 with an MIT Z80, the music player's cores each their own. [NOTICE](NOTICE) names every project, its terms and its repository
* Firmware libraries: [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 1.5.1 (BSD-3-Clause), [TinyUSB](https://github.com/hathach/tinyusb) (MIT), [FatFs](http://elm-chan.org/fsw/ff/) R0.15 by ChaN (FatFs licence, BSD-style); the Arm GNU Toolchain's libgcc (GPL with the GCC Runtime Library Exception) and newlib (each part's own notice, in the toolchain's `license.txt`); the inflate decoder follows the structure of Mark Adler's puff.c ([zlib](https://github.com/madler/zlib))
* The music player, by format ([NOTICE](NOTICE), section 11, has each one's terms): [libxmp](https://github.com/libxmp/libxmp) (MOD, MED, S3M, XM, IT), [Hively Tracker](https://github.com/pete-gordon/hivelytracker) (AHX, HVL), [ASAP](https://github.com/pfusik/asap) (SAP, NSF and the Atari trackers), cRSID by way of [Rockbox](https://github.com/Rockbox/rockbox) (SID), [AtariAudio](https://github.com/arnaud-carre/AtariAudio) (the ST's and Spectrum's sound chip), [pt3player](https://github.com/Volutar/pt3player) (PT3), [snes_spc](https://github.com/blarggs-audio-libraries/snes_spc) (SPC), MAME's `fm.cpp` by way of [libvgm](https://github.com/ValleyBell/libvgm) (the Mega Drive), the Game Boy's credits above (GBS), [minimp3](https://github.com/lieff/minimp3) (MP3), [font8x8](https://github.com/dhepper/font8x8) (the text)
* The dance floor's dances are real dancers': "The data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217." ([Carnegie Mellon University](http://mocap.cs.cmu.edu), read as Bruce Hahne's [BVH files](https://github.com/una-dinosauria/cmu-mocap))
* The Atari ST converter (`tools/sndh2vgz`): AtariAudio with [Musashi](https://github.com/kstenerud/Musashi) by Karl Stenerud in it, and zlib ([whose what is](tools/sndh2vgz/README.md#whose-code)). What the music player was compared with: [the manual's credits](docs/manual/Credits.md#the-music-player)
* Tools: [MADS](https://github.com/tebe6502/Mad-Assembler) by Tomasz Biela (the 6502 code), [Altirra](https://www.virtualdub.org/altirra.html) by Avery Lee (test emulator), [GHDL](https://github.com/ghdl/ghdl) by Tristan Gingold, Arm GNU Toolchain, CMake, [PyMuPDF](https://github.com/pymupdf/PyMuPDF) (PDF page extraction during research)
* Way of working: [Superpowers](https://github.com/obra/superpowers) by Jesse Vincent (obra), MIT: the skills Claude followed for the designs, plans, debugging and reviews (`docs/superpowers`)
* Test-only: [rp2040js](https://github.com/wokwi/rp2040js) by Uri Shaked / Wokwi (MIT; 1.4.3 with a second core by mingpepe, [pull request 112](https://github.com/wokwi/rp2040js/pull/112), kept in `tests/sim/vendor/rp2040js` with its LICENSE); the RP2040 B1 boot ROM data (Raspberry Pi, BSD-3-Clause; rp2040js's copy, in the same folder)
* References (behaviour only, no code): Altirra Hardware Reference Manual (Avery Lee); the atari800 emulator's and the MiSTer Atari 800 core's cartridge notes; the Atari 400/800 Service Manual and Field Service Manual; Peter Dell's (WUDSN) Atari 800 notes
* Disk and tape image formats (behaviour only, no code): ATX is Jorge Cwik's (ijor) VAPI format, read from its public description and Altirra's Hardware Reference Manual on how an 810 reads, steps and retries; CAS is Ernest R. Schreurs' cassette format, read from its description in the atari800 emulator's documentation and A8CAS (Tomasz Krasuski). Altirra's own 810 and recorder are what our tests compare with
* Test cartridges used on hardware (not in the repo): WUDSN's The!Cart Studio unit tests (Peter Dell), menu4car (GienekP), Time Wizard Deluxe (Krzysztof "Amarok" Piotrowski, Adam Gilmore), Space Harrier (Chris Hutt)
* The videos' colours (`colortab.h`, `tools/a8video/*.act`): two measured palettes from the [MiSTer Atari800 core](https://github.com/MiSTer-devel/Atari800_MiSTer), put there by Wojciech Mostowski; the core is Mark Watson's
* Video converter: its sound clean-up comes from the atari-diag-cassettes project's `tools/mkhello.py` (MIT, grimmaceil)

